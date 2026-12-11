//-*-C++-*-
// SPDX-License-Identifier: MIT

#include <docling_pdf.hpp>

// The one internal header: its timing-key filter and tree printout format the detail timings.
// It needs timer.h first (a class it defines), which logs through loguru.
#define LOGURU_WITH_STREAMS 1
#include <loguru.hpp>
#include "../src/parse/utils/timer.h"
#include "../src/parse/utils/pdf_timings.h"

// NOTE: json.hpp must be included *before* cxxopts.hpp.
// See https://github.com/docling-project/docling-parse/pull/248 for details.
#include <nlohmann/json.hpp>
#include <cxxopts.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
  namespace dp = docling_pdf;
  using clock_type = std::chrono::steady_clock;

  enum class run_mode
  {
    parse_without_bitmaps,
    parse_with_bitmaps,
    render,
    default_mode,
    all,
  };

  struct scheduled_doc
  {
    std::filesystem::path path;
    int total_pages = 0;
    std::vector<int> pages;
  };

  struct page_timings
  {
    double total_s = 0.0;
    double make_page_decoder_s = 0.0;
    double decode_page_s = 0.0;
    double create_word_cells_s = 0.0;
    double create_line_cells_s = 0.0;
    double render_page_s = 0.0;
    double get_canvas_s = 0.0;
    double save_png_s = 0.0;
    double collect_detail_s = 0.0;
    double worker_queue_wait_s = 0.0;
    double consumer_wait_s = 0.0;
  };

  struct page_result
  {
    std::string doc_key;
    int page_number = 0;
    bool success = false;
    std::string error_message;
    page_timings timings;
    std::unordered_map<std::string, double> detail_timings;
  };

  struct benchmark_result
  {
    int threads = 0;
    double wall_time_s = 0.0;
    int errors = 0;
  };

  struct cli_options
  {
    std::filesystem::path input;
    run_mode mode = run_mode::default_mode;
    bool recursive = false;
    std::optional<int> max_pages = std::nullopt;
    int max_concurrent_results = 32;
    std::vector<int> threads{1, 2, 4, 8, 12, 16};
    float scale = 2.0f;
    std::int64_t glyph_bbox_cache_capacity = 65536;
    bool enable_timing = false;
    bool suppress_config = false;
    bool suppress_timings = false;
    std::filesystem::path timing_csv = "timing-cpp.csv";
    std::string loglevel = "fatal";
  };

  void set_loglevel(std::string level)
  {
    std::transform(level.begin(), level.end(), level.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    dp::LogLevel value = dp::LogLevel::error;
    if(level == "info") { value = dp::LogLevel::info; }
    else if(level == "warning" or level == "warn") { value = dp::LogLevel::warning; }
    else if(level == "fatal") { value = dp::LogLevel::fatal; }
    dp::set_log_level(value);
  }

  std::string mode_to_string(run_mode mode)
  {
    switch(mode)
      {
      case run_mode::parse_without_bitmaps: return "parse-without-bitmaps";
      case run_mode::parse_with_bitmaps: return "parse-with-bitmaps";
      case run_mode::render: return "render";
      case run_mode::default_mode: return "default";
      case run_mode::all: return "all";
      }
    return "default";
  }

  std::vector<int> parse_thread_counts(const std::string& raw)
  {
    std::vector<int> values;
    std::stringstream ss(raw);
    std::string token;

    while(std::getline(ss, token, ','))
      {
        if(token.empty())
          {
            continue;
          }

        int value = std::stoi(token);
        if(value <= 0)
          {
            throw std::runtime_error("--threads must contain positive integers");
          }
        values.push_back(value);
      }

    if(values.empty())
      {
        throw std::runtime_error("--threads must contain at least one value");
      }

    return values;
  }

  bool parse_bool(const std::string& raw)
  {
    std::string value = raw;
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    if(value == "1" or value == "true" or value == "yes" or value == "on")
      {
        return true;
      }
    if(value == "0" or value == "false" or value == "no" or value == "off")
      {
        return false;
      }

    throw std::runtime_error("expected boolean value, got: " + raw);
  }

  std::string format_duration(double seconds)
  {
    return std::to_string(static_cast<int>(seconds));
  }

  class progress_bar
  {
  public:
    progress_bar(std::string label, int total):
      label_(std::move(label)),
      total_(std::max(0, total)),
      start_(clock_type::now()),
      last_draw_(start_)
    {
      draw(0, true);
    }

    void update(int current)
    {
      current_ = std::min(std::max(0, current), total_);
      const auto now = clock_type::now();
      const double since_last_draw =
        std::chrono::duration<double>(now - last_draw_).count();
      if(current_ == total_ or since_last_draw >= 0.1)
        {
          draw(current_, false);
          last_draw_ = now;
        }
    }

    void finish()
    {
      draw(current_, true);
      std::cerr << "\n";
    }

  private:
    void draw(int current, bool force)
    {
      if(total_ <= 0 and not force)
        {
          return;
        }

      const double fraction = total_ > 0
        ? static_cast<double>(current) / static_cast<double>(total_) : 1.0;
      const double elapsed =
        std::chrono::duration<double>(clock_type::now() - start_).count();
      const double rate = elapsed > 0.0
        ? static_cast<double>(current) / elapsed : 0.0;
      const double total = (current > 0 and total_ > current)
        ? elapsed * (static_cast<double>(total_) / static_cast<double>(current))
        : 0.0;

      std::ostringstream suffix;
      suffix << "] "
             << current << "/" << total_ << " "
             << std::fixed << std::setprecision(1) << (fraction * 100.0)
             << "% "
             << std::fixed << std::setprecision(1) << rate << "/s "
             << "elapsed: " << format_duration(elapsed) << " [sec]"
             << " total: " << format_duration(total) << " [sec]";
      const std::string suffix_text = suffix.str();

      const std::string prefix = label_ + ": [";
      const int available = 100
        - static_cast<int>(prefix.size())
        - static_cast<int>(suffix_text.size());
      const int width = std::max(0, std::min(40, available));
      const int filled = std::min(width, static_cast<int>(fraction * width));

      std::ostringstream line;
      line << prefix;
      for(int i = 0; i < width; ++i)
        {
          line << (i < filled ? '#' : '-');
        }
      line << suffix_text;

      std::cerr << "\r\033[K" << line.str() << std::flush;
    }

  private:
    std::string label_;
    int total_ = 0;
    int current_ = 0;
    clock_type::time_point start_;
    clock_type::time_point last_draw_;
  };

  // The CLI's decode flags. The defaults are this benchmark's (Docling's settings), not the SDK's.
  struct decode_flags
  {
    dp::PageBoundary page_boundary = dp::PageBoundary::crop;
    bool remove_duplicate_cells = true;
    bool keep_char_cells = true;
    bool keep_shapes = false;
    bool keep_bitmaps = false; // the mode decides (below), as it always did
    bool create_word_cells = false;
    bool create_line_cells = false;
    bool keep_glyphs = false;
    bool detect_occluded_text = true;
    std::optional<int> max_num_lines;   // -1 on the command line: no cap
    std::optional<int> max_num_bitmaps;
  };

  // Docling's setting; the Python replay has no route to it (B57), so the drivers differ here.
  constexpr int release_native_memory_every_n_pages = 128;

  // What a mode's pages are decoded with: the CLI values plus what the mode requires.
  // Both the printed table and the benchmark use this result.
  dp::DecodeOptions decode_options(run_mode mode, const decode_flags& flags,
                                   const dp::RenderConfig& render_config)
  {
    const bool render = (mode == run_mode::render);
    const bool parse_with_bitmaps = (mode == run_mode::parse_with_bitmaps);

    dp::DecodeOptions options;
    options.page_boundary = flags.page_boundary;
    options.remove_duplicate_cells = flags.remove_duplicate_cells;
    options.keep_char_cells = flags.keep_char_cells;
    options.create_word_cells = flags.create_word_cells;
    options.create_line_cells = flags.create_line_cells;
    options.keep_glyphs = flags.keep_glyphs;
    options.detect_occluded_text = flags.detect_occluded_text;
    options.max_num_lines = flags.max_num_lines;
    options.max_num_bitmaps = flags.max_num_bitmaps;
    options.keep_shapes = render or flags.keep_shapes;
    // without keep_bitmaps the renderer has no bitmaps to iterate over
    options.keep_bitmaps = render or parse_with_bitmaps;
    // the one switch that decodes the image samples without a render
    options.keep_image_bytes = parse_with_bitmaps;
    if(render)
      {
        // The library then extracts the font programs and the image samples and sizes the
        // samples for the scale, as for any eager render.
        options.renderable = true;
        options.eager = render_config;
      }
    return options;
  }

  template<typename value_type>
  void print_row(std::ostream& out, const char* name, const value_type& value)
  {
    out << std::left << std::setw(48) << name << value << std::right << "\n";
  }

  void print_decode_options(std::ostream& out, const dp::DecodeOptions& o)
  {
    out << std::boolalpha;
    print_row(out, "parameter", "value");
    out << std::string(64, '-') << "\n";
    print_row(out, "page_boundary", o.page_boundary == dp::PageBoundary::media ? "media_box" : "crop_box");
    print_row(out, "renderable", o.renderable);
    print_row(out, "keep_shapes", o.keep_shapes);
    print_row(out, "keep_bitmaps", o.keep_bitmaps);
    print_row(out, "keep_clips", o.keep_clips);
    print_row(out, "keep_char_cells", o.keep_char_cells);
    print_row(out, "create_word_cells", o.create_word_cells);
    print_row(out, "create_line_cells", o.create_line_cells);
    print_row(out, "keep_glyphs", o.keep_glyphs);
    print_row(out, "char_normalization", o.char_normalization);
    print_row(out, "apply_actual_text", o.apply_actual_text);
    print_row(out, "detect_occluded_text", o.detect_occluded_text);
    print_row(out, "remove_duplicate_cells", o.remove_duplicate_cells);
    print_row(out, "min_visible_clip_extent", o.min_visible_clip_extent);
    print_row(out, "keep_image_bytes", o.keep_image_bytes);
    print_row(out, "max_num_lines", o.max_num_lines.value_or(-1));
    print_row(out, "max_num_bitmaps", o.max_num_bitmaps.value_or(-1));
    print_row(out, "release_native_memory_every_n_pages", release_native_memory_every_n_pages);
    out << std::noboolalpha;
  }

  void print_render_config(std::ostream& out, const dp::RenderConfig& c)
  {
    out << std::boolalpha;
    print_row(out, "parameter", "value");
    out << std::string(64, '-') << "\n";
    print_row(out, "scale", c.scale.value_or(1.0));
    print_row(out, "render_text", c.render_text);
    print_row(out, "render_shapes", c.render_shapes);
    print_row(out, "render_shadings", c.render_shadings);
    print_row(out, "render_non_rect_clip_masks", c.render_non_rect_clip_masks);
    print_row(out, "render_soft_masks", c.render_soft_masks);
    print_row(out, "min_stroke_width", c.min_stroke_width);
    print_row(out, "resolve_fonts", c.resolve_fonts);
    print_row(out, "use_embedded_fonts", c.use_embedded_fonts);
    print_row(out, "font_similarity_cutoff", c.font_similarity_cutoff);
    print_row(out, "fit_glyph_bbox_to_target", c.fit_glyph_bbox_to_target);
    print_row(out, "draw_text_bbox", c.draw_text_bbox);
    print_row(out, "draw_text_basepoint", c.draw_text_basepoint);
    print_row(out, "display_widgets", c.display_widgets);
    print_row(out, "glyph_bbox_cache_capacity", c.glyph_bbox_cache_capacity);
    out << std::noboolalpha;
  }

  std::vector<std::filesystem::path> find_pdfs(const std::filesystem::path& input,
                                               bool recursive)
  {
    std::vector<std::filesystem::path> result;

    if(std::filesystem::is_regular_file(input))
      {
        if(input.extension() == ".pdf")
          {
            result.push_back(input);
          }
        return result;
      }

    if(not std::filesystem::is_directory(input))
      {
        return result;
      }

    if(recursive)
      {
        for(const auto& entry : std::filesystem::recursive_directory_iterator(input))
          {
            if(entry.is_regular_file() and entry.path().extension() == ".pdf")
              {
                result.push_back(entry.path());
              }
          }
      }
    else
      {
        for(const auto& entry : std::filesystem::directory_iterator(input))
          {
            if(entry.is_regular_file() and entry.path().extension() == ".pdf")
              {
                result.push_back(entry.path());
              }
          }
      }

    std::sort(result.begin(), result.end());
    return result;
  }

  int count_pages(const std::filesystem::path& pdf_path)
  {
    const auto utf8 = pdf_path.u8string();
    try
      {
        return dp::page_count(dp::Source::from_file(std::string(utf8.begin(), utf8.end())));
      }
    catch(const dp::Error&) { return 0; } // a file that does not open (password, damaged) is skipped
  }

  std::vector<scheduled_doc> make_schedule(const std::vector<std::filesystem::path>& pdfs,
                                           std::optional<int> max_pages,
                                           int& total_pages)
  {
    std::vector<scheduled_doc> schedule;
    int remaining = max_pages.value_or(std::numeric_limits<int>::max());
    total_pages = 0;
    int counted = 0;
    progress_bar progress("counting pages", static_cast<int>(pdfs.size()));

    for(const auto& pdf_path : pdfs)
      {
        if(remaining <= 0)
          {
            break;
          }

        const int page_count = count_pages(pdf_path);
        ++counted;
        progress.update(counted);
        if(page_count <= 0)
          {
            continue;
          }

        const int selected = std::min(page_count, remaining);

        scheduled_doc doc;
        doc.path = pdf_path;
        doc.total_pages = page_count;
        doc.pages.reserve(static_cast<std::size_t>(selected));
        for(int page = 0; page < selected; ++page)
          {
            doc.pages.push_back(page);
          }

        schedule.push_back(std::move(doc));
        total_pages += selected;
        remaining -= selected;
      }

    progress.finish();
    return schedule;
  }

  // Read before a document's timer starts: disk I/O is not measured.
  std::string read_file(const std::filesystem::path& path)
  {
    std::ifstream in(path, std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if(not in.good() and not in.eof())
      {
        throw std::runtime_error("failed to read PDF: " + path.string());
      }
    return data;
  }

  std::string csv_escape(const std::string& value)
  {
    if(value.find_first_of(",\"\n") == std::string::npos)
      {
        return value;
      }

    std::string escaped = "\"";
    for(char c : value)
      {
        if(c == '"')
          {
            escaped += "\"\"";
          }
        else
          {
            escaped += c;
          }
      }
    escaped += "\"";
    return escaped;
  }

  struct timing_stage
  {
    const char* name;
    double page_timings::*value;
  };

  const std::vector<timing_stage>& timing_stages()
  {
    static const std::vector<timing_stage> stages = {
      {"total_s", &page_timings::total_s},
      {"make_page_decoder_s", &page_timings::make_page_decoder_s},
      {"decode_page_s", &page_timings::decode_page_s},
      {"create_word_cells_s", &page_timings::create_word_cells_s},
      {"create_line_cells_s", &page_timings::create_line_cells_s},
      {"render_page_s", &page_timings::render_page_s},
      {"get_canvas_s", &page_timings::get_canvas_s},
      {"save_png_s", &page_timings::save_png_s},
      {"collect_detail_s", &page_timings::collect_detail_s},
      {"worker_queue_wait_s", &page_timings::worker_queue_wait_s},
      {"consumer_wait_s", &page_timings::consumer_wait_s},
    };
    return stages;
  }

  // The page's TIMINGS steps: the stage columns, and with `detail` the static keys among them.
  // Runs on the consumer, inside the document timer but outside the worker's
  // page_total, so collect_detail_s stays 0.
  void read_timings(page_result& result, const dp::Page& page, bool detail)
  {
    static const std::unordered_map<std::string_view, double page_timings::*> stages = {
      {"page_total", &page_timings::total_s},
      {"make_page_decoder", &page_timings::make_page_decoder_s},
      {"decode_page", &page_timings::decode_page_s},
      {"create_word_cells", &page_timings::create_word_cells_s},
      {"create_line_cells", &page_timings::create_line_cells_s},
      {"render_page", &page_timings::render_page_s},
    };
    const auto table = page.timings();
    const auto step = table.step();
    const auto seconds = table.seconds();
    for(std::size_t i = 0; i < table.size(); ++i)
      {
        if(const auto stage = stages.find(step[i]); stage != stages.end())
          {
            result.timings.*(stage->second) = seconds[i];
          }
        // Keep a bounded vocabulary; omit dynamic per-font/resource names.
        const std::string key(step[i]);
        if(detail and pdflib::pdf_timings::is_static_key(key))
          {
            result.detail_timings[key] += seconds[i];
          }
      }
  }

  class timing_summary
  {
  public:
    void add(const page_result& result)
    {
      for(const auto& stage : timing_stages())
        {
          totals_.*(stage.value) += result.timings.*(stage.value);
        }
      for(const auto& item : result.detail_timings)
        {
          details_[item.first] += item.second;
        }
      auto& doc = documents_[result.doc_key];
      doc.worker_s += result.timings.total_s;
      ++doc.pages;
      if(not result.success) { ++doc.errors; }

      slowest_.push_back({result.doc_key, result.page_number,
                          result.timings.total_s, result.success});
      std::sort(slowest_.begin(), slowest_.end(), [](const auto& a, const auto& b) {
        return a.worker_s > b.worker_s;
      });
      if(slowest_.size() > 10) { slowest_.pop_back(); }
    }

    void add_csv_write(double seconds) { csv_write_s_ += seconds; }

    void print(int threads, double wall_s, std::ostream& out = std::cout) const
    {
      out << "\nTiming diagnostics (threads=" << threads << ", CSV schema 2)\n"
                << std::fixed << std::setprecision(6)
                << "  wall_s: " << wall_s << " (sum of document timers: parser construction,"
                << " load from memory through unload; includes consumption and CSV)\n"
                << "  Worker elapsed seconds summed across pages; not CPU seconds.\n"
                << "  total_s is the worker's page total (page_total); excludes queue wait.\n";
      for(const auto& stage : timing_stages())
        {
          if(stage.value != &page_timings::consumer_wait_s)
            {
              out << "  " << std::left << std::setw(30) << stage.name
                        << std::right << totals_.*(stage.value) << "\n";
            }
        }
      out << "  consumer_wait_s: " << totals_.consumer_wait_s << "\n"
                << "  consumer_csv_write_s: " << csv_write_s_ << "\n"
                << "  Queue waits include mutex acquisition and condition waiting;\n"
                << "  they overlap across threads and are not added to wall time.\n"
                << "\nNative detail worker-seconds (nested; do not sum parent/child rows):\n"
                << pdflib::pdf_timings::format_tree_table(details_);

      std::vector<std::pair<std::string, document_total>> docs(documents_.begin(),
                                                               documents_.end());
      std::sort(docs.begin(), docs.end(), [](const auto& a, const auto& b) {
        return a.second.worker_s > b.second.worker_s;
      });
      out << "\nTop documents by summed page worker elapsed (not document wall time):\n";
      for(std::size_t i = 0; i < std::min<std::size_t>(10, docs.size()); ++i)
        {
          out << "  " << docs[i].second.worker_s << " s  "
                    << docs[i].second.pages << " pages  "
                    << docs[i].second.errors << " errors  " << docs[i].first << "\n";
        }
      out << "Top pages by worker elapsed (1-based page numbers):\n";
      for(const auto& page : slowest_)
        {
          out << "  " << page.worker_s << " s  " << page.doc_key
                    << " page=" << page.page_number + 1
                    << " success=" << (page.success ? "true" : "false") << "\n";
        }
    }

  private:
    struct document_total
    {
      double worker_s = 0.0;
      int pages = 0;
      int errors = 0;
    };
    struct slow_page
    {
      std::string doc_key;
      int page_number;
      double worker_s;
      bool success;
    };
    page_timings totals_;
    std::unordered_map<std::string, double> details_;
    std::unordered_map<std::string, document_total> documents_;
    std::vector<slow_page> slowest_;
    double csv_write_s_ = 0.0;
  };

  class timing_csv_writer
  {
  public:
    timing_csv_writer(bool enabled, const std::filesystem::path& path):
      enabled_(enabled)
    {
      if(not enabled_)
        {
          return;
        }

      const bool write_header = (not std::filesystem::exists(path))
        or std::filesystem::file_size(path) == 0;
      const auto expected_header = header();
      if(not write_header)
        {
          std::ifstream existing(path);
          std::string existing_header;
          std::getline(existing, existing_header);
          if(not existing_header.empty() and existing_header.back() == '\r')
            {
              existing_header.pop_back();
            }
          if(existing_header != expected_header)
            {
              throw std::runtime_error("incompatible timing CSV header: " + path.string()
                                       + "; choose a new --timing-csv path (schema 2)");
            }
        }
      out_.open(path, std::ios::app);
      if(not out_)
        {
          throw std::runtime_error("could not open timing csv: " + path.string());
        }
      if(write_header)
        {
          out_ << expected_header << '\n';
        }
      out_ << std::setprecision(9);
    }

    void write(const std::string& mode,
               int threads,
               bool render,
               const page_result& result)
    {
      if(not enabled_)
        {
          return;
        }

      out_ << "2," << mode << ','
           << threads << ','
           << (render ? "true" : "false") << ','
           << csv_escape(result.doc_key) << ','
           << (result.page_number + 1) << ','
           << (result.success ? "true" : "false");
      for(const auto& stage : timing_stages())
        {
          out_ << ',' << result.timings.*(stage.value);
        }
      out_ << ',' << csv_escape(nlohmann::json(result.detail_timings).dump())
           << ',' << csv_escape(result.error_message) << '\n';
    }

    void finish()
    {
      if(enabled_)
        {
          out_.flush();
          if(not out_) { throw std::runtime_error("could not finish writing timing CSV"); }
        }
    }

  private:
    static std::string header()
    {
      std::string result = "schema_version,mode,threads,render,doc_key,page_number,success";
      for(const auto& stage : timing_stages())
        {
          result += ",timing_";
          result += stage.name;
        }
      return result + ",detail_timings_json,error_message";
    }
    bool enabled_;
    std::ofstream out_;
  };

  // What the Python replay's consume() reads, touched so that the compiler
  // cannot drop the reads. The totals are printed after the run.
  struct consumption
  {
    double coordinates = 0.0;
    std::uint64_t bytes = 0;
  };

  // Python reads the page size, word and line cells, bitmap bounds, widgets and
  // hyperlinks (get_segmented_page), then both shape queries at their defaults.
  // A table the request switched off is skipped: the SDK refuses it (MissingContentError).
  void consume_page(const dp::Page& page, const dp::DecodeOptions& options, consumption& sink)
  {
    const auto crop = page.geometry().crop;
    sink.coordinates += crop.x1 - crop.x0 + crop.y1 - crop.y0;
    for(const auto& [kind, created] : {std::pair{dp::CellKind::word_cells, options.create_word_cells},
                                       std::pair{dp::CellKind::line_cells, options.create_line_cells}})
      {
        if(not created) { continue; }
        const auto cells = page.cells(kind);
        const auto x0 = cells.r_x0(), y0 = cells.r_y0(), x1 = cells.r_x1(), y1 = cells.r_y1();
        const auto x2 = cells.r_x2(), y2 = cells.r_y2(), x3 = cells.r_x3(), y3 = cells.r_y3();
        const auto text = cells.text(), font_key = cells.font_key(), font_name = cells.font_name();
        const auto rendering_mode = cells.rendering_mode();
        const auto left_to_right = cells.left_to_right();
        const auto widget = cells.widget();
        for(std::size_t i = 0; i < cells.size(); ++i)
          {
            sink.coordinates += x0[i] + y0[i] + x1[i] + y1[i] + x2[i] + y2[i] + x3[i] + y3[i];
            sink.bytes += text[i].size() + font_key[i].size() + font_name[i].size()
              + static_cast<std::uint64_t>(rendering_mode[i] + left_to_right[i] + widget[i]);
          }
      }
    if(options.keep_bitmaps)
      {
        const auto images = page.images();
        const auto x0 = images.x0(), y0 = images.y0(), x1 = images.x1(), y1 = images.y1();
        for(std::size_t i = 0; i < images.size(); ++i)
          {
            sink.coordinates += x0[i] + y0[i] + x1[i] + y1[i];
          }
      }
    sink.bytes += page.widgets().size() + page.hyperlinks().size();
    if(options.keep_shapes)
      {
        for(const auto& boxes : {page.shape_lines(), page.connected_shape_bounds(0.0)})
          {
            const auto x0 = boxes.x0(), y0 = boxes.y0(), x1 = boxes.x1(), y1 = boxes.y1();
            for(std::size_t i = 0; i < boxes.size(); ++i)
              {
                sink.coordinates += x0[i] + y0[i] + x1[i] + y1[i];
              }
          }
      }
  }

  std::uint8_t* volatile rgb_escape = nullptr;

  // The eager RGBA image into a new RGB buffer, as PIL's convert("RGB") does
  // for Python (it drops alpha). The escape keeps the buffer's writes.
  void consume_image(const dp::Image& image, consumption& sink)
  {
    const auto pixels = image.pixels();
    const auto rgba = pixels.as_span();
    std::vector<std::uint8_t> rgb(rgba.size() / 4 * 3);
    for(std::size_t i = 0, j = 0; j < rgb.size(); i += 4, j += 3)
      {
        rgb[j] = rgba[i];
        rgb[j + 1] = rgba[i + 1];
        rgb[j + 2] = rgba[i + 2];
      }
    // Python reads no pixel after convert(); one read keeps the size honest.
    rgb_escape = rgb.data();
    sink.bytes += rgb.size() + (rgb.empty() ? 0 : rgb[rgb.size() / 2]);
  }

  // One parser per document, as the Python replay builds one parser per
  // document: the timer covers construction, load from memory, every result
  // and unload; the file is read before it starts, the parser destroyed after.
  benchmark_result run_documents(const std::vector<scheduled_doc>& schedule,
                                 int total_pages,
                                 int threads,
                                 bool render,
                                 const std::string& mode,
                                 const dp::ParserOptions& parser_options,
                                 const dp::DecodeOptions& options,
                                 timing_csv_writer& csv_writer,
                                 timing_summary& summary,
                                 bool enable_timing,
                                 consumption& sink)
  {
    benchmark_result run{threads, 0.0, 0};
    int completed = 0;
    progress_bar progress(render ? "  rendering" : "  parsing", total_pages);

    for(const auto& doc : schedule)
      {
        const std::string data = read_file(doc.path);
        const std::string key = doc.path.string();
        const int selected = static_cast<int>(doc.pages.size());

        const auto start = clock_type::now();
        dp::Parser parser(parser_options);
        dp::DocumentId id{};
        try
          {
            id = parser.load(dp::Source::from_bytes(std::as_bytes(std::span(data.data(), data.size()))));
          }
        catch(const dp::Error& exc)
          {
            throw std::runtime_error("failed to load PDF: " + key + ": " + exc.what());
          }

        {
          dp::Run pages = parser.run({selected < doc.total_pages ? dp::PageRequest::range(id, 1, selected, options)
                                                                 : dp::PageRequest::all(id, options)});
          while(true)
            {
              const auto wait_start = clock_type::now();
              const auto next = pages.next(); // a fatal run throws FatalError
              const double wait_s = std::chrono::duration<double>(clock_type::now() - wait_start).count();
              if(not next)
                {
                  break;
                }

              page_result result;
              result.doc_key = key;
              result.page_number = next->page_number() - 1;
              result.success = static_cast<bool>(*next);
              result.timings.consumer_wait_s = wait_s;

              if(result.success)
                {
                  const dp::Page& page = next->page();
                  read_timings(result, page, enable_timing);
                  consume_page(page, options, sink);
                  if(render)
                    {
                      consume_image(page.render(*options.eager), sink); // the eager image, not a new render
                    }
                }
              else
                {
                  // Q91 (L244): the engine's prefix with the file, not the parser's internal document key.
                  const std::string page_no = std::to_string(next->page_number());
                  const std::string sdk_prefix = "Error decoding page " + page_no + " of ";
                  std::string message = next->error()->what();
                  if(const auto colon = message.find(": ", sdk_prefix.size());
                     message.starts_with(sdk_prefix) and colon != std::string::npos)
                    {
                      message.erase(0, colon + 2);
                    }
                  result.error_message =
                    (render ? "Error rendering page " : "Error decoding page ") + page_no + " of " + key + ": " + message;
                  ++run.errors;
                }

              if(enable_timing)
                {
                  summary.add(result);
                  const auto csv_start = clock_type::now();
                  csv_writer.write(mode, threads, render, result);
                  summary.add_csv_write(
                    std::chrono::duration<double>(clock_type::now() - csv_start).count());
                }
              progress.update(++completed);
            }
        }
        parser.unload(id);
        run.wall_time_s += std::chrono::duration<double>(clock_type::now() - start).count();
      }
    progress.finish();

    if(enable_timing)
      {
        const auto flush_start = clock_type::now();
        csv_writer.finish();
        summary.add_csv_write(
          std::chrono::duration<double>(clock_type::now() - flush_start).count());
      }
    return run;
  }

  void print_table(const std::string& title,
                   const std::vector<benchmark_result>& results,
                   int total_pages)
  {
    const auto baseline = std::min_element(
      results.begin(), results.end(),
      [](const benchmark_result& a, const benchmark_result& b) { return a.threads < b.threads; });
    const bool has_baseline = baseline != results.end()
      && baseline->wall_time_s > 0.0;
    const auto baseline_label = has_baseline
      ? "vs threaded(" + std::to_string(baseline->threads) + ")" : "speedup";

    std::cout << "\n=== " << title << " ===\n";
    std::cout << std::left
              << std::setw(18) << "backend"
              << std::right
              << std::setw(10) << "threads"
              << std::setw(18) << "wall_time (s)"
              << std::setw(18) << baseline_label
              << std::setw(14) << "efficiency"
              << std::setw(14) << "pages/sec"
              << std::setw(12) << "ms/page"
              << std::setw(10) << "errors"
              << "\n";
    std::cout << std::string(114, '-') << "\n";

    for(const auto& result : results)
      {
        const double speedup = has_baseline && result.wall_time_s > 0.0
          ? baseline->wall_time_s / result.wall_time_s : 0.0;
        const double pages_per_sec = result.wall_time_s > 0.0
          ? static_cast<double>(total_pages) / result.wall_time_s : 0.0;
        const double ms_per_page = total_pages > 0
          ? 1000.0 * result.wall_time_s / static_cast<double>(total_pages) : 0.0;

        std::ostringstream speedup_ss;
        speedup_ss << std::fixed << std::setprecision(2) << speedup << "x";
        std::ostringstream efficiency_ss;
        if(has_baseline && result.threads > 0 && result.wall_time_s > 0.0)
          {
            efficiency_ss << std::fixed << std::setprecision(0)
                          << (100.0 * speedup * baseline->threads / result.threads) << "%";
          }
        else
          {
            efficiency_ss << "n/a";
          }

        std::cout << std::left
                  << std::setw(18) << "docling threaded"
                  << std::right
                  << std::setw(10) << result.threads
                  << std::setw(18) << std::fixed << std::setprecision(3) << result.wall_time_s
                  << std::setw(18) << (has_baseline ? speedup_ss.str() : "n/a")
                  << std::setw(14) << efficiency_ss.str()
                  << std::setw(14) << std::fixed << std::setprecision(1) << pages_per_sec
                  << std::setw(12) << std::fixed << std::setprecision(2) << ms_per_page
                  << std::setw(10) << result.errors
                  << "\n";
      }
  }

  cli_options parse_cli(int argc, char* argv[], decode_flags& flags)
  {
    cxxopts::Options options("run_scaling", "Thread-scaling benchmark for docling-pdf C++");
    options.add_options()
      ("input", "Local PDF file or directory", cxxopts::value<std::string>())
      ("mode", "Benchmark stage: parse-without-bitmaps, parse-with-bitmaps, render, default, or all", cxxopts::value<std::string>()->default_value("default"))
      ("recursive,r", "Recurse into subdirectories", cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
      ("max-pages,l", "Maximum number of pages to process across all input PDFs", cxxopts::value<int>())
      ("max-concurrent-results", "Max buffered results for threaded processing", cxxopts::value<int>()->default_value("32"))
      ("threads", "Comma-separated thread counts", cxxopts::value<std::string>()->default_value("1,2,4,8,12,16"))
      ("scale", "Render scale for render mode", cxxopts::value<float>()->default_value("2.0"))
      ("glyph-bbox-cache-capacity", "Maximum cached glyph bounding boxes per render worker; 0 disables caching", cxxopts::value<std::int64_t>()->default_value("65536"))
      ("enable-timing", "Write schema-2 per-page CSV timings and print native stage/wait summaries", cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
      ("timing-csv", "CSV path used when --enable-timing is set", cxxopts::value<std::string>()->default_value("timing-cpp.csv"))
      ("suppress-config", "Hide configuration tables; retain progress and results", cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
      ("suppress-timings", "Write timing summaries to <timing-csv>.summary.log instead of the console", cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
      ("loglevel", "Log level [fatal, error, warning, info]", cxxopts::value<std::string>()->default_value("fatal"))
      ("v", "Accepted and ignored (loguru's verbosity flag, which --loglevel always overrode)", cxxopts::value<std::string>())
      ("page-boundary", "Page boundary [crop_box, media_box]", cxxopts::value<std::string>())
      ("do-remove-duplicate-cells", "Remove overprinted text cells (default: true)", cxxopts::value<std::string>())
      ("keep-char-cells", "Keep individual character cells", cxxopts::value<std::string>())
      ("keep-shapes", "Keep shape items", cxxopts::value<std::string>())
      ("keep-bitmaps", "Keep bitmap items", cxxopts::value<std::string>())
      ("max-num-lines", "Cap on number of lines per page", cxxopts::value<int>())
      ("max-num-bitmaps", "Cap on number of bitmaps per page", cxxopts::value<int>())
      ("create-word-cells", "Build word-level cells", cxxopts::value<std::string>())
      ("create-line-cells", "Build line-level cells", cxxopts::value<std::string>())
      ("keep-glyphs", "Keep unmapped GLYPH<...> tokens", cxxopts::value<std::string>())
      ("detect-occluded-text", "Mark text under a later opaque paint as occluded (default: true)", cxxopts::value<std::string>())
      ("h,help", "Print usage");

    options.parse_positional({"input"});
    options.positional_help("input");

    auto result = options.parse(argc, argv);
    if(result.count("help") or not result.count("input"))
      {
        std::cout << options.help() << "\n";
        std::exit(result.count("help") ? 0 : 1);
      }

    cli_options cli;
    cli.input = result["input"].as<std::string>();
    cli.recursive = result["recursive"].as<bool>();
    cli.max_concurrent_results = result["max-concurrent-results"].as<int>();
    if(cli.max_concurrent_results <= 0)
      {
        throw std::runtime_error("--max-concurrent-results must be positive");
      }
    cli.threads = parse_thread_counts(result["threads"].as<std::string>());
    cli.scale = result["scale"].as<float>();
    cli.glyph_bbox_cache_capacity =
      result["glyph-bbox-cache-capacity"].as<std::int64_t>();
    cli.enable_timing = result["enable-timing"].as<bool>();
    cli.suppress_config = result["suppress-config"].as<bool>();
    cli.suppress_timings = result["suppress-timings"].as<bool>();
    cli.timing_csv = result["timing-csv"].as<std::string>();
    cli.loglevel = result["loglevel"].as<std::string>();

    if(result.count("max-pages"))
      {
        cli.max_pages = result["max-pages"].as<int>();
      }

    std::string raw_mode = result["mode"].as<std::string>();
    std::transform(raw_mode.begin(), raw_mode.end(), raw_mode.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if(raw_mode == "parse" or raw_mode == "parse-without-bitmaps")
      {
        cli.mode = run_mode::parse_without_bitmaps;
      }
    else if(raw_mode == "parse-with-bitmaps")
      {
        cli.mode = run_mode::parse_with_bitmaps;
      }
    else if(raw_mode == "render")
      {
        cli.mode = run_mode::render;
      }
    else if(raw_mode == "default")
      {
        cli.mode = run_mode::default_mode;
      }
    else if(raw_mode == "all")
      {
        cli.mode = run_mode::all;
      }
    else
      {
        throw std::runtime_error(
          "--mode must be parse-without-bitmaps, parse-with-bitmaps, render, "
          "default, or all");
      }

    if(result.count("page-boundary"))
      {
        const auto boundary = result["page-boundary"].as<std::string>();
        if(boundary != "crop_box" and boundary != "media_box")
          {
            throw std::runtime_error("--page-boundary must be crop_box or media_box");
          }
        flags.page_boundary = boundary == "media_box" ? dp::PageBoundary::media : dp::PageBoundary::crop;
      }
    if(result.count("do-remove-duplicate-cells")) { flags.remove_duplicate_cells = parse_bool(result["do-remove-duplicate-cells"].as<std::string>()); }
    if(result.count("keep-char-cells")) { flags.keep_char_cells = parse_bool(result["keep-char-cells"].as<std::string>()); }
    if(result.count("keep-shapes")) { flags.keep_shapes = parse_bool(result["keep-shapes"].as<std::string>()); }
    if(result.count("keep-bitmaps")) { flags.keep_bitmaps = parse_bool(result["keep-bitmaps"].as<std::string>()); }
    // -1: no cap, as before; below -1 the SDK refuses the request
    if(result.count("max-num-lines") and result["max-num-lines"].as<int>() != -1) { flags.max_num_lines = result["max-num-lines"].as<int>(); }
    if(result.count("max-num-bitmaps") and result["max-num-bitmaps"].as<int>() != -1) { flags.max_num_bitmaps = result["max-num-bitmaps"].as<int>(); }
    if(result.count("create-word-cells")) { flags.create_word_cells = parse_bool(result["create-word-cells"].as<std::string>()); }
    if(result.count("create-line-cells")) { flags.create_line_cells = parse_bool(result["create-line-cells"].as<std::string>()); }
    if(result.count("keep-glyphs")) { flags.keep_glyphs = parse_bool(result["keep-glyphs"].as<std::string>()); }
    if(result.count("detect-occluded-text")) { flags.detect_occluded_text = parse_bool(result["detect-occluded-text"].as<std::string>()); }

    return cli;
  }
}

int main(int argc, char* argv[])
{
  try
    {
      decode_flags flags;
      cli_options cli = parse_cli(argc, argv, flags);
      set_loglevel(cli.loglevel);

      // Summary output is outside the measured interval, just like console
      // printing. Keep one stream for all modes/thread counts in this run.
      std::ofstream timing_output;
      if(cli.enable_timing and cli.suppress_timings)
        {
          const std::filesystem::path path = cli.timing_csv.string() + ".summary.log";
          if(std::filesystem::exists(path))
            {
              throw std::runtime_error("timing summary already exists; choose a new --timing-csv path: "
                                       + path.string());
            }
          timing_output.open(path);
          if(not timing_output)
            {
              throw std::runtime_error("could not open timing summary: " + path.string());
            }
        }

      auto pdfs = find_pdfs(cli.input, cli.recursive);
      if(pdfs.empty())
        {
          std::cerr << "No PDFs found for input: " << cli.input << "\n";
          return 2;
        }

      int total_pages = 0;
      auto schedule = make_schedule(pdfs, cli.max_pages, total_pages);
      if(schedule.empty() or total_pages <= 0)
        {
          std::cerr << "No pages selected for benchmarking\n";
          return 2;
        }

      std::cout << "Benchmark: " << schedule.size()
                << " documents, " << total_pages << " total pages\n";
      std::cout << "Mode: " << mode_to_string(cli.mode) << "\n";
      std::cout << "Thread counts to test: ";
      for(std::size_t i = 0; i < cli.threads.size(); ++i)
        {
          if(i > 0) { std::cout << ","; }
          std::cout << cli.threads[i];
        }
      std::cout << "\n";
      std::cout << "Max concurrent results: " << cli.max_concurrent_results << "\n";
      if(cli.mode == run_mode::render
         or cli.mode == run_mode::default_mode
         or cli.mode == run_mode::all)
        {
          std::cout << "Render scale: " << cli.scale << "\n";
        }
      std::cout << "\n";

      dp::RenderConfig render_config;
      render_config.scale = cli.scale;
      render_config.glyph_bbox_cache_capacity = cli.glyph_bbox_cache_capacity;

      std::vector<run_mode> modes;
      if(cli.mode == run_mode::all)
        {
          modes = {run_mode::parse_without_bitmaps,
                   run_mode::parse_with_bitmaps,
                   run_mode::render};
        }
      else if(cli.mode == run_mode::default_mode)
        {
          modes = {run_mode::parse_without_bitmaps, run_mode::render};
        }
      else
        {
          modes = {cli.mode};
        }

      consumption sink;
      for(run_mode mode : modes)
        {
          const bool render = (mode == run_mode::render);
          const bool parse_with_bitmaps = mode == run_mode::parse_with_bitmaps;
          const std::string title = render ? "RENDER (decode + rasterise)"
            : parse_with_bitmaps ? "PARSE WITH BITMAPS (decode only)"
            : "PARSE WITHOUT BITMAPS (decode only)";
          const auto options = decode_options(mode, flags, render_config);
          std::cout << "\n##### " << title << " #####\n";

          std::vector<benchmark_result> results;
          for(int threads : cli.threads)
            {
              const dp::ParserOptions parser_options{threads, cli.max_concurrent_results,
                                                     release_native_memory_every_n_pages};
              // Untimed, as the replay's settings printout: the first parser
              // does the process-wide initialisation.
              dp::Parser{parser_options};
              if(not cli.suppress_config)
                {
                  std::cout << "Decode options (" << mode_to_string(mode) << "):\n";
                  print_decode_options(std::cout, options);
                  std::cout << "\n";
                  if(render)
                    {
                      std::cout << "Render config:\n";
                      print_render_config(std::cout, render_config);
                    }
                }

              std::cout << "Running threaded "
                        << (render ? "renderer" : "parser")
                        << " with " << threads << " threads ...\n";

              timing_csv_writer csv_writer(cli.enable_timing, cli.timing_csv);
              timing_summary summary;
              const std::string csv_mode = render ? "render" : "parse";
              benchmark_result result =
                run_documents(schedule, total_pages, threads, render, csv_mode, parser_options, options,
                              csv_writer, summary, cli.enable_timing, sink);
              if(cli.enable_timing)
                {
                  std::ostream& out = cli.suppress_timings ? timing_output : std::cout;
                  summary.print(threads, result.wall_time_s, out);
                  out.flush();
                  if(not out)
                    {
                      throw std::runtime_error("could not write timing summary");
                    }
                }
              results.push_back(result);
              std::cout << "  threads=" << threads
                        << ": " << std::fixed << std::setprecision(3)
                        << result.wall_time_s << "s";
              if(result.errors > 0)
                {
                  std::cout << " (" << result.errors << " errors)";
                }
              std::cout << "\n";
            }

          print_table(title, results, total_pages);
        }
      std::cout << "\nConsumed: coordinate sum " << std::setprecision(6) << sink.coordinates
                << ", byte sum " << sink.bytes << "\n";
    }
  catch(const cxxopts::exceptions::exception& exc)
    {
      std::cerr << "Error parsing options: " << exc.what() << "\n";
      return 1;
    }
  catch(const std::exception& exc)
    {
      std::cerr << "Error: " << exc.what() << "\n";
      return 1;
    }

  return 0;
}
