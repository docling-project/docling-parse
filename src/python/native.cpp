// SPDX-License-Identifier: MIT

// docling_pdf._native (plan §9.3, steps 3c and 4a.3): nanobind over the C++ SDK
// (include/docling_pdf.hpp) only, 1:1 under the spec names. No core header.
//
// - Columns and image pixels are read-only memoryviews whose owner capsule holds
//   an SDK column, which retains its table or image (plan §3 rule 2).
// - The GIL is released around native work (create, load, run, next, cancel, render,
//   source reads, page_count(source), close and destruction of Parser and Run), but
//   not while Python is finalizing.
// - A Parser and all its Runs share one call mutex (spec §1.4, L67 (2)): close() from one
//   thread waits for a call that another thread is running without the GIL, instead of
//   freeing under it, and a load cannot overlap a run's next(). Run's
//   cancel() and cancel_document() do not take it, and close() cancels first, so a
//   blocked next() returns (scoping §3.5).
// - Log records are delivered late (L60 A3, scoping §3.1): the library's callback
//   only queues them behind a leaf mutex and never touches the GIL; they reach the
//   Python callable on the calling thread when a call that released the GIL returns,
//   and in set_log_callback.

#include <docling_pdf.hpp>

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/make_iterator.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include <nanobind/stl/filesystem.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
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

  PyObject* error_type = nullptr;        // docling_pdf._native.Error, kept for the process
  PyObject* category_type[32] = {};      // its subclass per category code (NULL: the edit categories, 4e)

  nb::object make_error(const dp::Error& e, std::optional<bool> password_supplied = std::nullopt)
  {
    const auto code = std::size_t(e.category());
    PyObject* type = code < std::size(category_type) and category_type[code] ? category_type[code] : error_type;
    nb::object err = nb::borrow(type)(e.what());
    err.attr("_category") = nb::cast(e.category());
    err.attr("_page_number") = e.page_number() ? nb::cast(*e.page_number()) : nb::none();
    if(password_supplied) { err.attr("_password_supplied") = nb::cast(*password_supplied); }
    return err;
  }

  // ---- log records (L60 A3) ----------------------------------------------------

  struct log_record
  {
    dp::LogLevel level;
    std::string message;
  };

  // Behind a leaf mutex: nothing else is taken under it, and the GIL never.
  struct log_queue
  {
    static constexpr std::size_t capacity = 1024;
    std::mutex m;
    std::deque<log_record> records;
    std::size_t dropped = 0; // the newest records beyond capacity
    dp::LogLevel dropped_level = dp::LogLevel::info;
  };

  log_queue& logs()
  {
    static auto* q = new log_queue; // never destroyed: the library may log during static destruction
    return *q;
  }

  PyObject* log_callable = nullptr; // the Python callback (strong reference), read and written with the GIL

  // The library's callback, on the logging thread; the library holds its logger's lock.
  void queue_record(dp::LogLevel level, std::string_view message)
  {
    std::string text(message); // allocated before the lock
    log_queue& q = logs();
    std::lock_guard<std::mutex> g(q.m);
    if(q.records.size() < log_queue::capacity) { q.records.push_back({level, std::move(text)}); }
    else
      {
        ++q.dropped;
        q.dropped_level = std::max(q.dropped_level, level);
      }
  }

  // Delivers the queued records to the Python callback. With the GIL held.
  void drain_logs() noexcept
  {
    static thread_local bool draining = false; // a callback that calls docling-pdf does not recurse
    if(log_callable == nullptr or draining or PyErr_Occurred() != nullptr) { return; }
    std::deque<log_record> batch;
    std::size_t dropped = 0;
    dp::LogLevel dropped_level = dp::LogLevel::info;
    {
      log_queue& q = logs();
      std::lock_guard<std::mutex> g(q.m);
      batch.swap(q.records);
      dropped = std::exchange(q.dropped, 0);
      dropped_level = std::exchange(q.dropped_level, dp::LogLevel::info);
    }
    if(dropped > 0) { batch.push_back({dropped_level, std::to_string(dropped) + " log records dropped"}); }
    if(batch.empty()) { return; }
    draining = true;
    const nb::object fn = nb::borrow(log_callable); // the callback may replace itself
    for(const log_record& r : batch)
      {
        try
          {
            nb::object text = nb::steal(PyUnicode_DecodeUTF8(r.message.data(), Py_ssize_t(r.message.size()), "replace"));
            if(not text.is_valid()) { throw nb::python_error(); }
            fn(r.level, text);
          }
        catch(nb::python_error& e)
          {
            e.discard_as_unraisable(fn);
          }
        catch(...)
          {
            // no C++ exception leaves the drain
          }
      }
    draining = false;
  }

  void set_log_callback(nb::object fn)
  {
    if(not fn.is_none() and PyCallable_Check(fn.ptr()) == 0) { throw nb::type_error("the log callback must be callable or None"); }
    drain_logs(); // what came before goes to the previous callback
    if(fn.is_none())
      {
        if(log_callable == nullptr) { return; }
        dp::set_log_callback({}); // no record is queued after it returns
        drain_logs();
        Py_CLEAR(log_callable);
        return;
      }
    if(log_callable == nullptr) { dp::set_log_callback(&queue_record); }
    PyObject* old = std::exchange(log_callable, fn.inc_ref().ptr());
    Py_XDECREF(old);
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

  // Released only while this thread holds the GIL and Python is not finalizing. Queued
  // log records are delivered once the GIL is back.
  class release_gil
  {
  public:
    release_gil()
    {
      if(Py_IsInitialized() and holds_gil() and not is_finalizing()) { release_.emplace(); }
    }
    release_gil(const release_gil&) = delete;
    ~release_gil()
    {
      if(release_)
        {
          release_.reset();
          drain_logs();
        }
    }

  private:
    std::optional<nb::gil_scoped_release> release_;
  };

  // ---- Parser and Run --------------------------------------------------------

  // A move-only SDK object behind a mutex. Calls run without the GIL and under the lock.
  // A parser shares its mutex with all its runs (spec §1.4, L67 (2)); shared, as a run may
  // outlive its parser object.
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
      std::lock_guard<std::mutex> g(*m);
      return f(obj);
    }

    void close()
    {
      release_gil r; // the last release may join the workers
      std::lock_guard<std::mutex> g(*m);
      obj.close();
    }

    bool is_closed() { return call([](T& o) { return o.is_closed(); }); }

    std::shared_ptr<std::mutex> m = std::make_shared<std::mutex>();
    T obj;
  };

  using py_parser = guarded<dp::Parser>;

  // A Run whose cancel*() bypass the call mutex (scoping §3.5): they copy the SDK object
  // under a short lock and call the thread-safe C functions, so close() can wake a next().
  struct py_run
  {
    py_run(dp::Run r, std::shared_ptr<std::mutex> parser_m)
      : call_m(std::move(parser_m)), run(std::make_shared<dp::Run>(std::move(r)))
    {
    }
    py_run(const py_run&) = delete;
    ~py_run() { close(); }

    std::shared_ptr<dp::Run> get()
    {
      std::lock_guard<std::mutex> g(ptr_m);
      if(not run) { throw dp::ClosedError("the object is closed"); }
      return run;
    }

    std::optional<dp::PageResult> next()
    {
      release_gil r; // released first, retaken last: the copy's release may join the workers
      std::lock_guard<std::mutex> g(*call_m);
      return get()->next();
    }

    template<typename F>
    void cancel(F&& f)
    {
      release_gil r;
      f(*get());
    }

    // Cancel, then release (§3.5): a next() on another thread returns, then the call mutex is free.
    void close() noexcept
    {
      release_gil r;
      std::shared_ptr<dp::Run> mine;
      {
        std::lock_guard<std::mutex> g(ptr_m);
        mine = run;
      }
      if(not mine) { return; }
      try
        {
          mine->cancel();
        }
      catch(const dp::Error&)
        {
          // only for a NULL handle
        }
      std::lock_guard<std::mutex> g(*call_m);
      std::lock_guard<std::mutex> p(ptr_m);
      run.reset();
    } // `mine` goes first: the last release of the run, without the GIL

    bool is_closed()
    {
      std::lock_guard<std::mutex> g(ptr_m);
      return not run;
    }

    std::int64_t total() // under the short lock: a copy dropped here could be the last, with the GIL
    {
      std::lock_guard<std::mutex> g(ptr_m);
      if(not run) { throw dp::ClosedError("the object is closed"); }
      return run->total();
    }

    std::shared_ptr<std::mutex> call_m; // next() and close(), shared with the parser's calls
    std::mutex ptr_m;  // `run` itself; held only to copy or reset it
    std::shared_ptr<dp::Run> run;
  };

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
      .def_prop_ro("is_closed", [](G& self) { return self.is_closed(); })
      .def("__enter__", [](G& self) -> G& { return self; }, nb::rv_policy::reference)
      .def("__exit__", [](G& self, nb::args) { self.close(); })
      .def("__copy__", [msg](const G&) { throw nb::type_error(msg.c_str()); })
      .def("__deepcopy__", [msg](const G&, nb::handle) { throw nb::type_error(msg.c_str()); }, nb::arg("memo"));
  }
}

