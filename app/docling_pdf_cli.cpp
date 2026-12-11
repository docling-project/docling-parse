// SPDX-License-Identifier: MIT
// docling-pdf, the command-line tool (docs/plans/review/cli-scoping.md): one command per API call or object, options
// named as the API's parameters, values as its enum members. Written against the C++ SDK only (include/).

#include <docling_pdf.hpp>

#include <cxxopts.hpp>

#include "cli/output.h"
#include "cli/selection.h"
#include "cli/tables.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace
{
  namespace dp = docling_pdf;
  using namespace docling_pdf_cli;

  constexpr const char* experimental =
    "Experimental in v1: commands, options and output names may change. Names follow docs/api/spec.md.";

  // ---- errors (§1.8) --------------------------------------------------------

  std::string category_name(dp::ErrorCategory c)
  {
    switch(c)
      {
      case dp::ErrorCategory::password: return "password";
      case dp::ErrorCategory::damaged: return "damaged";
      case dp::ErrorCategory::unsupported: return "unsupported";
      case dp::ErrorCategory::io: return "io";
      case dp::ErrorCategory::unknown: return "unknown";
      case dp::ErrorCategory::over_limit: return "over_limit";
      case dp::ErrorCategory::invalid_edit: return "invalid_edit";
      case dp::ErrorCategory::stale_handle: return "stale_handle";
      case dp::ErrorCategory::write: return "write";
      case dp::ErrorCategory::invalid_argument: return "invalid_argument";
      case dp::ErrorCategory::missing_content: return "missing_content";
      case dp::ErrorCategory::closed: return "closed";
      case dp::ErrorCategory::fatal: return "fatal";
      case dp::ErrorCategory::internal: return "internal";
      }
    return std::to_string(static_cast<int>(c));
  }

  // One line on stderr: "docling-pdf: <category>: <message> (page N)".
  void report(const dp::Error& e, std::optional<int> page = std::nullopt)
  {
    std::string line = "docling-pdf: " + category_name(e.category()) + ": " + e.what();
    if(not page) { page = e.page_number(); }
    if(page) { line += " (page " + std::to_string(*page) + ")"; }
    std::fprintf(stderr, "%s\n", line.c_str());
  }

  int status_of(const dp::Error& e) { return static_cast<int>(e.category()); }

  // ---- option groups (§1.3) ---------------------------------------------------

  // A bool option: the form that changes the API's default is documented, the other is accepted (hidden).
  void add_switch(cxxopts::Options& o, const std::string& group, const std::string& name, bool api_default,
                  const std::string& description)
  {
    const std::string changes = api_default ? "no-" + name : name;
    const std::string keeps = api_default ? name : "no-" + name;
    o.add_options(group)(changes, description);
    o.add_options("hidden")(keeps, "");
  }

  bool get_switch(const cxxopts::ParseResult& r, const std::string& name, bool api_default)
  {
    const bool on = r.count(name) > 0, off = r.count("no-" + name) > 0;
    if(on and off) { throw dp::InvalidArgumentError("--" + name + " and --no-" + name + " are both given"); }
    return on ? true : off ? false : api_default;
  }

  template<typename E> E get_enum(const cxxopts::ParseResult& r, const std::string& option, const std::map<std::string, E>& names, E fallback)
  {
    if(not r.count(option)) { return fallback; }
    const std::string v = r[option].as<std::string>();
    const auto it = names.find(v);
    if(it == names.end())
      {
        std::string known;
        for(const auto& [n, e] : names) { known += (known.empty() ? "" : "|") + n; }
        throw dp::InvalidArgumentError("--" + option + " " + v + ": not one of " + known);
      }
    return it->second;
  }

  void add_global(cxxopts::Options& o)
  {
    o.add_options("Global (spec §2)")
      ("log-level", "set_log_level(level): info|warning|error|fatal", cxxopts::value<std::string>(), "LEVEL")
      ("resources-dir", "set_resources_dir(utf8_path)", cxxopts::value<std::string>(), "PATH")
      ("version", "version() and abi_version()")
      ("h,help", "this help");
  }

  void apply_global(const cxxopts::ParseResult& r)
  {
    if(r.count("log-level"))
      {
        const std::map<std::string, dp::LogLevel> levels = {{"info", dp::LogLevel::info}, {"warning", dp::LogLevel::warning},
                                                            {"error", dp::LogLevel::error}, {"fatal", dp::LogLevel::fatal}};
        dp::set_log_level(get_enum(r, "log-level", levels, dp::LogLevel::warning));
      }
    if(r.count("resources-dir")) { dp::set_resources_dir(r["resources-dir"].as<std::string>()); }
  }

  void add_source(cxxopts::Options& o)
  {
    o.add_options("Source (Source::from_file, spec §4)")
      ("password", "the password, Password::text", cxxopts::value<std::string>(), "TEXT")
      ("password-file", "the password from a file (its bytes, less one trailing newline)", cxxopts::value<std::string>(), "PATH");
  }

  // §1.6: the file's bytes less one trailing \n or \r\n. Never echoed.
  std::string read_password_file(const std::string& path)
  {
    std::ifstream f(utf8_path(path), std::ios::binary);
    if(not f) { throw dp::IoError("cannot read the password file " + path); }
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if(f.bad()) { throw dp::IoError("cannot read the password file " + path); }
    if(s.ends_with("\r\n")) { s.resize(s.size() - 2); }
    else if(s.ends_with('\n')) { s.pop_back(); }
    return s;
  }

  std::optional<dp::Password> get_password(const cxxopts::ParseResult& r, const std::string& name)
  {
    const bool text = r.count(name) > 0, file = r.count(name + "-file") > 0;
    if(text and file) { throw dp::InvalidArgumentError("--" + name + " and --" + name + "-file are both given"); }
    if(text) { return dp::Password::text(r[name].as<std::string>()); }
    if(file) { return dp::Password::text(read_password_file(r[name + "-file"].as<std::string>())); }
    return std::nullopt;
  }

  void add_parser(cxxopts::Options& o)
  {
    o.add_options("Parser (ParserOptions, spec §5)")("threads", "ParserOptions::threads (default 4)", cxxopts::value<int>(), "N");
  }

  dp::ParserOptions get_parser(const cxxopts::ParseResult& r)
  {
    dp::ParserOptions p;
    if(r.count("threads")) { p.threads = r["threads"].as<int>(); }
    return p;
  }

  struct DecodeSwitch
  {
    const char* name;
    bool dp::DecodeOptions::*field;
  };

  const std::vector<DecodeSwitch>& decode_switches()
  {
    static const std::vector<DecodeSwitch> s = {
      {"keep-shapes", &dp::DecodeOptions::keep_shapes},
      {"keep-bitmaps", &dp::DecodeOptions::keep_bitmaps},
      {"keep-clips", &dp::DecodeOptions::keep_clips},
      {"keep-char-cells", &dp::DecodeOptions::keep_char_cells},
      {"create-word-cells", &dp::DecodeOptions::create_word_cells},
      {"create-line-cells", &dp::DecodeOptions::create_line_cells},
      {"keep-glyphs", &dp::DecodeOptions::keep_glyphs},
      {"char-normalization", &dp::DecodeOptions::char_normalization},
      {"apply-actual-text", &dp::DecodeOptions::apply_actual_text},
      {"detect-occluded-text", &dp::DecodeOptions::detect_occluded_text},
      {"remove-duplicate-cells", &dp::DecodeOptions::remove_duplicate_cells},
    };
    return s;
  }

  std::string snake(std::string kebab)
  {
    std::replace(kebab.begin(), kebab.end(), '-', '_');
    return kebab;
  }

  void add_decode(cxxopts::Options& o)
  {
    const std::string g = "Decode (DecodeOptions, spec §6.1)";
    o.add_options(g)("page-boundary", "page_boundary: crop|media (default crop)", cxxopts::value<std::string>(), "BOX");
    const dp::DecodeOptions defaults;
    for(const DecodeSwitch& s : decode_switches())
      {
        const bool d = defaults.*s.field;
        add_switch(o, g, s.name, d, snake(s.name) + " = " + (d ? "false" : "true"));
      }
    o.add_options(g)
      ("min-visible-clip-extent", "min_visible_clip_extent (default 1e-3)", cxxopts::value<double>(), "X")
      ("max-num-lines", "max_num_lines (default: no cap)", cxxopts::value<int>(), "N")
      ("max-num-bitmaps", "max_num_bitmaps (default: no cap)", cxxopts::value<int>(), "N");
  }

  dp::DecodeOptions get_decode(const cxxopts::ParseResult& r)
  {
    dp::DecodeOptions d;
    d.page_boundary = get_enum(r, "page-boundary",
                               std::map<std::string, dp::PageBoundary>{{"crop", dp::PageBoundary::crop}, {"media", dp::PageBoundary::media}},
                               d.page_boundary);
    for(const DecodeSwitch& s : decode_switches()) { d.*s.field = get_switch(r, s.name, d.*s.field); }
    if(r.count("min-visible-clip-extent")) { d.min_visible_clip_extent = r["min-visible-clip-extent"].as<double>(); }
    if(r.count("max-num-lines")) { d.max_num_lines = r["max-num-lines"].as<int>(); }
    if(r.count("max-num-bitmaps")) { d.max_num_bitmaps = r["max-num-bitmaps"].as<int>(); }
    return d;
  }

  // ---- a command's command line -----------------------------------------------

  struct CommandLine
  {
    cxxopts::Options options;
    std::vector<std::string> groups;
    std::string notes;

    CommandLine(const std::string& command, const std::string& summary, const std::string& positional):
      options("docling-pdf " + command, summary + "\n" + experimental)
    {
      options.positional_help(positional);
      options.add_options("hidden")("input", "", cxxopts::value<std::vector<std::string>>());
      options.parse_positional({"input"});
    }

    // Parses argv[2..]; std::nullopt when --help or --version was answered.
    std::optional<cxxopts::ParseResult> parse(int argc, char** argv)
    {
      std::vector<const char*> args = {argv[0]};
      for(int i = 2; i < argc; ++i) { args.push_back(argv[i]); }
      auto r = options.parse(static_cast<int>(args.size()), args.data());
      if(r.count("help"))
        {
          std::printf("%s%s", options.help(groups).c_str(), notes.c_str());
          return std::nullopt;
        }
      if(r.count("version"))
        {
          std::printf("docling-pdf %s (ABI %u)\n", std::string(dp::version()).c_str(), dp::abi_version());
          return std::nullopt;
        }
      apply_global(r);
      return r;
    }
  };

  std::string single_input(const cxxopts::ParseResult& r)
  {
    const auto inputs = r.count("input") ? r["input"].as<std::vector<std::string>>() : std::vector<std::string>{};
    if(inputs.size() != 1) { throw dp::InvalidArgumentError("give one input file"); }
    return inputs.front();
  }

  std::string get_output(const cxxopts::ParseResult& r) { return r.count("output") ? r["output"].as<std::string>() : "-"; }

  std::optional<Selection> get_pages(const cxxopts::ParseResult& r)
  {
    if(not r.count("pages")) { return std::nullopt; }
    return parse_selection(r["pages"].as<std::string>());
  }

  std::vector<std::string> comma_list(const std::string& option, const std::string& text, const std::vector<std::string>& known)
  {
    std::vector<std::string> out;
    std::size_t start = 0;
    while(true)
      {
        const std::size_t comma = text.find(',', start);
        std::string item = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if(std::find(known.begin(), known.end(), item) == known.end())
          {
            throw dp::InvalidArgumentError("--" + option + ": unknown name '" + item + "'");
          }
        out.push_back(std::move(item));
        if(comma == std::string::npos) { return out; }
        start = comma + 1;
      }
  }

  FileType get_file_type(const cxxopts::ParseResult& r)
  {
    return get_enum(r, "file-type", std::map<std::string, FileType>{{"tsv", FileType::tsv}, {"jsonl", FileType::jsonl}}, FileType::tsv);
  }

  // ---- the page reads -------------------------------------------------------

  struct Read
  {
    std::string input;
    std::optional<dp::Password> password;
    dp::ParserOptions parser;
    dp::DecodeOptions decode;
    std::optional<Selection> pages;
    std::string output = "-";
  };

  // A page's serialized output; a dp::Error fails that page only (§1.8).
  using PageSerializer = std::function<std::string(const dp::Page&, int page_number)>;

  // Loads the input, reads its selected pages in runs of 64 x threads pages and writes them in page order. A page
  // that fails is reported and left out; the status is the category of the lowest failed page's error.
  int read_pages_to_output(const Read& read, const std::string& header, const std::string& separator, const PageSerializer& serialize)
  {
    dp::Parser parser(read.parser);
    dp::DocumentId doc{};
    {
      const dp::Source source = dp::Source::from_file(read.input, read.password);
      doc = parser.load(source);
    }
    const int count = parser.page_count(doc);
    const std::vector<int> pages = docling_pdf_cli::read_pages(read.pages, count);
    // Checked here, not left to dpdf_run_create: a later slice's refusal would come after earlier pages are written.
    if(not pages.empty() and pages.back() > count)
      {
        throw dp::InvalidArgumentError("page " + std::to_string(pages.back()) + " is beyond the document's " +
                                       std::to_string(count) + " pages");
      }
    PageOrderWriter writer(open_output(read.output), pages, header, separator);
    RunWindow window;
    std::map<int, dp::Error> failures;
    const std::size_t slice = 64 * static_cast<std::size_t>(std::max(read.parser.threads, 1));
    for(std::size_t start = 0, run = 0; start < pages.size(); start += slice, ++run)
      {
        const std::vector<std::int32_t> part(pages.begin() + static_cast<std::ptrdiff_t>(start),
                                             pages.begin() + static_cast<std::ptrdiff_t>(std::min(start + slice, pages.size())));
        window.admit(run, part.size());
        dp::Run r = parser.run({dp::PageRequest::pages(doc, part, read.decode)});
        while(auto result = r.next())
          {
            const int page_number = result->page_number();
            std::optional<std::string> chunk;
            if(const auto e = result->error()) { failures.emplace(page_number, *e); }
            else
              {
                try
                  {
                    chunk = serialize(result->page(), page_number);
                  }
                catch(const dp::Error& e)
                  {
                    failures.emplace(page_number, e);
                  }
              }
            result.reset(); // the page handle goes before the write
            writer.put(page_number, std::move(chunk));
            window.done(run);
          }
      }
    for(const auto& [page, e] : failures) { report(e, page); }
    return failures.empty() ? 0 : status_of(failures.begin()->second);
  }

  CommandLine page_read_command_line(const std::string& command, const std::string& summary)
  {
    CommandLine c(command, summary, "IN");
    c.options.add_options("Selection and output")
      ("pages", "the pages: a comma list of N, A-B and A- (1-based; default every page)", cxxopts::value<std::string>(), "SEL")
      ("o,output", "the output file; - or none: stdout", cxxopts::value<std::string>(), "OUT");
    add_source(c.options);
    add_parser(c.options);
    add_decode(c.options);
    add_global(c.options);
    c.groups = {"Selection and output", "Source (Source::from_file, spec §4)", "Parser (ParserOptions, spec §5)",
                "Decode (DecodeOptions, spec §6.1)", "Global (spec §2)"};
    return c;
  }

  Read get_read(const cxxopts::ParseResult& r)
  {
    Read read;
    read.input = single_input(r);
    read.output = get_output(r);
    read.pages = get_pages(r);
    read.parser = get_parser(r);
    read.decode = get_decode(r);
    refuse_output_over_inputs(read.output, {read.input}); // before any file is opened
    read.password = get_password(r, "password");
    return read;
  }

  int command_text(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("text", "Page::text(mode) of each page, pages separated by a form feed (spec §7).");
    c.options.add_options("Selection and output")("mode", "TextMode: plain|layout (default plain)", cxxopts::value<std::string>(), "MODE");
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const dp::TextMode mode = get_enum(*r, "mode", std::map<std::string, dp::TextMode>{{"plain", dp::TextMode::plain}, {"layout", dp::TextMode::layout}},
                                       dp::TextMode::plain);
    const Read read = get_read(*r);
    return read_pages_to_output(read, "", "\f", [mode](const dp::Page& page, int) { return page.text(mode); });
  }

  dp::Table page_table(const dp::Page& page, int kind)
  {
    switch(kind)
      {
      case DPDF_TABLE_CHAR_CELLS:
      case DPDF_TABLE_WORD_CELLS:
      case DPDF_TABLE_LINE_CELLS: return page.cells(static_cast<dp::CellKind>(kind));
      case DPDF_TABLE_SHAPES: return page.shapes();
      case DPDF_TABLE_IMAGES: return page.images();
      case DPDF_TABLE_WIDGETS: return page.widgets();
      case DPDF_TABLE_HYPERLINKS: return page.hyperlinks();
      case DPDF_TABLE_ANNOTATIONS: return page.annotations();
      case DPDF_TABLE_TIMINGS: return page.timings();
      default: throw dp::InvalidArgumentError("unknown table kind " + std::to_string(kind));
      }
  }

  int command_table(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("table", "One page table (dpdf_page_table, spec §8) by its field names, a page_number column first.");
    c.options.add_options("Selection and output")
      ("kind", "the table: char_cells|word_cells|line_cells|shapes|images|widgets|hyperlinks|annotations|timings", cxxopts::value<std::string>(), "K")
      ("fields", "keep these fields, a comma list (default every field, in the spec's order)", cxxopts::value<std::string>(), "F,F")
      ("file-type", "tsv|jsonl (default tsv)", cxxopts::value<std::string>(), "TYPE");
    c.notes = "\nNaN is nan in TSV and null in JSON; TSV escapes \\t, \\n, \\r and \\\\. The annotations table's rect_x0 ...\n"
              "rect_y1 are PDF user space as stored (not ordered); every other position is the page frame (spec §1.11).\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    if(not r->count("kind")) { throw dp::InvalidArgumentError("--kind is required"); }
    std::map<std::string, int> kinds(table_kinds().begin(), table_kinds().end());
    const int kind = get_enum(*r, "kind", kinds, 0);
    const std::vector<std::string> fields =
      r->count("fields") ? comma_list("fields", (*r)["fields"].as<std::string>(), table_fields(kind)) : table_fields(kind);
    const FileType type = get_file_type(*r);
    const Read read = get_read(*r);
    return read_pages_to_output(read, type == FileType::tsv ? tsv_header(fields, true) : "", "",
                                [&](const dp::Page& page, int page_number) {
                                  std::string out;
                                  put_page_rows(out, Columns(page_table(page, kind), fields), page_number, type);
                                  return out;
                                });
  }

  int command_geometry(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("geometry", "Page::geometry() of each page as a table (spec §7), in the page frame.");
    c.options.add_options("Selection and output")("file-type", "tsv|jsonl (default tsv)", cxxopts::value<std::string>(), "TYPE");
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const FileType type = get_file_type(*r);
    const Read read = get_read(*r);
    std::vector<std::string> fields = {"width", "height", "rotation", "user_unit"};
    for(const char* box : {"media", "crop", "bleed", "trim", "art"})
      {
        for(const char* edge : {"x0", "y0", "x1", "y1"}) { fields.push_back(std::string(box) + "." + edge); }
      }
    return read_pages_to_output(read, type == FileType::tsv ? tsv_header(fields, true) : "", "",
                                [&](const dp::Page& page, int page_number) {
                                  const dp::Geometry g = page.geometry();
                                  const double values[] = {g.width, g.height, double(g.rotation), g.user_unit,
                                                           g.media.x0, g.media.y0, g.media.x1, g.media.y1,
                                                           g.crop.x0, g.crop.y0, g.crop.x1, g.crop.y1,
                                                           g.bleed.x0, g.bleed.y0, g.bleed.x1, g.bleed.y1,
                                                           g.trim.x0, g.trim.y0, g.trim.x1, g.trim.y1,
                                                           g.art.x0, g.art.y0, g.art.x1, g.art.y1};
                                  std::string out = type == FileType::jsonl ? "{\"page_number\":" : "";
                                  put_integer(out, page_number);
                                  for(std::size_t i = 0; i < fields.size(); ++i)
                                    {
                                      out += type == FileType::tsv ? '\t' : ',';
                                      if(type == FileType::jsonl) { put_key(out, fields[i]); }
                                      if(i == 2) { put_integer(out, g.rotation); }
                                      else { put_number(out, values[i], type); }
                                    }
                                  out += type == FileType::jsonl ? "}\n" : "\n";
                                  return out;
                                });
  }

  // ---- info -----------------------------------------------------------------

  void put_optional_text(std::string& out, const std::optional<std::string>& s)
  {
    if(s) { put_text(out, *s, FileType::jsonl); }
    else { out += "null"; }
  }

  void put_method(std::string& out, dp::EncryptionMethod m)
  {
    static const std::map<dp::EncryptionMethod, const char*> names = {
      {dp::EncryptionMethod::none, "none"}, {dp::EncryptionMethod::rc4, "rc4"}, {dp::EncryptionMethod::aes, "aes"},
      {dp::EncryptionMethod::aesv3, "aesv3"}, {dp::EncryptionMethod::unknown, "unknown"}};
    const auto it = names.find(m);
    if(it != names.end()) { put_text(out, it->second, FileType::jsonl); }
    else { put_integer(out, static_cast<int>(m)); } // a newer value keeps its number
  }

  int command_info(int argc, char** argv)
  {
    CommandLine c("info", "The document: page_count and Parser::document_info (spec §5.1) as one JSON object.", "IN");
    c.options.add_options("Selection and output")
      ("fields", "these members only, a comma list (xmp_text and structure_tree only when named)", cxxopts::value<std::string>(), "M,M")
      ("o,output", "the output file; - or none: stdout", cxxopts::value<std::string>(), "OUT");
    add_source(c.options);
    add_global(c.options);
    c.groups = {"Selection and output", "Source (Source::from_file, spec §4)", "Global (spec §2)"};
    c.notes = "\nThe tables are lists of row objects by their field names (spec §8.7-§8.12). A destination's x, y are the\n"
              "page frame on the crop box; its arguments are raw PDF user space (spec §1.11).\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }

    using Member = std::function<void(std::string&, const dp::DocumentInfo&, int)>;
    const auto as_table = [](auto method) { return [method](const dp::DocumentInfo& di) -> dp::Table { return (di.*method)(); }; };
    const auto rows = [](int kind, std::function<dp::Table(const dp::DocumentInfo&)> get) {
      return Member([kind, get](std::string& out, const dp::DocumentInfo& di, int) { put_json_rows(out, Columns(get(di), table_fields(kind))); });
    };
    const std::vector<std::pair<std::string, Member>> members = {
      {"page_count", [](std::string& out, const dp::DocumentInfo&, int n) { put_integer(out, n); }},
      {"pdf_version", [](std::string& out, const dp::DocumentInfo& di, int) { put_text(out, di.pdf_version(), FileType::jsonl); }},
      {"extension_level", [](std::string& out, const dp::DocumentInfo& di, int) { put_integer(out, di.extension_level()); }},
      {"encryption",
       [](std::string& out, const dp::DocumentInfo& di, int) {
         const dp::Encryption e = di.encryption();
         out += std::string("{\"encrypted\":") + (e.encrypted ? "true" : "false") + ",\"revision\":";
         put_integer(out, e.revision);
         out += ",\"version\":";
         put_integer(out, e.version);
         out += ",\"permissions\":";
         put_integer(out, e.permissions);
         out += ",\"stream_method\":";
         put_method(out, e.stream_method);
         out += ",\"string_method\":";
         put_method(out, e.string_method);
         out += ",\"file_method\":";
         put_method(out, e.file_method);
         out += '}';
       }},
      {"language", [](std::string& out, const dp::DocumentInfo& di, int) { put_optional_text(out, di.language()); }},
      {"marked", [](std::string& out, const dp::DocumentInfo& di, int) { out += di.marked() ? "true" : "false"; }},
      {"page_layout", [](std::string& out, const dp::DocumentInfo& di, int) { put_optional_text(out, di.page_layout()); }},
      {"page_mode", [](std::string& out, const dp::DocumentInfo& di, int) { put_optional_text(out, di.page_mode()); }},
      {"viewer_preferences", [](std::string& out, const dp::DocumentInfo& di, int) { out += di.viewer_preferences().value_or("null"); }},
      {"outline", rows(DPDF_TABLE_OUTLINE, as_table(&dp::DocumentInfo::outline))},
      {"info", rows(DPDF_TABLE_INFO, as_table(&dp::DocumentInfo::info))},
      {"named_destinations", rows(DPDF_TABLE_NAMED_DESTINATIONS, as_table(&dp::DocumentInfo::named_destinations))},
      {"open_destination", rows(DPDF_TABLE_OPEN_DESTINATION, as_table(&dp::DocumentInfo::open_destination))},
      {"attachments", rows(DPDF_TABLE_ATTACHMENTS, as_table(&dp::DocumentInfo::attachments))},
      {"scripts", rows(DPDF_TABLE_SCRIPTS, as_table(&dp::DocumentInfo::scripts))},
      {"page_label",
       [](std::string& out, const dp::DocumentInfo& di, int n) {
         out += '[';
         for(int p = 1; p <= n; ++p)
           {
             if(p > 1) { out += ','; }
             put_text(out, di.page_label(p), FileType::jsonl);
           }
         out += ']';
       }},
      {"xmp_text", [](std::string& out, const dp::DocumentInfo& di, int) { put_optional_text(out, di.xmp_text()); }},
      {"structure_tree", [](std::string& out, const dp::DocumentInfo& di, int) { out += di.structure_tree().value_or("null"); }},
    };
    std::vector<std::string> names;
    for(const auto& [name, m] : members) { names.push_back(name); }
    std::vector<std::string> chosen = names;
    if(r->count("fields")) { chosen = comma_list("fields", (*r)["fields"].as<std::string>(), names); }
    else { chosen.resize(chosen.size() - 2); } // xmp_text and structure_tree can be large: only when named

    const std::string input = single_input(*r), output = get_output(*r);
    refuse_output_over_inputs(output, {input});
    const auto password = get_password(*r, "password");
    dp::Parser parser;
    dp::DocumentId doc{};
    {
      const dp::Source source = dp::Source::from_file(input, password);
      doc = parser.load(source);
    }
    const int count = parser.page_count(doc);
    const dp::DocumentInfo di = parser.document_info(doc);
    std::string out = "{";
    for(const std::string& name : chosen)
      {
        if(out.size() > 1) { out += ','; }
        put_key(out, name);
        std::find_if(members.begin(), members.end(), [&](const auto& m) { return m.first == name; })->second(out, di, count);
      }
    out += "}\n";
    const auto sink = open_output(output);
    sink->write(out);
    sink->commit();
    return 0;
  }

  // ---- dispatch ---------------------------------------------------------------

  struct Command
  {
    const char* name;
    const char* summary;
    int (*run)(int, char**);
  };

  const Command commands[] = {
    {"info", "the document's info as one JSON object", &command_info},
    {"geometry", "each page's geometry as a table", &command_geometry},
    {"text", "each page's text", &command_text},
    {"table", "one page table (cells, shapes, images, ...) by its field names", &command_table},
  };

  void print_usage(std::FILE* to)
  {
    std::fprintf(to, "Usage: docling-pdf <command> [options] IN\n\n%s\n\nCommands:\n", experimental);
    for(const Command& c : commands) { std::fprintf(to, "  %-10s %s\n", c.name, c.summary); }
    std::fprintf(to, "\n'docling-pdf <command> --help' lists a command's options; --version prints the library's version.\n"
                     "The exit status is the dpdf_status of the failure (0 OK, 1 password, 2 damaged, ..., 20 invalid_argument).\n");
  }

  int run(int argc, char** argv)
  {
    try
      {
        const std::string first = argc > 1 ? argv[1] : "";
        if(first == "--help" or first == "-h")
          {
            print_usage(stdout);
            return 0;
          }
        if(first == "--version")
          {
            std::printf("docling-pdf %s (ABI %u)\n", std::string(dp::version()).c_str(), dp::abi_version());
            return 0;
          }
        for(const Command& c : commands)
          {
            if(first == c.name) { return c.run(argc, argv); }
          }
        print_usage(stderr);
        throw dp::InvalidArgumentError(first.empty() ? "no command given" : "unknown command '" + first + "'");
      }
    catch(const cxxopts::exceptions::exception& e)
      {
        report(dp::InvalidArgumentError(e.what()));
        return DPDF_ERR_INVALID_ARGUMENT;
      }
    catch(const dp::Error& e)
      {
        report(e);
        return status_of(e);
      }
    catch(const std::bad_alloc&)
      {
        report(dp::InternalError("out of memory"));
        return DPDF_ERR_INTERNAL;
      }
    catch(const std::exception& e)
      {
        report(dp::InternalError(e.what()));
        return DPDF_ERR_INTERNAL;
      }
  }
}

#ifdef _WIN32
// Arguments arrive as UTF-16 and reach the library as UTF-8 (spec §1.5); stdout is binary, so text keeps its \n.
int wmain(int argc, wchar_t** wargv)
{
  std::vector<std::string> utf8;
  for(int i = 0; i < argc; ++i)
    {
      const int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
      std::string s(n > 0 ? n - 1 : 0, '\0');
      if(n > 1) { WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), n, nullptr, nullptr); }
      utf8.push_back(std::move(s));
    }
  std::vector<char*> argv;
  for(std::string& s : utf8) { argv.push_back(s.data()); }
  argv.push_back(nullptr);
  _setmode(_fileno(stdout), _O_BINARY);
  return run(argc, argv.data());
}
#else
int main(int argc, char** argv) { return run(argc, argv); }
#endif
