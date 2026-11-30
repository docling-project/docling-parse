// SPDX-License-Identifier: MIT

// The C ABI (include/docling_pdf.h, docs/api/spec.md). The whole of it is this
// one translation unit: the header-only core defines statics and functions out
// of line in its headers, so a second TU including it would not link.
// Nothing throws across extern "C": every entry point catches everything.

#include <docling_pdf.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <engine/docling_threaded_parser.h>
#include <render/blend2d_renderer.h>

static_assert(sizeof(int) == 4 and sizeof(bool) == 1, "the I32 and U8 columns read int and bool members");
static_assert(sizeof(pdflib::page_item<pdflib::PAGE_CELL>) % sizeof(double) == 0,
              "a cell stride must be a multiple of every element size");

namespace
{
  // A failure with its category; everything else becomes DPDF_ERR_INTERNAL.
  struct dpdf_failure : std::runtime_error
  {
    dpdf_failure(dpdf_status status, const std::string& message):
      std::runtime_error(message), status(status) {}
    dpdf_status status;
  };

  [[noreturn]] void fail(dpdf_status status, const std::string& message)
  {
    throw dpdf_failure(status, message);
  }

  template<typename T>
  T& require(T* handle, const char* what)
  {
    if(handle == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
    return *handle;
  }

  void require_out(const void* out, const char* what)
  {
    if(out == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
  }

  struct refcounted
  {
    std::atomic<std::int64_t> refs{1};
  };

  template<typename T>
  void retain(T* handle)
  {
    if(handle != nullptr) { handle->refs.fetch_add(1, std::memory_order_relaxed); }
  }

  template<typename T>
  void release(T* handle)
  {
    if(handle != nullptr and handle->refs.fetch_sub(1, std::memory_order_acq_rel) == 1)
      {
        delete handle;
      }
  }

  dpdf_status status_of_load_category(const std::string& category)
  {
    if(category == pdflib::load_error::PASSWORD) { return DPDF_ERR_PASSWORD; }
    if(category == pdflib::load_error::DAMAGED) { return DPDF_ERR_DAMAGED; }
    if(category == pdflib::load_error::UNSUPPORTED) { return DPDF_ERR_UNSUPPORTED; }
    if(category == pdflib::load_error::IO) { return DPDF_ERR_IO; }
    return DPDF_ERR_UNKNOWN;
  }

  std::string doc_key(std::uint64_t doc) { return std::to_string(doc); }
}

struct dpdf_error
{
  dpdf_status category = DPDF_ERR_INTERNAL;
  std::string message;
  std::optional<std::int32_t> page_number;
};

struct dpdf_source : refcounted
{
  // Shared read-only with every decoder that loads it (input is copied once).
  std::shared_ptr<std::string> bytes;
  std::optional<std::string> password;
};

struct dpdf_run;

struct dpdf_parser : refcounted
{
  dpdf_parser(int threads, int max_pending_results):
    engine(std::nullopt, threads, max_pending_results, pdflib::decode_config{})
  {
    pdflib::decode_config config;
    parse_only = std::make_shared<const pdflib::decode_config>(config);
    config.extract_font_programs = true;
    renderable = std::make_shared<const pdflib::decode_config>(config);
  }

  docling::docling_threaded_parser engine;
  std::shared_ptr<const pdflib::decode_config> parse_only, renderable;

  // The bookkeeping below: a run's last release may come from any thread and ends the run.
  mutable std::mutex mutex;
  std::uint64_t next_doc = 1;
  std::vector<std::uint64_t> docs;
  dpdf_run* active = nullptr; // the attached run (not retained); NULL once it is detached or gone
};

struct dpdf_request
{
  std::uint64_t doc = 0;
  enum class selection { all, range, pages } kind = selection::all;
  std::int32_t first = 0, last = 0;
  std::vector<std::int32_t> pages;
  bool renderable = false;
};

struct dpdf_run : refcounted
{
  dpdf_parser* parser = nullptr; // retained; NULL until the run started
  std::int64_t total = 0;
  std::vector<std::uint64_t> docs; // the documents its requests name
  std::vector<bool> renderable;    // by request index (the engine result's `request`)
  // Set when a later run or a load detached this one: what next() keeps returning.
  docling::run_state final_state = docling::run_state::done;
  std::string fatal_message;

  ~dpdf_run()
  {
    if(parser == nullptr) { return; }
    try
      {
        std::lock_guard<std::mutex> guard(parser->mutex);
        if(parser->active == this)
          {
            parser->active = nullptr;
            parser->engine.end_run(); // cancel, wake, join: the parser takes a new run
          }
      }
    catch(...)
      {
        // end_run throws only while an unload joins, which an attached run rules out
      }
    release(parser);
  }
};

struct dpdf_page : refcounted
{
  std::shared_ptr<pdflib::page_storage> storage;
  bool renderable = false;
};

struct dpdf_table : refcounted
{
  std::shared_ptr<pdflib::page_storage> storage; // co-owns what the columns point into
  int32_t kind = 0;
  pdflib::page_item<pdflib::PAGE_CELLS>* cells = nullptr;
  pdflib::page_item<pdflib::PAGE_SHAPES>* shapes = nullptr;
  // Built when the table is created, so concurrent readers need no lock.
  std::vector<dpdf_span_t> text, x, y;
};

struct dpdf_image : refcounted
{
  std::shared_ptr<std::vector<std::uint8_t>> pixels;
  std::int32_t width = 0;
  std::int32_t height = 0;
};

namespace
{
  void set_error(dpdf_error_t** err, dpdf_status category, const char* message,
                 std::optional<std::int32_t> page_number = std::nullopt) noexcept
  {
    if(err == nullptr) { return; }
    *err = nullptr;
    try
      {
        *err = new dpdf_error{category, message, page_number};
      }
    catch(...)
      {
        // out of memory for the detail: the status still says what happened
      }
  }

  // Runs `body`, turning every exception into a status and an error (rule 3).
  template<typename F>
  dpdf_status guarded(dpdf_error_t** err, F&& body) noexcept
  {
    if(err != nullptr) { *err = nullptr; }
    try
      {
        return body();
      }
    catch(const dpdf_failure& exc)
      {
        set_error(err, exc.status, exc.what());
        return exc.status;
      }
    catch(const std::exception& exc)
      {
        set_error(err, DPDF_ERR_INTERNAL, exc.what());
      }
    catch(...)
      {
        set_error(err, DPDF_ERR_INTERNAL, "unknown exception");
      }
    return DPDF_ERR_INTERNAL;
  }

  using cell_type = pdflib::page_item<pdflib::PAGE_CELL>;

  // The fixed-width cell fields: element address in `cell` (may be NULL) and dtype.
  bool cell_field(cell_type* cell, std::string_view name, const void** at, int32_t* dtype)
  {
    const auto f64 = [&](double cell_type::* member) {
      *at = cell ? &(cell->*member) : nullptr; *dtype = DPDF_DTYPE_F64; return true;
    };
    if(name == "r_x0") { return f64(&cell_type::r_x0); }
    if(name == "r_y0") { return f64(&cell_type::r_y0); }
    if(name == "r_x1") { return f64(&cell_type::r_x1); }
    if(name == "r_y1") { return f64(&cell_type::r_y1); }
    if(name == "r_x2") { return f64(&cell_type::r_x2); }
    if(name == "r_y2") { return f64(&cell_type::r_y2); }
    if(name == "r_x3") { return f64(&cell_type::r_x3); }
    if(name == "r_y3") { return f64(&cell_type::r_y3); }
    if(name == "rendering_mode")
      {
        *at = cell ? &cell->rendering_mode : nullptr; *dtype = DPDF_DTYPE_I32; return true;
      }
    if(name == "left_to_right")
      {
        *at = cell ? &cell->left_to_right : nullptr; *dtype = DPDF_DTYPE_U8; return true;
      }
    return false;
  }

  // The parser's mutex is held. Detaches a terminal attached run: it keeps its terminal state,
  // and the engine is reset for a new run or a load. False while the attached run is running.
  bool detach_terminal_run(dpdf_parser& p)
  {
    if(p.active == nullptr) { return true; }
    if(not p.engine.run_is_terminal()) { return false; }
    auto [state, result] = p.engine.next(); // terminal: returns at once
    p.active->final_state = state;
    p.active->fatal_message = std::move(result.error_message);
    p.active = nullptr;
    p.engine.end_run(); // already claimed pages finish first
    return true;
  }

  bool has_doc(const dpdf_parser& p, std::uint64_t doc)
  {
    return std::find(p.docs.begin(), p.docs.end(), doc) != p.docs.end();
  }

  // The request's 0-based pages in a document of `count` pages.
  std::vector<int> resolve(const dpdf_request& q, int count)
  {
    std::vector<int> pages;
    switch(q.kind)
      {
      case dpdf_request::selection::all:
        for(int i = 0; i < count; ++i) { pages.push_back(i); }
        break;
      case dpdf_request::selection::range:
        for(int i = q.first; i <= std::min(q.last, count); ++i) { pages.push_back(i - 1); }
        break;
      case dpdf_request::selection::pages:
        for(auto page : q.pages)
          {
            if(page > count)
              {
                fail(DPDF_ERR_INVALID_ARGUMENT, "page " + std::to_string(page) + " of document "
                     + std::to_string(q.doc) + " is out of range (" + std::to_string(count) + " pages)");
              }
            pages.push_back(page - 1);
          }
        break;
      }
    return pages;
  }

  // ---- logging ------------------------------------------------------------------

  // The level and the callback, behind a mutex that the trampoline never takes.
  struct log_target
  {
    dpdf_log_fn fn;
    void* user_data;
  };
  std::mutex log_mutex;
  std::int32_t log_level = DPDF_LOG_ERROR;
  log_target* log_box = nullptr;
  constexpr const char* log_callback_id = "dpdf_log_callback";

  loguru::Verbosity verbosity_of(std::int32_t level)
  {
    static const loguru::Verbosity table[] = {loguru::Verbosity_INFO, loguru::Verbosity_WARNING,
                                              loguru::Verbosity_ERROR, loguru::Verbosity_FATAL};
    return table[level];
  }

  void log_trampoline(void* user_data, const loguru::Message& message)
  {
    const auto* target = static_cast<const log_target*>(user_data);
    const std::int32_t level = message.verbosity >= loguru::Verbosity_INFO ? DPDF_LOG_INFO
      : message.verbosity == loguru::Verbosity_WARNING                     ? DPDF_LOG_WARNING
      : message.verbosity == loguru::Verbosity_ERROR                       ? DPDF_LOG_ERROR
                                                                           : DPDF_LOG_FATAL;
    target->fn(target->user_data, level, message.message);
  }

  // log_mutex is held. The new box is registered before the old one goes (no gap); loguru
  // removes the first entry with the id, the old one, and no call of it is in flight after.
  void apply_log_state(log_target* box)
  {
    if(box != nullptr)
      {
        loguru::add_callback(log_callback_id, &log_trampoline, box, verbosity_of(log_level));
      }
    if(log_box != nullptr) { loguru::remove_callback(log_callback_id); }
    if(log_box != box) { delete log_box; }
    log_box = box;
    loguru::g_stderr_verbosity = box != nullptr ? loguru::Verbosity_OFF : verbosity_of(log_level);
  }

  // A2 (L60): ERROR unless the caller sets a level. Only this library's copy of loguru is set,
  // except in a system-loguru build, where every loguru user in the process shares it.
  [[maybe_unused]] const bool default_log_level = (loguru::g_stderr_verbosity = loguru::Verbosity_ERROR, true);
}

extern "C" {

// ---- lib -------------------------------------------------------------------

DPDF_API uint32_t dpdf_abi_version(void)
{
  return DPDF_ABI_VERSION;
}

DPDF_API dpdf_status dpdf_set_log_level(int32_t level, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    if(level < DPDF_LOG_INFO or level > DPDF_LOG_FATAL)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "unknown log level " + std::to_string(level));
      }
    std::lock_guard<std::mutex> guard(log_mutex);
    log_level = level;
    apply_log_state(log_box); // re-registers the callback at the new level
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_set_log_callback(dpdf_log_fn fn_or_null, void* user_data,
                                           dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto box = fn_or_null ? std::make_unique<log_target>(log_target{fn_or_null, user_data}) : nullptr;
    std::lock_guard<std::mutex> guard(log_mutex);
    apply_log_state(box.release());
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_set_resources_dir(const char* utf8_path, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(utf8_path, "utf8_path");
    const auto path = utils::filesystem::from_utf8(utf8_path);
    if(not std::filesystem::is_directory(path))
      {
        fail(DPDF_ERR_IO, std::string("not a directory: ") + utf8_path);
      }
    if(pdflib::pdf_resource<pdflib::PAGE_FONT>::is_initialised())
      {
        fail(DPDF_ERR_INVALID_ARGUMENT,
             "assets are loaded once per process; call dpdf_set_resources_dir before the first parser");
      }
    resource_utils::set_resources_dir(path);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_count(const dpdf_source_t* source, int32_t* count,
                                     dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& s = require(source, "source");
    require_out(count, "count");
    // The load's own QPDF calls and error categories, without a parser.
    pdflib::pdf_decoder<pdflib::DOCUMENT> decoder;
    auto password = s.password;
    if(not decoder.process_document_from_bytesio(s.bytes, password, "page count", false))
      {
        fail(status_of_load_category(decoder.get_load_error_category()), decoder.get_load_error_message());
      }
    *count = decoder.get_number_of_pages();
    return DPDF_OK;
  });
}

// ---- error -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_error_category(const dpdf_error_t* error)
{
  return error ? error->category : DPDF_ERR_INVALID_ARGUMENT;
}

DPDF_API const char* dpdf_error_message(const dpdf_error_t* error)
{
  return error ? error->message.c_str() : "";
}

DPDF_API dpdf_status dpdf_error_page_number(const dpdf_error_t* error, bool* has_page,
                                            int32_t* page_number)
{
  if(error == nullptr or has_page == nullptr or page_number == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *has_page = error->page_number.has_value();
  *page_number = error->page_number.value_or(0);
  return DPDF_OK;
}

DPDF_API void dpdf_error_release(dpdf_error_t* error)
{
  delete error;
}

// ---- source ----------------------------------------------------------------

DPDF_API dpdf_status dpdf_source_from_file(const char* utf8_path, const char* password_or_null,
                                           dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(utf8_path, "utf8_path");
    require_out(out, "out");
    *out = nullptr;
    auto source = std::make_unique<dpdf_source>();
    try
      {
        source->bytes = utils::filesystem::read_binary_file(utf8_path);
      }
    catch(const std::exception& exc)
      {
        fail(DPDF_ERR_IO, exc.what());
      }
    if(password_or_null) { source->password = password_or_null; }
    *out = source.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_source_from_bytes(const void* data, size_t size,
                                            const char* password_or_null,
                                            dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(data, "data");
    require_out(out, "out");
    *out = nullptr;
    if(size == 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "size is 0"); }
    auto source = std::make_unique<dpdf_source>();
    source->bytes = std::make_shared<std::string>(static_cast<const char*>(data), size);
    if(password_or_null) { source->password = password_or_null; }
    *out = source.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_source_has_password(const dpdf_source_t* source, bool* has_password)
{
  if(source == nullptr or has_password == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *has_password = source->password.has_value();
  return DPDF_OK;
}

DPDF_API void dpdf_source_retain(dpdf_source_t* source) { retain(source); }
DPDF_API void dpdf_source_release(dpdf_source_t* source) { release(source); }

// ---- parser ----------------------------------------------------------------

DPDF_API dpdf_status dpdf_parser_create(int32_t threads, int32_t max_pending_results,
                                        dpdf_parser_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    // threads = 0 drops every page; max_pending_results = 0 blocks the workers forever.
    if(threads < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "threads must be >= 1"); }
    if(max_pending_results < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "max_pending_results must be >= 1"); }

    const auto assets = resource_utils::get_resources_dir(false);
    if(not std::filesystem::is_directory(assets))
      {
        fail(DPDF_ERR_IO, "asset folder not found: " + utils::filesystem::to_utf8(assets)
             + " (dpdf_set_resources_dir or DOCLING_PDF_RESOURCES)");
      }

    *out = new dpdf_parser(threads, max_pending_results);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_load(dpdf_parser_t* parser, const dpdf_source_t* source,
                                      uint64_t* doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    const auto& s = require(source, "source");
    require_out(doc, "doc");
    std::uint64_t id = 0;
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not detach_terminal_run(p)) { fail(DPDF_ERR_INVALID_ARGUMENT, "cannot load while a run is running"); }
      id = p.next_doc++;
    }
    // Outside the bookkeeping lock: the load logs. No run can start meanwhile (one thread at a time).
    const std::string key = doc_key(id);
    if(not p.engine.load_document_from_buffer(key, s.bytes, s.password))
      {
        const auto reason = p.engine.take_load_error(key);
        const auto category = reason.find("category");
        const auto message = reason.find("message");
        fail(category == reason.end() ? DPDF_ERR_UNKNOWN : status_of_load_category(category->second),
             message == reason.end() ? std::string("load failed") : message->second);
      }
    std::lock_guard<std::mutex> guard(p.mutex);
    p.docs.push_back(id);
    *doc = id;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_page_count(const dpdf_parser_t* parser, uint64_t doc,
                                            int32_t* count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& p = require(parser, "parser");
    require_out(count, "count");
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not has_doc(p, doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(doc)); }
    }
    *count = p.engine.number_of_pages(doc_key(doc));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_unload(dpdf_parser_t* parser, uint64_t doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not detach_terminal_run(p))
        {
          fail(DPDF_ERR_INVALID_ARGUMENT, "cannot unload while pages of a run are outstanding; cancel first");
        }
      if(not has_doc(p, doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(doc)); }
      p.docs.erase(std::find(p.docs.begin(), p.docs.end(), doc));
    }
    // Outside the bookkeeping lock: the decoder's destruction logs. Pages already returned survive.
    p.engine.unload_document(doc_key(doc));
    return DPDF_OK;
  });
}

