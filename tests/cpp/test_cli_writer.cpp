// SPDX-License-Identifier: MIT
// The CLI's per-file writer (app/cli/output.h) with synthetic pages, no engine (scoping review/cli-scoping.md §5,
// rev 4.1): pages put late and out of order across runs into a slow sink come out in page order, with at most two
// runs' pages outstanding; a sink that fails after writing has started stops the file and leaves no temporary file.
// The same through the writer pool (§2.6): two files across slices, and a batch that stops on a failing sink.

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
#include <stdexcept>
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
    write_file(stopped, "old", dir / "input.pdf");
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

    // Two outputs of one command that are one file: the second is refused and the first stays (review finding 2).
    const fs::path twice = dir / "twice.txt";
    write_file(twice, "first", dir / "input.pdf");
    threw = false;
    try
      {
        write_file(twice, "second", dir / "input.pdf");
      }
    catch(const docling_pdf::InvalidArgumentError&)
      {
        threw = true;
      }
    std::ifstream t(twice, std::ios::binary);
    const std::string first((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>());
    check(threw and first == "first", "a second output onto one file is refused");
    // An output that is the input is refused before its sink is made (review finding 1).
    threw = false;
    try
      {
        write_file(dir / "." / "done.txt", "x", done);
      }
    catch(const docling_pdf::InvalidArgumentError&)
      {
        threw = true;
      }
    check(threw, "an output that is the input is refused");
    check(files_in(dir) == 3, "no temporary file is left after a refusal");
  }

  // A page's task as the CLI posts it (app/docling_pdf_cli.cpp, post_page): a random delay for the serializing, the
  // put, then done; a failure stops the window.
  void post(WriterPool& pool, RunWindow& window, std::size_t run, PageOrderWriter& writer, int page, unsigned seed)
  {
    pool.post([&window, &writer, run, page, seed] {
      try
        {
          std::this_thread::sleep_for(std::chrono::microseconds(std::mt19937(seed)() % 2000));
          writer.put(page, chunk(page));
          window.done(run);
        }
      catch(...)
        {
          window.stop();
          throw;
        }
    });
  }

  // The writer pool over a batch of two files in runs of 8 pages, file A's 20 pages in three slices with file B's 12
  // pages after them, each run's pages posted shuffled: both files in page order, at most two runs outstanding.
  void pool_across_slices()
  {
    const std::size_t per_run = 8;
    std::vector<std::pair<int, int>> flat; // (file, page)
    std::vector<int> pages_a, pages_b;
    for(int p = 1; p <= 20; ++p)
      {
        flat.emplace_back(0, p);
        pages_a.push_back(p);
      }
    for(int p = 1; p <= 12; ++p)
      {
        flat.emplace_back(1, p);
        pages_b.push_back(p);
      }
    std::string bytes[2];
    bool committed[2] = {}, discarded[2] = {};
    PageOrderWriter a(std::make_unique<TestSink>(bytes[0], committed[0], discarded[0]), pages_a, "A\n", "|");
    PageOrderWriter b(std::make_unique<TestSink>(bytes[1], committed[1], discarded[1]), pages_b, "B\n", "|");
    PageOrderWriter* writers[2] = {&a, &b};
    RunWindow window;
    std::size_t max_outstanding = 0;
    {
      WriterPool pool(4);
      std::mt19937 random(11);
      for(std::size_t start = 0, run = 0; start < flat.size(); start += per_run, ++run)
        {
          check(window.admit(run, per_run), "admit");
          max_outstanding = std::max(max_outstanding, window.outstanding());
          std::vector<std::pair<int, int>> part(flat.begin() + static_cast<std::ptrdiff_t>(start),
                                                flat.begin() + static_cast<std::ptrdiff_t>(start + per_run));
          std::shuffle(part.begin(), part.end(), random);
          for(const auto& [file, page] : part) { post(pool, window, run, *writers[file], page, random()); }
        }
      pool.finish(); // the batch ends
    }
    std::string want_a = "A\n", want_b = "B\n";
    for(const int p : pages_a) { want_a += (p == 1 ? "" : "|") + chunk(p); }
    for(const int p : pages_b) { want_b += (p == 1 ? "" : "|") + chunk(p); }
    check(bytes[0] == want_a and bytes[1] == want_b, "the pool writes each file in page order");
    check(committed[0] and committed[1] and not discarded[0] and not discarded[1], "the pool commits both files");
    check(max_outstanding <= 2 * per_run, "the pool keeps at most two runs outstanding");
    check(window.outstanding() == 0, "every page is done");
  }

  // Fails at write number `fail_at` of a FileSink.
  class FailingFileSink final : public Sink
  {
  public:
    FailingFileSink(const fs::path& target, int fail_at): file_(target), fail_at_(fail_at) {}
    void write(std::string_view b) override
    {
      if(++writes_ == fail_at_) { throw docling_pdf::WriteError("test file fails"); }
      file_.write(b);
    }
    void commit() override { file_.commit(); }
    void discard() noexcept override { file_.discard(); }

  private:
    FileSink file_;
    int fail_at_, writes_ = 0;
  };

  // A batch of three files on the pool: one finished, then a sink that fails after writing started while a third file
  // is half written. The pool stops (later posts ignored, the window stopped), finish() rethrows the write error, the
  // finished file stays and no temporary file is left.
  void pool_batch_stop(const fs::path& dir)
  {
    const fs::path root = dir / "batch";
    fs::create_directories(root);
    std::vector<int> pages = {1, 2, 3, 4};
    RunWindow window;
    bool threw = false;
    {
      PageOrderWriter one(std::make_unique<FileSink>(root / "one.txt"), pages);
      PageOrderWriter two(std::make_unique<FailingFileSink>(root / "two.txt", 2), pages);
      PageOrderWriter three(std::make_unique<FileSink>(root / "three.txt"), pages);
      WriterPool pool(3);
      check(window.admit(0, 4), "admit");
      for(const int p : pages) { post(pool, window, 0, one, p, static_cast<unsigned>(p)); }
      while(not one.committed() and not pool.failed()) { std::this_thread::yield(); }
      check(window.admit(1, 8), "admit");
      three.put(1, chunk(1)); // half written
      for(const int p : pages) { post(pool, window, 1, two, p, static_cast<unsigned>(p)); }
      while(not pool.failed()) { std::this_thread::yield(); }
      for(int p = 2; p <= 4; ++p) { post(pool, window, 1, three, p, static_cast<unsigned>(p)); } // ignored now
      check(not window.admit(3, 1), "the window is stopped");
      try
        {
          pool.finish();
        }
      catch(const docling_pdf::WriteError&)
        {
          threw = true;
        }
    } // the unfinished writers go: their temporary files are removed
    check(threw, "finish() rethrows the write error");
    std::ifstream f(root / "one.txt", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    check(text == "p1p2p3p4", "the finished file stays");
    check(files_in(root) == 1, "no temporary file and no unfinished file is left");
  }

  // A stopped batch (review finding 3): stop() after failed() rethrows a writer's own exception, which may not be a
  // dp::Error, and drops the queued tasks.
  void pool_stop_rethrows()
  {
    WriterPool pool(2);
    pool.post([] { throw std::runtime_error("no memory"); });
    while(not pool.failed()) { std::this_thread::yield(); }
    bool threw = false;
    try
      {
        pool.stop();
      }
    catch(const std::runtime_error&)
      {
        threw = true;
      }
    check(threw, "stop() rethrows the writer's exception");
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
  pool_across_slices();
  pool_batch_stop(dir);
  pool_stop_rethrows();
  fs::remove_all(dir);
  if(failures == 0) { std::printf("cli_writer: OK\n"); }
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
