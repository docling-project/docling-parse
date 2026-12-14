// SPDX-License-Identifier: MIT

// C++ SDK conformance (plan §15.1): every row of <conformance>/slice.tsv, docinfo.tsv and editor.tsv
// (4e.1: through a PdfEditor) through include/docling_pdf.hpp, plus the C++-only `closed` case. Compiled against
// include/ only, linked against the shared library.
//
//   sdk_conformance <conformance dir> <asset dir>
//
// view_after_release is plan §14 3b's ASan exit in C++: a column, a text column
// and image pixels stay valid after their page is closed and the run, parser and
// source are gone, because each view retains its owner (scoping §6.3).

#include <docling_pdf.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace dp = docling_pdf;

// ICPP1: `run.next()->page()` and `->error()` give copies, so a `const&` bound to them cannot dangle.
static_assert(not std::is_reference_v<decltype(std::declval<std::optional<dp::PageResult>>()->page())>);
static_assert(not std::is_reference_v<decltype(std::declval<std::optional<dp::PageResult>>()->error())>);
// Q94: an output enum holds a value newer than this header (the getters' static_cast keeps the number).
static_assert(std::int32_t(static_cast<dp::PixelFormat>(99)) == 99 and std::int32_t(static_cast<dp::ImageFormat>(99)) == 99
              and std::int32_t(static_cast<dp::ColorModel>(99)) == 99
              and std::int32_t(static_cast<dp::EncryptionMethod>(99)) == 99);

static_assert(std::random_access_iterator<dp::Column<double>::iterator>);
static_assert(std::random_access_iterator<dp::TextColumn::iterator>);
static_assert(std::input_iterator<dp::Run::iterator>);
static_assert(not std::is_copy_constructible_v<dp::Parser> and not std::is_copy_constructible_v<dp::Run>);

// Borrowed views (a span, a string_view or span row, an iterator) cannot come from a temporary owner;
// a scalar row is a copy and may.
template<typename C> concept span_from_temporary = requires { std::declval<C>().as_span(); };
template<typename C> concept row_from_temporary = requires { std::declval<C>()[0]; };
template<typename C> concept iterator_from_temporary = requires { std::declval<C>().begin(); };
template<typename C> concept data_from_temporary = requires { std::declval<C>().data(); };
static_assert(not span_from_temporary<dp::Column<std::uint8_t>> and span_from_temporary<const dp::Column<std::uint8_t>&>);
static_assert(not data_from_temporary<dp::Column<double>> and data_from_temporary<const dp::Column<double>&>);
static_assert(not data_from_temporary<const dp::TextColumn&>); // scalar columns only
static_assert(not row_from_temporary<dp::TextColumn> and not row_from_temporary<dp::SpanColumn<double>>);
static_assert(row_from_temporary<dp::Column<double>> and row_from_temporary<const dp::TextColumn&>);
static_assert(not iterator_from_temporary<dp::Column<double>> and not iterator_from_temporary<dp::Run>);

namespace
{
  struct row_t
  {
    int line = 0;
    std::string file, verb, exp_raw;
    std::vector<std::string> args, exp;
    std::vector<double> argn, expn;
    double tol = 0;
    std::vector<std::pair<std::string, std::string>> opts; // decode options: the name=value args
    bool editor = false; // a row of editor.tsv (4e.1): the document is read through a PdfEditor
  };

  std::string conformance_dir, asset_dir;
  int failures = 0;

  // Numbers are read with from_chars: locale-independent.
  double number(const std::string& s)
  {
    double v = 0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
  }

  std::vector<std::string> split(const std::string& field)
  {
    std::vector<std::string> out;
    if(field == "-") { return out; }
    std::string tok;
    for(char c : field + " ")
      {
        if(c == ' ' or c == ',')
          {
            if(not tok.empty()) { out.push_back(tok); }
            tok.clear();
          }
        else { tok += c; }
      }
    return out;
  }

  std::vector<row_t> read_fixture(const std::string& path, bool editor = false)
  {
    std::vector<row_t> rows;
    std::ifstream in(path);
    std::string line;
    for(int lineno = 1; std::getline(in, line); ++lineno)
      {
        if(not line.empty() and line.back() == '\r') { line.pop_back(); }
        if(line.empty() or line[0] == '#') { continue; }
        std::vector<std::string> f;
        std::stringstream ss(line);
        for(std::string field; std::getline(ss, field, '\t');) { f.push_back(field); }
        if(f.size() != 5)
          {
            std::fprintf(stderr, "%s:%d: expected 5 tab-separated fields\n", path.c_str(), lineno);
            return {};
          }
        row_t r;
        r.line = lineno;
        r.editor = editor;
        r.file = f[0];
        r.verb = f[1];
        r.exp_raw = f[3];
        for(auto& a : split(f[2]))
          {
            if(auto eq = a.find('='); eq != std::string::npos) { r.opts.emplace_back(a.substr(0, eq), a.substr(eq + 1)); }
            else { r.args.push_back(a); }
          }
        r.exp = split(f[3]);
        for(auto& a : r.args) { r.argn.push_back(number(a)); }
        for(auto& e : r.exp) { r.expn.push_back(number(e)); }
        auto tol = split(f[4]);
        r.tol = tol.empty() ? 0.0 : number(tol[0]);
        rows.push_back(r);
      }
    return rows;
  }

  void fail(const row_t& r, const std::string& what)
  {
    std::fprintf(stderr, "FAIL line %d (%s %s): %s\n", r.line, r.file.c_str(), r.verb.c_str(), what.c_str());
    ++failures;
  }

  void expect(const row_t& r, bool cond, const std::string& what)
  {
    if(not cond) { fail(r, what); }
  }

  void expect_near(const row_t& r, double got, double want, double tol)
  {
    if(std::isnan(want) ? not std::isnan(got) : not(std::fabs(got - want) <= tol)) // an expected nan matches NaN
      {
        fail(r, std::to_string(got) + ", expected " + std::to_string(want) + " +- " + std::to_string(tol));
      }
  }

