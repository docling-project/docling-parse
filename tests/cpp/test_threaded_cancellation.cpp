// SPDX-License-Identifier: MIT

#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <semaphore>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <engine/docling_threaded_base.h>
// Compile guard: the engine classes build without Python (step 2b exit).
#include <engine/docling_editor.h>
#include <engine/docling_threaded_parser.h>

namespace
{
  using namespace std::chrono_literals;
  using docling::run_state;

  void require(bool condition, const char* message)
  {
    if(not condition)
      {
        std::cerr << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  class gated_parser :
    public docling::docling_threaded_base<gated_parser, docling::page_decode_result>
  {
  public:

    explicit gated_parser(int capacity): docling_threaded_base("fatal", 1, capacity, {}) {}

    ~gated_parser()
    {
      shutdown_workers();
    }

    void add_schedule(const std::string& key, std::vector<int> pages)
    {
      key2doc.emplace(key, nullptr);
      schedule.push_back({key, std::move(pages), std::make_shared<const pdflib::decode_config>()});
    }

    std::string first_key() const
    {
      return schedule.front().key;
    }

    void start()
    {
      start_run(schedule);
    }

    std::vector<docling::run_request> schedule;

    void worker_loop()
    {
      while(auto task = take_task())
        {
          const auto& [request, page] = *task;
          const auto& key = request->key;
          docling::page_decode_result result;
          result.doc_key = key;
          result.page_number = page;
          result.success = true;
          before_publish(key, page);
          publish_result(std::move(result));
          after_publish(key, page);
        }
    }

    std::function<void(const std::string&, int)> before_publish = [](const auto&, int) {};
    std::function<void(const std::string&, int)> after_publish = [](const auto&, int) {};
    std::function<void()> unload_joining = [] {};
    void on_unload_joining() { unload_joining(); }
    std::function<void()> publish_waiting = [] {};
    void on_publish_waiting() { publish_waiting(); }
    std::function<void()> consumer_waiting = [] {};
    void on_consumer_waiting() { consumer_waiting(); }
  };

  void evict_buffered_results_and_end_iteration()
  {
    std::binary_semaphore claimed{0};
    std::binary_semaphore finish{0};
    gated_parser parser(2);
    parser.add_schedule("cancelled", {0, 1, 2, 3, 4});
    parser.before_publish = [&](const std::string&, int page) {
      if(page == 2)
        {
          claimed.release();
          require(finish.try_acquire_for(5s), "the third page was never released");
        }
    };

    require(parser.all_scheduled_work_completed(), "the schedule should be lazy");
    parser.start();
    require(claimed.try_acquire_for(5s), "the worker did not claim the third page");
    parser.cancel_document("cancelled");
    parser.cancel_document("cancelled");
    // Pages queued, buffered or claimed no longer count, so the run ends at once.
    require(parser.next().first == run_state::done, "a buffered result survived cancellation");
    finish.release();
    parser.unload_all_documents();
    require(parser.all_scheduled_work_completed(), "all workers and tasks should be finished");
  }

  void cancel_wakes_reader_and_unload_unlocks_while_joining()
  {
    std::binary_semaphore claimed{0};
    std::binary_semaphore finish{0};
    gated_parser parser(1);
    parser.add_schedule("cancelled", {0});
    parser.before_publish = [&](const std::string&, int) {
      claimed.release();
      require(finish.try_acquire_for(5s), "unload did not let the helper thread run");
    };

    parser.start();
    require(claimed.try_acquire_for(5s), "the worker did not claim the page");
    std::binary_semaphore consuming{0};
    auto consumer = std::async(std::launch::async, [&] {
      consuming.release();
      return parser.next().first;
    });
    require(consuming.try_acquire_for(5s), "the consumer did not start");
    require(consumer.wait_for(20ms) == std::future_status::timeout, "the reader should wait before cancellation");
    parser.cancel_document("cancelled");
    require(consumer.wait_for(2s) == std::future_status::ready, "cancellation did not wake the reader");
    require(consumer.get() == run_state::done, "a cancelled page reached the reader");
    require(not parser.all_scheduled_work_completed(), "the cancelled worker is still active");

    std::binary_semaphore joining{0};
    parser.unload_joining = [&] { joining.release(); };
    auto helper_thread = std::async(std::launch::async, [&] {
      require(joining.try_acquire_for(5s), "unload did not reach its join");
      try
        {
          parser.find_document("cancelled");
        }
      catch(const std::runtime_error&)
        {
          require(false, "unload erased the document before joining");
        }
      try
        {
          parser.start();
          require(false, "a run started during an unload");
        }
      catch(const std::runtime_error&)
        {}
      try
        {
          parser.unload_all_documents();
          require(false, "a second unload overlapped the join");
        }
      catch(const std::runtime_error&)
        {}
      finish.release();
    });
    require(parser.unload_document("cancelled"), "the document was not removed after joining");
    helper_thread.get();
    require(parser.all_scheduled_work_completed(), "all workers and tasks should be finished");
  }

  void discard_without_waiting_for_result_capacity()
  {
    std::binary_semaphore publishing{0};
    std::binary_semaphore published{0};
    gated_parser parser(1);
    parser.add_schedule("a", {0});
    parser.add_schedule("b", {0});
    const auto keep = parser.first_key();
    const std::string cancel = keep == "a" ? "b" : "a";

    // By the time the second document's page is claimed, the only result
    // slot holds the first document's page. Leave it there during cancellation.
    parser.before_publish = [&](const std::string& key, int) {
      if(key == cancel) { publishing.release(); }
    };
    parser.after_publish = [&](const std::string& key, int) {
      if(key == cancel) { published.release(); }
    };

    parser.start();
    require(publishing.try_acquire_for(5s), "the worker did not reach publication");
    parser.cancel_document(cancel);
    require(published.try_acquire_for(5s), "the cancelled page is still waiting for result capacity");
    const auto [state, result] = parser.next();
    require(state == run_state::page and result.doc_key == keep, "cancellation evicted another document's result");
    require(parser.next().first == run_state::done, "the discarded result still counts as outstanding");
    parser.unload_all_documents();
    require(parser.all_scheduled_work_completed(), "a discarded result was counted twice");
  }

  void destroy_with_full_result_queue()
  {
    std::binary_semaphore publishing{0};
    std::binary_semaphore finish{0};
    auto parser = std::make_unique<gated_parser>(1);
    parser->add_schedule("document", {0, 1, 2});
    parser->before_publish = [&](const std::string&, int page) {
      require(page < 2, "the worker claimed a page during shutdown");
      if(page == 1)
        {
          publishing.release();
          require(finish.try_acquire_for(5s), "destruction did not let the helper thread run");
        }
    };

    parser->start();
    require(publishing.try_acquire_for(5s), "the worker did not reach the full result queue");

    auto helper_thread = std::async(std::launch::async, [&] {
      finish.release();
    });
    parser.reset();
    helper_thread.get();
  }

  // Empty queue: the consumer waits in next(); cancel_run from another thread wakes it.
  void cancel_run_wakes_waiting_consumer()
  {
    std::binary_semaphore claimed{0};
    std::binary_semaphore finish{0};
    std::binary_semaphore waiting{0};
    gated_parser parser(2);
    parser.add_schedule("document", {0});
    parser.before_publish = [&](const std::string&, int) {
      claimed.release();
      require(finish.try_acquire_for(5s), "the page was never released");
    };
    parser.consumer_waiting = [&] { waiting.release(); };

    parser.start();
    require(claimed.try_acquire_for(5s), "the worker did not claim the page");
    auto consumer = std::async(std::launch::async, [&] { return parser.next().first; });
    require(waiting.try_acquire_for(5s), "the consumer did not wait");
    parser.cancel_run();
    require(consumer.wait_for(2s) == std::future_status::ready, "cancel_run did not wake the consumer");
    require(consumer.get() == run_state::cancelled, "a cancelled run did not end cancelled");
    require(parser.next().first == run_state::cancelled, "the cancelled state is not terminal");
    finish.release();
    parser.end_run();
    require(not parser.has_run() and parser.all_scheduled_work_completed(), "end_run left the run behind");
  }

  // Full queue: a producer waits for capacity; cancel_run releases it; a new run follows.
  void cancel_run_with_full_queue_then_second_run()
  {
    std::binary_semaphore waiting{0};
    gated_parser parser(1);
    parser.add_schedule("document", {0, 1, 2});
    parser.publish_waiting = [&] { waiting.release(); };

    parser.start();
    require(waiting.try_acquire_for(5s), "no producer waited for capacity");
    try
      {
        parser.start();
        require(false, "a second run started while one is running");
      }
    catch(const std::runtime_error&)
      {}
    parser.cancel_run();
    parser.cancel_run();
    require(parser.next().first == run_state::cancelled, "a buffered result survived cancel_run");
    // A producer still blocked on the full queue would make this join hang.
    parser.end_run();
    require(not parser.has_run() and parser.all_scheduled_work_completed(), "end_run left the run behind");

    parser.publish_waiting = [] {};
    parser.start();
    std::vector<int> pages;
    for(auto [state, result] = parser.next(); state == run_state::page; std::tie(state, result) = parser.next())
      {
        pages.push_back(result.page_number);
      }
    require(pages == std::vector<int>{0, 1, 2}, "the second run did not deliver every page");
    parser.cancel_run(); // after the end: no-op
    require(parser.next().first == run_state::done, "cancel_run changed a finished run");
    parser.end_run();
  }
}

int main()
{
  evict_buffered_results_and_end_iteration();
  cancel_wakes_reader_and_unload_unlocks_while_joining();
  discard_without_waiting_for_result_capacity();
  destroy_with_full_result_queue();
  cancel_run_wakes_waiting_consumer();
  cancel_run_with_full_queue_then_second_run();
}
