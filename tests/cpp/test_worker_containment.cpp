// SPDX-License-Identifier: MIT
//
// Worker containment (step 2c, D-R7): a throw outside a page puts the run in a
// terminal fatal state; the consumer sees it, blocked threads wake, workers
// join, and std::terminate is never reached.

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

#include <engine/docling_threaded_base.h>
#include <engine/docling_threaded_renderer.h>

namespace
{
  using namespace std::chrono_literals;

  constexpr const char* fatal_prefix = "threaded worker failed outside a page: ";

  void require(bool condition, const std::string& message)
  {
    if(not condition)
      {
        std::cerr << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  // The message of the exception `call` throws; fails the test if it does not throw.
  template<typename Call>
  std::string runtime_error_of(Call&& call, const std::string& what)
  {
    try
      {
        call();
      }
    catch(const std::runtime_error& exc)
      {
        return exc.what();
      }
    require(false, what + " did not throw after a fatal failure");
    return {};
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
      key2scheduled_pages.emplace(key, std::move(pages));
    }

    void worker_loop()
    {
      construct_worker_cache();
      while(auto task = take_task())
        {
          const auto& [key, page] = *task;
          docling::page_decode_result result;
          result.doc_key = key;
          result.page_number = page;
          result.success = true;
          // Real decoders log when destroyed; a buffered result must die outside queue_mutex.
          result.page_decoder = decltype(result.page_decoder)(nullptr, [this](auto) {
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

    require(engine.has_tasks(), "the document should have scheduled work");
    auto consumer = std::async(std::launch::async, [&] {
      return runtime_error_of([&] { engine.get_task(); }, "get_task");
    });
    go.release();
    require(consumer.wait_for(5s) == std::future_status::ready, "the fatal state did not wake the consumer");
    require_fatal(consumer.get(), "cache construction failed");
    // Terminal: the next look at the run reports the same cause.
    require_fatal(runtime_error_of([&] { engine.has_tasks(); }, "has_tasks"), "cache construction failed");
    require_fatal(runtime_error_of([&] { engine.get_task(); }, "get_task"), "cache construction failed");
    engine.cancel_document("document");

    engine.unload_all_documents();
    require(engine.all_scheduled_work_completed(), "workers did not join after the fatal state");

    // Unloading every document ends the fatal run; the engine runs again.
    engine.construct_worker_cache = [] {};
    engine.add_schedule("document", {0});
    require(engine.has_tasks(), "the engine did not restart after unload");
    require(engine.get_task().page_number == 0, "the restarted run lost its page");
    require(not engine.has_tasks(), "the restarted run did not end");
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
    // on the full queue; spin until has_tasks reports it (the ctest timeout bounds this).
    require_fatal(runtime_error_of([&] { while(engine.has_tasks()) {} }, "has_tasks"), "unknown exception");
    require_fatal(runtime_error_of([&] { engine.get_task(); }, "get_task"), "unknown exception");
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

  void real_renderer_fails_constructing_worker_cache()
  {
    pdflib::render_config render_config;
    // The per-worker glyph cache reserves its capacity: this throws std::length_error.
    render_config.glyph_bbox_cache_capacity = std::numeric_limits<std::size_t>::max();
    docling::docling_threaded_renderer renderer("fatal", 2, 4, {}, render_config);

    const auto pdf = minimal_pdf();
    require(renderer.load_document_from_bytesio(
              "document", std::as_bytes(std::span(pdf.data(), pdf.size())), std::nullopt),
            "the minimal PDF did not load");
    require(renderer.has_tasks(), "the document should have scheduled work");
    const auto message = runtime_error_of([&] { renderer.get_task(); }, "get_task");
    require(message.starts_with(fatal_prefix), "unexpected fatal message: " + message);
    // Destruction joins the failed workers without an unload.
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
  real_renderer_fails_constructing_worker_cache();
}