  const char* category_name(dp::ErrorCategory c)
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
      default: return "?";
      }
  }

  // The SDK throws each category as its own type (no slicing to Error, scoping §3.6).
  bool has_category_type(const dp::Error& e)
  {
    switch(e.category())
      {
      case dp::ErrorCategory::password: return dynamic_cast<const dp::PasswordError*>(&e) != nullptr;
      case dp::ErrorCategory::damaged: return dynamic_cast<const dp::DamagedError*>(&e) != nullptr;
      case dp::ErrorCategory::unsupported: return dynamic_cast<const dp::UnsupportedError*>(&e) != nullptr;
      case dp::ErrorCategory::io: return dynamic_cast<const dp::IoError*>(&e) != nullptr;
      case dp::ErrorCategory::unknown: return dynamic_cast<const dp::UnknownError*>(&e) != nullptr;
      case dp::ErrorCategory::over_limit: return dynamic_cast<const dp::OverLimitError*>(&e) != nullptr;
      case dp::ErrorCategory::invalid_argument: return dynamic_cast<const dp::InvalidArgumentError*>(&e) != nullptr;
      case dp::ErrorCategory::missing_content: return dynamic_cast<const dp::MissingContentError*>(&e) != nullptr;
      case dp::ErrorCategory::closed: return dynamic_cast<const dp::ClosedError*>(&e) != nullptr;
      case dp::ErrorCategory::fatal: return dynamic_cast<const dp::FatalError*>(&e) != nullptr;
      case dp::ErrorCategory::internal: return dynamic_cast<const dp::InternalError*>(&e) != nullptr;
      case dp::ErrorCategory::invalid_edit: return dynamic_cast<const dp::InvalidEditError*>(&e) != nullptr;
      case dp::ErrorCategory::stale_handle: return dynamic_cast<const dp::StaleHandleError*>(&e) != nullptr;
      case dp::ErrorCategory::write: return dynamic_cast<const dp::WriteError*>(&e) != nullptr;
      default: return false;
      }
  }

  // Runs `call` and compares the outcome ("ok" or the error's category) with `want`;
  // `password_supplied`: what a PasswordError must say.
  void expect_status(const row_t& r, const std::string& want, const std::function<void()>& call,
                     std::optional<bool> password_supplied = std::nullopt)
  {
    std::string got = "ok";
    try
      {
        call();
      }
    catch(const dp::Error& e)
      {
        got = category_name(e.category());
        expect(r, std::string(e.what()).size() > 0, "an error without a message");
        expect(r, has_category_type(e), std::string("thrown as Error, not as its category's type: ") + got);
        if(const auto* p = dynamic_cast<const dp::PasswordError*>(&e); p and password_supplied)
          {
            expect(r, p->password_supplied() == *password_supplied, "password_supplied");
          }
      }
    expect(r, got == want, "status " + got + ", expected " + want);
  }

  // Reads a run to its end: the pages' numbers, sorted (L62: no order is promised).
  std::vector<int> drain(const row_t& r, dp::Run& run, std::optional<dp::DocumentId> doc = std::nullopt)
  {
    std::vector<int> pages;
    while(auto result = run.next())
      {
        expect(r, bool(*result) and (not doc or result->document() == *doc)
                    and result->page().number() == result->page_number(), "unexpected run result");
        pages.push_back(result->page_number());
      }
    std::sort(pages.begin(), pages.end());
    return pages;
  }

  void expect_pages(const row_t& r, const std::vector<int>& pages, std::size_t from = 0)
  {
    std::vector<int> want;
    for(std::size_t i = from; i < r.expn.size(); ++i) { want.push_back(int(r.expn[i])); }
    expect(r, pages == want, "pages of the run");
  }

  // An expected status name rather than a value.
  bool is_status_name(const std::string& s)
  {
    return s == "ok" or s == "invalid_argument" or s == "missing_content" or s == "stale_handle" or s == "internal";
  }

  // The render options (4c.1): name=value args that go to a RenderConfig, not to the request.
  const std::vector<std::string> render_options = {
    "canvas_width", "canvas_height", "crop", "format", "render_text", "render_shapes", "render_shadings",
    "render_non_rect_clip_masks", "render_soft_masks", "min_stroke_width", "resolve_fonts", "use_embedded_fonts",
    "font_similarity_cutoff", "fit_glyph_bbox_to_target", "draw_text_bbox", "draw_text_basepoint", "display_widgets",
    "color_widgets", "glyph_bbox_cache_capacity"};

  bool is_render_option(const std::string& name)
  {
    return std::find(render_options.begin(), render_options.end(), name) != render_options.end();
  }

  // The editor options (4e.1): name=value args of editor.tsv for the editor's open, not the request.
  // edited=1: set_output_options() after the open, which puts the editor in edit mode.
  bool is_editor_option(const std::string& name)
  {
    return name == "strict" or name == "read_only" or name == "preserve_page_labels" or name == "edited"
           or name == "password" or name == "do" or name == "then";
  }

  std::optional<std::string> editor_option(const row_t& r, const std::string& name)
  {
    for(const auto& [n, value] : r.opts)
      {
        if(n == name) { return value; }
      }
    return std::nullopt;
  }

  // The parser option of a run row (5c part 1): it goes to the Parser, not to the request.
  const std::string release_option = "release_native_memory_every_n_pages";

  bool editor_flag(const row_t& r, const std::string& name, bool fallback)
  {
    const auto value = editor_option(r, name);
    return value ? *value != "0" : fallback;
  }

  // L338: what the system qpdf 11 cannot process is not tested against it (as tests/c/c_consumer.c qpdf11_cannot):
  // no recovery without a trailer (damaged_page.pdf, as B30), no page-tree /Resources repair warning.
  bool qpdf11_cannot(const row_t& r)
  {
    const char* qpdf = std::getenv("DOCLING_PDF_TEST_SYSTEM_QPDF");
    const bool strict = editor_flag(r, "strict", false);
    return qpdf != nullptr and std::string(qpdf) == "11"
           and ((r.file == "damaged_page.pdf" and not strict) or (r.file == "docinfo_damaged.pdf" and strict));
  }

  bool has_render_options(const row_t& r)
  {
    return std::any_of(r.opts.begin(), r.opts.end(), [](const auto& o) { return is_render_option(o.first); });
  }

  // A value a:b:c:d as numbers.
  std::vector<double> numbers(const std::string& value)
  {
    std::vector<double> out;
    std::stringstream ss(value);
    for(std::string part; std::getline(ss, part, ':');) { out.push_back(number(part)); }
    return out;
  }

  // The row's render options, scale args[scale_arg] unless it is "-".
  dp::RenderConfig render_config_of(const row_t& r, std::size_t scale_arg)
  {
    dp::RenderConfig c;
    if(r.args.at(scale_arg) != "-") { c.scale = r.argn[scale_arg]; }
    const std::map<std::string, bool dp::RenderConfig::*> flags = {
      {"render_text", &dp::RenderConfig::render_text},
      {"render_shapes", &dp::RenderConfig::render_shapes},
      {"render_shadings", &dp::RenderConfig::render_shadings},
      {"render_non_rect_clip_masks", &dp::RenderConfig::render_non_rect_clip_masks},
      {"render_soft_masks", &dp::RenderConfig::render_soft_masks},
      {"resolve_fonts", &dp::RenderConfig::resolve_fonts},
      {"use_embedded_fonts", &dp::RenderConfig::use_embedded_fonts},
      {"fit_glyph_bbox_to_target", &dp::RenderConfig::fit_glyph_bbox_to_target},
      {"draw_text_bbox", &dp::RenderConfig::draw_text_bbox},
      {"draw_text_basepoint", &dp::RenderConfig::draw_text_basepoint},
      {"display_widgets", &dp::RenderConfig::display_widgets}};
    for(const auto& [name, value] : r.opts)
      {
        const auto v = numbers(value);
        if(not is_render_option(name)) { continue; }
        if(auto it = flags.find(name); it != flags.end()) { c.*(it->second) = v.at(0) != 0; }
        else if(name == "canvas_width") { c.canvas_width = int(v.at(0)); }
        else if(name == "canvas_height") { c.canvas_height = int(v.at(0)); }
        else if(name == "crop") { c.crop = dp::Rect{v.at(0), v.at(1), v.at(2), v.at(3)}; }
        else if(name == "format") { c.format = dp::PixelFormat(int(v.at(0))); }
        else if(name == "min_stroke_width") { c.min_stroke_width = v.at(0); }
        else if(name == "font_similarity_cutoff") { c.font_similarity_cutoff = v.at(0); }
        else if(name == "color_widgets") { c.color_widgets = {int(v.at(0)), int(v.at(1)), int(v.at(2))}; }
        else if(name == "glyph_bbox_cache_capacity") { c.glyph_bbox_cache_capacity = std::int64_t(v.at(0)); }
      }
    return c;
  }

  // The row's decode options over `renderable`.
  dp::DecodeOptions options_of(const row_t& r, bool renderable)
  {
    dp::DecodeOptions o{.renderable = renderable};
    const std::map<std::string, bool dp::DecodeOptions::*> flags = {
      {"renderable", &dp::DecodeOptions::renderable},
      {"keep_shapes", &dp::DecodeOptions::keep_shapes},
      {"keep_bitmaps", &dp::DecodeOptions::keep_bitmaps},
      {"keep_clips", &dp::DecodeOptions::keep_clips},
      {"keep_char_cells", &dp::DecodeOptions::keep_char_cells},
      {"create_word_cells", &dp::DecodeOptions::create_word_cells},
      {"create_line_cells", &dp::DecodeOptions::create_line_cells},
      {"keep_glyphs", &dp::DecodeOptions::keep_glyphs},
      {"char_normalization", &dp::DecodeOptions::char_normalization},
      {"apply_actual_text", &dp::DecodeOptions::apply_actual_text},
      {"detect_occluded_text", &dp::DecodeOptions::detect_occluded_text},
      {"remove_duplicate_cells", &dp::DecodeOptions::remove_duplicate_cells},
      {"keep_image_bytes", &dp::DecodeOptions::keep_image_bytes}};
    const std::map<std::string, std::int32_t> boxes = {
      {"media", DPDF_BOX_MEDIA}, {"crop", DPDF_BOX_CROP}, {"bleed", DPDF_BOX_BLEED}, {"trim", DPDF_BOX_TRIM},
      {"art", DPDF_BOX_ART}};
    for(const auto& [name, value] : r.opts)
      {
        if(is_render_option(name) or is_editor_option(name) or name == release_option) { continue; }
        if(auto it = flags.find(name); it != flags.end()) { o.*(it->second) = number(value) != 0; }
        else if(name == "page_boundary") { o.page_boundary = dp::PageBoundary(boxes.at(value)); }
        else if(name == "min_visible_clip_extent") { o.min_visible_clip_extent = number(value); }
        else if(name == "max_num_lines") { o.max_num_lines = int(number(value)); }
        else if(name == "max_num_bitmaps") { o.max_num_bitmaps = int(number(value)); }
        else { throw dp::Error(dp::ErrorCategory::internal, "unknown option " + name); }
      }
    return o;
  }

  // A request from the selection tokens args[at..end): all | range a b | pages a b ...
  dp::PageRequest request_of(const row_t& r, std::size_t at, std::size_t end, dp::DocumentId doc)
  {
    const auto options = options_of(r, false);
    if(at < end and r.args[at] == "range")
      {
        return dp::PageRequest::range(doc, int(r.argn[at + 1]), int(r.argn[at + 2]), options);
      }
    if(at < end and r.args[at] == "pages")
      {
        return dp::PageRequest::pages(doc, std::vector<std::int32_t>(r.argn.begin() + std::ptrdiff_t(at) + 1,
                                                                     r.argn.begin() + std::ptrdiff_t(end)),
                                      options);
      }
    return dp::PageRequest::all(doc, options);
  }

  // The requests of the args, split at "/".
  std::vector<dp::PageRequest> requests_of(const row_t& r, dp::DocumentId doc)
  {
    std::vector<dp::PageRequest> out;
    for(std::size_t at = 0; at < r.args.size();)
      {
        auto end = std::size_t(std::find(r.args.begin() + std::ptrdiff_t(at), r.args.end(), "/") - r.args.begin());
        out.push_back(request_of(r, at, end, doc));
        at = end + 1;
      }
    return out;
  }

  int log_counts[4] = {};

  std::string path_of(const row_t& r) { return conformance_dir + "/" + r.file; }

  // One document, run to the end.
  // `info encryption <password | ->` (4d.2) reads an encrypted document.
  std::optional<std::string> password_of(const row_t& r)
  {
    if(r.verb == "info" and r.args.size() > 1 and r.args[0] == "encryption" and r.args[1] != "-") { return r.args[1]; }
    return std::nullopt;
  }

  // A password token (4f.1): plain text, t+HEX (text given by its UTF-8 bytes) or x+HEX (bytes); nullopt for
  // plain text.
  std::optional<dp::Password> password_token(const std::string& token)
  {
    if(token.size() < 2 or token[1] != '+' or (token[0] != 't' and token[0] != 'x')) { return std::nullopt; }
    std::string bytes;
    for(std::size_t i = 2; i + 1 < token.size(); i += 2) { bytes.push_back(char(std::stoi(token.substr(i, 2), nullptr, 16))); }
    return token[0] == 't' ? dp::Password::text(bytes) : dp::Password::bytes(std::as_bytes(std::span(bytes)));
  }

  // The password of a token: none ("-" or no token), plain text, or a t+/x+ token.
  std::optional<dp::Password> token_password(const std::optional<std::string>& token)
  {
    if(not token or *token == "-") { return std::nullopt; }
    return password_token(*token).value_or(dp::Password::text(*token));
  }

  // A source of `path` with the password token, if any.
  dp::Source token_source(const std::string& path, const std::optional<std::string>& token)
  {
    return dp::Source::from_file(path, token_password(token));
  }

  // A JSON token (4f.2), as c_consumer.c json_token: ; is a comma, ~ a colon, _ a space.
  std::string json_token(std::string t)
  {
    for(char& c : t) { c = c == ';' ? ',' : c == '~' ? ':' : c == '_' ? ' ' : c; }
    return t;
  }

  // The encryption algorithm of an engine name; another name is a value outside the enum.
  dp::EncryptionAlgorithm algorithm_of(const std::string& name)
  {
    const std::map<std::string, dp::EncryptionAlgorithm> names{
      {"RC4-40", dp::EncryptionAlgorithm::rc4_40},   {"RC4-128", dp::EncryptionAlgorithm::rc4_128},
      {"AES-128", dp::EncryptionAlgorithm::aes_128}, {"AES-256-R5", dp::EncryptionAlgorithm::aes_256_r5},
      {"AES-256", dp::EncryptionAlgorithm::aes_256}};
    const auto it = names.find(name);
    return it == names.end() ? static_cast<dp::EncryptionAlgorithm>(99) : it->second;
  }

  // 4f.2 (b) edit tokens: given unless "-" (or past the end); a '/'-separated list; r/g/b; four numbers at a[i].
  bool given(const std::vector<std::string>& e, std::size_t i) { return i < e.size() and e[i] != "-"; }
  std::vector<std::string> list(const std::optional<std::string>& token)
  {
    std::vector<std::string> items;
    if(not token) { return items; }
    for(std::size_t start = 0;;)
      {
        const auto end = token->find('/', start);
        items.push_back(token->substr(start, end - start));
        if(end == std::string::npos) { return items; }
        start = end + 1;
      }
  }
  std::array<double, 3> color(const std::string& token)
  {
    const auto c = list(token);
    return {number(c.at(0)), number(c.at(1)), number(c.at(2))};
  }
  // A value-set token (Q84), as c_consumer.c set_value: names[i] is first + i; "#n" the number n, to pass a number
  // outside the set; another token -1, outside every set.
  template<typename E>
  E set_value(const std::string& token, std::initializer_list<const char*> names, E first)
  {
    if(token.starts_with('#')) { return E(std::stoi(token.substr(1))); }
    auto value = std::int32_t(first);
    for(const char* name : names)
      {
        if(token == name) { return E(value); }
        ++value;
      }
    return E(-1);
  }
  template<typename E>
  std::optional<E> set_value(const std::optional<std::string>& token, std::initializer_list<const char*> names, E first)
  {
    return token ? std::optional<E>(set_value(*token, names, first)) : std::nullopt;
  }
  dp::StandardFont font(const std::string& token)
  {
    return set_value(token, {"Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique", "Times-Roman",
                             "Times-Bold", "Times-Italic", "Times-BoldItalic", "Courier", "Courier-Bold",
                             "Courier-Oblique", "Courier-BoldOblique"},
                     dp::StandardFont::helvetica);
  }
  // A picture token, as c_consumer.c picture_token: w/h/colorspace/fill/jpeg/invert/alpha/dpix/dpiy/rotate.
  dp::Picture picture(const std::string& token)
  {
    const auto f = list(token);
    dp::Picture p;
    p.width = int(number(f.at(0))), p.height = int(number(f.at(1)));
    p.colorspace = set_value(f.at(2), {"gray", "rgb", "cmyk"}, dp::Colorspace::gray);
    const std::size_t components = f[2] == "gray" ? 1 : f[2] == "cmyk" ? 4 : 3;
    const std::size_t pixels = std::size_t(std::max(p.width, 0)) * std::size_t(std::max(p.height, 0));
    p.is_jpeg = f.at(4) == "1", p.invert = f.at(5) == "1";
    p.data.assign(p.is_jpeg ? 16 : pixels * components, std::uint8_t(number(f.at(3))));
    if(f.at(6) != "-") { p.alpha.assign(pixels, std::uint8_t(number(f[6]))); }
    if(f.at(7) != "-") { p.dpi = std::array<double, 2>{number(f[7]), number(f.at(8))}; }
    p.rotate = int(number(f.at(9)));
    return p;
  }
  dp::Rect rect_at(const std::vector<double>& a, std::size_t i) { return {a.at(i), a.at(i + 1), a.at(i + 2), a.at(i + 3)}; }
  bool flag_at(const std::vector<double>& a, std::size_t i) { return i < a.size() and a[i] != 0; }

  // Applies the edit tokens `e` (4e.2), as tests/c/c_consumer.c apply_edit (the ops and their args);
  // returns the number the edit returns (a page number, a count, remove_attachment 1 or 0), else 0.
  int apply_edit(dp::PdfEditor& ed, const std::vector<std::string>& e)
  {
    std::vector<double> a;
    for(const auto& t : e) { a.push_back(number(t)); }
    const std::string& op = e.at(0);
    const int p = e.size() > 1 ? int(a[1]) : 0;
    const auto source = [&](std::size_t i) { return dp::Source::from_file(conformance_dir + "/" + e.at(i)); };
    const auto at = [&](std::size_t i) { return e.at(i) == "-" ? std::nullopt : std::optional<int>(int(a[i])); };
    // token i, nullopt for "-" (Python's None); _ is a space
    const auto text = [&](std::size_t i) -> std::optional<std::string> {
      if(i >= e.size() or e[i] == "-") { return std::nullopt; }
      std::string t = e[i];
      std::replace(t.begin(), t.end(), '_', ' ');
      return t;
    };
    const auto bytes = [](const std::string& t) { return std::as_bytes(std::span(t.data(), t.size())); };
    // a source page view (4e.2c), as c_consumer.c source_view: "self", another editor (dropped at once: the view
    // keeps it), "!file" made stale by a blank page before page 1
    const auto view = [&](std::size_t file, std::size_t page) {
      if(e.at(file) == "self") { return ed.get_page(int(a.at(page))); }
      const bool stale = e[file][0] == '!';
      dp::PdfEditor other(dp::Source::from_file(conformance_dir + "/" + e[file].substr(stale ? 1 : 0)));
      auto v = other.get_page(int(a.at(page)));
      if(stale) { (void)other.insert_blank_page(1, 10, 10); }
      return v;
    };
    if(op == "remove_page") { ed.remove_page(p, a.at(2) != 0, a.at(3) != 0); }
    else if(op == "move_page") { ed.move_page(p, int(a.at(2))); }
    else if(op == "rotate_page") { ed.rotate_page(p, int(a.at(2))); }
    else if(op == "set_page_rotation") { ed.set_page_rotation(p, int(a.at(2))); }
    else if(op == "set_page_box")
      {
        const auto box = set_value(e.at(2), {"media", "crop", "bleed", "trim", "art"}, dp::PageBox::media);
        ed.set_page_box(p, box, {a.at(3), a.at(4), a.at(5), a.at(6)});
      }
    else if(op == "scale_page") { ed.scale_page(p, a.at(2), a.at(3)); }
    else if(op == "scale_page_to") { ed.scale_page_to(p, a.at(2), a.at(3)); }
    else if(op == "transform_page") { ed.transform_page(p, {a.at(2), a.at(3), a.at(4), a.at(5), a.at(6), a.at(7)}); }
    else if(op == "transfer_page_rotation_to_content") { ed.transfer_page_rotation_to_content(p); }
    else if(op == "duplicate_page") { return ed.duplicate_page(p, at(2)).page_no(); }
    else if(op == "insert_blank_page")
      {
        return ed.insert_blank_page(at(1) ? *at(1) : ed.page_count() + 1, a.at(2), a.at(3)).page_no();
      }
    else if(op == "insert_page")
      {
        const auto page = view(1, 2);
        return (at(3) ? ed.insert_page(page, *at(3)) : ed.add_page(page)).page_no();
      }
    else if(op == "draw_text")
      {
        std::string text = e.at(2);
        std::replace(text.begin(), text.end(), '_', ' ');
        ed.draw_text(p, text, a.at(3), a.at(4), a.at(5), font(e.at(6)), {a.at(7), a.at(8), a.at(9)});
      }
    else if(op == "append")
      {
        dp::AppendOptions o{.before_page_no = at(2), .import_outline = a.at(3) != 0};
        if(e.at(4) != "-") { o.outline_item = e[4]; }
        if(e.size() > 5) { o.page_nos.emplace(); }
        for(std::size_t i = 5; i < e.size() and e[5] != "none"; ++i) { o.page_nos->push_back(int(a[i])); }
        ed.append(source(1), o);
      }
    else if(op == "overlay_page")
      {
        dp::OverlayOptions o{.over = a.at(4) != 0, .fit = a.at(5) != 0, .crop = a.at(6) != 0, .expand = a.at(7) != 0};
        if(e.size() > 8) { o.ctm = {a.at(8), a.at(9), a.at(10), a.at(11), a.at(12), a.at(13)}; }
        ed.overlay_page(p, view(2, 3), o);
      }
    else if(op == "set_output_options")
      {
        const auto streams = set_value(e.at(2), {"preserve", "generate", "disable"}, dp::ObjectStreams::preserve);
        ed.set_output_options(a.at(1) != 0, streams, a.at(3) != 0);
      }
    else if(op == "add_metadata")
      {
        std::map<std::string, std::optional<std::string>> infos;
        for(std::size_t i = 1; i + 1 < e.size(); i += 2) { infos[*text(i)] = text(i + 1); }
        ed.add_metadata(infos);
      }
    else if(op == "update_form_field_values")
      {
        std::map<std::string, std::string> fields;
        for(std::size_t i = 2; i + 1 < e.size(); i += 2) { fields[*text(i)] = *text(i + 1); }
        return ed.update_form_field_values(fields, a.at(1) != 0);
      }
    else if(op == "set_xmp_metadata" and e.at(1).starts_with("x+")) // 4f.1: bytes
      {
        ed.set_xmp_metadata(bytes(password_token(e.at(1))->value()));
      }
    else if(op == "set_xmp_metadata_text") // 4f.1: a token, as a password's
      {
        const auto token = password_token(e.at(1));
        ed.set_xmp_metadata_text(token ? token->value() : *text(1));
      }
    else if(op == "set_xmp_metadata")
      {
        const auto packet = text(1);
        if(packet) { ed.set_xmp_metadata(bytes(*packet)); }
        else { ed.set_xmp_metadata(std::nullopt); }
      }
    else if(op == "set_page_layout")
      {
        ed.set_page_layout(set_value(text(1), {"/SinglePage", "/OneColumn", "/TwoColumnLeft", "/TwoColumnRight",
                                               "/TwoPageLeft", "/TwoPageRight"},
                                     dp::PageLayout::single_page));
      }
    else if(op == "set_page_mode")
      {
        ed.set_page_mode(set_value(text(1), {"/UseNone", "/UseOutlines", "/UseThumbs", "/FullScreen", "/UseOC",
                                             "/UseAttachments"},
                                   dp::PageMode::use_none));
      }
    else if(op == "set_open_destination") { ed.set_open_destination(at(1)); }
    else if(op == "set_page_label")
      {
        const auto style = set_value(text(3), {"/D", "/R", "/r", "/A", "/a"}, dp::PageLabelStyle::decimal);
        ed.set_page_label(p, int(a.at(2)), style, text(4), at(5));
      }
    else if(op == "add_named_destination") { ed.add_named_destination(*text(1), int(a.at(2))); }
    else if(op == "remove_outline_item") { ed.remove_outline_item(p); }
    else if(op == "move_outline_item") { ed.move_outline_item(p, at(2), at(3)); }
    else if(op == "clear_outline") { ed.clear_outline(); }
    else if(op == "set_need_appearances_writer") { ed.set_need_appearances_writer(a.at(1) != 0); }
    else if(op == "flatten_annotations") { ed.flatten_annotations(); }
    else if(op == "remove_form_field") { ed.remove_form_field(*text(1)); }
    else if(op == "add_link") { ed.add_link(p, {a.at(2), a.at(3), a.at(4), a.at(5)}, int(a.at(6))); }
    else if(op == "remove_annotations")
      {
        std::vector<std::string> subtypes;
        for(std::size_t i = 1; i < e.size(); ++i) { subtypes.push_back(*text(i)); }
        return ed.remove_annotations(subtypes);
      }
    else if(op == "add_attachment")
      {
        const std::string data = text(2).value_or("");
        ed.add_attachment(*text(1), bytes(data), text(3), text(4));
      }
    else if(op == "remove_attachment") { return ed.remove_attachment(*text(1)) ? 1 : 0; }
    else if(op == "add_js") { ed.add_js(*text(1), text(2)); }
    else if(op == "remove_javascript") { return ed.remove_javascript(); }
    else if(op == "encrypt")
      {
        const auto password = [&](std::size_t i) {
          const auto token = password_token(e.at(i));
          return token ? *token : dp::Password::text(*text(i));
        };
        std::optional<dp::Password> owner;
        if(e.at(3) != "-") { owner = password(3); }
        ed.encrypt(password(2), owner, algorithm_of(e.at(1)), e.at(4) == "-" ? DPDF_PERMIT_ALL : std::uint32_t(a.at(4)));
      }
    else if(op == "remove_encryption") { ed.remove_encryption(); }
    else if(op == "add_annotation") { (void)ed.add_annotation(p, json_token(e.at(2))); } // 4f.2
    else if(op == "set_viewer_preferences")
      {
        ed.set_viewer_preferences(e.at(1) == "-" ? std::nullopt : std::optional<std::string>(json_token(e[1])));
      }
    else if(op == "add_outline_item") // 4f.2 (b), as c_consumer.c: "-" not given, "none" Python's None
      {
        dp::OutlineItem item;
        item.title = text(1).value_or("");
        if(given(e, 2)) { item.page_no = int(a[2]); }
        if(given(e, 3)) { item.url = text(3); }
        if(given(e, 4)) { item.left = a[4]; }
        if(given(e, 5)) { item.top = a[5]; }
        if(given(e, 6)) { item.zoom = a[6]; }
        if(given(e, 7)) { item.color = color(e[7]); }
        if(given(e, 8)) { item.bold = a[8] != 0; }
        if(given(e, 9)) { item.italic = a[9] != 0; }
        if(given(e, 10)) { item.is_open = a[10] != 0; }
        return ed.add_outline_item(item, given(e, 11) ? std::optional<int>(int(a[11])) : std::nullopt);
      }
    else if(op == "update_outline_item")
      {
        dp::OutlineChanges c;
        const auto none = [&](std::size_t i) { return e[i] == "none"; };
        const auto number = [&](std::size_t i) { return none(i) ? std::nullopt : std::optional<double>(a[i]); };
        if(given(e, 2)) { c.title = *text(2); }
        if(given(e, 3)) { c.page_no = none(3) ? std::nullopt : std::optional<int>(int(a[3])); }
        if(given(e, 4)) { c.url = none(4) ? std::nullopt : text(4); }
        if(given(e, 5)) { c.left = number(5); }
        if(given(e, 6)) { c.top = number(6); }
        if(given(e, 7)) { c.zoom = number(7); }
        if(given(e, 8)) { c.color = none(8) ? std::nullopt : std::optional<std::array<double, 3>>(color(e[8])); }
        if(given(e, 9)) { c.bold = a[9] != 0; }
        if(given(e, 10)) { c.italic = a[10] != 0; }
        if(given(e, 11)) { c.is_open = a[11] != 0; }
        ed.update_outline_item(p, c);
      }
    else if(op == "add_text_field")
      {
        ed.add_text_field(p, *text(2), rect_at(a, 3), text(7), flag_at(a, 8), given(e, 9) ? a[9] : 12, flag_at(a, 10), flag_at(a, 11),
                          text(12));
      }
    else if(op == "add_checkbox") { ed.add_checkbox(p, *text(2), rect_at(a, 3), flag_at(a, 7), flag_at(a, 8), flag_at(a, 9), text(10)); }
    else if(op == "add_choice_field")
      {
        ed.add_choice_field(p, *text(2), rect_at(a, 3), list(text(7)), text(8), flag_at(a, 9), given(e, 10) ? a[10] : 12,
                            flag_at(a, 11), flag_at(a, 12), text(13));
      }
    else if(op == "add_radio_group")
      {
        const auto states = list(text(3));
        const auto numbers = list(text(4));
        std::vector<std::pair<std::string, dp::Rect>> buttons;
        for(std::size_t i = 0; i < states.size(); ++i)
          {
            const auto at = [&](std::size_t k) { return k < numbers.size() ? number(numbers[k]) : 0.0; };
            buttons.push_back({states[i], {at(4 * i), at(4 * i + 1), at(4 * i + 2), at(4 * i + 3)}});
          }
        ed.add_radio_group(p, *text(2), buttons, text(5), flag_at(a, 6), flag_at(a, 7), text(8));
      }
    else if(op == "add_signature_field") { ed.add_signature_field(p, *text(2), rect_at(a, 3), flag_at(a, 7), text(8)); }
    else if(op == "add_table_of_contents" or op == "add_images") // 4f.2 (c), as c_consumer.c
      {
        const bool toc = op == "add_table_of_contents";
        const std::size_t size_at = toc ? 6 : 2;
        std::optional<dp::PageSize> page_size;
        if(given(e, size_at))
          {
            const auto parts = list(e[size_at]);
            if(parts.size() == 2) { page_size = std::array<double, 2>{number(parts[0]), number(parts[1])}; }
            else
              {
                std::string name = e[size_at]; // any case, as c_consumer.c
                for(char& c : name) { c = char(std::tolower(static_cast<unsigned char>(c))); }
                page_size = set_value(name, {"a3", "a4", "a5", "letter", "legal"}, dp::PageSizeName::a3);
              }
          }
        std::vector<dp::PdfEditorPage> pages;
        if(toc)
          {
            pages = ed.add_table_of_contents(given(e, 1) ? p : 1, text(2).value_or("Contents"),
                                             given(e, 3) ? font(e[3]) : dp::StandardFont::helvetica,
                                             given(e, 4) ? a[4] : 11, given(e, 5) ? std::optional<int>(int(a[5])) : std::nullopt,
                                             page_size);
          }
        else
          {
            std::vector<dp::Picture> pictures;
            for(std::size_t i = 5; i < e.size(); ++i) { pictures.push_back(picture(e[i])); }
            pages = ed.add_images(pictures, given(e, 1) ? std::optional<int>(p) : std::nullopt, page_size,
                                  given(e, 3) ? a[3] : 0, given(e, 4) ? std::optional<double>(a[4]) : std::nullopt);
          }
        return pages.empty() ? 0 : pages.front().page_no();
      }
    else if(op == "update_form_field")
      {
        dp::FieldChanges c;
        if(given(e, 2)) { c.new_name = *text(2); }
        if(given(e, 3))
          {
            const auto r = list(text(3));
            c.rect = dp::Rect{number(r.at(0)), number(r.at(1)), number(r.at(2)), number(r.at(3))};
          }
        if(given(e, 4)) { c.read_only = a[4] != 0; }
        if(given(e, 5)) { c.required = a[5] != 0; }
        if(given(e, 6)) { c.tooltip = e[6] == "none" ? std::nullopt : text(6); }
        if(given(e, 7)) { c.options = list(text(7)); }
        ed.update_form_field(*text(1), c);
      }
    else { throw std::logic_error("unknown edit " + op); }
    return 0;
  }

  // The row's editor (4e.1) on `source`, with its editor options; 4e.2: file "-" is an empty document,
  // and each do=op:arg:… option an edit after the open, in order.
  dp::PdfEditor open_editor(const row_t& r, const dp::Source& source)
  {
    const dp::EditorOptions options{.strict = editor_flag(r, "strict", false),
                                    .read_only = editor_flag(r, "read_only", false),
                                    .preserve_page_labels = editor_flag(r, "preserve_page_labels", true)};
    dp::PdfEditor editor = r.file == "-" ? dp::PdfEditor(options) : dp::PdfEditor(source, options);
    if(editor_flag(r, "edited", false)) { editor.set_output_options(true, dp::ObjectStreams::preserve, false); }
    for(const auto& [name, value] : r.opts)
      {
        std::vector<std::string> e;
        std::stringstream ss(value);
        for(std::string part; std::getline(ss, part, ':');) { e.push_back(part); }
        if(name == "do") { apply_edit(editor, e); }
      }
    return editor;
  }

  dp::Source source_of(const row_t& r)
  {
    if(r.file == "-") { return dp::Source::from_bytes(std::as_bytes(std::span("-", 1))); } // unused: an empty editor
    return token_source(path_of(r), password_of(r) ? password_of(r) : editor_option(r, "password"));
  }

  struct doc_t
  {
    explicit doc_t(const row_t& r, int threads, bool renderable, std::optional<dp::RenderConfig> eager = std::nullopt):
      source(source_of(r)),
      parser({.threads = threads,
              .max_pending_results = 4,
              .release_native_memory_every_n_pages = std::stoi(editor_option(r, release_option).value_or("0"))})
    {
      if(r.editor) // an editor row: every page by page(n); `eager` is refused on the editor route
        {
          editor.emplace(open_editor(r, source));
          total = editor->page_count();
          for(int n = 1; n <= total; ++n)
            {
              order.push_back(n);
              pages.emplace(n, editor->page(n, options_of(r, renderable)));
            }
          return;
        }
      id = parser.load(source);
      auto options = options_of(r, renderable);
      options.eager = std::move(eager);
      run = parser.run({dp::PageRequest::all(id, options)});
      total = run.total();
      for(const dp::PageResult& result : run)
        {
          if(not result or result.document() != id or result.page().number() != result.page_number())
            {
              throw dp::Error(dp::ErrorCategory::internal, "unexpected run result");
            }
          order.push_back(result.page_number());
          pages.emplace(result.page_number(), result.page());
        }
    }

    const dp::Page& page(const row_t& r, std::size_t arg) const
    {
      auto it = pages.find(static_cast<int>(r.argn.at(arg)));
      if(it == pages.end()) { throw dp::Error(dp::ErrorCategory::internal, "no such page"); }
      return it->second;
    }

    // The document's DocumentInfo: the editor's on an editor row.
    dp::DocumentInfo info() const { return editor ? editor->info() : parser.document_info(id); }

    dp::Source source;
    dp::Parser parser;
    std::optional<dp::PdfEditor> editor;
    dp::Run run;
    dp::DocumentId id{};
    std::int64_t total = 0;
    std::vector<int> order;
    std::map<int, dp::Page> pages;
  };

  dp::CellKind cell_kind(const std::string& name)
  {
    if(name == "char") { return dp::CellKind::char_cells; }
    if(name == "word") { return dp::CellKind::word_cells; }
    if(name == "line") { return dp::CellKind::line_cells; }
    throw dp::Error(dp::ErrorCategory::internal, "unknown table " + name);
  }

  dp::Table table_of(const dp::Page& page, const std::string& name)
  {
    if(name == "shapes") { return page.shapes(); }
    if(name == "images") { return page.images(); }
    if(name == "widgets") { return page.widgets(); }
    if(name == "hyperlinks") { return page.hyperlinks(); }
    if(name == "annotations") { return page.annotations(); }
    if(name == "timings") { return page.timings(); }
    return page.cells(cell_kind(name));
  }

  // "doc" in the page column: a DocumentInfo table (4d.1). A table kind of the other owner cannot
  // be asked for through the SDK's typed calls; such a row must expect invalid_argument.
  dp::Table table_of(const doc_t& d, const row_t& r)
  {
    static const std::set<std::string> info_tables = {"outline", "info", "named_destinations", "open_destination",
                                                      "attachments", "scripts"};
    const auto& name = r.args.at(1);
    const bool doc = r.args.at(0) == "doc";
    if(doc != (info_tables.count(name) > 0))
      {
        if(r.exp.empty() or r.exp[0] != "invalid_argument") { fail(r, "a table of the other owner"); }
        throw dp::InvalidArgumentError("not expressible in the SDK");
      }
    if(not doc) { return table_of(d.page(r, 0), name); }
    const auto info = d.info();
    if(name == "info") { return info.info(); }
    if(name == "named_destinations") { return info.named_destinations(); }
    if(name == "open_destination") { return info.open_destination(); }
    if(name == "attachments") { return info.attachments(); }
    if(name == "scripts") { return info.scripts(); }
    return info.outline();
  }

  std::uint64_t checksum(const dp::Column<std::uint8_t>& px)
  {
    return std::accumulate(px.begin(), px.end(), std::uint64_t(0),
                           [](std::uint64_t h, std::uint8_t b) { return h * 1099511628211ull ^ b; });
  }

  // The request/run contract (4a.2). One worker and one pending result keep a run running
  // until the row consumes it.
  void run_contract_row(const row_t& r)
  {
    const std::string& v = r.verb;
    const std::string want = r.exp.empty() ? "" : r.exp[0];
    auto source = dp::Source::from_file(path_of(r));
    dp::Parser parser({.threads = 1, .max_pending_results = 1});
    const auto doc = parser.load(source);

    if(v == "select")
      {
        auto run = parser.run(requests_of(r, doc));
        expect_near(r, double(run.total()), double(r.expn.size()), 0);
        expect_pages(r, drain(r, run, doc));
      }
    else if(v == "select_error" or v == "overlap") { expect_status(r, want, [&] { parser.run(requests_of(r, doc)); }); }
    else if(v == "request_renderable")
      {
        auto run = parser.run({dp::PageRequest::pages(doc, {std::int32_t(r.argn[0])}, {.renderable = true}),
                               dp::PageRequest::pages(doc, {std::int32_t(r.argn[1])})});
        int seen = 0;
        for(const dp::PageResult& result : run)
          {
            const int which = result.page_number() == int(r.argn[0]) ? 0 : 1;
            expect(r, result.page().is_renderable() == (which == 0), "renderable is not the request's");
            expect_status(r, r.exp[std::size_t(which)], [&] { (void)result.page().render(1.0); });
            ++seen;
          }
        expect(r, seen == 2, "two pages");
      }
    else if(v == "second_run")
      {
        auto run = parser.run({dp::PageRequest::all(doc)});
        if(r.args[0] == "running") { expect_status(r, want, [&] { parser.run({dp::PageRequest::all(doc)}); }); }
        else
          {
            drain(r, run, doc);
            const auto doc2 = parser.load(source); // between runs
            auto retry = parser.run({dp::PageRequest::all(doc), dp::PageRequest::all(doc2)});
            expect_pages(r, drain(r, retry));
          }
      }
    else if(v == "load_during_run")
      {
        auto run = parser.run({dp::PageRequest::all(doc)});
        expect_status(r, want, [&] { parser.load(source); });
      }
    else if(v == "detached")
      {
        auto old = parser.run({dp::PageRequest::all(doc)});
        const bool cancelled = r.args[0] == "next";
        if(cancelled) { old.cancel(); }
        drain(r, old, doc);
        auto run = parser.run({dp::PageRequest::all(doc)});
        if(cancelled) { expect(r, not old.next(), "the old run delivered"); }
        else if(r.args[0] == "cancel")
          {
            old.cancel();
            old.cancel_document(doc);
          }
        else { old.close(); }
        expect_pages(r, drain(r, run, doc), cancelled ? 1 : 0);
      }
    else if(v == "cancel_document")
      {
        const auto doc2 = parser.load(source);
        auto run = parser.run({dp::PageRequest::all(doc), dp::PageRequest::all(doc2)});
        run.cancel_document(doc);
        run.cancel_document(doc);
        run.cancel_document(dp::DocumentId(999));
        expect_pages(r, drain(r, run, doc2));
      }
    else if(v == "cancel_run")
      {
        auto run = parser.run({dp::PageRequest::all(doc)});
        run.cancel();
        run.cancel();
        expect(r, not run.next() and not run.next(), "A4: next() after cancel is nullopt"); // no throw
        run.cancel();
      }
    else if(v == "unload")
      {
        auto run = parser.run({dp::PageRequest::all(doc)});
        if(r.args[0] == "done")
          {
            drain(r, run, doc);
            expect_status(r, want, [&] { parser.unload(doc); });
            expect_status(r, "invalid_argument", [&] { (void)parser.page_count(doc); });
          }
        else
          {
            expect_status(r, want, [&] { parser.unload(doc); });
            run.cancel();
            parser.unload(doc); // cancel, then unload
          }
      }
    else if(v == "view_after_unload")
      {
        auto run = parser.run({dp::PageRequest::pages(doc, {std::int32_t(r.argn[0])})});
        auto result = run.next();
        expect(r, result and bool(*result), "a page");
        dp::Page page = result->page();
        drain(r, run, doc);
        parser.unload(doc);
        auto table = page.cells(cell_kind(r.args[1]));
        expect_near(r, table.column<double>(r.args[2]).at(0), r.expn[0], r.tol);
        auto text = table.text();
        expect(r, text.at(0) == r.exp[1], "text after unload");
      }
    else if(v == "info_after_unload")
      {
        // document_info while a run is running (b2); its columns outlive the info, the unload, the run,
        // the parser and the source. Expected: row 0's title and page, the language.
        auto run = parser.run({dp::PageRequest::all(doc)});
        auto info = parser.document_info(doc);
        expect(r, info.language() == r.exp.at(2), "language during the run");
        auto outline = info.outline();
        auto title = outline.title();
        auto page = outline.page();
        info.close();
        outline.close();
        drain(r, run, doc);
        parser.unload(doc);
        expect_status(r, "invalid_argument", [&] { (void)parser.document_info(doc); });
        { auto gone = std::move(run); }
        { auto gone = std::move(parser); }
        source.close();
        expect(r, title.at(0) == r.exp[0], "title after unload");
        expect_near(r, page.at(0), r.expn.at(1), 0);
      }
    else if(v == "page_error")
      {
        // the failing (last) page's request first; pages 1..n-1 must all arrive (L67 (3)); both with
        // the row's options, page 1 alone
        const int failing = int(r.argn[0]);
        const auto options = options_of(r, false);
        std::vector<dp::PageRequest> requests{dp::PageRequest::pages(doc, {failing}, options)};
        if(failing > 1) { requests.push_back(dp::PageRequest::range(doc, 1, failing - 1, options)); }
        auto run = parser.run(requests);
        int errors = 0;
        std::vector<int> healthy, expected(std::size_t(failing - 1));
        std::iota(expected.begin(), expected.end(), 1);
        for(const dp::PageResult& result : run)
          {
            if(result)
              {
                healthy.push_back(result.page_number());
                continue;
              }
            ++errors;
            expect(r, result.page_number() == int(r.argn[0]) and result.error()->page_number() == result.page_number()
                        and std::string(result.error()->what()).find("page " + r.args[0]) != std::string::npos,
                   "page error");
            expect_status(r, want, [&] { (void)result.page(); }); // rethrown as the category's type
          }
        expect(r, errors == 1, "expected one page error");
        std::sort(healthy.begin(), healthy.end());
        expect(r, healthy == expected, "a healthy page is missing");
      }
  }

  bool same_pixels(const dp::Image& a, const dp::Image& b)
  {
    const auto pa = a.pixels(), pb = b.pixels();
    return a.width() == b.width() and a.height() == b.height()
           and std::ranges::equal(pa.as_span(), pb.as_span());
  }

  const std::uint8_t* pixels_at(const dp::Image& image)
  {
    const auto px = image.pixels(); // the column retains the image, which outlives this call
    return px.as_span().data();
  }

  bool has_timing(const dp::Page& page, const std::string& step)
  {
    const auto steps = page.timings().step();
    return std::any_of(steps.begin(), steps.end(), [&](std::string_view s) { return s == step; });
  }

  // eager and render_after_eager (spec §10; the C runner's render_row says what they check).
  void render_row(const row_t& r)
  {
    if(r.verb == "eager" and is_status_name(r.exp[0]))
      {
        expect_status(r, r.exp[0], [&] { doc_t d(r, 1, true, render_config_of(r, 1)); });
        return;
      }
    if(r.verb == "eager")
      {
        const auto config = render_config_of(r, 1);
        auto other = config;
        other.min_stroke_width = 7;
        doc_t a(r, 2, true, config), b(r, 2, true);
        const auto &pa = a.page(r, 0), &pb = b.page(r, 0);
        const auto size = pa.geometry();
        auto cropped = config;
        cropped.crop = dp::Rect{size.width / 4, size.height / 4, 3 * size.width / 4, 3 * size.height / 4};
        const auto first = pa.render(config), second = pa.render(config), plain = pb.render(config);
        expect_near(r, first.width(), r.expn[0], 0);
        expect_near(r, first.height(), r.expn[1], 0);
        expect_near(r, double(first.stride()), r.expn[2], 0);
        expect(r, pixels_at(first) == pixels_at(second), "render(cfg) is not the eager image");
        expect(r, same_pixels(first, plain), "the eager image differs from a render without eager render");
        expect(r, pixels_at(pa.render(other)) != pixels_at(first), "another option returned the eager image");
        expect(r, same_pixels(pa.render(cropped), pb.render(cropped)), "a crop of the eager image differs");
        expect(r, has_timing(pa, "render_page") and not has_timing(pb, "render_page"), "render_page timing");
        return;
      }
    const auto config = [&](std::size_t i) {  // a scale, or WxH: the canvas form (L242)
      dp::RenderConfig c;
      if(const auto x = r.args[i].find('x'); x != std::string::npos)
        {
          c.canvas_width = int(number(r.args[i].substr(0, x)));
          c.canvas_height = int(number(r.args[i].substr(x + 1)));
        }
      else { c.scale = r.argn[i]; }
      return c;
    };
    const dp::RenderConfig coarse = config(1), fine = config(2);
    doc_t a(r, 2, true, coarse), b(r, 2, true, fine), c(r, 2, true);
    const auto ib = b.page(r, 0).render(fine);
    expect(r, (same_pixels(a.page(r, 0).render(fine), ib) ? "equal" : "unequal") == r.exp[0],
           "eager at another scale, then rendered, against eager at that scale");
    expect(r, (same_pixels(c.page(r, 0).render(fine), ib) ? "equal" : "unequal") == r.exp[1],
           "a render without eager render against eager at that scale");
  }

  // The verbs of editor.tsv (4e.1) that need the editor itself, as in tests/c/c_consumer.c editor_row;
  // false when `v` is none of them.
  bool editor_row(const row_t& r)
  {
    const std::string& v = r.verb;
    const std::string want = r.exp.empty() ? "" : r.exp[0];
    const auto bytes_of = [](const dp::Column<std::uint8_t>& c) { return c.as_span(); };
    if(v == "editor_open")
      {
        expect_status(r, want, [&] { (void)open_editor(r, source_of(r)); }, editor_option(r, "password").has_value());
      }
    else if(v == "editor_empty")
      {
        dp::PdfEditor editor({.preserve_page_labels = editor_flag(r, "preserve_page_labels", true)});
        const auto written = editor.to_bytes();
        expect_near(r, editor.page_count(), r.expn[0], 0);
        expect_near(r, editor.is_modified() ? 1 : 0, r.expn[1], 0);
        expect_near(r, dp::page_count(dp::Source::from_bytes(std::as_bytes(bytes_of(written)))), r.expn[2], 0);
        expect_status(r, "invalid_argument", [] { dp::PdfEditor refused({.strict = true}); });
      }
    else if(v == "editor_page")
      {
        auto editor = open_editor(r, source_of(r));
        auto options = options_of(r, false);
        if(r.args.size() > 1 and r.args[1] == "eager") { options.eager = dp::RenderConfig{.scale = 1.0}; }
        expect_status(r, want, [&] { (void)editor.page(int(r.argn[0]), options); });
      }
    else if(v == "edit")
      {
        // the status, is_modified, then `unchanged` (scoping §3.6 (a), as the C runner) or the page number
        auto editor = open_editor(r, source_of(r));
        int page_no = 0;
        expect_status(r, want, [&] { page_no = apply_edit(editor, r.args); });
        expect_near(r, editor.is_modified() ? 1 : 0, r.expn[1], 0);
        if(r.exp.size() > 2 and r.exp[2] == "unchanged")
          {
            const auto fresh = open_editor(r, source_of(r));
            const auto got = editor.to_bytes(), want_bytes = fresh.to_bytes();
            // without the trailer's /ID, which qpdf seeds with the current second (4f.5 F1)
            const auto without_id = [&](const auto& bytes) {
              const auto data = bytes_of(bytes);
              std::string text(reinterpret_cast<const char*>(data.data()), data.size());
              const auto id = text.rfind("/ID [");
              if(id != std::string::npos)
                {
                  const auto end = text.find(']', id);
                  text.erase(id, end == std::string::npos ? std::string::npos : end - id + 1);
                }
              return text;
            };
            expect(r, without_id(got) == without_id(want_bytes) and editor.page_count() == fresh.page_count(),
                   "a refused edit changed the document");
          }
        else if(r.exp.size() > 2) { expect_near(r, page_no, r.expn[2], 0); }
      }
    else if(v == "annotate") // 4f.2: add_annotation's created annotation, a substring, or a status
      {
        auto editor = open_editor(r, source_of(r));
        std::string got;
        const auto call = [&] { got = editor.add_annotation(int(r.argn[0]), json_token(r.args[1])); };
        if(is_status_name(want)) { expect_status(r, want, call); }
        else
          {
            call();
            expect(r, got.find(r.exp_raw) != std::string::npos, got);
          }
      }
    else if(v == "read")
      {
        // as the C runner: a substring of the text, 0 or 1, or a status
        auto editor = open_editor(r, source_of(r));
        const std::string& what = r.args[0];
        std::string got;
        const auto call = [&] {
          if(what == "get_fields") { got = editor.get_fields(); }
          else if(what == "get_attachment")
            {
              const auto data = editor.get_attachment(r.args[1]);
              got.assign(data.begin(), data.end());
            }
          else if(what == "get_pages_showing_field")
            {
              const auto pages = editor.get_pages_showing_field(r.args[1]);
              editor.close(); // the views keep it
              for(const auto& page : pages) { got += (got.empty() ? "" : " ") + std::to_string(page.page_no()); }
            }
          else if(what == "has_form") { got = editor.has_form() ? "1" : "0"; }
          else if(what == "has_xfa") { got = editor.has_xfa() ? "1" : "0"; }
          else { got = editor.has_form_on_page(int(r.argn[1])) ? "1" : "0"; }
        };
        if(is_status_name(want)) { expect_status(r, want, call); }
        else
          {
            call();
            const bool flag = what.starts_with("has_") or what == "get_pages_showing_field";
            expect(r, flag ? got == r.exp_raw : got.find(r.exp_raw) != std::string::npos, got);
          }
      }
    else if(v == "view")
      {
        // get_page(p), then the then= edit, then (except for get_page_no) the editor goes and the view is read
        std::optional<dp::PdfEditor> editor(open_editor(r, source_of(r)));
        const std::string& what = r.args[1];
        std::optional<dp::PdfEditorPage> taken;
        try
          {
            taken.emplace(editor->get_page(int(r.argn[0])));
          }
        catch(const dp::Error&) // get_page itself refused: its status
          {
            expect_status(r, want, [&] { (void)editor->get_page(int(r.argn[0])); });
            return true;
          }
        const auto& view = *taken;
        if(const auto then = editor_option(r, "then"))
          {
            std::vector<std::string> e;
            std::stringstream ss(*then);
            for(std::string part; std::getline(ss, part, ':');) { e.push_back(part); }
            apply_edit(*editor, e);
          }
        if(what != "get_page_no" and what != "get_page_no_other") { editor.reset(); } // the view retains it
        std::vector<double> got;
        std::string json;
        const auto call = [&] {
          if(what == "get_page_no") { got = {double(editor->get_page_no(view))}; }
          else if(what == "get_page_no_other") { got = {double(open_editor(r, source_of(r)).get_page_no(view))}; }
          else if(what == "page_no") { got = {double(view.page_no())}; }
          else if(what == "rotation") { got = {double(view.rotation())}; }
          else if(what == "user_unit") { got = {view.user_unit()}; }
          else if(what == "annotations") { json = view.annotations(); }
          else
            {
              const std::map<std::string, dp::Rect (dp::PdfEditorPage::*)() const> boxes = {
                {"media", &dp::PdfEditorPage::mediabox}, {"crop", &dp::PdfEditorPage::cropbox},
                {"bleed", &dp::PdfEditorPage::bleedbox}, {"trim", &dp::PdfEditorPage::trimbox},
                {"art", &dp::PdfEditorPage::artbox}};
              const auto box = boxes.find(r.args.at(2));
              if(box == boxes.end()) // the typed calls cannot ask for another kind: C's invalid_argument
                {
                  throw dp::InvalidArgumentError("unknown box " + r.args[2]);
                }
              const dp::Rect b = (view.*box->second)();
              got = {b.x0, b.y0, b.x1, b.y1};
            }
        };
        if(is_status_name(want)) { expect_status(r, want, call); }
        else
          {
            call();
            if(what == "annotations") { expect(r, json.find(r.exp_raw) != std::string::npos, json); }
            for(std::size_t k = 0; k < got.size(); ++k) { expect_near(r, got[k], r.expn.at(k), r.tol); }
          }
      }
    else if(v == "is_modified") { expect_near(r, open_editor(r, source_of(r)).is_modified() ? 1 : 0, r.expn[0], 0); }
    else if(v == "output")
      {
        // pages, has_password, file | rewritten; source() shares the bytes (the input's, or to_bytes's)
        const auto input = source_of(r);
        const auto editor = open_editor(r, input);
        std::ifstream in(path_of(r), std::ios::binary);
        const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string got;
        if(r.args[0] == "to_bytes")
          {
            const auto written = editor.to_bytes();
            const auto span = bytes_of(written);
            int pages = 0;
            bool needs_password = false; // 4f.1: encrypted bytes; source() shares them, with the output password
            try
              {
                pages = dp::page_count(dp::Source::from_bytes(std::as_bytes(span)));
              }
            catch(const dp::PasswordError&)
              {
                needs_password = true;
                pages = dp::page_count(editor.source());
              }
            got = std::to_string(pages) + (needs_password ? " 1 " : " 0 ")
                  + (std::equal(span.begin(), span.end(), file.begin(), file.end()) ? "file" : "rewritten");
          }
        else
          {
            const auto out = editor.source();
            const auto column = out.bytes();
            const auto span = bytes_of(column);
            bool needs_password = false; // has_password is not public in the SDK: do the bytes need one?
            try
              {
                (void)dp::page_count(dp::Source::from_bytes(std::as_bytes(span)));
              }
            catch(const dp::PasswordError&)
              {
                needs_password = true;
              }
            got = std::to_string(dp::page_count(out)) + (needs_password ? " 1 " : " 0 ")
                  + (std::equal(span.begin(), span.end(), file.begin(), file.end()) ? "file" : "rewritten");
            const auto shared = editor.is_modified() ? editor.to_bytes() : input.bytes();
            expect(r, bytes_of(shared).data() == span.data() and bytes_of(shared).size() == span.size(),
                   "source() copies the bytes");
          }
        expect(r, got == r.exp_raw, got);
      }
    else if(v == "reopen")
      {
        // to_bytes() as a new source with the password token ("-": none), opened by an editor (ok, pages, /R, /P)
        // or appended to an empty editor (ok, pages), as c_consumer.c
        const auto editor = open_editor(r, source_of(r));
        const auto written = editor.to_bytes();
        const auto data = std::as_bytes(bytes_of(written));
        const std::string& token = r.args.at(1);
        std::string got = "ok";
        try
          {
            const auto again = dp::Source::from_bytes(data, token_password(token));
            if(r.args[0] == "parse") // 5c: the page count and a parser load
              {
                const int pages = dp::page_count(again);
                dp::Parser({.threads = 1, .max_pending_results = 1}).load(again);
                got += " " + std::to_string(pages);
              }
            else if(r.args[0] == "open")
              {
                const dp::PdfEditor other(again);
                const auto e = other.info().encryption();
                got += " " + std::to_string(other.page_count()) + " " + std::to_string(e.revision) + " "
                       + std::to_string(e.permissions);
              }
            else
              {
                dp::PdfEditor other;
                other.append(again);
                got += " " + std::to_string(other.page_count());
              }
          }
        catch(const dp::Error& e)
          {
            got = category_name(e.category());
          }
        expect(r, got == r.exp_raw, got);
      }
    else if(v == "write_path")
      {
        // 4f.3: write_to_path to a target (new, replace: over a file; dir, missing, empty: refused), then the file
        // read back with the password token (ok, pages), as c_consumer.c
        const std::string file = "dpdf-write-row.pdf"; // in the working directory
        const std::string& t = r.args.at(0);
        const std::string target = t == "dir" ? "." : t == "missing" ? "dpdf-no-such-dir/out.pdf" : t == "empty" ? "" : file;
        std::remove(file.c_str());
        if(t == "replace") { std::ofstream(file, std::ios::binary) << "original"; }
        std::string got = "ok";
        try
          {
            const auto editor = open_editor(r, source_of(r));
            editor.write_to_path(target);
            got += " " + std::to_string(dp::page_count(token_source(target, r.args.at(1))));
          }
        catch(const dp::Error& e)
          {
            got = category_name(e.category());
          }
        std::remove(file.c_str());
        expect(r, got == r.exp_raw, got);
      }
    else if(v == "digest") // 4f.2: the page count and FNV-1a 64 of to_bytes without the trailer's /ID array
      {
        auto editor = open_editor(r, source_of(r));
        editor.set_output_options(false, dp::ObjectStreams::disable, false); // uncompressed: zlib builds deflate differently (W2)
        const auto written = editor.to_bytes();
        const auto data = bytes_of(written);
        const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
        const auto id = text.rfind("/ID [");
        const auto id_end = id == std::string_view::npos ? id : text.find(']', id);
        std::uint64_t h = 0xcbf29ce484222325ULL;
        for(std::size_t i = 0; i < text.size(); ++i)
          {
            if(id == std::string_view::npos or i < id or i > id_end) { h = (h ^ std::uint8_t(text[i])) * 0x100000001b3ULL; }
          }
        char hex[17];
        std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(h));
        const std::string got = std::to_string(dp::page_count(dp::Source::from_bytes(std::as_bytes(data)))) + " " + hex;
        expect(r, got == r.exp_raw, got);
      }
    else if(v == "raw")
      {
        const auto editor = open_editor(r, source_of(r));
        const int depth = int(r.argn.back());
        std::string json;
        const auto call = [&] {
          json = r.args[0] == "get_object" ? editor.get_object(int(r.argn[1]), depth)
                 : r.args[0] == "trailer"  ? editor.trailer(depth)
                                           : editor.root_object(depth);
        };
        if(is_status_name(want)) { expect_status(r, want, call); }
        else
          {
            call();
            expect(r, json.find(r.exp_raw) != std::string::npos, json);
          }
      }
    else if(v == "editor_lifetime")
      {
        // the page, its table, a render, info() and source() outlive the editor and everything else (b5)
        std::optional<doc_t> d(std::in_place, r, 1, true);
        const dp::Page page = d->page(r, 0);
        auto table = page.cells(cell_kind(r.args[1]));
        auto col = table.column<double>(r.args[2]);
        auto text = table.text();
        const auto reference = checksum(page.render(1.0).pixels());
        const auto info = d->editor->info();
        const std::string version = info.pdf_version();
        const auto bytes = d->editor->source().bytes();
        const auto bytes_reference = checksum(bytes);
        d.reset(); // the editor, its source, the parser and the other pages
        expect_near(r, col[0], r.expn[0], r.tol);
        expect(r, text[0] == r.exp[1], "text after release");
        expect(r, checksum(page.render(1.0).pixels()) == reference, "render after release");
        expect(r, info.pdf_version() == version, "info after release");
        expect(r, checksum(bytes) == bytes_reference, "source bytes after release");
      }
    else { return false; }
    return true;
  }

  void run_row(const row_t& r)
  {
    const std::string& v = r.verb;
    const std::string want = r.exp.empty() ? "" : r.exp[0];

    if(v == "abi_version")
      {
        expect(r, dp::abi_version() == static_cast<std::uint32_t>(r.expn[0]) and dp::abi_version() == DPDF_ABI_VERSION,
               "abi version");
        return;
      }
    if(v == "version")
      {
        expect(r, dp::version() == want, "version " + std::string(dp::version()));
        return;
      }
    if(v == "log_level")
      {
        expect_status(r, want, [&] { dp::set_log_level(static_cast<dp::LogLevel>(r.argn[0])); });
        return;
      }
    if(v == "resources_dir")
      {
        std::string path = conformance_dir + "/" + r.args[0];
        if(r.args[0] == "late")
          {
            dp::Parser parser({.threads = 1, .max_pending_results = 1}); // after a parser, even the right folder is refused
            path = asset_dir;
          }
        expect_status(r, want, [&] { dp::set_resources_dir(path); });
        return;
      }
    if(v == "parser_create")
      {
        expect_status(r, want, [&] {
          dp::Parser parser({.threads = int(r.argn[0]),
                             .max_pending_results = int(r.argn[1]),
                             .release_native_memory_every_n_pages = int(r.argn[2])});
        });
        return;
      }
    if(v == "load_error")
      {
        std::optional<std::string> password;
        if(not r.args.empty()) { password = r.args[0]; }
        auto source = token_source(path_of(r), password);
        dp::Parser parser({.threads = 1, .max_pending_results = 1});
        expect_status(r, want, [&] { parser.load(source); }, password.has_value());
        return;
      }
    if(v == "page_count_source")
      {
        std::optional<std::string> password;
        if(not r.args.empty()) { password = r.args[0]; }
        if(std::isdigit(static_cast<unsigned char>(want[0])))
          {
            expect_near(r, dp::page_count(token_source(path_of(r), password)), r.expn[0], 0);
          }
        else { expect_status(r, want, [&] { (void)dp::page_count(token_source(path_of(r), password)); }, password.has_value()); }
        return;
      }
    if(v == "log_callback")
      {
        // the SDK trampoline: records at the level reach the std::function, none after unsetting
        std::fill(std::begin(log_counts), std::end(log_counts), 0);
        dp::set_log_level(dp::LogLevel::error);
        dp::set_log_callback([](dp::LogLevel level, std::string_view message) {
          ++log_counts[int(level)];
          if(message.empty()) { throw std::runtime_error("an empty record"); } // must not escape
        });
        auto source = dp::Source::from_file(path_of(r));
        expect_status(r, "damaged", [&] { (void)dp::page_count(source); });
        expect(r, log_counts[int(dp::LogLevel::error)] >= 1 and log_counts[0] + log_counts[1] == 0,
               "the callback did not get exactly the records at the level");
        dp::set_log_callback({});
        dp::set_log_level(dp::LogLevel::fatal);
        std::fill(std::begin(log_counts), std::end(log_counts), 0);
        expect_status(r, "damaged", [&] { (void)dp::page_count(source); });
        expect(r, log_counts[int(dp::LogLevel::error)] == 0, "a record after the callback was unset");
        return;
      }

    if(v == "select" or v == "select_error" or v == "overlap" or v == "request_renderable" or v == "second_run"
       or v == "load_during_run" or v == "detached" or v == "cancel_document" or v == "cancel_run" or v == "unload"
       or v == "view_after_unload" or v == "page_error" or v == "info_after_unload")
      {
        run_contract_row(r);
        return;
      }
    if(r.editor and editor_row(r)) { return; }
    if(v == "page_count")
      {
        dp::Parser parser({.threads = 1, .max_pending_results = 1});
        auto doc = parser.load(dp::Source::from_file(path_of(r)));
        expect_near(r, parser.page_count(doc), r.expn[0], 0);
        return;
      }
    if(v == "source_bytes")
      {
        // from_bytes copies: the caller's buffer may go before the load
        std::ifstream in(path_of(r), std::ios::binary);
        std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        auto source = dp::Source::from_bytes(bytes);
        std::fill(bytes.begin(), bytes.end(), std::byte(0));
        dp::Parser parser({.threads = 1, .max_pending_results = 1});
        expect_near(r, parser.page_count(parser.load(source)), r.expn[0], 0);
        return;
      }

    if(v == "eager" or v == "render_after_eager")
      {
        render_row(r);
        return;
      }
    if(v == "timing_sum") // 5c part 3 (L231); the C runner's timing_sum_row says what it checks
      {
        std::optional<dp::RenderConfig> eager;
        if(r.args.at(1) != "-") { eager = dp::RenderConfig{.scale = r.argn[1]}; }
        doc_t d(r, 1, true, eager);
        const auto t = d.page(r, 0).timings();
        const auto steps = t.step();
        const auto seconds = t.seconds();
        const std::set<std::string_view> top = {"make_page_decoder", "decode_page", "create_word_cells",
                                                "create_line_cells", "render_page"};
        double total = -1, sum = 0;
        bool has_mpd = false, negative = false;
        for(std::size_t i = 0; i < t.size(); ++i)
          {
            negative = negative or not(seconds[i] >= 0);
            if(steps[i] == "page_total") { total = seconds[i]; }
            if(top.count(steps[i]) != 0) { sum += seconds[i]; }
            has_mpd = has_mpd or steps[i] == "make_page_decoder";
          }
        expect(r, total >= 0 and has_mpd, "page_total or make_page_decoder missing");
        expect(r, not negative, "a negative timing");
        expect(r, total + 1e-9 >= sum, "page_total below the sum of the top-level steps");
        return;
      }

    // the verbs below read a fully parsed document; view_after_release's is rendered eagerly
    // crop's eager render: its args[1] scale, or none for "-"
    const dp::RenderConfig eager{.scale = v == "crop" and r.args.size() > 1 and r.args[1] != "-" ? r.argn[1] : 1.0};
    doc_t d(r, v == "run_order" ? int(r.argn[0]) : 2, v != "render_unrenderable",
            v == "view_after_release" or (v == "crop" and r.args[1] != "-") ? std::optional(eager) : std::nullopt);

    if(v == "run_total") { expect_near(r, double(d.total), r.expn[0], 0); }
    else if(v == "run_order")
      {
        std::sort(d.order.begin(), d.order.end()); // no order is promised (L62)
        expect(r, d.order.size() == r.expn.size(), "page count of the run");
        for(std::size_t i = 0; i < d.order.size() and i < r.expn.size(); ++i) { expect_near(r, d.order[i], r.expn[i], 0); }
      }
    else if(v == "rows" and is_status_name(want)) { expect_status(r, want, [&] { (void)table_of(d, r); }); }
    else if(v == "rows") { expect_near(r, double(table_of(d, r).size()), r.expn[0], 0); }
    else if(v == "text")
      {
        // field `text` unless args[3] names one; row `*` is any row; `-` expects ""
        auto table = table_of(d, r);
        auto text = table.column<std::string_view>(r.args.size() > 3 ? r.args[3] : "text");
        const std::string want = r.exp_raw == "-" ? "" : r.exp_raw;
        expect(r, r.args[2] == "*" ? std::find(text.begin(), text.end(), want) != text.end()
                                   : text.at(std::int64_t(r.argn[2])) == want,
               "text");
      }
    else if(v == "info" and r.args[0] == "unknown_doc")
      {
        expect_status(r, want, [&] { (void)d.parser.document_info(dp::DocumentId(std::uint64_t(d.id) + 1)); });
      }
    else if(v == "info" and r.args[0] == "call")
      {
        expect_status(r, want, [&] { (void)d.parser.document_info(d.id); }); // L97: a failing section
      }
    else if(v == "info" and r.args[0] == "page_label" and is_status_name(want))
      {
        expect_status(r, want, [&] { (void)d.info().page_label(int(r.argn[1])); });
      }
    else if(v == "info")
      {
        // language: the text | absent; xmp: the byte count and the first four bytes in hex | absent; marked;
        // 4d.2: version, encryption, page_label n, page_layout, page_mode, viewer_preferences; 4f.1: xmp_text (the
        // byte count, then the first 48 bytes of the text); 5b.1: structure_tree (the same)
        const auto info = d.info();
        const auto& what = r.args[0];
        std::string got = "absent";
        if(what == "language" and info.language()) { got = *info.language(); }
        if(what == "marked") { got = info.marked() ? "1" : "0"; }
        if(what == "version") { got = info.pdf_version() + " " + std::to_string(info.extension_level()); }
        if(what == "encryption")
          {
            const auto e = info.encryption();
            got = std::to_string(int(e.encrypted));
            for(int x : {e.revision, e.version, e.permissions, int(e.stream_method), int(e.string_method),
                         int(e.file_method)})
              {
                got += " " + std::to_string(x);
              }
          }
        if(what == "page_label") { got = info.page_label(int(r.argn[1])); }
        const auto text = what == "page_layout" ? info.page_layout()
                          : what == "page_mode" ? info.page_mode()
                          : what == "viewer_preferences" ? info.viewer_preferences() : std::nullopt;
        if(text) { got = *text; }
        if(const auto xmp = what == "xmp_text" ? info.xmp_text() : what == "structure_tree" ? info.structure_tree()
                                                                                           : std::nullopt)
          {
            got = std::to_string(xmp->size()) + " " + xmp->substr(0, 48); // 5b.1: structure_tree the same
          }
        if(const auto xmp = info.xmp(); r.args[0] == "xmp" and xmp)
          {
            const auto b = xmp->as_span();
            char hex[16] = "";
            if(b.size() >= 4) { std::snprintf(hex, sizeof hex, " %02x%02x%02x%02x", b[0], b[1], b[2], b[3]); }
            got = std::to_string(b.size()) + hex;
          }
        expect(r, got == r.exp_raw, "got " + got);
      }
    else if(v == "geometry")
      {
        const auto g = d.page(r, 0).geometry();
        const std::map<std::string, const dp::Rect*> boxes = {
          {"media", &g.media}, {"crop", &g.crop}, {"bleed", &g.bleed}, {"trim", &g.trim}, {"art", &g.art}};
        const auto& what = r.args[1];
        std::vector<double> got;
        if(auto it = boxes.find(what); it != boxes.end()) { got = {it->second->x0, it->second->y0, it->second->x1, it->second->y1}; }
        else if(what == "size") { got = {g.width, g.height}; }
        else if(what == "rotation") { got = {double(g.rotation)}; }
        else if(what == "user_unit") { got = {g.user_unit}; }
        expect(r, got.size() == r.expn.size(), "geometry");
        for(std::size_t i = 0; i < got.size() and i < r.expn.size(); ++i) { expect_near(r, got[i], r.expn[i], r.tol); }
      }
    else if(v == "user_space")
      {
        // page rect|point from|to|round values (5c part 2); round is from(to(v)); points through the point calls
        const auto page = d.page(r, 0);
        const auto& how = r.args[2];
        std::vector<double> got;
        if(r.args[1] == "point")
          {
            std::pair<double, double> p{r.argn[3], r.argn[4]};
            if(how != "from") { p = page.to_user_space(p.first, p.second); }
            if(how != "to") { p = page.from_user_space(p.first, p.second); }
            got = {p.first, p.second};
          }
        else
          {
            dp::Rect b{r.argn[3], r.argn[4], r.argn[5], r.argn[6]};
            if(how != "from") { b = page.to_user_space(b); }
            if(how != "to") { b = page.from_user_space(b); }
            got = {b.x0, b.y0, b.x1, b.y1};
          }
        expect(r, got.size() == r.expn.size(), "user_space");
        for(std::size_t i = 0; i < got.size() and i < r.expn.size(); ++i) { expect_near(r, got[i], r.expn[i], r.tol); }
      }
    else if(v == "annotations")
      {
        // page -> index:subtype per row (5c part 2, L195 (4), L199); the editor view's rows are the same by index
        // with the same raw rect; the page-frame rect is from_user_space of the raw rect (NaN with a NaN in it);
        // each widget and link row's `annotation` names a row of that subtype with its box
        const auto page = d.page(r, 0);
        const auto table = page.annotations();
        std::optional<dp::PdfEditor> own;
        if(not d.editor) { own.emplace(open_editor(r, d.source)); }
        const auto view = (d.editor ? *d.editor : *own).get_page(int(r.argn[0])).annotation_table();
        expect(r, view.size() == table.size(), "the view's row count");
        expect_status(r, "invalid_argument", [&] { (void)view.column<double>("x0"); });
        const auto index = table.index();
        const auto subtype = table.subtype();
        const auto vindex = view.index();
        const auto vsubtype = view.subtype();
        const std::array raw{table.rect_x0(), table.rect_y0(), table.rect_x1(), table.rect_y1()};
        const std::array vraw{view.rect_x0(), view.rect_y0(), view.rect_x1(), view.rect_y1()};
        const std::array frame{table.x0(), table.y0(), table.x1(), table.y1()};
        std::string got;
        for(std::int64_t i = 0; i < std::int64_t(table.size()) and table.size() == view.size(); ++i)
          {
            got += (i ? " " : "") + std::to_string(index[i]) + ":" + std::string(subtype[i]);
            expect(r, vindex[i] == index[i] and vsubtype[i] == subtype[i], "the view's row differs");
            dp::Rect in{raw[0][i], raw[1][i], raw[2][i], raw[3][i]};
            for(std::size_t b = 0; b < 4; ++b) { expect_near(r, vraw[b][i], raw[b][i], 0); }
            const bool nan = std::isnan(in.x0) or std::isnan(in.y0) or std::isnan(in.x1) or std::isnan(in.y1);
            const double n = std::nan("");
            const dp::Rect want = nan ? dp::Rect{n, n, n, n} : page.from_user_space(in);
            const std::array w{want.x0, want.y0, want.x1, want.y1};
            for(std::size_t b = 0; b < 4; ++b) { expect_near(r, frame[b][i], w[b], 0); }
          }
        const auto joins = [&](const auto& part, std::string_view kind) {
          const auto at = part.annotation();
          const std::array box{part.x0(), part.y0(), part.x1(), part.y1()};
          for(std::int64_t k = 0; k < std::int64_t(part.size()); ++k)
            {
              if(at[k] < 0) { continue; } // the page's /Annot key, not its /Annots
              std::int64_t j = 0;
              while(j < std::int64_t(table.size()) and index[j] != at[k]) { ++j; }
              if(j == std::int64_t(table.size())) { fail(r, "a subset row names no annotation row"); continue; }
              expect(r, subtype[j] == kind, "a subset row names a row of another subtype");
              for(std::size_t b = 0; b < 4; ++b) { expect_near(r, box[b][k], frame[b][j], 0); }
            }
        };
        joins(page.widgets(), "/Widget");
        joins(page.hyperlinks(), "/Link");
        expect(r, got == (r.exp_raw == "-" ? "" : r.exp_raw), got);
      }
    else if(v == "f64" or v == "i32" or v == "u8" or v == "i64")
      {
        auto table = table_of(d, r);
        auto i = std::int64_t(r.argn[2]);
        const auto& field = r.args[3];
        double got = v == "f64"   ? table.column<double>(field).at(i)
                     : v == "i32" ? table.column<std::int32_t>(field).at(i)
                     : v == "i64" ? double(table.column<std::int64_t>(field).at(i))
                                  : table.column<std::uint8_t>(field).at(i);
        expect_near(r, got, r.expn[0], v == "f64" ? r.tol : 0);
      }
    else if(v == "column")
      {
        // a multi-row, non-unit-stride column: indexed, iterated, and no std::span
        auto table = d.page(r, 0).cells(cell_kind(r.args[1]));
        auto col = r.args[2] == "r_x0" ? table.r_x0() : table.column<double>(r.args[2]);
        expect(r, col.size() == r.expn.size() and col.size() >= 2, "row count");
        expect(r, col.stride() > std::int64_t(sizeof(double)) and col.stride() % std::int64_t(sizeof(double)) == 0,
               "stride");
        expect(r, not col.is_contiguous(), "a strided column reports contiguous");
        expect_status(r, "invalid_argument", [&] { (void)col.as_span(); });
        double last = 0; // data() is row 0, and row i is i * stride() bytes further
        std::memcpy(&last, col.data() + (std::int64_t(col.size()) - 1) * col.stride(), sizeof(double));
        expect(r, last == col[std::int64_t(col.size()) - 1], "data() and stride()");
        std::size_t i = 0;
        for(double x : col) { expect_near(r, x, r.expn.at(i++), r.tol); }
        for(i = 0; i < col.size(); ++i) { expect_near(r, col[std::int64_t(i)], r.expn[i], r.tol); }
        expect(r, std::distance(col.begin(), col.end()) == std::ptrdiff_t(col.size()), "iterator distance");
      }
    else if(v == "axis_box")
      {
        // every row's box is ordered; a cell's box is the bounds of its four corners (5c part 1, B74)
        auto table = table_of(d, r);
        const bool cell = r.args[1] == "char" or r.args[1] == "word" or r.args[1] == "line";
        const auto x0 = table.column<double>("x0"), y0 = table.column<double>("y0");
        const auto x1 = table.column<double>("x1"), y1 = table.column<double>("y1");
        for(std::int64_t i = 0; i < std::int64_t(x0.size()); ++i)
          {
            expect(r, x0[i] <= x1[i] and y0[i] <= y1[i], "an inverted box");
            if(not cell) { continue; }
            const std::array<double, 4> xs{table.column<double>("r_x0")[i], table.column<double>("r_x1")[i],
                                           table.column<double>("r_x2")[i], table.column<double>("r_x3")[i]};
            const std::array<double, 4> ys{table.column<double>("r_y0")[i], table.column<double>("r_y1")[i],
                                           table.column<double>("r_y2")[i], table.column<double>("r_y3")[i]};
            expect(r, x0[i] == std::ranges::min(xs) and y0[i] == std::ranges::min(ys) and x1[i] == std::ranges::max(xs)
                        and y1[i] == std::ranges::max(ys),
                   "the box is not the bounds of the corners");
          }
        expect_near(r, double(x0.size()), r.expn[0], 0);
      }
    else if(v == "points")
      {
        auto table = table_of(d, r);
        auto col = r.args[0] != "doc" and r.args[3] == "x" ? d.page(r, 0).shapes().x()
                                                          : table.column<std::span<const double>>(r.args[3]);
        auto points = col.at(std::int64_t(r.argn[2]));
        expect(r, points.size() == r.expn.size(), "point count");
        for(std::size_t k = 0; k < points.size() and k < r.expn.size(); ++k) { expect_near(r, points[k], r.expn[k], r.tol); }
      }
    else if(v == "bad_field")
      {
        auto table = table_of(d, r);
        expect_status(r, want, [&] { (void)table.column<double>(r.args[2]); });
      }
    else if(v == "intersects")
      {
        const auto& m = r.args[1];
        auto mask = m == "chars" ? dp::ContentMask::chars : m == "shapes" ? dp::ContentMask::shapes : dp::ContentMask::bitmaps;
        const dp::Rect box{r.argn[2], r.argn[3], r.argn[4], r.argn[5]};
        if(is_status_name(want)) { expect_status(r, want, [&] { (void)d.page(r, 0).intersects(box, mask); }); }
        else { expect_near(r, d.page(r, 0).intersects(box, mask) ? 1 : 0, r.expn[0], 0); }
      }
    else if(v == "page_text")
      {
        // read after the run, parser and source are released: the text is the page's (closure item 3)
        auto page = d.page(r, 0);
        { auto gone = std::move(d); }
        const auto mode = r.args[1] == "plain" ? dp::TextMode::plain : r.args[1] == "layout" ? dp::TextMode::layout
                                                                                             : dp::TextMode(9);
        if(is_status_name(want)) { expect_status(r, want, [&] { (void)page.text(mode); }); }
        else
          {
            std::string text = r.exp_raw; // \n stands for a newline
            for(std::size_t at; (at = text.find("\\n")) != std::string::npos;) { text.replace(at, 2, "\n"); }
            expect(r, page.text(mode) == text, "page text");
          }
      }
    else if(v == "shape_lines" or v == "connected_bounds")
      {
        const auto& page = d.page(r, 0);
        auto query = [&] {
          return v == "shape_lines" ? page.shape_lines({.horizontal = r.argn[1] != 0, .vertical = r.argn[2] != 0,
                                                        .tolerance = r.argn[3]})
                                    : page.connected_shape_bounds(r.argn[1]);
        };
        if(is_status_name(want)) { expect_status(r, want, [&] { (void)query(); }); }
        else
          {
            auto boxes = query();
            const auto x0 = boxes.x0(), y0 = boxes.y0(), x1 = boxes.x1(), y1 = boxes.y1();
            expect(r, boxes.size() * 4 == r.expn.size(), "box count");
            expect(r, x0.is_contiguous() and y0.is_contiguous() and x1.is_contiguous() and y1.is_contiguous(),
                   "contiguous box columns");
            for(std::size_t i = 0; i < boxes.size() and 4 * i + 3 < r.expn.size(); ++i)
              {
                const double got[] = {x0[std::int64_t(i)], y0[std::int64_t(i)], x1[std::int64_t(i)], y1[std::int64_t(i)]};
                for(std::size_t b = 0; b < 4; ++b) { expect_near(r, got[b], r.expn[4 * i + b], r.tol); }
              }
          }
      }
    else if((v == "render" or v == "pixel") and is_status_name(want))
      {
        const auto& page = d.page(r, 0);
        expect_status(r, want, [&] {
          (void)(has_render_options(r) ? page.render(render_config_of(r, 1)) : page.render(r.argn[1]));
        });
      }
    else if(v == "render" or v == "pixel")
      {
        // with render options through a RenderConfig (4c.1), else render(scale)
        auto image = has_render_options(r) ? d.page(r, 0).render(render_config_of(r, 1)) : d.page(r, 0).render(r.argn[1]);
        auto px = image.pixels();
        expect(r, image.format() == dp::PixelFormat::rgba8 and px.is_contiguous() and
                    px.size() == std::size_t(image.stride() * image.height()) and px.as_span().size() == px.size(),
               "image layout");
        if(v == "render")
          {
            expect_near(r, image.width(), r.expn[0], 0);
            expect_near(r, image.height(), r.expn[1], 0);
            expect_near(r, double(image.stride()), r.expn[2], 0);
          }
        else
          {
            auto x = std::int64_t(r.argn[2]), y = std::int64_t(r.argn[3]);
            for(int c = 0; c < 4; ++c) { expect_near(r, px.at(y * image.stride() + x * 4 + c), r.expn[c], r.tol); }
          }
      }
    else if(v == "decoded_image")
      {
        // page index (5c part 2, L195 (5)) -> width height and the FNV-1a 64 of the pixels ("-": not compared)
        const auto page = d.page(r, 0);
        if(is_status_name(want) or want == "unsupported")
          {
            expect_status(r, want, [&] { (void)page.decoded_image(std::size_t(r.argn[1])); });
          }
        else
          {
            const auto image = page.decoded_image(std::size_t(r.argn[1]));
            const auto px = image.pixels();
            std::uint64_t h = 0xcbf29ce484222325ULL;
            for(const auto b : px.as_span()) { h = (h ^ b) * 0x100000001b3ULL; }
            char hex[17];
            std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(h));
            expect_near(r, image.width(), r.expn[0], 0);
            expect_near(r, image.height(), r.expn[1], 0);
            expect(r, image.stride() == std::int64_t(image.width()) * 4, "stride");
            expect(r, r.exp[2] == "-" or r.exp[2] == hex, hex);
          }
      }
    else if(v == "crop")
      {
        // page eager|- scale x0 y0 x1 y1 (5c part 2, L194): crop(rect, scale) twice, each byte-equal to
        // render(scale, crop=rect) -> width height stride
        const auto page = d.page(r, 0);
        const dp::Rect rect{r.argn[3], r.argn[4], r.argn[5], r.argn[6]};
        if(is_status_name(want)) { expect_status(r, want, [&] { (void)page.crop(rect, r.argn[2]); }); }
        else
          {
            const auto a = page.crop(rect, r.argn[2]), b = page.crop(rect, r.argn[2]);
            const auto c = page.render(dp::RenderConfig{.scale = r.argn[2], .crop = rect});
            const auto bytes = [](const dp::Image& i) {
              const auto px = i.pixels();
              return std::vector<std::uint8_t>(px.as_span().begin(), px.as_span().end());
            };
            expect(r, bytes(a) == bytes(c) and bytes(b) == bytes(c), "crop differs from render(crop=)");
            expect_near(r, a.width(), r.expn[0], 0);
            expect_near(r, a.height(), r.expn[1], 0);
            expect_near(r, double(a.stride()), r.expn[2], 0);
          }
      }
    else if(v == "render_unrenderable")
      {
        const auto& page = d.page(r, 0);
        expect(r, not page.is_renderable(), "is_renderable");
        expect_status(r, want, [&] { (void)page.render(r.argn[1]); });
      }
    else if(v == "encoded_name") // 4f.1: page, IMAGES row -> the resource name
      {
        const auto name = d.page(r, 0).encoded_image(std::size_t(r.argn[1])).name();
        expect(r, name == r.exp_raw, "got " + name);
      }
    else if(v == "encoded" and is_status_name(want))
      {
        const auto& page = d.page(r, 0);
        expect_status(r, want, [&] { (void)page.encoded_images(), (void)page.encoded_image(std::size_t(r.argn[1])); });
      }
    else if(v == "encoded")
      {
        // the C runner says what the expected tokens are (4c.2)
        static const std::map<dp::ImageFormat, std::string> formats = {
          {dp::ImageFormat::jpeg, "jpeg"}, {dp::ImageFormat::jpx, "jpx"}, {dp::ImageFormat::jbig2, "jbig2"},
          {dp::ImageFormat::ccitt, "ccitt"}, {dp::ImageFormat::raw, "raw"}};
        static const std::map<dp::ColorModel, std::string> models = {
          {dp::ColorModel::gray, "gray"}, {dp::ColorModel::rgb, "rgb"}, {dp::ColorModel::cmyk, "cmyk"},
          {dp::ColorModel::bilevel, "bilevel"}, {dp::ColorModel::other, "other"}};
        const auto& page = d.page(r, 0);
        const auto all = page.encoded_images();
        const auto row = std::int64_t(r.argn[1]);
        const auto image = page.encoded_image(std::size_t(row));
        const auto bytes = image.bytes();
        const auto images = page.images();
        expect(r, all.size() == images.size(), "count is not the IMAGES row count");
        expect(r, formats.at(image.format()) == r.exp[0] and models.at(image.color_model()) == r.exp[1],
               "format or colour model");
        expect_near(r, image.width(), r.expn[2], 0);
        expect_near(r, image.height(), r.expn[3], 0);
        expect_near(r, image.bits_per_component(), r.expn[4], 0);
        expect_near(r, double(bytes.size()), r.expn[5], r.tol);
        std::string hex;
        for(std::size_t k = 0; k < bytes.size() and k < 4; ++k)
          {
            static constexpr char digits[] = "0123456789abcdef";
            hex += digits[bytes[std::int64_t(k)] >> 4];
            hex += digits[bytes[std::int64_t(k)] & 15];
          }
        expect(r, hex == r.exp[6], "first bytes " + hex);
        const auto box = image.box();
        expect(r, box.x0 == images.x0()[row] and box.y0 == images.y0()[row] and box.x1 == images.x1()[row]
                    and box.y1 == images.y1()[row],
               "box is not the IMAGES row's");
        const auto again = all.at(std::size_t(row)).bytes();
        expect(r, std::ranges::equal(again.as_span(), bytes.as_span()), "encoded_images() differs");
      }
    else if(v == "view_after_release")
      {
        // scoping §6.3: take the views, drop every wrapper, then read every element; 4c.2: the eager
        // image, a crop of it and (with keep_image_bytes) an encoded image's bytes too
        auto page = d.page(r, 0);
        auto table = page.cells(cell_kind(r.args[1]));
        auto col = table.column<double>(r.args[2]);
        auto text = table.text();
        auto px = page.render(1.0).pixels();
        auto cut = page.render(dp::RenderConfig{.scale = 1.0, .crop = dp::Rect{0, 0, 100, 100}}).pixels();
        expect(r, pixels_at(page.render(1.0)) == px.as_span().data(), "not the eager image");
        const bool keep = options_of(r, true).keep_image_bytes;
        const auto bytes = keep ? page.encoded_images().at(0).bytes() : dp::Column<std::uint8_t>();
        const std::uint64_t cut_reference = checksum(cut), bytes_reference = checksum(bytes);
        const std::span<const std::uint8_t> bytes_span = bytes.as_span();
        auto xs = page.shapes().x();
        const std::uint64_t reference = checksum(px);
        std::vector<double> col_before(col.begin(), col.end());
        std::vector<std::string> text_before(text.begin(), text.end());
        // borrowed from the retained columns, read after the release below
        const std::span<const std::uint8_t> px_span = px.as_span();
        const std::string_view text0 = text[0];
        const std::span<const double> xs0 = xs[0];
        const std::vector<double> xs0_before(xs0.begin(), xs0.end());

        page.close();
        expect_status(r, "closed", [&] { (void)page.number(); });
        table.close();
        { auto gone = std::move(d); } // the pages, run, parser and source

        expect_near(r, col[0], r.expn[0], r.tol);
        expect(r, text[0] == r.exp[1], "text after release");
        expect(r, std::equal(col.begin(), col.end(), col_before.begin(), col_before.end()), "column after release");
        expect(r, std::equal(text.begin(), text.end(), text_before.begin(), text_before.end()), "text after release");
        expect(r, checksum(px) == reference, "pixels after release");
        expect(r, std::accumulate(px_span.begin(), px_span.end(), std::uint64_t(0),
                                  [](std::uint64_t h, std::uint8_t b) { return h * 1099511628211ull ^ b; }) == reference,
               "pixel span after release");
        expect(r, text0 == r.exp[1], "text row after release");
        expect(r, std::equal(xs0.begin(), xs0.end(), xs0_before.begin(), xs0_before.end()), "shape row after release");
        col = {}, text = {}, xs = {}; // they co-own the page content: the images must not need it
        expect(r, checksum(px) == reference, "pixels after the columns");
        expect(r, checksum(cut) == cut_reference, "crop after release");
        expect(r, checksum(bytes) == bytes_reference and bytes_span.size() == bytes.size()
                    and std::equal(bytes_span.begin(), bytes_span.end(), bytes.begin()),
               "encoded bytes after release");
      }
    else { fail(r, "unknown verb"); }
  }

  // C++ only (plan §3 rule 2): close() releases that wrapper's reference; later calls throw closed.
  // 5c part 2 (L194): two threads crop one page at two scales, so each crop may replace the other's slot; every
  // crop equals the single-thread one at its scale.
  void crop_thread_case()
  {
    row_t r;
    r.file = "slice.pdf";
    r.verb = "crop threads";
    r.argn = {1};
    doc_t d(r, 1, true);
    const dp::Page page = d.page(r, 0);
    const dp::Rect rect{100, 500, 300, 600};
    const auto bytes = [](const dp::Image& i) {
      const auto px = i.pixels();
      return std::vector<std::uint8_t>(px.as_span().begin(), px.as_span().end());
    };
    const double scales[2] = {0.5, 0.75}; // small: the race window is wider against the render
    const std::vector<std::uint8_t> want[2] = {bytes(page.crop(rect, scales[0])), bytes(page.crop(rect, scales[1]))};
    std::atomic<int> wrong{0};
    const auto loop = [&](int k) {
      for(int i = 0; i < 20; ++i)
        {
          if(bytes(page.crop(rect, scales[k])) != want[k]) { ++wrong; }
        }
    };
    std::thread a(loop, 0), b(loop, 1);
    a.join();
    b.join();
    expect(r, wrong == 0, std::to_string(wrong.load()) + " crops differ from the single-thread ones");
    page.release_render_cache();
    expect(r, bytes(page.crop(rect, scales[0])) == want[0], "a crop after release_render_cache");
  }

  void closed_case()
  {
    row_t r;
    r.file = "slice.pdf";
    r.verb = "closed";
    r.argn = {1};
    doc_t d(r, 1, true);
    dp::Page page = d.page(r, 0);
    dp::Page copy = page;
    auto words = page.cells(dp::CellKind::word_cells);
    auto image = page.render(1.0);
    page.close();
    expect(r, page.is_closed() and not copy.is_closed(), "is_closed");
    expect_status(r, "closed", [&] { (void)page.number(); });
    expect_status(r, "closed", [&] { (void)page.cells(dp::CellKind::char_cells); });
    expect_status(r, "closed", [&] { (void)page.render(1.0); });
    expect_status(r, "closed", [&] { (void)page.intersects({0, 0, 1, 1}, dp::ContentMask::chars); });
    expect(r, copy.number() == 1, "a copy stays open");
    words.close();
    expect_status(r, "closed", [&] { (void)words.size(); });
    expect_status(r, "closed", [&] { (void)words.text(); });
    image.close();
    expect_status(r, "closed", [&] { (void)image.pixels(); });
    dp::Parser moved = std::move(d.parser);
    expect_status(r, "closed", [&] { (void)d.parser.page_count(d.id); }); // a moved-from wrapper is closed
    expect(r, moved.page_count(d.id) == 2, "the moved-to parser");
    dp::Run run = std::move(d.run);
    run.close();
    expect_status(r, "closed", [&] { (void)run.next(); });
  }

  // Every typed accessor names a field of its table with the accessor's dtype (a wrong one throws).
  void accessor_case()
  {
    row_t r;
    r.file = "content.pdf";
    r.verb = "typed accessors";
    doc_t d(r, 1, false);
    r.argn = {1};
    const auto& page = d.page(r, 0);
    const auto c = page.cells(dp::CellKind::word_cells);
    const auto sizes = {c.r_x0().size(), c.r_y0().size(), c.r_x1().size(), c.r_y1().size(), c.r_x2().size(),
                        c.r_y2().size(), c.r_x3().size(), c.r_y3().size(), c.x0().size(), c.y0().size(),
                        c.x1().size(), c.y1().size(), c.rendering_mode().size(), c.left_to_right().size(),
                        c.text().size(), c.space_width().size(), c.font_name().size(), c.font_key().size(),
                        c.widget().size(), c.has_clip_bbox().size(), c.clip_x0().size(), c.clip_y0().size(),
                        c.clip_x1().size(), c.clip_y1().size(), c.mcid().size(), c.artifact_type().size(),
                        c.artifact_subtype().size()};
    expect(r, std::all_of(sizes.begin(), sizes.end(), [&](std::size_t n) { return n == c.size(); }), "cell columns");
    const auto s = page.shapes();
    (void)s.x(), (void)s.y(), (void)s.has_graphics_state(), (void)s.line_width(), (void)s.miter_limit();
    (void)s.line_cap(), (void)s.line_join(), (void)s.dash_phase(), (void)s.dash_array(), (void)s.flatness();
    (void)s.rgb_stroking_r(), (void)s.rgb_stroking_g(), (void)s.rgb_stroking_b();
    (void)s.rgb_filling_r(), (void)s.rgb_filling_g(), (void)s.rgb_filling_b();
    const auto x0 = s.x0(), y0 = s.y0(), x1 = s.x1(), y1 = s.y1();
    expect(r, x0.is_contiguous() and y0.is_contiguous() and x1.is_contiguous() and y1.is_contiguous()
                and x0.as_span().size() == s.size(),
           "the shape bounds are contiguous");
    const auto im = page.images();
    (void)im.x0(), (void)im.y0(), (void)im.x1(), (void)im.y1(), (void)im.is_visible(), (void)im.has_visible_bbox();
    (void)im.visible_x0(), (void)im.visible_y0(), (void)im.visible_x1(), (void)im.visible_y1();
    (void)im.image_width(), (void)im.image_height();
    const auto w = page.widgets();
    (void)w.x0(), (void)w.y0(), (void)w.x1(), (void)w.y1(), (void)w.text(), (void)w.description();
    (void)w.field_name(), (void)w.field_type(), (void)w.field_flags(), (void)w.appearance_state();
    const auto l = page.hyperlinks();
    (void)l.x0(), (void)l.y0(), (void)l.x1(), (void)l.y1(), (void)l.uri();
    const auto t = page.timings();
    (void)t.step(), (void)t.seconds();
    // 4d.1: the DocumentInfo outline (docinfo.pdf: eight items)
    r.file = "docinfo.pdf";
    doc_t di(r, 1, false);
    const auto o = di.parser.document_info(di.id).outline();
    const auto counts = {o.title().size(), o.level().size(), o.has_page().size(), o.page().size(), o.kind().size(),
                         o.has_point().size(), o.x().size(), o.y().size(), o.page_width().size(),
                         o.page_height().size(), o.arguments().size(), o.url().size(), o.open().size(),
                         o.object().size()};
    expect(r, o.size() == 8 and std::all_of(counts.begin(), counts.end(), [&](std::size_t n) { return n == o.size(); }),
           "outline columns");
    expect(r, dp::DestinationKind(o.kind()[0]) == dp::DestinationKind::xyz, "DestinationKind");
    // 4d.2: the editor-read tables' accessors (docinfo.pdf)
    const auto info = di.parser.document_info(di.id);
    const auto m = info.info();
    (void)m.key(), (void)m.value();
    const auto n = info.named_destinations();
    (void)n.name(), (void)n.has_page(), (void)n.page(), (void)n.kind(), (void)n.has_point(), (void)n.x(), (void)n.y();
    (void)n.page_width(), (void)n.page_height(), (void)n.arguments();
    const auto od = info.open_destination();
    (void)od.has_page(), (void)od.page(), (void)od.kind(), (void)od.has_point(), (void)od.x(), (void)od.y();
    (void)od.page_width(), (void)od.page_height(), (void)od.arguments();
    const auto a = info.attachments();
    (void)a.name(), (void)a.filename(), (void)a.description(), (void)a.mime_type(), (void)a.creation_date();
    (void)a.modification_date();
    expect(r, a.size() == 1 and a.file_size()[0] == 11, "AttachmentTable::file_size");
    const auto sc = info.scripts();
    (void)sc.name(), (void)sc.script();
    expect(r, info.encryption().stream_method == dp::EncryptionMethod::none, "EncryptionMethod");
  }

  // L117 (1): a text password with a NUL byte is refused, not cut there ("se\0cret" opened as "se", a wrong
  // password); 5c (L204 (2)): so is a path with one ("a.pdf\0x" opened a.pdf).
  void nul_password_case()
  {
    row_t r;
    r.file = "encrypted.pdf";
    r.verb = "nul password";
    const auto with_nul = dp::Password::text(std::string("secret\0x", 8));
    expect_status(r, "invalid_argument", [&] { (void)dp::Source::from_file(path_of(r), with_nul); });
    const std::string data = "%PDF-1.4"; // refused before the bytes are read
    expect_status(r, "invalid_argument", [&] { (void)dp::Source::from_bytes(std::as_bytes(std::span(data)), with_nul); });
    expect(r, dp::page_count(dp::Source::from_file(path_of(r), dp::Password::text("secret"))) == 1,
           "the password without NUL");
    expect_status(r, "invalid_argument", [&] { (void)dp::Source::from_file(path_of(r) + std::string("\0x", 2)); });
  }

  // L132: a PdfEditor string argument with a NUL byte is refused, not cut there (where a name would match another
  // field): a plain string, an optional, a list item, a struct member and a lookup name.
  void nul_text_case()
  {
    row_t r;
    r.verb = "nul editor text";
    const std::string with_nul("a\0zzz", 5);
    dp::PdfEditor ed;
    (void)ed.insert_blank_page(1, 200, 200);
    ed.add_text_field(1, "a", {0, 0, 50, 20}, std::string("keep"));
    const std::string before = ed.get_fields();
    expect_status(r, "invalid_argument", [&] { ed.add_text_field(1, "b", {0, 30, 50, 50}, with_nul); });
    expect_status(r, "invalid_argument", [&] { ed.add_choice_field(1, "c", {0, 60, 50, 80}, {"x", with_nul}); });
    expect_status(r, "invalid_argument", [&] { ed.add_metadata({{"/Title", with_nul}}); });
    expect_status(r, "invalid_argument", [&] { (void)ed.add_outline_item({.title = with_nul, .page_no = 1}); });
    expect_status(r, "invalid_argument", [&] { ed.update_form_field("a", {.tooltip = with_nul}); });
    expect_status(r, "invalid_argument", [&] { (void)ed.update_form_field_values({{with_nul, "overwritten"}}); });
    expect_status(r, "invalid_argument", [&] { ed.remove_form_field(with_nul); });
    expect(r, ed.get_fields() == before, "field a unchanged");
  }

  // A cache the renderer cannot reserve names the option (IC8; the bare "vector" before).
  void cache_message_case()
  {
    row_t r;
    r.file = "slice.pdf";
    r.verb = "glyph cache message";
    r.argn = {1};
    doc_t d(r, 1, true);
    dp::RenderConfig config;
    config.glyph_bbox_cache_capacity = std::int64_t(1) << 61;
    try
      {
        (void)d.page(r, 0).render(config);
        fail(r, "no error");
      }
    catch(const dp::Error& e)
      {
        expect(r, e.category() == dp::ErrorCategory::internal and
                    std::string(e.what()).find("glyph_bbox_cache_capacity 2305843009213693952") != std::string::npos,
               std::string("got: ") + e.what());
      }
  }

  // The native message survives the SDK (a by-value `err` read before the call loses it).
  void message_case()
  {
    row_t r;
    r.verb = "native message";
    try
      {
        dp::Parser parser({.threads = 0});
        fail(r, "no error");
      }
    catch(const dp::Error& e)
      {
        expect(r, e.category() == dp::ErrorCategory::invalid_argument and std::string(e.what()) == "threads must be >= 1",
               std::string("got: ") + e.what());
      }
  }
}

