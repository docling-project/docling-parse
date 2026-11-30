// SPDX-License-Identifier: MIT

// docling_pdf._native (plan §9.3, step 3c): nanobind over the C++ SDK
// (include/docling_pdf.hpp) only, 1:1 under the spec names. No core header.
//
// - Columns and image pixels are read-only memoryviews whose owner capsule holds
//   an SDK column, which retains its table or image (plan §3 rule 2).
// - The GIL is released around native work (create, load, run, next, render,
//   source reads, close and destruction of Parser and Run), but not while Python
//   is finalizing.
// - Parser and Run hold a mutex: close() from one thread waits for a call that
//   another thread is running without the GIL, instead of freeing under it.

#include <docling_pdf.hpp>

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/make_iterator.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace nb = nanobind;
namespace dp = docling_pdf;

namespace
{
  // ---- errors ----------------------------------------------------------------

  PyObject* error_type = nullptr; // docling_pdf._native.Error, kept for the process

  nb::object make_error(const dp::Error& e)
  {
    nb::object err = nb::borrow(error_type)(e.what());
    err.attr("_category") = nb::cast(e.category());
    err.attr("_page_number") = e.page_number() ? nb::cast(*e.page_number()) : nb::none();
    return err;
  }

  // ---- GIL -------------------------------------------------------------------

#if defined(Py_LIMITED_API)
  // Split mode (DOCLING_PDF_NANOBIND_SPLIT): PyGILState_Check is not in the limited API,
  // Py_IsFinalizing only from 3.13. Called with the GIL held.
  bool holds_gil() { return NB_CALL(gil_check)(); }
  bool is_finalizing()
  {
#if Py_LIMITED_API + 0 >= 0x030D0000
    return Py_IsFinalizing();
#else
    PyObject* f = PySys_GetObject("is_finalizing"); // borrowed; gone late in finalization
    PyObject* r = f != nullptr ? PyObject_CallNoArgs(f) : nullptr;
    const bool finalizing = r == nullptr or PyObject_IsTrue(r) != 0;
    Py_XDECREF(r);
    if(r == nullptr) { PyErr_Clear(); }
    return finalizing;
#endif
  }
#else
  bool holds_gil() { return PyGILState_Check() != 0; }
  bool is_finalizing()
  {
#if PY_VERSION_HEX >= 0x030D0000
    return Py_IsFinalizing();
#else
    return _Py_IsFinalizing();
#endif
  }
#endif

  // Released only while this thread holds the GIL and Python is not finalizing.
  class release_gil
  {
  public:
    release_gil()
    {
      if(Py_IsInitialized() and holds_gil() and not is_finalizing()) { release_.emplace(); }
    }

  private:
    std::optional<nb::gil_scoped_release> release_;
  };

  // ---- Parser and Run --------------------------------------------------------

  // A move-only SDK object behind a mutex. Calls run without the GIL and under the lock.
  template<typename T>
  struct guarded
  {
    explicit guarded(T o): obj(std::move(o)) {}
    guarded(const guarded&) = delete;
    ~guarded() { close(); }

    template<typename F>
    auto call(F&& f)
    {
      release_gil r;
      std::lock_guard<std::mutex> g(m);
      return f(obj);
    }

    void close()
    {
      release_gil r; // the last release may join the workers
      std::lock_guard<std::mutex> g(m);
      obj.close();
    }

    std::mutex m;
    T obj;
  };

  // 3c's surface until 4a.3 binds requests: Parser(renderable=) and run() over every loaded
  // document, as PageRequest::all with the parser's renderable.
  struct parser_3c
  {
    dp::Parser parser;
    bool renderable = false;
    std::vector<dp::DocumentId> docs;
    void close() { parser.close(); }
    bool is_closed() const { return parser.is_closed(); }
  };

  using py_parser = guarded<parser_3c>;
  using py_run = guarded<dp::Run>;

  // ---- columns ---------------------------------------------------------------

