// SPDX-License-Identifier: MIT
// The CLI's per-file writer (app/cli/output.h) with synthetic pages, no engine (scoping review/cli-scoping.md §5,
// rev 4.1): pages put late and out of order across runs into a slow sink come out in page order, with at most two
// runs' pages outstanding; a sink that fails after writing has started stops the file and leaves no temporary file.

#include "cli/output.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>

namespace
{
  using namespace docling_pdf_cli;

  int failures = 0;

  void check(bool ok, const char* what)
  {
    if(not ok)
      {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
      }
  }

  // Records the bytes, sleeps per write, and throws WriteError at write number `fail_at` (0: never).
  class TestSink final : public Sink
  {
  public:
    TestSink(std::string& bytes, bool& committed, bool& discarded, int fail_at = 0):
      bytes_(bytes), committed_(committed), discarded_(discarded), fail_at_(fail_at) {}
    void write(std::string_view b) override
    {
      std::this_thread::sleep_for(std::chrono::microseconds(200));
      if(++writes_ == fail_at_) { throw docling_pdf::WriteError("test sink fails"); }
      bytes_ += b;
    }
    void commit() override { committed_ = true; }
    void discard() noexcept override { discarded_ = true; }

  private:
    std::string& bytes_;
    bool& committed_;
    bool& discarded_;
    int fail_at_, writes_ = 0;
  };

  std::string chunk(int page) { return "p" + std::to_string(page); }

  // Runs of `per_run` pages, each run's pages put in shuffled order by `threads` workers with random delays.
  void ordered_across_runs()
  {
    const int runs = 4, per_run = 8, threads = 4;
    std::vector<int> pages;
    for(int p = 1; p <= runs * per_run; ++p) { pages.push_back(p); }
    std::string bytes;
    bool committed = false, discarded = false;
    PageOrderWriter writer(std::make_unique<TestSink>(bytes, committed, discarded), pages, "H\n", "|");
    RunWindow window;
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::pair<int, std::size_t>> queue; // (page, run)
    bool closed = false;
    std::atomic<std::size_t> max_outstanding{0}, max_held{0};
    std::vector<std::thread> workers;
    for(int t = 0; t < threads; ++t)
      {
        workers.emplace_back([&, t] {
          std::mt19937 random(static_cast<unsigned>(t));
          while(true)
            {
              std::pair<int, std::size_t> item;
              {
                std::unique_lock<std::mutex> lock(m);
                cv.wait(lock, [&] { return closed or not queue.empty(); });
                if(queue.empty()) { return; }
                item = queue.front();
                queue.pop_front();
              }
              std::this_thread::sleep_for(std::chrono::microseconds(random() % 3000));
              // page 5 fails: done, nothing written
              writer.put(item.first, item.first == 5 ? std::nullopt : std::optional<std::string>(chunk(item.first)));
              max_held = std::max<std::size_t>(max_held, writer.held());
              window.done(item.second);
            }
        });
      }
    std::mt19937 random(7);
    for(int r = 0; r < runs; ++r)
      {
        check(window.admit(static_cast<std::size_t>(r), per_run), "admit");
        max_outstanding = std::max<std::size_t>(max_outstanding, window.outstanding());
        std::vector<int> part(pages.begin() + r * per_run, pages.begin() + (r + 1) * per_run);
        std::shuffle(part.begin(), part.end(), random);
        {
          std::lock_guard<std::mutex> lock(m);
          for(const int p : part) { queue.emplace_back(p, r); }
        }
        cv.notify_all();
      }
    {
      std::lock_guard<std::mutex> lock(m);
      closed = true;
    }
    cv.notify_all();
    for(auto& w : workers) { w.join(); }
    std::string expected = "H\n";
    for(const int p : pages)
      {
        if(p == 5) { continue; }
        expected += (p == 1 ? "" : "|") + chunk(p);
      }
    check(bytes == expected, "pages in page order, a failed page left out");
    check(committed and not discarded and writer.committed(), "committed after the last page");
    check(max_outstanding <= 2 * per_run, "at most two runs outstanding");
    check(max_held <= 2 * per_run, "at most two runs held");
  }

  void failing_sink()
  {
    std::string bytes;
    bool committed = false, discarded = false;
    PageOrderWriter writer(std::make_unique<TestSink>(bytes, committed, discarded, 3), {1, 2, 3, 4});
    writer.put(1, chunk(1));
    writer.put(2, chunk(2));
    bool threw = false;
    try
      {
        writer.put(3, chunk(3));
      }
    catch(const docling_pdf::WriteError&)
      {
        threw = true;
      }
    writer.put(4, chunk(4)); // ignored after the failure
    check(threw and discarded and not committed and not writer.committed(), "a failing sink stops the file");
  }

  std::size_t files_in(const fs::path& dir)
  {
    std::size_t n = 0;
    for([[maybe_unused]] const auto& e : fs::directory_iterator(dir)) { ++n; }
    return n;
  }

  void file_sink(const fs::path& dir)
  {
    const fs::path done = dir / "done.txt", stopped = dir / "stopped.txt";
    {
      PageOrderWriter writer(std::make_unique<FileSink>(done), {1, 2});
      writer.put(2, chunk(2));
      writer.put(1, chunk(1));
    }
    std::ifstream f(done, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    check(text == "p1p2", "a finished file is renamed onto its target");
    write_file(stopped, "old");
    {
      PageOrderWriter writer(std::make_unique<FileSink>(stopped), {1, 2});
      writer.put(1, chunk(1)); // the second never comes: the command stops
    }
    std::ifstream g(stopped, std::ios::binary);
    const std::string old((std::istreambuf_iterator<char>(g)), std::istreambuf_iterator<char>());
    check(old == "old", "a stopped file leaves its target unchanged");
    check(files_in(dir) == 2, "no temporary file is left");
    bool threw = false;
    try
      {
        FileSink folder(dir);
      }
    catch(const docling_pdf::WriteError&)
      {
        threw = true;
      }
    check(threw, "a folder as the output is a write error");
  }

  void window_stop()
  {
    RunWindow window;
    window.admit(0, 1);
    window.admit(1, 1);
    std::thread t([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      window.stop();
    });
    check(not window.admit(2, 1), "stop() wakes a blocked admit");
    t.join();
  }
}

int main()
{
  const fs::path dir = fs::temp_directory_path() / ("cli_writer_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir);
  ordered_across_runs();
  failing_sink();
  file_sink(dir);
  window_stop();
  fs::remove_all(dir);
  if(failures == 0) { std::printf("cli_writer: OK\n"); }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
