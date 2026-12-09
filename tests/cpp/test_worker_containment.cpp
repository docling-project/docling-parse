// SPDX-License-Identifier: MIT
//
// Worker containment (step 2c, D-R7): a throw outside a page puts the run in a
// terminal fatal state; the consumer sees it, blocked threads wake, workers
// join, and std::terminate is never reached. A thread that cannot start (L31)
// fails the start on the caller's thread and leaves the engine reusable.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <limits>
#include <semaphore>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <engine/docling_threaded_base.h>
#include <engine/docling_threaded_parser.h>
#include <parse/qpdf/page_error.h>

namespace
{
  using namespace std::chrono_literals;
  using docling::run_state;

  constexpr const char* fatal_prefix = "threaded worker failed outside a page: ";

  void require(bool condition, const std::string& message)
  {
    if(not condition)
      {
        std::cerr << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  // The cause a fatal next() carries; fails the test for any other state.
  template<typename Result>
  std::string fatal_of(const std::pair<run_state, Result>& next)
  {
    require(next.first == run_state::fatal, "the run is not fatal");
    return next.second.error_message;
  }

  void require_fatal(const std::string& message, const std::string& cause)
  {
    require(message == fatal_prefix + cause, "unexpected fatal message: " + message);
  }

  class failing_engine :
    public docling::docling_threaded_base<failing_engine, docling::page_decode_result>
  {
  public:

    failing_engine(int threads, int capacity): docling_threaded_base("fatal", threads, capacity, {}) {}

    ~failing_engine()
    {
      shutdown_workers();
    }

    void add_schedule(const std::string& key, std::vector<int> pages)
    {
      key2doc.emplace(key, nullptr);
      std::erase_if(schedule, [&key](const auto& request) { return request.key == key; }); // a reload
      schedule.push_back({key, std::move(pages), std::make_shared<const pdflib::decode_config>()});
    }

    void start()
    {
      start_run(schedule);
    }

    std::vector<docling::run_request> schedule;

    void worker_loop()
    {
      construct_worker_cache();
      while(auto task = take_task())
        {
          const auto& [request, page] = *task;
          docling::page_decode_result result;
          result.doc_key = request->key;
          result.page_number = page;
          result.success = true;
          // A buffered result must die outside queue_mutex (its destructor may log or take locks).
          result.page = decltype(result.page)(nullptr, [this](auto) {
            auto probe = std::async(std::launch::async, [this] { return all_scheduled_work_completed(); });
            require(probe.wait_for(5s) == std::future_status::ready, "a result was destroyed under queue_mutex");
          });
          before_publish(page);
          publish_result(std::move(result));
        }
    }

    // Injection points outside a page: per-worker setup and publication.
    std::function<void()> construct_worker_cache = [] {};
    std::function<void(int)> before_publish = [](int) {};
    std::function<void()> publish_waiting = [] {};
    void on_publish_waiting() { publish_waiting(); }
    std::function<void(int)> worker_starting = [](int) {};
    void on_worker_starting(int index) { worker_starting(index); }
  };

  void throw_while_constructing_worker_cache()
  {
    std::binary_semaphore go{0};
    failing_engine engine(2, 4);
    engine.add_schedule("document", {0, 1, 2});
    engine.construct_worker_cache = [&] {
      require(go.try_acquire_for(5s), "the consumer did not start");
      go.release();
      throw std::runtime_error("cache construction failed");
    };

    engine.start();
    auto consumer = std::async(std::launch::async, [&] { return fatal_of(engine.next()); });
    go.release();
    require(consumer.wait_for(5s) == std::future_status::ready, "the fatal state did not wake the consumer");
    require_fatal(consumer.get(), "cache construction failed");
    // Terminal: the next look at the run reports the same cause.
    require_fatal(fatal_of(engine.next()), "cache construction failed");
    require_fatal(fatal_of(engine.next()), "cache construction failed");
    engine.cancel_document("document");
    engine.cancel_run();

    engine.unload_all_documents();
    require(engine.all_scheduled_work_completed(), "workers did not join after the fatal state");

    // Unloading every document ends the fatal run; the engine runs again.
    engine.construct_worker_cache = [] {};
    engine.add_schedule("document", {0});
    engine.start();
    const auto [state, result] = engine.next();
    require(state == run_state::page and result.page_number == 0, "the restarted run lost its page");
    require(engine.next().first == run_state::done, "the restarted run did not end");
  }

  void throw_non_std_exception_around_publish_with_full_queue()
  {
    // Page 0 fills the only result slot, page 1 waits for capacity, page 2 throws.
    std::binary_semaphore waiting{0};
    failing_engine engine(3, 1);
    engine.add_schedule("document", {0, 1, 2});
    engine.publish_waiting = [&] { waiting.release(); };
    engine.before_publish = [&](int page) {
      if(page < 2)
        {
          return;
        }
      // fail_run needs queue_mutex, which the producer releases only inside its wait.
      require(waiting.try_acquire_for(5s), "no producer waited for capacity");
      throw 42;
    };

    // Nothing is consumed, so only the fatal state can release a producer blocked
    // on the full queue; spin until every worker exited (the ctest timeout bounds this).
    engine.start();
    while(not engine.all_scheduled_work_completed()) {}
    require_fatal(fatal_of(engine.next()), "unknown exception");
    // A producer still blocked on the full queue would make this join hang.
    engine.unload_all_documents();
    require(engine.all_scheduled_work_completed(), "workers did not join after the fatal state");
  }

  std::string minimal_pdf()
  {
    const char* objects[] = {
      "<< /Type /Catalog /Pages 2 0 R >>",
      "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
      "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>",
    };
    std::string pdf = "%PDF-1.4\n";
    std::string xref = "xref\n0 4\n0000000000 65535 f \n";
    for(int i = 0; i < 3; ++i)
      {
        char entry[21];
        std::snprintf(entry, sizeof(entry), "%010zu 00000 n \n", pdf.size());
        xref += entry;
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
      }
    const auto startxref = pdf.size();
    return pdf + xref + "trailer\n<< /Size 4 /Root 1 0 R >>\nstartxref\n"
      + std::to_string(startxref) + "\n%%EOF\n";
  }

  // The real parser's eager render builds the worker's glyph cache per request, inside the page: its
  // failure is that page's error, the run goes on to its end.
  void real_parser_fails_constructing_worker_cache()
  {
    pdflib::render_config render_config;
    // The per-worker glyph cache reserves its capacity: this throws std::length_error.
    render_config.glyph_bbox_cache_capacity = std::numeric_limits<std::size_t>::max();
    docling::docling_threaded_parser parser("fatal", 2, 4, {});

    require(parser.load_document_from_buffer("document", std::make_shared<std::string>(minimal_pdf()), std::nullopt),
            "the minimal PDF did not load");
    parser.start_run({{"document", {0}, std::make_shared<const pdflib::decode_config>(),
                       std::make_shared<const pdflib::render_config>(render_config)}});
    const auto [state, result] = parser.next();
    require(state == run_state::page_error and not result.success, "the failed cache did not fail the page");
    require(parser.next().first == run_state::done, "the run did not end after the page error");
    // Destruction joins the workers without an unload.
  }

  // L31: worker `failing` cannot start; the start fails loudly, joins what it
  // started, and the engine runs again with every page.
  void thread_start_failure_rolls_back(int failing)
  {
    failing_engine engine(2, 4);
    engine.add_schedule("document", {0, 1, 2});
    engine.worker_starting = [failing](int index) {
      if(index == failing)
        {
          throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again),
                                  "thread start");
        }
    };

    std::string message;
    try
      {
        engine.start();
      }
    catch(const std::runtime_error& exc)
      {
        message = exc.what();
      }
    require(message.starts_with("could not start the run: thread start"),
            "a thread start failure was not reported: " + message);
    require(not engine.has_run(), "a failed start left a run behind");
    require(engine.all_scheduled_work_completed(), "workers started before the failure did not join");

    engine.worker_starting = [](int) {};
    engine.start();
    std::vector<int> pages;
    for(auto next = engine.next(); next.first == run_state::page; next = engine.next())
      {
        pages.push_back(next.second.page_number);
      }
    std::sort(pages.begin(), pages.end());
    require(pages == std::vector<int>{0, 1, 2}, "the run after a failed start lost pages");
    engine.unload_all_documents();
  }

  // The page-error classifier (L190): the categories no conformance fixture produces.
  void page_error_categories()
  {
    const auto category = [](auto&& error) {
      return pdflib::page_error_category(std::make_exception_ptr(error));
    };
    require(category(QPDFExc(qpdf_e_unsupported, "f", "", 0, "x")) == "unsupported", "unsupported");
    require(category(QPDFExc(qpdf_e_damaged_pdf, "f", "", 0, "x")) == "damaged", "qpdf damaged");
    require(category(QPDFExc(qpdf_e_system, "f", "", 0, "x")) == "io", "io");
    require(category(pdflib::missing_page_object_error("x")) == "damaged", "missing object");
    require(category(std::bad_alloc()) == "internal", "out of memory");
    require(category(std::runtime_error("x")) == "unknown", "unknown");
  }
}

int main()
{
  std::set_terminate([] {
    std::cerr << "std::terminate was called" << std::endl;
    std::_Exit(EXIT_FAILURE);
  });

  throw_while_constructing_worker_cache();
  throw_non_std_exception_around_publish_with_full_queue();
  real_parser_fails_constructing_worker_cache();
  thread_start_failure_rolls_back(0);
  thread_start_failure_rolls_back(1);
  page_error_categories();
}