int main(int argc, char** argv)
{
  if(argc < 3)
    {
      std::fprintf(stderr, "usage: sdk_conformance <conformance dir> <asset dir>\n");
      return 2;
    }
  conformance_dir = argv[1];
  asset_dir = argv[2];
  auto rows = read_fixture(conformance_dir + "/slice.tsv");
  const auto docinfo = read_fixture(conformance_dir + "/docinfo.tsv"); // 4d.1: C and C++ only until 4d.3, 4d.4
  const auto editor = read_fixture(conformance_dir + "/editor.tsv", true); // 4e.1: C and C++ only until 4e.3, 4e.4
  const auto editor4f = read_fixture(conformance_dir + "/editor4f.tsv", true); // 4f.1: C and C++ only until 4f.4, 4f.5
  if(rows.empty() or docinfo.empty() or editor.empty() or editor4f.empty()) { return 1; }
  rows.insert(rows.end(), docinfo.begin(), docinfo.end());
  rows.insert(rows.end(), editor.begin(), editor.end());
  rows.insert(rows.end(), editor4f.begin(), editor4f.end());

  try
    {
      dp::set_log_level(dp::LogLevel::fatal); // first (L53)
      dp::set_resources_dir(asset_dir);
    }
  catch(const dp::Error& e)
    {
      std::fprintf(stderr, "setup failed: %s\n", e.what());
      return 1;
    }

  int skipped = 0;
  for(const auto& r : rows)
    {
      if(qpdf11_cannot(r))
        {
          std::printf("skip line %d (%s %s): qpdf 11 cannot process it (L338)\n", r.line, r.file.c_str(), r.verb.c_str());
          ++skipped;
          continue;
        }
      try
        {
          run_row(r);
        }
      catch(const dp::Error& e)
        {
          fail(r, std::string(category_name(e.category())) + ": " + e.what());
        }
    }
  try
    {
      closed_case();
      crop_thread_case();
      message_case();
      cache_message_case();
      nul_password_case();
      nul_text_case();
      accessor_case();
    }
  catch(const dp::Error& e)
    {
      std::fprintf(stderr, "FAIL closed: %s\n", e.what());
      ++failures;
    }
  std::printf("%zu rows + closed, %d skipped, %d failures\n", rows.size(), skipped, failures);
  return failures == 0 ? 0 : 1;
}
