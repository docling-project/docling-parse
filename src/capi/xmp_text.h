//-*-C++-*-

// XMP packets as text (b6): a port of docling_pdf/_pdf_document.py's _decode_xmp (read) and
// _set_xmp_metadata for text (write), including Python's errors="replace" (one U+FFFD per maximal
// invalid subpart). Codecs: UTF-8/16/32 by BOM; by an XML declaration UTF-8/16/32, ISO-8859-1 and
// ASCII under Python's names; any other declared name reads as UTF-8 and is refused on write.

#ifndef DPDF_XMP_TEXT_H
#define DPDF_XMP_TEXT_H

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <utf8proc.h>

namespace dpdf_xmp
{
  // What a text write cannot do: the C layer reports it as DPDF_ERR_INVALID_ARGUMENT.
  struct refused : std::invalid_argument
  {
    using std::invalid_argument::invalid_argument;
  };

  enum class codec { utf8, utf16, utf16le, utf16be, utf32, utf32le, utf32be, latin1, ascii };

  inline void put(std::string& out, char32_t c)
  {
    utf8proc_uint8_t buffer[4];
    const auto n = utf8proc_encode_char(static_cast<utf8proc_int32_t>(c), buffer);
    out.append(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(n));
  }

  constexpr char32_t replacement = 0xFFFD;

  // Python's bytes.decode("utf-8", errors="replace").
  inline std::string from_utf8(std::string_view data)
  {
    std::string out;
    const auto* b = reinterpret_cast<const unsigned char*>(data.data());
    const std::size_t n = data.size();
    for(std::size_t i = 0; i < n;)
      {
        const unsigned char lead = b[i];
        int need = 0;
        unsigned char low = 0x80, high = 0xBF; // the range of the second byte
        if(lead < 0x80) { out.push_back(static_cast<char>(lead)); ++i; continue; }
        else if(lead >= 0xC2 and lead <= 0xDF) { need = 1; }
        else if(lead == 0xE0) { need = 2; low = 0xA0; }
        else if(lead == 0xED) { need = 2; high = 0x9F; }
        else if(lead >= 0xE1 and lead <= 0xEF) { need = 2; }
        else if(lead == 0xF0) { need = 3; low = 0x90; }
        else if(lead >= 0xF1 and lead <= 0xF3) { need = 3; }
        else if(lead == 0xF4) { need = 3; high = 0x8F; }
        else { put(out, replacement); ++i; continue; }
        std::size_t j = i + 1;
        for(int k = 0; k < need; ++k, ++j)
          {
            const unsigned char lo = k == 0 ? low : 0x80, hi = k == 0 ? high : 0xBF;
            if(j >= n or b[j] < lo or b[j] > hi) { break; }
          }
        if(j - i == static_cast<std::size_t>(need) + 1) { out.append(data.substr(i, j - i)); }
        else { put(out, replacement); } // the maximal invalid subpart b[i, j)
        i = j;
      }
    return out;
  }