  template<typename T>
  using view = nb::ndarray<nb::memview, const T, nb::ndim<1>, nb::device::cpu>;
  using pixel_view = nb::ndarray<nb::memview, const std::uint8_t, nb::shape<-1, -1, 4>, nb::device::cpu>;

  template<typename C>
  nb::capsule own(C&& column)
  {
    using held_t = std::decay_t<C>;
    return nb::capsule(new held_t(std::forward<C>(column)),
                       [](void* p) noexcept { delete static_cast<held_t*>(p); });
  }

  // A zero-copy, read-only, strided 1-D view; the capsule keeps the column (and its owner).
  template<typename T>
  view<T> column_view(dp::Column<T> column)
  {
    static const T empty{}; // a column with no rows has data == NULL
    const std::size_t shape[1] = {column.size()};
    const std::int64_t strides[1] = {column.stride() / std::int64_t(sizeof(T))};
    const void* data = column.empty() ? static_cast<const void*>(&empty) : column.data();
    nb::capsule owner = own(std::move(column));
    return view<T>(data, 1, shape, owner, strides);
  }

  // One 1-D view per subpath, all sharing one owner.
  std::vector<view<double>> span_views(dp::SpanColumn<double> column)
  {
    auto* held = new dp::SpanColumn<double>(std::move(column));
    nb::capsule owner(held, [](void* p) noexcept { delete static_cast<dp::SpanColumn<double>*>(p); });
    static const double empty = 0;
    std::vector<view<double>> out;
    out.reserve(held->size());
    for(std::size_t i = 0; i < held->size(); ++i)
      {
        const std::span<const double> row = (*held)[std::int64_t(i)];
        const std::size_t shape[1] = {row.size()};
        out.emplace_back(row.empty() ? &empty : row.data(), 1, shape, owner);
      }
    return out;
  }

  nb::typed<nb::list, nb::str> text_list(const dp::TextColumn& text)
  {
    nb::typed<nb::list, nb::str> out;
    for(std::string_view s : text) { out.append(nb::str(s.data(), s.size())); }
    return out;
  }

  // ---- cells -----------------------------------------------------------------

  // The columns behind the row views, taken once per table wrapper.
  struct cell_columns
  {
    explicit cell_columns(const dp::CellTable& t):
      r_x0(t.r_x0()), r_y0(t.r_y0()), r_x1(t.r_x1()), r_y1(t.r_y1()), r_x2(t.r_x2()), r_y2(t.r_y2()),
      r_x3(t.r_x3()), r_y3(t.r_y3()), rendering_mode(t.rendering_mode()), left_to_right(t.left_to_right()),
      text(t.text())
    {
    }
    dp::Column<double> r_x0, r_y0, r_x1, r_y1, r_x2, r_y2, r_x3, r_y3;
    dp::Column<std::int32_t> rendering_mode;
    dp::Column<std::uint8_t> left_to_right;
    dp::TextColumn text;
  };

  // A row view: one cell, read from the shared columns.
  struct cell
  {
    std::shared_ptr<const cell_columns> c;
    std::int64_t i = 0;
  };

  struct cell_table : dp::CellTable
  {
    explicit cell_table(dp::CellTable t): dp::CellTable(std::move(t)) {}

    cell row(std::int64_t i) const
    {
      const auto n = std::int64_t(size()); // throws closed
      if(i < 0) { i += n; }
      if(i < 0 or i >= n) { throw nb::index_error("cell index out of range"); }
      if(not columns) { columns = std::make_shared<const cell_columns>(*this); }
      return {columns, i};
    }

    // Hides the base close(): the cached columns co-own the page; rows taken keep their own share.
    void close() noexcept
    {
      dp::CellTable::close();
      columns.reset();
    }

    mutable std::shared_ptr<const cell_columns> columns;
  };

  struct cell_iterator
  {
    const cell_table* table;
    std::int64_t i;
    cell operator*() const { return table->row(i); }
    cell_iterator& operator++()
    {
      ++i;
      return *this;
    }
    bool operator==(const cell_iterator& o) const { return i == o.i; }
  };

