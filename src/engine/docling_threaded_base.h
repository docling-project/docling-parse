//-*-C++-*-
// SPDX-License-Identifier: MIT

#ifndef ENGINE_THREADED_PDF_BASE_H
#define ENGINE_THREADED_PDF_BASE_H

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <locale>
#include <codecvt>
#endif

#include <parse.h>
#include <render/config.h>

#include <engine/native_memory.h>
#include <engine/docling_threaded_results.h>

namespace docling
{
  // loguru's verbosity is process-global: one setting for every parser,
  // renderer and editor in the process.
  inline void set_loglevel_with_label(const std::string& level)
  {
    if(level == "info")
      {
        loguru::g_stderr_verbosity = loguru::Verbosity_INFO;
      }
    else if(level == "warning" or level == "warn")
      {
        loguru::g_stderr_verbosity = loguru::Verbosity_WARNING;
      }
    else if(level == "error")
      {
        loguru::g_stderr_verbosity = loguru::Verbosity_ERROR;
      }
    else if(level == "fatal")
      {
        loguru::g_stderr_verbosity = loguru::Verbosity_FATAL;
      }
    else
      {
        loguru::g_stderr_verbosity = loguru::Verbosity_ERROR;
      }
  }

  // What next() returns besides the result.
  enum class run_state { page, page_error, done, cancelled, fatal };

  // One request of a run: a loaded document, its 0-based pages, how to decode them, and an
  // optional eager render the parser's worker does after finalization (4c.1; null = none).
  struct run_request
  {
    std::string key;
    std::vector<int> pages;
    std::shared_ptr<const pdflib::decode_config> config;
    std::shared_ptr<const pdflib::render_config> eager;
  };

  // ---------------------------------------------------------------------------
  // docling_threaded_base<Derived, ResultType>
  //
  // CRTP base that owns all thread-pool machinery and document storage.
  //
  // Two explicit template parameters avoid the classic CRTP ordering problem
  // where typename Derived::result_type cannot be resolved while the derived
  // class body is still incomplete (i.e. during base-class instantiation).
  //
  // Derived must provide:
  //   void worker_loop();
  // worker_loop turns page errors into results. Any exception that escapes it
  // puts the run in a terminal fatal state: next() returns run_state::fatal and
  // the cause until the run ends (end_run, or the last document is unloaded).
  // Its destructor must call shutdown_workers() before destroying worker state.
  // ---------------------------------------------------------------------------

  template<typename Derived, typename ResultType>
  class docling_threaded_base
  {
    using page_decoder_type    = pdflib::pdf_decoder<pdflib::PAGE>;
    using doc_decoder_type     = pdflib::pdf_decoder<pdflib::DOCUMENT>;
    using doc_decoder_ptr_type = std::shared_ptr<doc_decoder_type>;

  public:

    // `loglevel` sets the process-global log level; std::nullopt leaves it alone (plan §3 rule 5).
    docling_threaded_base(std::optional<std::string> loglevel,
                          int num_threads,
                          int max_concurrent_results,
                          pdflib::decode_config config);

    ~docling_threaded_base();

    bool load_document(std::string key,
                       std::string filename,
                       std::optional<std::string> password,
                       std::optional<std::vector<int>> page_numbers = std::nullopt,
                       std::optional<std::pair<std::int64_t, std::int64_t>> page_range = std::nullopt);

    // Copies `data` once into the decoder's own buffer; the caller keeps ownership.
    bool load_document_from_bytesio(std::string key,
                                    std::span<const std::byte> data,
                                    std::optional<std::string> password,
                                    std::optional<std::vector<int>> page_numbers = std::nullopt,
                                    std::optional<std::pair<std::int64_t, std::int64_t>> page_range = std::nullopt);