  // Python's utf-16-le/-be decode with errors="replace".
  inline std::string from_utf16(std::string_view data, bool big_endian)
  {
    std::string out;
    const auto* b = reinterpret_cast<const unsigned char*>(data.data());
    const std::size_t n = data.size();
    const auto unit = [&](std::size_t at) {
      return static_cast<char32_t>(big_endian ? (b[at] << 8) | b[at + 1] : (b[at + 1] << 8) | b[at]);
    };
    std::size_t i = 0;
    while(i + 2 <= n)
      {
        const char32_t c = unit(i);
        if(c < 0xD800 or c > 0xDFFF) { put(out, c); i += 2; }
        else if(c >= 0xDC00) { put(out, replacement); i += 2; }        // a lone low surrogate
        else if(i + 4 > n) { put(out, replacement); i = n; }            // a high surrogate at the end
        else
          {
            const char32_t d = unit(i + 2);
            if(d >= 0xDC00 and d <= 0xDFFF) { put(out, 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00)); i += 4; }
            else { put(out, replacement); i += 2; }                   // the next unit decodes on its own
          }
      }
    if(i < n) { put(out, replacement); } // an odd byte at the end
    return out;
  }

  // Python's utf-32-le/-be decode with errors="replace".
  inline std::string from_utf32(std::string_view data, bool big_endian)
  {
    std::string out;
    const auto* b = reinterpret_cast<const unsigned char*>(data.data());
    std::size_t i = 0;
    for(; i + 4 <= data.size(); i += 4)
      {
        const std::uint32_t c = big_endian ? (std::uint32_t(b[i]) << 24) | (b[i + 1] << 16) | (b[i + 2] << 8) | b[i + 3]
                                           : (std::uint32_t(b[i + 3]) << 24) | (b[i + 2] << 16) | (b[i + 1] << 8) | b[i];
        put(out, c > 0x10FFFF or (c >= 0xD800 and c <= 0xDFFF) ? replacement : static_cast<char32_t>(c));
      }
    if(i < data.size()) { put(out, replacement); }
    return out;
  }

  inline bool starts(std::string_view data, std::string_view prefix) { return data.substr(0, prefix.size()) == prefix; }

  // Python's str.isspace and re's \w for one code point (non-ASCII from utf8proc's Unicode data).
  inline bool is_space(char32_t c)
  {
    if(c < 0x80) { return c == ' ' or (c >= 0x09 and c <= 0x0D) or (c >= 0x1C and c <= 0x1F); }
    const auto* p = utf8proc_get_property(static_cast<utf8proc_int32_t>(c));
    return p->category == UTF8PROC_CATEGORY_ZS or p->bidi_class == UTF8PROC_BIDI_CLASS_WS
           or p->bidi_class == UTF8PROC_BIDI_CLASS_B or p->bidi_class == UTF8PROC_BIDI_CLASS_S;
  }

  inline bool is_word(char32_t c)
  {
    if(c < 0x80) { return c == '_' or (c >= '0' and c <= '9') or ((c | 0x20) >= 'a' and (c | 0x20) <= 'z'); }
    const auto category = utf8proc_get_property(static_cast<utf8proc_int32_t>(c))->category;
    return category >= UTF8PROC_CATEGORY_LU and category <= UTF8PROC_CATEGORY_NO and category != UTF8PROC_CATEGORY_MN
           and category != UTF8PROC_CATEGORY_MC and category != UTF8PROC_CATEGORY_ME;
  }

  // The name of _XML_ENCODING (r"^<\?xml\s+[^?]*?\bencoding\s*=\s*["']([\w.-]+)["']"), matched on code points.
  inline std::optional<std::u32string> declared_name(const std::u32string& t)
  {
    const std::u32string open = U"<?xml", keyword = U"encoding";
    if(t.compare(0, open.size(), open) != 0 or t.size() < 7 or not is_space(t[5])) { return std::nullopt; }
    for(std::size_t p = 6; p < t.size(); ++p)
      {
        if(p > 6 and t[p - 1] == U'?') { break; } // [^?]*? cannot pass a '?'
        if(is_word(t[p - 1]) or t.compare(p, keyword.size(), keyword) != 0) { continue; }
        std::size_t q = p + keyword.size();
        while(q < t.size() and is_space(t[q])) { ++q; }
        if(q >= t.size() or t[q] != U'=') { continue; }
        ++q;
        while(q < t.size() and is_space(t[q])) { ++q; }
        if(q >= t.size() or (t[q] != U'"' and t[q] != U'\'')) { continue; }
        const std::size_t first = ++q;
        while(q < t.size() and (is_word(t[q]) or t[q] == U'.' or t[q] == U'-')) { ++q; }
        if(q > first and q < t.size() and (t[q] == U'"' or t[q] == U'\'')) { return t.substr(first, q - first); }
      }
    return std::nullopt;
  }

  // A declared name as Python's codec lookup finds it (codecs.lookup: lower case, then
  // encodings.normalize_encoding: a run of other characters is one '_', '.' kept, non-ASCII dropped; then the
  // aliases of encodings.aliases, Python 3.15, as given and with '.' as '_'); nullopt for any other codec.
  inline std::optional<codec> codec_of(const std::u32string& name)
  {
    std::string key;
    bool punct = false;
    for(const char32_t c : name)
      {
        if(c == U'.' or (c != U'_' and is_word(c)))
          {
            if(punct and not key.empty()) { key.push_back('_'); }
            if(c < 0x80) { key.push_back(c >= U'A' and c <= U'Z' ? static_cast<char>(c | 0x20) : static_cast<char>(c)); }
            punct = false;
          }
        else { punct = true; }
      }
    static const std::pair<const char*, codec> names[] = {
      {"utf_8", codec::utf8}, {"cp65001", codec::utf8}, {"csutf8", codec::utf8}, {"u8", codec::utf8},
      {"utf", codec::utf8}, {"utf8", codec::utf8}, {"utf8_ucs2", codec::utf8}, {"utf8_ucs4", codec::utf8},
      {"utf_16", codec::utf16}, {"csutf16", codec::utf16}, {"u16", codec::utf16}, {"utf16", codec::utf16},
      {"utf_16_le", codec::utf16le}, {"csutf16le", codec::utf16le}, {"unicodelittleunmarked", codec::utf16le},
      {"utf_16le", codec::utf16le}, {"utf_16_be", codec::utf16be}, {"csutf16be", codec::utf16be},
      {"unicodebigunmarked", codec::utf16be}, {"utf_16be", codec::utf16be}, {"utf_32", codec::utf32},
      {"csutf32", codec::utf32}, {"u32", codec::utf32}, {"utf32", codec::utf32}, {"utf_32_le", codec::utf32le},
      {"csutf32le", codec::utf32le}, {"utf_32le", codec::utf32le}, {"utf_32_be", codec::utf32be},
      {"csutf32be", codec::utf32be}, {"utf_32be", codec::utf32be}, {"latin_1", codec::latin1},
      {"8859", codec::latin1}, {"cp819", codec::latin1}, {"csisolatin1", codec::latin1}, {"ibm819", codec::latin1},
      {"iso8859", codec::latin1}, {"iso8859_1", codec::latin1}, {"iso_8859_1", codec::latin1},
      {"iso_8859_1_1987", codec::latin1}, {"iso_ir_100", codec::latin1}, {"l1", codec::latin1},
      {"latin", codec::latin1}, {"latin1", codec::latin1}, {"ascii", codec::ascii}, {"646", codec::ascii},
      {"ansi_x3.4_1968", codec::ascii}, {"ansi_x3.4_1986", codec::ascii}, {"ansi_x3_4_1968", codec::ascii},
      {"cp367", codec::ascii}, {"csascii", codec::ascii}, {"ibm367", codec::ascii}, {"iso646_us", codec::ascii},
      {"iso_646.irv_1991", codec::ascii}, {"iso_ir_6", codec::ascii}, {"us", codec::ascii},
      {"us_ascii", codec::ascii},
    };
    std::string dotted = key;
    std::replace(dotted.begin(), dotted.end(), '.', '_');
    for(const auto& [n, c] : names)
      {
        if(key == n or dotted == n) { return c; }
      }
    return std::nullopt;
  }

  inline std::string decode_as(codec c, std::string_view data)
  {
    std::string out;
    switch(c)
      {
      case codec::utf8: return from_utf8(data);
      case codec::utf16: // no BOM here: Python decodes little-endian
      case codec::utf16le: return from_utf16(data, false);
      case codec::utf16be: return from_utf16(data, true);
      case codec::utf32:
      case codec::utf32le: return from_utf32(data, false);
      case codec::utf32be: return from_utf32(data, true);
      case codec::latin1:
        for(const char b : data) { put(out, static_cast<unsigned char>(b)); }
        return out;
      case codec::ascii:
        for(const char b : data) { put(out, static_cast<unsigned char>(b) < 0x80 ? static_cast<char32_t>(b) : replacement); }
        return out;
      }
    return out;
  }

  // _decode_xmp: the packet as UTF-8 text.
  inline std::string decode(std::string_view data)
  {
    using namespace std::string_view_literals;
    if(starts(data, "\xFF\xFE\x00\x00"sv)) { return from_utf32(data.substr(4), false); }
    if(starts(data, "\x00\x00\xFE\xFF"sv)) { return from_utf32(data.substr(4), true); }
    if(starts(data, "\xFF\xFE"sv)) { return from_utf16(data.substr(2), false); }
    if(starts(data, "\xFE\xFF"sv)) { return from_utf16(data.substr(2), true); }
    if(starts(data, "\xEF\xBB\xBF"sv)) { return from_utf8(data.substr(3)); }
    if(starts(data, "\x00\x00\x00<"sv)) { return from_utf32(data, true); }
    if(starts(data, "<\x00\x00\x00"sv)) { return from_utf32(data, false); }
    if(starts(data, "\x00<"sv)) { return from_utf16(data, true); }
    if(starts(data, "<\x00"sv)) { return from_utf16(data, false); }
    // XML declarations in ASCII-compatible encodings are ASCII.
    std::u32string head;
    for(const char b : data.substr(0, 256)) { head.push_back(static_cast<unsigned char>(b) < 0x80 ? b : replacement); }
    const auto name = declared_name(head);
    return decode_as(name ? codec_of(*name).value_or(codec::utf8) : codec::utf8, data);
  }

  inline void put_unit(std::string& out, std::uint32_t v, int bytes, bool big_endian)
  {
    for(int k = 0; k < bytes; ++k)
      {
        const int shift = 8 * (big_endian ? bytes - 1 - k : k);
        out.push_back(static_cast<char>((v >> shift) & 0xFF));
      }
  }

  // _set_xmp_metadata for text: a leading U+FEFF dropped, then encoded as the text declares (UTF-8 without a
  // declaration); text that is not UTF-8, an encoding that cannot hold it, or any other name is refused.
  inline std::string encode(std::string_view utf8)
  {
    std::u32string t;
    const auto* data = reinterpret_cast<const utf8proc_uint8_t*>(utf8.data());
    for(std::size_t at = 0; at < utf8.size();)
      {
        utf8proc_int32_t c = 0;
        const auto n = utf8proc_iterate(data + at, static_cast<utf8proc_ssize_t>(utf8.size() - at), &c);
        if(n <= 0) { throw refused("the XMP text is not UTF-8"); }
        t.push_back(static_cast<char32_t>(c));
        at += static_cast<std::size_t>(n);
      }
    if(not t.empty() and t.front() == 0xFEFF) { t.erase(0, 1); }
    codec c = codec::utf8;
    if(const auto name = declared_name(t))
      {
        const auto known = codec_of(*name);
        if(not known)
          {
            std::string shown;
            for(const char32_t x : *name) { put(shown, x); }
            throw refused("the XMP text declares an encoding docling-pdf cannot write: " + shown);
          }
        c = *known;
      }
    std::string out;
    const bool be = c == codec::utf16be or c == codec::utf32be;
    if(c == codec::utf16) { out = "\xFF\xFE"; }                                      // Python: BOM, little-endian
    if(c == codec::utf32) { out = std::string("\xFF\xFE\x00\x00", 4); }
    for(const char32_t x : t)
      {
        switch(c)
          {
          case codec::utf8: put(out, x); break;
          case codec::utf16:
          case codec::utf16le:
          case codec::utf16be:
            if(x < 0x10000) { put_unit(out, x, 2, be); }
            else
              {
                put_unit(out, 0xD800 + ((x - 0x10000) >> 10), 2, be);
                put_unit(out, 0xDC00 + ((x - 0x10000) & 0x3FF), 2, be);
              }
            break;
          case codec::utf32:
          case codec::utf32le:
          case codec::utf32be: put_unit(out, x, 4, be); break;
          case codec::latin1:
          case codec::ascii:
            if(x >= (c == codec::latin1 ? 0x100u : 0x80u))
              {
                throw refused(std::string("the XMP text has a character its declared encoding (")
                              + (c == codec::latin1 ? "ISO-8859-1" : "ASCII") + ") cannot hold");
              }
            out.push_back(static_cast<char>(x));
            break;
          }
      }
    return out;
  }
}

#endif
