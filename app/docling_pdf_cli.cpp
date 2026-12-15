// SPDX-License-Identifier: MIT
// docling-pdf, the command-line tool (docs/plans/review/cli-scoping.md): one command per API call or object, options
// named as the API's parameters, values as its enum members. Written against the C++ SDK only (include/).

#include <docling_pdf.hpp>

#include <cxxopts.hpp>

#include "cli/output.h"
#include "cli/png.h"
#include "cli/selection.h"
#include "cli/tables.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <locale>
#include <map>
#include <new>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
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
    "Experimental: commands, options and output names may change. Names follow docs/api/spec.md.";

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

  // One line on stderr: "docling-pdf: <category>: <message> (page N)", "(page N, image I)" for an IMAGES row, and in a
  // batch "(<file>)" or "(<file>, page N)".
  void report(const dp::Error& e, std::optional<int> page = std::nullopt, int image = -1, const std::string& file = {})
  {
    std::string line = "docling-pdf: " + category_name(e.category()) + ": " + e.what(), at = file;
    if(not page) { page = e.page_number(); }
    if(page) { at += (at.empty() ? "page " : ", page ") + std::to_string(*page) + (image >= 0 ? ", image " + std::to_string(image) : ""); }
    if(not at.empty()) { line += " (" + at + ")"; }
    std::string escaped; // one line (§1.8): control characters in a value or a file name are escaped
    for(const char ch : line)
      {
        const auto c = static_cast<unsigned char>(ch);
        if(c == '\n') { escaped += "\\n"; }
        else if(c == '\r') { escaped += "\\r"; }
        else if(c == '\t') { escaped += "\\t"; }
        else if(c < 0x20 or c == 0x7f)
          {
            char hex[5];
            std::snprintf(hex, sizeof hex, "\\x%02x", c);
            escaped += hex;
          }
        else { escaped += ch; }
      }
    std::fprintf(stderr, "%s\n", escaped.c_str());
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
      ("log-level", "set_log_level(level): info|warning|error|fatal (default fatal: only the CLI's one-line message; error, "
                    "warning or info bring the library's own log lines back)", cxxopts::value<std::string>(), "LEVEL")
      ("resources-dir", "set_resources_dir(utf8_path)", cxxopts::value<std::string>(), "PATH")
      ("version", "version() and abi_version()")
      ("h,help", "this help");
  }

  void apply_global(const cxxopts::ParseResult& r)
  {
    // Q149 (L284): fatal by default, the one stated exception to "defaults are the API's" (§1.2).
    const std::map<std::string, dp::LogLevel> levels = {{"info", dp::LogLevel::info}, {"warning", dp::LogLevel::warning},
                                                        {"error", dp::LogLevel::error}, {"fatal", dp::LogLevel::fatal}};
    dp::set_log_level(get_enum(r, "log-level", levels, dp::LogLevel::fatal));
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
      ("min-visible-clip-extent", "min_visible_clip_extent (default 1e-3)", cxxopts::value<std::string>(), "X")
      ("max-num-lines", "max_num_lines (default: no cap)", cxxopts::value<int>(), "N")
      ("max-num-bitmaps", "max_num_bitmaps (default: no cap)", cxxopts::value<int>(), "N");
  }

  // A comma list of exactly n numbers (a rect x0,y0,x1,y1, a colour r,g,b; §1.2); anything else is status 20.
  std::vector<double> number_list(const std::string& option, const std::string& text, std::size_t n)
  {
    std::vector<double> out;
    const char *p = text.data(), *const last = text.data() + text.size();
    const auto digits = [&](const char* q) { while(q != last and std::isdigit(static_cast<unsigned char>(*q))) { ++q; } return q; };
    while(true)
      {
        // -?(d+.?d*|.d+)([eE][+-]?d+)?, from_chars' decimal syntax (no leading space or '+'); std::from_chars for a
        // double needs macOS 26 in Apple's libc++, and the wheels target 14.0, so a classic-locale stream converts.
        const char* const sign_end = p + (p != last and *p == '-');
        const char* const int_end = digits(sign_end);
        const char* end = (int_end != last and *int_end == '.') ? digits(int_end + 1) : int_end;
        if(int_end == sign_end and end - int_end <= 1) { break; } // no digit before or after the point
        if(end != last and (*end == 'e' or *end == 'E'))
          {
            const char* const exp = end + 1 + (end + 1 != last and (end[1] == '+' or end[1] == '-'));
            if(digits(exp) != exp) { end = digits(exp); }
          }
        std::istringstream in(std::string(p, end));
        in.imbue(std::locale::classic());
        double v = 0;
        if(not(in >> v) or in.peek() != std::char_traits<char>::eof()) { break; } // out of range sets failbit
        out.push_back(v);
        if(end == last and out.size() == n) { return out; }
        if(end == last or *end != ',') { break; }
        p = end + 1;
      }
    throw dp::InvalidArgumentError("--" + option + " " + text + ": " +
                                   (n == 1 ? std::string("not a number") : "not " + std::to_string(n) + " numbers separated by commas"));
  }

  // One number, read whole (cxxopts' stream parse stops at the first character it cannot use: 0.1oops, 1,5).
  double number(const cxxopts::ParseResult& r, const std::string& option) { return number_list(option, r[option].as<std::string>(), 1)[0]; }

  dp::DecodeOptions get_decode(const cxxopts::ParseResult& r)
  {
    dp::DecodeOptions d;
    d.page_boundary = get_enum(r, "page-boundary",
                               std::map<std::string, dp::PageBoundary>{{"crop", dp::PageBoundary::crop}, {"media", dp::PageBoundary::media}},
                               d.page_boundary);
    for(const DecodeSwitch& s : decode_switches()) { d.*s.field = get_switch(r, s.name, d.*s.field); }
    if(r.count("min-visible-clip-extent")) { d.min_visible_clip_extent = number(r, "min-visible-clip-extent"); }
    if(r.count("max-num-lines")) { d.max_num_lines = r["max-num-lines"].as<int>(); }
    if(r.count("max-num-bitmaps")) { d.max_num_bitmaps = r["max-num-bitmaps"].as<int>(); }
    return d;
  }

  // §2.6, shown by the five commands with a batch mode.
  constexpr const char* batch_notes =
    "\nBatch mode: several PDF files, or one or more folders (their .pdf files; with --recursive their sub-folders'\n"
    "too; folder links are not followed), never both, write one file per input under -o DIR, which mirrors the input\n"
    "tree (a folder argument's name, then its sub-folders; a file argument directly in DIR). Each file's output is\n"
    "the single-file command's, byte for byte (except the measured timings values). The options apply to every\n"
    "input; --pages is resolved per file. A file that fails is reported with its path and skipped; a failure of the\n"
    "batch itself (a run, a write) stops it, finished files stay. A sub-folder that cannot be read is reported and\n"
    "skipped too. The exit status is the first skipped sub-folder's, else the first failed file's.\n"
    "Files are loaded in groups that close at 64 x threads selected pages or 1 GiB of files, one group at a time,\n"
    "and read in runs of at most 64 x threads pages; pages are written on up to --threads writer threads.\n";

  // ---- a command's command line -----------------------------------------------

  struct CommandLine
  {
    cxxopts::Options options;
    std::vector<std::string> groups;
    std::string notes;
    bool batch = false; // --help adds batch_notes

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
          std::printf("%s%s%s", options.help(groups).c_str(), notes.c_str(), batch ? batch_notes : "");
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
    std::vector<std::string> inputs; // a batch's (§2.6): several files, or folders
    bool batch = false, recursive = false;
  };

  // A page's serialized output; a dp::Error fails that page only (§1.8).
  using PageSerializer = std::function<std::string(const dp::Page&, int page_number)>;

  // A read's failures by (page, IMAGES row index or -1 for the page), reported in this order (§1.8).
  using Failures = std::map<std::pair<int, int>, dp::Error>;

  // Where a page's serialized output goes, nullopt for a failed page: the page-order writer (text, table, page,
  // geometry, images --list) or one file per page (render). A WriteError stops the command.
  using PagePut = std::function<void(int page_number, std::optional<std::string> bytes)>;

  // Opens the outputs once the document is loaded, from its page count and the sorted selected pages.
  using OpenOutputs = std::function<PagePut(int count, const std::vector<int>& pages)>;

  // Writer threads beside the parser's (§2.6): the cores the parser leaves free, at least 1 and at most --threads.
  unsigned writer_threads(const dp::ParserOptions& p)
  {
    const unsigned threads = static_cast<unsigned>(std::max(p.threads, 1)), cores = std::thread::hardware_concurrency();
    return std::clamp(cores > threads ? cores - threads : 1u, 1u, threads);
  }

  // One page's work on the writer pool (§2.6): serialize it, release it, put it, count it done in the run window. A
  // page failure goes to `fail`; anything else (a write error) fails the pool and stops the window, so the reader stops.
  void post_page(WriterPool& pool, RunWindow& window, std::size_t run, dp::PageResult result, const PageSerializer& serialize,
                 PagePut put, std::function<void(int, const dp::Error&)> fail)
  {
    pool.post([&window, run, result = std::optional<dp::PageResult>(std::move(result)), &serialize, put = std::move(put),
               fail = std::move(fail)]() mutable {
      try
        {
          const int page_number = result->page_number();
          std::optional<std::string> chunk;
          if(const auto e = result->error()) { fail(page_number, *e); }
          else
            {
              try
                {
                  chunk = serialize(result->page(), page_number);
                }
              catch(const dp::Error& e)
                {
                  // A file the CLI cannot write (images writes in `serialize`) stops the command; a read never
                  // raises the write category.
                  if(e.category() == dp::ErrorCategory::write) { throw; }
                  fail(page_number, e);
                }
            }
          result.reset(); // the page handle goes before the write
          put(page_number, std::move(chunk));
          window.done(run);
        }
      catch(...)
        {
          window.stop();
          throw;
        }
    });
  }

  // Loads the input, reads its selected pages in runs of 64 x threads pages and puts each page's output, serialized on
  // `writers` threads (0: on this one). A page that fails is reported and left out; the status is the category of the
  // first failure in (page, image) order. `failures` may already hold, or be given by `serialize`, failures of single
  // images (images, which needs writers = 0).
  int run_page_read(const Read& read, const OpenOutputs& open, const PageSerializer& serialize, Failures& failures, unsigned writers)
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
    // No page (a PDF without pages) fails as in a batch (§2.6, L287).
    if(pages.empty() or pages.back() > count)
      {
        throw dp::InvalidArgumentError(pages.empty() ? std::string("no page is selected")
                                                     : "page " + std::to_string(pages.back()) + " is beyond the document's " +
                                                         std::to_string(count) + " pages");
      }
    PagePut put; // opened once the first run is made, so a request the API refuses leaves no output behind
    RunWindow window;
    std::mutex failures_m;
    const auto fail = [&](int page_number, const dp::Error& e) {
      std::lock_guard<std::mutex> lock(failures_m);
      failures.emplace(std::pair(page_number, -1), e);
    };
    {
      WriterPool pool(writers); // joined before `put`'s writer and `failures` go
      const std::size_t slice = 64 * static_cast<std::size_t>(std::max(read.parser.threads, 1));
      for(std::size_t start = 0, run = 0; start < pages.size() and not pool.failed(); start += slice, ++run)
        {
          const std::vector<std::int32_t> part(pages.begin() + static_cast<std::ptrdiff_t>(start),
                                               pages.begin() + static_cast<std::ptrdiff_t>(std::min(start + slice, pages.size())));
          if(not window.admit(run, part.size())) { break; }
          dp::Run r = parser.run({dp::PageRequest::pages(doc, part, read.decode)});
          if(not put) { put = open(count, pages); }
          while(auto result = r.next())
            {
              post_page(pool, window, run, std::move(*result), serialize, put, fail);
              if(pool.failed())
                {
                  r.cancel();
                  break;
                }
            }
        }
      pool.finish();
    }
    for(const auto& [at, e] : failures) { report(e, at.first, at.second); }
    return failures.empty() ? 0 : status_of(failures.begin()->second);
  }

  // The reads with one output in page order: `header` first, `separator` between pages (§1.7).
  int read_pages_to_output(const Read& read, const std::string& header, const std::string& separator, const PageSerializer& serialize)
  {
    std::unique_ptr<PageOrderWriter> writer;
    Failures failures;
    return run_page_read(
      read,
      [&](int, const std::vector<int>& pages) {
        writer = std::make_unique<PageOrderWriter>(open_output(read.output), pages, header, separator);
        return PagePut([&](int page_number, std::optional<std::string> bytes) { writer->put(page_number, std::move(bytes)); });
      },
      serialize, failures, writer_threads(read.parser));
  }

  CommandLine page_read_command_line(const std::string& command, const std::string& summary,
                                     const std::string& output_help = "the output file; - or none: stdout; with several "
                                                                      "inputs, the output folder (required)",
                                     bool batch = true)
  {
    CommandLine c(command, summary, batch ? "IN... | DIR..." : "IN");
    c.options.add_options("Selection and output")
      ("pages", "the pages: a comma list of N, A-B and A- (1-based; default every page)", cxxopts::value<std::string>(), "SEL")
      ("o,output", output_help, cxxopts::value<std::string>(), "OUT");
    if(batch)
      {
        c.options.add_options("Selection and output")("recursive", "with folders: their sub-folders' .pdf files too");
        c.batch = true;
      }
    add_source(c.options);
    add_parser(c.options);
    add_decode(c.options);
    add_global(c.options);
    c.groups = {"Selection and output", "Source (Source::from_file, spec §4)", "Parser (ParserOptions, spec §5)",
                "Decode (DecodeOptions, spec §6.1)", "Global (spec §2)"};
    return c;
  }

  // `batch`: the command has a batch mode, taken for several inputs or a folder (§2.6).
  Read get_read(const cxxopts::ParseResult& r, bool batch = false)
  {
    Read read;
    read.inputs = r.count("input") ? r["input"].as<std::vector<std::string>>() : std::vector<std::string>{};
    read.batch = batch and (read.inputs.size() > 1 or (read.inputs.size() == 1 and fs::is_directory(utf8_path(read.inputs[0]))));
    if(not read.batch) { read.input = single_input(r); }
    read.recursive = r.count("recursive") > 0;
    read.output = get_output(r);
    read.pages = get_pages(r);
    read.parser = get_parser(r);
    read.decode = get_decode(r);
    if(not read.batch) { refuse_output_over_inputs(read.output, {read.input}); } // before any file is opened
    read.password = get_password(r, "password");
    return read;
  }

  // What a page read writes per input (§1.7, §2.6): one file of the pages in page order (header first, separator
  // between pages), or for render one PNG file per page. `extension` names a batch's files.
  struct ReadOutput
  {
    std::string header, separator, extension;
    bool file_per_page = false;
    PageSerializer serialize;
  };

  int run_read(const Read& read, const ReadOutput& out);

  int command_text(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("text", "Page::text(mode) of each page, pages separated by a form feed (spec §7).");
    c.options.add_options("Selection and output")("mode", "TextMode: plain|layout (default plain)", cxxopts::value<std::string>(), "MODE");
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const dp::TextMode mode = get_enum(*r, "mode", std::map<std::string, dp::TextMode>{{"plain", dp::TextMode::plain}, {"layout", dp::TextMode::layout}},
                                       dp::TextMode::plain);
    const Read read = get_read(*r, true);
    return run_read(read, {"", "\f", ".txt", false, [mode](const dp::Page& page, int) { return page.text(mode); }});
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
    std::vector<std::string> fields = table_fields(kind);
    if(r->count("fields"))
      {
        std::vector<std::string> known = fields;
        known.push_back("page_number"); // always the first column: naming it changes nothing
        fields = comma_list("fields", (*r)["fields"].as<std::string>(), known);
        std::erase(fields, "page_number");
      }
    const FileType type = get_file_type(*r);
    const Read read = get_read(*r, true);
    return run_read(read, {type == FileType::tsv ? tsv_header(fields, true) : "", "", type == FileType::tsv ? ".tsv" : ".jsonl", false,
                           [&](const dp::Page& page, int page_number) {
                             std::string out;
                             put_page_rows(out, Columns(page_table(page, kind), fields), page_number, type);
                             return out;
                           }});
  }

  int command_geometry(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("geometry", "Page::geometry() of each page as a table (spec §7), in the page frame.");
    c.options.add_options("Selection and output")("file-type", "tsv|jsonl (default tsv)", cxxopts::value<std::string>(), "TYPE");
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const FileType type = get_file_type(*r);
    const Read read = get_read(*r, true);
    std::vector<std::string> fields = {"width", "height", "rotation", "user_unit"};
    for(const char* box : {"media", "crop", "bleed", "trim", "art"})
      {
        for(const char* edge : {"x0", "y0", "x1", "y1"}) { fields.push_back(std::string(box) + "." + edge); }
      }
    return run_read(read, {type == FileType::tsv ? tsv_header(fields, true) : "", "", type == FileType::tsv ? ".tsv" : ".jsonl", false,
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
                                }});
  }

  // ---- page -----------------------------------------------------------------

  // The page JSON's sections in the spec's order (§8).
  const std::vector<std::string>& page_kinds()
  {
    static const std::vector<std::string> k = {"char_cells", "word_cells", "line_cells", "shapes", "images",
                                               "widgets", "hyperlinks", "annotations", "timings"};
    return k;
  }

  void put_rect(std::string& out, const dp::Rect& r)
  {
    out += "{\"x0\":";
    put_number(out, r.x0, FileType::jsonl);
    out += ",\"y0\":";
    put_number(out, r.y0, FileType::jsonl);
    out += ",\"x1\":";
    put_number(out, r.x1, FileType::jsonl);
    out += ",\"y1\":";
    put_number(out, r.y1, FileType::jsonl);
    out += '}';
  }

  int command_page(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("page", "The page JSON: one JSON line per page with its page_boundary, "
                                                   "Page::geometry() and one list of row objects per table kind (spec §7, §8).");
    c.options.add_options("Selection and output")
      ("kind", "the sections, a comma list of table kinds, written in the spec's order (default every kind but timings, "
               "less the kinds a Decode switch turns off)", cxxopts::value<std::string>(), "K,K");
    c.notes = "\nA row object has every field of its table (spec §8) in the API's order; U8 flags are true/false, enum\n"
              "columns their numbers, NaN is null. Positions are the page frame, origin bottom-left (spec §1.11), except\n"
              "the annotations' rect_x0 ... rect_y1 (PDF user space as stored). A kind named in --kind whose Decode switch\n"
              "is off is missing_content for every page.\n"
              // kept with the table of docs/migration/docling-parse.md; test_page_help_names_match_migration_table
              "\nFrom docling-core's SegmentedPdfPage (7.28.0) to the page JSON:\n"
              "  dimension                  -> geometry, plus page_boundary\n"
              "  dimension.angle            -> geometry.rotation\n"
              "  dimension.boundary_type    -> page_boundary (crop_box -> crop)\n"
              "  dimension.crop_bbox {l,t,r,b,coord_origin} (media, bleed, trim, art) -> geometry.crop {x0,y0,x1,y1}\n"
              "  dimension.rect             -> none: geometry.crop\n"
              "  char_cells, word_cells     -> char_cells, word_cells\n"
              "  textline_cells             -> line_cells\n"
              "  cell rect.r_x0 ... r_y3    -> r_x0 ... r_y3\n"
              "  cell text_direction        -> left_to_right (true/false)\n"
              "  cell index, rgba, orig, confidence, from_ocr -> none (the row's position is its index)\n"
              "  has_chars, has_words, has_lines -> the section is there or not\n"
              "  bitmap_resources           -> images (placements only; the pixels and bytes: docling-pdf images)\n"
              "  shapes points [[x, y], ...] -> shapes x, y (two arrays)\n"
              "  shape rgb_stroking {r,g,b}, rgb_filling -> rgb_stroking_r, _g, _b, rgb_filling_r, _g, _b\n"
              "  shape index, parent_id, coord_origin -> none\n"
              "  widgets rect, widget_text, widget_description, widget_field_name, widget_field_type,\n"
              "    widget_field_flags, widget_appearance_state -> widgets x0 ... y1, text, description, field_name,\n"
              "    field_type, field_flags, appearance_state (plus annotation)\n"
              "  hyperlinks rect, uri        -> hyperlinks x0 ... y1, uri (plus annotation)\n"
              "  lines                      -> none\n"
              "  new: the cells' x0 ... y1, space_width, has_clip_bbox, clip_*, mcid, artifact_type, artifact_subtype,\n"
              "    visibility; the annotations and timings tables\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const Read read = get_read(*r, true);
    std::vector<std::string> asked;
    if(r->count("kind")) { asked = comma_list("kind", (*r)["kind"].as<std::string>(), page_kinds()); }
    else
      {
        const dp::DecodeOptions& d = read.decode;
        const std::map<std::string, bool> off = {{"char_cells", not d.keep_char_cells}, {"word_cells", not d.create_word_cells},
                                                 {"line_cells", not d.create_line_cells}, {"shapes", not d.keep_shapes},
                                                 {"images", not d.keep_bitmaps},          {"timings", true}};
        for(const std::string& k : page_kinds())
          {
            if(not off.contains(k) or not off.at(k)) { asked.push_back(k); }
          }
      }
    std::vector<std::pair<std::string, int>> sections;
    for(const std::string& k : page_kinds())
      {
        if(std::find(asked.begin(), asked.end(), k) != asked.end()) { sections.emplace_back(k, table_kinds().find(k)->second); }
      }
    const char* boundary = read.decode.page_boundary == dp::PageBoundary::media ? "media" : "crop";
    return run_read(read, {"", "", ".jsonl", false, [&](const dp::Page& page, int page_number) {
      const dp::Geometry g = page.geometry();
      std::string out = "{\"page_number\":";
      put_integer(out, page_number);
      out += ",\"page_boundary\":";
      put_text(out, boundary, FileType::jsonl);
      out += ",\"geometry\":{\"width\":";
      put_number(out, g.width, FileType::jsonl);
      out += ",\"height\":";
      put_number(out, g.height, FileType::jsonl);
      out += ",\"rotation\":";
      put_integer(out, g.rotation);
      out += ",\"user_unit\":";
      put_number(out, g.user_unit, FileType::jsonl);
      for(const auto& [name, box] : {std::pair("media", &g.media), std::pair("crop", &g.crop), std::pair("bleed", &g.bleed),
                                     std::pair("trim", &g.trim), std::pair("art", &g.art)})
        {
          out += ',';
          put_key(out, name);
          put_rect(out, *box);
        }
      out += '}';
      for(const auto& [name, kind] : sections)
        {
          out += ',';
          put_key(out, name);
          put_json_rows(out, Columns(page_table(page, kind), table_fields(kind)));
        }
      out += "}\n";
      return out;
    }});
  }

  // ---- render and images: files in -o DIR (§1.7) ------------------------------

  struct RenderSwitch
  {
    const char* name;
    bool dp::RenderConfig::*field;
  };

  const std::vector<RenderSwitch>& render_switches()
  {
    static const std::vector<RenderSwitch> s = {
      {"render-text", &dp::RenderConfig::render_text},
      {"render-shapes", &dp::RenderConfig::render_shapes},
      {"render-shadings", &dp::RenderConfig::render_shadings},
      {"render-non-rect-clip-masks", &dp::RenderConfig::render_non_rect_clip_masks},
      {"render-soft-masks", &dp::RenderConfig::render_soft_masks},
      {"resolve-fonts", &dp::RenderConfig::resolve_fonts},
      {"use-embedded-fonts", &dp::RenderConfig::use_embedded_fonts},
      {"fit-glyph-bbox-to-target", &dp::RenderConfig::fit_glyph_bbox_to_target},
      {"draw-text-bbox", &dp::RenderConfig::draw_text_bbox},
      {"draw-text-basepoint", &dp::RenderConfig::draw_text_basepoint},
      {"display-widgets", &dp::RenderConfig::display_widgets},
    };
    return s;
  }

  const std::string render_group = "Render (RenderConfig, spec §7)";

  void add_render(cxxopts::Options& o)
  {
    o.add_options(render_group)
      ("scale", "scale: multiples of 72 ppi (default unset: scale 1, or the canvas's scale)", cxxopts::value<std::string>(), "X")
      ("canvas-width", "canvas_width in pixels (default 0: from the other side)", cxxopts::value<int>(), "N")
      ("canvas-height", "canvas_height in pixels (default 0: from the other side)", cxxopts::value<int>(), "N")
      ("crop", "crop: x0,y0,x1,y1 in the page frame (rendered after the page arrives, not on the workers)", cxxopts::value<std::string>(), "R")
      ("min-stroke-width", "min_stroke_width in device pixels (default 1)", cxxopts::value<std::string>(), "X")
      ("font-similarity-cutoff", "font_similarity_cutoff in [0, 1] (default 0.75)", cxxopts::value<std::string>(), "X")
      ("color-widgets", "color_widgets: r,g,b (default 0,153,255)", cxxopts::value<std::string>(), "C")
      ("glyph-bbox-cache-capacity", "glyph_bbox_cache_capacity (default 65536; 0: no cache)", cxxopts::value<std::int64_t>(), "N");
    const dp::RenderConfig defaults;
    for(const RenderSwitch& s : render_switches())
      {
        const bool d = defaults.*s.field;
        add_switch(o, render_group, s.name, d, snake(s.name) + " = " + (d ? "false" : "true"));
      }
  }

  dp::RenderConfig get_render(const cxxopts::ParseResult& r)
  {
    dp::RenderConfig c;
    if(r.count("scale")) { c.scale = number(r, "scale"); }
    if(r.count("canvas-width")) { c.canvas_width = r["canvas-width"].as<int>(); }
    if(r.count("canvas-height")) { c.canvas_height = r["canvas-height"].as<int>(); }
    if(r.count("crop"))
      {
        const auto v = number_list("crop", r["crop"].as<std::string>(), 4);
        c.crop = dp::Rect{v[0], v[1], v[2], v[3]};
      }
    if(r.count("min-stroke-width")) { c.min_stroke_width = number(r, "min-stroke-width"); }
    if(r.count("font-similarity-cutoff")) { c.font_similarity_cutoff = number(r, "font-similarity-cutoff"); }
    if(r.count("color-widgets"))
      {
        const std::string text = r["color-widgets"].as<std::string>();
        const auto v = number_list("color-widgets", text, 3);
        for(std::size_t i = 0; i < 3; ++i)
          {
            if(not(v[i] >= -1e9 and v[i] <= 1e9) or v[i] != static_cast<double>(static_cast<int>(v[i])))
              {
                throw dp::InvalidArgumentError("--color-widgets " + text + ": not three integers");
              }
            c.color_widgets[i] = static_cast<int>(v[i]); // the range is the API's to check
          }
      }
    if(r.count("glyph-bbox-cache-capacity")) { c.glyph_bbox_cache_capacity = r["glyph-bbox-cache-capacity"].as<std::int64_t>(); }
    for(const RenderSwitch& s : render_switches()) { c.*s.field = get_switch(r, s.name, c.*s.field); }
    return c;
  }

  // `--file-type` of render and images: png is the only one (Q139).
  void refuse_file_type_but_png(const cxxopts::ParseResult& r)
  {
    if(r.count("file-type") and r["file-type"].as<std::string>() != "png")
      {
        throw dp::InvalidArgumentError("--file-type " + r["file-type"].as<std::string>() + ": not one of png");
      }
  }

  // ASCII case folded, so two outputs that one case-insensitive file system would make one file are refused too.
  std::string folded(const fs::path& p)
  {
    std::string s = path_utf8(p.lexically_normal());
    for(char& c : s) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
    return s;
  }

  // `entry`, a file in `dir`, is one that <stem>-<digit>... (a page or image file of `stem`) names, by the file system's
  // own lookup: in any letter case or Unicode form where the file system folds them, in none where it does not.
  bool output_name_of(const fs::path& entry, const fs::path& dir, const std::string& stem)
  {
    const std::string name = path_utf8(entry.filename());
    for(std::size_t k = 0; k + 1 < name.size(); ++k)
      {
        if(name[k] == '-' and std::isdigit(static_cast<unsigned char>(name[k + 1])) and
           same_file(dir / utf8_path(stem + name.substr(k)), entry))
          {
            return true;
          }
      }
    return false;
  }

  // -o DIR, required. A file there that this input's outputs could replace must not be the input (§1.7, a link or a
  // hard link to it); checked before the load, so before anything is written. write_file() checks each output again.
  fs::path output_folder(const Read& read)
  {
    if(read.output == "-") { throw dp::InvalidArgumentError("-o DIR is required"); }
    const fs::path dir = utf8_path(read.output);
    const std::string stem = path_utf8(utf8_path(read.input).stem());
    std::error_code ec;
    for(fs::directory_iterator it(dir, ec), end; not ec and it != end; it.increment(ec))
      {
        if(output_name_of(it->path(), dir, stem)) { refuse_output_over_inputs(path_utf8(it->path()), {read.input}); }
      }
    return dir;
  }

  // Made if missing, once the input is loaded.
  void make_folder(const fs::path& dir)
  {
    std::error_code ec;
    fs::create_directories(dir, ec);
    if(not fs::is_directory(dir, ec)) { throw dp::WriteError("cannot make the folder " + path_utf8(dir)); }
  }

  // <stem>-<page number, zero-padded to the width of the page count> (§1.7).
  std::string page_file_stem(const std::string& input, int count, int page_number)
  {
    std::string n = std::to_string(page_number);
    const std::size_t width = std::to_string(count).size();
    if(n.size() < width) { n.insert(0, width - n.size(), '0'); }
    return path_utf8(utf8_path(input).stem()) + "-" + n;
  }

  std::string png_of(const dp::Image& image)
  {
    const auto pixels = image.pixels();
    return encode_png(image.width(), image.height(), image.stride(), pixels.as_span());
  }

  // ---- run_read: one input, or the batch (§2.6) -------------------------------

  int run_batch(const Read& read, const ReadOutput& out);

  int run_read(const Read& read, const ReadOutput& out)
  {
    if(read.batch) { return run_batch(read, out); }
    if(not out.file_per_page) { return read_pages_to_output(read, out.header, out.separator, out.serialize); }
    const fs::path dir = output_folder(read);
    Failures failures;
    return run_page_read(
      read,
      [&](int count, const std::vector<int>&) {
        make_folder(dir);
        return PagePut([&dir, &read, count](int page_number, std::optional<std::string> png) {
          if(png) { write_file(dir / utf8_path(page_file_stem(read.input, count, page_number) + ".png"), *png, utf8_path(read.input)); }
        });
      },
      out.serialize, failures, writer_threads(read.parser));
  }

  // One input of a batch and the folder its outputs go to: -o DIR mirrors the input tree.
  struct BatchInput
  {
    fs::path path, folder;
    std::string shown; // in messages
  };

  // `p` is `folder` or inside it, links followed.
  bool inside(const fs::path& p, const fs::path& folder)
  {
    const auto real = [](const fs::path& x) {
      std::error_code ec;
      fs::path r = fs::weakly_canonical(x, ec);
      if(ec) { r = fs::absolute(x).lexically_normal(); }
      return r.has_filename() ? r : r.parent_path();
    };
    const fs::path rel = real(p).lexically_relative(real(folder));
    return not rel.empty() and *rel.begin() != "..";
  }

  // The inputs by file size, so the same-file check (§1.7) compares only files of one size.
  class InputIndex
  {
  public:
    explicit InputIndex(const std::vector<BatchInput>& inputs): inputs_(inputs) {}

    // The input that `p` is the same file as, or npos.
    std::size_t find(const fs::path& p) const
    {
      std::error_code ec;
      const std::uintmax_t size = fs::file_size(p, ec);
      if(ec) { return npos; }
      for(auto [it, end] = by_size_.equal_range(size); it != end; ++it)
        {
          if(same_file(p, inputs_[it->second].path)) { return it->second; }
        }
      return npos;
    }

    void add(std::size_t i)
    {
      std::error_code ec;
      const std::uintmax_t size = fs::file_size(inputs_[i].path, ec);
      if(not ec) { by_size_.emplace(size, i); }
    }

    static constexpr std::size_t npos = std::size_t(-1);

  private:
    const std::vector<BatchInput>& inputs_;
    std::multimap<std::uintmax_t, std::size_t> by_size_;
  };

  // The complete input list (§2.6), checked before anything is written: files or folders, not both; a folder's .pdf
  // files in path order (sub-folders with --recursive, folder links not followed); no file reached twice, no two
  // inputs writing one output, no -o inside an input folder, no output that is an input.
  // A sub-folder that cannot be read is reported and skipped, like a file (B125); `skipped` is the first one's status.
  std::vector<BatchInput> batch_inputs(const Read& read, const ReadOutput& out, const fs::path& dir, int& skipped)
  {
    std::size_t folders = 0;
    for(const std::string& a : read.inputs) { folders += fs::is_directory(utf8_path(a)) ? 1 : 0; }
    if(folders != 0 and folders != read.inputs.size()) { throw dp::InvalidArgumentError("give PDF files or folders, not both"); }
    std::vector<BatchInput> inputs;
    std::map<std::string, std::string> names; // folded folder name -> argument
    for(const std::string& a : read.inputs)
      {
        const fs::path arg = utf8_path(a);
        if(folders == 0)
          {
            inputs.push_back({arg, dir, a});
            continue;
          }
        if(inside(dir, arg)) { throw dp::InvalidArgumentError("the output folder " + read.output + " is inside the input folder " + a); }
        fs::path name = fs::absolute(arg).lexically_normal(); // its last name: docs for docs/, ./docs; the current one's for .
        if(not name.has_filename()) { name = name.parent_path(); }
        name = name.filename();
        if(const auto [it, fresh] = names.emplace(folded(name), a); not fresh)
          {
            throw dp::InvalidArgumentError("the input folders " + it->second + " and " + a + " have one name: their outputs would mix");
          }
        const fs::path base = arg.has_filename() ? arg : arg.parent_path();
        std::vector<fs::path> found;
        const auto take = [&](const fs::directory_entry& e) {
          std::error_code ec;
          std::string ext = path_utf8(e.path().extension());
          for(char& c : ext) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
          if(ext == ".pdf" and e.is_regular_file(ec)) { found.push_back(e.path()); } // a link to a file is a file
        };
        std::error_code ec;
        if(read.recursive)
          {
            for(fs::recursive_directory_iterator it(base, ec), end; not ec and it != end; it.increment(ec))
              {
                std::error_code sub;
                if(it->is_directory(sub) and not it->is_symlink(sub) and (fs::directory_iterator(it->path(), sub), sub))
                  {
                    const dp::IoError e("cannot read the folder: " + sub.message());
                    report(e, std::nullopt, -1, path_utf8(it->path()));
                    if(skipped == 0) { skipped = status_of(e); }
                    it.disable_recursion_pending();
                    continue;
                  }
                take(*it);
              }
          }
        else
          {
            for(fs::directory_iterator it(base, ec), end; not ec and it != end; it.increment(ec)) { take(*it); }
          }
        if(ec) { throw dp::IoError("cannot read the folder " + a + ": " + ec.message()); }
        std::sort(found.begin(), found.end());
        for(const fs::path& f : found) { inputs.push_back({f, dir / name / f.lexically_relative(base).parent_path(), path_utf8(f)}); }
      }

    InputIndex index(inputs);
    std::map<std::string, std::size_t> stems; // folded output folder / stem -> input
    for(std::size_t i = 0; i < inputs.size(); ++i)
      {
        if(const std::size_t j = index.find(inputs[i].path); j != InputIndex::npos)
          {
            throw dp::InvalidArgumentError("the inputs " + inputs[j].shown + " and " + inputs[i].shown + " are the same file");
          }
        index.add(i);
        const fs::path stem = inputs[i].folder / inputs[i].path.stem();
        if(const auto [it, fresh] = stems.emplace(folded(stem), i); not fresh)
          {
            throw dp::InvalidArgumentError("the inputs " + inputs[it->second].shown + " and " + inputs[i].shown +
                                           " would write the same output " + path_utf8(stem) + (out.file_per_page ? "-N.png" : out.extension));
          }
      }
    // §1.7: an existing file a batch output would replace must not be an input.
    const auto refuse = [&](const fs::path& target) {
      if(const std::size_t j = index.find(target); j != InputIndex::npos)
        {
          throw dp::InvalidArgumentError("the output " + path_utf8(target) + " is the input " + inputs[j].shown);
        }
    };
    if(not out.file_per_page)
      {
        for(const BatchInput& in : inputs) { refuse(in.folder / utf8_path(path_utf8(in.path.stem()) + out.extension)); }
        return inputs;
      }
    // render: a file in an output folder that an input's page files there name (output_name_of) must not be an input.
    // run_batch checks each page file again, against every input.
    std::set<std::string> seen;
    for(const BatchInput& in : inputs)
      {
        if(not seen.insert(folded(in.folder)).second) { continue; }
        std::error_code ec;
        for(fs::directory_iterator it(in.folder, ec), end; not ec and it != end; it.increment(ec))
          {
            if(index.find(it->path()) == InputIndex::npos) { continue; }
            for(const BatchInput& other : inputs)
              {
                if(other.folder == in.folder and output_name_of(it->path(), other.folder, path_utf8(other.path.stem())))
                  {
                    refuse(it->path());
                  }
              }
          }
      }
    return inputs;
  }

  // A group's file, loaded on its parser, with its selected pages.
  struct Loaded
  {
    std::size_t input;
    dp::DocumentId doc;
    int count;
    std::vector<int> pages;
  };

  // A group closes at 64 x threads selected pages or at this many bytes of files (shown in batch_notes): a memory
  // guard, since a loaded file keeps its bytes; high enough that a large file shares its group with others.
  constexpr std::uintmax_t group_bytes = std::uintmax_t(1) << 30;

  // §2.6: groups of files loaded on one parser, one group at a time (load, run, unload; loading is a small share),
  // each group read in runs of at most 64 x threads pages, pages serialized and written on the writer pool, at most two
  // runs outstanding. A file that fails is reported and skipped; a failure of the batch itself (a run, a write) stops
  // it: no new run, the running one cancelled, the writers joined, unfinished files removed, finished files kept.
  int run_batch(const Read& read, const ReadOutput& out)
  {
    if(read.output == "-") { throw dp::InvalidArgumentError("-o DIR is required with several inputs or a folder"); }
    int skipped = 0;
    const std::vector<BatchInput> inputs = batch_inputs(read, out, utf8_path(read.output), skipped);
    InputIndex index(inputs); // render: each page file against every input, not only its own (§1.7)
    for(std::size_t i = 0; i < inputs.size(); ++i) { index.add(i); }
    const std::size_t bound = 64 * static_cast<std::size_t>(std::max(read.parser.threads, 1));

    // By (input, page or 0 for the file, -1), reported in this order, never by arrival.
    std::map<std::tuple<std::size_t, int, int>, dp::Error> failures;
    std::mutex failures_m;
    const auto fail = [&](std::size_t input, int page, const dp::Error& e) {
      std::lock_guard<std::mutex> lock(failures_m);
      failures.emplace(std::tuple(input, page, -1), e);
    };
    struct Stopped // the batch stops; its cause is in `failures` already
    {
    };

    std::vector<std::unique_ptr<PageOrderWriter>> writers(inputs.size()); // a stopped batch discards the unfinished
    std::vector<PagePut> puts(inputs.size());
    const auto open = [&](const Loaded& f) {
      const BatchInput& in = inputs[f.input];
      make_folder(in.folder);
      PagePut put;
      if(out.file_per_page)
        {
          put = [&in, &inputs, &index, count = f.count](int page_number, std::optional<std::string> png) {
            if(not png) { return; }
            const fs::path target = in.folder / utf8_path(page_file_stem(path_utf8(in.path), count, page_number) + ".png");
            if(const std::size_t j = index.find(target); j != InputIndex::npos)
              {
                throw dp::InvalidArgumentError("the output " + path_utf8(target) + " is the input " + inputs[j].shown);
              }
            write_file(target, *png, in.path);
          };
        }
      else
        {
          writers[f.input] = std::make_unique<PageOrderWriter>(
            std::make_unique<FileSink>(in.folder / utf8_path(path_utf8(in.path.stem()) + out.extension)), f.pages, out.header, out.separator);
          put = [w = writers[f.input].get()](int page_number, std::optional<std::string> bytes) { w->put(page_number, std::move(bytes)); };
        }
      puts[f.input] = [put = std::move(put), &fail, input = f.input](int page_number, std::optional<std::string> bytes) {
        try
          {
            put(page_number, std::move(bytes));
          }
        catch(const dp::Error& e)
          {
            fail(input, 0, e); // a file that cannot be written stops the batch (§2.6)
            throw Stopped{};
          }
      };
    };

    dp::Parser parser(read.parser);
    std::size_t cursor = 0; // the next input to load
    const auto load_group = [&] {
      std::vector<Loaded> group;
      std::size_t pages = 0;
      std::uintmax_t bytes = 0;
      while(cursor < inputs.size())
        {
          std::error_code ec;
          std::uintmax_t size = fs::file_size(inputs[cursor].path, ec);
          if(ec) { size = 0; }
          if(not group.empty() and bytes + size > group_bytes) { break; }
          const std::size_t i = cursor++;
          try
            {
              dp::DocumentId doc{};
              {
                const dp::Source source = dp::Source::from_file(path_utf8(inputs[i].path), read.password);
                doc = parser.load(source);
              }
              const int count = parser.page_count(doc);
              std::vector<int> selected = docling_pdf_cli::read_pages(read.pages, count);
              // Resolved per file: one request naming a page beyond its document fails the whole run (spec §6.1).
              if(selected.empty() or selected.back() > count)
                {
                  parser.unload(doc);
                  throw dp::InvalidArgumentError(selected.empty() ? std::string("no page is selected")
                                                                  : "page " + std::to_string(selected.back()) + " is beyond the document's " +
                                                                      std::to_string(count) + " pages");
                }
              pages += selected.size();
              bytes += size;
              group.push_back({i, doc, count, std::move(selected)});
            }
          catch(const dp::Error& e)
            {
              fail(i, 0, e);
              continue;
            }
          // The file that reaches a bound closes the group (its page count is known only once it is loaded); a group
          // past the page bound runs in slices.
          if(pages >= bound or bytes >= group_bytes) { break; }
        }
      return group;
    };

    RunWindow window;
    std::size_t stop_input = 0; // the input a failure of the reading thread is ranked with
    {
      WriterPool pool(writer_threads(read.parser));
      try
        {
          try
            {
              for(std::size_t run = 0;;)
                {
                  const std::vector<Loaded> group = load_group();
                  if(group.empty()) { break; }
                  std::map<dp::DocumentId, std::size_t> by_doc;
                  std::vector<std::pair<std::size_t, int>> flat; // (file in the group, page), in input then page order
                  for(std::size_t k = 0; k < group.size(); ++k)
                    {
                      by_doc.emplace(group[k].doc, k);
                      for(const int p : group[k].pages) { flat.emplace_back(k, p); }
                    }
                  for(std::size_t start = 0; start < flat.size(); start += bound, ++run)
                    {
                      const std::size_t end = std::min(start + bound, flat.size());
                      std::vector<dp::PageRequest> requests;
                      for(std::size_t i = start; i < end;)
                        {
                          const std::size_t k = flat[i].first;
                          std::vector<std::int32_t> part;
                          for(; i < end and flat[i].first == k; ++i) { part.push_back(flat[i].second); }
                          requests.push_back(dp::PageRequest::pages(group[k].doc, std::move(part), read.decode));
                        }
                      stop_input = group[flat[start].first].input;
                      if(not window.admit(run, end - start)) { throw Stopped{}; }
                      dp::Run r = parser.run(requests);
                      for(const dp::PageRequest& q : requests)
                        {
                          const Loaded& f = group[by_doc.at(q.document())];
                          stop_input = f.input;
                          if(not puts[f.input]) { open(f); }
                        }
                      while(auto result = r.next())
                        {
                          const std::size_t input = group[by_doc.at(result->document())].input;
                          post_page(pool, window, run, std::move(*result), out.serialize, puts[input],
                                    [&fail, input](int page_number, const dp::Error& e) { fail(input, page_number, e); });
                          if(pool.failed())
                            {
                              r.cancel();
                              throw Stopped{};
                            }
                        }
                    }
                  for(const Loaded& f : group) { parser.unload(f.doc); }
                }
              pool.finish();
            }
          catch(const Stopped&)
            {
              pool.stop(); // a writer's own exception (not a Stopped already in `failures`) is ranked below
            }
        }
      catch(const Stopped&)
        {
        }
      catch(const dp::Error& e)
        {
          fail(stop_input, 0, e);
        }
      catch(const std::bad_alloc&)
        {
          fail(stop_input, 0, dp::InternalError("out of memory"));
        }
      catch(const std::exception& e)
        {
          fail(stop_input, 0, dp::InternalError(e.what()));
        }
    } // the pool drops what is queued and joins
    writers.clear(); // a stopped batch's unfinished files: no temporary file is left
    for(const auto& [at, e] : failures)
      {
        const auto& [input, page, image] = at;
        report(e, page > 0 ? std::optional<int>(page) : std::nullopt, image, inputs[input].shown);
      }
    if(skipped != 0) { return skipped; }
    return failures.empty() ? 0 : status_of(failures.begin()->second);
  }

  int command_render(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("render", "Page::render(config) of each page as one PNG file, RGBA with straight alpha (spec §7).",
                                           "the output folder (required, made if missing): <stem>-<page>.png per page");
    c.options.add_options("Selection and output")("file-type", "png (the only one)", cxxopts::value<std::string>(), "TYPE");
    add_render(c.options);
    c.groups.insert(c.groups.begin() + 3, render_group);
    c.notes = "\nThe pages are requested renderable and rendered on the parser's threads with this config; with --crop\n"
              "each page is rendered after it arrives. The pixels are the same on both routes (spec §7). render needs\n"
              "shapes, bitmaps and one cell kind: --no-keep-shapes, --no-keep-bitmaps or all three cell switches off is\n"
              "the API's invalid_argument. A file of the same name is replaced; each is written to a temporary name and\n"
              "renamed on its own, so a failed page leaves no file and the others stay.\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    refuse_file_type_but_png(*r);
    Read read = get_read(*r, true);
    const dp::RenderConfig config = get_render(*r);
    read.decode.renderable = true;
    if(not config.crop) { read.decode.eager = config; } // an eager config cannot have a crop (spec §6.1)
    return run_read(read, {"", "", ".png", true, [&](const dp::Page& page, int) { return png_of(page.render(config)); }});
  }

  std::string image_format_name(dp::ImageFormat f)
  {
    switch(f)
      {
      case dp::ImageFormat::jpeg: return "jpeg";
      case dp::ImageFormat::jpx: return "jpx";
      case dp::ImageFormat::jbig2: return "jbig2";
      case dp::ImageFormat::ccitt: return "ccitt";
      case dp::ImageFormat::raw: return "raw";
      }
    return std::to_string(static_cast<int>(f)); // a newer value keeps its number
  }

  std::string color_model_name(dp::ColorModel m)
  {
    switch(m)
      {
      case dp::ColorModel::gray: return "gray";
      case dp::ColorModel::rgb: return "rgb";
      case dp::ColorModel::cmyk: return "cmyk";
      case dp::ColorModel::bilevel: return "bilevel";
      case dp::ColorModel::other: return "other";
      }
    return std::to_string(static_cast<int>(m));
  }

  int command_images(int argc, char** argv)
  {
    CommandLine c = page_read_command_line("images", "Each IMAGES row's image, visible or not: Page::decoded_image(i) as PNG, or with "
                                                     "--encoded Page::encoded_image(i).bytes() (spec §9).",
                                           "the output folder (required, made if missing): <stem>-<page>-<index>.<ext>; "
                                           "with --list a file, - or none: stdout",
                                           false);
    c.options.add_options("Selection and output")
      ("encoded", "the encoded bytes, with the extension of their ImageFormat (jpeg, jpx, jbig2, ccitt, raw)")
      ("list", "no files: a table of the EncodedImage members and size")
      ("file-type", "png (default; the only one for files), or with --list tsv|jsonl (default tsv)", cxxopts::value<std::string>(), "TYPE");
    c.notes = "\nThe encoded bytes are not always the stored stream: a Flate-only image's bytes are a JPEG re-encode, and a\n"
              "JPEG is re-encoded when its decode, depth, colour space or mask needs it; JBIG2 and CCITT bytes lack their\n"
              "parameters (/JBIG2Globals, /DecodeParms); raw is defiltered samples (spec §9). An image without bytes writes\n"
              "no file and is missing_content. A decoded image can fail on its own (unsupported: 16 bits per component,\n"
              "/Lab; damaged; internal): it is reported and the other images are written. images needs keep_bitmaps.\n"
              "The --list columns: page_number, index, name, format, color_model, width, height, bits_per_component,\n"
              "box.x0 ... box.y1 (the page frame) and size (the byte count).\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const bool list = r->count("list") > 0, encoded = r->count("encoded") > 0;
    if(list and encoded) { throw dp::InvalidArgumentError("--list writes no image files; --encoded does not apply"); }
    if(not list) { refuse_file_type_but_png(*r); }
    const FileType type = list ? get_file_type(*r) : FileType::tsv;
    Read read = get_read(*r);
    read.decode.keep_image_bytes = true; // enough for both the encoded and the decoded images (§2.4)
    if(list)
      {
        const std::vector<std::string> fields = {"index", "name", "format", "color_model", "width", "height",
                                                 "bits_per_component", "box.x0", "box.y0", "box.x1", "box.y1", "size"};
        return read_pages_to_output(read, type == FileType::tsv ? tsv_header(fields, true) : "", "",
                                    [&](const dp::Page& page, int page_number) {
                                      std::string out;
                                      const auto images = page.encoded_images();
                                      for(std::size_t i = 0; i < images.size(); ++i)
                                        {
                                          const dp::EncodedImage& im = images[i];
                                          const dp::Rect box = im.box();
                                          std::size_t f = 0;
                                          const auto next = [&] {
                                            out += type == FileType::tsv ? '\t' : ',';
                                            if(type == FileType::jsonl) { put_key(out, fields[f]); }
                                            ++f;
                                          };
                                          if(type == FileType::jsonl) { out += "{\"page_number\":"; }
                                          put_integer(out, page_number);
                                          next();
                                          put_integer(out, static_cast<std::int64_t>(i));
                                          next();
                                          put_text(out, im.name(), type);
                                          next();
                                          put_text(out, image_format_name(im.format()), type);
                                          next();
                                          put_text(out, color_model_name(im.color_model()), type);
                                          next();
                                          put_integer(out, im.width());
                                          next();
                                          put_integer(out, im.height());
                                          next();
                                          put_integer(out, im.bits_per_component());
                                          for(const double v : {box.x0, box.y0, box.x1, box.y1})
                                            {
                                              next();
                                              put_number(out, v, type);
                                            }
                                          next();
                                          put_integer(out, static_cast<std::int64_t>(im.bytes().size()));
                                          out += type == FileType::jsonl ? "}\n" : "\n";
                                        }
                                      return out;
                                    });
      }
    const fs::path dir = output_folder(read);
    Failures failures;
    int count = 0;
    return run_page_read(
      read,
      [&](int page_count, const std::vector<int>&) {
        make_folder(dir);
        count = page_count;
        return PagePut([](int, std::optional<std::string>) {}); // each image is written by the serializer
      },
      [&](const dp::Page& page, int page_number) {
        const std::size_t rows = page.images().size();
        const std::string stem = page_file_stem(read.input, count, page_number);
        for(std::size_t i = 0; i < rows; ++i)
          {
            std::string bytes, extension = "png";
            try
              {
                if(encoded)
                  {
                    const dp::EncodedImage im = page.encoded_image(i);
                    const auto b = im.bytes();
                    if(b.size() == 0) { throw dp::MissingContentError("the image has no bytes"); }
                    bytes.assign(reinterpret_cast<const char*>(b.as_span().data()), b.size());
                    extension = image_format_name(im.format());
                  }
                else { bytes = png_of(page.decoded_image(i)); }
              }
            catch(const dp::Error& e)
              {
                failures.emplace(std::pair(page_number, static_cast<int>(i)), e); // this image only (§1.8)
                continue;
              }
            write_file(dir / utf8_path(stem + "-" + std::to_string(i) + "." + extension), bytes, utf8_path(read.input));
          }
        return std::string();
      },
      failures, 0); // the serializer writes and adds to `failures`: on this thread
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

  // ---- the edits (§2.2) ---------------------------------------------------------

  // The command line of an edit: its own options, then the Editor, Output, Source and Global groups.
  CommandLine edit_command_line(const std::string& command, const std::string& summary, const std::string& positional)
  {
    CommandLine c(command, summary, positional);
    c.options.add_options("Output file")
      ("o,output", "the output file (never an input, also not through a link)", cxxopts::value<std::string>(), "OUT")
      ("in-place", "replace the input instead (atomically, as write_to_path)");
    add_switch(c.options, "Editor (EditorOptions, spec §11)", "strict", false, "strict = true");
    add_switch(c.options, "Editor (EditorOptions, spec §11)", "preserve-page-labels", true, "preserve_page_labels = false");
    const std::string g = "Output (set_output_options, spec §11)";
    add_switch(c.options, g, "compress-streams", true, "compress_streams = false");
    c.options.add_options(g)("object-streams", "object_streams: preserve|generate|disable (default preserve)",
                             cxxopts::value<std::string>(), "MODE");
    add_switch(c.options, g, "linearize", false, "linearize = true");
    add_source(c.options);
    add_global(c.options);
    c.groups = {"Output file", "Editor (EditorOptions, spec §11)", g, "Source (Source::from_file, spec §4)", "Global (spec §2)"};
    return c;
  }

  // The Output group's values (compress_streams, object_streams, linearize); nullopt when none is given.
  struct EditOutputOptions
  {
    bool compress;
    dp::ObjectStreams object_streams;
    bool linearize;
  };

  std::optional<EditOutputOptions> edit_output_options(const cxxopts::ParseResult& r)
  {
    const std::map<std::string, dp::ObjectStreams> streams = {{"preserve", dp::ObjectStreams::preserve},
                                                              {"generate", dp::ObjectStreams::generate},
                                                              {"disable", dp::ObjectStreams::disable}};
    const EditOutputOptions o{get_switch(r, "compress-streams", true), get_enum(r, "object-streams", streams, dp::ObjectStreams::preserve),
                              get_switch(r, "linearize", false)};
    if(r.count("compress-streams") or r.count("no-compress-streams") or r.count("object-streams") or r.count("linearize") or
       r.count("no-linearize"))
      {
        return o;
      }
    return std::nullopt;
  }

  // An edit's output (§1.7): -o OUT or --in-place, exactly one; -o is never an input or an append source. Checked
  // before any file is opened.
  std::string get_edit_output(const cxxopts::ParseResult& r, const std::string& input, const std::vector<std::string>& sources)
  {
    edit_output_options(r); // a malformed Output option is status 20 before any file is opened (§1.8)
    const bool in_place = r.count("in-place") > 0;
    if(in_place == (r.count("output") > 0)) { throw dp::InvalidArgumentError("give exactly one of -o OUT and --in-place"); }
    if(in_place) { return input; }
    const std::string output = r["output"].as<std::string>();
    if(output == "-") { throw dp::InvalidArgumentError("an edit writes a file: -o - (stdout) is not one"); }
    // as the reads' FileSink (status 20), not the library's write refusal (12)
    if(is_special_output(utf8_path(output)))
      {
        throw dp::InvalidArgumentError("the output " + output + " is not a regular file");
      }
    std::vector<std::string> inputs = {input};
    inputs.insert(inputs.end(), sources.begin(), sources.end());
    refuse_output_over_inputs(output, inputs);
    return output;
  }

  // Opens the input as the editor (C9). `plain`: refuse an encrypted input, which the edit would write unencrypted
  // (C11, Q144).
  dp::PdfEditor open_editor(const cxxopts::ParseResult& r, const std::string& input, const std::string& command, bool plain)
  {
    dp::EditorOptions options;
    options.strict = get_switch(r, "strict", false);
    options.preserve_page_labels = get_switch(r, "preserve-page-labels", true);
    dp::PdfEditor editor(dp::Source::from_file(input, get_password(r, "password")), options);
    if(plain and editor.info().encryption().encrypted)
      {
        throw dp::InvalidArgumentError(command + " would write the encrypted " + input +
                                       " unencrypted; remove its encryption first (docling-pdf remove-encryption)");
      }
    return editor;
  }

  // Sets the output options given (none given: the API's defaults stay) and writes atomically (write_to_path).
  int write_edit(dp::PdfEditor& editor, const cxxopts::ParseResult& r, const std::string& output)
  {
    if(const auto o = edit_output_options(r)) { editor.set_output_options(o->compress, o->object_streams, o->linearize); }
    editor.write_to_path(output);
    return 0;
  }

  int command_remove_encryption(int argc, char** argv)
  {
    CommandLine c = edit_command_line("remove-encryption", "PdfEditor::remove_encryption() (spec §11): the input written unencrypted.", "IN");
    c.notes = "\nThe input's --password opens it. The one edit that takes an encrypted input (append and remove-page refuse one).\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    const std::string input = single_input(*r), output = get_edit_output(*r, input, {});
    dp::PdfEditor editor = open_editor(*r, input, "remove-encryption", false);
    editor.remove_encryption();
    return write_edit(editor, *r, output);
  }

  int command_remove_page(int argc, char** argv)
  {
    CommandLine c = edit_command_line("remove-page", "PdfEditor::remove_page(page_no, clean, detach_references) per page, highest first (spec §11).", "IN");
    c.options.add_options("Selection")
      ("pages", "the pages to remove: a comma list of N, A-B and A- (1-based)", cxxopts::value<std::string>(), "SEL")
      ("keep", "the pages to keep; every other page is removed", cxxopts::value<std::string>(), "SEL");
    add_switch(c.options, "Selection", "clean", false, "clean = true");
    add_switch(c.options, "Selection", "detach-references", true, "detach_references = false");
    c.groups.insert(c.groups.begin(), "Selection");
    c.notes = "\nExactly one of --pages and --keep (never every page by omission); a selection that removes every page is\n"
              "refused. An encrypted input is refused: remove-encryption first.\n";
    const auto r = c.parse(argc, argv);
    if(not r) { return 0; }
    if((r->count("pages") > 0) == (r->count("keep") > 0)) { throw dp::InvalidArgumentError("give exactly one of --pages and --keep"); }
    const bool keep = r->count("keep") > 0;
    const Selection selection = parse_selection((*r)[keep ? "keep" : "pages"].as<std::string>());
    const bool clean = get_switch(*r, "clean", false), detach = get_switch(*r, "detach-references", true);
    const std::string input = single_input(*r), output = get_edit_output(*r, input, {});
    dp::PdfEditor editor = open_editor(*r, input, "remove-page", true);
    const int count = editor.page_count();
    const std::vector<int> chosen = read_pages(selection, count); // sorted, de-duplicated
    std::vector<int> remove = chosen;
    if(keep)
      {
        if(chosen.back() > count)
          {
            throw dp::InvalidArgumentError("page " + std::to_string(chosen.back()) + " is beyond the document's " +
                                           std::to_string(count) + " pages");
          }
        remove.clear();
        for(int p = 1; p <= count; ++p)
          {
            if(not std::binary_search(chosen.begin(), chosen.end(), p)) { remove.push_back(p); }
          }
      }
    else if(static_cast<int>(remove.size()) >= count and remove.back() <= count)
      {
        throw dp::InvalidArgumentError("the selection removes every page");
      }
    // From the highest down: the API resolves each number against the current page list (§1.4), and a page past
    // the document is the API's to refuse before anything is removed.
    for(auto p = remove.rbegin(); p != remove.rend(); ++p) { editor.remove_page(*p, clean, detach); }
    return write_edit(editor, *r, output);
  }

  // append's source options (§2.2), each for the nearest source before it; true: the option takes a value.
  const std::map<std::string, bool> append_source_options = {{"pages", true},          {"password", true},
                                                             {"password-file", true},  {"before-page-no", true},
                                                             {"outline-item", true},   {"import-outline", false},
                                                             {"no-import-outline", false}};

  struct AppendSource
  {
    std::string path;
    std::vector<std::string> args; // its source options
  };

  // Splits append's arguments by hand, before cxxopts reads each part (§5): the command-wide arguments (IN last, after
  // "--"; IN's --password before the first source) and each source with its options. A source option before the first
  // source, other than --password or --password-file, is refused.
  std::vector<std::string> split_append(const cxxopts::Options& options, int argc, char** argv, std::vector<AppendSource>& sources)
  {
    std::set<std::string> takes_value; // the command-wide options' names that take a value
    for(const std::string& g : options.groups())
      {
        for(const auto& o : options.group_help(g).options)
          {
            if(o.is_boolean) { continue; } // an option with an optional value (implicit_value) would need its own rule here
            takes_value.insert(o.l.begin(), o.l.end());
            if(not o.s.empty()) { takes_value.insert(o.s); }
          }
      }
    std::vector<std::string> wide, in;
    bool positional_only = false;
    for(int i = 2; i < argc; ++i)
      {
        const std::string a = argv[i];
        if(not positional_only and a == "--")
          {
            positional_only = true;
            continue;
          }
        if(positional_only or a.size() < 2 or a[0] != '-')
          {
            if(in.empty()) { in.push_back(a); }
            else { sources.push_back({a, {}}); }
            continue;
          }
        const bool long_form = a[1] == '-';
        const std::size_t eq = a.find('=');
        const std::string name = long_form ? a.substr(2, eq == std::string::npos ? std::string::npos : eq - 2) : a.substr(1, 1);
        const bool attached = long_form ? eq != std::string::npos : a.size() > 2;
        const auto source_option = long_form ? append_source_options.find(name) : append_source_options.end();
        std::vector<std::string>* to = &wide;
        bool value = takes_value.count(name) > 0;
        if(source_option != append_source_options.end())
          {
            value = source_option->second;
            if(not sources.empty()) { to = &sources.back().args; }
            else if(name != "password" and name != "password-file")
              {
                throw dp::InvalidArgumentError("--" + name + " is a source option: give it after the source it is for");
              }
          }
        to->push_back(a);
        if(value and not attached and i + 1 < argc) { to->push_back(argv[++i]); }
      }
    wide.push_back("--");
    wide.insert(wide.end(), in.begin(), in.end());
    return wide;
  }

  // One source's options, each at most once; their syntax is checked here, before any file is opened.
  cxxopts::ParseResult parse_append_source(const AppendSource& s)
  {
    cxxopts::Options o("append source");
    o.add_options()("pages", "", cxxopts::value<std::string>())("before-page-no", "", cxxopts::value<int>())(
      "outline-item", "", cxxopts::value<std::string>())("import-outline", "")("no-import-outline", "");
    add_source(o);
    std::vector<const char*> args = {"append"};
    for(const std::string& a : s.args) { args.push_back(a.c_str()); }
    auto r = o.parse(static_cast<int>(args.size()), args.data());
    for(const auto& [name, value] : append_source_options)
      {
        if(r.count(name) > 1) { throw dp::InvalidArgumentError("--" + name + " is given twice for the source " + s.path); }
      }
    get_switch(r, "import-outline", true);
    if(r.count("pages")) { parse_selection(r["pages"].as<std::string>()); }
    if(r.count("password") and r.count("password-file")) { get_password(r, "password"); }
    return r;
  }

  dp::AppendOptions append_options(const cxxopts::ParseResult& r, const dp::Source& source)
  {
    dp::AppendOptions a;
    a.import_outline = get_switch(r, "import-outline", true);
    if(r.count("before-page-no")) { a.before_page_no = r["before-page-no"].as<int>(); }
    if(r.count("outline-item")) { a.outline_item = r["outline-item"].as<std::string>(); }
    // the given order, repeats kept (§1.4); a page past the source is the API's to refuse
    if(r.count("pages")) { a.page_nos = expand_selection(parse_selection(r["pages"].as<std::string>()), dp::page_count(source)); }
    return a;
  }

  int command_append(int argc, char** argv)
  {
    CommandLine c = edit_command_line("append", "PdfEditor::append(source, AppendOptions) once per source, in order, on IN opened as the editor (spec §11).",
                                      "IN SOURCE [source options] [SOURCE [source options] ...]");
    const std::string g = "Each source (AppendOptions, spec §11)";
    c.options.add_options(g)
      ("pages", "page_nos: a comma list of N, A-B and A- (1-based, the given order, repeats kept; default every page)",
       cxxopts::value<std::string>(), "SEL")
      ("before-page-no", "before_page_no (default: after the last page)", cxxopts::value<int>(), "N")
      ("outline-item", "outline_item: a new top-level bookmark above the copied pages", cxxopts::value<std::string>(), "TITLE");
    add_switch(c.options, g, "import-outline", true, "import_outline = false");
    c.groups.insert(c.groups.begin() + 1, g);
    c.notes = "\nThe source options are --pages, --password, --password-file, --before-page-no, --no-import-outline and\n"
              "--outline-item. Each belongs to the nearest source before it, at most once per source; before the first\n"
              "source only --password and --password-file may appear, and they open IN. Every other option may appear\n"
              "anywhere; -- ends the options. Sources are appended in the order given, and --before-page-no is resolved\n"
              "against the document as the previous sources left it. IN keeps its own document data (its /Info, XMP,\n"
              "form, page labels). An encrypted IN is refused: remove-encryption first.\n";
    std::vector<AppendSource> sources;
    const std::vector<std::string> wide = split_append(c.options, argc, argv, sources);
    std::vector<char*> args = {argv[0], argv[1]};
    for(const std::string& a : wide) { args.push_back(const_cast<char*>(a.c_str())); }
    const auto r = c.parse(static_cast<int>(args.size()), args.data());
    if(not r) { return 0; }
    const std::string input = single_input(*r);
    if(sources.empty()) { throw dp::InvalidArgumentError("give at least one source after IN"); }
    std::vector<std::string> paths;
    std::vector<cxxopts::ParseResult> options;
    for(const AppendSource& s : sources)
      {
        paths.push_back(s.path);
        options.push_back(parse_append_source(s));
      }
    const std::string output = get_edit_output(*r, input, paths);
    dp::PdfEditor editor = open_editor(*r, input, "append", true);
    for(std::size_t i = 0; i < sources.size(); ++i)
      {
        const dp::Source source = dp::Source::from_file(sources[i].path, get_password(options[i], "password"));
        editor.append(source, append_options(options[i], source));
      }
    return write_edit(editor, *r, output);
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
    {"page", "each page's geometry and tables as one JSON line", &command_page},
    {"geometry", "each page's geometry as a table", &command_geometry},
    {"text", "each page's text", &command_text},
    {"table", "one page table (cells, shapes, images, ...) by its field names", &command_table},
    {"render", "each page as a PNG file", &command_render},
    {"images", "each image as a PNG file, its encoded bytes, or a list", &command_images},
    {"append", "an edit: the pages of other PDF files appended", &command_append},
    {"remove-page", "an edit: pages removed", &command_remove_page},
    {"remove-encryption", "an edit: the input written unencrypted", &command_remove_encryption},
  };

  void print_usage(std::FILE* to)
  {
    std::fprintf(to, "Usage: docling-pdf <command> [options] IN\n\n%s\n\nCommands:\n", experimental);
    for(const Command& c : commands) { std::fprintf(to, "  %-18s %s\n", c.name, c.summary); }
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
  // The library's DLL (docling_pdf-0.1.dll natively, docling_pdf.dll in the wheel) is delay-loaded (CMakeLists.txt):
  // before its first call, search this folder and, in the wheel, delvewheel's docling_pdf.libs beside it, which
  // holds the DLL's renamed C++ runtime.
  std::wstring exe(32768, L'\0');
  exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
  const std::filesystem::path dir = std::filesystem::path(exe).parent_path();
  const std::filesystem::path libs = dir.parent_path() / L"docling_pdf.libs";
  std::error_code ec;
  SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  AddDllDirectory(dir.c_str());
  if(std::filesystem::is_directory(libs, ec)) { AddDllDirectory(libs.c_str()); }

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
  _setmode(_fileno(stderr), _O_BINARY);  // a message ends in "\n" on every system (Q168)
  return run(argc, argv.data());
}
#else
int main(int argc, char** argv) { return run(argc, argv); }
#endif