    // Shares `buffer` with the decoder, no copy; nobody may modify it afterwards. After a wrong `password`,
    // the `alternatives` in order (as docling_editor::open_buffer).
    bool load_document_from_buffer(std::string key,
                                   std::shared_ptr<std::string> buffer,
                                   std::optional<std::string> password,
                                   std::optional<std::vector<int>> page_numbers = std::nullopt,
                                   std::optional<std::pair<std::int64_t, std::int64_t>> page_range = std::nullopt,
                                   const std::vector<std::string>& alternatives = {});

    int number_of_pages(std::string key) const;
    int scheduled_number_of_pages(std::string key) const;

    // Return and clear why the last load of `key` failed:
    // {"category": ..., "message": ...}, or an empty map.
    std::map<std::string, std::string> take_load_error(std::string key);

    // The decoder loaded under `key`; throws when there is none. A binding
    // holds the pointer across a GIL release, so a document unloaded
    // meanwhile stays alive until the binding returns.
    doc_decoder_ptr_type find_document(const std::string& key) const;

    doc_decoder_ptr_type get_document_decoder(const std::string& key) const
    {
      return find_document(key);
    }

    bool unload_document(std::string key);
    void unload_all_documents();
    void cancel_document(const std::string& key);

    bool all_scheduled_work_completed() const;

    // A run: one at a time; loads are refused until it ends. Throws when a run
    // exists or no thread could be started (then nothing was started).
    void start_run(std::vector<run_request> requests);
    bool has_run() const;
    // True when the run can deliver nothing more (done, cancelled or fatal), or no run exists.
    bool run_is_terminal() const;
    // One request per loaded document with its load-time page selection.
    std::vector<run_request> scheduled_run() const;
    // Blocks for the next result or the end; a fatal run carries its cause in error_message.
    std::pair<run_state, ResultType> next();
    // From any thread: drops the run's undelivered pages; next() then returns cancelled.
    void cancel_run();
    // Cancels, joins the workers and resets: the engine takes a new run.
    void end_run();

    // The config the workers decode with, after any pipeline overrides.
    const pdflib::decode_config& get_decode_config() const;

  private:

    void set_loglevel_with_label(std::string level);
    std::vector<int> normalise_page_selection(
        const std::string& key,
        int num_pages,
        std::optional<std::vector<int>> page_numbers,
        std::optional<std::pair<std::int64_t, std::int64_t>> page_range) const;
    // The caller holds queue_mutex for lifecycle validation and reset.
    bool validate_load_state(const std::string& key);
    void validate_unload_state() const;
    void join_workers_for_unload(std::unique_lock<std::mutex>& lock);
    void record_load_error(const std::string& key,
                           const std::string& category,
                           const std::string& message);
    void reset_after_completion();
    void join_workers();
    void finish_worker();
    void fail_run(const char* cause) noexcept;

  protected:

    // Test seam: runs on the unloading thread after the lock is released, before the join.
    void on_unload_joining() {}
    // Test seam: queue_mutex is held; the producer waits for capacity next.
    void on_publish_waiting() {}
    // Test seam: queue_mutex is held; worker `index` starts next (a throw stands for a thread start failure).
    void on_worker_starting(int) {}
    // Test seam: queue_mutex is held; next() waits next.
    void on_consumer_waiting() {}

    void maybe_release_native_memory();
    std::optional<std::pair<const run_request*, int>> take_task();
    // The index of a request take_task() returned (the result's `request`).
    std::uint32_t request_index(const run_request* request) const
    {
      return static_cast<std::uint32_t>(request - run_requests.data());
    }
    void publish_result(ResultType result);
    void shutdown_workers();

    pdflib::decode_config config;
    int num_threads;
    int max_concurrent_results;

    // Worker loops read key2doc without locking. It stays immutable from
    // startup until the workers have joined. Lifecycle callers use queue_mutex.
    std::unordered_map<std::string, doc_decoder_ptr_type> key2doc;
    std::unordered_map<std::string, std::vector<int>> key2scheduled_pages;

    // Failed loads by key, until Python collects the reason.
    std::unordered_map<std::string, std::map<std::string, std::string>> load_errors;

  private:

