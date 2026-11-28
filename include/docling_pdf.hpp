// SPDX-License-Identifier: MIT

// docling-pdf C++ SDK (plan §3, §9.2): header-only, written only against the C
// ABI in docling_pdf.h. No STL type and no exception crosses the library
// boundary: every non-OK status becomes a docling_pdf::Error on this side.
// Status: UNFROZEN (DPDF_ABI_VERSION 0); docs/api/spec.md is normative.

#ifndef DOCLING_PDF_HPP
#define DOCLING_PDF_HPP

#include "docling_pdf.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace docling_pdf
{
  // ---- errors --------------------------------------------------------------

  enum class ErrorCategory : std::int32_t
  {
    password = DPDF_ERR_PASSWORD,
    damaged = DPDF_ERR_DAMAGED,
    unsupported = DPDF_ERR_UNSUPPORTED,
    io = DPDF_ERR_IO,
    unknown = DPDF_ERR_UNKNOWN,
    invalid_edit = DPDF_ERR_INVALID_EDIT,
    stale_handle = DPDF_ERR_STALE_HANDLE,
    write = DPDF_ERR_WRITE,
    invalid_argument = DPDF_ERR_INVALID_ARGUMENT,
    missing_content = DPDF_ERR_MISSING_CONTENT,
    closed = DPDF_ERR_CLOSED,
    cancelled = DPDF_ERR_CANCELLED,
    fatal = DPDF_ERR_FATAL,
    internal = DPDF_ERR_INTERNAL,
  };

  // One type in 3b; per-category types are settled with Python's classes in 4a.
  class Error : public std::exception
  {
  public:
    Error(ErrorCategory category, std::string message, std::optional<int> page_number = std::nullopt):
      category_(category), message_(std::move(message)), page_number_(page_number) {}

    ErrorCategory category() const noexcept { return category_; }
    const char* what() const noexcept override { return message_.c_str(); }
    std::optional<int> page_number() const noexcept { return page_number_; }

  private:
    ErrorCategory category_;
    std::string message_;
    std::optional<int> page_number_;
  };

  namespace detail
  {
    // Converts and releases a C error; `status` decides when the error is NULL.
    inline Error take_error(dpdf_status status, dpdf_error_t* err)
    {
      if(err == nullptr) { return Error(static_cast<ErrorCategory>(status), "docling-pdf error " + std::to_string(status)); }
      std::unique_ptr<dpdf_error_t, void (*)(dpdf_error_t*)> owned(err, &dpdf_error_release);
      bool has_page = false;
      std::int32_t page = 0;
      dpdf_error_page_number(err, &has_page, &page);
      return Error(static_cast<ErrorCategory>(dpdf_error_category(err)), dpdf_error_message(err),
                   has_page ? std::optional<int>(page) : std::nullopt);
    }

    // `err` by reference: read in the body, after the native call that fills it (argument order is unspecified).
    inline void check(dpdf_status status, dpdf_error_t* const& err = nullptr)
    {
      if(status != DPDF_OK) { throw take_error(status, err); }
      dpdf_error_release(err);
    }

    // Plan §3 rule 4: reject an incompatible library before the first call that uses it.
    inline void require_abi()
    {
      static const bool compatible = dpdf_abi_version() == DPDF_ABI_VERSION;
      if(not compatible)
        {
          throw Error(ErrorCategory::internal, "libdocling_pdf ABI " + std::to_string(dpdf_abi_version()) +
                                                 ", this header needs " + std::to_string(DPDF_ABI_VERSION));
        }
    }

    // A reference-counted C handle. Copy = retain, destructor = release.
    // close() drops this wrapper's reference; later use throws Error(closed).
    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    class handle
    {
    public:
      handle() = default;
      explicit handle(T* adopted) noexcept: ptr_(adopted) {}
      handle(const handle& other) noexcept: ptr_(other.ptr_) { Retain(ptr_); }
      handle(handle&& other) noexcept: ptr_(std::exchange(other.ptr_, nullptr)) {}
      handle& operator=(handle other) noexcept
      {
        std::swap(ptr_, other.ptr_);
        return *this;
      }
      ~handle() { Release(ptr_); }

      void close() noexcept { Release(std::exchange(ptr_, nullptr)); }
      bool is_closed() const noexcept { return ptr_ == nullptr; }

    protected:
      T* get() const
      {
        if(ptr_ == nullptr) { throw Error(ErrorCategory::closed, "the object is closed"); }
        return ptr_;
      }

      // A retained reference for a view, released when the last copy of the view goes.
      std::shared_ptr<const void> share() const
      {
        T* p = get();
        Retain(p);
        return std::shared_ptr<const void>(p, [](const void* q) { Release(static_cast<T*>(const_cast<void*>(q))); });
      }

    private:
      T* ptr_ = nullptr;
    };

    template<typename T> struct column_traits;
    template<> struct column_traits<double>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_F64;
      static double read(const void* at) { return *static_cast<const double*>(at); }
    };
    template<> struct column_traits<std::int32_t>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_I32;
      static std::int32_t read(const void* at) { return *static_cast<const std::int32_t*>(at); }
    };
    template<> struct column_traits<std::uint8_t>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_U8;
      static std::uint8_t read(const void* at) { return *static_cast<const std::uint8_t*>(at); }
    };
    template<> struct column_traits<std::string_view>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_SPAN_UTF8;
      static std::string_view read(const void* at)
      {
        const auto& s = *static_cast<const dpdf_span_t*>(at);
        return {static_cast<const char*>(s.data), static_cast<std::size_t>(s.length)};
      }
    };
    template<> struct column_traits<std::span<const double>>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_SPAN_F64;
      static std::span<const double> read(const void* at)
      {
        const auto& s = *static_cast<const dpdf_span_t*>(at);
        return {static_cast<const double*>(s.data), static_cast<std::size_t>(s.length)};
      }
    };
  }

  using SourceHandle = detail::handle<dpdf_source_t, dpdf_source_retain, dpdf_source_release>;
  using ParserHandle = detail::handle<dpdf_parser_t, dpdf_parser_retain, dpdf_parser_release>;
  using RunHandle = detail::handle<dpdf_run_t, dpdf_run_retain, dpdf_run_release>;
  using PageHandle = detail::handle<dpdf_page_t, dpdf_page_retain, dpdf_page_release>;
  using TableHandle = detail::handle<dpdf_table_t, dpdf_table_retain, dpdf_table_release>;
  using ImageHandle = detail::handle<dpdf_image_t, dpdf_image_retain, dpdf_image_release>;

  // ---- library -------------------------------------------------------------

  enum class LogLevel : std::int32_t
  {
    info = DPDF_LOG_INFO,
    warning = DPDF_LOG_WARNING,
    error = DPDF_LOG_ERROR,
    fatal = DPDF_LOG_FATAL,
  };

  inline std::uint32_t abi_version() noexcept { return dpdf_abi_version(); }

  // Process-global, startup only (spec §1.7).
  inline void set_log_level(LogLevel level)
  {
    detail::require_abi();
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_set_log_level(static_cast<std::int32_t>(level), &err), err);
  }

  inline void set_resources_dir(const std::string& utf8_path)
  {
    detail::require_abi();
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_set_resources_dir(utf8_path.c_str(), &err), err);
  }

  // ---- columns -------------------------------------------------------------

  // An owning view of one column: it retains its owner (a table or an image), so it
  // stays valid after every other wrapper is gone. Row i is at data + i * stride.
  template<typename T>
  class Column
  {
    using traits = detail::column_traits<T>;

  public:
    using value_type = T;

    class iterator
    {
    public:
      using iterator_concept = std::random_access_iterator_tag;
      using iterator_category = std::input_iterator_tag; // operator* returns by value
      using value_type = T;
      using difference_type = std::ptrdiff_t;

      iterator() = default;
      iterator(const Column* column, std::int64_t i): column_(column), i_(i) {}

      T operator*() const { return (*column_)[i_]; }
      T operator[](difference_type n) const { return (*column_)[i_ + n]; }
      iterator& operator++() { ++i_; return *this; }
      iterator operator++(int) { auto old = *this; ++i_; return old; }
      iterator& operator--() { --i_; return *this; }
      iterator operator--(int) { auto old = *this; --i_; return old; }
      iterator& operator+=(difference_type n) { i_ += n; return *this; }
      iterator& operator-=(difference_type n) { i_ -= n; return *this; }
      friend iterator operator+(iterator it, difference_type n) { return it += n; }
      friend iterator operator+(difference_type n, iterator it) { return it += n; }
      friend iterator operator-(iterator it, difference_type n) { return it -= n; }
      friend difference_type operator-(const iterator& a, const iterator& b) { return a.i_ - b.i_; }
      friend bool operator==(const iterator& a, const iterator& b) { return a.i_ == b.i_; }
      friend auto operator<=>(const iterator& a, const iterator& b) { return a.i_ <=> b.i_; }

    private:
      const Column* column_ = nullptr;
      std::int64_t i_ = 0;
    };

    Column() = default;
    Column(std::shared_ptr<const void> owner, const dpdf_column_t& descriptor):
      owner_(std::move(owner)), d_(descriptor)
    {
      if(d_.dtype != traits::dtype) { throw Error(ErrorCategory::invalid_argument, "column dtype does not match"); }
    }

    std::size_t size() const noexcept { return static_cast<std::size_t>(d_.length); }
    bool empty() const noexcept { return d_.length == 0; }
    std::int64_t stride() const noexcept { return d_.stride; }

    // A string_view or span row borrows from this column, so none from a temporary column.
    static constexpr bool borrows_rows = not std::is_arithmetic_v<T>;

    // Unchecked, as for std::vector.
    T operator[](std::int64_t i) const& { return traits::read(static_cast<const char*>(d_.data) + i * d_.stride); }
    T operator[](std::int64_t i) const&& requires borrows_rows = delete;
    T at(std::int64_t i) const&& requires borrows_rows = delete;
    T at(std::int64_t i) const&
    {
      if(i < 0 or i >= d_.length) { throw Error(ErrorCategory::invalid_argument, "row out of range"); }
      return (*this)[i];
    }

    iterator begin() const& { return iterator(this, 0); }
    iterator end() const& { return iterator(this, d_.length); }
    iterator begin() const&& = delete; // the iterator points at this column
    iterator end() const&& = delete;

    // Plan §4: a std::span only where the descriptor is contiguous.
    bool is_contiguous() const noexcept
      requires std::is_arithmetic_v<T>
    {
      return d_.stride == static_cast<std::int64_t>(sizeof(T));
    }
    std::span<const T> as_span() const&& = delete; // borrowed: keep the column
    std::span<const T> as_span() const&
      requires std::is_arithmetic_v<T>
    {
      if(not is_contiguous()) { throw Error(ErrorCategory::invalid_argument, "the column is strided, not contiguous"); }
      return {static_cast<const T*>(d_.data), size()};
    }

    // Row 0 of a scalar column, for strided array views (rows are stride() bytes apart);
    // NULL when empty. Borrowed: keep the column.
    const std::byte* data() const&& = delete;
    const std::byte* data() const&
      requires std::is_arithmetic_v<T>
    {
      return static_cast<const std::byte*>(d_.data);
    }

  private:
    std::shared_ptr<const void> owner_;
    dpdf_column_t d_{nullptr, 0, static_cast<std::int64_t>(sizeof(T)), traits::dtype, 0};
  };

  using TextColumn = Column<std::string_view>;
  template<typename T> using SpanColumn = Column<std::span<const T>>;

  // ---- tables --------------------------------------------------------------

  class Table : public TableHandle
  {
  public:
    using TableHandle::TableHandle;

    std::size_t size() const
    {
      std::int64_t rows = 0;
      detail::check(dpdf_table_row_count(get(), &rows));
      return static_cast<std::size_t>(rows);
    }

    // Fields are named by string (spec §8); the column's dtype must match T.
    template<typename T>
    Column<T> column(const std::string& field) const
    {
      dpdf_column_t d{};
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_table_column(get(), field.c_str(), &d, &err), err);
      return Column<T>(share(), d);
    }
  };

  class CellTable : public Table
  {
  public:
    using Table::Table;

    Column<double> r_x0() const { return column<double>("r_x0"); }
    Column<double> r_y0() const { return column<double>("r_y0"); }
    Column<double> r_x1() const { return column<double>("r_x1"); }
    Column<double> r_y1() const { return column<double>("r_y1"); }
    Column<double> r_x2() const { return column<double>("r_x2"); }
    Column<double> r_y2() const { return column<double>("r_y2"); }
    Column<double> r_x3() const { return column<double>("r_x3"); }
    Column<double> r_y3() const { return column<double>("r_y3"); }
    Column<std::int32_t> rendering_mode() const { return column<std::int32_t>("rendering_mode"); }
    Column<std::uint8_t> left_to_right() const { return column<std::uint8_t>("left_to_right"); }
    TextColumn text() const { return column<std::string_view>("text"); }
  };

  class ShapeTable : public Table
  {
  public:
    using Table::Table;

    SpanColumn<double> x() const { return column<std::span<const double>>("x"); }
    SpanColumn<double> y() const { return column<std::span<const double>>("y"); }
  };

  // ---- image ---------------------------------------------------------------

  enum class PixelFormat : std::int32_t
  {
    rgba8 = DPDF_PIXEL_RGBA8,
  };

  class Image : public ImageHandle
  {
  public:
    using ImageHandle::ImageHandle;

    int width() const { return info().width; }
    int height() const { return info().height; }
    std::int64_t stride() const { return info().stride; }
    PixelFormat format() const { return static_cast<PixelFormat>(info().format); }

    // An owning, contiguous view of every byte (stride * height); as_span() gives a std::span.
    Column<std::uint8_t> pixels() const
    {
      const std::uint8_t* data = nullptr;
      std::size_t size = 0;
      detail::check(dpdf_image_pixels(get(), &data, &size));
      return Column<std::uint8_t>(share(), {data, static_cast<std::int64_t>(size), 1, DPDF_DTYPE_U8, 0});
    }

  private:
    struct layout
    {
      std::int32_t width = 0, height = 0, format = 0;
      std::int64_t stride = 0;
    };
    layout info() const
    {
      layout l;
      detail::check(dpdf_image_info(get(), &l.width, &l.height, &l.stride, &l.format));
      return l;
    }
  };

  // ---- page ----------------------------------------------------------------

  enum class CellKind : std::int32_t
  {
    char_cells = DPDF_TABLE_CHAR_CELLS,
    word_cells = DPDF_TABLE_WORD_CELLS,
    line_cells = DPDF_TABLE_LINE_CELLS,
  };

  enum class ContentMask : std::uint32_t
  {
    chars = DPDF_CONTENT_CHARS,
    shapes = DPDF_CONTENT_SHAPES,
    bitmaps = DPDF_CONTENT_BITMAPS,
  };
  constexpr ContentMask operator|(ContentMask a, ContentMask b)
  {
    return static_cast<ContentMask>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
  }

  // A box in the cell frame (spec §7).
  struct Rect
  {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  };

  class Page : public PageHandle
  {
  public:
    using PageHandle::PageHandle;

    int number() const
    {
      std::int32_t n = 0;
      detail::check(dpdf_page_number(get(), &n));
      return n;
    }

    bool is_renderable() const
    {
      bool renderable = false;
      detail::check(dpdf_page_is_renderable(get(), &renderable));
      return renderable;
    }

    CellTable cells(CellKind kind) const { return CellTable(table(static_cast<std::int32_t>(kind))); }
    ShapeTable shapes() const { return ShapeTable(table(DPDF_TABLE_SHAPES)); }

    Image render(double scale) const
    {
      dpdf_image_t* image = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_page_render(get(), scale, &image, &err), err);
      return Image(image);
    }

    bool intersects(const Rect& box, ContentMask mask) const
    {
      bool hit = false;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_page_intersects(get(), box.x0, box.y0, box.x1, box.y1,
                                         static_cast<std::uint32_t>(mask), &hit, &err), err);
      return hit;
    }

  private:
    dpdf_table_t* table(std::int32_t kind) const
    {
      dpdf_table_t* t = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_page_table(get(), kind, &t, &err), err);
      return t;
    }
  };

  // ---- source --------------------------------------------------------------

  class Source : public SourceHandle
  {
  public:
    using SourceHandle::SourceHandle;

    // The file is read once, now.
    static Source from_file(const std::string& utf8_path, const std::optional<std::string>& password = std::nullopt)
    {
      detail::require_abi();
      dpdf_source_t* s = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_source_from_file(utf8_path.c_str(), password ? password->c_str() : nullptr, &s, &err), err);
      return Source(s);
    }

    // The bytes are copied once, now.
    static Source from_bytes(std::span<const std::byte> bytes, const std::optional<std::string>& password = std::nullopt)
    {
      detail::require_abi();
      dpdf_source_t* s = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_source_from_bytes(bytes.data(), bytes.size(), password ? password->c_str() : nullptr, &s, &err),
                    err);
      return Source(s);
    }

  private:
    friend class Parser;
    dpdf_source_t* c_handle() const { return get(); }
  };

  // ---- run -----------------------------------------------------------------

  enum class DocumentId : std::uint64_t
  {
  };

  // One result of a run: a page, or the error of one page (the run continues).
  class PageResult
  {
  public:
    PageResult(DocumentId document, int page_number, Page page):
      document_(document), page_number_(page_number), page_(std::move(page)) {}
    PageResult(DocumentId document, int page_number, Error error):
      document_(document), page_number_(page_number), error_(std::move(error)) {}

    explicit operator bool() const noexcept { return not error_; }
    DocumentId document() const noexcept { return document_; }
    int page_number() const noexcept { return page_number_; } // 1-based
    // Throws the page's error for a failed page.
    const Page& page() const
    {
      if(error_) { throw *error_; }
      return page_;
    }
    const std::optional<Error>& error() const noexcept { return error_; }

  private:
    DocumentId document_;
    int page_number_;
    Page page_;
    std::optional<Error> error_;
  };

  // Move-only (plan §9.3). Retains its parser. Iterate once: for (PageResult r : run) …
  class Run : public RunHandle
  {
  public:
    using RunHandle::RunHandle;
    Run() = default; // closed
    Run(Run&&) noexcept = default;
    Run& operator=(Run&&) noexcept = default;
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    std::int64_t total() const
    {
      std::int64_t n = 0;
      detail::check(dpdf_run_total(get(), &n));
      return n;
    }

    // Blocks for the next result; nullopt once the run is done. A fatal run throws Error(fatal).
    std::optional<PageResult> next()
    {
      std::int32_t state = 0, page_number = 0;
      std::uint64_t doc = 0;
      dpdf_page_t* page = nullptr;
      dpdf_error_t* err = nullptr;
      // not detail::check: a page error comes with status OK and *err set
      const dpdf_status status = dpdf_run_next(get(), &state, &doc, &page_number, &page, &err);
      if(status != DPDF_OK) { throw detail::take_error(status, err); }
      switch(state)
        {
        case DPDF_RUN_PAGE: return PageResult(DocumentId(doc), page_number, Page(page));
        case DPDF_RUN_PAGE_ERROR:
          return PageResult(DocumentId(doc), page_number, detail::take_error(DPDF_ERR_UNKNOWN, err));
        case DPDF_RUN_DONE: return std::nullopt;
        default: throw Error(ErrorCategory::internal, "unknown run state " + std::to_string(state));
        }
    }

    class iterator
    {
    public:
      using iterator_category = std::input_iterator_tag;
      using value_type = PageResult;
      using difference_type = std::ptrdiff_t;

      iterator() = default;
      explicit iterator(Run* run): run_(run) { ++*this; }

      const PageResult& operator*() const { return *current_; }
      const PageResult* operator->() const { return &*current_; }
      iterator& operator++()
      {
        current_ = run_->next();
        if(not current_) { run_ = nullptr; }
        return *this;
      }
      void operator++(int) { ++*this; }
      friend bool operator==(const iterator& a, const iterator& b) { return a.run_ == b.run_; }

    private:
      Run* run_ = nullptr;
      std::optional<PageResult> current_;
    };

    iterator begin() & { return iterator(this); }
    iterator begin() && = delete; // the iterator points at this run
    iterator end() { return iterator(); }
  };

  // ---- parser --------------------------------------------------------------

  struct ParserOptions
  {
    int threads = 4;                // ≥ 1
    int max_pending_results = 32;   // ≥ 1
    bool renderable = false;        // keep what Page::render needs
  };

  // Move-only (plan §9.3). Destroying the last reference stops and joins the workers.
  class Parser : public ParserHandle
  {
  public:
    explicit Parser(const ParserOptions& options = {}): ParserHandle(create(options)) {}
    Parser(Parser&&) noexcept = default;
    Parser& operator=(Parser&&) noexcept = default;
    Parser(const Parser&) = delete;
    Parser& operator=(const Parser&) = delete;

    DocumentId load(const Source& source)
    {
      std::uint64_t doc = 0;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_parser_load(get(), source.c_handle(), &doc, &err), err);
      return DocumentId(doc);
    }

    int page_count(DocumentId doc) const
    {
      std::int32_t n = 0;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_parser_page_count(get(), static_cast<std::uint64_t>(doc), &n, &err), err);
      return n;
    }

    // Every page of every loaded document; one run per parser in 3b.
    Run run()
    {
      dpdf_run_t* r = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_run_create(get(), &r, &err), err);
      return Run(r);
    }

  private:
    static dpdf_parser_t* create(const ParserOptions& o)
    {
      detail::require_abi();
      dpdf_parser_t* p = nullptr;
      dpdf_error_t* err = nullptr;
      detail::check(dpdf_parser_create(o.threads, o.max_pending_results, o.renderable, &p, &err), err);
      return p;
    }
  };
}

#endif // DOCLING_PDF_HPP
