// SPDX-License-Identifier: MIT

// docling_pdf._native (plan §9.3, steps 3c, 4a.3, 4d.3, 4e.3 and 4f.4): nanobind over the C++ SDK
// (include/docling_pdf.hpp) only, 1:1 under the spec names. No core header. 4f.4: passwords are str or
// bytes, the two open dictionaries dicts (json.dumps here), the update calls' "not given" is Ellipsis.
//
// - Columns and image pixels are read-only memoryviews whose owner capsule holds
//   an SDK column, which retains its table or image (plan §3 rule 2).
// - The GIL is released around native work (create, load, run, next, cancel, render,
//   source reads, page_count(source), every PdfEditor call and page-view read, close and
//   destruction of Parser, Run and PdfEditor), but
//   not while Python is finalizing. A render copies its page and config first: one page
//   may be rendered from several threads (spec §1.4, 4c.1), and the binding keeps no
//   state of its own on a page.
// - A Parser and all its Runs share one call mutex (spec §1.4, L67 (2)): close() from one
//   thread waits for a call that another thread is running without the GIL, instead of
//   freeing under it, and a load cannot overlap a run's next(). Run's
//   cancel() and cancel_document() do not take it, and close() cancels first, so a
//   blocked next() returns (scoping §3.5).
// - A PdfEditor has its own call mutex the same way (4e.3, scoping §10 risk 6): close()
//   waits for an edit or page() running on another thread. A page view copies its
//   handle under the GIL and reads without it; the C layer serializes it with its editor.
// - Log records are delivered late (L60 A3, scoping §3.1): the library's callback
//   only queues them behind a leaf mutex and never touches the GIL; they reach the
//   Python callable on the calling thread when a call that released the GIL returns,
//   and in set_log_callback.

#include <docling_pdf.hpp>
#include "../capi/docling_pdf_private.h" // the private render export (L158): not the SDK

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/make_iterator.h>
#include <nanobind/stl/array.h>
#include <nanobind/stl/map.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>

#include <nanobind/stl/filesystem.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace nb = nanobind;
namespace dp = docling_pdf;

namespace
{
  // ---- output enums (Q94) ----------------------------------------------------

  // An output value set may grow within a 0.x minor and within ABI 1 (spec §1.6): a value newer than this module
  // converts to a member of its enum that carries the number (made by the enum's _missing_, set below), where
  // nanobind would raise ValueError.
  template<typename E>
  nb::object output_enum(E value)
  {
    return nb::type<E>()(static_cast<std::int32_t>(value));
  }

  // The enum's _missing_: one pseudo-member per unknown int, kept so that equal values are the same member.
  nb::object unrecognized_member(nb::handle cls, nb::handle value)
  {
    if(not nb::isinstance<nb::int_>(value)) { return nb::none(); }
    const nb::module_ builtins = nb::module_::import_("builtins");
    // An IntEnum (TextVisibility) is an int: its member must be made by int.__new__, and reads as the plain int.
    const nb::object int_type = builtins.attr("int");
    nb::object member = nb::issubclass(cls, int_type) ? int_type.attr("__new__")(cls, value)
                                                      : builtins.attr("object").attr("__new__")(cls);
    member.attr("_value_") = value;
    member.attr("_name_") = nb::str("unrecognized_{}").format(value);
    return cls.attr("_value2member_map_").attr("setdefault")(value, member);
  }

  // ---- errors ----------------------------------------------------------------

  PyObject* error_type = nullptr;        // docling_pdf._native.Error, kept for the process
  PyObject* category_type[32] = {};      // its subclass per category code

  nb::object make_error(const dp::Error& e, std::optional<bool> password_supplied = std::nullopt)
  {
    const auto code = std::size_t(e.category());
    PyObject* type = code < std::size(category_type) and category_type[code] ? category_type[code] : error_type;
    nb::object err = nb::borrow(type)(e.what());
    err.attr("_category") = output_enum(e.category()); // Q98: a newer status keeps its number (L255)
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
        q.dropped_level = q.dropped == 0 ? level : std::max(q.dropped_level, level); // no floor: a newer level may be below info
        ++q.dropped;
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
            fn(output_enum(r.level), text); // Q98: a newer level keeps its number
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
  // The abi3 module (Q160) and split mode: PyGILState_Check is not in the limited API,
  // Py_IsFinalizing only from 3.13. Called with the GIL held.
  bool holds_gil() { return NB_CALL(gil_check)(); }
  bool is_finalizing()
  {
#if Py_LIMITED_API + 0 >= 0x030D0000
    return Py_IsFinalizing();
#else
    // An exception may be pending (an object freed while it propagates): kept across the call, whose own error
    // is dropped, else the caller sees "error return without exception set".
    PyObject *type, *value, *trace;
    PyErr_Fetch(&type, &value, &trace);
    PyObject* f = PySys_GetObject("is_finalizing"); // borrowed; gone late in finalization
    PyObject* r = f != nullptr ? PyObject_CallNoArgs(f) : nullptr;
    const bool finalizing = r == nullptr or PyObject_IsTrue(r) != 0;
    Py_XDECREF(r);
    PyErr_Restore(type, value, trace);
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
    release_gil();
    release_gil(const release_gil&) = delete;
    ~release_gil();

  private:
    std::optional<nb::gil_scoped_release> release_;
  };

  release_gil::release_gil()
  {
    if(Py_IsInitialized() and holds_gil() and not is_finalizing()) { release_.emplace(); }
  }

  release_gil::~release_gil()
  {
    if(release_)
      {
        release_.reset();
        drain_logs();
      }
  }

  // The C handle of an SDK page, for the private entry (L158); handle::get() is protected.
  struct private_page_access : dp::Page
  {
    static const dpdf_page_t* of(const dp::Page& page);
  };

  const dpdf_page_t* private_page_access::of(const dp::Page& page)
  {
    return (page.*&private_page_access::get)();
  }

  // ---- Parser and Run --------------------------------------------------------

  // A move-only SDK object behind a mutex. Calls run without the GIL and under the lock.
  // A parser shares its mutex with all its runs (spec §1.4, L67 (2)); shared, as a run may
  // outlive its parser object.
  template<typename T>
  struct guarded
  {
    explicit guarded(T o);
    guarded(const guarded&) = delete;
    ~guarded();

    template<typename F>
    auto call(F&& f);

    void close();

    bool is_closed();

    std::shared_ptr<std::mutex> m = std::make_shared<std::mutex>();
    T obj;
  };

  template<typename T>
  guarded<T>::guarded(T o) : obj(std::move(o))
  {
  }

  template<typename T>
  guarded<T>::~guarded()
  {
    close();
  }

  template<typename T>
  template<typename F>
  auto guarded<T>::call(F&& f)
  {
    release_gil r;
    std::lock_guard<std::mutex> g(*m);
    return f(obj);
  }

  template<typename T>
  void guarded<T>::close()
  {
    release_gil r; // the last release may join the workers
    std::lock_guard<std::mutex> g(*m);
    obj.close();
  }

  template<typename T>
  bool guarded<T>::is_closed()
  {
    return call([](T& o) { return o.is_closed(); });
  }

  using py_parser = guarded<dp::Parser>;

  // A Run whose cancel*() bypass the call mutex (scoping §3.5): they copy the SDK object
  // under a short lock and call the thread-safe C functions, so close() can wake a next().
  struct py_run
  {
    py_run(dp::Run r, std::shared_ptr<std::mutex> parser_m);
    py_run(const py_run&) = delete;
    ~py_run();

    std::shared_ptr<dp::Run> get();

    std::optional<dp::PageResult> next();

    template<typename F>
    void cancel(F&& f);

    // Cancel, then release (§3.5): a next() on another thread returns, then the call mutex is free.
    void close() noexcept; // `mine` goes first: the last release of the run, without the GIL

    bool is_closed();

    std::int64_t total(); // under the short lock: a copy dropped here could be the last, with the GIL

    std::shared_ptr<std::mutex> call_m; // next() and close(), shared with the parser's calls
    std::mutex ptr_m;  // `run` itself; held only to copy or reset it
    std::shared_ptr<dp::Run> run;
  };

  py_run::py_run(dp::Run r, std::shared_ptr<std::mutex> parser_m) :
    call_m(std::move(parser_m)), run(std::make_shared<dp::Run>(std::move(r)))
  {
  }

  py_run::~py_run()
  {
    close();
  }

  std::shared_ptr<dp::Run> py_run::get()
  {
    std::lock_guard<std::mutex> g(ptr_m);
    if(not run) { throw dp::ClosedError("the object is closed"); }
    return run;
  }

  std::optional<dp::PageResult> py_run::next()
  {
    release_gil r; // released first, retaken last: the copy's release may join the workers
    std::lock_guard<std::mutex> g(*call_m);
    return get()->next();
  }

  template<typename F>
  void py_run::cancel(F&& f)
  {
    release_gil r;
    f(*get());
  }

  void py_run::close() noexcept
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
  }

  bool py_run::is_closed()
  {
    std::lock_guard<std::mutex> g(ptr_m);
    return not run;
  }

  std::int64_t py_run::total()
  {
    std::lock_guard<std::mutex> g(ptr_m);
    if(not run) { throw dp::ClosedError("the object is closed"); }
    return run->total();
  }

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

  // ---- tables and row views --------------------------------------------------

  // The columns behind a table wrapper's row views. Each is taken on its first read through a
  // row view and then shared, so a row view builds the span index only of the fields it reads
  // (scoping §3.2). Used with the GIL held.
  struct row_columns
  {
    row_columns(dp::Table t, std::size_t fields);

    template<typename T>
    const dp::Column<T>& get(std::size_t slot, const char* name);

    dp::Table table; // retains the C table: a row view outlives its wrapper
    std::vector<std::shared_ptr<const void>> slots;
  };

  row_columns::row_columns(dp::Table t, std::size_t fields) : table(std::move(t)), slots(fields)
  {
  }

  template<typename T>
  const dp::Column<T>& row_columns::get(std::size_t slot, const char* name)
  {
    auto& s = slots[slot];
    if(not s) { s = std::make_shared<const dp::Column<T>>(table.column<T>(name)); }
    return *static_cast<const dp::Column<T>*>(s.get());
  }

  // A row view of a table of kind Tag: one row, read from the shared columns.
  template<typename Tag>
  struct row_view
  {
    std::shared_ptr<row_columns> c;
    std::int64_t i = 0;
  };

  // A table wrapper with row views; Tag::fields counts its fields (set when it is bound).
  template<typename Base, typename Tag>
  struct row_table : Base
  {
    explicit row_table(Base t);

    row_view<Tag> row(std::int64_t i) const;

    // Hides the base close(): the cached columns co-own the page; rows taken keep their own share.
    void close() noexcept;

    mutable std::shared_ptr<row_columns> columns;
  };

  template<typename Base, typename Tag>
  row_table<Base, Tag>::row_table(Base t) : Base(std::move(t))
  {
  }

  template<typename Base, typename Tag>
  row_view<Tag> row_table<Base, Tag>::row(std::int64_t i) const
  {
    const auto n = std::int64_t(this->size()); // throws closed
    if(i < 0) { i += n; }
    if(i < 0 or i >= n) { throw nb::index_error("row index out of range"); }
    if(not columns) { columns = std::make_shared<row_columns>(dp::Table(*this), Tag::fields); }
    return {columns, i};
  }

  template<typename Base, typename Tag>
  void row_table<Base, Tag>::close() noexcept
  {
    Base::close();
    columns.reset();
  }

  template<typename Table>
  struct row_iterator
  {
    const Table* table;
    std::int64_t i;
    auto operator*() const;
    row_iterator& operator++();
    bool operator==(const row_iterator& o) const;
  };

  template<typename Table>
  auto row_iterator<Table>::operator*() const
  {
    return table->row(i);
  }

  template<typename Table>
  auto row_iterator<Table>::operator++() -> row_iterator&
  {
    ++i;
    return *this;
  }

  template<typename Table>
  bool row_iterator<Table>::operator==(const row_iterator& o) const
  {
    return i == o.i;
  }

  struct cell_tag { static inline std::size_t fields = 0; };
  struct shape_tag { static inline std::size_t fields = 0; };
  struct image_tag { static inline std::size_t fields = 0; };
  struct widget_tag { static inline std::size_t fields = 0; };
  struct link_tag { static inline std::size_t fields = 0; };
  struct annotation_tag { static inline std::size_t fields = 0; };
  struct editor_annotation_tag { static inline std::size_t fields = 0; };
  struct timing_tag { static inline std::size_t fields = 0; };
  struct box_tag { static inline std::size_t fields = 0; }; // no row views
  struct outline_tag { static inline std::size_t fields = 0; };
  struct info_tag { static inline std::size_t fields = 0; };
  struct named_destination_tag { static inline std::size_t fields = 0; };
  struct open_destination_tag { static inline std::size_t fields = 0; };
  struct attachment_tag { static inline std::size_t fields = 0; };
  struct script_tag { static inline std::size_t fields = 0; };