    // Lifecycle state, queues, counters and wait predicates share this mutex.
    mutable std::mutex queue_mutex;
    bool started = false;
    bool unloading = false;
    bool shutdown_requested = false;
    // First failure outside a page: ends the run until end_run or the last unload.
    std::optional<std::string> fatal_error;
    std::uint64_t batch_generation = 0;
    bool run_cancelled = false;
    // Immutable while workers run; they read it without locking.
    std::vector<run_request> run_requests;
    // {index into run_requests, 0-based page}
    std::deque<std::pair<std::uint32_t, std::int32_t>> task_queue;
    std::deque<ResultType> results_queue;
    std::unordered_set<std::string> cancelled_keys;
    std::condition_variable cv_results_available;
    std::condition_variable cv_results_consumed;

    // Claimed pages remain here until published or discarded.
    std::unordered_map<std::string, int> claimed_pages;

    // Queued, claimed and buffered pages count while a result can be delivered.
    int tasks_remaining = 0;
    int active_workers = 0;
    std::atomic<int> total_processed_pages{0};

    std::vector<std::thread> workers;
  };

  // ---------------------------------------------------------------------------
  // Implementation
  // ---------------------------------------------------------------------------

  template<typename Derived, typename ResultType>
  docling_threaded_base<Derived, ResultType>::docling_threaded_base(
      std::optional<std::string> loglevel,
      int num_threads,
      int max_concurrent_results,
      pdflib::decode_config config):
    config(config),
    num_threads(num_threads),
    max_concurrent_results(max_concurrent_results),
    key2doc({}),
    key2scheduled_pages({})
  {
    if(loglevel)
      {
        set_loglevel_with_label(*loglevel);
      }

    std::string pdf_resources_dir = utils::filesystem::to_utf8(resource_utils::get_resources_dir(true));
    LOG_S(WARNING) << "pdf_resources_dir: " << pdf_resources_dir;

    auto RESOURCE_DIR_KEY = pdflib::pdf_resource<pdflib::PAGE_FONT>::RESOURCE_DIR_KEY;

    nlohmann::json data = nlohmann::json::object({});
    data[RESOURCE_DIR_KEY] = pdf_resources_dir;

    std::unordered_map<std::string, double> timings = {};
    pdflib::pdf_resource<pdflib::PAGE_FONT>::initialise(data, timings);
  }