  // The scalar fields; any other name is passed on, so the SDK reports it.
  nb::object table_column(const dp::Table& t, const std::string& field)
  {
    if(field == "rendering_mode") { return nb::cast(column_view(t.column<std::int32_t>(field))); }
    if(field == "left_to_right") { return nb::cast(column_view(t.column<std::uint8_t>(field))); }
    return nb::cast(column_view(t.column<double>(field)));
  }

  // ---- shared idioms ---------------------------------------------------------

  // close(), is_closed, the context manager; copy = a new wrapper over the same handle.
  template<typename T, typename... Extra>
  void handle_idioms(nb::class_<T, Extra...>& c)
  {
    c.def("close", [](T& self) { self.close(); }, "Releases this wrapper's reference; later calls raise Error(closed).")
      .def_prop_ro("is_closed", [](const T& self) { return self.is_closed(); })
      .def("__enter__", [](T& self) -> T& { return self; }, nb::rv_policy::reference)
      .def("__exit__", [](T& self, nb::args) { self.close(); })
      .def("__copy__", [](const T& self) { return T(self); })
      .def("__deepcopy__", [](const T& self, nb::handle) { return T(self); }, nb::arg("memo"));
  }

  template<typename G>
  void move_only_idioms(nb::class_<G>& c, const char* name)
  {
    const std::string msg = std::string("cannot copy a ") + name;
    c.def("close", [](G& self) { self.close(); }, "Releases this wrapper's reference; later calls raise Error(closed).")
      .def_prop_ro("is_closed", [](G& self) { return self.call([](auto& o) { return o.is_closed(); }); })
      .def("__enter__", [](G& self) -> G& { return self; }, nb::rv_policy::reference)
      .def("__exit__", [](G& self, nb::args) { self.close(); })
      .def("__copy__", [msg](const G&) { throw nb::type_error(msg.c_str()); })
      .def("__deepcopy__", [msg](const G&, nb::handle) { throw nb::type_error(msg.c_str()); }, nb::arg("memo"));
  }
}