DPDF_API void dpdf_parser_retain(dpdf_parser_t* parser) { retain(parser); }
DPDF_API void dpdf_parser_release(dpdf_parser_t* parser) { release(parser); }

// ---- run -------------------------------------------------------------------

// ---- request ---------------------------------------------------------------

DPDF_API dpdf_status dpdf_request_create(uint64_t doc, dpdf_request_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = new dpdf_request{doc};
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_range(dpdf_request_t* request, int32_t first, int32_t last,
                                            dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(first < 1 or last < first)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "invalid page range [" + std::to_string(first) + ", "
             + std::to_string(last) + "]");
      }
    q.kind = dpdf_request::selection::range;
    q.first = first;
    q.last = last;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_pages(dpdf_request_t* request, const int32_t* pages,
                                            size_t n, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(n > 0) { require_out(pages, "pages"); }
    std::vector<std::int32_t> sorted(pages, pages + n);
    for(auto page : sorted)
      {
        if(page < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "invalid page number " + std::to_string(page)); }
      }
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    q.kind = dpdf_request::selection::pages;
    q.pages = std::move(sorted);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_renderable(dpdf_request_t* request, bool renderable,
                                                 dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").renderable = renderable;
    return DPDF_OK;
  });
}

DPDF_API void dpdf_request_release(dpdf_request_t* request)
{
  delete request;
}

