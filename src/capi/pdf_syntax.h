//-*-C++-*-

// A JSON dictionary as PDF syntax (4f.2, b9; docs/api/schemas/pdf-dictionary.v1.schema.json): a rule-for-rule
// port of docling_pdf/_pdf_document.py's _pdf_syntax, _pdf_name and _PDF_TEXT_KEYS, on the value json.loads
// gives for the text. Numbers are written without the C locale (std::to_chars, std::to_string).

#ifndef DPDF_PDF_SYNTAX_H
#define DPDF_PDF_SYNTAX_H

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <parse/utils/numeric.h>

namespace dpdf_syntax
{
  // What the converter refuses (Python's ValueError, TypeError, json's JSONDecodeError): INVALID_ARGUMENT.
  struct refused : std::invalid_argument
  {
    using std::invalid_argument::invalid_argument;
  };

  using json = nlohmann::ordered_json; // Python's dict keeps the order of the text (a repeated key: the last value)

  // The nesting qpdf's parser keeps (its parser_max_nesting, 499); a deeper text is refused here, before the
  // converter's recursion (Python's json.loads stops near its recursion limit instead).
  constexpr std::size_t max_depth = 499;

  // A DOM builder for nlohmann's SAX parser (its public interface; no detail:: class), except that an integer too
  // large for 64 bits keeps its digits, as Python's int does: it is stored as a binary value, which JSON never gives.
  class sax
  {
    json& root;
    std::vector<json*> open; // the containers being filled
    json* slot = nullptr;    // the member the next value goes to, after its key

    json* place(json value);
    bool start(json container);

  public:
    explicit sax(json& result);
    bool null();
    bool boolean(bool v);
    bool number_integer(json::number_integer_t v);
    bool number_unsigned(json::number_unsigned_t v);
    bool number_float(json::number_float_t v, const json::string_t& raw);
    bool string(json::string_t& v);
    bool binary(json::binary_t& v);
    bool start_object(std::size_t);
    bool key(json::string_t& k);
    bool end_object();
    bool start_array(std::size_t);
    bool end_array();
    template<typename Exception>
    bool parse_error(std::size_t, const std::string&, const Exception& e);
  };

  inline json* sax::place(json value)
  {
    if(open.empty()) { root = std::move(value); return &root; }
    if(open.back()->is_array())
      {
        open.back()->push_back(std::move(value));
        return &open.back()->back();
      }
    *slot = std::move(value);
    return slot;
  }

  inline bool sax::start(json container)
  {
    if(open.size() >= max_depth) { throw refused("the dictionary nests deeper than 499 levels"); }
    open.push_back(place(std::move(container)));
    return true;
  }

  inline sax::sax(json& result) : root(result)
  {
  }

  inline bool sax::null()
  {
    place(nullptr);
    return true;
  }

  inline bool sax::boolean(bool v)
  {
    place(v);
    return true;
  }

  inline bool sax::number_integer(json::number_integer_t v)
  {
    place(v);
    return true;
  }

  inline bool sax::number_unsigned(json::number_unsigned_t v)
  {
    place(v);
    return true;
  }

  inline bool sax::number_float(json::number_float_t v, const json::string_t& raw)
  {
    if(raw.find_first_of(".eE") == std::string::npos) { place(json::binary(std::vector<std::uint8_t>(raw.begin(), raw.end()))); }
    else { place(v); }
    return true;
  }

  inline bool sax::string(json::string_t& v)
  {
    place(v);
    return true;
  }

  inline bool sax::binary(json::binary_t& v)
  {
    place(json::binary(v));
    return true;
  }

  inline bool sax::start_object(std::size_t)
  {
    return start(json::object());
  }

  inline bool sax::key(json::string_t& k)
  {
    slot = &(*open.back())[k]; // a repeated key: its first place, the last value (Python's dict)
    return true;
  }

  inline bool sax::end_object()
  {
    open.pop_back();
    return true;
  }

  inline bool sax::start_array(std::size_t)
  {
    return start(json::array());
  }

  inline bool sax::end_array()
  {
    open.pop_back();
    return true;
  }

  template<typename Exception>
  bool sax::parse_error(std::size_t, const std::string&, const Exception& e)
  {
    throw refused(std::string("not JSON text: ") + e.what());
  }

  inline const std::set<std::string>& text_keys() // _PDF_TEXT_KEYS
  {
    static const std::set<std::string> keys = {"Contents", "URI", "T", "TU", "TM", "Subj", "RC", "M", "NM", "DA",
                                               "DS", "JS", "Lang", "F", "UF", "Desc", "Reason", "ContactInfo",
                                               "Location"};
    return keys;
  }