  using cell_table = row_table<dp::CellTable, cell_tag>;
  using shape_table = row_table<dp::ShapeTable, shape_tag>;
  using image_table = row_table<dp::ImageTable, image_tag>;
  using widget_table = row_table<dp::WidgetTable, widget_tag>;
  using link_table = row_table<dp::LinkTable, link_tag>;
  using annotation_table = row_table<dp::AnnotationTable, annotation_tag>;
  using editor_annotation_table = row_table<dp::PdfEditorAnnotationTable, editor_annotation_tag>;
  using timing_table = row_table<dp::TimingTable, timing_tag>;
  using outline_table = row_table<dp::OutlineTable, outline_tag>;
  using info_table = row_table<dp::InfoTable, info_tag>;
  using named_destination_table = row_table<dp::NamedDestinationTable, named_destination_tag>;
  using open_destination_table = row_table<dp::OpenDestinationTable, open_destination_tag>;
  using attachment_table = row_table<dp::AttachmentTable, attachment_tag>;
  using script_table = row_table<dp::ScriptTable, script_tag>;

  // The dtype of every scalar field name, filled as the fields are bound, for Table.column.
  // A name has one dtype in every table kind (checked when bound).
  enum class scalar_kind { f64, i32, u8, i64 };
  std::map<std::string, scalar_kind>& scalar_kinds()
  {
    static std::map<std::string, scalar_kind> kinds;
    return kinds;
  }

  // A scalar field by name; any other name is passed on as F64, so the SDK reports it.
  nb::object table_column(const dp::Table& t, const std::string& field)
  {
    const auto it = scalar_kinds().find(field);
    const scalar_kind kind = it == scalar_kinds().end() ? scalar_kind::f64 : it->second;
    if(kind == scalar_kind::i32) { return nb::cast(column_view(t.column<std::int32_t>(field))); }
    if(kind == scalar_kind::u8) { return nb::cast(column_view(t.column<std::uint8_t>(field))); }
    if(kind == scalar_kind::i64) { return nb::cast(column_view(t.column<std::int64_t>(field))); }
    return nb::cast(column_view(t.column<double>(field)));
  }

  // Binds the fields of one table kind (spec §8): a scalar is a memoryview property of the table
  // and a float, int or bool (U8) of the row view; a string field is a method of the table that
  // copies every row into str, and a str of the row view; a span field is a method of the table
  // giving one memoryview per row, and a memoryview of the row view. `rows` may be null.
  template<typename Table, typename Tag>
  struct field_binder
  {
    using row_t = row_view<Tag>;

    nb::class_<Table, dp::Table> table;
    std::optional<nb::class_<row_t>> rows;

    // `Row` is the row view's type: T, or an enum class over T (the column stays T).
    template<typename T, typename Row = T>
    field_binder& scalar(const char* name);

    field_binder& text(const char* name);

    field_binder& spans(const char* name);

    field_binder& box();

    // The destination record of the DocumentInfo tables (spec §8.7, b6).
    field_binder& destination();
  };

  template<typename Table, typename Tag>
  template<typename T, typename Row>
  auto field_binder<Table, Tag>::scalar(const char* name) -> field_binder&
  {
    const scalar_kind kind = std::is_same_v<T, double>         ? scalar_kind::f64
                             : std::is_same_v<T, std::int32_t> ? scalar_kind::i32
                             : std::is_same_v<T, std::int64_t> ? scalar_kind::i64
                                                               : scalar_kind::u8;
    if(not scalar_kinds().emplace(name, kind).second and scalar_kinds().at(name) != kind)
      {
        throw std::logic_error(std::string("field ") + name + " has two dtypes");
      }
    table.def_prop_ro(name, [name](const Table& t) { return column_view(t.template column<T>(name)); },
                      nb::rv_policy::automatic);
    if(rows)
      {
        const std::size_t slot = Tag::fields++;
        if constexpr(std::is_enum_v<Row>) // an output value set: a newer value keeps its number (Q94)
          {
            const std::string sig = std::string("def ") + name + "(self) -> " +
                                    nb::cast<std::string>(nb::type<Row>().attr("__name__"));
            rows->def_prop_ro(
              name,
              [name, slot](const row_t& r) {
                return output_enum(static_cast<Row>(r.c->template get<T>(slot, name)[r.i]));
              },
              nb::sig(sig.c_str()));
          }
        else
          {
            rows->def_prop_ro(name, [name, slot](const row_t& r) {
              const T v = r.c->template get<T>(slot, name)[r.i];
              if constexpr(std::is_same_v<T, std::uint8_t>) { return v != 0; }
              else { return v; }
            });
          }
      }
    return *this;
  }

  template<typename Table, typename Tag>
  auto field_binder<Table, Tag>::text(const char* name) -> field_binder&
  {
    table.def(name, [name](const Table& t) { return text_list(t.template column<std::string_view>(name)); },
              "Every row's value, copied into str.");
    if(rows)
      {
        const std::size_t slot = Tag::fields++;
        rows->def_prop_ro(name, [name, slot](const row_t& r) {
          const std::string_view s = r.c->template get<std::string_view>(slot, name)[r.i];
          return nb::str(s.data(), s.size());
        });
      }
    return *this;
  }

  template<typename Table, typename Tag>
  auto field_binder<Table, Tag>::spans(const char* name) -> field_binder&
  {
    table.def(name, [name](const Table& t) { return span_views(t.template column<std::span<const double>>(name)); },
              "One read-only memoryview per row, sharing one owner.");
    if(rows)
      {
        const std::size_t slot = Tag::fields++;
        rows->def_prop_ro(
          name,
          [name, slot](const row_t& r) {
            const auto& column = r.c->template get<std::span<const double>>(slot, name);
            static const double empty = 0;
            const std::span<const double> s = column[r.i];
            const std::size_t shape[1] = {s.size()};
            return view<double>(s.empty() ? &empty : s.data(), 1, shape, own(dp::SpanColumn<double>(column)));
          },
          nb::rv_policy::automatic);
      }
    return *this;
  }

  template<typename Table, typename Tag>
  auto field_binder<Table, Tag>::box() -> field_binder&
  {
    for(const char* name : {"x0", "y0", "x1", "y1"}) { scalar<double>(name); }
    return *this;
  }

  template<typename Table, typename Tag>
  auto field_binder<Table, Tag>::destination() -> field_binder&
  {
    return scalar<std::uint8_t>("has_page").template scalar<std::int32_t>("page").template scalar<std::int32_t>("kind")
      .template scalar<std::uint8_t>("has_point").template scalar<double>("x").template scalar<double>("y")
      .template scalar<double>("page_width").template scalar<double>("page_height").spans("arguments");
  }

  // A table class whose copies keep their kind.
  template<typename Table, typename Tag>
  field_binder<Table, Tag> bind_table(nb::module_& m, const char* name)
  {
    nb::class_<Table, dp::Table> t(m, name);
    t.def("__copy__", [](const Table& tb) { return tb; })
      .def("__deepcopy__", [](const Table& tb, nb::handle) { return tb; }, nb::arg("memo"));
    return {t, std::nullopt};
  }