NB_MODULE(_native, m)
{
  m.doc() = "docling-pdf native API (step 3c slice, unfrozen; docs/api/spec.md)";

  // ---- enums -----------------------------------------------------------------

  nb::enum_<dp::ErrorCategory>(m, "ErrorCategory")
    .value("password", dp::ErrorCategory::password)
    .value("damaged", dp::ErrorCategory::damaged)
    .value("unsupported", dp::ErrorCategory::unsupported)
    .value("io", dp::ErrorCategory::io)
    .value("unknown", dp::ErrorCategory::unknown)
    .value("invalid_edit", dp::ErrorCategory::invalid_edit)
    .value("stale_handle", dp::ErrorCategory::stale_handle)
    .value("write", dp::ErrorCategory::write)
    .value("invalid_argument", dp::ErrorCategory::invalid_argument)
    .value("missing_content", dp::ErrorCategory::missing_content)
    .value("closed", dp::ErrorCategory::closed)
    .value("cancelled", dp::ErrorCategory::cancelled)
    .value("fatal", dp::ErrorCategory::fatal)
    .value("internal", dp::ErrorCategory::internal);

  nb::enum_<dp::LogLevel>(m, "LogLevel")
    .value("info", dp::LogLevel::info)
    .value("warning", dp::LogLevel::warning)
    .value("error", dp::LogLevel::error)
    .value("fatal", dp::LogLevel::fatal);

  nb::enum_<dp::CellKind>(m, "CellKind")
    .value("char_cells", dp::CellKind::char_cells)
    .value("word_cells", dp::CellKind::word_cells)
    .value("line_cells", dp::CellKind::line_cells);

  nb::enum_<dp::ContentMask>(m, "ContentMask", nb::is_flag())
    .value("chars", dp::ContentMask::chars)
    .value("shapes", dp::ContentMask::shapes)
    .value("bitmaps", dp::ContentMask::bitmaps);

  nb::enum_<dp::PixelFormat>(m, "PixelFormat").value("rgba8", dp::PixelFormat::rgba8);

  // ---- Error -----------------------------------------------------------------

  error_type = PyErr_NewExceptionWithDoc("docling_pdf._native.Error",
                                         "A docling-pdf error: str(e) is the message.", PyExc_RuntimeError, nullptr);
  if(error_type == nullptr) { throw nb::python_error(); }
  {
    nb::object property = nb::module_::import_("builtins").attr("property");
    nb::handle tp(error_type);
    tp.attr("category") = property(nb::cpp_function(
      [](nb::handle self) { return nb::cast<dp::ErrorCategory>(self.attr("_category")); }, nb::is_method()));
    tp.attr("page_number") = property(nb::cpp_function(
      [](nb::handle self) { return nb::cast<std::optional<int>>(self.attr("_page_number")); }, nb::is_method()));
    m.attr("Error") = tp;
  }
  nb::register_exception_translator([](const std::exception_ptr& p, void*) {
    try
      {
        std::rethrow_exception(p);
      }
    catch(const dp::Error& e)
      {
        PyErr_SetObject(error_type, make_error(e).ptr());
      }
  });

  // ---- library ---------------------------------------------------------------

  m.def("abi_version", &dp::abi_version);
  m.def("set_log_level", &dp::set_log_level, nb::arg("level"), "Process-global, startup only (spec §1.7).");
  m.def("set_resources_dir", &dp::set_resources_dir, nb::arg("utf8_path"),
        "Process-global, before the first parser (spec §1.7).");

  // ---- Rect ------------------------------------------------------------------

  nb::class_<dp::Rect>(m, "Rect")
    .def(nb::init<>())
    .def("__init__", [](dp::Rect* r, double x0, double y0, double x1, double y1) { new(r) dp::Rect{x0, y0, x1, y1}; },
         nb::arg("x0"), nb::arg("y0"), nb::arg("x1"), nb::arg("y1"))
    .def_rw("x0", &dp::Rect::x0)
    .def_rw("y0", &dp::Rect::y0)
    .def_rw("x1", &dp::Rect::x1)
    .def_rw("y1", &dp::Rect::y1);

  // ---- tables ----------------------------------------------------------------

  nb::class_<dp::Table> table(m, "Table");
  table.def("__len__", [](const dp::Table& t) { return t.size(); })
    .def("column", &table_column, nb::arg("field"), nb::sig("def column(self, field: str) -> memoryview"),
         "A scalar column by field name (spec §8).");
  handle_idioms(table);

  nb::class_<cell>(m, "Cell")
    .def_prop_ro("r_x0", [](const cell& c) { return c.c->r_x0[c.i]; })
    .def_prop_ro("r_y0", [](const cell& c) { return c.c->r_y0[c.i]; })
    .def_prop_ro("r_x1", [](const cell& c) { return c.c->r_x1[c.i]; })
    .def_prop_ro("r_y1", [](const cell& c) { return c.c->r_y1[c.i]; })
    .def_prop_ro("r_x2", [](const cell& c) { return c.c->r_x2[c.i]; })
    .def_prop_ro("r_y2", [](const cell& c) { return c.c->r_y2[c.i]; })
    .def_prop_ro("r_x3", [](const cell& c) { return c.c->r_x3[c.i]; })
    .def_prop_ro("r_y3", [](const cell& c) { return c.c->r_y3[c.i]; })
    .def_prop_ro("rendering_mode", [](const cell& c) { return c.c->rendering_mode[c.i]; })
    .def_prop_ro("left_to_right", [](const cell& c) { return c.c->left_to_right[c.i] != 0; })
    .def_prop_ro("text", [](const cell& c) {
      const std::string_view s = c.c->text[c.i];
      return nb::str(s.data(), s.size());
    })
    .def("__copy__", [](const cell& c) { return c; })
    .def("__deepcopy__", [](const cell& c, nb::handle) { return c; }, nb::arg("memo"));

  nb::class_<cell_table, dp::Table>(m, "CellTable")
    .def_prop_ro("r_x0", [](const cell_table& t) { return column_view(t.r_x0()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_y0", [](const cell_table& t) { return column_view(t.r_y0()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_x1", [](const cell_table& t) { return column_view(t.r_x1()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_y1", [](const cell_table& t) { return column_view(t.r_y1()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_x2", [](const cell_table& t) { return column_view(t.r_x2()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_y2", [](const cell_table& t) { return column_view(t.r_y2()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_x3", [](const cell_table& t) { return column_view(t.r_x3()); }, nb::rv_policy::automatic)
    .def_prop_ro("r_y3", [](const cell_table& t) { return column_view(t.r_y3()); }, nb::rv_policy::automatic)
    .def_prop_ro("rendering_mode", [](const cell_table& t) { return column_view(t.rendering_mode()); }, nb::rv_policy::automatic)
    .def_prop_ro("left_to_right", [](const cell_table& t) { return column_view(t.left_to_right()); }, nb::rv_policy::automatic)
    .def("text", [](const cell_table& t) { return text_list(t.text()); }, "Every row's text, copied into str.")
    .def("__getitem__", &cell_table::row, nb::arg("i"))
    .def("__iter__",
         [](const cell_table& t) {
           const auto n = std::int64_t(t.size());
           return nb::make_iterator<nb::rv_policy::move>(nb::type<cell_table>(), "CellIterator", cell_iterator{&t, 0},
                                    cell_iterator{&t, n});
         },
         nb::keep_alive<0, 1>())
    .def("close", [](cell_table& t) { t.close(); }, "Releases this wrapper's reference; later calls raise Error(closed).")
    .def("__exit__", [](cell_table& t, nb::args) { t.close(); })
    .def("__copy__", [](const cell_table& t) { return t; })
    .def("__deepcopy__", [](const cell_table& t, nb::handle) { return t; }, nb::arg("memo"));

  nb::class_<dp::ShapeTable, dp::Table>(m, "ShapeTable")
    .def("x", [](const dp::ShapeTable& t) { return span_views(t.x()); }, "Each subpath's x coordinates.")
    .def("y", [](const dp::ShapeTable& t) { return span_views(t.y()); }, "Each subpath's y coordinates.")
    .def("__copy__", [](const dp::ShapeTable& t) { return t; })
    .def("__deepcopy__", [](const dp::ShapeTable& t, nb::handle) { return t; }, nb::arg("memo"));

  // ---- Image -----------------------------------------------------------------

  nb::class_<dp::Image> image(m, "Image");
  image.def_prop_ro("width", &dp::Image::width)
    .def_prop_ro("height", &dp::Image::height)
    .def_prop_ro("stride", &dp::Image::stride)
    .def_prop_ro("format", &dp::Image::format)
    .def_prop_ro(
      "pixels",
      [](const dp::Image& img) {
        // (height, width, 4) over rows `stride` bytes apart
        const std::size_t shape[3] = {std::size_t(img.height()), std::size_t(img.width()), 4};
        const std::int64_t strides[3] = {img.stride(), 4, 1};
        auto px = img.pixels();
        const void* data = px.data();
        nb::capsule owner = own(std::move(px));
        return pixel_view(data, 3, shape, owner, strides);
      },
      nb::rv_policy::automatic, "Read-only (height, width, 4) RGBA view; it retains the image.");
  handle_idioms(image);

  // ---- Page ------------------------------------------------------------------

  nb::class_<dp::Page> page(m, "Page");
  page.def_prop_ro("number", &dp::Page::number)
    .def_prop_ro("is_renderable", &dp::Page::is_renderable)
    .def("cells", [](const dp::Page& p, dp::CellKind kind) { return cell_table(p.cells(kind)); }, nb::arg("kind"))
    .def("shapes", &dp::Page::shapes)
    .def(
      "render",
      [](const dp::Page& p, double scale) {
        dp::Page local = p; // a concurrent close() drops only the wrapper's reference
        release_gil r;
        return local.render(scale);
      },
      nb::arg("scale"))
    .def("intersects", &dp::Page::intersects, nb::arg("box"), nb::arg("mask"));
  handle_idioms(page);

  // ---- Source ----------------------------------------------------------------

  nb::class_<dp::Source> source(m, "Source");
  source
    .def_static(
      "from_file",
      [](const std::string& path, const std::optional<std::string>& password) {
        release_gil r;
        return dp::Source::from_file(path, password);
      },
      nb::arg("utf8_path"), nb::arg("password") = nb::none(), "The file is read once, now.")
    .def_static(
      "from_bytes",
      [](nb::bytes data, const std::optional<std::string>& password) {
        // bytes are immutable, so they may be read without the GIL
        const std::span<const std::byte> bytes(static_cast<const std::byte*>(data.data()), data.size());
        release_gil r;
        return dp::Source::from_bytes(bytes, password);
      },
      nb::arg("data"), nb::arg("password") = nb::none(), "The bytes are copied once, now.");
  handle_idioms(source);

  // ---- Run -------------------------------------------------------------------

  nb::class_<dp::PageResult>(m, "PageResult")
    .def("__bool__", [](const dp::PageResult& r) { return bool(r); })
    .def_prop_ro("document", [](const dp::PageResult& r) { return std::uint64_t(r.document()); })
    .def_prop_ro("page_number", &dp::PageResult::page_number)
    .def_prop_ro("page", [](const dp::PageResult& r) { return r.page(); }, "The page; raises the page's Error.")
    .def_prop_ro(
      "error",
      [](const dp::PageResult& r) -> nb::object {
        return r.error() ? make_error(*r.error()) : nb::none();
      },
      nb::sig("def error(self) -> Error | None"));

  nb::class_<py_run> run(m, "Run");
  run.def_prop_ro("total", [](py_run& r) { return r.call([](dp::Run& o) { return o.total(); }); })
    .def("next", [](py_run& r) { return r.call([](dp::Run& o) { return o.next(); }); },
         "Blocks for the next result; None once the run is done. A fatal run raises Error(fatal).")
    .def("__iter__", [](py_run& r) -> py_run& { return r; }, nb::rv_policy::reference)
    .def("__next__", [](py_run& r) {
      auto result = r.call([](dp::Run& o) { return o.next(); });
      if(not result) { throw nb::stop_iteration(); }
      return std::move(*result);
    });
  move_only_idioms(run, "Run");

  // ---- Parser ----------------------------------------------------------------

  nb::class_<py_parser> parser(m, "Parser");
  parser
    .def(
      "__init__",
      [](py_parser* self, int threads, int max_pending_results, bool renderable) {
        release_gil r; // the first parser loads the font tables
        new(self) py_parser(parser_3c{dp::Parser(dp::ParserOptions{threads, max_pending_results}), renderable, {}});
      },
      nb::arg("threads") = 4, nb::arg("max_pending_results") = 32, nb::arg("renderable") = false)
    .def("load", [](py_parser& p, const dp::Source& s) {
      dp::Source local = s;
      return p.call([&](parser_3c& o) { return std::uint64_t(o.docs.emplace_back(o.parser.load(local))); });
    }, nb::arg("source"))
    .def("page_count", [](py_parser& p, std::uint64_t doc) {
      return p.call([&](parser_3c& o) { return o.parser.page_count(dp::DocumentId(doc)); });
    }, nb::arg("doc"))
    .def("run", [](py_parser& p) {
      return new py_run(p.call([](parser_3c& o) {
        std::vector<dp::PageRequest> requests;
        for(auto doc : o.docs) { requests.push_back(dp::PageRequest::all(doc, {.renderable = o.renderable})); }
        return o.parser.run(requests);
      }));
    }, nb::rv_policy::take_ownership, "Starts the workers over every page of every loaded document.");
  move_only_idioms(parser, "Parser");
}
