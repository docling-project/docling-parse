// SPDX-License-Identifier: MIT

// C++ SDK conformance (plan §15.1): every row of <conformance>/slice.tsv through
// include/docling_pdf.hpp, plus the C++-only `closed` case. Compiled against
// include/ only, linked against the shared library.
//
//   sdk_conformance <conformance dir> <asset dir>
//
// view_after_release is plan §14 3b's ASan exit in C++: a column, a text column
// and image pixels stay valid after their page is closed and the run, parser and
// source are gone, because each view retains its owner (scoping §6.3).

#include <docling_pdf.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace dp = docling_pdf;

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

  std::vector<row_t> read_fixture(const std::string& path)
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
        r.file = f[0];
        r.verb = f[1];
        r.exp_raw = f[3];
        r.args = split(f[2]);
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
    if(not(std::fabs(got - want) <= tol))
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
      case dp::ErrorCategory::invalid_argument: return "invalid_argument";
      case dp::ErrorCategory::missing_content: return "missing_content";
      case dp::ErrorCategory::closed: return "closed";
      case dp::ErrorCategory::cancelled: return "cancelled";
      case dp::ErrorCategory::fatal: return "fatal";
      case dp::ErrorCategory::internal: return "internal";
      default: return "?";
      }
  }

  // Runs `call` and compares the outcome ("ok" or the error's category) with `want`.
  void expect_status(const row_t& r, const std::string& want, const std::function<void()>& call)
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
      }
    expect(r, got == want, "status " + got + ", expected " + want);
  }

  std::string path_of(const row_t& r) { return conformance_dir + "/" + r.file; }

  // One document, run to the end.
  struct doc_t
  {
    explicit doc_t(const row_t& r, int threads, bool renderable):
      source(dp::Source::from_file(path_of(r))), parser({.threads = threads, .max_pending_results = 4, .renderable = renderable})
    {
      id = parser.load(source);
      run = parser.run();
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

    dp::Source source;
    dp::Parser parser;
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
    return page.cells(cell_kind(name));
  }

  std::uint64_t checksum(const dp::Column<std::uint8_t>& px)
  {
    return std::accumulate(px.begin(), px.end(), std::uint64_t(0),
                           [](std::uint64_t h, std::uint8_t b) { return h * 1099511628211ull ^ b; });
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
          dp::Parser parser({.threads = int(r.argn[0]), .max_pending_results = int(r.argn[1])});
        });
        return;
      }
    if(v == "load_error")
      {
        auto source = dp::Source::from_file(path_of(r));
        dp::Parser parser({.threads = 1, .max_pending_results = 1});
        expect_status(r, want, [&] { parser.load(source); });
        return;
      }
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

    // the verbs below read a fully parsed document
    doc_t d(r, v == "run_order" ? int(r.argn[0]) : 2, v != "render_unrenderable");

    if(v == "run_total") { expect_near(r, double(d.total), r.expn[0], 0); }
    else if(v == "run_order")
      {
        expect(r, d.order.size() == r.expn.size(), "page count of the run");
        for(std::size_t i = 0; i < d.order.size() and i < r.expn.size(); ++i) { expect_near(r, d.order[i], r.expn[i], 0); }
      }
    else if(v == "rows") { expect_near(r, double(table_of(d.page(r, 0), r.args[1]).size()), r.expn[0], 0); }
    else if(v == "text")
      {
        auto text = d.page(r, 0).cells(cell_kind(r.args[1])).text();
        expect(r, text.at(std::int64_t(r.argn[2])) == r.exp_raw, "text");
      }
    else if(v == "f64" or v == "i32" or v == "u8")
      {
        auto table = table_of(d.page(r, 0), r.args[1]);
        auto i = std::int64_t(r.argn[2]);
        const auto& field = r.args[3];
        double got = v == "f64"   ? table.column<double>(field).at(i)
                     : v == "i32" ? table.column<std::int32_t>(field).at(i)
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
    else if(v == "points")
      {
        auto shapes = d.page(r, 0).shapes();
        auto col = r.args[3] == "x" ? shapes.x() : shapes.y();
        auto points = col.at(std::int64_t(r.argn[2]));
        expect(r, points.size() == r.expn.size(), "point count");
        for(std::size_t k = 0; k < points.size() and k < r.expn.size(); ++k) { expect_near(r, points[k], r.expn[k], r.tol); }
      }
    else if(v == "bad_field")
      {
        auto table = table_of(d.page(r, 0), r.args[1]);
        expect_status(r, want, [&] { (void)table.column<double>(r.args[2]); });
      }
    else if(v == "intersects")
      {
        const auto& m = r.args[1];
        auto mask = m == "chars" ? dp::ContentMask::chars : m == "shapes" ? dp::ContentMask::shapes : dp::ContentMask::bitmaps;
        bool hit = d.page(r, 0).intersects({r.argn[2], r.argn[3], r.argn[4], r.argn[5]}, mask);
        expect_near(r, hit ? 1 : 0, r.expn[0], 0);
      }
    else if(v == "render" or v == "pixel")
      {
        auto image = d.page(r, 0).render(r.argn[1]);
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
    else if(v == "render_unrenderable")
      {
        const auto& page = d.page(r, 0);
        expect(r, not page.is_renderable(), "is_renderable");
        expect_status(r, want, [&] { (void)page.render(r.argn[1]); });
      }
    else if(v == "view_after_release")
      {
        // scoping §6.3: take the views, drop every wrapper, then read every element
        auto page = d.page(r, 0);
        auto table = page.cells(cell_kind(r.args[1]));
        auto col = table.column<double>(r.args[2]);
        auto text = table.text();
        auto px = page.render(1.0).pixels();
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
      }
    else { fail(r, "unknown verb"); }
  }

  // C++ only (plan §3 rule 2): close() releases that wrapper's reference; later calls throw closed.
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
  const auto rows = read_fixture(conformance_dir + "/slice.tsv");
  if(rows.empty()) { return 1; }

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

  for(const auto& r : rows)
    {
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
      message_case();
    }
  catch(const dp::Error& e)
    {
      std::fprintf(stderr, "FAIL closed: %s\n", e.what());
      ++failures;
    }
  std::printf("%zu rows + closed, %d failures\n", rows.size(), failures);
  return failures == 0 ? 0 : 1;
}