  // A table class with row views: indexing (negative from the end), iteration, and a close()
  // that also drops the cached columns.
  template<typename Table, typename Tag>
  field_binder<Table, Tag> bind_rows(nb::module_& m, const char* name, const char* row_name, const char* iterator_name)
  {
    auto b = bind_table<Table, Tag>(m, name);
    nb::class_<row_view<Tag>> r(m, row_name);
    r.def("__copy__", [](const row_view<Tag>& v) { return v; })
      .def("__deepcopy__", [](const row_view<Tag>& v, nb::handle) { return v; }, nb::arg("memo"));
    b.table.def("__getitem__", &Table::row, nb::arg("i"))
      .def(
        "__iter__",
        [iterator_name](const Table& tb) {
          const auto n = std::int64_t(tb.size());
          return nb::make_iterator<nb::rv_policy::move>(nb::type<Table>(), iterator_name, row_iterator<Table>{&tb, 0},
                                                        row_iterator<Table>{&tb, n});
        },
        nb::keep_alive<0, 1>())
      .def("close", [](Table& tb) { tb.close(); }, "Releases this wrapper's reference; later calls raise Error(closed).")
      .def("__exit__", [](Table& tb, nb::args) { tb.close(); });
    b.rows = r;
    return b;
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

  // ---- 4f.4 argument shapes ----------------------------------------------------

  // DecodeOptions as keyword arguments (spec §6.1); only renderable is positional. Binds `make(leading...,
  // options)` as `name`: a static factory, or (Static false) a method whose first leading argument is self.
  // `extra`: the nb::arg of the other leading arguments, then the docstring.
  template<bool Static, typename... Leading, typename Class, typename Make, typename... Extra>
  void def_with_decode_options(Class& cls, const char* name, Make make, const Extra&... extra)
  {
    auto bound = [make](Leading... leading, bool renderable, bool keep_shapes, bool keep_bitmaps, bool keep_clips,
                        bool keep_char_cells, bool create_word_cells, bool create_line_cells, bool keep_glyphs,
                        bool char_normalization, bool apply_actual_text, bool detect_occluded_text,
                        bool remove_duplicate_cells, dp::PageBoundary page_boundary, double min_visible_clip_extent,
                        bool keep_image_bytes, std::optional<int> max_num_lines, std::optional<int> max_num_bitmaps,
                        std::optional<dp::RenderConfig> eager) {
      return make(std::forward<Leading>(leading)...,
                  dp::DecodeOptions{renderable, keep_shapes, keep_bitmaps, keep_clips, keep_char_cells,
                                    create_word_cells, create_line_cells, keep_glyphs, char_normalization,
                                    apply_actual_text, detect_occluded_text, remove_duplicate_cells, page_boundary,
                                    min_visible_clip_extent, keep_image_bytes, max_num_lines, max_num_bitmaps, eager});
    };
    const dp::DecodeOptions defaults;
    auto def = [&](const auto&... args) {
      if constexpr(Static) { cls.def_static(name, bound, args...); }
      else { cls.def(name, bound, args...); }
    };
    def(extra...,
        nb::arg("renderable") = defaults.renderable,
        nb::kw_only(),
        nb::arg("keep_shapes") = defaults.keep_shapes,
        nb::arg("keep_bitmaps") = defaults.keep_bitmaps,
        nb::arg("keep_clips") = defaults.keep_clips,
        nb::arg("keep_char_cells") = defaults.keep_char_cells,
        nb::arg("create_word_cells") = defaults.create_word_cells,
        nb::arg("create_line_cells") = defaults.create_line_cells,
        nb::arg("keep_glyphs") = defaults.keep_glyphs,
        nb::arg("char_normalization") = defaults.char_normalization,
        nb::arg("apply_actual_text") = defaults.apply_actual_text,
        nb::arg("detect_occluded_text") = defaults.detect_occluded_text,
        nb::arg("remove_duplicate_cells") = defaults.remove_duplicate_cells,
        nb::arg("page_boundary") = defaults.page_boundary,
        nb::arg("min_visible_clip_extent") = defaults.min_visible_clip_extent,
        nb::arg("keep_image_bytes") = defaults.keep_image_bytes,
        nb::arg("max_num_lines") = defaults.max_num_lines,
        nb::arg("max_num_bitmaps") = defaults.max_num_bitmaps,
        nb::arg("eager") = defaults.eager);
  }

  // A password (4f.1, spec §4): a str is text, prepared when the source is made; bytes are used as given. Bytes are
  // immutable, so the copy may be taken now and used without the GIL.
  using password_arg = std::variant<nb::bytes, std::string>;
  dp::Password password_of(const password_arg& p)
  {
    if(const auto* text = std::get_if<std::string>(&p)) { return dp::Password::text(*text); }
    const auto& data = std::get<nb::bytes>(p);
    return dp::Password::bytes(std::span(static_cast<const std::byte*>(data.data()), data.size()));
  }

  // A str or os.PathLike as UTF-8 (spec §1.9 Paths).
  std::string utf8_path(const std::filesystem::path& path)
  {
    const std::u8string u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
  }

  // A dict as the JSON text the C layer converts to PDF syntax (L111): json.dumps, under the GIL.
  std::string json_text(const nb::dict& d) { return nb::cast<std::string>(nb::module_::import_("json").attr("dumps")(d)); }

  // An update's argument (4f.2, today's _UNSET): Ellipsis, the default, is not given; None is Python's None.
  bool given(nb::handle h) { return not h.is(nb::ellipsis()); }
  // An argument of the wrong type is TypeError, as for a typed parameter.
  template<typename T>
  T arg_of(nb::handle h, const char* name)
  {
    T out{};
    if(not nb::try_cast(h, out)) { throw nb::type_error((std::string("incompatible argument ") + name).c_str()); }
    return out;
  }
  template<typename T>
  std::optional<T> maybe(nb::handle h, const char* name)
  {
    if(h.is_none()) { return std::nullopt; }
    return arg_of<T>(h, name);
  }
  // An editor rect: a Rect (IPY1) or four numbers, left, bottom, right, top; by value, read without the GIL.
  using rect_arg = std::variant<dp::Rect, std::array<double, 4>>;
  dp::Rect rect_of(const rect_arg& r)
  {
    if(const auto* rect = std::get_if<dp::Rect>(&r)) { return *rect; }
    const auto& a = std::get<std::array<double, 4>>(r);
    return {a[0], a[1], a[2], a[3]};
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
    .value("over_limit", dp::ErrorCategory::over_limit)
    .value("invalid_edit", dp::ErrorCategory::invalid_edit)
    .value("stale_handle", dp::ErrorCategory::stale_handle)
    .value("write", dp::ErrorCategory::write)
    .value("invalid_argument", dp::ErrorCategory::invalid_argument)
    .value("missing_content", dp::ErrorCategory::missing_content)
    .value("closed", dp::ErrorCategory::closed)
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

  nb::enum_<dp::TextMode>(m, "TextMode").value("plain", dp::TextMode::plain).value("layout", dp::TextMode::layout);
  nb::enum_<dp::TextVisibility>(m, "TextVisibility", nb::is_arithmetic(),
                                "Cell.visibility: whether a cell's glyphs leave ink on the page, and if not, why "
                                "(spec §8.1).")
    .value("painted", dp::TextVisibility::painted)
    .value("invisible", dp::TextVisibility::invisible)
    .value("clip_only", dp::TextVisibility::clip_only)
    .value("clipped_out", dp::TextVisibility::clipped_out)
    .value("transparent", dp::TextVisibility::transparent)
    .value("occluded", dp::TextVisibility::occluded);

  nb::enum_<dp::PageBoundary>(m, "PageBoundary")
    .value("crop", dp::PageBoundary::crop)
    .value("media", dp::PageBoundary::media);

  nb::enum_<dp::ImageFormat>(m, "ImageFormat")
    .value("jpeg", dp::ImageFormat::jpeg)
    .value("jpx", dp::ImageFormat::jpx)
    .value("jbig2", dp::ImageFormat::jbig2)
    .value("ccitt", dp::ImageFormat::ccitt)
    .value("raw", dp::ImageFormat::raw);

  nb::enum_<dp::ColorModel>(m, "ColorModel")
    .value("gray", dp::ColorModel::gray)
    .value("rgb", dp::ColorModel::rgb)
    .value("cmyk", dp::ColorModel::cmyk)
    .value("bilevel", dp::ColorModel::bilevel)
    .value("other", dp::ColorModel::other);

  nb::enum_<dp::DestinationKind>(m, "DestinationKind")
    .value("none", dp::DestinationKind::none)
    .value("xyz", dp::DestinationKind::xyz)
    .value("fit", dp::DestinationKind::fit)
    .value("fit_h", dp::DestinationKind::fit_h)
    .value("fit_v", dp::DestinationKind::fit_v)
    .value("fit_r", dp::DestinationKind::fit_r)
    .value("fit_b", dp::DestinationKind::fit_b)
    .value("fit_bh", dp::DestinationKind::fit_bh)
    .value("fit_bv", dp::DestinationKind::fit_bv)
    .value("unknown", dp::DestinationKind::unknown);

  nb::enum_<dp::EncryptionMethod>(m, "EncryptionMethod")
    .value("none", dp::EncryptionMethod::none)
    .value("rc4", dp::EncryptionMethod::rc4)
    .value("aes", dp::EncryptionMethod::aes)
    .value("aesv3", dp::EncryptionMethod::aesv3)
    .value("unknown", dp::EncryptionMethod::unknown);

  const nb::object missing =
    nb::module_::import_("builtins").attr("classmethod")(nb::cpp_function(&unrecognized_member));
  for(const nb::handle type : {nb::type<dp::PixelFormat>(), nb::type<dp::ImageFormat>(), nb::type<dp::ColorModel>(),
                               nb::type<dp::EncryptionMethod>(), nb::type<dp::ErrorCategory>(),
                               nb::type<dp::LogLevel>(), nb::type<dp::TextVisibility>()})
    {
      nb::setattr(type, "_missing_", missing);
    }

  nb::enum_<dp::EncryptionAlgorithm>(m, "EncryptionAlgorithm") // 4f.1: by the security revision they write
    .value("rc4_40", dp::EncryptionAlgorithm::rc4_40)
    .value("rc4_128", dp::EncryptionAlgorithm::rc4_128)
    .value("aes_128", dp::EncryptionAlgorithm::aes_128)
    .value("aes_256_r5", dp::EncryptionAlgorithm::aes_256_r5)
    .value("aes_256", dp::EncryptionAlgorithm::aes_256);

  // The editor's value sets (Q84, spec §11).
  nb::enum_<dp::PageBox>(m, "PageBox")
    .value("media", dp::PageBox::media)
    .value("crop", dp::PageBox::crop)
    .value("bleed", dp::PageBox::bleed)
    .value("trim", dp::PageBox::trim)
    .value("art", dp::PageBox::art);

  nb::enum_<dp::PageLayout>(m, "PageLayout")
    .value("single_page", dp::PageLayout::single_page)
    .value("one_column", dp::PageLayout::one_column)
    .value("two_column_left", dp::PageLayout::two_column_left)
    .value("two_column_right", dp::PageLayout::two_column_right)
    .value("two_page_left", dp::PageLayout::two_page_left)
    .value("two_page_right", dp::PageLayout::two_page_right);

  nb::enum_<dp::PageMode>(m, "PageMode", "Provisional: may change after the ABI freeze (spec §1.6).")
    .value("use_none", dp::PageMode::use_none)
    .value("use_outlines", dp::PageMode::use_outlines)
    .value("use_thumbs", dp::PageMode::use_thumbs)
    .value("full_screen", dp::PageMode::full_screen)
    .value("use_oc", dp::PageMode::use_oc)
    .value("use_attachments", dp::PageMode::use_attachments);

  nb::enum_<dp::PageLabelStyle>(m, "PageLabelStyle")
    .value("decimal", dp::PageLabelStyle::decimal)
    .value("roman_upper", dp::PageLabelStyle::roman_upper)
    .value("roman_lower", dp::PageLabelStyle::roman_lower)
    .value("alpha_upper", dp::PageLabelStyle::alpha_upper)
    .value("alpha_lower", dp::PageLabelStyle::alpha_lower);

  nb::enum_<dp::ObjectStreams>(m, "ObjectStreams", "Provisional: may change after the ABI freeze (spec §1.6).")
    .value("preserve", dp::ObjectStreams::preserve)
    .value("generate", dp::ObjectStreams::generate)
    .value("disable", dp::ObjectStreams::disable);

  nb::enum_<dp::PageSizeName>(m, "PageSizeName", "Provisional: may change after the ABI freeze (spec §1.6).")
    .value("a3", dp::PageSizeName::a3)
    .value("a4", dp::PageSizeName::a4)
    .value("a5", dp::PageSizeName::a5)
    .value("letter", dp::PageSizeName::letter)
    .value("legal", dp::PageSizeName::legal);

  nb::enum_<dp::Colorspace>(m, "Colorspace", "Provisional: may change after the ABI freeze (spec §1.6).")
    .value("gray", dp::Colorspace::gray)
    .value("rgb", dp::Colorspace::rgb)
    .value("cmyk", dp::Colorspace::cmyk);

  nb::enum_<dp::StandardFont>(m, "StandardFont", "Provisional: may change after the ABI freeze (spec §1.6).")
    .value("helvetica", dp::StandardFont::helvetica)
    .value("helvetica_bold", dp::StandardFont::helvetica_bold)
    .value("helvetica_oblique", dp::StandardFont::helvetica_oblique)
    .value("helvetica_bold_oblique", dp::StandardFont::helvetica_bold_oblique)
    .value("times_roman", dp::StandardFont::times_roman)
    .value("times_bold", dp::StandardFont::times_bold)
    .value("times_italic", dp::StandardFont::times_italic)
    .value("times_bold_italic", dp::StandardFont::times_bold_italic)
    .value("courier", dp::StandardFont::courier)
    .value("courier_bold", dp::StandardFont::courier_bold)
    .value("courier_oblique", dp::StandardFont::courier_oblique)
    .value("courier_bold_oblique", dp::StandardFont::courier_bold_oblique);

  // ---- Error -----------------------------------------------------------------

  error_type = PyErr_NewExceptionWithDoc("docling_pdf._native.Error",
                                         "A docling-pdf error: str(e) is the message.", PyExc_RuntimeError, nullptr);
  if(error_type == nullptr) { throw nb::python_error(); }
  {
    nb::object property = nb::module_::import_("builtins").attr("property");
    nb::handle tp(error_type);
    tp.attr("category") = property(nb::cpp_function([](nb::handle self) { return self.attr("_category"); },
                                                    nb::is_method(), nb::sig("def category(self) -> ErrorCategory")));
    tp.attr("page_number") = property(nb::cpp_function(
      [](nb::handle self) { return nb::cast<std::optional<int>>(self.attr("_page_number")); }, nb::is_method()));
    tp.attr("_page_number") = nb::none(); // class defaults: an error raised from Python reads them
    m.attr("Error") = tp;
  }
  {
    // One subclass per category (scoping b9); the edit categories from 4e.3.
    const std::pair<dp::ErrorCategory, const char*> subclasses[] = {
      {dp::ErrorCategory::password, "PasswordError"},
      {dp::ErrorCategory::damaged, "DamagedError"},
      {dp::ErrorCategory::unsupported, "UnsupportedError"},
      {dp::ErrorCategory::io, "IoError"},
      {dp::ErrorCategory::unknown, "UnknownError"},
      {dp::ErrorCategory::over_limit, "OverLimitError"},
      {dp::ErrorCategory::invalid_edit, "InvalidEditError"},
      {dp::ErrorCategory::stale_handle, "StaleHandleError"},
      {dp::ErrorCategory::write, "WriteError"},
      {dp::ErrorCategory::invalid_argument, "InvalidArgumentError"},
      {dp::ErrorCategory::missing_content, "MissingContentError"},
      {dp::ErrorCategory::closed, "ClosedError"},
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
        nb::handle(t).attr("_category") = nb::cast(category);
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
  m.def("version", [] { return std::string(dp::version()); }, "The library version, e.g. \"0.1.0\".");
  m.def("set_log_level", &dp::set_log_level, nb::arg("level"), "Process-global, startup only (spec §1.7).");
  m.def("set_resources_dir", &dp::set_resources_dir, nb::arg("utf8_path"),
        "Process-global, before the first parser (spec §1.7).");
  m.def("set_log_callback", &set_log_callback, nb::arg("callback").none(),
        nb::sig("def set_log_callback(callback: collections.abc.Callable[[LogLevel, str], None] | None) -> None"),
        "Process-global. Records at or above the log level are queued and delivered on the calling thread\n"
        "when a docling-pdf call that released the GIL returns, and in this call (spec §1.9). None restores stderr.");

  // ---- Rect ------------------------------------------------------------------

  nb::class_<dp::Rect>(m, "Rect",
                       "A box: x0, y0 (left, bottom), x1, y1 (right, top). Each use names its frame: the page frame (a\n"
                       "parsed page: after /Rotate, origin at the page_boundary box's bottom-left corner) or PDF user\n"
                       "space (the editor; spec §7).")
    .def(nb::init<>())
    .def("__init__", [](dp::Rect* r, double x0, double y0, double x1, double y1) { new(r) dp::Rect{x0, y0, x1, y1}; },
         nb::arg("x0"), nb::arg("y0"), nb::arg("x1"), nb::arg("y1"))
    .def_rw("x0", &dp::Rect::x0)
    .def_rw("y0", &dp::Rect::y0)
    .def_rw("x1", &dp::Rect::x1)
    .def_rw("y1", &dp::Rect::y1)
    .def("__repr__", [](const dp::Rect& r) {
      return nb::str("Rect(x0={!r}, y0={!r}, x1={!r}, y1={!r})").format(r.x0, r.y0, r.x1, r.y1);
    });

  // ---- tables ----------------------------------------------------------------

  nb::class_<dp::Table> table(m, "Table");
  table.def("__len__", [](const dp::Table& t) { return t.size(); })
    .def("column", &table_column, nb::arg("field"), nb::sig("def column(self, field: str) -> memoryview"),
         "A scalar column by field name (spec §8).");
  handle_idioms(table);

  // Field order and names as spec §8 and the C++ accessors.
  bind_rows<cell_table, cell_tag>(m, "CellTable", "Cell", "CellIterator")
    .scalar<double>("r_x0").scalar<double>("r_y0").scalar<double>("r_x1").scalar<double>("r_y1")
    .scalar<double>("r_x2").scalar<double>("r_y2").scalar<double>("r_x3").scalar<double>("r_y3")
    .scalar<std::int32_t>("rendering_mode").scalar<std::uint8_t>("left_to_right").text("text")
    .box().scalar<double>("space_width").text("font_name").text("font_key").scalar<std::uint8_t>("widget")
    .scalar<std::uint8_t>("has_clip_bbox").scalar<double>("clip_x0").scalar<double>("clip_y0")
    .scalar<double>("clip_x1").scalar<double>("clip_y1").scalar<std::int32_t>("mcid").text("artifact_type")
    .text("artifact_subtype").scalar<std::int32_t, dp::TextVisibility>("visibility");

  bind_rows<shape_table, shape_tag>(m, "ShapeTable", "Shape", "ShapeIterator")
    .spans("x").spans("y").box().scalar<std::uint8_t>("has_graphics_state").scalar<double>("line_width")
    .scalar<double>("miter_limit").scalar<std::int32_t>("line_cap").scalar<std::int32_t>("line_join")
    .scalar<double>("dash_phase").spans("dash_array").scalar<double>("flatness")
    .scalar<std::int32_t>("rgb_stroking_r").scalar<std::int32_t>("rgb_stroking_g").scalar<std::int32_t>("rgb_stroking_b")
    .scalar<std::int32_t>("rgb_filling_r").scalar<std::int32_t>("rgb_filling_g").scalar<std::int32_t>("rgb_filling_b");

  // The row view is not "Image": that is a rendered image (§9).
  bind_rows<image_table, image_tag>(m, "ImageTable", "ImagePlacement", "ImagePlacementIterator")
    .box().scalar<std::uint8_t>("is_visible").scalar<std::uint8_t>("has_visible_bbox").scalar<double>("visible_x0")
    .scalar<double>("visible_y0").scalar<double>("visible_x1").scalar<double>("visible_y1")
    .scalar<std::int32_t>("image_width").scalar<std::int32_t>("image_height");

  bind_rows<widget_table, widget_tag>(m, "WidgetTable", "Widget", "WidgetIterator")
    .box().text("text").text("description").text("field_name").text("field_type").scalar<std::int32_t>("field_flags")
    .text("appearance_state").scalar<std::int32_t>("annotation");

  bind_rows<link_table, link_tag>(m, "LinkTable", "Link", "LinkIterator").box().text("uri")
    .scalar<std::int32_t>("annotation");

  // One row per dictionary of the page's /Annots (spec §8.13): rect_* the /Rect in PDF user space as stored; the
  // parser's table adds x0 ... y1, the same rect in the page frame, ordered.
  bind_rows<annotation_table, annotation_tag>(m, "AnnotationTable", "Annotation", "AnnotationIterator")
    .scalar<std::int32_t>("index").text("subtype").scalar<double>("rect_x0").scalar<double>("rect_y0")
    .scalar<double>("rect_x1").scalar<double>("rect_y1").box();

  bind_rows<editor_annotation_table, editor_annotation_tag>(m, "PdfEditorAnnotationTable", "PdfEditorAnnotation",
                                                            "PdfEditorAnnotationIterator")
    .scalar<std::int32_t>("index").text("subtype").scalar<double>("rect_x0").scalar<double>("rect_y0")
    .scalar<double>("rect_x1").scalar<double>("rect_y1");

  bind_rows<timing_table, timing_tag>(m, "TimingTable", "Timing", "TimingIterator").text("step").scalar<double>("seconds");

  bind_table<dp::BoxTable, box_tag>(m, "BoxTable").box();

  // The DocumentInfo tables (spec §8.7-§8.12); `kind` holds DestinationKind values.
  bind_rows<outline_table, outline_tag>(m, "OutlineTable", "OutlineItem", "OutlineItemIterator")
    .text("title").scalar<std::int32_t>("level").destination().text("url").scalar<std::uint8_t>("open")
    .scalar<std::int32_t>("object");

  bind_rows<info_table, info_tag>(m, "InfoTable", "InfoEntry", "InfoEntryIterator").text("key").text("value");

  bind_rows<named_destination_table, named_destination_tag>(m, "NamedDestinationTable", "NamedDestination",
                                                            "NamedDestinationIterator")
    .text("name").destination();

  bind_rows<open_destination_table, open_destination_tag>(m, "OpenDestinationTable", "OpenDestination",
                                                          "OpenDestinationIterator")
    .destination();

  bind_rows<attachment_table, attachment_tag>(m, "AttachmentTable", "Attachment", "AttachmentIterator")
    .text("name").text("filename").text("description").text("mime_type").text("creation_date")
    .text("modification_date").scalar<std::int64_t>("file_size");

  bind_rows<script_table, script_tag>(m, "ScriptTable", "Script", "ScriptIterator").text("name").text("script");

  // ---- Image -----------------------------------------------------------------

  nb::class_<dp::Image> image(m, "Image");
  image.def_prop_ro("width", &dp::Image::width)
    .def_prop_ro("height", &dp::Image::height)
    .def_prop_ro("stride", &dp::Image::stride)
    .def_prop_ro("format", [](const dp::Image& i) { return output_enum(i.format()); },
                 nb::sig("def format(self) -> PixelFormat"))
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
      nb::rv_policy::automatic, "Read-only (height, width, 4) RGBA view; it retains the image.")
    .def(
      "to_pil",
      [](nb::handle self) {
        const auto& img = nb::cast<const dp::Image&>(self);
        nb::module_::import_("docling_pdf._pillow").attr("require")("Image.to_pil()");
        return nb::module_::import_("PIL.Image")
          .attr("frombuffer")("RGBA", nb::make_tuple(img.width(), img.height()), self.attr("pixels"), "raw", "RGBA",
                              img.stride(), 1);
      },
      nb::sig("def to_pil(self) -> PIL.Image.Image"),
      "A PIL.Image in mode RGBA over the pixels, no copy; it retains the image.");
  handle_idioms(image);

  // ---- RenderConfig (spec §7): a value; keyword constructor, read-write attributes ----

  nb::class_<dp::RenderConfig> render_config(m, "RenderConfig");
  const dp::RenderConfig render_defaults;
  render_config.def(
    "__init__",
    [](dp::RenderConfig* self, std::optional<double> scale, int canvas_width, int canvas_height,
       std::optional<dp::Rect> crop, dp::PixelFormat format, bool render_text, bool render_shapes, bool render_shadings,
       bool render_non_rect_clip_masks, bool render_soft_masks, double min_stroke_width, bool resolve_fonts,
       bool use_embedded_fonts, double font_similarity_cutoff, bool fit_glyph_bbox_to_target, bool draw_text_bbox,
       bool draw_text_basepoint, bool display_widgets, std::array<int, 3> color_widgets,
       std::int64_t glyph_bbox_cache_capacity) {
      new(self) dp::RenderConfig{scale, canvas_width, canvas_height, crop, format, render_text, render_shapes,
                                 render_shadings, render_non_rect_clip_masks, render_soft_masks, min_stroke_width,
                                 resolve_fonts, use_embedded_fonts, font_similarity_cutoff, fit_glyph_bbox_to_target,
                                 draw_text_bbox, draw_text_basepoint, display_widgets, color_widgets,
                                 glyph_bbox_cache_capacity};
    },
    nb::kw_only(),
    nb::arg("scale") = render_defaults.scale,
    nb::arg("canvas_width") = render_defaults.canvas_width,
    nb::arg("canvas_height") = render_defaults.canvas_height,
    nb::arg("crop") = render_defaults.crop,
    nb::arg("format") = render_defaults.format,
    nb::arg("render_text") = render_defaults.render_text,
    nb::arg("render_shapes") = render_defaults.render_shapes,
    nb::arg("render_shadings") = render_defaults.render_shadings,
    nb::arg("render_non_rect_clip_masks") = render_defaults.render_non_rect_clip_masks,
    nb::arg("render_soft_masks") = render_defaults.render_soft_masks,
    nb::arg("min_stroke_width") = render_defaults.min_stroke_width,
    nb::arg("resolve_fonts") = render_defaults.resolve_fonts,
    nb::arg("use_embedded_fonts") = render_defaults.use_embedded_fonts,
    nb::arg("font_similarity_cutoff") = render_defaults.font_similarity_cutoff,
    nb::arg("fit_glyph_bbox_to_target") = render_defaults.fit_glyph_bbox_to_target,
    nb::arg("draw_text_bbox") = render_defaults.draw_text_bbox,
    nb::arg("draw_text_basepoint") = render_defaults.draw_text_basepoint,
    nb::arg("display_widgets") = render_defaults.display_widgets,
    nb::arg("color_widgets") = render_defaults.color_widgets,
    nb::arg("glyph_bbox_cache_capacity") = render_defaults.glyph_bbox_cache_capacity,
    "A scale or a canvas size (not both; neither: scale 1), an optional crop in the page frame, and the options of\n"
    "spec §7. The values are checked when the config is used.");
  render_config.def_rw("scale", &dp::RenderConfig::scale);
  render_config.def_rw("canvas_width", &dp::RenderConfig::canvas_width);
  render_config.def_rw("canvas_height", &dp::RenderConfig::canvas_height);
  render_config.def_rw("format", &dp::RenderConfig::format);
  render_config.def_rw("render_text", &dp::RenderConfig::render_text);
  render_config.def_rw("render_shapes", &dp::RenderConfig::render_shapes);
  render_config.def_rw("render_shadings", &dp::RenderConfig::render_shadings);
  render_config.def_rw("render_non_rect_clip_masks", &dp::RenderConfig::render_non_rect_clip_masks);
  render_config.def_rw("render_soft_masks", &dp::RenderConfig::render_soft_masks);
  render_config.def_rw("min_stroke_width", &dp::RenderConfig::min_stroke_width);
  render_config.def_rw("resolve_fonts", &dp::RenderConfig::resolve_fonts);
  render_config.def_rw("use_embedded_fonts", &dp::RenderConfig::use_embedded_fonts);
  render_config.def_rw("font_similarity_cutoff", &dp::RenderConfig::font_similarity_cutoff);
  render_config.def_rw("fit_glyph_bbox_to_target", &dp::RenderConfig::fit_glyph_bbox_to_target);
  render_config.def_rw("draw_text_bbox", &dp::RenderConfig::draw_text_bbox);
  render_config.def_rw("draw_text_basepoint", &dp::RenderConfig::draw_text_basepoint);
  render_config.def_rw("display_widgets", &dp::RenderConfig::display_widgets);
  render_config.def_rw("color_widgets", &dp::RenderConfig::color_widgets);
  render_config.def_rw("glyph_bbox_cache_capacity", &dp::RenderConfig::glyph_bbox_cache_capacity);
  // By value: a Rect that referred into the optional would outlive `config.crop = None`.
  render_config.def_prop_rw(
    "crop", [](const dp::RenderConfig& c) { return c.crop; },
    [](dp::RenderConfig& c, std::optional<dp::Rect> crop) { c.crop = crop; }, nb::arg("crop").none());

  // ---- EncodedImage (spec §9) -----------------------------------------------

  nb::class_<dp::EncodedImage> encoded_image(m, "EncodedImage");
  encoded_image
    .def_prop_ro("format", [](const dp::EncodedImage& i) { return output_enum(i.format()); },
                 nb::sig("def format(self) -> ImageFormat"))
    .def_prop_ro("color_model", [](const dp::EncodedImage& i) { return output_enum(i.color_model()); },
                 nb::sig("def color_model(self) -> ColorModel"))
    .def_prop_ro("width", &dp::EncodedImage::width)
    .def_prop_ro("height", &dp::EncodedImage::height)
    .def_prop_ro("bits_per_component", &dp::EncodedImage::bits_per_component)
    .def_prop_ro("box", &dp::EncodedImage::box, "The placement, as the IMAGES row's x0 ... y1.")
    .def_prop_ro(
      "bytes", [](const dp::EncodedImage& e) { return column_view(e.bytes()); }, nb::rv_policy::automatic,
      "Read-only, contiguous memoryview of the bytes; it retains the encoded image.")
    .def_prop_ro("name", &dp::EncodedImage::name, "The resource name the page draws the image under (/Im1; 4f.1).");
  handle_idioms(encoded_image);

  // ---- Page ------------------------------------------------------------------

  nb::class_<dp::Geometry>(m, "Geometry",
                           "The page boxes in the page frame (the crop box reads 0 0 width height on a crop-box\n"
                           "decode; a larger media box can go negative), the page frame's size, the applied /Rotate\n"
                           "and /UserUnit (spec §7).")
    .def_ro("media", &dp::Geometry::media)
    .def_ro("crop", &dp::Geometry::crop)
    .def_ro("bleed", &dp::Geometry::bleed)
    .def_ro("trim", &dp::Geometry::trim)
    .def_ro("art", &dp::Geometry::art)
    .def_ro("width", &dp::Geometry::width)
    .def_ro("height", &dp::Geometry::height)
    .def_ro("rotation", &dp::Geometry::rotation)
    .def_ro("user_unit", &dp::Geometry::user_unit);

  nb::class_<dp::Page> page(m, "Page");
  page.def_prop_ro("number", &dp::Page::number)
    .def_prop_ro("is_renderable", &dp::Page::is_renderable)
    .def_prop_ro("geometry", &dp::Page::geometry,
                 "The page boxes in the page frame, the page frame's size, the applied /Rotate and /UserUnit.")
    .def("cells", [](const dp::Page& p, dp::CellKind kind) { return cell_table(p.cells(kind)); }, nb::arg("kind"))
    .def("shapes", [](const dp::Page& p) { return shape_table(p.shapes()); })
    .def("images", [](const dp::Page& p) { return image_table(p.images()); })
    .def("widgets", [](const dp::Page& p) { return widget_table(p.widgets()); })
    .def("hyperlinks", [](const dp::Page& p) { return link_table(p.hyperlinks()); })
    .def("annotations", [](const dp::Page& p) { return annotation_table(p.annotations()); },
         "Every dictionary of the page's /Annots, by position; rect_* the /Rect in PDF user space as stored, x0 ... y1\n"
         "the same rect in the page frame, ordered; widgets() and hyperlinks() are subsets (`annotation`).")
    .def(
      "timings", [](const dp::Page& p) { return timing_table(p.timings()); },
      "Seconds summed per step (spec §8.6). A parser page also has make_page_decoder and page_total, the worker's\n"
      "whole time on the page (at least the sum of make_page_decoder, decode_page, create_word_cells,\n"
      "create_line_cells and render_page).")
    .def(
      "render",
      [](const dp::Page& p, double scale) {
        dp::Page local = p; // a concurrent close() drops only the wrapper's reference
        release_gil r;
        return local.render(scale);
      },
      nb::arg("scale"))
    .def(
      "render",
      [](const dp::Page& p, const dp::RenderConfig& config) {
        dp::Page local = p;
        const dp::RenderConfig c = config; // another thread may change the Python object once the GIL is released
        release_gil r;
        return local.render(c);
      },
      nb::arg("config"), "The eager image when its canvas size and every option match `config`, else a render.")
    .def(
      "crop",
      [](const dp::Page& p, const dp::Rect& rect, double scale) {
        dp::Page local = p;
        const dp::Rect box = rect; // another thread may change the Python object once the GIL is released
        release_gil r;
        return local.crop(box, scale);
      },
      nb::arg("rect"), nb::arg("scale"),
      "render(RenderConfig(scale=scale, crop=rect)) with the page's eager options, `rect` in the page frame; at a\n"
      "scale other than the eager one the page is rendered once into the page's one slot, which later crops at\n"
      "that scale reuse.")
    .def(
      "release_render_cache",
      [](const dp::Page& p) {
        dp::Page local = p;
        release_gil r;
        local.release_render_cache();
      },
      "Frees crop()'s slot; images already cut stay.")
    .def(
      "decoded_image",
      [](const dp::Page& p, std::size_t index) {
        dp::Page local = p;
        release_gil r;
        return local.decoded_image(index);
      },
      nb::arg("index"),
      "IMAGES row `index` decoded now at its stored resolution, RGBA with straight alpha (its soft mask or /Mask;\n"
      "a stencil in its fill colour); nothing is cached. Needs renderable or keep_image_bytes.")
    .def("encoded_images", &dp::Page::encoded_images,
         "One per IMAGES row, the bytes built on the call; needs keep_image_bytes.")
    .def("encoded_image", &dp::Page::encoded_image, nb::arg("index"), "The encoded image of IMAGES row `index`.")
    .def("intersects", &dp::Page::intersects, nb::arg("box"), nb::arg("mask"), "Whether content hits `box` (page frame).")
    .def("from_user_space", nb::overload_cast<const dp::Rect&>(&dp::Page::from_user_space, nb::const_), nb::arg("rect"),
         "A rect of PDF user space in this page's page frame (the frame it was decoded with), ordered.")
    .def("from_user_space", nb::overload_cast<double, double>(&dp::Page::from_user_space, nb::const_), nb::arg("x"),
         nb::arg("y"), "A point of PDF user space in this page's page frame.")
    .def("to_user_space", nb::overload_cast<const dp::Rect&>(&dp::Page::to_user_space, nb::const_), nb::arg("rect"),
         "A page frame rect back in PDF user space, ordered.")
    .def("to_user_space", nb::overload_cast<double, double>(&dp::Page::to_user_space, nb::const_), nb::arg("x"),
         nb::arg("y"), "A page frame point back in PDF user space.")
    .def(
      "text",
      [](const dp::Page& p, dp::TextMode mode) {
        dp::Page local = p;
        release_gil r; // the first call per mode builds the text
        return local.text(mode);
      },
      nb::arg("mode") = dp::TextMode::plain, "A copy of the page's text.")
    .def(
      "shape_lines",
      [](const dp::Page& p, bool horizontal, bool vertical, double tolerance) {
        dp::Page local = p;
        release_gil r;
        return local.shape_lines({horizontal, vertical, tolerance});
      },
      nb::arg("horizontal") = dp::ShapeLineOptions{}.horizontal, nb::arg("vertical") = dp::ShapeLineOptions{}.vertical,
      nb::arg("tolerance") = dp::ShapeLineOptions{}.tolerance,
      "The visible stroked segments within `tolerance` of horizontal or vertical, as boxes.")
    .def(
      "connected_shape_bounds",
      [](const dp::Page& p, double tolerance) {
        dp::Page local = p;
        release_gil r;
        return local.connected_shape_bounds(tolerance);
      },
      nb::arg("tolerance") = 0.0, "The bounds of each group of visible shapes whose boxes touch within `tolerance`.");
  handle_idioms(page);
  // Private (5b.1, L158): not in the spec or the public stubs; for the tree's tests and scripts.
  m.def(
    "_page_render_export",
    [](const dp::Page& p) {
      dp::Page local = p;
      dpdf_span_t instructions{}, bitmaps{};
      const dpdf_span_t* buffers = nullptr;
      std::int64_t count = 0;
      {
        release_gil r; // the first call builds the export
        dpdf_error_t* err = nullptr;
        dp::detail::check(dpdf_private_page_render_export(private_page_access::of(local), &instructions, &bitmaps,
                                                          &buffers, &count, &err),
                          err);
      }
      const auto text = [](const dpdf_span_t& s) {
        return nb::str(static_cast<const char*>(s.data), static_cast<std::size_t>(s.length));
      };
      nb::list bytes;
      for(std::int64_t i = 0; i < count; ++i)
        {
          bytes.append(nb::bytes(buffers[i].data, static_cast<std::size_t>(buffers[i].length)));
        }
      return nb::make_tuple(text(instructions), text(bitmaps), bytes);
    },
    nb::arg("page"),
    "Unsupported diagnostic (spec §1.6), not part of the API; may change or go in any release. Owner: the\n"
    "docling-pdf maintainers (the render references, scripts/inspect_rendering.py).\n"
    "(instructions JSON, bitmap artifacts JSON, [raw 0, encoded 0, raw 1, ...]) of a renderable page.");

  // ---- DocumentInfo (spec §5.1) ----------------------------------------------

  nb::class_<dp::Encryption>(m, "Encryption")
    .def_ro("encrypted", &dp::Encryption::encrypted)
    .def_ro("revision", &dp::Encryption::revision)
    .def_ro("version", &dp::Encryption::version)
    .def_ro("permissions", &dp::Encryption::permissions, "/P, the raw signed flag word.")
    .def_prop_ro("stream_method", [](const dp::Encryption& e) { return output_enum(e.stream_method); },
                 nb::sig("def stream_method(self) -> EncryptionMethod"))
    .def_prop_ro("string_method", [](const dp::Encryption& e) { return output_enum(e.string_method); },
                 nb::sig("def string_method(self) -> EncryptionMethod"))
    .def_prop_ro("file_method", [](const dp::Encryption& e) { return output_enum(e.file_method); },
                 nb::sig("def file_method(self) -> EncryptionMethod"));

  nb::class_<dp::DocumentInfo> document_info(m, "DocumentInfo");
  document_info.def_prop_ro("language", &dp::DocumentInfo::language, "The catalog's /Lang, or None.")
    .def_prop_ro(
      "xmp",
      [](const dp::DocumentInfo& i) -> std::optional<view<std::uint8_t>> {
        auto xmp = i.xmp();
        if(not xmp) { return std::nullopt; }
        return column_view(std::move(*xmp));
      },
      nb::rv_policy::automatic, "The raw XMP packet as a read-only, contiguous memoryview (B) that retains the info, or None.")
    .def_prop_ro("xmp_text", &dp::DocumentInfo::xmp_text,
                 "The XMP packet as text (4f.1: by its BOM or XML declaration, else UTF-8; invalid bytes U+FFFD), or None.")
    .def_prop_ro("marked", &dp::DocumentInfo::marked)
    .def_prop_ro("pdf_version", &dp::DocumentInfo::pdf_version)
    .def_prop_ro("extension_level", &dp::DocumentInfo::extension_level)
    .def_prop_ro("encryption", &dp::DocumentInfo::encryption)
    .def("page_label", &dp::DocumentInfo::page_label, nb::arg("page"),
         "The label of the 1-based page; InvalidArgumentError outside 1..page count.")
    .def_prop_ro("page_layout", &dp::DocumentInfo::page_layout)
    .def_prop_ro("page_mode", &dp::DocumentInfo::page_mode)
    .def_prop_ro("viewer_preferences", &dp::DocumentInfo::viewer_preferences, "/ViewerPreferences as JSON text, or None.")
    .def_prop_ro("structure_tree", &dp::DocumentInfo::structure_tree,
                 "The structure tree as JSON text (json.loads; the legacy get_structure shape), or None.")
    .def("outline", [](const dp::DocumentInfo& i) { return outline_table(i.outline()); },
         "The outline, depth-first; x, y in the page frame on the target page's crop box, arguments in PDF user space.")
    .def("info", [](const dp::DocumentInfo& i) { return info_table(i.info()); })
    .def("named_destinations", [](const dp::DocumentInfo& i) { return named_destination_table(i.named_destinations()); },
         "The named destinations by name; x, y in the page frame on the crop box, arguments in PDF user space.")
    .def("open_destination", [](const dp::DocumentInfo& i) { return open_destination_table(i.open_destination()); },
         "The open destination (no row or one); x, y in the page frame on the crop box, arguments in PDF user space.")
    .def("attachments", [](const dp::DocumentInfo& i) { return attachment_table(i.attachments()); })
    .def("scripts", [](const dp::DocumentInfo& i) { return script_table(i.scripts()); });
  handle_idioms(document_info);

  // ---- Source ----------------------------------------------------------------

  nb::class_<dp::Source> source(m, "Source");
  source
    .def_static(
      "from_file",
      [](const std::filesystem::path& path, const std::optional<password_arg>& password) {
        const std::string utf8 = utf8_path(path);
        std::optional<dp::Password> local;
        if(password) { local = password_of(*password); }
        release_gil r;
        return dp::Source::from_file(utf8, local);
      },
      nb::arg("utf8_path"), nb::arg("password") = nb::none(),
      "The file is read once, now. password: str (text, prepared now: SASLprep, then Latin-1, then the raw\n"
      "UTF-8, each tried by the parser, page_count and an editor only after a wrong password) or bytes (used as\n"
      "given, 4f.4).")
    .def_static(
      "from_bytes",
      [](nb::bytes data, const std::optional<password_arg>& password) {
        // bytes are immutable, so they may be read without the GIL
        const std::span<const std::byte> bytes(static_cast<const std::byte*>(data.data()), data.size());
        std::optional<dp::Password> local;
        if(password) { local = password_of(*password); }
        release_gil r;
        return dp::Source::from_bytes(bytes, local);
      },
      nb::arg("data"), nb::arg("password") = nb::none(),
      "The bytes are copied once, now. password: as from_file's.")
    .def_prop_ro(
      "bytes", [](const dp::Source& s) { return column_view(s.bytes()); }, nb::rv_policy::automatic,
      "The source's bytes: a read-only, contiguous memoryview (B) that retains the source.");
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

  nb::class_<dp::PageRequest> page_request(m, "PageRequest");
  def_with_decode_options<true, std::uint64_t>(
    page_request, "all",
    [](std::uint64_t doc, const dp::DecodeOptions& options) {
      return dp::PageRequest::all(dp::DocumentId(doc), options);
    },
    nb::arg("doc"), "Every page of the document.");
  def_with_decode_options<true, std::uint64_t, std::vector<std::int32_t>>(
    page_request, "pages",
    [](std::uint64_t doc, std::vector<std::int32_t> pages, const dp::DecodeOptions& options) {
      return dp::PageRequest::pages(dp::DocumentId(doc), std::move(pages), options);
    },
    nb::arg("doc"), nb::arg("pages"), "These pages (1-based), sorted and de-duplicated.");
  def_with_decode_options<true, std::uint64_t, int, std::int64_t>(
    page_request, "range",
    [](std::uint64_t doc, int first, std::int64_t last, const dp::DecodeOptions& options) {
      // a Python last may be sys.maxsize; clipped to the document anyway
      const auto last32 = static_cast<int>(std::clamp<std::int64_t>(last, INT32_MIN, INT32_MAX));
      return dp::PageRequest::range(dp::DocumentId(doc), first, last32, options);
    },
    nb::arg("doc"), nb::arg("first"), nb::arg("last"),
    "Pages first..last inclusive (1-based); a last beyond the document is clipped.");
  page_request.def_prop_ro("document", [](const dp::PageRequest& q) { return std::uint64_t(q.document()); });

  // ---- Parser ----------------------------------------------------------------

  nb::class_<py_parser> parser(m, "Parser");
  parser
    .def(
      "__init__",
      [](py_parser* self, int threads, int max_pending_results, int release_native_memory_every_n_pages) {
        release_gil r; // the first parser loads the font tables
        new(self) py_parser(
          dp::Parser(dp::ParserOptions{threads, max_pending_results, release_native_memory_every_n_pages}));
      },
      nb::arg("threads") = 4, nb::arg("max_pending_results") = 32,
      nb::arg("release_native_memory_every_n_pages") = 0)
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
    .def("document_info", [](py_parser& p, std::uint64_t doc) {
      return p.call([&](dp::Parser& o) { return o.document_info(dp::DocumentId(doc)); });
    }, nb::arg("doc"), "A snapshot of the document's document-level data, built now; it outlives unload and the parser.")
    .def("run", [](py_parser& p, const std::vector<dp::PageRequest>& requests) {
      return new py_run(p.call([&](dp::Parser& o) { return o.run(requests); }), p.m);
    }, nb::arg("requests"), nb::rv_policy::take_ownership,
       "Starts the workers over the requests; one running run per parser, a new run detaches a finished one.");
  move_only_idioms(parser, "Parser");

  // ---- PdfEditor (spec §11, 4e.3) ----------------------------------------------
  // L99 Q22: today's Python PdfEditor names and keyword-only parameters (but the obvious ones, L244 IPY2),
  // 1-based page numbers. The editor is behind a call mutex (as Parser): close() from one thread waits for a
  // call another thread runs without the GIL (scoping §10 risk 6). A view is a handle of its own: a read copies it, then
  // releases the GIL (another editor call may hold the engine's lock for a whole page decode).

  nb::class_<dp::PdfEditorPage> editor_page(m, "PdfEditorPage");
  const auto view_read = [](auto read) {
    return [read](const dp::PdfEditorPage& v) {
      dp::PdfEditorPage local = v; // a concurrent close() drops only the wrapper's reference
      release_gil r;
      return read(local);
    };
  };
  editor_page.def_prop_ro("page_no", view_read([](const dp::PdfEditorPage& v) { return v.page_no(); }),
                          "The 1-based page number; StaleHandleError once the editor's page list changed.")
    .def_prop_ro("mediabox", view_read([](const dp::PdfEditorPage& v) { return v.mediabox(); }))
    .def_prop_ro("cropbox", view_read([](const dp::PdfEditorPage& v) { return v.cropbox(); }))
    .def_prop_ro("bleedbox", view_read([](const dp::PdfEditorPage& v) { return v.bleedbox(); }))
    .def_prop_ro("trimbox", view_read([](const dp::PdfEditorPage& v) { return v.trimbox(); }))
    .def_prop_ro("artbox", view_read([](const dp::PdfEditorPage& v) { return v.artbox(); }))
    .def_prop_ro("rotation", view_read([](const dp::PdfEditorPage& v) { return v.rotation(); }), "/Rotate: 0, 90, 180 or 270.")
    .def_prop_ro("user_unit", view_read([](const dp::PdfEditorPage& v) { return v.user_unit(); }))
    .def_prop_ro("annotations", view_read([](const dp::PdfEditorPage& v) { return v.annotations(); }),
                 "JSON text: one object per annotation; \"index\" is its position in /Annots; a link into the "
                 "document has \"page\" (1-based).")
    .def("annotation_table",
         view_read([](const dp::PdfEditorPage& v) { return editor_annotation_table(v.annotation_table()); }),
         "The page's annotation table, read now: index, subtype, the raw /Rect (PDF user space), as Page.annotations().");
  handle_idioms(editor_page);

  // An image prepared for a page (4f.2, spec §11; today's _pdf_images.Picture): the caller decodes (Pillow).
  nb::class_<dp::Picture>(m, "Picture", "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "__init__",
      [](dp::Picture* self, int width, int height, dp::Colorspace colorspace, nb::bytes data, bool is_jpeg, bool invert,
         std::optional<nb::bytes> alpha, std::optional<std::array<double, 2>> dpi, int rotate) {
        const auto bytes = [](const nb::bytes& b) {
          const auto* p = static_cast<const std::uint8_t*>(b.data());
          return std::vector<std::uint8_t>(p, p + b.size());
        };
        new(self) dp::Picture{width, height, colorspace, bytes(data), is_jpeg, invert,
                              alpha ? bytes(*alpha) : std::vector<std::uint8_t>{}, dpi, rotate};
      },
      nb::kw_only(), nb::arg("width"), nb::arg("height"), nb::arg("colorspace") = dp::Colorspace::rgb, nb::arg("data"),
      nb::arg("is_jpeg") = false, nb::arg("invert") = false, nb::arg("alpha").none() = nb::none(),
      nb::arg("dpi").none() = nb::none(), nb::arg("rotate") = 0,
      "data: a JPEG file (is_jpeg) or width x height x components samples of colorspace (1, 3 or 4\n"
      "components); alpha: width x height opacity samples; dpi: (x, y); rotate: clockwise, to show it upright.");

  using py_editor = guarded<dp::PdfEditor>;
  nb::class_<py_editor> editor(m, "PdfEditor");
  editor
    .def(
      "__init__",
      [](py_editor* self, const dp::Source* source, bool strict, bool read_only, bool preserve_page_labels) {
        const dp::EditorOptions o{strict, read_only, preserve_page_labels};
        std::optional<dp::Source> local;
        if(source != nullptr) { local = *source; }
        release_gil r; // the first editor loads the font tables
        new(self) py_editor(local ? dp::PdfEditor(*local, o) : dp::PdfEditor(o));
      },
      nb::kw_only(), nb::arg("source").none() = nb::none(), nb::arg("strict") = false, nb::arg("read_only") = false,
      nb::arg("preserve_page_labels") = true,
      "Opens `source`, or an empty document. strict: a file that needed repairs is DamagedError; read_only:\n"
      "every edit is InvalidEditError; preserve_page_labels: page edits keep /PageLabels.")
    .def(
      "_reopen",
      [](py_editor& e, const dp::Source& source, bool strict, bool read_only, bool preserve_page_labels) {
        // Python's open() (spec §12, 4f.6): the new document replaces the old under the lock; the old one
        // closes (its views keep their own reference). A refused source leaves the editor as it was.
        const dp::Source local = source; // a concurrent close() drops only the wrapper's reference
        dp::PdfEditor opened = [&] {
          release_gil r;
          return dp::PdfEditor(local, {strict, read_only, preserve_page_labels});
        }();
        e.call([&](dp::PdfEditor& o) { std::swap(o, opened); });
        release_gil r;
        opened.close();
      },
      nb::kw_only(), nb::arg("source"), nb::arg("strict"), nb::arg("read_only"), nb::arg("preserve_page_labels"),
      "Private: Python's PdfEditor.open().")
    .def_prop_ro("is_modified", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.is_modified(); }); },
                 "True once the editor works on its own copy (also after a refused first edit, B43).")
    .def("page_count", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.page_count(); }); });
  def_with_decode_options<false, py_editor&, int>(
    editor, "page",
    [](py_editor& e, int page_no, const dp::DecodeOptions& options) {
      return e.call([&](dp::PdfEditor& o) { return o.page(page_no, options); });
    },
    nb::arg("page_no"), "Page `page_no` decoded now under the editor's lock, as a Parser page; no eager render.");
  editor
    .def("info", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.info(); }); },
         "A DocumentInfo snapshot of the current document. Its destination points are in the page frame on the crop\n"
         "box (L202, Q73); the editor's other rects and points are in PDF user space.")
    .def("source", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.source(); }); },
         "The opened source while unmodified, else the written current state, with the password that opens it\n"
         "(the output user password): it loads as it is.")
    .def(
      "to_bytes",
      [](py_editor& e) { return column_view(e.call([](dp::PdfEditor& o) { return o.to_bytes(); })); },
      nb::rv_policy::automatic,
      "The document as a complete PDF: a read-only, contiguous memoryview (B), bytes only (an encrypted one\n"
      "needs its password, or source()).")
    .def(
      "set_output_options",
      [](py_editor& e, bool compress_streams, dp::ObjectStreams object_streams, bool linearize) {
        e.call([&](dp::PdfEditor& o) { o.set_output_options(compress_streams, object_streams, linearize); });
      },
      nb::kw_only(), nb::arg("compress_streams") = true, nb::arg("object_streams") = dp::ObjectStreams::preserve,
      nb::arg("linearize") = false,
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "get_object",
      [](py_editor& e, int object_id, int depth) {
        return e.call([&](dp::PdfEditor& o) { return o.get_object(object_id, depth); });
      },
      nb::arg("object_id"), nb::kw_only(), nb::arg("depth") = 3,
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "JSON text of object `object_id` (>= 1), `depth` levels (1 ... 32).")
    .def_prop_ro("trailer", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.trailer(); }); },
                 "Provisional: may change after the ABI freeze (spec §1.6).\n"
                 "JSON text of the trailer, 2 levels.")
    .def_prop_ro("root_object", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.root_object(); }); },
                 "Provisional: may change after the ABI freeze (spec §1.6).\n"
                 "JSON text of the catalog, 3 levels.");

  // Page edits (spec §11).
  editor
    .def(
      "remove_page",
      [](py_editor& e, int page_no, bool clean, bool detach_references) {
        e.call([&](dp::PdfEditor& o) { o.remove_page(page_no, clean, detach_references); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("clean") = false, nb::arg("detach_references") = true)
    .def(
      "move_page", [](py_editor& e, int page_no, int to_page_no) { e.call([&](dp::PdfEditor& o) { o.move_page(page_no, to_page_no); }); },
      nb::arg("page_no"), nb::arg("to_page_no"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "rotate_page", [](py_editor& e, int page_no, int angle) { e.call([&](dp::PdfEditor& o) { o.rotate_page(page_no, angle); }); },
      nb::arg("page_no"), nb::arg("angle"))
    .def(
      "set_page_rotation",
      [](py_editor& e, int page_no, int angle) { e.call([&](dp::PdfEditor& o) { o.set_page_rotation(page_no, angle); }); },
      nb::arg("page_no"), nb::arg("angle"))
    .def(
      "set_page_box",
      [](py_editor& e, int page_no, dp::PageBox box, const rect_arg& bounds) {
        e.call([&](dp::PdfEditor& o) { o.set_page_box(page_no, box, rect_of(bounds)); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("box"), nb::arg("bounds"),
      "bounds: left, bottom, right, top.")
    .def(
      "scale_page",
      [](py_editor& e, int page_no, double sx, double sy) { e.call([&](dp::PdfEditor& o) { o.scale_page(page_no, sx, sy); }); },
      nb::arg("page_no"), nb::kw_only(), nb::arg("sx"), nb::arg("sy"))
    .def(
      "scale_page_to",
      [](py_editor& e, int page_no, double width, double height) {
        e.call([&](dp::PdfEditor& o) { o.scale_page_to(page_no, width, height); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("width"), nb::arg("height"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "transform_page",
      [](py_editor& e, int page_no, const std::array<double, 6>& ctm) {
        e.call([&](dp::PdfEditor& o) { o.transform_page(page_no, ctm); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("ctm"))
    .def(
      "transfer_page_rotation_to_content",
      [](py_editor& e, int page_no) { e.call([&](dp::PdfEditor& o) { o.transfer_page_rotation_to_content(page_no); }); },
      nb::arg("page_no"))
    .def(
      "duplicate_page",
      [](py_editor& e, int page_no, std::optional<int> before_page_no) {
        return e.call([&](dp::PdfEditor& o) { return o.duplicate_page(page_no, before_page_no); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("before_page_no").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "A copy before before_page_no (None: after the last page); returns its view.")
    .def(
      "insert_blank_page",
      [](py_editor& e, int before_page_no, double width, double height) {
        return e.call([&](dp::PdfEditor& o) { return o.insert_blank_page(before_page_no, width, height); });
      },
      nb::arg("before_page_no"), nb::kw_only(), nb::arg("width"), nb::arg("height"))
    .def(
      "insert_page",
      [](py_editor& e, const dp::PdfEditorPage& page, int before_page_no) {
        const dp::PdfEditorPage local = page;
        return e.call([&](dp::PdfEditor& o) { return o.insert_page(local, before_page_no); });
      },
      nb::kw_only(), nb::arg("page"), nb::arg("before_page_no") = 1,
      "A copy of a view's page (this or another editor) before before_page_no; returns its view.")
    .def(
      "add_page",
      [](py_editor& e, const dp::PdfEditorPage& page) {
        const dp::PdfEditorPage local = page;
        return e.call([&](dp::PdfEditor& o) { return o.add_page(local); });
      },
      nb::arg("page"))
    .def(
      "draw_text",
      [](py_editor& e, int page_no, const std::string& text, double x, double y, double size, dp::StandardFont font,
         const std::array<double, 3>& color) {
        e.call([&](dp::PdfEditor& o) { o.draw_text(page_no, text, x, y, size, font, color); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("text"), nb::arg("x"), nb::arg("y"), nb::arg("size") = 12.0,
      nb::arg("font") = dp::StandardFont::helvetica, nb::arg("color") = std::array<double, 3>{0, 0, 0},
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Latin text in a standard font, baseline at (x, y); color r, g, b in 0 ... 1.")
    .def(
      "append",
      [](py_editor& e, const dp::Source& source, std::optional<std::vector<int>> page_nos,
         std::optional<int> before_page_no, bool import_outline, std::optional<std::string> outline_item) {
        const dp::Source local = source;
        const dp::AppendOptions options{std::move(page_nos), before_page_no, import_outline, std::move(outline_item)};
        e.call([&](dp::PdfEditor& o) { o.append(local, options); });
      },
      nb::kw_only(), nb::arg("source"), nb::arg("page_nos").none() = nb::none(),
      nb::arg("before_page_no").none() = nb::none(), nb::arg("import_outline") = true,
      nb::arg("outline_item").none() = nb::none(),
      "Copies pages (1-based in the source; None: every page) before before_page_no (None: after the last).")
    .def(
      "overlay_page",
      [](py_editor& e, int page_no, const dp::PdfEditorPage& source_page, bool over, bool fit,
         std::optional<std::array<double, 6>> ctm, bool crop, bool expand) {
        const dp::PdfEditorPage local = source_page;
        const dp::OverlayOptions options{over, fit, ctm, crop, expand};
        e.call([&](dp::PdfEditor& o) { o.overlay_page(page_no, local, options); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("source_page"), nb::arg("over") = true, nb::arg("fit") = false,
      nb::arg("ctm").none() = nb::none(), nb::arg("crop") = false, nb::arg("expand") = false,
      "Draws a view's page on page page_no as vector content; fit or ctm places it.");

  // Document edits, forms, annotations, attachments, scripts (spec §11).
  editor
    .def(
      "add_metadata",
      [](py_editor& e, const std::map<std::string, std::optional<std::string>>& infos) {
        e.call([&](dp::PdfEditor& o) { o.add_metadata(infos); });
      },
      nb::arg("infos"), "/Info entries; None removes one.")
    .def(
      "set_xmp_metadata",
      [](py_editor& e, std::optional<std::variant<nb::bytes, std::string>> packet) {
        if(packet and std::holds_alternative<std::string>(*packet)) // 4f.1: text, written as it declares
          {
            const std::string& text = std::get<std::string>(*packet);
            e.call([&](dp::PdfEditor& o) { o.set_xmp_metadata_text(text); });
            return;
          }
        std::optional<std::span<const std::byte>> bytes; // bytes are immutable: read without the GIL
        if(packet)
          {
            const auto& data = std::get<nb::bytes>(*packet);
            bytes.emplace(static_cast<const std::byte*>(data.data()), data.size());
          }
        e.call([&](dp::PdfEditor& o) { o.set_xmp_metadata(bytes); });
      },
      nb::arg("packet").none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "The XMP packet: bytes as given; a str (4f.1) encoded as its XML declaration says (UTF-8/16/32, Latin-1,\n"
      "ASCII; a leading U+FEFF dropped), else UTF-8; None removes it.")
    .def(
      "set_page_layout",
      [](py_editor& e, std::optional<dp::PageLayout> layout) { e.call([&](dp::PdfEditor& o) { o.set_page_layout(layout); }); },
      nb::arg("layout").none(), "None removes the entry.")
    .def(
      "set_page_mode",
      [](py_editor& e, std::optional<dp::PageMode> mode) { e.call([&](dp::PdfEditor& o) { o.set_page_mode(mode); }); },
      nb::arg("mode").none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "None removes the entry.")
    .def(
      "set_open_destination",
      [](py_editor& e, std::optional<int> page_no) { e.call([&](dp::PdfEditor& o) { o.set_open_destination(page_no); }); },
      nb::arg("page_no").none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "None removes the open action.")
    .def(
      "set_page_label",
      [](py_editor& e, int first_page_no, int last_page_no, std::optional<dp::PageLabelStyle> style,
         std::optional<std::string> prefix, std::optional<int> start) {
        e.call([&](dp::PdfEditor& o) { o.set_page_label(first_page_no, last_page_no, style, prefix, start); });
      },
      nb::arg("first_page_no"), nb::arg("last_page_no"), nb::kw_only(), nb::arg("style").none() = nb::none(),
      nb::arg("prefix").none() = nb::none(), nb::arg("start").none() = nb::none())
    .def(
      "add_named_destination",
      [](py_editor& e, const std::string& title, int page_no) {
        e.call([&](dp::PdfEditor& o) { o.add_named_destination(title, page_no); });
      },
      nb::kw_only(), nb::arg("title"), nb::arg("page_no"))
    .def(
      "remove_outline_item", [](py_editor& e, int item_id) { e.call([&](dp::PdfEditor& o) { o.remove_outline_item(item_id); }); },
      nb::arg("item_id"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "move_outline_item",
      [](py_editor& e, int item_id, std::optional<int> parent, std::optional<int> index) {
        e.call([&](dp::PdfEditor& o) { o.move_outline_item(item_id, parent, index); });
      },
      nb::kw_only(), nb::arg("item_id"), nb::arg("parent").none() = nb::none(), nb::arg("index").none() = nb::none(),
      "Under parent (None: the top level) at the 0-based index among its new siblings (None: last).")
    .def("clear_outline", [](py_editor& e) { e.call([](dp::PdfEditor& o) { o.clear_outline(); }); },
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "update_form_field_values",
      [](py_editor& e, const std::map<std::string, std::variant<bool, std::string>>& fields, bool flatten) {
        std::map<std::string, std::string> values; // a checkbox's bool as "true" / "false"
        for(const auto& [name, value] : fields)
          {
            values[name] = std::holds_alternative<bool>(value) ? (std::get<bool>(value) ? "true" : "false")
                                                               : std::get<std::string>(value);
          }
        return e.call([&](dp::PdfEditor& o) { return o.update_form_field_values(values, flatten); });
      },
      nb::arg("fields"), nb::kw_only(), nb::arg("flatten") = false,
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Returns the number of fields set.")
    .def(
      "set_need_appearances_writer",
      [](py_editor& e, bool state) { e.call([&](dp::PdfEditor& o) { o.set_need_appearances_writer(state); }); },
      nb::kw_only(), nb::arg("state") = true)
    .def("flatten_annotations", [](py_editor& e) { e.call([](dp::PdfEditor& o) { o.flatten_annotations(); }); },
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "remove_form_field", [](py_editor& e, const std::string& name) { e.call([&](dp::PdfEditor& o) { o.remove_form_field(name); }); },
      nb::arg("name"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "add_link",
      [](py_editor& e, int page_no, const rect_arg& rect, int target_page_no) {
        e.call([&](dp::PdfEditor& o) { o.add_link(page_no, rect_of(rect), target_page_no); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("rect"), nb::arg("target_page_no"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "remove_annotations",
      [](py_editor& e, std::optional<std::variant<std::string, std::vector<std::string>>> subtypes) {
        std::vector<std::string> names;
        if(subtypes and std::holds_alternative<std::string>(*subtypes)) { names = {std::get<std::string>(*subtypes)}; }
        else if(subtypes) { names = std::get<std::vector<std::string>>(*subtypes); }
        return e.call([&](dp::PdfEditor& o) { return o.remove_annotations(names); });
      },
      nb::arg("subtypes").none() = nb::none(),
      "From every page; None: all but form widgets. Returns the number removed.")
    .def(
      "add_attachment",
      [](py_editor& e, const std::string& filename, nb::bytes data, std::optional<std::string> description,
         std::optional<std::string> mime_type) {
        const std::span<const std::byte> bytes(static_cast<const std::byte*>(data.data()), data.size());
        e.call([&](dp::PdfEditor& o) { o.add_attachment(filename, bytes, description, mime_type); });
      },
      nb::arg("filename"), nb::arg("data"), nb::kw_only(), nb::arg("description").none() = nb::none(),
      nb::arg("mime_type").none() = nb::none())
    .def(
      "remove_attachment",
      [](py_editor& e, const std::string& name) { return e.call([&](dp::PdfEditor& o) { return o.remove_attachment(name); }); },
      nb::arg("name"),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "False when there was none.")
    .def(
      "get_attachment",
      [](py_editor& e, const std::string& name) {
        const auto data = e.call([&](dp::PdfEditor& o) { return o.get_attachment(name); });
        return nb::bytes(data.data(), data.size());
      },
      nb::arg("name"))
    .def(
      "add_js",
      [](py_editor& e, const std::string& javascript, std::optional<std::string> name) {
        e.call([&](dp::PdfEditor& o) { o.add_js(javascript, name); });
      },
      nb::arg("javascript"), nb::kw_only(), nb::arg("name").none() = nb::none())
    .def("remove_javascript", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.remove_javascript(); }); },
         "Provisional: may change after the ABI freeze (spec §1.6).\n"
         "Returns the number of scripts and scripted actions removed.");

  // Output encryption (4f.1, spec §11): permissions are the DPDF_PERMIT_* bits (the /P bits; b7).
  editor
    .def(
      "encrypt",
      [](py_editor& e, const password_arg& user_password, const std::optional<password_arg>& owner_password,
         dp::EncryptionAlgorithm algorithm, std::uint32_t permissions) {
        const dp::Password user = password_of(user_password);
        std::optional<dp::Password> owner;
        if(owner_password) { owner = password_of(*owner_password); }
        e.call([&](dp::PdfEditor& o) { o.encrypt(user, owner, algorithm, permissions); });
      },
      nb::arg("user_password"), nb::arg("owner_password").none() = nb::none(), nb::kw_only(),
      nb::arg("algorithm") = dp::EncryptionAlgorithm::aes_256, nb::arg("permissions") = std::uint32_t(DPDF_PERMIT_ALL),
      "Everything written from now on is encrypted. A str password is prepared for the algorithm, bytes are\n"
      "written as given; no owner password: the user password. permissions: /P bits (0xF3C: all).")
    .def("remove_encryption", [](py_editor& e) { e.call([](dp::PdfEditor& o) { o.remove_encryption(); }); },
         "The output is written unencrypted again.")
    .def(
      "write_to_path",
      [](py_editor& e, const std::filesystem::path& path) {
        const std::string utf8 = utf8_path(path);
        e.call([&](dp::PdfEditor& o) { o.write_to_path(utf8); });
      },
      nb::arg("path"),
      "to_bytes()'s document written atomically to the file (4f.3): WriteError leaves the target unchanged; an\n"
      "empty path is InvalidArgumentError.");

  // JSON dictionaries (4f.2, L111): a dict, serialized by json.dumps here, written as today's _pdf_syntax.
  editor
    .def(
      "set_viewer_preferences",
      [](py_editor& e, std::optional<nb::dict> preferences) {
        std::optional<std::string> json;
        if(preferences) { json = json_text(*preferences); }
        e.call([&](dp::PdfEditor& o) { o.set_viewer_preferences(json); });
      },
      nb::arg("preferences").none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Replaces /ViewerPreferences; None removes it.")
    .def(
      "add_annotation",
      [](py_editor& e, int page_no, const nb::dict& annotation) {
        const std::string json = json_text(annotation);
        return e.call([&](dp::PdfEditor& o) { return o.add_annotation(page_no, json); });
      },
      nb::arg("page_no"), nb::arg("annotation"),
      "Adds the annotation (\"/Subtype\" and \"/Rect\" required); returns it as JSON text, as a view's annotations.");

  // Typed outline items and form fields (4f.2, L111): today's Python parameters and defaults.
  editor
    .def(
      "add_outline_item",
      [](py_editor& e, const std::string& title, std::optional<int> page_no, std::optional<int> parent,
         std::optional<std::string> url, std::optional<double> left, std::optional<double> top,
         std::optional<double> zoom, std::optional<std::array<double, 3>> color, bool bold, bool italic, bool is_open) {
        const dp::OutlineItem item{title, page_no, std::move(url), left, top, zoom, color, bold, italic, is_open};
        return e.call([&](dp::PdfEditor& o) { return o.add_outline_item(item, parent); });
      },
      nb::kw_only(), nb::arg("title"), nb::arg("page_no").none(), nb::arg("parent").none() = nb::none(),
      nb::arg("url").none() = nb::none(), nb::arg("left").none() = nb::none(), nb::arg("top").none() = nb::none(),
      nb::arg("zoom").none() = nb::none(), nb::arg("color").none() = nb::none(), nb::arg("bold") = false,
      nb::arg("italic") = false, nb::arg("is_open") = true,
      "Returns the new item's id, the last child of parent (None: the top level); color: r, g, b in 0 ... 1.")
    .def(
      "update_outline_item",
      [](py_editor& e, int item_id, nb::handle title, nb::handle page_no, nb::handle url, nb::handle left,
         nb::handle top, nb::handle zoom, nb::handle color, nb::handle bold, nb::handle italic, nb::handle is_open) {
        dp::OutlineChanges c;
        if(given(title)) { c.title = arg_of<std::string>(title, "title"); }
        if(given(page_no)) { c.page_no = maybe<int>(page_no, "page_no"); }
        if(given(url)) { c.url = maybe<std::string>(url, "url"); }
        if(given(left)) { c.left = maybe<double>(left, "left"); }
        if(given(top)) { c.top = maybe<double>(top, "top"); }
        if(given(zoom)) { c.zoom = maybe<double>(zoom, "zoom"); }
        if(given(color)) { c.color = maybe<std::array<double, 3>>(color, "color"); }
        if(given(bold)) { c.bold = arg_of<bool>(bold, "bold"); }
        if(given(italic)) { c.italic = arg_of<bool>(italic, "italic"); }
        if(given(is_open)) { c.is_open = arg_of<bool>(is_open, "is_open"); }
        e.call([&](dp::PdfEditor& o) { o.update_outline_item(item_id, c); });
      },
      nb::kw_only(), nb::arg("item_id"), nb::arg("title").none() = nb::ellipsis(), nb::arg("page_no").none() = nb::ellipsis(),
      nb::arg("url").none() = nb::ellipsis(), nb::arg("left").none() = nb::ellipsis(), nb::arg("top").none() = nb::ellipsis(),
      nb::arg("zoom").none() = nb::ellipsis(), nb::arg("color").none() = nb::ellipsis(), nb::arg("bold").none() = nb::ellipsis(),
      nb::arg("italic").none() = nb::ellipsis(), nb::arg("is_open").none() = nb::ellipsis(),
      nb::sig("def update_outline_item(self, *, item_id: int, title: str = ..., page_no: int | None = ..., "
              "url: str | None = ..., left: float | None = ..., top: float | None = ..., zoom: float | None = ..., "
              "color: collections.abc.Sequence[float] | None = ..., bold: bool = ..., italic: bool = ..., "
              "is_open: bool = ...) -> None"),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Only the arguments given change (... is not given); a page_no or url replaces the target, None for it\n"
      "removes it.")
    .def(
      "add_text_field",
      [](py_editor& e, int page_no, const std::string& name, const rect_arg& rect,
         std::optional<std::string> value, bool multiline, double font_size, bool read_only, bool required,
         std::optional<std::string> tooltip) {
        e.call([&](dp::PdfEditor& o) {
          o.add_text_field(page_no, name, rect_of(rect), value, multiline, font_size, read_only, required, tooltip);
        });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("name"), nb::arg("rect"), nb::arg("value").none() = nb::none(),
      nb::arg("multiline") = false, nb::arg("font_size") = 12.0, nb::arg("read_only") = false,
      nb::arg("required") = false, nb::arg("tooltip").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "rect: left, bottom, right, top.")
    .def(
      "add_checkbox",
      [](py_editor& e, int page_no, const std::string& name, const rect_arg& rect, bool checked,
         bool read_only, bool required, std::optional<std::string> tooltip) {
        e.call([&](dp::PdfEditor& o) { o.add_checkbox(page_no, name, rect_of(rect), checked, read_only, required, tooltip); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("name"), nb::arg("rect"), nb::arg("checked") = false,
      nb::arg("read_only") = false, nb::arg("required") = false, nb::arg("tooltip").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "add_choice_field",
      [](py_editor& e, int page_no, const std::string& name, const rect_arg& rect,
         const std::vector<std::string>& options, std::optional<std::string> value, bool editable, double font_size,
         bool read_only, bool required, std::optional<std::string> tooltip) {
        e.call([&](dp::PdfEditor& o) {
          o.add_choice_field(page_no, name, rect_of(rect), options, value, editable, font_size, read_only, required,
                             tooltip);
        });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("name"), nb::arg("rect"), nb::arg("options"),
      nb::arg("value").none() = nb::none(), nb::arg("editable") = false, nb::arg("font_size") = 12.0,
      nb::arg("read_only") = false, nb::arg("required") = false, nb::arg("tooltip").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "add_radio_group",
      [](py_editor& e, int page_no, const std::string& name, const nb::mapping& buttons,
         std::optional<std::string> selected, bool read_only, bool required, std::optional<std::string> tooltip) {
        // PyMapping_Check passes a list or a str too: refuse them as a wrong type, as a dict parameter did.
        if(not nb::hasattr(buttons, "items")) { throw nb::type_error("buttons: a mapping of state to rect"); }
        std::vector<std::pair<std::string, dp::Rect>> b; // a dict keeps its order: the buttons in order
        for(nb::handle item : buttons.items())
          {
            const nb::object state = item[0], rect = item[1];
            b.emplace_back(arg_of<std::string>(state, "state"), rect_of(arg_of<rect_arg>(rect, "rect")));
          }
        e.call([&](dp::PdfEditor& o) { o.add_radio_group(page_no, name, b, selected, read_only, required, tooltip); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("name"), nb::arg("buttons"), nb::arg("selected").none() = nb::none(),
      nb::arg("read_only") = false, nb::arg("required") = false, nb::arg("tooltip").none() = nb::none(),
      nb::sig("def add_radio_group(self, page_no: int, *, name: str, "
              "buttons: collections.abc.Mapping[str, Rect | collections.abc.Sequence[float]], "
              "selected: str | None = None, read_only: bool = False, required: bool = False, "
              "tooltip: str | None = None) -> None"),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "buttons: each state's rect, in order.")
    .def(
      "add_signature_field",
      [](py_editor& e, int page_no, const std::string& name, const rect_arg& rect, bool required,
         std::optional<std::string> tooltip) {
        e.call([&](dp::PdfEditor& o) { o.add_signature_field(page_no, name, rect_of(rect), required, tooltip); });
      },
      nb::arg("page_no"), nb::kw_only(), nb::arg("name"), nb::arg("rect"), nb::arg("required") = false,
      nb::arg("tooltip").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "update_form_field",
      [](py_editor& e, const std::string& name, nb::handle new_name, nb::handle rect, nb::handle read_only,
         nb::handle required, nb::handle tooltip, nb::handle options) {
        dp::FieldChanges c;
        if(given(new_name)) { c.new_name = arg_of<std::string>(new_name, "new_name"); }
        if(given(rect)) { c.rect = rect_of(arg_of<rect_arg>(rect, "rect")); }
        if(given(read_only)) { c.read_only = arg_of<bool>(read_only, "read_only"); }
        if(given(required)) { c.required = arg_of<bool>(required, "required"); }
        if(given(tooltip)) { c.tooltip = maybe<std::string>(tooltip, "tooltip"); }
        if(given(options)) { c.options = arg_of<std::vector<std::string>>(options, "options"); }
        e.call([&](dp::PdfEditor& o) { o.update_form_field(name, c); });
      },
      nb::kw_only(), nb::arg("name"), nb::arg("new_name").none() = nb::ellipsis(), nb::arg("rect").none() = nb::ellipsis(),
      nb::arg("read_only").none() = nb::ellipsis(), nb::arg("required").none() = nb::ellipsis(),
      nb::arg("tooltip").none() = nb::ellipsis(), nb::arg("options").none() = nb::ellipsis(),
      nb::sig("def update_form_field(self, *, name: str, new_name: str = ..., "
              "rect: Rect | collections.abc.Sequence[float] = ..., read_only: bool = ..., required: bool = ..., "
              "tooltip: str | None = ..., options: collections.abc.Sequence[str] = ...) -> None"),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Only the arguments given change (... is not given); tooltip=None removes the tooltip.");

  // Contents pages and images (4f.2): views of the new pages. page_size: a PageSizeName or (width, height) in
  // points.
  editor
    .def(
      "add_table_of_contents",
      [](py_editor& e, int before_page_no, const std::string& title, dp::StandardFont font, double size,
         std::optional<int> max_depth, std::optional<dp::PageSize> page_size) {
        return e.call([&](dp::PdfEditor& o) {
          return o.add_table_of_contents(before_page_no, title, font, size, max_depth, page_size);
        });
      },
      nb::arg("before_page_no") = 1, nb::kw_only(), nb::arg("title") = "Contents",
      nb::arg("font") = dp::StandardFont::helvetica,
      nb::arg("size") = 11.0, nb::arg("max_depth").none() = nb::none(), nb::arg("page_size").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "Linked contents pages made from the outline; none without one.")
    .def(
      "add_images",
      [](py_editor& e, const std::vector<dp::Picture>& pictures, std::optional<int> before_page_no,
         std::optional<dp::PageSize> page_size, double margin, std::optional<double> dpi) {
        return e.call([&](dp::PdfEditor& o) { return o.add_images(pictures, before_page_no, page_size, margin, dpi); });
      },
      nb::kw_only(), nb::arg("pictures"), nb::arg("before_page_no").none() = nb::none(),
      nb::arg("page_size").none() = nb::none(), nb::arg("margin") = 0.0, nb::arg("dpi").none() = nb::none(),
      "Provisional: may change after the ABI freeze (spec §1.6).\n"
      "One page per picture, in one edit (a refused picture adds none), before before_page_no (None: after the last).");

  // Editor reads and page views (spec §11).
  editor
    .def("get_fields", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.get_fields(); }); },
         "JSON text: the form fields by fully qualified name, \"pages\" 1-based.")
    .def("has_form", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.has_form(); }); })
    .def("has_xfa", [](py_editor& e) { return e.call([](dp::PdfEditor& o) { return o.has_xfa(); }); })
    .def(
      "has_form_on_page",
      [](py_editor& e, int page_no) { return e.call([&](dp::PdfEditor& o) { return o.has_form_on_page(page_no); }); },
      nb::arg("page_no"),
      "Provisional: may change after the ABI freeze (spec §1.6).")
    .def(
      "get_page", [](py_editor& e, int page_no) { return e.call([&](dp::PdfEditor& o) { return o.get_page(page_no); }); },
      nb::arg("page_no"), "A view of page page_no as it is now.")
    .def(
      "get_page_no",
      [](py_editor& e, const dp::PdfEditorPage& page) {
        const dp::PdfEditorPage local = page;
        return e.call([&](dp::PdfEditor& o) { return o.get_page_no(local); });
      },
      nb::kw_only(), nb::arg("page"), "The page number of a view of this editor.")
    .def(
      "get_pages_showing_field",
      [](py_editor& e, const std::string& name) {
        return e.call([&](dp::PdfEditor& o) { return o.get_pages_showing_field(name); });
      },
      nb::kw_only(), nb::arg("name"));
  move_only_idioms(editor, "PdfEditor");
}