  // _pdf_name: a PDF name with its slash; bytes outside the regular characters as #xx (ISO 32000-1, 7.3.5).
  inline std::string name(std::string_view text)
  {
    const std::string_view body = text.starts_with('/') ? text.substr(1) : text;
    if(body.empty()) { throw refused("a PDF name must not be empty"); }
    static const char hex[] = "0123456789abcdef";
    std::string out = "/";
    for(const char c : body)
      {
        const auto byte = static_cast<unsigned char>(c);
        if(byte >= 0x21 and byte <= 0x7E and std::string_view("#/()<>[]{}%").find(c) == std::string_view::npos)
          {
            out.push_back(c);
          }
        else
          {
            out += {'#', hex[byte >> 4], hex[byte & 15]};
          }
      }
    return out;
  }

  // f"{value:.6f}".rstrip("0").rstrip(".") or "0"
  inline std::string real(double value)
  {
    if(not std::isfinite(value)) { throw refused("a PDF number must be finite"); }
    char buffer[400]; // DBL_MAX has 309 digits before the point
    const auto end = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::fixed, 6).ptr;
    std::string text(buffer, end);
    text.erase(text.find_last_not_of('0') + 1);
    if(text.ends_with('.')) { text.pop_back(); }
    return text.empty() ? "0" : text;
  }

  // A PDF string as hexadecimal: the ASCII bytes, else UTF-16BE with its byte order mark (ISO 32000-1, 7.9.2.2).
  // `text` is valid UTF-8 (the JSON parser checked it).
  inline std::string string(const std::string& text)
  {
    static const char hex[] = "0123456789abcdef";
    std::string out = "<";
    const auto put = [&](unsigned value) { out += {hex[(value >> 4) & 15], hex[value & 15]}; };
    const bool ascii = std::all_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
    if(ascii)
      {
        for(const char c : text) { put(static_cast<unsigned char>(c)); }
        return out + ">";
      }
    put(0xFE), put(0xFF);
    const auto unit = [&](unsigned u) { put(u >> 8), put(u); };
    for(std::size_t i = 0; i < text.size();)
      {
        const auto lead = static_cast<unsigned char>(text[i]);
        const int extra = lead < 0x80 ? 0 : lead < 0xE0 ? 1 : lead < 0xF0 ? 2 : 3;
        char32_t c = extra == 0 ? lead : lead & (0x3F >> extra);
        for(int k = 1; k <= extra; ++k) { c = (c << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F); }
        i += extra + 1;
        if(c >= 0x10000) { unit(0xD800 + ((c - 0x10000) >> 10)), unit(0xDC00 + ((c - 0x10000) & 0x3FF)); }
        else { unit(c); }
      }
    return out + ">";
  }

  // _pdf_syntax(value, key=key)
  inline std::string syntax(const json& value, const std::string& key = "")
  {
    switch(value.type())
      {
      case json::value_t::null: return "null";
      case json::value_t::boolean: return value.get<bool>() ? "true" : "false";
      case json::value_t::number_integer: return std::to_string(value.get<json::number_integer_t>());
      case json::value_t::number_unsigned: return std::to_string(value.get<json::number_unsigned_t>());
      case json::value_t::binary: return std::string(value.get_binary().begin(), value.get_binary().end());
      case json::value_t::number_float: return real(value.get<double>());
      case json::value_t::string:
        {
          const auto& text = value.get_ref<const std::string&>();
          if(text.starts_with('/') and text_keys().count(key) == 0) { return name(text); }
          return string(text);
        }
      case json::value_t::array:
        {
          std::string out = "[";
          for(std::size_t i = 0; i < value.size(); ++i) { out += (i ? " " : "") + syntax(value[i]); }
          return out + "]";
        }
      case json::value_t::object:
        {
          std::string items;
          bool first = true;
          for(const auto& [k, item] : value.items())
            {
              items += (first ? "" : " ") + name(k) + " " + syntax(item, k.starts_with('/') ? k.substr(1) : k);
              first = false;
            }
          return "<< " + items + " >>";
        }
      default: throw refused("cannot write this value as a PDF object");
      }
  }

  // The JSON text of a dictionary (a JSON object) as PDF syntax.
  inline std::string dictionary(std::string_view text)
  {
    // nlohmann_json before 3.12 reads LC_NUMERIC: in a comma locale its raw text of 20.5 was "20,5" (B152)
    utils::numeric::c_numeric_locale_scope c_numeric_locale;
    json value;
    sax builder(value);
    json::sax_parse(text, &builder);
    if(not value.is_object()) { throw refused("a PDF dictionary is a JSON object"); }
    return syntax(value);
  }
}

#endif