NB_MODULE(_native, m)
{
  m.doc() = "docling-pdf native API (unfrozen; docs/api/spec.md)";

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
  {
    // One subclass per category (scoping b9); the edit categories raise Error until 4e.
    const std::pair<dp::ErrorCategory, const char*> subclasses[] = {
      {dp::ErrorCategory::password, "PasswordError"},
      {dp::ErrorCategory::damaged, "DamagedError"},
      {dp::ErrorCategory::unsupported, "UnsupportedError"},
      {dp::ErrorCategory::io, "IoError"},
      {dp::ErrorCategory::unknown, "UnknownError"},
      {dp::ErrorCategory::invalid_argument, "InvalidArgumentError"},
      {dp::ErrorCategory::missing_content, "MissingContentError"},
      {dp::ErrorCategory::closed, "ClosedError"},
      {dp::ErrorCategory::cancelled, "CancelledError"},
      {dp::ErrorCategory::fatal, "FatalError"},
      {dp::ErrorCategory::internal, "InternalError"},
    };
    for(const auto& [category, name] : subclasses)
      {
        const std::string qualified = std::string("docling_pdf._native.") + name;
        PyObject* t = PyErr_NewExceptionWithDoc(qualified.c_str(), "A docling-pdf error of this category.", error_type,
                                                nullptr);
        if(t == nullptr) { throw nb::python_error(); }
        category_type[std::size_t(category)] = t;
        m.attr(name) = nb::handle(t);
      }
    nb::object property = nb::module_::import_("builtins").attr("property");
    nb::handle(category_type[std::size_t(dp::ErrorCategory::password)]).attr("password_supplied") =
      property(nb::cpp_function([](nb::handle self) { return nb::cast<bool>(self.attr("_password_supplied")); },
                                nb::is_method()));
  }
  nb::register_exception_translator([](const std::exception_ptr& p, void*) {
    try
      {
        std::rethrow_exception(p);
      }
    catch(const dp::PasswordError& e)
      {
        PyErr_SetObject(category_type[std::size_t(dp::ErrorCategory::password)], make_error(e, e.password_supplied()).ptr());
      }
    catch(const dp::Error& e)
      {
        nb::object err = make_error(e);
        PyErr_SetObject(reinterpret_cast<PyObject*>(Py_TYPE(err.ptr())), err.ptr());
      }
  });

  // ---- library ---------------------------------------------------------------

  m.def("abi_version", &dp::abi_version);
  m.def("set_log_level", &dp::set_log_level, nb::arg("level"), "Process-global, startup only (spec §1.7).");
  m.def("set_resources_dir", &dp::set_resources_dir, nb::arg("utf8_path"),
        "Process-global, before the first parser (spec §1.7).");
  m.def("set_log_callback", &set_log_callback, nb::arg("callback").none(),
        nb::sig("def set_log_callback(callback: collections.abc.Callable[[LogLevel, str], None] | None) -> None"),
        "Process-global. Records at or above the log level are queued and delivered on the calling thread\n"
        "when a docling-pdf call that released the GIL returns, and in this call (spec §1.9). None restores stderr.");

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
      [](const std::filesystem::path& path, const std::optional<std::string>& password) {
        const std::u8string u8 = path.u8string();
        const std::string utf8(u8.begin(), u8.end());
        release_gil r;
        return dp::Source::from_file(utf8, password);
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

  m.def(
    "page_count",
    [](const dp::Source& s) {
      dp::Source local = s;
      release_gil r;
      return dp::page_count(local);
    },
    nb::arg("source"), "The page count without loading the source into a parser; load errors as Parser.load.");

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
  run.def_prop_ro("total", &py_run::total)
    .def("next", &py_run::next,
         "Blocks for the next result; None once the run is done or cancelled. A fatal run raises FatalError.")
    .def("cancel", [](py_run& r) { r.cancel([](dp::Run& o) { o.cancel(); }); },
         "From any thread, also while another thread is in next(): undelivered pages are dropped, next() returns None.")
    .def(
      "cancel_document", [](py_run& r, std::uint64_t doc) { r.cancel([&](dp::Run& o) { o.cancel_document(dp::DocumentId(doc)); }); },
      nb::arg("doc"), "As cancel(), for one document; the run goes on with the others.")
    .def("__iter__", [](py_run& r) -> py_run& { return r; }, nb::rv_policy::reference)
    .def("__next__", [](py_run& r) {
      auto result = r.next();
      if(not result) { throw nb::stop_iteration(); }
      return std::move(*result);
    });
  move_only_idioms(run, "Run");

  // ---- PageRequest -----------------------------------------------------------

  nb::class_<dp::PageRequest>(m, "PageRequest")
    .def_static(
      "all", [](std::uint64_t doc, bool renderable) { return dp::PageRequest::all(dp::DocumentId(doc), {renderable}); },
      nb::arg("doc"), nb::arg("renderable") = false, "Every page of the document.")
    .def_static(
      "pages",
      [](std::uint64_t doc, std::vector<std::int32_t> pages, bool renderable) {
        return dp::PageRequest::pages(dp::DocumentId(doc), std::move(pages), {renderable});
      },
      nb::arg("doc"), nb::arg("pages"), nb::arg("renderable") = false, "These pages (1-based), sorted and de-duplicated.")
    .def_static(
      "range",
      [](std::uint64_t doc, int first, int last, bool renderable) {
        return dp::PageRequest::range(dp::DocumentId(doc), first, last, {renderable});
      },
      nb::arg("doc"), nb::arg("first"), nb::arg("last"), nb::arg("renderable") = false,
      "Pages first..last inclusive (1-based); a last beyond the document is clipped.")
    .def_prop_ro("document", [](const dp::PageRequest& q) { return std::uint64_t(q.document()); });

  // ---- Parser ----------------------------------------------------------------

  nb::class_<py_parser> parser(m, "Parser");
  parser
    .def(
      "__init__",
      [](py_parser* self, int threads, int max_pending_results) {
        release_gil r; // the first parser loads the font tables
        new(self) py_parser(dp::Parser(dp::ParserOptions{threads, max_pending_results}));
      },
      nb::arg("threads") = 4, nb::arg("max_pending_results") = 32)
    .def("load", [](py_parser& p, const dp::Source& s) {
      dp::Source local = s;
      return p.call([&](dp::Parser& o) { return std::uint64_t(o.load(local)); });
    }, nb::arg("source"))
    .def("unload", [](py_parser& p, std::uint64_t doc) {
      p.call([&](dp::Parser& o) { o.unload(dp::DocumentId(doc)); });
    }, nb::arg("doc"), "Refused while a run's pages are outstanding; pages already returned stay valid.")
    .def("page_count", [](py_parser& p, std::uint64_t doc) {
      return p.call([&](dp::Parser& o) { return o.page_count(dp::DocumentId(doc)); });
    }, nb::arg("doc"))
    .def("run", [](py_parser& p, const std::vector<dp::PageRequest>& requests) {
      return new py_run(p.call([&](dp::Parser& o) { return o.run(requests); }), p.m);
    }, nb::arg("requests"), nb::rv_policy::take_ownership,
       "Starts the workers over the requests; one running run per parser, a new run detaches a finished one.");
  move_only_idioms(parser, "Parser");
}