  template<typename Derived, typename ResultType>
  docling_threaded_base<Derived, ResultType>::~docling_threaded_base()
  {
    shutdown_workers();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::shutdown_workers()
  {
    std::deque<ResultType> evicted;
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      if(shutdown_requested)
        {
          return;
        }
      shutdown_requested = true;
      tasks_remaining = 0;
      task_queue.clear();
      results_queue.swap(evicted);
    }

    cv_results_consumed.notify_all();
    cv_results_available.notify_all();
    evicted.clear();
    join_workers();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::join_workers()
  {
    if(workers.empty())
      {
        return;
      }

    for(auto& worker : workers)
      {
        if(worker.joinable())
          {
            worker.join();
          }
      }
    workers.clear();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::set_loglevel_with_label(std::string level)
  {
    docling::set_loglevel_with_label(level);
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::load_document(
      std::string key,
      std::string filename,
      std::optional<std::string> password,
      std::optional<std::vector<int>> page_numbers,
      std::optional<std::pair<std::int64_t, std::int64_t>> page_range)
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    if(not validate_load_state(key))
      {
        return false;
      }

    load_errors.erase(key);

#ifdef _WIN32
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    std::wstring wide_filename = converter.from_bytes(filename);
    std::filesystem::path path_filename(wide_filename);
#else
    std::filesystem::path path_filename(filename);
#endif

    if(std::filesystem::exists(path_filename))
      {
        try
          {
            key2doc[key] = std::make_shared<doc_decoder_type>();
            bool success = key2doc.at(key)->process_document_from_file(filename,
                                                                       password,
                                                                       config.keep_qpdf_warnings);
            if(not success)
              {
                // do not keep a decoder that never parsed the document: it
                // would schedule zero pages and report a page count of -1
                record_load_error(key,
                                  key2doc.at(key)->get_load_error_category(),
                                  key2doc.at(key)->get_load_error_message());
                key2doc.erase(key);
                LOG_S(ERROR) << "could not decode file object for key=" << key;
                return false;
              }
          }
        catch(const std::exception& exc)
          {
            record_load_error(key, pdflib::load_error::UNKNOWN, exc.what());
            key2doc.erase(key);
            LOG_S(ERROR) << "could not decode file object for key=" << key;
            return false;
          }

        try
          {
            key2scheduled_pages[key] = normalise_page_selection(
                key,
                key2doc.at(key)->get_number_of_pages(),
                page_numbers,
                page_range);
          }
        catch(const std::exception& exc)
          {
            key2doc.erase(key);
            key2scheduled_pages.erase(key);
            throw;
          }
        cancelled_keys.erase(key);
        return true;
      }

    record_load_error(key, pdflib::load_error::IO, "file not found: " + filename);
    LOG_S(ERROR) << "File not found: " << filename;
    return false;
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::load_document_from_bytesio(
      std::string key,
      std::span<const std::byte> data,
      std::optional<std::string> password,
      std::optional<std::vector<int>> page_numbers,
      std::optional<std::pair<std::int64_t, std::int64_t>> page_range)
  {
    auto data_buffer = std::make_shared<std::string>(reinterpret_cast<const char*>(data.data()),
                                                     data.size());
    return load_document_from_buffer(std::move(key), std::move(data_buffer), std::move(password),
                                     std::move(page_numbers), std::move(page_range));
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::load_document_from_buffer(
      std::string key,
      std::shared_ptr<std::string> data_buffer,
      std::optional<std::string> password,
      std::optional<std::vector<int>> page_numbers,
      std::optional<std::pair<std::int64_t, std::int64_t>> page_range,
      const std::vector<std::string>& alternatives)
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    if(not validate_load_state(key))
      {
        return false;
      }

    LOG_S(INFO) << __FILE__ << ":" << __LINE__ << "\t" << __FUNCTION__;

    load_errors.erase(key);

    try
      {
        key2doc[key] = std::make_shared<doc_decoder_type>();
        std::string description = "parsing of " + key + " from bytesio";
        bool success = key2doc.at(key)->process_document_from_bytesio(data_buffer,
                                                                      password,
                                                                      description,
                                                                      config.keep_qpdf_warnings);
        for(const auto& next : alternatives)
          {
            if(success or key2doc.at(key)->get_load_error_category() != pdflib::load_error::PASSWORD) { break; }
            key2doc[key] = std::make_shared<doc_decoder_type>();
            password = next;
            success = key2doc.at(key)->process_document_from_bytesio(data_buffer, password, description,
                                                                     config.keep_qpdf_warnings);
          }
        if(not success)
          {
            // do not keep a decoder that never parsed the document: it would
            // schedule zero pages and report a page count of -1
            record_load_error(key,
                              key2doc.at(key)->get_load_error_category(),
                              key2doc.at(key)->get_load_error_message());
            key2doc.erase(key);
            key2scheduled_pages.erase(key);
            LOG_S(ERROR) << "could not decode bytesio object for key=" << key;
            return false;
          }
      }
    catch(const std::exception& exc)
      {
        record_load_error(key, pdflib::load_error::UNKNOWN, exc.what());
        key2doc.erase(key);
        key2scheduled_pages.erase(key);
        LOG_S(ERROR) << "could not decode bytesio object for key=" << key;
        return false;
      }

    try
      {
        key2scheduled_pages[key] = normalise_page_selection(
            key,
            key2doc.at(key)->get_number_of_pages(),
            page_numbers,
            page_range);
      }
    catch(const std::exception& exc)
      {
        key2doc.erase(key);
        key2scheduled_pages.erase(key);
        throw;
      }
    cancelled_keys.erase(key);
    return true;
  }

  template<typename Derived, typename ResultType>
  std::map<std::string, std::string>
  docling_threaded_base<Derived, ResultType>::take_load_error(std::string key)
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    std::map<std::string, std::string> result;

    auto itr = load_errors.find(key);
    if(itr != load_errors.end())
      {
        result = itr->second;
        load_errors.erase(itr);
      }

    return result;
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::record_load_error(const std::string& key,
                                                                     const std::string& category,
                                                                     const std::string& message)
  {
    load_errors[key] = {{"category", category}, {"message", message}};
  }

  template<typename Derived, typename ResultType>
  int docling_threaded_base<Derived, ResultType>::number_of_pages(std::string key) const
  {
    return find_document(key)->get_number_of_pages();
  }

  template<typename Derived, typename ResultType>
  typename docling_threaded_base<Derived, ResultType>::doc_decoder_ptr_type
  docling_threaded_base<Derived, ResultType>::find_document(const std::string& key) const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    auto itr = key2doc.find(key);
    if(itr == key2doc.end())
      {
        throw std::runtime_error("Document key not found: " + key);
      }

    return itr->second;
  }

  template<typename Derived, typename ResultType>
  int docling_threaded_base<Derived, ResultType>::scheduled_number_of_pages(std::string key) const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    auto itr = key2scheduled_pages.find(key);
    if(itr == key2scheduled_pages.end())
      {
        throw std::runtime_error("Document key not found: " + key);
      }

    return static_cast<int>(itr->second.size());
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::unload_document(std::string key)
  {
    std::unique_lock<std::mutex> lock(queue_mutex);
    join_workers_for_unload(lock);

    bool removed_doc = key2doc.erase(key) > 0;
    bool removed_schedule = key2scheduled_pages.erase(key) > 0;
    cancelled_keys.erase(key);
    claimed_pages.erase(key);

    if(key2doc.empty())
      {
        reset_after_completion();
      }

    return removed_doc || removed_schedule;
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::unload_all_documents()
  {
    std::unique_lock<std::mutex> lock(queue_mutex);
    join_workers_for_unload(lock);
    key2doc.clear();
    key2scheduled_pages.clear();
    reset_after_completion();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::cancel_document(const std::string& key)
  {
    // Keep evicted payloads alive until after the queue lock is released.
    std::vector<ResultType> evicted;
    std::unique_lock<std::mutex> lock(queue_mutex);
    if(fatal_error or not key2doc.contains(key) or not key2scheduled_pages.contains(key)
       or cancelled_keys.contains(key))
      {
        return;
      }

    evicted.reserve(results_queue.size());
    cancelled_keys.insert(key);
    const auto removed_tasks = std::erase_if(task_queue, [this, &key](const auto& task) {
      return run_requests[task.first].key == key;
    });

    auto kept = results_queue.begin();
    for(auto it = results_queue.begin(); it != results_queue.end(); ++it)
      {
        if(it->doc_key == key)
          {
            evicted.push_back(std::move(*it));
          }
        else
          {
            if(kept != it)
              {
                *kept = std::move(*it);
              }
            ++kept;
          }
      }
    results_queue.erase(kept, results_queue.end());

    tasks_remaining -= static_cast<int>(removed_tasks + evicted.size());
    if(auto claimed = claimed_pages.find(key); claimed != claimed_pages.end())
      {
        tasks_remaining -= claimed->second;
      }
    lock.unlock();
    cv_results_consumed.notify_all();
    cv_results_available.notify_all();
  }

  template<typename Derived, typename ResultType>
  std::vector<int> docling_threaded_base<Derived, ResultType>::normalise_page_selection(
      const std::string& key,
      int num_pages,
      std::optional<std::vector<int>> page_numbers,
      std::optional<std::pair<std::int64_t, std::int64_t>> page_range) const
  {
    std::vector<int> scheduled_pages;

    if(num_pages < 0)
      {
        // a negative count means the document was never parsed; scheduling
        // from it would silently produce an empty task list
        throw std::runtime_error("Invalid page count " + std::to_string(num_pages)
                                 + " for document key " + key);
      }

    if(page_numbers.has_value() and page_range.has_value())
      {
        throw std::runtime_error("page_numbers and page_range are mutually exclusive");
      }

    if(page_range.has_value())
      {
        auto [start_page, end_page] = page_range.value();
        if(start_page < 1)
          {
            throw std::runtime_error("Invalid page range start "
                                     + std::to_string(start_page)
                                     + " for document key " + key);
          }
        if(end_page < start_page)
          {
            throw std::runtime_error("Invalid page range ["
                                     + std::to_string(start_page) + ", "
                                     + std::to_string(end_page)
                                     + "] for document key " + key);
          }

        std::int64_t clipped_end_page = std::min<std::int64_t>(end_page, num_pages);
        if(start_page > clipped_end_page)
          {
            return scheduled_pages;
          }

        scheduled_pages.reserve(
            static_cast<std::size_t>(clipped_end_page - start_page + 1));
        for(std::int64_t page_number = start_page;
            page_number <= clipped_end_page;
            ++page_number)
          {
            scheduled_pages.push_back(static_cast<int>(page_number - 1));
          }
        return scheduled_pages;
      }

    if(not page_numbers.has_value())
      {
        scheduled_pages.reserve(num_pages);
        for(int page = 0; page < num_pages; ++page)
          {
            scheduled_pages.push_back(page);
          }
        return scheduled_pages;
      }

    scheduled_pages.reserve(page_numbers->size());
    for(int page_number : *page_numbers)
      {
        if(page_number < 1 or page_number > num_pages)
          {
            throw std::runtime_error("Invalid page number " + std::to_string(page_number)
                                     + " for document key " + key
                                     + " with " + std::to_string(num_pages) + " pages");
          }
        scheduled_pages.push_back(page_number - 1);
      }

    std::sort(scheduled_pages.begin(), scheduled_pages.end());
    scheduled_pages.erase(std::unique(scheduled_pages.begin(), scheduled_pages.end()),
                          scheduled_pages.end());
    return scheduled_pages;
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::validate_load_state(const std::string& key)
  {
    if(started or unloading or shutdown_requested)
      {
        const char* message = "Cannot load documents while a threaded batch is active or closing";
        record_load_error(key, pdflib::load_error::UNKNOWN, message);
        LOG_S(ERROR) << message;
        return false;
      }
    return true;
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::validate_unload_state() const
  {
    if(unloading)
      {
        throw std::runtime_error("Cannot unload documents while another unload is in progress");
      }
    if(tasks_remaining > 0)
      {
        throw std::runtime_error("Cannot unload documents while threaded iteration is active");
      }
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::join_workers_for_unload(
      std::unique_lock<std::mutex>& lock)
  {
    validate_unload_state();
    if(workers.empty())
      {
        return;
      }

    unloading = true;
    lock.unlock();
    static_cast<Derived*>(this)->on_unload_joining();
    join_workers();
    lock.lock();
    unloading = false;
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::reset_after_completion()
  {
    // Both queues are empty and the last worker has joined.
    cancelled_keys.clear();
    claimed_pages.clear();
    fatal_error.reset();
    total_processed_pages.store(0);
    started = false;
    run_cancelled = false;
    run_requests.clear();
    ++batch_generation;
    cv_results_available.notify_all();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::start_run(std::vector<run_request> requests)
  {
    std::unique_lock<std::mutex> lock(queue_mutex);
    if(started or unloading or shutdown_requested)
      {
        throw std::runtime_error("Cannot start a run while another run is active or the engine is closing");
      }
    for(const auto& request : requests)
      {
        if(not key2doc.contains(request.key))
          {
            throw std::invalid_argument("Document key not found: " + request.key);
          }
        if(not request.config)
          {
            throw std::invalid_argument("No decode config for document key " + request.key);
          }
      }

    started = true;
    try
      {
        run_requests = std::move(requests);
        for(std::uint32_t index = 0; index < run_requests.size(); ++index)
          {
            const auto& request = run_requests[index];
            // cancel_document before the run drops the document (legacy selection)
            if(cancelled_keys.contains(request.key))
              {
                continue;
              }
            claimed_pages.try_emplace(request.key, 0);
            for(int page : request.pages)
              {
                task_queue.emplace_back(index, page);
              }
          }
        tasks_remaining = static_cast<int>(task_queue.size());

        const int num_workers = std::min(num_threads, static_cast<int>(task_queue.size()));
        for(int i = 0; i < num_workers; i++)
          {
            static_cast<Derived*>(this)->on_worker_starting(i);
            // Page errors are results inside worker_loop; anything reaching here is fatal.
            workers.emplace_back([this]() {
              try
                {
                  // QPDF's annotation helpers read reals via atof, which follows LC_NUMERIC (page extraction)
                  utils::numeric::c_numeric_locale_scope c_numeric_locale;
                  static_cast<Derived*>(this)->worker_loop();
                }
              catch(const std::exception& exc)
                {
                  fail_run(exc.what());
                }
              catch(...)
                {
                  fail_run("unknown exception");
                }
              finish_worker();
            });
            ++active_workers;
          }
      }
    catch(const std::exception& exc)
      {
        // L31: undo the start on this thread. Started workers find an empty
        // queue; `unloading` keeps loads and unloads out until they joined.
        task_queue.clear();
        tasks_remaining = 0;
        unloading = true;
        lock.unlock();
        cv_results_available.notify_all();
        join_workers();
        lock.lock();
        unloading = false;
        started = false;
        fatal_error.reset(); // a started worker may have failed meanwhile
        claimed_pages.clear();
        run_requests.clear();
        ++batch_generation;
        throw std::runtime_error(std::string("could not start the run: ") + exc.what());
      }
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::has_run() const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    return started;
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::run_is_terminal() const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    return tasks_remaining == 0;
  }

  template<typename Derived, typename ResultType>
  std::vector<run_request> docling_threaded_base<Derived, ResultType>::scheduled_run() const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    const auto shared_config = std::make_shared<const pdflib::decode_config>(config);
    std::vector<run_request> requests;
    requests.reserve(key2scheduled_pages.size());
    for(const auto& [key, pages] : key2scheduled_pages)
      {
        requests.push_back({key, pages, shared_config});
      }
    return requests;
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::maybe_release_native_memory()
  {
    const int every_n = config.release_native_memory_every_n_pages;
    if(every_n <= 0)
      {
        return;
      }

    const int processed = total_processed_pages.fetch_add(1, std::memory_order_relaxed) + 1;
    if((processed % every_n) == 0)
      {
        release_native_memory(processed);
        LOG_S(INFO) << "released native memory after " << processed << " pages"; // the count test's record
      }
  }

  template<typename Derived, typename ResultType>
  bool docling_threaded_base<Derived, ResultType>::all_scheduled_work_completed() const
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    return active_workers == 0 and tasks_remaining == 0;
  }

  template<typename Derived, typename ResultType>
  std::optional<std::pair<const run_request*, int>>
  docling_threaded_base<Derived, ResultType>::take_task()
  {
    std::lock_guard<std::mutex> lock(queue_mutex);
    if(task_queue.empty())
      {
        return std::nullopt;
      }

    const auto [index, page] = task_queue.front();
    task_queue.pop_front();
    const run_request* request = &run_requests[index];
    ++claimed_pages.at(request->key);
    return std::make_pair(request, static_cast<int>(page));
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::publish_result(ResultType result)
  {
    std::unique_lock<std::mutex> lock(queue_mutex);
    const auto can_publish = [this, &result]() {
      return shutdown_requested or fatal_error or cancelled_keys.contains(result.doc_key)
        or static_cast<int>(results_queue.size()) < max_concurrent_results;
    };
    if(not can_publish())
      {
        static_cast<Derived*>(this)->on_publish_waiting();
      }
    cv_results_consumed.wait(lock, can_publish);

    --claimed_pages.at(result.doc_key);
    if(shutdown_requested or fatal_error or cancelled_keys.contains(result.doc_key))
      {
        return;
      }

    results_queue.push_back(std::move(result));
    lock.unlock();
    cv_results_available.notify_one();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::finish_worker()
  {
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      --active_workers;
    }
    cv_results_available.notify_all();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::fail_run(const char* cause) noexcept
  {
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      if(not fatal_error)
        {
          try
            {
              fatal_error = std::string("threaded worker failed outside a page: ") + cause;
            }
          catch(...)
            {
              fatal_error.emplace(); // out of memory for the message; the state still holds
            }
        }
      // As in shutdown_workers: no queued work or buffered result survives.
      tasks_remaining = 0;
      task_queue.clear();
    }
    cv_results_consumed.notify_all();
    cv_results_available.notify_all();
    // Buffered results die outside the lock (decoders log), one at a time: no new deque.
    for(std::unique_lock<std::mutex> lock(queue_mutex); not results_queue.empty(); lock.lock())
      {
        ResultType evicted = std::move(results_queue.front());
        results_queue.pop_front();
        lock.unlock();
      }
  }

  template<typename Derived, typename ResultType>
  std::pair<run_state, ResultType> docling_threaded_base<Derived, ResultType>::next()
  {
    std::unique_lock<std::mutex> lock(queue_mutex);

    const auto generation = batch_generation;
    const auto ready = [this, generation]() {
      return generation != batch_generation or shutdown_requested or fatal_error
        or not results_queue.empty() or tasks_remaining == 0 or active_workers == 0;
    };
    if(not ready())
      {
        static_cast<Derived*>(this)->on_consumer_waiting();
      }
    cv_results_available.wait(lock, ready);

    if(fatal_error)
      {
        ResultType failed;
        failed.error_message = *fatal_error;
        return {run_state::fatal, std::move(failed)};
      }

    if(generation != batch_generation or results_queue.empty())
      {
        // Destruction cancels too.
        const bool cancelled = generation == batch_generation and (run_cancelled or shutdown_requested);
        return {cancelled ? run_state::cancelled : run_state::done, ResultType{}};
      }

    ResultType result = std::move(results_queue.front());
    results_queue.pop_front();
    const bool completed = --tasks_remaining == 0;

    lock.unlock();

    cv_results_consumed.notify_one();
    if(completed)
      {
        cv_results_available.notify_all();
      }

    const auto state = result.success ? run_state::page : run_state::page_error;
    return {state, std::move(result)};
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::cancel_run()
  {
    // Keep evicted payloads alive until after the queue lock is released.
    std::deque<ResultType> evicted;
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      // Terminal runs (done, cancelled, fatal) and no run: nothing to cancel.
      if(not started or fatal_error or tasks_remaining == 0)
        {
          return;
        }
      run_cancelled = true;
      for(const auto& request : run_requests)
        {
          cancelled_keys.insert(request.key);
        }
      // Claimed pages are discarded at publication (their keys are cancelled).
      task_queue.clear();
      results_queue.swap(evicted);
      tasks_remaining = 0;
    }
    cv_results_consumed.notify_all();
    cv_results_available.notify_all();
  }

  template<typename Derived, typename ResultType>
  void docling_threaded_base<Derived, ResultType>::end_run()
  {
    cancel_run();
    std::unique_lock<std::mutex> lock(queue_mutex);
    if(not started)
      {
        return;
      }
    if(unloading)
      {
        throw std::runtime_error("Cannot end a run while an unload is in progress");
      }
    if(not workers.empty())
      {
        unloading = true;
        lock.unlock();
        join_workers();
        lock.lock();
        unloading = false;
      }
    reset_after_completion();
  }

  template<typename Derived, typename ResultType>
  const pdflib::decode_config& docling_threaded_base<Derived, ResultType>::get_decode_config() const
  {
    return config;
  }

}

#endif
