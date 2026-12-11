// SPDX-License-Identifier: MIT
// The CLI's table writers (scoping review/cli-scoping.md §1.7, §2.5): TSV and JSON lines by the API's field names.

#ifndef DOCLING_PDF_CLI_TABLES_H
#define DOCLING_PDF_CLI_TABLES_H

#include <docling_pdf.hpp>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace docling_pdf_cli
{
  namespace dp = docling_pdf;

  enum class FileType
  {
    tsv,
    jsonl,
  };

  // ---- values ---------------------------------------------------------------

  // The shortest text that reads back as the same double; NaN and the infinities are nan/inf/-inf in TSV, null in JSON.
  inline void put_number(std::string& out, double v, FileType type)
  {
    if(not std::isfinite(v))
      {
        out += type == FileType::jsonl ? "null" : std::isnan(v) ? "nan" : v > 0 ? "inf" : "-inf";
        return;
      }
    char buffer[32];
    out.append(buffer, std::to_chars(buffer, buffer + sizeof buffer, v).ptr);
  }

  inline void put_integer(std::string& out, std::int64_t v)
  {
    char buffer[24];
    out.append(buffer, std::to_chars(buffer, buffer + sizeof buffer, v).ptr);
  }

  // TSV escapes \t, \n, \r and \\; JSON is a string with its escapes (UTF-8 passes through).
  inline void put_text(std::string& out, std::string_view s, FileType type)
  {
    if(type == FileType::jsonl) { out += '"'; }
    for(const char c : s)
      {
        switch(c)
          {
          case '\t': out += "\\t"; break;
          case '\n': out += "\\n"; break;
          case '\r': out += "\\r"; break;
          case '\\': out += "\\\\"; break;
          case '"': out += type == FileType::jsonl ? "\\\"" : "\""; break;
          default:
            if(type == FileType::jsonl and static_cast<unsigned char>(c) < 0x20)
              {
                static constexpr char hex[] = "0123456789abcdef";
                out += "\\u00";
                out += hex[(c >> 4) & 15];
                out += hex[c & 15];
              }
            else { out += c; }
          }
      }
    if(type == FileType::jsonl) { out += '"'; }
  }

  // A span of doubles: a comma list in TSV, an array in JSON.
  inline void put_numbers(std::string& out, std::span<const double> values, FileType type)
  {
    if(type == FileType::jsonl) { out += '['; }
    for(std::size_t i = 0; i < values.size(); ++i)
      {
        if(i > 0) { out += ','; }
        put_number(out, values[i], type);
      }
    if(type == FileType::jsonl) { out += ']'; }
  }

  inline void put_key(std::string& out, std::string_view name)
  {
    put_text(out, name, FileType::jsonl);
    out += ':';
  }

  // ---- the tables' fields (spec §8, in the spec's order) ---------------------

  inline const std::map<std::string, int, std::less<>>& table_kinds()
  {
    static const std::map<std::string, int, std::less<>> kinds = {
      {"char_cells", DPDF_TABLE_CHAR_CELLS}, {"word_cells", DPDF_TABLE_WORD_CELLS}, {"line_cells", DPDF_TABLE_LINE_CELLS},
      {"shapes", DPDF_TABLE_SHAPES},         {"images", DPDF_TABLE_IMAGES},         {"widgets", DPDF_TABLE_WIDGETS},
      {"hyperlinks", DPDF_TABLE_HYPERLINKS}, {"annotations", DPDF_TABLE_ANNOTATIONS}, {"timings", DPDF_TABLE_TIMINGS},
    };
    return kinds;
  }

  inline const std::vector<std::string>& table_fields(int kind)
  {
    static const std::vector<std::string> box = {"x0", "y0", "x1", "y1"};
    static const auto join = [](std::initializer_list<std::vector<std::string>> parts) {
      std::vector<std::string> all;
      for(const auto& p : parts) { all.insert(all.end(), p.begin(), p.end()); }
      return all;
    };
    static const std::vector<std::string> destination = {"has_page", "page", "kind", "has_point", "x", "y",
                                                         "page_width", "page_height", "arguments"};
    static const std::map<int, std::vector<std::string>> fields = {
      {DPDF_TABLE_CHAR_CELLS,
       join({{"r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3", "rendering_mode", "left_to_right", "text"},
             box,
             {"space_width", "font_name", "font_key", "widget", "has_clip_bbox", "clip_x0", "clip_y0", "clip_x1",
              "clip_y1", "mcid", "artifact_type", "artifact_subtype", "visibility"}})},
      {DPDF_TABLE_SHAPES,
       join({{"x", "y"}, box,
             {"has_graphics_state", "line_width", "miter_limit", "dash_phase", "flatness", "line_cap", "line_join",
              "dash_array", "rgb_stroking_r", "rgb_stroking_g", "rgb_stroking_b", "rgb_filling_r", "rgb_filling_g",
              "rgb_filling_b"}})},
      {DPDF_TABLE_IMAGES,
       join({box, {"is_visible", "has_visible_bbox", "visible_x0", "visible_y0", "visible_x1", "visible_y1", "image_width",
                   "image_height"}})},
      {DPDF_TABLE_WIDGETS,
       join({box, {"text", "description", "field_name", "field_type", "field_flags", "appearance_state", "annotation"}})},
      {DPDF_TABLE_HYPERLINKS, join({box, {"uri", "annotation"}})},
      {DPDF_TABLE_ANNOTATIONS, join({{"index", "subtype", "rect_x0", "rect_y0", "rect_x1", "rect_y1"}, box})},
      {DPDF_TABLE_TIMINGS, {"step", "seconds"}},
      {DPDF_TABLE_OUTLINE, join({{"title", "level"}, destination, {"url", "open", "object"}})},
      {DPDF_TABLE_INFO, {"key", "value"}},
      {DPDF_TABLE_NAMED_DESTINATIONS, join({{"name"}, destination})},
      {DPDF_TABLE_OPEN_DESTINATION, destination},
      {DPDF_TABLE_ATTACHMENTS,
       {"name", "filename", "description", "mime_type", "creation_date", "modification_date", "file_size"}},
      {DPDF_TABLE_SCRIPTS, {"name", "script"}},
    };
    static const std::map<int, std::vector<std::string>> with_cells = [] {
      auto m = fields;
      m[DPDF_TABLE_WORD_CELLS] = m[DPDF_TABLE_LINE_CELLS] = m[DPDF_TABLE_CHAR_CELLS];
      return m;
    }();
    return with_cells.at(kind);
  }

  // ---- rows -----------------------------------------------------------------

  // The columns of one table, read once; each value by the dtype the descriptor gives.
  class Columns
  {
  public:
    Columns(const dp::Table& table, const std::vector<std::string>& fields): table_(table), names_(fields)
    {
      rows_ = table_.size();
      for(const std::string& f : fields)
        {
          dpdf_column_t d{};
          dpdf_error_t* err = nullptr;
          dp::detail::check(dpdf_table_column(table_.raw(), f.c_str(), &d, &err), err);
          columns_.push_back(d);
        }
    }

    std::size_t rows() const { return rows_; }
    std::size_t size() const { return columns_.size(); }

    // Row i's values, tab-separated (TSV) or as object members "name":value (JSON); no newline, no braces.
    void put_row(std::string& out, std::size_t i, FileType type) const
    {
      for(std::size_t c = 0; c < columns_.size(); ++c)
        {
          if(c > 0) { out += type == FileType::tsv ? '\t' : ','; }
          if(type == FileType::jsonl) { put_key(out, names_[c]); }
          put_value(out, columns_[c], i, type);
        }
    }

  private:
    struct RawTable : dp::Table
    {
      explicit RawTable(const dp::Table& t): dp::Table(t) {}
      const dpdf_table_t* raw() const { return get(); }
    };

    static void put_value(std::string& out, const dpdf_column_t& d, std::size_t i, FileType type)
    {
      const char* at = static_cast<const char*>(d.data) + static_cast<std::int64_t>(i) * d.stride;
      switch(d.dtype)
        {
        case DPDF_DTYPE_F64: put_number(out, *reinterpret_cast<const double*>(at), type); break;
        case DPDF_DTYPE_I32: put_integer(out, *reinterpret_cast<const std::int32_t*>(at)); break;
        case DPDF_DTYPE_I64: put_integer(out, *reinterpret_cast<const std::int64_t*>(at)); break;
        case DPDF_DTYPE_U8: // flags: 0/1 as the column holds them in TSV, true/false in JSON (§2.5)
          {
            const auto v = *reinterpret_cast<const std::uint8_t*>(at);
            if(type == FileType::jsonl) { out += v ? "true" : "false"; }
            else { put_integer(out, v); }
            break;
          }
        case DPDF_DTYPE_SPAN_UTF8:
          {
            const auto& s = *reinterpret_cast<const dpdf_span_t*>(at);
            put_text(out, {static_cast<const char*>(s.data), static_cast<std::size_t>(s.length)}, type);
            break;
          }
        case DPDF_DTYPE_SPAN_F64:
          {
            const auto& s = *reinterpret_cast<const dpdf_span_t*>(at);
            put_numbers(out, {static_cast<const double*>(s.data), static_cast<std::size_t>(s.length)}, type);
            break;
          }
        default: throw dp::InternalError("unknown column dtype " + std::to_string(d.dtype));
        }
    }

    RawTable table_;
    std::vector<std::string> names_;
    std::vector<dpdf_column_t> columns_;
    std::size_t rows_ = 0;
  };

  // The header row of a TSV file: page_number (when given) and the field names.
  inline std::string tsv_header(const std::vector<std::string>& fields, bool page_number)
  {
    std::string out = page_number ? "page_number" : "";
    for(std::size_t i = 0; i < fields.size(); ++i)
      {
        if(page_number or i > 0) { out += '\t'; }
        put_text(out, fields[i], FileType::tsv);
      }
    return out + '\n';
  }

  // One page's rows of a flat table: a page_number column first, one line per row.
  inline void put_page_rows(std::string& out, const Columns& columns, int page_number, FileType type)
  {
    for(std::size_t i = 0; i < columns.rows(); ++i)
      {
        if(type == FileType::jsonl) { out += "{\"page_number\":"; }
        put_integer(out, page_number);
        if(columns.size() > 0) { out += type == FileType::tsv ? '\t' : ','; } // --fields page_number: no other column
        columns.put_row(out, i, type);
        out += type == FileType::jsonl ? "}\n" : "\n";
      }
  }

  // A JSON array of row objects (info's tables; the page JSON's sections).
  inline void put_json_rows(std::string& out, const Columns& columns)
  {
    out += '[';
    for(std::size_t i = 0; i < columns.rows(); ++i)
      {
        out += i > 0 ? ",{" : "{";
        columns.put_row(out, i, FileType::jsonl);
        out += '}';
      }
    out += ']';
  }
}

#endif
