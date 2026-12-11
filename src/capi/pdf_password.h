//-*-C++-*-

// Password preparation for the PDF Standard security handler (L110): a port of
// docling_pdf/_pdf_password.py, rule for rule. Text is UTF-8; bytes are never prepared.

#ifndef DPDF_PDF_PASSWORD_H
#define DPDF_PDF_PASSWORD_H

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <utf8proc.h>

#include "stringprep_tables.h"

namespace dpdf_password
{
  // What text cannot be: the C layer reports it as DPDF_ERR_INVALID_ARGUMENT.
  struct refused : std::invalid_argument
  {
    using std::invalid_argument::invalid_argument;
  };

  template<std::size_t N>
  bool in(const dpdf_stringprep::range (&table)[N], char32_t c)
  {
    const auto* after = std::upper_bound(std::begin(table), std::end(table), c,
                                         [](char32_t value, const auto& r) { return value < r.first; });
    return after != std::begin(table) and c <= std::prev(after)->last;
  }

  inline std::u32string code_points(std::string_view utf8)
  {
    std::u32string result;
    const auto* data = reinterpret_cast<const utf8proc_uint8_t*>(utf8.data());
    for(std::size_t at = 0; at < utf8.size();)
      {
        utf8proc_int32_t c = 0;
        const auto n = utf8proc_iterate(data + at, static_cast<utf8proc_ssize_t>(utf8.size() - at), &c);
        if(n <= 0) { throw refused("a text password must be UTF-8"); }
        result.push_back(static_cast<char32_t>(c));
        at += static_cast<std::size_t>(n);
      }
    return result;
  }

  inline std::string utf8(std::u32string_view text)
  {
    std::string result;
    utf8proc_uint8_t buffer[4];
    for(const char32_t c : text)
      {
        const auto n = utf8proc_encode_char(static_cast<utf8proc_int32_t>(c), buffer);
        result.append(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(n));
      }
    return result;
  }

  // Python's unicodedata.normalize("NFKC"), at utf8proc's Unicode version (B47).
  inline std::u32string nfkc(std::u32string_view text)
  {
    const std::string input = utf8(text);
    utf8proc_uint8_t* output = nullptr;
    const auto options = static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_COMPAT);
    const auto n = utf8proc_map(reinterpret_cast<const utf8proc_uint8_t*>(input.data()),
                                static_cast<utf8proc_ssize_t>(input.size()), &output, options);
    if(n < 0) { throw std::runtime_error(utf8proc_errmsg(n)); } // valid UTF-8 in: only allocation fails
    const std::string normalized(reinterpret_cast<const char*>(output), static_cast<std::size_t>(n));
    std::free(output);
    return code_points(normalized);
  }

  inline bool prohibited(char32_t c)
  {
    using namespace dpdf_stringprep;
    return in(table_a_1, c) or in(table_c_1_2, c) or in(table_c_2_1, c) or in(table_c_2_2, c)
           or in(table_c_3, c) or in(table_c_4, c) or in(table_c_5, c) or in(table_c_6, c) or in(table_c_7, c)
           or in(table_c_8, c) or in(table_c_9, c);
  }

  // RFC 4013 with the permissive fallback of pypdf: text that SASLprep refuses is used unprepared.
  inline std::u32string saslprep(const std::u32string& text)
  {
    using namespace dpdf_stringprep;
    std::u32string mapped;
    for(const char32_t c : text)
      {
        if(not in(table_b_1, c)) { mapped.push_back(in(table_c_1_2, c) ? U' ' : c); }
      }
    const std::u32string normalized = nfkc(mapped);
    if(std::any_of(normalized.begin(), normalized.end(), prohibited)) { return text; }
    const auto rtl = [](char32_t c) { return in(table_d_1, c); };
    if(std::any_of(normalized.begin(), normalized.end(), rtl)
       and (std::any_of(normalized.begin(), normalized.end(), [](char32_t c) { return in(table_d_2, c); })
            or not rtl(normalized.front()) or not rtl(normalized.back())))
      {
        return text;
      }
    return normalized;
  }

  inline std::string no_nul(std::string data)
  {
    if(data.find('\0') != std::string::npos) { throw refused("the PDF password API cannot represent a NUL byte"); }
    return data;
  }

  // AES-256 revisions: SASLprep and UTF-8; earlier revisions: Latin-1, else UTF-8 (B48).
  inline std::string encoded(std::string_view text, bool aes256)
  {
    const std::u32string points = code_points(text);
    if(aes256) { return no_nul(utf8(saslprep(points))); }
    if(std::all_of(points.begin(), points.end(), [](char32_t c) { return c < 0x100; }))
      {
        return no_nul(std::string(points.begin(), points.end()));
      }
    return no_nul(std::string(text));
  }

  // The bytes an output password is written with (_pdf_password.output_password).
  inline std::string output_password(std::string_view password, bool text, bool aes256)
  {
    return text ? encoded(password, aes256) : no_nul(std::string(password));
  }

  // The passwords to open a document with, in order (_pdf_password.input_passwords): the revision is
  // unknown until it opens, so non-ASCII text also tries the legacy encoding and raw UTF-8.
  inline std::pair<std::string, std::vector<std::string>> input_passwords(std::string_view password, bool text)
  {
    std::string primary = output_password(password, text, true);
    std::vector<std::string> alternatives;
    if(not text or std::all_of(password.begin(), password.end(), [](char c) { return (c & 0x80) == 0; }))
      {
        return {primary, alternatives};
      }
    for(std::string candidate : {encoded(password, false), std::string(password)})
      {
        if(candidate != primary and std::find(alternatives.begin(), alternatives.end(), candidate) == alternatives.end())
          {
            alternatives.push_back(std::move(candidate));
          }
      }
    return {primary, alternatives};
  }
}

#endif
