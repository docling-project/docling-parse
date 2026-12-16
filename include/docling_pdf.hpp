// SPDX-License-Identifier: MIT

// docling-pdf C++ SDK (plan §3, §9.2): header-only, written only against the C
// ABI in docling_pdf.h. No STL type and no exception crosses the library
// boundary: every non-OK status becomes a docling_pdf::Error on this side.
// Status: UNFROZEN (DPDF_ABI_VERSION 0 in every 0.x release; within one 0.x
// minor the rules of spec §1.6 apply); docs/api/spec.md is normative.
// An entry marked PROVISIONAL stands on a provisional C call and may change
// after the freeze (spec §1.6); every other entry is frozen with ABI 1 (1.0.0).

#ifndef DOCLING_PDF_HPP
#define DOCLING_PDF_HPP

#include "docling_pdf.h"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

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
    over_limit = DPDF_ERR_OVER_LIMIT,
    invalid_edit = DPDF_ERR_INVALID_EDIT,
    stale_handle = DPDF_ERR_STALE_HANDLE,
    write = DPDF_ERR_WRITE,
    invalid_argument = DPDF_ERR_INVALID_ARGUMENT,
    missing_content = DPDF_ERR_MISSING_CONTENT,
    closed = DPDF_ERR_CLOSED,
    fatal = DPDF_ERR_FATAL,
    internal = DPDF_ERR_INTERNAL,
  };

  // The base of every error; the SDK throws the per-category type below (plan §3 rule 3).
  class Error : public std::exception
  {
  public:
    Error(ErrorCategory category, std::string message, std::optional<int> page_number = std::nullopt);

    ErrorCategory category() const noexcept;
    const char* what() const noexcept override;
    std::optional<int> page_number() const noexcept;

  private:
    ErrorCategory category_;
    std::string message_;
    std::optional<int> page_number_;
  };

  inline Error::Error(ErrorCategory category, std::string message, std::optional<int> page_number):
    category_(category), message_(std::move(message)), page_number_(page_number)
  {
  }

  inline ErrorCategory Error::category() const noexcept
  {
    return category_;
  }

  inline const char* Error::what() const noexcept
  {
    return message_.c_str();
  }

  inline std::optional<int> Error::page_number() const noexcept
  {
    return page_number_;
  }

  template<ErrorCategory C>
  class CategoryError : public Error
  {
  public:
    explicit CategoryError(std::string message, std::optional<int> page_number = std::nullopt);
  };

  template<ErrorCategory C>
  CategoryError<C>::CategoryError(std::string message, std::optional<int> page_number):
    Error(C, std::move(message), page_number)
  {
  }

  using DamagedError = CategoryError<ErrorCategory::damaged>;
  using UnsupportedError = CategoryError<ErrorCategory::unsupported>;
  using IoError = CategoryError<ErrorCategory::io>;
  using UnknownError = CategoryError<ErrorCategory::unknown>;
  using OverLimitError = CategoryError<ErrorCategory::over_limit>;
  using InvalidArgumentError = CategoryError<ErrorCategory::invalid_argument>;
  using MissingContentError = CategoryError<ErrorCategory::missing_content>;
  using ClosedError = CategoryError<ErrorCategory::closed>;
  using FatalError = CategoryError<ErrorCategory::fatal>;
  using InternalError = CategoryError<ErrorCategory::internal>;
  using InvalidEditError = CategoryError<ErrorCategory::invalid_edit>;
  using StaleHandleError = CategoryError<ErrorCategory::stale_handle>;
  using WriteError = CategoryError<ErrorCategory::write>;

  class PasswordError : public Error
  {
  public:
    PasswordError(std::string message, bool password_supplied);

    // True when the source carried a password (a wrong one), false when it had none.
    bool password_supplied() const noexcept;

  private:
    bool password_supplied_;
  };

  inline PasswordError::PasswordError(std::string message, bool password_supplied):
    Error(ErrorCategory::password, std::move(message)), password_supplied_(password_supplied)
  {
  }

  inline bool PasswordError::password_supplied() const noexcept
  {
    return password_supplied_;
  }

  namespace detail
  {
    // Throws `e` as its category's type, so a catch of the type works (no slicing to Error).
    [[noreturn]] inline void throw_error(const Error& e, bool password_supplied = false)
    {
      std::string m = e.what();
      const auto page = e.page_number();
      switch(e.category())
        {
        case ErrorCategory::password: throw PasswordError(std::move(m), password_supplied);
        case ErrorCategory::damaged: throw DamagedError(std::move(m), page);
        case ErrorCategory::unsupported: throw UnsupportedError(std::move(m), page);
        case ErrorCategory::io: throw IoError(std::move(m), page);
        case ErrorCategory::unknown: throw UnknownError(std::move(m), page);
        case ErrorCategory::over_limit: throw OverLimitError(std::move(m), page);
        case ErrorCategory::invalid_edit: throw InvalidEditError(std::move(m), page);
        case ErrorCategory::stale_handle: throw StaleHandleError(std::move(m), page);
        case ErrorCategory::write: throw WriteError(std::move(m), page);
        case ErrorCategory::invalid_argument: throw InvalidArgumentError(std::move(m), page);
        case ErrorCategory::missing_content: throw MissingContentError(std::move(m), page);
        case ErrorCategory::closed: throw ClosedError(std::move(m), page);
        case ErrorCategory::fatal: throw FatalError(std::move(m), page);
        case ErrorCategory::internal: throw InternalError(std::move(m), page);
        default: throw e;
        }
    }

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
      if(status != DPDF_OK) { throw_error(take_error(status, err)); }
      dpdf_error_release(err);
    }

    // Plan §3 rule 4: reject an incompatible library before the first call that uses it.
    inline void require_abi()
    {
      static const bool compatible = dpdf_abi_version() == DPDF_ABI_VERSION;
      if(not compatible)
        {
          throw InternalError("libdocling_pdf ABI " + std::to_string(dpdf_abi_version()) +
                              ", this header needs " + std::to_string(DPDF_ABI_VERSION));
        }
    }

    // A reference-counted C handle. Copy = retain, destructor = release.
    // close() drops this wrapper's reference; later use throws Error(closed).
    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    class handle
    {
      struct releaser
      {
        void operator()(T* p) const noexcept;
      };

    public:
      handle() = default;
      explicit handle(T* adopted) noexcept;
      handle(const handle& other) noexcept;
      handle(handle&& other) noexcept = default;
      handle& operator=(handle other) noexcept;

      void close() noexcept;
      bool is_closed() const noexcept;

    protected:
      // Non-owning: the handle keeps its reference.
      T* get() const;

      // A retained reference for a view, released when the last copy of the view goes.
      std::shared_ptr<const void> share() const;

    private:
      static T* retained(T* p) noexcept;

      std::unique_ptr<T, releaser> ptr_; // the deleter runs only on a non-null pointer
    };

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    void handle<T, Retain, Release>::releaser::operator()(T* p) const noexcept
    {
      Release(p);
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    handle<T, Retain, Release>::handle(T* adopted) noexcept : ptr_(adopted)
    {
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    handle<T, Retain, Release>::handle(const handle& other) noexcept : ptr_(retained(other.ptr_.get()))
    {
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    auto handle<T, Retain, Release>::operator=(handle other) noexcept -> handle&
    {
      ptr_.swap(other.ptr_);
      return *this;
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    void handle<T, Retain, Release>::close() noexcept
    {
      ptr_.reset();
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    bool handle<T, Retain, Release>::is_closed() const noexcept
    {
      return ptr_ == nullptr;
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    T* handle<T, Retain, Release>::get() const
    {
      if(ptr_ == nullptr) { throw ClosedError("the object is closed"); }
      return ptr_.get();
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    std::shared_ptr<const void> handle<T, Retain, Release>::share() const
    {
      T* p = retained(get());
      return std::shared_ptr<const void>(p, [](const void* q) { Release(static_cast<T*>(const_cast<void*>(q))); });
    }

    template<typename T, void (*Retain)(T*), void (*Release)(T*)>
    T* handle<T, Retain, Release>::retained(T* p) noexcept
    {
      if(p != nullptr) { Retain(p); }
      return p;
    }

    template<typename T> struct column_traits;
    template<> struct column_traits<double>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_F64;
      static double read(const void* at);
    };

    inline double column_traits<double>::read(const void* at)
    {
      return *static_cast<const double*>(at);
    }

    template<> struct column_traits<std::int32_t>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_I32;
      static std::int32_t read(const void* at);
    };

    inline std::int32_t column_traits<std::int32_t>::read(const void* at)
    {
      return *static_cast<const std::int32_t*>(at);
    }

    template<> struct column_traits<std::int64_t>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_I64;
      static std::int64_t read(const void* at);
    };

    inline std::int64_t column_traits<std::int64_t>::read(const void* at)
    {
      return *static_cast<const std::int64_t*>(at);
    }

    template<> struct column_traits<std::uint8_t>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_U8;
      static std::uint8_t read(const void* at);
    };

    inline std::uint8_t column_traits<std::uint8_t>::read(const void* at)
    {
      return *static_cast<const std::uint8_t*>(at);
    }

    template<> struct column_traits<std::string_view>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_SPAN_UTF8;
      static std::string_view read(const void* at);
    };

    inline std::string_view column_traits<std::string_view>::read(const void* at)
    {
      const auto& s = *static_cast<const dpdf_span_t*>(at);
      return {static_cast<const char*>(s.data), static_cast<std::size_t>(s.length)};
    }

    template<> struct column_traits<std::span<const double>>
    {
      static constexpr std::int32_t dtype = DPDF_DTYPE_SPAN_F64;
      static std::span<const double> read(const void* at);
    };

    inline std::span<const double> column_traits<std::span<const double>>::read(const void* at)
    {
      const auto& s = *static_cast<const dpdf_span_t*>(at);
      return {static_cast<const double*>(s.data), static_cast<std::size_t>(s.length)};
    }
  }

  using SourceHandle = detail::handle<dpdf_source_t, dpdf_source_retain, dpdf_source_release>;
  using ParserHandle = detail::handle<dpdf_parser_t, dpdf_parser_retain, dpdf_parser_release>;
  using RunHandle = detail::handle<dpdf_run_t, dpdf_run_retain, dpdf_run_release>;
  using PageHandle = detail::handle<dpdf_page_t, dpdf_page_retain, dpdf_page_release>;
  using TableHandle = detail::handle<dpdf_table_t, dpdf_table_retain, dpdf_table_release>;
  using ImageHandle = detail::handle<dpdf_image_t, dpdf_image_retain, dpdf_image_release>;
  using EncodedImageHandle = detail::handle<dpdf_encoded_image_t, dpdf_encoded_image_retain, dpdf_encoded_image_release>;
  using DocumentInfoHandle = detail::handle<dpdf_document_info_t, dpdf_document_info_retain, dpdf_document_info_release>;
  using EditorHandle = detail::handle<dpdf_editor_t, dpdf_editor_retain, dpdf_editor_release>;
  using PageViewHandle = detail::handle<dpdf_page_view_t, dpdf_page_view_retain, dpdf_page_view_release>;

  // ---- library -------------------------------------------------------------

  enum class LogLevel : std::int32_t
  {
    info = DPDF_LOG_INFO,
    warning = DPDF_LOG_WARNING,
    error = DPDF_LOG_ERROR,
    fatal = DPDF_LOG_FATAL,
  };

  inline std::uint32_t abi_version() noexcept { return dpdf_abi_version(); }
  inline std::string_view version() noexcept { return dpdf_version(); }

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

  using LogCallback = std::function<void(LogLevel, std::string_view)>;

  namespace detail
  {
    // The library calls this through a C function pointer. It has the C signature, turns
    // `user_data` back into the stored LogCallback and calls it.
    // Takes no lock (scoping §3.1): the library holds its logger's lock during the call.
    inline void log_trampoline(void* user_data, std::int32_t level, const char* message) noexcept
    {
      try
        {
          (*static_cast<const LogCallback*>(user_data))(static_cast<LogLevel>(level), message);
        }
      // Every exception must stop here: this function is noexcept and is called from C code, and
      // the user's callback can throw any type. An exception that left it would end the process.
      // There is nowhere to send its message (the library holds its logger's lock), so it is dropped.
      catch(...)
        {
        }
    }
    inline std::mutex log_setter_mutex; // serialises the setters only, never the trampoline

    // The current callback. The holder is never destroyed on purpose: the library may log during
    // static destruction, so the last callback must outlive every other static object.
    inline std::unique_ptr<LogCallback>& log_callback()
    {
      static auto* holder = new std::unique_ptr<LogCallback>();
      return *holder;
    }
  }

  // Process-global (spec §1.7). Records at or above the log level go to `callback`, serialised,
  // on the logging thread; it must not call docling-pdf. An empty callback restores stderr.
  inline void set_log_callback(LogCallback callback)
  {
    detail::require_abi();
    auto box = callback ? std::make_unique<LogCallback>(std::move(callback)) : nullptr;
    std::lock_guard<std::mutex> guard(detail::log_setter_mutex);
    auto& current = detail::log_callback(); // its first-use new may throw: before the library holds box
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_set_log_callback(box ? &detail::log_trampoline : nullptr, box.get(), &err), err);
    current = std::move(box); // frees the previous one: the library no longer calls it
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
      iterator(const Column* column, std::int64_t i);

      T operator*() const;
      T operator[](difference_type n) const;
      iterator& operator++();
      iterator operator++(int);
      iterator& operator--();
      iterator operator--(int);
      iterator& operator+=(difference_type n);
      iterator& operator-=(difference_type n);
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
    Column(std::shared_ptr<const void> owner, const dpdf_column_t& descriptor);

    std::size_t size() const noexcept;
    bool empty() const noexcept;
    std::int64_t stride() const noexcept;

    // A string_view or span row borrows from this column, so none from a temporary column.
    static constexpr bool borrows_rows = not std::is_arithmetic_v<T>;

    // Unchecked, as for std::vector.
    T operator[](std::int64_t i) const&;
    T operator[](std::int64_t i) const&& requires borrows_rows = delete;
    T at(std::int64_t i) const&& requires borrows_rows = delete;
    T at(std::int64_t i) const&;

    iterator begin() const&;
    iterator end() const&;
    iterator begin() const&& = delete; // the iterator points at this column
    iterator end() const&& = delete;

    // Plan §4: a std::span only where the descriptor is contiguous.
    bool is_contiguous() const noexcept
      requires std::is_arithmetic_v<T>;
    std::span<const T> as_span() const&& = delete; // borrowed: keep the column
    std::span<const T> as_span() const&
      requires std::is_arithmetic_v<T>;

    // Row 0 of a scalar column, for strided array views (rows are stride() bytes apart);
    // NULL when empty. Borrowed: keep the column.
    const std::byte* data() const&& = delete;
    const std::byte* data() const&
      requires std::is_arithmetic_v<T>;

  private:
    std::shared_ptr<const void> owner_;
    dpdf_column_t d_{nullptr, 0, static_cast<std::int64_t>(sizeof(T)), traits::dtype, 0};
  };

  template<typename T>
  Column<T>::iterator::iterator(const Column* column, std::int64_t i) : column_(column), i_(i)
  {
  }

  template<typename T>
  T Column<T>::iterator::operator*() const
  {
    return (*column_)[i_];
  }

  template<typename T>
  T Column<T>::iterator::operator[](difference_type n) const
  {
    return (*column_)[i_ + n];
  }

  template<typename T>
  auto Column<T>::iterator::operator++() -> iterator&
  {
    ++i_;
    return *this;
  }

  template<typename T>
  auto Column<T>::iterator::operator++(int) -> iterator
  {
    auto old = *this;
    ++i_;
    return old;
  }

  template<typename T>
  auto Column<T>::iterator::operator--() -> iterator&
  {
    --i_;
    return *this;
  }

  template<typename T>
  auto Column<T>::iterator::operator--(int) -> iterator
  {
    auto old = *this;
    --i_;
    return old;
  }

  template<typename T>
  auto Column<T>::iterator::operator+=(difference_type n) -> iterator&
  {
    i_ += n;
    return *this;
  }

  template<typename T>
  auto Column<T>::iterator::operator-=(difference_type n) -> iterator&
  {
    i_ -= n;
    return *this;
  }

  template<typename T>
  Column<T>::Column(std::shared_ptr<const void> owner, const dpdf_column_t& descriptor):
    owner_(std::move(owner)), d_(descriptor)
  {
    if(d_.dtype != traits::dtype) { throw InvalidArgumentError("column dtype does not match"); }
  }

  template<typename T>
  std::size_t Column<T>::size() const noexcept
  {
    return static_cast<std::size_t>(d_.length);
  }

  template<typename T>
  bool Column<T>::empty() const noexcept
  {
    return d_.length == 0;
  }

  template<typename T>
  std::int64_t Column<T>::stride() const noexcept
  {
    return d_.stride;
  }

  template<typename T>
  T Column<T>::operator[](std::int64_t i) const&
  {
    return traits::read(static_cast<const char*>(d_.data) + i * d_.stride);
  }

  template<typename T>
  T Column<T>::at(std::int64_t i) const&
  {
    if(i < 0 or i >= d_.length) { throw InvalidArgumentError("row out of range"); }
    return (*this)[i];
  }

  template<typename T>
  auto Column<T>::begin() const& -> iterator
  {
    return iterator(this, 0);
  }

  template<typename T>
  auto Column<T>::end() const& -> iterator
  {
    return iterator(this, d_.length);
  }

  template<typename T>
  bool Column<T>::is_contiguous() const noexcept
    requires std::is_arithmetic_v<T>
  {
    return d_.stride == static_cast<std::int64_t>(sizeof(T));
  }

  template<typename T>
  std::span<const T> Column<T>::as_span() const&
    requires std::is_arithmetic_v<T>
  {
    if(not is_contiguous()) { throw InvalidArgumentError("the column is strided, not contiguous"); }
    return {static_cast<const T*>(d_.data), size()};
  }

  template<typename T>
  const std::byte* Column<T>::data() const&
    requires std::is_arithmetic_v<T>
  {
    return static_cast<const std::byte*>(d_.data);
  }

  using TextColumn = Column<std::string_view>;
  template<typename T> using SpanColumn = Column<std::span<const T>>;

  // ---- tables --------------------------------------------------------------

  class Table : public TableHandle
  {
  public:
    using TableHandle::TableHandle;

    std::size_t size() const;

    // Fields are named by string (spec §8); the column's dtype must match T.
    template<typename T>
    Column<T> column(const std::string& field) const;
  };

  inline std::size_t Table::size() const
  {
    std::int64_t rows = 0;
    detail::check(dpdf_table_row_count(get(), &rows));
    return static_cast<std::size_t>(rows);
  }

  template<typename T>
  Column<T> Table::column(const std::string& field) const
  {
    dpdf_column_t d{};
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_table_column(get(), field.c_str(), &d, &err), err);
    return Column<T>(share(), d);
  }

  // Each typed accessor `name()` reads the field of that name (spec §8).
  class CellTable : public Table
  {
  public:
    using Table::Table;

    Column<double> r_x0() const;
    Column<double> r_y0() const;
    Column<double> r_x1() const;
    Column<double> r_y1() const;
    Column<double> r_x2() const;
    Column<double> r_y2() const;
    Column<double> r_x3() const;
    Column<double> r_y3() const;
    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
    Column<std::int32_t> rendering_mode() const;
    Column<std::uint8_t> left_to_right() const;
    TextColumn text() const;
    Column<double> space_width() const;
    TextColumn font_name() const;
    TextColumn font_key() const;
    Column<std::uint8_t> widget() const;
    Column<std::uint8_t> has_clip_bbox() const;
    Column<double> clip_x0() const;
    Column<double> clip_y0() const;
    Column<double> clip_x1() const;
    Column<double> clip_y1() const;
    Column<std::int32_t> mcid() const;
    TextColumn artifact_type() const;
    TextColumn artifact_subtype() const;
    Column<std::int32_t> visibility() const; // a TextVisibility
  };

  inline Column<double> CellTable::r_x0() const
  {
    return column<double>("r_x0");
  }

  inline Column<double> CellTable::r_y0() const
  {
    return column<double>("r_y0");
  }

  inline Column<double> CellTable::r_x1() const
  {
    return column<double>("r_x1");
  }

  inline Column<double> CellTable::r_y1() const
  {
    return column<double>("r_y1");
  }

  inline Column<double> CellTable::r_x2() const
  {
    return column<double>("r_x2");
  }

  inline Column<double> CellTable::r_y2() const
  {
    return column<double>("r_y2");
  }

  inline Column<double> CellTable::r_x3() const
  {
    return column<double>("r_x3");
  }

  inline Column<double> CellTable::r_y3() const
  {
    return column<double>("r_y3");
  }

  inline Column<double> CellTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> CellTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> CellTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> CellTable::y1() const
  {
    return column<double>("y1");
  }

  inline Column<std::int32_t> CellTable::rendering_mode() const
  {
    return column<std::int32_t>("rendering_mode");
  }

  inline Column<std::uint8_t> CellTable::left_to_right() const
  {
    return column<std::uint8_t>("left_to_right");
  }

  inline TextColumn CellTable::text() const
  {
    return column<std::string_view>("text");
  }

  inline Column<double> CellTable::space_width() const
  {
    return column<double>("space_width");
  }

  inline TextColumn CellTable::font_name() const
  {
    return column<std::string_view>("font_name");
  }

  inline TextColumn CellTable::font_key() const
  {
    return column<std::string_view>("font_key");
  }

  inline Column<std::uint8_t> CellTable::widget() const
  {
    return column<std::uint8_t>("widget");
  }

  inline Column<std::uint8_t> CellTable::has_clip_bbox() const
  {
    return column<std::uint8_t>("has_clip_bbox");
  }

  inline Column<double> CellTable::clip_x0() const
  {
    return column<double>("clip_x0");
  }

  inline Column<double> CellTable::clip_y0() const
  {
    return column<double>("clip_y0");
  }

  inline Column<double> CellTable::clip_x1() const
  {
    return column<double>("clip_x1");
  }

  inline Column<double> CellTable::clip_y1() const
  {
    return column<double>("clip_y1");
  }

  inline Column<std::int32_t> CellTable::mcid() const
  {
    return column<std::int32_t>("mcid");
  }

  inline TextColumn CellTable::artifact_type() const
  {
    return column<std::string_view>("artifact_type");
  }

  inline TextColumn CellTable::artifact_subtype() const
  {
    return column<std::string_view>("artifact_subtype");
  }

  inline Column<std::int32_t> CellTable::visibility() const
  {
    return column<std::int32_t>("visibility");
  }

  class ShapeTable : public Table
  {
  public:
    using Table::Table;

    SpanColumn<double> x() const;
    SpanColumn<double> y() const;
    // the bounds of the points; contiguous
    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
    Column<std::uint8_t> has_graphics_state() const;
    Column<double> line_width() const;
    Column<double> miter_limit() const;
    Column<std::int32_t> line_cap() const;
    Column<std::int32_t> line_join() const;
    Column<double> dash_phase() const;
    SpanColumn<double> dash_array() const;
    Column<double> flatness() const;
    Column<std::int32_t> rgb_stroking_r() const;
    Column<std::int32_t> rgb_stroking_g() const;
    Column<std::int32_t> rgb_stroking_b() const;
    Column<std::int32_t> rgb_filling_r() const;
    Column<std::int32_t> rgb_filling_g() const;
    Column<std::int32_t> rgb_filling_b() const;
  };

  inline SpanColumn<double> ShapeTable::x() const
  {
    return column<std::span<const double>>("x");
  }

  inline SpanColumn<double> ShapeTable::y() const
  {
    return column<std::span<const double>>("y");
  }

  inline Column<double> ShapeTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> ShapeTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> ShapeTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> ShapeTable::y1() const
  {
    return column<double>("y1");
  }

  inline Column<std::uint8_t> ShapeTable::has_graphics_state() const
  {
    return column<std::uint8_t>("has_graphics_state");
  }

  inline Column<double> ShapeTable::line_width() const
  {
    return column<double>("line_width");
  }

  inline Column<double> ShapeTable::miter_limit() const
  {
    return column<double>("miter_limit");
  }

  inline Column<std::int32_t> ShapeTable::line_cap() const
  {
    return column<std::int32_t>("line_cap");
  }

  inline Column<std::int32_t> ShapeTable::line_join() const
  {
    return column<std::int32_t>("line_join");
  }

  inline Column<double> ShapeTable::dash_phase() const
  {
    return column<double>("dash_phase");
  }

  inline SpanColumn<double> ShapeTable::dash_array() const
  {
    return column<std::span<const double>>("dash_array");
  }

  inline Column<double> ShapeTable::flatness() const
  {
    return column<double>("flatness");
  }

  inline Column<std::int32_t> ShapeTable::rgb_stroking_r() const
  {
    return column<std::int32_t>("rgb_stroking_r");
  }

  inline Column<std::int32_t> ShapeTable::rgb_stroking_g() const
  {
    return column<std::int32_t>("rgb_stroking_g");
  }

  inline Column<std::int32_t> ShapeTable::rgb_stroking_b() const
  {
    return column<std::int32_t>("rgb_stroking_b");
  }

  inline Column<std::int32_t> ShapeTable::rgb_filling_r() const
  {
    return column<std::int32_t>("rgb_filling_r");
  }

  inline Column<std::int32_t> ShapeTable::rgb_filling_g() const
  {
    return column<std::int32_t>("rgb_filling_g");
  }

  inline Column<std::int32_t> ShapeTable::rgb_filling_b() const
  {
    return column<std::int32_t>("rgb_filling_b");
  }

  class ImageTable : public Table
  {
  public:
    using Table::Table;

    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
    Column<std::uint8_t> is_visible() const;
    Column<std::uint8_t> has_visible_bbox() const;
    Column<double> visible_x0() const;
    Column<double> visible_y0() const;
    Column<double> visible_x1() const;
    Column<double> visible_y1() const;
    Column<std::int32_t> image_width() const;
    Column<std::int32_t> image_height() const;
  };

  inline Column<double> ImageTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> ImageTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> ImageTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> ImageTable::y1() const
  {
    return column<double>("y1");
  }

  inline Column<std::uint8_t> ImageTable::is_visible() const
  {
    return column<std::uint8_t>("is_visible");
  }

  inline Column<std::uint8_t> ImageTable::has_visible_bbox() const
  {
    return column<std::uint8_t>("has_visible_bbox");
  }

  inline Column<double> ImageTable::visible_x0() const
  {
    return column<double>("visible_x0");
  }

  inline Column<double> ImageTable::visible_y0() const
  {
    return column<double>("visible_y0");
  }

  inline Column<double> ImageTable::visible_x1() const
  {
    return column<double>("visible_x1");
  }

  inline Column<double> ImageTable::visible_y1() const
  {
    return column<double>("visible_y1");
  }

  inline Column<std::int32_t> ImageTable::image_width() const
  {
    return column<std::int32_t>("image_width");
  }

  inline Column<std::int32_t> ImageTable::image_height() const
  {
    return column<std::int32_t>("image_height");
  }

  class WidgetTable : public Table
  {
  public:
    using Table::Table;

    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
    TextColumn text() const;
    TextColumn description() const;
    TextColumn field_name() const;
    TextColumn field_type() const;
    Column<std::int32_t> field_flags() const;
    TextColumn appearance_state() const;
    Column<std::int32_t> annotation() const; // the index of its AnnotationTable row; -1: /Annot
  };

  inline Column<double> WidgetTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> WidgetTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> WidgetTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> WidgetTable::y1() const
  {
    return column<double>("y1");
  }

  inline TextColumn WidgetTable::text() const
  {
    return column<std::string_view>("text");
  }

  inline TextColumn WidgetTable::description() const
  {
    return column<std::string_view>("description");
  }

  inline TextColumn WidgetTable::field_name() const
  {
    return column<std::string_view>("field_name");
  }

  inline TextColumn WidgetTable::field_type() const
  {
    return column<std::string_view>("field_type");
  }

  inline Column<std::int32_t> WidgetTable::field_flags() const
  {
    return column<std::int32_t>("field_flags");
  }

  inline TextColumn WidgetTable::appearance_state() const
  {
    return column<std::string_view>("appearance_state");
  }

  inline Column<std::int32_t> WidgetTable::annotation() const
  {
    return column<std::int32_t>("annotation");
  }

  class LinkTable : public Table
  {
  public:
    using Table::Table;

    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
    TextColumn uri() const;
    Column<std::int32_t> annotation() const; // the index of its AnnotationTable row; -1: /Annot
  };

  inline Column<double> LinkTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> LinkTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> LinkTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> LinkTable::y1() const
  {
    return column<double>("y1");
  }

  inline TextColumn LinkTable::uri() const
  {
    return column<std::string_view>("uri");
  }

  inline Column<std::int32_t> LinkTable::annotation() const
  {
    return column<std::int32_t>("annotation");
  }

  // PdfEditorPage::annotation_table(): one row per dictionary of the page's /Annots, `index` its position;
  // rect_* the /Rect in PDF user space as stored (not ordered; NaN where missing or not a number).
  class PdfEditorAnnotationTable : public Table
  {
  public:
    using Table::Table;

    Column<std::int32_t> index() const;
    TextColumn subtype() const;
    Column<double> rect_x0() const;
    Column<double> rect_y0() const;
    Column<double> rect_x1() const;
    Column<double> rect_y1() const;
  };

  inline Column<std::int32_t> PdfEditorAnnotationTable::index() const
  {
    return column<std::int32_t>("index");
  }

  inline TextColumn PdfEditorAnnotationTable::subtype() const
  {
    return column<std::string_view>("subtype");
  }

  inline Column<double> PdfEditorAnnotationTable::rect_x0() const
  {
    return column<double>("rect_x0");
  }

  inline Column<double> PdfEditorAnnotationTable::rect_y0() const
  {
    return column<double>("rect_y0");
  }

  inline Column<double> PdfEditorAnnotationTable::rect_x1() const
  {
    return column<double>("rect_x1");
  }

  inline Column<double> PdfEditorAnnotationTable::rect_y1() const
  {
    return column<double>("rect_y1");
  }

  // Page::annotations(): the same rows, plus x0 ... y1, the /Rect in the page frame, ordered (NaN with no rect).
  class AnnotationTable : public PdfEditorAnnotationTable
  {
  public:
    using PdfEditorAnnotationTable::PdfEditorAnnotationTable;

    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
  };

  inline Column<double> AnnotationTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> AnnotationTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> AnnotationTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> AnnotationTable::y1() const
  {
    return column<double>("y1");
  }

  // Seconds summed per step; a parser page also has make_page_decoder and page_total (the worker's whole time on the
  // page, >= the sum of make_page_decoder, decode_page, create_word_cells, create_line_cells and render_page).
  class TimingTable : public Table
  {
  public:
    using Table::Table;

    TextColumn step() const;
    Column<double> seconds() const;
  };

  inline TextColumn TimingTable::step() const
  {
    return column<std::string_view>("step");
  }

  inline Column<double> TimingTable::seconds() const
  {
    return column<double>("seconds");
  }

  // The boxes of a shape query (Page::shape_lines, Page::connected_shape_bounds); contiguous.
  class BoxTable : public Table
  {
  public:
    using Table::Table;

    Column<double> x0() const;
    Column<double> y0() const;
    Column<double> x1() const;
    Column<double> y1() const;
  };

  inline Column<double> BoxTable::x0() const
  {
    return column<double>("x0");
  }

  inline Column<double> BoxTable::y0() const
  {
    return column<double>("y0");
  }

  inline Column<double> BoxTable::x1() const
  {
    return column<double>("x1");
  }

  inline Column<double> BoxTable::y1() const
  {
    return column<double>("y1");
  }

  // How a destination positions its page; `none`: no destination array (spec §8.7).
  enum class DestinationKind : std::int32_t
  {
    none = DPDF_DESTINATION_NONE,
    xyz = DPDF_DESTINATION_XYZ,
    fit = DPDF_DESTINATION_FIT,
    fit_h = DPDF_DESTINATION_FIT_H,
    fit_v = DPDF_DESTINATION_FIT_V,
    fit_r = DPDF_DESTINATION_FIT_R,
    fit_b = DPDF_DESTINATION_FIT_B,
    fit_bh = DPDF_DESTINATION_FIT_BH,
    fit_bv = DPDF_DESTINATION_FIT_BV,
    unknown = DPDF_DESTINATION_UNKNOWN,
  };

  // The destination record's fields (b6); `kind` holds DestinationKind values. x, y: the point in the page frame on
  // the target page's crop box (L202); arguments: the stored array, in PDF user space.

  // DocumentInfo::outline(): one row per item, depth-first.
  class OutlineTable : public Table
  {
  public:
    using Table::Table;

    TextColumn title() const;
    Column<std::int32_t> level() const;
    Column<std::uint8_t> has_page() const;
    Column<std::int32_t> page() const;
    Column<std::int32_t> kind() const;
    Column<std::uint8_t> has_point() const;
    Column<double> x() const;
    Column<double> y() const;
    Column<double> page_width() const;
    Column<double> page_height() const;
    SpanColumn<double> arguments() const;
    TextColumn url() const;
    Column<std::uint8_t> open() const;
    Column<std::int32_t> object() const;
  };

  inline TextColumn OutlineTable::title() const
  {
    return column<std::string_view>("title");
  }

  inline Column<std::int32_t> OutlineTable::level() const
  {
    return column<std::int32_t>("level");
  }

  inline Column<std::uint8_t> OutlineTable::has_page() const
  {
    return column<std::uint8_t>("has_page");
  }

  inline Column<std::int32_t> OutlineTable::page() const
  {
    return column<std::int32_t>("page");
  }

  inline Column<std::int32_t> OutlineTable::kind() const
  {
    return column<std::int32_t>("kind");
  }

  inline Column<std::uint8_t> OutlineTable::has_point() const
  {
    return column<std::uint8_t>("has_point");
  }

  inline Column<double> OutlineTable::x() const
  {
    return column<double>("x");
  }

  inline Column<double> OutlineTable::y() const
  {
    return column<double>("y");
  }

  inline Column<double> OutlineTable::page_width() const
  {
    return column<double>("page_width");
  }

  inline Column<double> OutlineTable::page_height() const
  {
    return column<double>("page_height");
  }

  inline SpanColumn<double> OutlineTable::arguments() const
  {
    return column<std::span<const double>>("arguments");
  }

  inline TextColumn OutlineTable::url() const
  {
    return column<std::string_view>("url");
  }

  inline Column<std::uint8_t> OutlineTable::open() const
  {
    return column<std::uint8_t>("open");
  }

  inline Column<std::int32_t> OutlineTable::object() const
  {
    return column<std::int32_t>("object");
  }

  // DocumentInfo::named_destinations(): one row per name, sorted by name.
  class NamedDestinationTable : public Table
  {
  public:
    using Table::Table;

    TextColumn name() const;
    Column<std::uint8_t> has_page() const;
    Column<std::int32_t> page() const;
    Column<std::int32_t> kind() const;
    Column<std::uint8_t> has_point() const;
    Column<double> x() const;
    Column<double> y() const;
    Column<double> page_width() const;
    Column<double> page_height() const;
    SpanColumn<double> arguments() const;
  };

  inline TextColumn NamedDestinationTable::name() const
  {
    return column<std::string_view>("name");
  }

  inline Column<std::uint8_t> NamedDestinationTable::has_page() const
  {
    return column<std::uint8_t>("has_page");
  }

  inline Column<std::int32_t> NamedDestinationTable::page() const
  {
    return column<std::int32_t>("page");
  }

  inline Column<std::int32_t> NamedDestinationTable::kind() const
  {
    return column<std::int32_t>("kind");
  }

  inline Column<std::uint8_t> NamedDestinationTable::has_point() const
  {
    return column<std::uint8_t>("has_point");
  }

  inline Column<double> NamedDestinationTable::x() const
  {
    return column<double>("x");
  }

  inline Column<double> NamedDestinationTable::y() const
  {
    return column<double>("y");
  }

  inline Column<double> NamedDestinationTable::page_width() const
  {
    return column<double>("page_width");
  }

  inline Column<double> NamedDestinationTable::page_height() const
  {
    return column<double>("page_height");
  }

  inline SpanColumn<double> NamedDestinationTable::arguments() const
  {
    return column<std::span<const double>>("arguments");
  }

  // DocumentInfo::open_destination(): no row, or one.
  class OpenDestinationTable : public Table
  {
  public:
    using Table::Table;

    Column<std::uint8_t> has_page() const;
    Column<std::int32_t> page() const;
    Column<std::int32_t> kind() const;
    Column<std::uint8_t> has_point() const;
    Column<double> x() const;
    Column<double> y() const;
    Column<double> page_width() const;
    Column<double> page_height() const;
    SpanColumn<double> arguments() const;
  };

  inline Column<std::uint8_t> OpenDestinationTable::has_page() const
  {
    return column<std::uint8_t>("has_page");
  }

  inline Column<std::int32_t> OpenDestinationTable::page() const
  {
    return column<std::int32_t>("page");
  }

  inline Column<std::int32_t> OpenDestinationTable::kind() const
  {
    return column<std::int32_t>("kind");
  }

  inline Column<std::uint8_t> OpenDestinationTable::has_point() const
  {
    return column<std::uint8_t>("has_point");
  }

  inline Column<double> OpenDestinationTable::x() const
  {
    return column<double>("x");
  }

  inline Column<double> OpenDestinationTable::y() const
  {
    return column<double>("y");
  }

  inline Column<double> OpenDestinationTable::page_width() const
  {
    return column<double>("page_width");
  }

  inline Column<double> OpenDestinationTable::page_height() const
  {
    return column<double>("page_height");
  }

  inline SpanColumn<double> OpenDestinationTable::arguments() const
  {
    return column<std::span<const double>>("arguments");
  }

  // DocumentInfo::info(): the /Info string entries, sorted by key.
  class InfoTable : public Table
  {
  public:
    using Table::Table;

    TextColumn key() const;
    TextColumn value() const;
  };

  inline TextColumn InfoTable::key() const
  {
    return column<std::string_view>("key");
  }

  inline TextColumn InfoTable::value() const
  {
    return column<std::string_view>("value");
  }

  // DocumentInfo::attachments(): one row per embedded file, sorted by name.
  class AttachmentTable : public Table
  {
  public:
    using Table::Table;

    TextColumn name() const;
    TextColumn filename() const;
    TextColumn description() const;
    TextColumn mime_type() const;
    TextColumn creation_date() const;
    TextColumn modification_date() const;
    Column<std::int64_t> file_size() const; // not `size`: Table::size() is the row count
  };

  inline TextColumn AttachmentTable::name() const
  {
    return column<std::string_view>("name");
  }

  inline TextColumn AttachmentTable::filename() const
  {
    return column<std::string_view>("filename");
  }

  inline TextColumn AttachmentTable::description() const
  {
    return column<std::string_view>("description");
  }

  inline TextColumn AttachmentTable::mime_type() const
  {
    return column<std::string_view>("mime_type");
  }

  inline TextColumn AttachmentTable::creation_date() const
  {
    return column<std::string_view>("creation_date");
  }

  inline TextColumn AttachmentTable::modification_date() const
  {
    return column<std::string_view>("modification_date");
  }

  inline Column<std::int64_t> AttachmentTable::file_size() const
  {
    return column<std::int64_t>("file_size");
  }

  // DocumentInfo::scripts(): the document-level JavaScript, sorted by name.
  class ScriptTable : public Table
  {
  public:
    using Table::Table;

    TextColumn name() const;
    TextColumn script() const;
  };

  inline TextColumn ScriptTable::name() const
  {
    return column<std::string_view>("name");
  }

  inline TextColumn ScriptTable::script() const
  {
    return column<std::string_view>("script");
  }

  // ---- image ---------------------------------------------------------------

  enum class PixelFormat : std::int32_t
  {
    rgba8 = DPDF_PIXEL_RGBA8,
  };

  class Image : public ImageHandle
  {
  public:
    using ImageHandle::ImageHandle;

    int width() const;
    int height() const;
    std::int64_t stride() const;
    PixelFormat format() const;

    // An owning, contiguous view of every byte (stride * height); as_span() gives a std::span.
    Column<std::uint8_t> pixels() const;

  private:
    struct layout
    {
      std::int32_t width = 0, height = 0, format = 0;
      std::int64_t stride = 0;
    };
    layout info() const;
  };

  inline int Image::width() const
  {
    return info().width;
  }

  inline int Image::height() const
  {
    return info().height;
  }

  inline std::int64_t Image::stride() const
  {
    return info().stride;
  }

  inline PixelFormat Image::format() const
  {
    return static_cast<PixelFormat>(info().format);
  }

  inline Column<std::uint8_t> Image::pixels() const
  {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    detail::check(dpdf_image_pixels(get(), &data, &size));
    return Column<std::uint8_t>(share(), {data, static_cast<std::int64_t>(size), 1, DPDF_DTYPE_U8, 0});
  }

  inline auto Image::info() const -> layout
  {
    layout l;
    detail::check(dpdf_image_info(get(), &l.width, &l.height, &l.stride, &l.format));
    return l;
  }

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

  enum class TextMode : std::int32_t
  {
    plain = DPDF_TEXT_PLAIN,
    layout = DPDF_TEXT_LAYOUT,
  };

  // CellTable::visibility: whether a cell's glyphs leave ink on the page, and if not, why (spec §8.1). An output
  // value set: it may grow (spec §1.6).
  enum class TextVisibility : std::int32_t
  {
    painted = DPDF_TEXT_VISIBILITY_PAINTED,
    invisible = DPDF_TEXT_VISIBILITY_INVISIBLE,
    clip_only = DPDF_TEXT_VISIBILITY_CLIP_ONLY,
    clipped_out = DPDF_TEXT_VISIBILITY_CLIPPED_OUT,
    transparent = DPDF_TEXT_VISIBILITY_TRANSPARENT,
    occluded = DPDF_TEXT_VISIBILITY_OCCLUDED,
  };

  // Page::shape_lines: which axis-aligned stroked segments, within `tolerance` of the axis.
  struct ShapeLineOptions
  {
    bool horizontal = true;
    bool vertical = true;
    double tolerance = 1e-3;
  };

  // A box: x0, y0 (left, bottom), x1, y1 (right, top). Each use names its frame: the page frame (the parser's
  // pages: after /Rotate, origin at the page_boundary box's bottom-left corner) or PDF user space (the editor;
  // spec §7).
  struct Rect
  {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  };

  // A new outline item (4f.2, PdfEditor::add_outline_item): today's Python arguments and defaults. page_no
  // (1-based) or url is the target, not both; left/top/zoom (nullopt: the viewer's) need a page; color: r, g, b
  // in 0 ... 1.
  struct OutlineItem
  {
    std::string title;
    std::optional<int> page_no;
    std::optional<std::string> url;
    std::optional<double> left, top, zoom;
    std::optional<std::array<double, 3>> color;
    bool bold = false, italic = false, is_open = true;
  };

  // PdfEditor::update_outline_item's changes: an unset member is not changed; an inner nullopt is Python's None
  // (a page or url of None removes the target, a color of None is the viewer's default).
  struct OutlineChanges
  {
    std::optional<std::string> title;
    std::optional<std::optional<int>> page_no;
    std::optional<std::optional<std::string>> url;
    std::optional<std::optional<double>> left, top, zoom;
    std::optional<std::optional<std::array<double, 3>>> color;
    std::optional<bool> bold, italic, is_open;
  };

  // The editor's value sets (Q84; the C numbers, include/docling_pdf.h). A value outside its set is
  // InvalidArgumentError; nullopt where a call takes an optional one is Python's None.
  enum class PageBox : std::int32_t // PdfEditor::set_page_box
  {
    media = DPDF_BOX_MEDIA,
    crop = DPDF_BOX_CROP,
    bleed = DPDF_BOX_BLEED,
    trim = DPDF_BOX_TRIM,
    art = DPDF_BOX_ART,
  };

  enum class PageLayout : std::int32_t // /PageLayout
  {
    single_page = DPDF_PAGE_LAYOUT_SINGLE_PAGE,
    one_column = DPDF_PAGE_LAYOUT_ONE_COLUMN,
    two_column_left = DPDF_PAGE_LAYOUT_TWO_COLUMN_LEFT,
    two_column_right = DPDF_PAGE_LAYOUT_TWO_COLUMN_RIGHT,
    two_page_left = DPDF_PAGE_LAYOUT_TWO_PAGE_LEFT,
    two_page_right = DPDF_PAGE_LAYOUT_TWO_PAGE_RIGHT,
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  enum class PageMode : std::int32_t // /PageMode
  {
    use_none = DPDF_PAGE_MODE_USE_NONE,
    use_outlines = DPDF_PAGE_MODE_USE_OUTLINES,
    use_thumbs = DPDF_PAGE_MODE_USE_THUMBS,
    full_screen = DPDF_PAGE_MODE_FULL_SCREEN,
    use_oc = DPDF_PAGE_MODE_USE_OC,
    use_attachments = DPDF_PAGE_MODE_USE_ATTACHMENTS,
  };

  enum class PageLabelStyle : std::int32_t // /S: /D, /R, /r, /A, /a
  {
    decimal = DPDF_LABEL_STYLE_DECIMAL,
    roman_upper = DPDF_LABEL_STYLE_ROMAN_UPPER,
    roman_lower = DPDF_LABEL_STYLE_ROMAN_LOWER,
    alpha_upper = DPDF_LABEL_STYLE_ALPHA_UPPER,
    alpha_lower = DPDF_LABEL_STYLE_ALPHA_LOWER,
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  enum class ObjectStreams : std::int32_t // PdfEditor::set_output_options
  {
    preserve = DPDF_OBJECT_STREAMS_PRESERVE,
    generate = DPDF_OBJECT_STREAMS_GENERATE,
    disable = DPDF_OBJECT_STREAMS_DISABLE,
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  enum class StandardFont : std::int32_t // PdfEditor::draw_text, add_table_of_contents
  {
    helvetica = DPDF_FONT_HELVETICA,
    helvetica_bold = DPDF_FONT_HELVETICA_BOLD,
    helvetica_oblique = DPDF_FONT_HELVETICA_OBLIQUE,
    helvetica_bold_oblique = DPDF_FONT_HELVETICA_BOLD_OBLIQUE,
    times_roman = DPDF_FONT_TIMES_ROMAN,
    times_bold = DPDF_FONT_TIMES_BOLD,
    times_italic = DPDF_FONT_TIMES_ITALIC,
    times_bold_italic = DPDF_FONT_TIMES_BOLD_ITALIC,
    courier = DPDF_FONT_COURIER,
    courier_bold = DPDF_FONT_COURIER_BOLD,
    courier_oblique = DPDF_FONT_COURIER_OBLIQUE,
    courier_bold_oblique = DPDF_FONT_COURIER_BOLD_OBLIQUE,
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  enum class PageSizeName : std::int32_t // PdfEditor::add_table_of_contents, add_images
  {
    a3 = DPDF_PAGE_SIZE_A3,
    a4 = DPDF_PAGE_SIZE_A4,
    a5 = DPDF_PAGE_SIZE_A5,
    letter = DPDF_PAGE_SIZE_LETTER,
    legal = DPDF_PAGE_SIZE_LEGAL,
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  enum class Colorspace : std::int32_t // Picture::colorspace
  {
    gray = DPDF_COLORSPACE_GRAY,
    rgb = DPDF_COLORSPACE_RGB,
    cmyk = DPDF_COLORSPACE_CMYK,
  };

  // A page size (4f.2): a name or (width, height) in points.
  using PageSize = std::variant<PageSizeName, std::array<double, 2>>;

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  // An image prepared for a page (4f.2, PdfEditor::add_images; Python's _pdf_images.Picture, no decoding):
  // `data` a JPEG file (is_jpeg) or width x height x components samples of `colorspace` (1, 3 or 4 components);
  // `alpha` width x height opacity samples or empty; `dpi` its resolution; rotate: clockwise, to show it upright.
  struct Picture
  {
    int width = 0, height = 0;
    Colorspace colorspace = Colorspace::rgb;
    std::vector<std::uint8_t> data;
    bool is_jpeg = false, invert = false;
    std::vector<std::uint8_t> alpha;
    std::optional<std::array<double, 2>> dpi;
    int rotate = 0;
  };

  // PROVISIONAL: may change after the ABI freeze (spec §1.6).
  // PdfEditor::update_form_field's changes: an unset member is not changed; a tooltip of nullopt removes it.
  struct FieldChanges
  {
    std::optional<std::string> new_name;
    std::optional<Rect> rect;
    std::optional<bool> read_only, required;
    std::optional<std::optional<std::string>> tooltip;
    std::optional<std::vector<std::string>> options;
  };

  // Page::render and the eager render of DecodeOptions (spec §7): unset geometry renders at scale 1.
  struct RenderConfig
  {
    std::optional<double> scale;              // multiples of 72 ppi; not with a canvas size
    int canvas_width = 0, canvas_height = 0;  // pixels; 0 derives that side from the other
    std::optional<Rect> crop;                 // page frame; the whole page is rendered, then cut
    PixelFormat format = PixelFormat::rgba8;
    bool render_text = true;
    bool render_shapes = true;
    bool render_shadings = true;
    bool render_non_rect_clip_masks = true;
    bool render_soft_masks = true;
    double min_stroke_width = 1;              // device pixels
    bool resolve_fonts = true;
    bool use_embedded_fonts = true;
    double font_similarity_cutoff = 0.75;     // [0, 1]
    bool fit_glyph_bbox_to_target = false;
    bool draw_text_bbox = false;
    bool draw_text_basepoint = false;
    bool display_widgets = false;
    std::array<int, 3> color_widgets{0x00, 0x99, 0xFF};
    std::int64_t glyph_bbox_cache_capacity = 65536;  // >= 0, 0: no cache; reserved when a render starts
  };

  namespace detail
  {
    using render_config_ptr = std::unique_ptr<dpdf_render_config_t, void (*)(dpdf_render_config_t*)>;

    inline render_config_ptr make_render_config(const RenderConfig& o)
    {
      dpdf_render_config_t* raw = nullptr;
      dpdf_error_t* err = nullptr;
      check(dpdf_render_config_create(&raw, &err), err);
      render_config_ptr c(raw, &dpdf_render_config_release);
      if(o.scale) { check(dpdf_render_config_set_scale(raw, *o.scale, &err), err); }
      check(dpdf_render_config_set_canvas_size(raw, o.canvas_width, o.canvas_height, &err), err);
      if(o.crop) { check(dpdf_render_config_set_crop(raw, o.crop->x0, o.crop->y0, o.crop->x1, o.crop->y1, &err), err); }
      check(dpdf_render_config_set_format(raw, static_cast<std::int32_t>(o.format), &err), err);
      check(dpdf_render_config_set_render_text(raw, o.render_text, &err), err);
      check(dpdf_render_config_set_render_shapes(raw, o.render_shapes, &err), err);
      check(dpdf_render_config_set_render_shadings(raw, o.render_shadings, &err), err);
      check(dpdf_render_config_set_render_non_rect_clip_masks(raw, o.render_non_rect_clip_masks, &err), err);
      check(dpdf_render_config_set_render_soft_masks(raw, o.render_soft_masks, &err), err);
      check(dpdf_render_config_set_min_stroke_width(raw, o.min_stroke_width, &err), err);
      check(dpdf_render_config_set_resolve_fonts(raw, o.resolve_fonts, &err), err);
      check(dpdf_render_config_set_use_embedded_fonts(raw, o.use_embedded_fonts, &err), err);
      check(dpdf_render_config_set_font_similarity_cutoff(raw, o.font_similarity_cutoff, &err), err);
      check(dpdf_render_config_set_fit_glyph_bbox_to_target(raw, o.fit_glyph_bbox_to_target, &err), err);
      check(dpdf_render_config_set_draw_text_bbox(raw, o.draw_text_bbox, &err), err);
      check(dpdf_render_config_set_draw_text_basepoint(raw, o.draw_text_basepoint, &err), err);
      check(dpdf_render_config_set_display_widgets(raw, o.display_widgets, &err), err);
      check(dpdf_render_config_set_color_widgets(raw, o.color_widgets[0], o.color_widgets[1], o.color_widgets[2], &err),
            err);
      check(dpdf_render_config_set_glyph_bbox_cache_capacity(raw, o.glyph_bbox_cache_capacity, &err), err);
      return c;
    }
  }

  // ---- encoded image ---------------------------------------------------------

  // What EncodedImage::bytes() are (spec §9).
  enum class ImageFormat : std::int32_t
  {
    jpeg = DPDF_IMAGE_FORMAT_JPEG,
    jpx = DPDF_IMAGE_FORMAT_JPX,
    jbig2 = DPDF_IMAGE_FORMAT_JBIG2,
    ccitt = DPDF_IMAGE_FORMAT_CCITT,
    raw = DPDF_IMAGE_FORMAT_RAW,
  };

  enum class ColorModel : std::int32_t
  {
    gray = DPDF_COLOR_MODEL_GRAY,
    rgb = DPDF_COLOR_MODEL_RGB,
    cmyk = DPDF_COLOR_MODEL_CMYK,
    bilevel = DPDF_COLOR_MODEL_BILEVEL,
    other = DPDF_COLOR_MODEL_OTHER,
  };

  // One image placement's bytes (Page::encoded_image); independent of its page.
  class EncodedImage : public EncodedImageHandle
  {
  public:
    using EncodedImageHandle::EncodedImageHandle;

    ImageFormat format() const;
    ColorModel color_model() const;
    int width() const;
    int height() const;
    int bits_per_component() const;
    Rect box() const; // the placement, as the IMAGES row's x0 ... y1
    // The resource name the page draws the image under (4f.1).
    std::string name() const;

    // An owning, contiguous view of the bytes; as_span() gives a std::span.
    Column<std::uint8_t> bytes() const;

  private:
    struct layout
    {
      std::int32_t format = 0, color_model = 0, width = 0, height = 0, bits_per_component = 0;
      Rect box;
    };
    layout info() const;
  };

  inline ImageFormat EncodedImage::format() const
  {
    return static_cast<ImageFormat>(info().format);
  }

  inline ColorModel EncodedImage::color_model() const
  {
    return static_cast<ColorModel>(info().color_model);
  }

  inline int EncodedImage::width() const
  {
    return info().width;
  }

  inline int EncodedImage::height() const
  {
    return info().height;
  }

  inline int EncodedImage::bits_per_component() const
  {
    return info().bits_per_component;
  }

  inline Rect EncodedImage::box() const
  {
    return info().box;
  }

  inline std::string EncodedImage::name() const
  {
    dpdf_span_t span{};
    detail::check(dpdf_encoded_image_name(get(), &span));
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline Column<std::uint8_t> EncodedImage::bytes() const
  {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    detail::check(dpdf_encoded_image_bytes(get(), &data, &size));
    return Column<std::uint8_t>(share(), {data, static_cast<std::int64_t>(size), 1, DPDF_DTYPE_U8, 0});
  }

  inline auto EncodedImage::info() const -> layout
  {
    layout l;
    detail::check(dpdf_encoded_image_info(get(), &l.format, &l.color_model, &l.width, &l.height,
                                          &l.bits_per_component, &l.box.x0, &l.box.y0, &l.box.x1, &l.box.y1));
    return l;
  }

  // The page boxes in the page frame (the crop box reads 0 0 width height on a crop-box decode), the page
  // frame's size, the applied /Rotate (0, 90, 180, 270) and /UserUnit (spec §7).
  struct Geometry
  {
    Rect media, crop, bleed, trim, art;
    double width = 0, height = 0;
    int rotation = 0;
    double user_unit = 1;
  };

  class Page : public PageHandle
  {
  public:
    using PageHandle::PageHandle;

    int number() const;

    bool is_renderable() const;

    Geometry geometry() const;

    CellTable cells(CellKind kind) const;
    ShapeTable shapes() const;
    ImageTable images() const;
    WidgetTable widgets() const;
    LinkTable hyperlinks() const;
    AnnotationTable annotations() const;
    TimingTable timings() const;

    // One per IMAGES row, bytes built on the call; needs DecodeOptions::keep_image_bytes.
    std::vector<EncodedImage> encoded_images() const;

    EncodedImage encoded_image(std::size_t index) const;

    // IMAGES row `index` decoded now at its stored resolution, RGBA with straight alpha; nothing is cached. The
    // count is images().size(), not encoded_images(), which needs keep_image_bytes.
    Image decoded_image(std::size_t index) const;

    Image render(double scale) const;

    // The eager image when its canvas size and every option match `config`, else a render.
    Image render(const RenderConfig& config) const;

    // render(crop=rect) at `scale` with the page's eager options, `rect` in the page frame; at a scale other than
    // the eager one the page is rendered once into the page's one slot, which later crops at that scale reuse
    // (spec §7).
    Image crop(const Rect& rect, double scale) const;

    // Frees crop()'s slot; images already cut stay.
    void release_render_cache() const;

    bool intersects(const Rect& box, ContentMask mask) const;

    // A copy of the page's text (the C ABI builds it once per mode).
    std::string text(TextMode mode = TextMode::plain) const;

    BoxTable shape_lines(const ShapeLineOptions& options = {}) const;

    BoxTable connected_shape_bounds(double tolerance = 0) const;

    // A rect of PDF user space in this page's page frame (the frame it was decoded with), ordered; a point is
    // a rect with x0 == x1, y0 == y1 (spec §7).
    Rect from_user_space(const Rect& r) const;
    std::pair<double, double> from_user_space(double x, double y) const;
    // A page frame rect back in PDF user space, ordered; the inverse of from_user_space.
    Rect to_user_space(const Rect& r) const;
    std::pair<double, double> to_user_space(double x, double y) const;

  private:
    template<typename F>
    Rect map(F f, const Rect& r) const;

    dpdf_table_t* table(std::int32_t kind) const;
  };

  inline int Page::number() const
  {
    std::int32_t n = 0;
    detail::check(dpdf_page_number(get(), &n));
    return n;
  }

  inline bool Page::is_renderable() const
  {
    bool renderable = false;
    detail::check(dpdf_page_is_renderable(get(), &renderable));
    return renderable;
  }

  inline Geometry Page::geometry() const
  {
    Geometry g;
    const std::pair<std::int32_t, Rect*> boxes[] = {{DPDF_BOX_MEDIA, &g.media}, {DPDF_BOX_CROP, &g.crop},
                                                    {DPDF_BOX_BLEED, &g.bleed}, {DPDF_BOX_TRIM, &g.trim},
                                                    {DPDF_BOX_ART, &g.art}};
    for(const auto& [box, rect] : boxes)
      {
        dpdf_error_t* err = nullptr;
        detail::check(dpdf_page_box(get(), box, &rect->x0, &rect->y0, &rect->x1, &rect->y1, &err), err);
      }
    std::int32_t rotation = 0;
    detail::check(dpdf_page_size(get(), &g.width, &g.height));
    detail::check(dpdf_page_rotation(get(), &rotation));
    detail::check(dpdf_page_user_unit(get(), &g.user_unit));
    g.rotation = rotation;
    return g;
  }

  inline CellTable Page::cells(CellKind kind) const
  {
    return CellTable(table(static_cast<std::int32_t>(kind)));
  }

  inline ShapeTable Page::shapes() const
  {
    return ShapeTable(table(DPDF_TABLE_SHAPES));
  }

  inline ImageTable Page::images() const
  {
    return ImageTable(table(DPDF_TABLE_IMAGES));
  }

  inline WidgetTable Page::widgets() const
  {
    return WidgetTable(table(DPDF_TABLE_WIDGETS));
  }

  inline LinkTable Page::hyperlinks() const
  {
    return LinkTable(table(DPDF_TABLE_HYPERLINKS));
  }

  inline AnnotationTable Page::annotations() const
  {
    return AnnotationTable(table(DPDF_TABLE_ANNOTATIONS));
  }

  inline TimingTable Page::timings() const
  {
    return TimingTable(table(DPDF_TABLE_TIMINGS));
  }

  inline std::vector<EncodedImage> Page::encoded_images() const
  {
    std::size_t n = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_encoded_image_count(get(), &n, &err), err);
    std::vector<EncodedImage> images;
    images.reserve(n);
    for(std::size_t i = 0; i < n; ++i) { images.push_back(encoded_image(i)); }
    return images;
  }

  inline EncodedImage Page::encoded_image(std::size_t index) const
  {
    dpdf_encoded_image_t* image = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_encoded_image(get(), index, &image, &err), err);
    return EncodedImage(image);
  }

  inline Image Page::decoded_image(std::size_t index) const
  {
    dpdf_image_t* image = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_decoded_image(get(), index, &image, &err), err);
    return Image(image);
  }

  inline Image Page::render(double scale) const
  {
    dpdf_image_t* image = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_render(get(), scale, &image, &err), err);
    return Image(image);
  }

  inline Image Page::render(const RenderConfig& config) const
  {
    const auto c = detail::make_render_config(config);
    dpdf_image_t* image = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_render_with_config(get(), c.get(), &image, &err), err);
    return Image(image);
  }

  inline Image Page::crop(const Rect& rect, double scale) const
  {
    dpdf_image_t* image = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_crop(get(), rect.x0, rect.y0, rect.x1, rect.y1, scale, &image, &err), err);
    return Image(image);
  }

  inline void Page::release_render_cache() const
  {
    dpdf_page_release_render_cache(get());
  }

  inline bool Page::intersects(const Rect& box, ContentMask mask) const
  {
    bool hit = false;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_intersects(get(), box.x0, box.y0, box.x1, box.y1,
                                       static_cast<std::uint32_t>(mask), &hit, &err), err);
    return hit;
  }

  inline std::string Page::text(TextMode mode) const
  {
    dpdf_span_t span{};
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_text(get(), static_cast<std::int32_t>(mode), &span, &err), err);
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline BoxTable Page::shape_lines(const ShapeLineOptions& options) const
  {
    dpdf_table_t* t = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_shape_lines(get(), options.horizontal, options.vertical, options.tolerance, &t, &err),
                  err);
    return BoxTable(t);
  }

  inline BoxTable Page::connected_shape_bounds(double tolerance) const
  {
    dpdf_table_t* t = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_connected_shape_bounds(get(), tolerance, &t, &err), err);
    return BoxTable(t);
  }

  inline Rect Page::from_user_space(const Rect& r) const
  {
    return map(dpdf_page_from_user_space, r);
  }

  inline std::pair<double, double> Page::from_user_space(double x, double y) const
  {
    const Rect r = from_user_space(Rect{x, y, x, y});
    return {r.x0, r.y0};
  }

  inline Rect Page::to_user_space(const Rect& r) const
  {
    return map(dpdf_page_to_user_space, r);
  }

  inline std::pair<double, double> Page::to_user_space(double x, double y) const
  {
    const Rect r = to_user_space(Rect{x, y, x, y});
    return {r.x0, r.y0};
  }

  template<typename F>
  Rect Page::map(F f, const Rect& r) const
  {
    Rect out;
    dpdf_error_t* err = nullptr;
    detail::check(f(get(), r.x0, r.y0, r.x1, r.y1, &out.x0, &out.y0, &out.x1, &out.y1, &err), err);
    return out;
  }

  inline dpdf_table_t* Page::table(std::int32_t kind) const
  {
    dpdf_table_t* t = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_table(get(), kind, &t, &err), err);
    return t;
  }

  // ---- document info -------------------------------------------------------

  // How an encrypted document's streams, strings and embedded files are encrypted.
  enum class EncryptionMethod : std::int32_t
  {
    none = DPDF_CRYPT_NONE,
    rc4 = DPDF_CRYPT_RC4,
    aes = DPDF_CRYPT_AES,
    aesv3 = DPDF_CRYPT_AESV3,
    unknown = DPDF_CRYPT_UNKNOWN,
  };

  // The /Encrypt parameters as stored (b9); all zero and `none` when not encrypted.
  struct Encryption
  {
    bool encrypted = false;
    std::int32_t revision = 0;    // /R
    std::int32_t version = 0;     // /V
    std::int32_t permissions = 0; // /P, the raw signed flag word
    EncryptionMethod stream_method = EncryptionMethod::none;
    EncryptionMethod string_method = EncryptionMethod::none;
    EncryptionMethod file_method = EncryptionMethod::none;
  };

  // Parser::document_info(): a snapshot built on the call; it outlives the document and parser.
  class DocumentInfo : public DocumentInfoHandle
  {
  public:
    using DocumentInfoHandle::DocumentInfoHandle;

    // The catalog's /Lang (a copy), or none.
    std::optional<std::string> language() const;

    // The raw XMP packet as an owning, contiguous view, or none.
    std::optional<Column<std::uint8_t>> xmp() const;

    // The XMP packet as UTF-8 text (4f.1: BOM, XML declaration, else UTF-8; invalid bytes read as U+FFFD), or none.
    std::optional<std::string> xmp_text() const;

    bool marked() const;

    // The header's version ("1.7").
    std::string pdf_version() const;

    int extension_level() const;

    Encryption encryption() const;

    // The label of 1-based page `page` (a copy); InvalidArgumentError outside 1..page count.
    std::string page_label(int page) const;

    // The catalog's /PageLayout and /PageMode names ("/OneColumn"), or none.
    std::optional<std::string> page_layout() const;
    std::optional<std::string> page_mode() const;
    // /ViewerPreferences as JSON text, or none.
    std::optional<std::string> viewer_preferences() const;
    // The structure tree as JSON text in the legacy get_structure shape (5b.1), or none.
    std::optional<std::string> structure_tree() const;

    OutlineTable outline() const;
    InfoTable info() const;
    NamedDestinationTable named_destinations() const;
    OpenDestinationTable open_destination() const;
    AttachmentTable attachments() const;
    ScriptTable scripts() const;

  private:
    dpdf_table_t* table(std::int32_t kind) const;

    std::optional<std::string> text(dpdf_status (*read)(const dpdf_document_info_t*, bool*, dpdf_span_t*)) const;
  };

  inline std::optional<std::string> DocumentInfo::language() const
  {
    bool has = false;
    dpdf_span_t span{};
    detail::check(dpdf_document_info_language(get(), &has, &span));
    if(not has) { return std::nullopt; }
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline std::optional<Column<std::uint8_t>> DocumentInfo::xmp() const
  {
    bool has = false;
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    detail::check(dpdf_document_info_xmp(get(), &has, &data, &size));
    if(not has) { return std::nullopt; }
    return Column<std::uint8_t>(share(), {data, static_cast<std::int64_t>(size), 1, DPDF_DTYPE_U8, 0});
  }

  inline std::optional<std::string> DocumentInfo::xmp_text() const
  {
    bool has = false;
    dpdf_span_t span{};
    detail::check(dpdf_document_info_xmp_text(get(), &has, &span));
    if(not has) { return std::nullopt; }
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline bool DocumentInfo::marked() const
  {
    bool marked = false;
    detail::check(dpdf_document_info_marked(get(), &marked));
    return marked;
  }

  inline std::string DocumentInfo::pdf_version() const
  {
    dpdf_span_t span{};
    std::int32_t level = 0;
    detail::check(dpdf_document_info_version(get(), &span, &level));
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline int DocumentInfo::extension_level() const
  {
    dpdf_span_t span{};
    std::int32_t level = 0;
    detail::check(dpdf_document_info_version(get(), &span, &level));
    return level;
  }

  inline Encryption DocumentInfo::encryption() const
  {
    Encryption e;
    std::int32_t methods[3] = {};
    detail::check(dpdf_document_info_encryption(get(), &e.encrypted, &e.revision, &e.version, &e.permissions,
                                                &methods[0], &methods[1], &methods[2]));
    e.stream_method = EncryptionMethod(methods[0]);
    e.string_method = EncryptionMethod(methods[1]);
    e.file_method = EncryptionMethod(methods[2]);
    return e;
  }

  inline std::string DocumentInfo::page_label(int page) const
  {
    dpdf_span_t span{};
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_document_info_page_label(get(), page, &span, &err), err);
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  inline std::optional<std::string> DocumentInfo::page_layout() const
  {
    return text(dpdf_document_info_page_layout);
  }

  inline std::optional<std::string> DocumentInfo::page_mode() const
  {
    return text(dpdf_document_info_page_mode);
  }

  inline std::optional<std::string> DocumentInfo::viewer_preferences() const
  {
    return text(dpdf_document_info_viewer_preferences);
  }

  inline std::optional<std::string> DocumentInfo::structure_tree() const
  {
    return text(dpdf_document_info_structure_tree);
  }

  inline OutlineTable DocumentInfo::outline() const
  {
    return OutlineTable(table(DPDF_TABLE_OUTLINE));
  }

  inline InfoTable DocumentInfo::info() const
  {
    return InfoTable(table(DPDF_TABLE_INFO));
  }

  inline NamedDestinationTable DocumentInfo::named_destinations() const
  {
    return NamedDestinationTable(table(DPDF_TABLE_NAMED_DESTINATIONS));
  }

  inline OpenDestinationTable DocumentInfo::open_destination() const
  {
    return OpenDestinationTable(table(DPDF_TABLE_OPEN_DESTINATION));
  }

  inline AttachmentTable DocumentInfo::attachments() const
  {
    return AttachmentTable(table(DPDF_TABLE_ATTACHMENTS));
  }

  inline ScriptTable DocumentInfo::scripts() const
  {
    return ScriptTable(table(DPDF_TABLE_SCRIPTS));
  }

  inline dpdf_table_t* DocumentInfo::table(std::int32_t kind) const
  {
    dpdf_table_t* t = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_document_info_table(get(), kind, &t, &err), err);
    return t;
  }

  inline std::optional<std::string>
  DocumentInfo::text(dpdf_status (*read)(const dpdf_document_info_t*, bool*, dpdf_span_t*)) const
  {
    bool has = false;
    dpdf_span_t span{};
    detail::check(read(get(), &has, &span));
    if(not has) { return std::nullopt; }
    return std::string(static_cast<const char*>(span.data), static_cast<std::size_t>(span.length));
  }

  // ---- source --------------------------------------------------------------

  // The output encryption algorithms (4f.1), by the security revision they write.
  enum class EncryptionAlgorithm : std::int32_t
  {
    rc4_40 = DPDF_ENCRYPT_RC4_40,         // R2
    rc4_128 = DPDF_ENCRYPT_RC4_128,       // R3
    aes_128 = DPDF_ENCRYPT_AES_128,       // R4
    aes_256_r5 = DPDF_ENCRYPT_AES_256_R5, // R5 (deprecated)
    aes_256 = DPDF_ENCRYPT_AES_256,       // R6
  };

  // A password (4f.1, spec §4): UTF-8 text, prepared when the source is made (SASLprep, then Latin-1, then the
  // raw UTF-8, each tried by every consumer only after a wrong password; not UTF-8: InvalidArgumentError), or
  // bytes, used as given.
  class Password
  {
  public:
    static Password text(std::string utf8);
    static Password bytes(std::span<const std::byte> data);

    bool is_text() const;
    const std::string& value() const;

  private:
    Password(std::int32_t kind, std::string value);
    friend class Source;
    friend class PdfEditor;
    const std::uint8_t* data() const;

    std::int32_t kind_;
    std::string value_;
  };

  inline Password Password::text(std::string utf8)
  {
    return Password(DPDF_PASSWORD_TEXT, std::move(utf8));
  }

  inline Password Password::bytes(std::span<const std::byte> data)
  {
    return Password(DPDF_PASSWORD_BYTES, std::string(reinterpret_cast<const char*>(data.data()), data.size()));
  }

  inline bool Password::is_text() const
  {
    return kind_ == DPDF_PASSWORD_TEXT;
  }

  inline const std::string& Password::value() const
  {
    return value_;
  }

  inline Password::Password(std::int32_t kind, std::string value) : kind_(kind), value_(std::move(value))
  {
  }

  inline const std::uint8_t* Password::data() const
  {
    return reinterpret_cast<const std::uint8_t*>(value_.data());
  }

  class Source : public SourceHandle
  {
  public:
    using SourceHandle::SourceHandle;

    // The file is read once, now. password: none, or either kind (4f.1); a NUL byte in it, or in the path, is
    // InvalidArgumentError (L117: never cut there).
    static Source from_file(const std::string& utf8_path, const std::optional<Password>& password = std::nullopt);

    // The bytes are copied once, now; password as from_file's.
    static Source from_bytes(std::span<const std::byte> bytes, const std::optional<Password>& password = std::nullopt);

    // The bytes, contiguous; the column retains the source.
    Column<std::uint8_t> bytes() const;

  private:
    friend class Parser;
    friend class PdfEditor;
    friend int page_count(const Source&);
    dpdf_source_t* c_handle() const;
    bool has_password() const;
    // A load error, with password_supplied for PasswordError.
    [[noreturn]] void throw_load_error(dpdf_status status, dpdf_error_t* err) const;
  };

  inline Source Source::from_file(const std::string& utf8_path, const std::optional<Password>& password)
  {
    detail::require_abi();
    if(utf8_path.find('\0') != std::string::npos) { throw InvalidArgumentError("the path holds a NUL byte"); }
    dpdf_source_t* s = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_source_from_file(utf8_path.c_str(), password ? password->kind_ : 0,
                                        password ? password->data() : nullptr, password ? password->value_.size() : 0,
                                        &s, &err),
                  err);
    return Source(s);
  }

  inline Source Source::from_bytes(std::span<const std::byte> bytes, const std::optional<Password>& password)
  {
    detail::require_abi();
    dpdf_source_t* s = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_source_from_bytes(bytes.data(), bytes.size(), password ? password->kind_ : 0,
                                         password ? password->data() : nullptr, password ? password->value_.size() : 0,
                                         &s, &err),
                  err);
    return Source(s);
  }

  inline Column<std::uint8_t> Source::bytes() const
  {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    detail::check(dpdf_source_bytes(get(), &data, &size));
    return Column<std::uint8_t>(share(), {data, static_cast<std::int64_t>(size), 1, DPDF_DTYPE_U8, 0});
  }

  inline dpdf_source_t* Source::c_handle() const
  {
    return get();
  }

  inline bool Source::has_password() const
  {
    bool has = false;
    detail::check(dpdf_source_has_password(get(), &has));
    return has;
  }

  inline void Source::throw_load_error(dpdf_status status, dpdf_error_t* err) const
  {
    detail::throw_error(detail::take_error(status, err), has_password());
  }

  // The page count without loading the source into a parser; load errors as Parser::load.
  inline int page_count(const Source& source)
  {
    std::int32_t n = 0;
    dpdf_error_t* err = nullptr;
    const dpdf_status status = dpdf_page_count(source.c_handle(), &n, &err);
    if(status != DPDF_OK) { source.throw_load_error(status, err); }
    return n;
  }

  // ---- run -----------------------------------------------------------------

  enum class DocumentId : std::uint64_t
  {
  };

  // One result of a run: a page, or the error of one page (the run continues).
  class PageResult
  {
  public:
    PageResult(DocumentId document, int page_number, Page page);
    PageResult(DocumentId document, int page_number, Error error);

    explicit operator bool() const noexcept;
    DocumentId document() const noexcept;
    int page_number() const noexcept; // 1-based
    // Throws the page's error, as its category's type, for a failed page. Both return a copy (a retain), so
    // `const Page& p = run.next()->page();` is safe: a reference into the temporary result would dangle (ICPP1).
    Page page() const;
    std::optional<Error> error() const;

  private:
    DocumentId document_;
    int page_number_;
    Page page_;
    std::optional<Error> error_;
  };

  inline PageResult::PageResult(DocumentId document, int page_number, Page page):
    document_(document), page_number_(page_number), page_(std::move(page))
  {
  }

  inline PageResult::PageResult(DocumentId document, int page_number, Error error):
    document_(document), page_number_(page_number), error_(std::move(error))
  {
  }

  inline PageResult::operator bool() const noexcept
  {
    return not error_;
  }

  inline DocumentId PageResult::document() const noexcept
  {
    return document_;
  }

  inline int PageResult::page_number() const noexcept
  {
    return page_number_;
  }

  inline Page PageResult::page() const
  {
    if(error_) { detail::throw_error(*error_); }
    return page_;
  }

  inline std::optional<Error> PageResult::error() const
  {
    return error_;
  }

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

    std::int64_t total() const;

    // Blocks for the next result; nullopt once the run is done or cancelled (A4). A fatal run
    // throws FatalError.
    std::optional<PageResult> next();

    // From any thread, also while another thread is inside next(): undelivered pages are
    // dropped, pages already being decoded finish and are discarded, next() returns nullopt.
    // A no-op on a finished run.
    void cancel();

    // As cancel(), for one document; the run goes on with the others.
    void cancel_document(DocumentId doc);

    class iterator
    {
    public:
      using iterator_category = std::input_iterator_tag;
      using value_type = PageResult;
      using difference_type = std::ptrdiff_t;

      iterator() = default;
      explicit iterator(Run* run);

      const PageResult& operator*() const;
      const PageResult* operator->() const;
      iterator& operator++();
      void operator++(int);
      friend bool operator==(const iterator& a, const iterator& b) { return a.run_ == b.run_; }

    private:
      Run* run_ = nullptr;
      std::optional<PageResult> current_;
    };

    iterator begin() &;
    iterator begin() && = delete; // the iterator points at this run
    iterator end();
  };

  inline std::int64_t Run::total() const
  {
    std::int64_t n = 0;
    detail::check(dpdf_run_total(get(), &n));
    return n;
  }

  inline std::optional<PageResult> Run::next()
  {
    std::int32_t state = 0, page_number = 0;
    std::uint64_t doc = 0;
    dpdf_page_t* page = nullptr;
    dpdf_error_t* err = nullptr;
    // not detail::check: a page error comes with status OK and *err set
    const dpdf_status status = dpdf_run_next(get(), &state, &doc, &page_number, &page, &err);
    if(status != DPDF_OK) { detail::throw_error(detail::take_error(status, err)); }
    switch(state)
      {
      case DPDF_RUN_PAGE: return PageResult(DocumentId(doc), page_number, Page(page));
      case DPDF_RUN_PAGE_ERROR:
        return PageResult(DocumentId(doc), page_number, detail::take_error(DPDF_ERR_UNKNOWN, err));
      case DPDF_RUN_DONE:
      case DPDF_RUN_CANCELLED: return std::nullopt;
      default: throw InternalError("unknown run state " + std::to_string(state));
      }
  }

  inline void Run::cancel()
  {
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_run_cancel(get(), &err), err);
  }

  inline void Run::cancel_document(DocumentId doc)
  {
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_run_cancel_document(get(), static_cast<std::uint64_t>(doc), &err), err);
  }

  inline Run::iterator::iterator(Run* run) : run_(run)
  {
    ++*this;
  }

  inline const PageResult& Run::iterator::operator*() const
  {
    return *current_;
  }

  inline const PageResult* Run::iterator::operator->() const
  {
    return &*current_;
  }

  inline auto Run::iterator::operator++() -> iterator&
  {
    current_ = run_->next();
    if(not current_) { run_ = nullptr; }
    return *this;
  }

  inline void Run::iterator::operator++(int)
  {
    ++*this;
  }

  inline auto Run::begin() & -> iterator
  {
    return iterator(this);
  }

  inline auto Run::end() -> iterator
  {
    return iterator();
  }

  // ---- parser --------------------------------------------------------------

  enum class PageBoundary : std::int32_t
  {
    crop = DPDF_BOX_CROP,
    media = DPDF_BOX_MEDIA,
  };

  // How a request's pages are decoded (spec §6.1); content switched off reads as MissingContentError.
  struct DecodeOptions
  {
    bool renderable = false; // keep what Page::render needs; needs keep_shapes, keep_bitmaps and one cell switch
    bool keep_shapes = true;
    bool keep_bitmaps = true;
    bool keep_clips = true;  // the cells' clip box, also without shapes
    bool keep_char_cells = true;
    bool create_word_cells = true;  // also Page::text(TextMode::layout)
    bool create_line_cells = true;  // also Page::text(TextMode::plain)
    bool keep_glyphs = false;       // GLYPH<...> instead of U+FFFD for an unmapped glyph
    bool char_normalization = true; // typographic dashes and the minus sign to '-'
    bool apply_actual_text = true;
    bool detect_occluded_text = true; // TextVisibility::occluded; needs keep_shapes or keep_clips
    bool remove_duplicate_cells = true;
    PageBoundary page_boundary = PageBoundary::crop;
    double min_visible_clip_extent = 1e-3; // a narrower clip path does not clip an image
    bool keep_image_bytes = false;         // Page::encoded_images
    // A page with more shape rows (subpaths) or image rows fails with OverLimitError; nullopt: no cap.
    std::optional<int> max_num_lines;
    std::optional<int> max_num_bitmaps;
    std::optional<RenderConfig> eager;     // rendered in the worker; needs renderable, no crop
  };

  // One document and a selection of its pages (1-based), decoded with `options`.
  class PageRequest
  {
  public:
    static PageRequest all(DocumentId doc, DecodeOptions options = {});
    // These pages, sorted and de-duplicated.
    static PageRequest pages(DocumentId doc, std::vector<std::int32_t> pages, DecodeOptions options = {});
    // first..last inclusive; a last beyond the document is clipped.
    static PageRequest range(DocumentId doc, int first, int last, DecodeOptions options = {});

    DocumentId document() const noexcept;

  private:
    friend class Parser;
    enum class kind { all, range, pages };
    PageRequest(DocumentId doc, kind k, int first, int last, std::vector<std::int32_t> pages, DecodeOptions options);

    DocumentId doc_;
    kind kind_;
    int first_, last_;
    std::vector<std::int32_t> pages_;
    DecodeOptions options_;
  };

  inline PageRequest PageRequest::all(DocumentId doc, DecodeOptions options)
  {
    return {doc, kind::all, 0, 0, {}, options};
  }

  inline PageRequest PageRequest::pages(DocumentId doc, std::vector<std::int32_t> pages, DecodeOptions options)
  {
    return {doc, kind::pages, 0, 0, std::move(pages), options};
  }

  inline PageRequest PageRequest::range(DocumentId doc, int first, int last, DecodeOptions options)
  {
    return {doc, kind::range, first, last, {}, options};
  }

  inline DocumentId PageRequest::document() const noexcept
  {
    return doc_;
  }

  inline PageRequest::PageRequest(DocumentId doc, kind k, int first, int last, std::vector<std::int32_t> pages,
                                  DecodeOptions options):
    doc_(doc), kind_(k), first_(first), last_(last), pages_(std::move(pages)), options_(options)
  {
  }

  struct ParserOptions
  {
    int threads = 4;                // ≥ 1
    int max_pending_results = 32;   // ≥ 1
    int release_native_memory_every_n_pages = 0; // ≥ 0; 0 off (spec §5)
  };

  // Move-only (plan §9.3). Destroying the last reference stops and joins the workers.
  class Parser : public ParserHandle
  {
  public:
    explicit Parser(const ParserOptions& options = {});
    Parser(Parser&&) noexcept = default;
    Parser& operator=(Parser&&) noexcept = default;
    Parser(const Parser&) = delete;
    Parser& operator=(const Parser&) = delete;

    DocumentId load(const Source& source);

    // Refused while a run's pages are outstanding; pages already returned stay valid.
    void unload(DocumentId doc);

    int page_count(DocumentId doc) const;

    // Built now, also during a run; no page is decoded (spec §5.1).
    DocumentInfo document_info(DocumentId doc) const;

    // One running run at a time; a new run detaches the previous, finished one.
    Run run(std::span<const PageRequest> requests);
    Run run(std::initializer_list<PageRequest> requests);

  private:
    friend class PdfEditor;
    static void set_options(dpdf_request_t* c, const DecodeOptions& o);

    static dpdf_parser_t* create(const ParserOptions& o);
  };

  inline Parser::Parser(const ParserOptions& options) : ParserHandle(create(options))
  {
  }

  inline DocumentId Parser::load(const Source& source)
  {
    std::uint64_t doc = 0;
    dpdf_error_t* err = nullptr;
    const dpdf_status status = dpdf_parser_load(get(), source.c_handle(), &doc, &err);
    if(status != DPDF_OK) { source.throw_load_error(status, err); }
    return DocumentId(doc);
  }

  inline void Parser::unload(DocumentId doc)
  {
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_parser_unload(get(), static_cast<std::uint64_t>(doc), &err), err);
  }

  inline int Parser::page_count(DocumentId doc) const
  {
    std::int32_t n = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_parser_page_count(get(), static_cast<std::uint64_t>(doc), &n, &err), err);
    return n;
  }

  inline DocumentInfo Parser::document_info(DocumentId doc) const
  {
    dpdf_document_info_t* info = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_parser_document_info(get(), static_cast<std::uint64_t>(doc), &info, &err), err);
    return DocumentInfo(info);
  }

  inline Run Parser::run(std::span<const PageRequest> requests)
  {
    using owned_request = std::unique_ptr<dpdf_request_t, void (*)(dpdf_request_t*)>;
    std::vector<owned_request> owned;
    std::vector<const dpdf_request_t*> handles;
    for(const PageRequest& q : requests)
      {
        dpdf_request_t* c = nullptr;
        dpdf_error_t* err = nullptr;
        detail::check(dpdf_request_create(static_cast<std::uint64_t>(q.doc_), &c, &err), err);
        owned.emplace_back(c, &dpdf_request_release);
        if(q.kind_ == PageRequest::kind::range) { detail::check(dpdf_request_set_range(c, q.first_, q.last_, &err), err); }
        if(q.kind_ == PageRequest::kind::pages)
          {
            detail::check(dpdf_request_set_pages(c, q.pages_.data(), q.pages_.size(), &err), err);
          }
        set_options(c, q.options_);
        handles.push_back(c);
      }
    dpdf_run_t* r = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_run_create(get(), handles.data(), handles.size(), &r, &err), err);
    return Run(r);
  }

  inline Run Parser::run(std::initializer_list<PageRequest> requests)
  {
    return run(std::span<const PageRequest>(requests.begin(), requests.size()));
  }

  inline void Parser::set_options(dpdf_request_t* c, const DecodeOptions& o)
  {
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_request_set_renderable(c, o.renderable, &err), err);
    detail::check(dpdf_request_set_keep_shapes(c, o.keep_shapes, &err), err);
    detail::check(dpdf_request_set_keep_bitmaps(c, o.keep_bitmaps, &err), err);
    detail::check(dpdf_request_set_keep_clips(c, o.keep_clips, &err), err);
    detail::check(dpdf_request_set_keep_char_cells(c, o.keep_char_cells, &err), err);
    detail::check(dpdf_request_set_create_word_cells(c, o.create_word_cells, &err), err);
    detail::check(dpdf_request_set_create_line_cells(c, o.create_line_cells, &err), err);
    detail::check(dpdf_request_set_keep_glyphs(c, o.keep_glyphs, &err), err);
    detail::check(dpdf_request_set_char_normalization(c, o.char_normalization, &err), err);
    detail::check(dpdf_request_set_apply_actual_text(c, o.apply_actual_text, &err), err);
    detail::check(dpdf_request_set_detect_occluded_text(c, o.detect_occluded_text, &err), err);
    detail::check(dpdf_request_set_remove_duplicate_cells(c, o.remove_duplicate_cells, &err), err);
    detail::check(dpdf_request_set_page_boundary(c, static_cast<std::int32_t>(o.page_boundary), &err), err);
    detail::check(dpdf_request_set_min_visible_clip_extent(c, o.min_visible_clip_extent, &err), err);
    detail::check(dpdf_request_set_keep_image_bytes(c, o.keep_image_bytes, &err), err);
    detail::check(dpdf_request_set_max_num_lines(c, o.max_num_lines.value_or(-1), &err), err);
    detail::check(dpdf_request_set_max_num_bitmaps(c, o.max_num_bitmaps.value_or(-1), &err), err);
    if(o.eager) { detail::check(dpdf_request_set_eager_render(c, detail::make_render_config(*o.eager).get(), &err), err); }
  }

  inline dpdf_parser_t* Parser::create(const ParserOptions& o)
  {
    detail::require_abi();
    dpdf_parser_t* p = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_parser_create(o.threads, o.max_pending_results, o.release_native_memory_every_n_pages, &p, &err), err);
    return p;
  }

  // ---- editor (spec §11) ------------------------------------------------------

  struct EditorOptions
  {
    bool strict = false;               // a file that needed repairs is DamagedError (F1)
    bool read_only = false;            // every edit is InvalidEditError (F7)
    bool preserve_page_labels = true;  // F6
  };

  // PdfEditor::append (4e.2), Python's keyword arguments.
  struct AppendOptions
  {
    std::optional<std::vector<int>> page_nos;   // 1-based in the source; nullopt: every page; empty: none
    std::optional<int> before_page_no;          // nullopt: after the last page, resolved under the editor's lock
    bool import_outline = true;
    std::optional<std::string> outline_item;    // a new top-level bookmark above the copied pages (F2)
  };

  // PdfEditor::overlay_page (4e.2).
  struct OverlayOptions
  {
    bool over = true;                          // false: under the page's content
    bool fit = false;                          // centred and scaled into the page (not with ctm)
    std::optional<std::array<double, 6>> ctm;  // the placement; nullopt: identity
    bool crop = false;                         // clipped to the source page's crop box (F3)
    bool expand = false;                       // the media box grows to hold it (F3)
  };

  // Python's PdfEditorPage (4e.2b): a view of an editor's page, taken by PdfEditor::get_page. It retains the
  // editor; every read is live and decodes nothing. Once the editor's page list changes (pages added after the
  // last change nothing), every read throws StaleHandleError.
  class PdfEditorPage : public PageViewHandle
  {
  public:
    using PageViewHandle::PageViewHandle;

    int page_no() const;
    // The page boxes as stored, in PDF user space.
    Rect mediabox() const;
    Rect cropbox() const;
    Rect bleedbox() const;
    Rect trimbox() const;
    Rect artbox() const;
    // Clockwise /Rotate: 0, 90, 180 or 270.
    int rotation() const;
    double user_unit() const;
    // JSON text: one object per annotation keyed by PDF name; "index" is its position in /Annots (as in
    // annotation_table()); a link into the document has "page" (1-based).
    std::string annotations() const;
    // The page's annotation table, read now (the rows of Page::annotations() on the same file).
    PdfEditorAnnotationTable annotation_table() const;

  private:
    friend class PdfEditor;
    Rect box(std::int32_t which) const;
  };

  inline int PdfEditorPage::page_no() const
  {
    std::int32_t n = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_page_no(get(), &n, &err), err);
    return n;
  }

  inline Rect PdfEditorPage::mediabox() const
  {
    return box(DPDF_BOX_MEDIA);
  }

  inline Rect PdfEditorPage::cropbox() const
  {
    return box(DPDF_BOX_CROP);
  }

  inline Rect PdfEditorPage::bleedbox() const
  {
    return box(DPDF_BOX_BLEED);
  }

  inline Rect PdfEditorPage::trimbox() const
  {
    return box(DPDF_BOX_TRIM);
  }

  inline Rect PdfEditorPage::artbox() const
  {
    return box(DPDF_BOX_ART);
  }

  inline int PdfEditorPage::rotation() const
  {
    std::int32_t r = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_rotation(get(), &r, &err), err);
    return r;
  }

  inline double PdfEditorPage::user_unit() const
  {
    double u = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_user_unit(get(), &u, &err), err);
    return u;
  }

  inline std::string PdfEditorPage::annotations() const
  {
    char* json = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_annotations(get(), &json, &err), err);
    std::unique_ptr<char, void (*)(char*)> owned(json, &dpdf_text_release);
    return std::string(json);
  }

  inline PdfEditorAnnotationTable PdfEditorPage::annotation_table() const
  {
    dpdf_table_t* t = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_annotation_table(get(), &t, &err), err);
    return PdfEditorAnnotationTable(t);
  }

  inline Rect PdfEditorPage::box(std::int32_t which) const
  {
    double b[4] = {};
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_page_view_box(get(), which, b, &err), err);
    return {b[0], b[1], b[2], b[3]};
  }

  // Move-only (plan §9.3). Calls from any thread are serialised by the editor's lock; a page, info,
  // source or written bytes it returned hold nothing of it. Its rects and points are in PDF user space (L197 (2)),
  // but info()'s destination points, which are in the page frame on the crop box (L202, Q73).
  class PdfEditor : public EditorHandle
  {
  public:
    // An empty document (Python's PdfEditor()); strict and read_only belong to an opened one.
    explicit PdfEditor(const EditorOptions& options = {});
    explicit PdfEditor(const Source& source, const EditorOptions& options = {});
    PdfEditor(PdfEditor&&) noexcept = default;
    PdfEditor& operator=(PdfEditor&&) noexcept = default;
    PdfEditor(const PdfEditor&) = delete;
    PdfEditor& operator=(const PdfEditor&) = delete;

    int page_count() const;

    // True once the editor works on its own copy (also after a refused first edit, B43).
    bool is_modified() const;

    // Page `page_no` (1-based) decoded now, under the editor's lock; no eager render.
    Page page(int page_no, const DecodeOptions& options = {}) const;

    DocumentInfo info() const;

    // The opened source while unmodified, else the written current state, with the password that opens it (the
    // output user password, L204 (5)): it loads as it is.
    Source source() const;

    // The document written as a complete PDF, contiguous, bytes only (L204 (5); an encrypted one needs its
    // password, or source()); the column retains the bytes.
    Column<std::uint8_t> to_bytes() const;

    // to_bytes()'s document written atomically to the file `utf8_path` (dpdf_editor_write_to_path): WriteError
    // leaves the target unchanged; an empty path or a NUL byte in it is InvalidArgumentError.
    void write_to_path(const std::string& utf8_path) const;

    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_output_options(bool compress_streams = true, ObjectStreams object_streams = ObjectStreams::preserve,
                            bool linearize = false);

    // Bounded JSON views (depth 1..32) of an object (number >= 1), the trailer and the catalog.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    std::string get_object(int object_id, int depth = 3) const;
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    std::string trailer(int depth = 2) const;
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    std::string root_object(int depth = 3) const;

    // ---- page edits (4e.2): today's Python PdfEditor names; page numbers are 1-based, resolved now ----

    void remove_page(int page_no, bool clean = false, bool detach_references = true);
    // to_page_no: the page's position afterwards.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void move_page(int page_no, int to_page_no);
    // Clockwise, a multiple of 90, added to the page's rotation; set_page_rotation sets it.
    void rotate_page(int page_no, int angle);
    void set_page_rotation(int page_no, int angle);
    // bounds: left, bottom, right, top.
    void set_page_box(int page_no, PageBox box, const Rect& bounds);
    void scale_page(int page_no, double sx, double sy);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void scale_page_to(int page_no, double width, double height);
    void transform_page(int page_no, const std::array<double, 6>& ctm);
    void transfer_page_rotation_to_content(int page_no);
    // Returns a view of the copy. before_page_no: nullopt is after the last page (C's 0, resolved under the
    // editor's lock).
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    PdfEditorPage duplicate_page(int page_no, std::optional<int> before_page_no = std::nullopt);
    PdfEditorPage insert_blank_page(int before_page_no, double width, double height);
    // A copy of a page of this or another editor (a stale view is StaleHandleError); returns a view of it.
    PdfEditorPage insert_page(const PdfEditorPage& page, int before_page_no = 1);
    PdfEditorPage add_page(const PdfEditorPage& page);
    // Latin text in a standard font, baseline at (x, y); color r, g, b in 0 … 1.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void draw_text(int page_no, const std::string& text, double x, double y, double size = 12,
                   StandardFont font = StandardFont::helvetica, const std::array<double, 3>& color = {0, 0, 0});

    // Copies pages of `source` (its own password) into this document.
    void append(const Source& source, const AppendOptions& options = {});

    // Draws the page of source_page (a view of this or another editor) on page page_no as vector content.
    void overlay_page(int page_no, const PdfEditorPage& source_page, const OverlayOptions& options = {});

    // ---- document edits, forms, annotations, attachments, scripts (4e.2b): today's Python names ----

    // /Info entries ("Title" or "/Title"); nullopt removes the entry.
    void add_metadata(const std::map<std::string, std::optional<std::string>>& infos);
    // The XMP packet's bytes; nullopt removes it.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_xmp_metadata(std::optional<std::span<const std::byte>> packet);
    // The packet as UTF-8 text, written in the encoding its XML declaration names (4f.1; Python's str form).
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_xmp_metadata_text(std::string_view text);
    // nullopt removes the entry.
    void set_page_layout(std::optional<PageLayout> layout);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_page_mode(std::optional<PageMode> mode);
    // nullopt removes the open action.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_open_destination(std::optional<int> page_no);
    // style nullopt: the prefix alone; start nullopt is 1.
    void set_page_label(int first_page_no, int last_page_no, std::optional<PageLabelStyle> style = std::nullopt,
                        const std::optional<std::string>& prefix = std::nullopt, std::optional<int> start = std::nullopt);
    void add_named_destination(const std::string& title, int page_no);
    // item_id: the OUTLINE table's object. parent nullopt: the top level; index (0-based among the new
    // siblings) nullopt: last.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void remove_outline_item(int item_id);
    void move_outline_item(int item_id, std::optional<int> parent = std::nullopt, std::optional<int> index = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void clear_outline();
    // Typed outline items (4f.2, L111); returns the new item's id, the last child of parent (nullopt: the top
    // level). A page_no of 0 is InvalidArgumentError.
    int add_outline_item(const OutlineItem& item, std::optional<int> parent = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void update_outline_item(int item_id, const OutlineChanges& changes);

    // Returns the number of fields set; a checkbox takes "true", "false" or a state.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    int update_form_field_values(const std::map<std::string, std::string>& fields, bool flatten = false);
    void set_need_appearances_writer(bool state = true);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void flatten_annotations();
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void remove_form_field(const std::string& name);
    // Linked contents pages made from the outline, before before_page_no (4f.2, b11; today's Python defaults);
    // returns views of them, none without an outline. max_depth: bookmarks deeper are left out.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    std::vector<PdfEditorPage> add_table_of_contents(int before_page_no = 1, const std::string& title = "Contents",
                                                     StandardFont font = StandardFont::helvetica, double size = 11,
                                                     std::optional<int> max_depth = std::nullopt,
                                                     const std::optional<PageSize>& page_size = std::nullopt);
    // One page per picture in one edit (4f.2, b12; Python's add_image after its decoding), before before_page_no
    // (nullopt: after the last page); returns views of them.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    std::vector<PdfEditorPage> add_images(const std::vector<Picture>& pictures,
                                          std::optional<int> before_page_no = std::nullopt,
                                          const std::optional<PageSize>& page_size = std::nullopt, double margin = 0,
                                          std::optional<double> dpi = std::nullopt);

    // New form fields (4f.2, L111), today's Python add_* methods and defaults; rect: left, bottom, right, top.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_text_field(int page_no, const std::string& name, const Rect& rect,
                        const std::optional<std::string>& value = std::nullopt, bool multiline = false,
                        double font_size = 12, bool read_only = false, bool required = false,
                        const std::optional<std::string>& tooltip = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_checkbox(int page_no, const std::string& name, const Rect& rect, bool checked = false,
                      bool read_only = false, bool required = false,
                      const std::optional<std::string>& tooltip = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_choice_field(int page_no, const std::string& name, const Rect& rect,
                          const std::vector<std::string>& options,
                          const std::optional<std::string>& value = std::nullopt, bool editable = false,
                          double font_size = 12, bool read_only = false, bool required = false,
                          const std::optional<std::string>& tooltip = std::nullopt);
    // buttons: each button's state and rectangle, in order (states distinct).
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_radio_group(int page_no, const std::string& name,
                         const std::vector<std::pair<std::string, Rect>>& buttons,
                         const std::optional<std::string>& selected = std::nullopt, bool read_only = false,
                         bool required = false, const std::optional<std::string>& tooltip = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_signature_field(int page_no, const std::string& name, const Rect& rect, bool required = false,
                             const std::optional<std::string>& tooltip = std::nullopt);
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void update_form_field(const std::string& name, const FieldChanges& changes);

    // A link over rect on page_no to page target_page_no of this document.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void add_link(int page_no, const Rect& rect, int target_page_no);
    // JSON dictionaries (4f.2, L111; docs/api/schemas/pdf-dictionary.v1.schema.json): a JSON object keyed by PDF
    // name, written as today's Python writes a dict (a "/" string is a name, except under a text key). Text that is
    // not such an object is InvalidArgumentError. nullopt removes the viewer preferences.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    void set_viewer_preferences(const std::optional<std::string>& json);
    // Adds the annotation ("/Subtype" and "/Rect" required) to page_no; returns it as JSON text, in the shape of
    // PdfEditorPage::annotations (F5).
    std::string add_annotation(int page_no, const std::string& json);
    // From every page; empty: all but form widgets. Returns the number removed.
    int remove_annotations(const std::vector<std::string>& subtypes = {});

    void add_attachment(const std::string& filename, std::span<const std::byte> data,
                        const std::optional<std::string>& description = std::nullopt,
                        const std::optional<std::string>& mime_type = std::nullopt);
    // False when there was none.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    bool remove_attachment(const std::string& name);
    std::vector<std::uint8_t> get_attachment(const std::string& name) const;

    void add_js(const std::string& javascript, const std::optional<std::string>& name = std::nullopt);
    // Returns the number of scripts and scripted actions removed.
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    int remove_javascript();

    // ---- output encryption (4f.1) ----

    // Everything written from now on is encrypted; the owner password defaults to the user password.
    // permissions: DPDF_PERMIT_* bits, what the user password allows.
    void encrypt(const Password& user_password, const std::optional<Password>& owner_password = std::nullopt,
                 EncryptionAlgorithm algorithm = EncryptionAlgorithm::aes_256, std::uint32_t permissions = DPDF_PERMIT_ALL);
    void remove_encryption();

    // ---- reads (4e.2b) ----

    // JSON text: the form fields by fully qualified name, "pages" 1-based.
    std::string get_fields() const;
    bool has_form() const;
    bool has_xfa() const;
    // PROVISIONAL: may change after the ABI freeze (spec §1.6).
    bool has_form_on_page(int page_no) const;

    // A view of page page_no as it is now (Python's get_page).
    PdfEditorPage get_page(int page_no) const;
    // Views of the pages showing the field `name` (fully qualified); no such field is InvalidArgumentError.
    std::vector<PdfEditorPage> get_pages_showing_field(const std::string& name) const;
    // The page number of a view of this editor; a view of another editor is InvalidArgumentError.
    int get_page_no(const PdfEditorPage& page) const;

  private:
    // A page number that may be absent: nullopt is C's 0 (an explicit 0 is out of range, as in Python).
    static std::pair<dpdf_page_size_name, const double*> page_size_args(const std::optional<PageSize>& page_size);
    template<typename F>
    std::vector<PdfEditorPage> new_pages(F&& call);
    // The C calls take C strings: a string argument with a NUL byte would be cut there (and a name would match
    // another field), so it is InvalidArgumentError (L132, as passwords and paths; Rust refuses it too).
    static const char* c_text(const std::string& text);
    static const char* c_text(const std::optional<std::string>& text);
    static std::vector<const char*> c_strings(const std::vector<std::string>& texts);
    static int absent(std::optional<int> page_no);

    bool flag(dpdf_status (*read)(const dpdf_editor_t*, bool*, dpdf_error_t**)) const;

    template<typename F>
    void edit(F&& call);

    template<typename F>
    PdfEditorPage new_page(F&& call);

    template<typename F>
    static std::string text(F&& call);

    static dpdf_editor_t* open(const Source& source, const EditorOptions& o);

    static dpdf_editor_t* create_empty(const EditorOptions& o);
  };

  inline PdfEditor::PdfEditor(const EditorOptions& options) : EditorHandle(create_empty(options))
  {
  }

  inline PdfEditor::PdfEditor(const Source& source, const EditorOptions& options) : EditorHandle(open(source, options))
  {
  }

  inline int PdfEditor::page_count() const
  {
    std::int32_t n = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_page_count(get(), &n, &err), err);
    return n;
  }

  inline bool PdfEditor::is_modified() const
  {
    bool modified = false;
    detail::check(dpdf_editor_is_modified(get(), &modified));
    return modified;
  }

  inline Page PdfEditor::page(int page_no, const DecodeOptions& options) const
  {
    dpdf_request_t* c = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_request_create(0, &c, &err), err); // the option carrier only (b4)
    std::unique_ptr<dpdf_request_t, void (*)(dpdf_request_t*)> owned(c, &dpdf_request_release);
    Parser::set_options(c, options);
    dpdf_page_t* page = nullptr;
    detail::check(dpdf_editor_page(get(), page_no, c, &page, &err), err);
    return Page(page);
  }

  inline DocumentInfo PdfEditor::info() const
  {
    dpdf_document_info_t* info = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_info(get(), &info, &err), err);
    return DocumentInfo(info);
  }

  inline Source PdfEditor::source() const
  {
    dpdf_source_t* s = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_source(get(), &s, &err), err);
    return Source(s);
  }

  inline Column<std::uint8_t> PdfEditor::to_bytes() const
  {
    dpdf_source_t* s = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_to_bytes(get(), &s, &err), err);
    return Source(s).bytes();
  }

  inline void PdfEditor::write_to_path(const std::string& utf8_path) const
  {
    if(utf8_path.find('\0') != std::string::npos)
      {
        throw InvalidArgumentError("the output path holds a NUL byte");
      }
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_write_to_path(get(), utf8_path.c_str(), &err), err);
  }

  inline void PdfEditor::set_output_options(bool compress_streams, ObjectStreams object_streams,
                          bool linearize)
  {
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_set_output_options(get(), compress_streams,
                                                  static_cast<dpdf_object_streams>(object_streams), linearize, &err),
                  err);
  }

  inline std::string PdfEditor::get_object(int object_id, int depth) const
  {
    return text([&](char** json, dpdf_error_t** err) { return dpdf_editor_get_object(get(), object_id, depth, json, err); });
  }

  inline std::string PdfEditor::trailer(int depth) const
  {
    return text([&](char** json, dpdf_error_t** err) { return dpdf_editor_trailer(get(), depth, json, err); });
  }

  inline std::string PdfEditor::root_object(int depth) const
  {
    return text([&](char** json, dpdf_error_t** err) { return dpdf_editor_root_object(get(), depth, json, err); });
  }

  inline void PdfEditor::remove_page(int page_no, bool clean, bool detach_references)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_page(get(), page_no, clean, detach_references, err); });
  }

  inline void PdfEditor::move_page(int page_no, int to_page_no)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_move_page(get(), page_no, to_page_no, err); });
  }

  inline void PdfEditor::rotate_page(int page_no, int angle)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_rotate_page(get(), page_no, angle, err); });
  }

  inline void PdfEditor::set_page_rotation(int page_no, int angle)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_page_rotation(get(), page_no, angle, err); });
  }

  inline void PdfEditor::set_page_box(int page_no, PageBox box, const Rect& bounds)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_set_page_box(get(), page_no, static_cast<dpdf_box>(box), bounds.x0, bounds.y0, bounds.x1,
                                      bounds.y1, err);
    });
  }

  inline void PdfEditor::scale_page(int page_no, double sx, double sy)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_scale_page(get(), page_no, sx, sy, err); });
  }

  inline void PdfEditor::scale_page_to(int page_no, double width, double height)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_scale_page_to(get(), page_no, width, height, err); });
  }

  inline void PdfEditor::transform_page(int page_no, const std::array<double, 6>& ctm)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_transform_page(get(), page_no, ctm.data(), err); });
  }

  inline void PdfEditor::transfer_page_rotation_to_content(int page_no)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_transfer_page_rotation_to_content(get(), page_no, err); });
  }

  inline PdfEditorPage PdfEditor::duplicate_page(int page_no, std::optional<int> before_page_no)
  {
    return new_page([&](dpdf_page_view_t** out, dpdf_error_t** err) {
      return dpdf_editor_duplicate_page(get(), page_no, absent(before_page_no), out, err);
    });
  }

  inline PdfEditorPage PdfEditor::insert_blank_page(int before_page_no, double width, double height)
  {
    return new_page([&](dpdf_page_view_t** out, dpdf_error_t** err) {
      return dpdf_editor_insert_blank_page(get(), before_page_no, width, height, out, err);
    });
  }

  inline PdfEditorPage PdfEditor::insert_page(const PdfEditorPage& page, int before_page_no)
  {
    return new_page([&](dpdf_page_view_t** out, dpdf_error_t** err) {
      return dpdf_editor_insert_page(get(), page.get(), before_page_no, out, err);
    });
  }

  inline PdfEditorPage PdfEditor::add_page(const PdfEditorPage& page)
  {
    return new_page([&](dpdf_page_view_t** out, dpdf_error_t** err) {
      return dpdf_editor_add_page(get(), page.get(), out, err);
    });
  }

  inline void PdfEditor::draw_text(int page_no, const std::string& text, double x, double y, double size,
                 StandardFont font, const std::array<double, 3>& color)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_draw_text(get(), page_no, c_text(text), x, y, size, static_cast<dpdf_standard_font>(font),
                                   color[0], color[1], color[2], err);
    });
  }

  inline void PdfEditor::append(const Source& source, const AppendOptions& options)
  {
    static constexpr std::int32_t none = 0; // an empty selection is not NULL (every page)
    std::vector<std::int32_t> numbers;
    if(options.page_nos) { numbers.assign(options.page_nos->begin(), options.page_nos->end()); }
    const std::int32_t* selection = not options.page_nos ? nullptr : numbers.empty() ? &none : numbers.data();
    dpdf_error_t* err = nullptr;
    const dpdf_status status = dpdf_editor_append(get(), source.c_handle(), selection, numbers.size(),
                                                  absent(options.before_page_no), options.import_outline,
                                                  c_text(options.outline_item), &err);
    if(status != DPDF_OK) { source.throw_load_error(status, err); } // password_supplied, as open
  }

  inline void PdfEditor::overlay_page(int page_no, const PdfEditorPage& source_page, const OverlayOptions& options)
  {
    edit([&](dpdf_error_t** err) {
      const std::uint32_t flags = (options.over ? 0u : DPDF_OVERLAY_UNDER) | (options.fit ? DPDF_OVERLAY_FIT : 0u) |
                                  (options.crop ? DPDF_OVERLAY_CROP : 0u) | (options.expand ? DPDF_OVERLAY_EXPAND : 0u);
      return dpdf_editor_overlay_page(get(), page_no, source_page.get(), flags,
                                      options.ctm ? options.ctm->data() : nullptr, err);
    });
  }

  inline void PdfEditor::add_metadata(const std::map<std::string, std::optional<std::string>>& infos)
  {
    std::vector<const char*> keys, values;
    for(const auto& [key, value] : infos)
      {
        keys.push_back(c_text(key));
        values.push_back(c_text(value));
      }
    edit([&](dpdf_error_t** err) { return dpdf_editor_add_metadata(get(), keys.data(), values.data(), keys.size(), err); });
  }

  inline void PdfEditor::set_xmp_metadata(std::optional<std::span<const std::byte>> packet)
  {
    static constexpr std::uint8_t none = 0; // an empty packet is not NULL (remove)
    const auto* data = packet ? (packet->empty() ? &none : reinterpret_cast<const std::uint8_t*>(packet->data())) : nullptr;
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_xmp_metadata(get(), data, packet ? packet->size() : 0, err); });
  }

  inline void PdfEditor::set_xmp_metadata_text(std::string_view text)
  {
    const char* data = text.data() != nullptr ? text.data() : "";
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_xmp_metadata_text(get(), data, text.size(), err); });
  }

  inline void PdfEditor::set_page_layout(std::optional<PageLayout> layout)
  {
    const auto value = layout ? static_cast<dpdf_page_layout>(*layout) : DPDF_PAGE_LAYOUT_NONE;
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_page_layout(get(), value, err); });
  }

  inline void PdfEditor::set_page_mode(std::optional<PageMode> mode)
  {
    const auto value = mode ? static_cast<dpdf_page_mode>(*mode) : DPDF_PAGE_MODE_NONE;
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_page_mode(get(), value, err); });
  }

  inline void PdfEditor::set_open_destination(std::optional<int> page_no)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_open_destination(get(), absent(page_no), err); });
  }

  inline void PdfEditor::set_page_label(int first_page_no, int last_page_no, std::optional<PageLabelStyle> style,
                      const std::optional<std::string>& prefix, std::optional<int> start)
  {
    const auto value = style ? static_cast<dpdf_label_style>(*style) : DPDF_LABEL_STYLE_NONE;
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_set_page_label(get(), first_page_no, last_page_no, value, c_text(prefix),
                                        start.value_or(1), err);
    });
  }

  inline void PdfEditor::add_named_destination(const std::string& title, int page_no)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_add_named_destination(get(), c_text(title), page_no, err); });
  }

  inline void PdfEditor::remove_outline_item(int item_id)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_outline_item(get(), item_id, err); });
  }

  inline void PdfEditor::move_outline_item(int item_id, std::optional<int> parent, std::optional<int> index)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_move_outline_item(get(), item_id, parent.value_or(0), index.value_or(-1), err);
    });
  }

  inline void PdfEditor::clear_outline()
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_clear_outline(get(), err); });
  }

  inline int PdfEditor::add_outline_item(const OutlineItem& item, std::optional<int> parent)
  {
    dpdf_outline_item_t c{};
    c.struct_size = sizeof c;
    c.fields = DPDF_OUTLINE_TITLE | DPDF_OUTLINE_PAGE | DPDF_OUTLINE_URL | DPDF_OUTLINE_LEFT | DPDF_OUTLINE_TOP
               | DPDF_OUTLINE_ZOOM | DPDF_OUTLINE_COLOR | DPDF_OUTLINE_BOLD | DPDF_OUTLINE_ITALIC | DPDF_OUTLINE_OPEN;
    c.title = c_text(item.title);
    c.page_no = absent(item.page_no);
    c.url_or_null = c_text(item.url);
    c.left_or_null = item.left ? &*item.left : nullptr;
    c.top_or_null = item.top ? &*item.top : nullptr;
    c.zoom_or_null = item.zoom ? &*item.zoom : nullptr;
    c.color_or_null = item.color ? item.color->data() : nullptr;
    c.bold = item.bold, c.italic = item.italic, c.is_open = item.is_open;
    std::int32_t id = 0;
    edit([&](dpdf_error_t** err) { return dpdf_editor_add_outline_item(get(), &c, parent.value_or(0), &id, err); });
    return id;
  }

  inline void PdfEditor::update_outline_item(int item_id, const OutlineChanges& changes)
  {
    dpdf_outline_item_t c{};
    c.struct_size = sizeof c;
    const auto mark = [&](const auto& member, std::uint32_t bit) {
      if(member) { c.fields |= bit; }
    };
    mark(changes.title, DPDF_OUTLINE_TITLE), mark(changes.page_no, DPDF_OUTLINE_PAGE);
    mark(changes.url, DPDF_OUTLINE_URL), mark(changes.left, DPDF_OUTLINE_LEFT), mark(changes.top, DPDF_OUTLINE_TOP);
    mark(changes.zoom, DPDF_OUTLINE_ZOOM), mark(changes.color, DPDF_OUTLINE_COLOR);
    mark(changes.bold, DPDF_OUTLINE_BOLD), mark(changes.italic, DPDF_OUTLINE_ITALIC);
    mark(changes.is_open, DPDF_OUTLINE_OPEN);
    if(changes.title) { c.title = c_text(*changes.title); }
    if(changes.page_no) { c.page_no = absent(*changes.page_no); }
    if(changes.url) { c.url_or_null = c_text(*changes.url); }
    if(changes.left and *changes.left) { c.left_or_null = &**changes.left; }
    if(changes.top and *changes.top) { c.top_or_null = &**changes.top; }
    if(changes.zoom and *changes.zoom) { c.zoom_or_null = &**changes.zoom; }
    if(changes.color and *changes.color) { c.color_or_null = (*changes.color)->data(); }
    c.bold = changes.bold.value_or(false), c.italic = changes.italic.value_or(false);
    c.is_open = changes.is_open.value_or(true);
    edit([&](dpdf_error_t** err) { return dpdf_editor_update_outline_item(get(), item_id, &c, err); });
  }

  inline int PdfEditor::update_form_field_values(const std::map<std::string, std::string>& fields, bool flatten)
  {
    std::vector<const char*> names, values;
    for(const auto& [name, value] : fields)
      {
        names.push_back(c_text(name));
        values.push_back(c_text(value));
      }
    std::int32_t n = 0;
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_update_form_field_values(get(), names.data(), values.data(), names.size(), flatten, &n, err);
    });
    return n;
  }

  inline void PdfEditor::set_need_appearances_writer(bool state)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_need_appearances_writer(get(), state, err); });
  }

  inline void PdfEditor::flatten_annotations()
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_flatten_annotations(get(), err); });
  }

  inline void PdfEditor::remove_form_field(const std::string& name)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_form_field(get(), c_text(name), err); });
  }

  inline std::vector<PdfEditorPage> PdfEditor::add_table_of_contents(int before_page_no, const std::string& title,
                                                   StandardFont font, double size,
                                                   std::optional<int> max_depth,
                                                   const std::optional<PageSize>& page_size)
  {
    const auto [name, dimensions] = page_size_args(page_size);
    const std::int32_t depth = max_depth.value_or(0);
    return new_pages([&](dpdf_page_view_t*** views, std::size_t* count, dpdf_error_t** err) {
      return dpdf_editor_add_table_of_contents(get(), before_page_no, c_text(title),
                                               static_cast<dpdf_standard_font>(font), size,
                                               max_depth ? &depth : nullptr, name, dimensions, views, count, err);
    });
  }

  inline std::vector<PdfEditorPage> PdfEditor::add_images(const std::vector<Picture>& pictures,
                                        std::optional<int> before_page_no,
                                        const std::optional<PageSize>& page_size, double margin,
                                        std::optional<double> dpi)
  {
    if(before_page_no == 0) { throw InvalidArgumentError("page number 0 out of range; pages start at 1"); }
    const auto [name, dimensions] = page_size_args(page_size);
    std::vector<dpdf_picture_t> c(pictures.size());
    for(std::size_t i = 0; i < pictures.size(); ++i)
      {
        const Picture& p = pictures[i];
        c[i] = dpdf_picture_t{sizeof(dpdf_picture_t), p.width, p.height, static_cast<dpdf_colorspace>(p.colorspace),
                              p.data.data(), p.data.size(), p.is_jpeg, p.invert,
                              p.alpha.empty() ? nullptr : p.alpha.data(), p.alpha.size(),
                              p.dpi ? p.dpi->data() : nullptr, p.rotate};
      }
    return new_pages([&](dpdf_page_view_t*** views, std::size_t* count, dpdf_error_t** err) {
      return dpdf_editor_add_images(get(), c.data(), c.size(), before_page_no.value_or(0), name, dimensions, margin,
                                    dpi ? &*dpi : nullptr, views, count, err);
    });
  }

  inline void PdfEditor::add_text_field(int page_no, const std::string& name, const Rect& rect,
                      const std::optional<std::string>& value, bool multiline,
                      double font_size, bool read_only, bool required,
                      const std::optional<std::string>& tooltip)
  {
    const double r[4] = {rect.x0, rect.y0, rect.x1, rect.y1};
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_text_field(get(), page_no, c_text(name), r, c_text(value), multiline, font_size,
                                        read_only, required, c_text(tooltip), err);
    });
  }

  inline void PdfEditor::add_checkbox(int page_no, const std::string& name, const Rect& rect, bool checked,
                    bool read_only, bool required,
                    const std::optional<std::string>& tooltip)
  {
    const double r[4] = {rect.x0, rect.y0, rect.x1, rect.y1};
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_checkbox(get(), page_no, c_text(name), r, checked, read_only, required,
                                      c_text(tooltip), err);
    });
  }

  inline void PdfEditor::add_choice_field(int page_no, const std::string& name, const Rect& rect,
                        const std::vector<std::string>& options,
                        const std::optional<std::string>& value, bool editable,
                        double font_size, bool read_only, bool required,
                        const std::optional<std::string>& tooltip)
  {
    const double r[4] = {rect.x0, rect.y0, rect.x1, rect.y1};
    const auto texts = c_strings(options);
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_choice_field(get(), page_no, c_text(name), r, texts.data(), texts.size(),
                                          c_text(value), editable, font_size, read_only, required, c_text(tooltip),
                                          err);
    });
  }

  inline void PdfEditor::add_radio_group(int page_no, const std::string& name,
                       const std::vector<std::pair<std::string, Rect>>& buttons,
                       const std::optional<std::string>& selected, bool read_only,
                       bool required, const std::optional<std::string>& tooltip)
  {
    std::vector<const char*> states;
    std::vector<double> rects;
    for(const auto& [state, rect] : buttons)
      {
        states.push_back(c_text(state));
        rects.insert(rects.end(), {rect.x0, rect.y0, rect.x1, rect.y1});
      }
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_radio_group(get(), page_no, c_text(name), states.data(), rects.data(), states.size(),
                                         c_text(selected), read_only, required, c_text(tooltip), err);
    });
  }

  inline void PdfEditor::add_signature_field(int page_no, const std::string& name, const Rect& rect, bool required,
                           const std::optional<std::string>& tooltip)
  {
    const double r[4] = {rect.x0, rect.y0, rect.x1, rect.y1};
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_signature_field(get(), page_no, c_text(name), r, required, c_text(tooltip), err);
    });
  }

  inline void PdfEditor::update_form_field(const std::string& name, const FieldChanges& changes)
  {
    dpdf_field_changes_t c{};
    c.struct_size = sizeof c;
    if(changes.new_name) { c.fields |= DPDF_FIELD_NAME, c.new_name = c_text(*changes.new_name); }
    if(changes.rect)
      {
        c.fields |= DPDF_FIELD_RECT;
        c.rect[0] = changes.rect->x0, c.rect[1] = changes.rect->y0, c.rect[2] = changes.rect->x1, c.rect[3] = changes.rect->y1;
      }
    if(changes.read_only) { c.fields |= DPDF_FIELD_READ_ONLY, c.read_only = *changes.read_only; }
    if(changes.required) { c.fields |= DPDF_FIELD_REQUIRED, c.required = *changes.required; }
    if(changes.tooltip)
      {
        c.fields |= DPDF_FIELD_TOOLTIP;
        c.tooltip_or_null = c_text(*changes.tooltip);
      }
    std::vector<const char*> texts;
    if(changes.options)
      {
        texts = c_strings(*changes.options);
        c.fields |= DPDF_FIELD_OPTIONS, c.options = texts.data(), c.option_count = texts.size();
      }
    edit([&](dpdf_error_t** err) { return dpdf_editor_update_form_field(get(), c_text(name), &c, err); });
  }

  inline void PdfEditor::add_link(int page_no, const Rect& rect, int target_page_no)
  {
    const double r[4] = {rect.x0, rect.y0, rect.x1, rect.y1};
    edit([&](dpdf_error_t** err) { return dpdf_editor_add_link(get(), page_no, r, target_page_no, err); });
  }

  inline void PdfEditor::set_viewer_preferences(const std::optional<std::string>& json)
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_set_viewer_preferences(get(), c_text(json), err); });
  }

  inline std::string PdfEditor::add_annotation(int page_no, const std::string& json)
  {
    return text([&](char** created, dpdf_error_t** err) {
      return dpdf_editor_add_annotation(get(), page_no, c_text(json), created, err);
    });
  }

  inline int PdfEditor::remove_annotations(const std::vector<std::string>& subtypes)
  {
    const auto names = c_strings(subtypes);
    std::int32_t n = 0;
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_remove_annotations(get(), names.empty() ? nullptr : names.data(), names.size(), &n, err);
    });
    return n;
  }

  inline void PdfEditor::add_attachment(const std::string& filename, std::span<const std::byte> data,
                      const std::optional<std::string>& description,
                      const std::optional<std::string>& mime_type)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_attachment(get(), c_text(filename), reinterpret_cast<const std::uint8_t*>(data.data()),
                                        data.size(), c_text(description), c_text(mime_type), err);
    });
  }

  inline bool PdfEditor::remove_attachment(const std::string& name)
  {
    bool removed = false;
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_attachment(get(), c_text(name), &removed, err); });
    return removed;
  }

  inline std::vector<std::uint8_t> PdfEditor::get_attachment(const std::string& name) const
  {
    std::uint8_t* data = nullptr;
    std::size_t size = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_get_attachment(get(), c_text(name), &data, &size, &err), err);
    std::unique_ptr<std::uint8_t, void (*)(std::uint8_t*)> owned(data, &dpdf_bytes_release);
    return std::vector<std::uint8_t>(data, data + size);
  }

  inline void PdfEditor::add_js(const std::string& javascript, const std::optional<std::string>& name)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_add_js(get(), c_text(javascript), c_text(name), err);
    });
  }

  inline int PdfEditor::remove_javascript()
  {
    std::int32_t n = 0;
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_javascript(get(), &n, err); });
    return n;
  }

  inline void PdfEditor::encrypt(const Password& user_password, const std::optional<Password>& owner_password,
               EncryptionAlgorithm algorithm, std::uint32_t permissions)
  {
    edit([&](dpdf_error_t** err) {
      return dpdf_editor_encrypt(get(), user_password.kind_, user_password.data(), user_password.value_.size(),
                                 owner_password ? owner_password->kind_ : DPDF_PASSWORD_TEXT,
                                 owner_password ? owner_password->data() : nullptr,
                                 owner_password ? owner_password->value_.size() : 0,
                                 static_cast<std::int32_t>(algorithm), permissions, err);
    });
  }

  inline void PdfEditor::remove_encryption()
  {
    edit([&](dpdf_error_t** err) { return dpdf_editor_remove_encryption(get(), err); });
  }

  inline std::string PdfEditor::get_fields() const
  {
    return text([&](char** json, dpdf_error_t** err) { return dpdf_editor_get_fields(get(), json, err); });
  }

  inline bool PdfEditor::has_form() const
  {
    return flag(&dpdf_editor_has_form);
  }

  inline bool PdfEditor::has_xfa() const
  {
    return flag(&dpdf_editor_has_xfa);
  }

  inline bool PdfEditor::has_form_on_page(int page_no) const
  {
    bool has = false;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_has_form_on_page(get(), page_no, &has, &err), err);
    return has;
  }

  inline PdfEditorPage PdfEditor::get_page(int page_no) const
  {
    dpdf_page_view_t* view = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_get_page(get(), page_no, &view, &err), err);
    return PdfEditorPage(view);
  }

  inline std::vector<PdfEditorPage> PdfEditor::get_pages_showing_field(const std::string& name) const
  {
    dpdf_page_view_t** views = nullptr;
    std::size_t count = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_get_pages_showing_field(get(), c_text(name), &views, &count, &err), err);
    std::vector<PdfEditorPage> pages;
    pages.reserve(count);
    for(std::size_t i = 0; i < count; ++i) { pages.emplace_back(views[i]); } // each view's reference moves
    dpdf_page_views_release(views, 0); // the array only
    return pages;
  }

  inline int PdfEditor::get_page_no(const PdfEditorPage& page) const
  {
    std::int32_t n = 0;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_get_page_no(get(), page.get(), &n, &err), err);
    return n;
  }

  inline std::pair<dpdf_page_size_name, const double*>
  PdfEditor::page_size_args(const std::optional<PageSize>& page_size)
  {
    if(not page_size) { return {DPDF_PAGE_SIZE_NONE, nullptr}; }
    if(const auto* name = std::get_if<PageSizeName>(&*page_size))
      {
        return {static_cast<dpdf_page_size_name>(*name), nullptr};
      }
    return {DPDF_PAGE_SIZE_NONE, std::get<std::array<double, 2>>(*page_size).data()};
  }

  template<typename F>
  std::vector<PdfEditorPage> PdfEditor::new_pages(F&& call)
  {
    dpdf_page_view_t** views = nullptr;
    std::size_t count = 0;
    dpdf_error_t* err = nullptr;
    detail::check(call(&views, &count, &err), err);
    std::vector<PdfEditorPage> pages;
    pages.reserve(count);
    for(std::size_t i = 0; i < count; ++i) { pages.emplace_back(views[i]); } // each view's reference moves
    dpdf_page_views_release(views, 0); // the array only
    return pages;
  }

  inline const char* PdfEditor::c_text(const std::string& text)
  {
    if(text.find('\0') != std::string::npos) { throw InvalidArgumentError("editor text cannot hold a NUL byte"); }
    return text.c_str();
  }

  inline const char* PdfEditor::c_text(const std::optional<std::string>& text)
  {
    return text ? c_text(*text) : nullptr;
  }

  inline std::vector<const char*> PdfEditor::c_strings(const std::vector<std::string>& texts)
  {
    std::vector<const char*> out;
    for(const auto& t : texts) { out.push_back(c_text(t)); }
    return out;
  }

  inline int PdfEditor::absent(std::optional<int> page_no)
  {
    if(page_no == 0) { throw InvalidArgumentError("page number 0 out of range; pages start at 1"); }
    return page_no.value_or(0);
  }

  inline bool PdfEditor::flag(dpdf_status (*read)(const dpdf_editor_t*, bool*, dpdf_error_t**)) const
  {
    bool value = false;
    dpdf_error_t* err = nullptr;
    detail::check(read(get(), &value, &err), err);
    return value;
  }

  template<typename F>
  void PdfEditor::edit(F&& call)
  {
    dpdf_error_t* err = nullptr;
    detail::check(call(&err), err);
  }

  template<typename F>
  PdfEditorPage PdfEditor::new_page(F&& call)
  {
    dpdf_page_view_t* view = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(call(&view, &err), err);
    return PdfEditorPage(view);
  }

  template<typename F>
  std::string PdfEditor::text(F&& call)
  {
    char* json = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(call(&json, &err), err);
    std::unique_ptr<char, void (*)(char*)> owned(json, &dpdf_text_release);
    return std::string(json);
  }

  inline dpdf_editor_t* PdfEditor::open(const Source& source, const EditorOptions& o)
  {
    detail::require_abi();
    dpdf_editor_t* e = nullptr;
    dpdf_error_t* err = nullptr;
    const dpdf_status status =
      dpdf_editor_open(source.c_handle(),
                       (o.strict ? DPDF_EDITOR_STRICT : 0u) | (o.read_only ? DPDF_EDITOR_READ_ONLY : 0u)
                         | (o.preserve_page_labels ? DPDF_EDITOR_PRESERVE_PAGE_LABELS : 0u),
                       &e, &err);
    if(status != DPDF_OK) { source.throw_load_error(status, err); }
    return e;
  }

  inline dpdf_editor_t* PdfEditor::create_empty(const EditorOptions& o)
  {
    detail::require_abi();
    if(o.strict or o.read_only) { throw InvalidArgumentError("an empty document is neither strict nor read-only"); }
    dpdf_editor_t* e = nullptr;
    dpdf_error_t* err = nullptr;
    detail::check(dpdf_editor_create_empty(o.preserve_page_labels ? DPDF_EDITOR_PRESERVE_PAGE_LABELS : 0u, &e, &err), err);
    return e;
  }
}

#endif // DOCLING_PDF_HPP