// ---- run -------------------------------------------------------------------

DPDF_API dpdf_status dpdf_run_create(dpdf_parser_t* parser,
                                     const dpdf_request_t* const* requests, size_t n,
                                     dpdf_run_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    require_out(out, "out");
    *out = nullptr;
    if(requests == nullptr or n == 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "a run needs at least one request"); }

    std::lock_guard<std::mutex> guard(p.mutex);
    if(not detach_terminal_run(p)) { fail(DPDF_ERR_INVALID_ARGUMENT, "a run of this parser is running"); }

    auto run = std::make_unique<dpdf_run>();
    std::vector<docling::run_request> engine_requests;
    std::map<std::uint64_t, std::vector<bool>> selected; // L62: no (document, page) twice
    for(std::size_t i = 0; i < n; ++i)
      {
        const auto& q = require(requests[i], "a request");
        if(not has_doc(p, q.doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(q.doc)); }
        const int count = p.engine.number_of_pages(doc_key(q.doc));
        auto pages = resolve(q, count);
        auto& seen = selected[q.doc];
        seen.resize(count);
        for(int page : pages)
          {
            if(seen[page])
              {
                fail(DPDF_ERR_INVALID_ARGUMENT, "two requests select page " + std::to_string(page + 1)
                     + " of document " + std::to_string(q.doc));
              }
            seen[page] = true;
          }
        run->total += static_cast<std::int64_t>(pages.size());
        run->renderable.push_back(q.renderable);
        run->docs.push_back(q.doc);
        engine_requests.push_back({doc_key(q.doc), std::move(pages), q.renderable ? p.renderable : p.parse_only});
      }
    try
      {
        p.engine.start_run(std::move(engine_requests));
      }
    catch(const std::exception& exc)
      {
        fail(DPDF_ERR_FATAL, exc.what()); // nothing started: the parser stays usable
      }
    retain(parser);
    run->parser = parser;
    p.active = run.get();
    *out = run.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_total(const dpdf_run_t* run, int64_t* total)
{
  if(run == nullptr or total == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *total = run->total;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_run_next(dpdf_run_t* run, int32_t* state, uint64_t* doc,
                                   int32_t* page_number, dpdf_page_t** page,
                                   dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    require_out(state, "state");
    require_out(doc, "doc");
    require_out(page_number, "page_number");
    require_out(page, "page");
    *page = nullptr;
    *doc = 0;
    *page_number = 0;

    bool attached = false;
    {
      std::lock_guard<std::mutex> guard(r.parser->mutex);
      attached = r.parser->active == &r;
    }
    // A detached run's state is final; an attached one asks the engine (one thread at a time,
    // so no other run of the parser can start meanwhile).
    auto [outcome, result] = attached ? r.parser->engine.next()
                                      : std::pair{r.final_state, docling::page_decode_result{}};
    if(not attached) { result.error_message = r.fatal_message; }
    if(outcome == docling::run_state::fatal)
      {
        *state = DPDF_RUN_FATAL;
        fail(DPDF_ERR_FATAL, result.error_message);
      }
    if(outcome == docling::run_state::done or outcome == docling::run_state::cancelled)
      {
        *state = outcome == docling::run_state::done ? DPDF_RUN_DONE : DPDF_RUN_CANCELLED; // A4: status OK
        return DPDF_OK;
      }

    *doc = std::stoull(result.doc_key);
    *page_number = result.page_number + 1; // the one 0-based -> 1-based conversion (rule 1)
    if(not result.success or not result.page)
      {
        *state = DPDF_RUN_PAGE_ERROR;
        set_error(err, DPDF_ERR_UNKNOWN, result.error_message.c_str(), *page_number);
        return DPDF_OK;
      }

    auto handle = std::make_unique<dpdf_page>();
    handle->storage = std::move(result.page);
    handle->renderable = r.renderable.at(result.request); // the request's, not the parser's (L62)
    *page = handle.release();
    *state = DPDF_RUN_PAGE;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_cancel(dpdf_run_t* run, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    std::lock_guard<std::mutex> guard(r.parser->mutex);
    if(r.parser->active == &r) { r.parser->engine.cancel_run(); } // a detached run: no-op
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_cancel_document(dpdf_run_t* run, uint64_t doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    std::lock_guard<std::mutex> guard(r.parser->mutex);
    if(r.parser->active == &r and std::find(r.docs.begin(), r.docs.end(), doc) != r.docs.end())
      {
        r.parser->engine.cancel_document(doc_key(doc));
      }
    return DPDF_OK;
  });
}

DPDF_API void dpdf_run_retain(dpdf_run_t* run) { retain(run); }
DPDF_API void dpdf_run_release(dpdf_run_t* run) { release(run); }

// ---- page ------------------------------------------------------------------

DPDF_API dpdf_status dpdf_page_number(const dpdf_page_t* page, int32_t* page_number)
{
  if(page == nullptr or page_number == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *page_number = page->storage->get_page_number() + 1;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_is_renderable(const dpdf_page_t* page, bool* renderable)
{
  if(page == nullptr or renderable == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *renderable = page->renderable;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_table(const dpdf_page_t* page, int32_t kind,
                                     dpdf_table_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    auto& storage = *pg.storage;

    auto table = std::make_unique<dpdf_table>();
    table->storage = pg.storage;
    table->kind = kind;
    switch(kind)
      {
      case DPDF_TABLE_CHAR_CELLS: table->cells = &storage.get_char_cells(); break;
      case DPDF_TABLE_WORD_CELLS:
        if(not storage.has_word_cells()) { fail(DPDF_ERR_MISSING_CONTENT, "word cells were not created"); }
        table->cells = &storage.get_word_cells();
        break;
      case DPDF_TABLE_LINE_CELLS:
        if(not storage.has_line_cells()) { fail(DPDF_ERR_MISSING_CONTENT, "line cells were not created"); }
        table->cells = &storage.get_line_cells();
        break;
      case DPDF_TABLE_SHAPES: table->shapes = &storage.get_page_shapes(); break;
      default: fail(DPDF_ERR_INVALID_ARGUMENT, "unknown table kind " + std::to_string(kind));
      }

    if(table->cells)
      {
        auto& cells = *table->cells;
        table->text.reserve(cells.size());
        for(auto& cell : cells)
          {
            table->text.push_back({cell.text.data(), static_cast<int64_t>(cell.text.size())});
          }
      }
    else
      {
        const auto& shapes = *table->shapes;
        table->x.reserve(shapes.size());
        table->y.reserve(shapes.size());
        for(std::size_t i = 0; i < shapes.size(); ++i)
          {
            // the raw members: page_item<PAGE_SHAPE>::get() rounds them in place (B7)
            const auto& xs = shapes[i].get_x();
            const auto& ys = shapes[i].get_y();
            table->x.push_back({xs.data(), static_cast<int64_t>(xs.size())});
            table->y.push_back({ys.data(), static_cast<int64_t>(ys.size())});
          }
      }
    *out = table.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_render(const dpdf_page_t* page, double scale,
                                      dpdf_image_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    if(not std::isfinite(scale) or scale <= 0.0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "scale must be finite and > 0");
      }
    if(not pg.renderable)
      {
        fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without renderable = true");
      }

    // As the Python module's render_image (app/pybind_parse.cpp).
    pdflib::render_config config;
    config.scale = static_cast<float>(scale);
    pdflib::renderer<pdflib::BLEND2D> renderer(config);
    pg.storage->get_instructions().iterate_over_instructions(renderer);

    auto image = std::make_unique<dpdf_image>();
    image->pixels = renderer.get_canvas();
    if(not image->pixels) { image->pixels = std::make_shared<std::vector<std::uint8_t>>(); }
    const auto& shape = renderer.get_shape(); // {height, width, 4}
    image->height = shape[0];
    image->width = shape[1];
    *out = image.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_intersects(const dpdf_page_t* page, double x0, double y0,
                                          double x1, double y1, uint32_t content_mask,
                                          bool* out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    constexpr uint32_t all = DPDF_CONTENT_CHARS | DPDF_CONTENT_SHAPES | DPDF_CONTENT_BITMAPS;
    if(content_mask == 0 or (content_mask & ~all) != 0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "content_mask must be a non-empty set of DPDF_CONTENT_* bits");
      }
    *out = pg.storage->intersects_with({x0, y0, x1, y1},
                                       content_mask & DPDF_CONTENT_CHARS,
                                       content_mask & DPDF_CONTENT_SHAPES,
                                       content_mask & DPDF_CONTENT_BITMAPS);
    return DPDF_OK;
  });
}

DPDF_API void dpdf_page_retain(dpdf_page_t* page) { retain(page); }
DPDF_API void dpdf_page_release(dpdf_page_t* page) { release(page); }

// ---- table -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_table_row_count(const dpdf_table_t* table, int64_t* rows)
{
  if(table == nullptr or rows == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *rows = table->cells ? static_cast<int64_t>(table->text.size())
                       : static_cast<int64_t>(table->x.size());
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_table_column(const dpdf_table_t* table, const char* field,
                                       dpdf_column_t* out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& t = require(table, "table");
    require(field, "field");
    require_out(out, "out");
    const std::string_view name(field);

    const auto spans = [&](const std::vector<dpdf_span_t>& column, int32_t dtype) {
      *out = {column.empty() ? nullptr : column.data(), static_cast<int64_t>(column.size()),
              static_cast<int64_t>(sizeof(dpdf_span_t)), dtype, 0};
      return DPDF_OK;
    };

    if(t.cells)
      {
        if(name == "text") { return spans(t.text, DPDF_DTYPE_SPAN_UTF8); }
        auto& cells = *t.cells;
        cell_type* first = cells.size() > 0 ? &cells[0] : nullptr;
        const void* at = nullptr;
        int32_t dtype = 0;
        if(cell_field(first, name, &at, &dtype))
          {
            *out = {at, static_cast<int64_t>(cells.size()),
                    static_cast<int64_t>(sizeof(cell_type)), dtype, 0};
            return DPDF_OK;
          }
      }
    else
      {
        if(name == "x") { return spans(t.x, DPDF_DTYPE_SPAN_F64); }
        if(name == "y") { return spans(t.y, DPDF_DTYPE_SPAN_F64); }
      }
    fail(DPDF_ERR_INVALID_ARGUMENT, "unknown field '" + std::string(name) + "' for this table");
  });
}

DPDF_API void dpdf_table_retain(dpdf_table_t* table) { retain(table); }
DPDF_API void dpdf_table_release(dpdf_table_t* table) { release(table); }

// ---- image -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_image_info(const dpdf_image_t* image, int32_t* width, int32_t* height,
                                     int64_t* stride, int32_t* format)
{
  if(image == nullptr or width == nullptr or height == nullptr or stride == nullptr or format == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *width = image->width;
  *height = image->height;
  *stride = static_cast<int64_t>(image->width) * 4;
  *format = DPDF_PIXEL_RGBA8;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_image_pixels(const dpdf_image_t* image, const uint8_t** data,
                                       size_t* size)
{
  if(image == nullptr or data == nullptr or size == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *data = image->pixels->empty() ? nullptr : image->pixels->data();
  *size = image->pixels->size();
  return DPDF_OK;
}

DPDF_API void dpdf_image_retain(dpdf_image_t* image) { retain(image); }
DPDF_API void dpdf_image_release(dpdf_image_t* image) { release(image); }

} // extern "C"
