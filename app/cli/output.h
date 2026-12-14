// SPDX-License-Identifier: MIT
// The CLI's outputs (scoping review/cli-scoping.md §1.7, §2.6): the output-path check, sinks that write through a
// temporary file and a rename, the per-file page-order writer, the run window that bounds output in memory, and the
// writer pool.

#ifndef DOCLING_PDF_CLI_OUTPUT_H
#define DOCLING_PDF_CLI_OUTPUT_H

#include <docling_pdf.hpp>

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace docling_pdf_cli
{
  namespace dp = docling_pdf;
  namespace fs = std::filesystem;

  // Paths reach the program as UTF-8 (wmain converts them on Windows); fs::path needs them as char8_t there.
  inline fs::path utf8_path(std::string_view utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

  inline std::string path_utf8(const fs::path& p)
  {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
  }

  // An existing output that is not a regular file (a FIFO, a device): refused with status 20 before anything is
  // written. Windows' device NUL (any case, in any folder) does not exist for fs::exists(), so it is named (L299).
  inline bool is_special_output(const fs::path& p)
  {
#if defined(_WIN32)
    if(_wcsicmp(p.filename().c_str(), L"NUL") == 0) { return true; }
#endif
    std::error_code ec;
    return fs::exists(p, ec) and not fs::is_regular_file(p, ec);
  }

  // The same file: by file identity (device and inode; Windows volume and file index) or by real path (links followed).
  inline bool same_file(const fs::path& a, const fs::path& b)
  {
    std::error_code ec;
    if(fs::equivalent(a, b, ec)) { return true; }
    const fs::path ra = fs::weakly_canonical(a, ec);
    if(ec) { return false; }
    const fs::path rb = fs::weakly_canonical(b, ec);
    return not ec and ra == rb;
  }

  // §1.7: no output is an input. "-" (stdout) is never one. InvalidArgumentError (status 20), before anything is written.
  inline void refuse_output_over_inputs(const std::string& output, const std::vector<std::string>& inputs)
  {
    if(output == "-") { return; }
    for(const std::string& in : inputs)
      {
        if(same_file(utf8_path(output), utf8_path(in)))
          {
            throw dp::InvalidArgumentError("the output " + output + " is the input " + in +
                                           " (only an edit's --in-place may replace its input)");
          }
      }
  }

  // ---- sinks ----------------------------------------------------------------

  // Where one output's bytes go. write() and commit() throw WriteError (status 12); discard() leaves nothing behind.
  class Sink
  {
  public:
    virtual ~Sink() = default;
    virtual void write(std::string_view bytes) = 0;
    virtual void commit() = 0;
    virtual void discard() noexcept = 0;
  };

  class StdoutSink final : public Sink
  {
  public:
    void write(std::string_view bytes) override
    {
      if(std::fwrite(bytes.data(), 1, bytes.size(), stdout) != bytes.size()) { throw dp::WriteError("cannot write to stdout"); }
    }
    void commit() override
    {
      if(std::fflush(stdout) != 0) { throw dp::WriteError("cannot write to stdout"); }
    }
    void discard() noexcept override { std::fflush(stdout); }
  };

  // A file written to a temporary name in the target's folder and renamed onto the target at commit, so a failure
  // leaves no partial file and an existing file is replaced whole. A link as the target writes its target.
  class FileSink final : public Sink
  {
  public:
    explicit FileSink(const fs::path& target)
    {
      std::error_code ec;
      target_ = fs::weakly_canonical(target, ec);
      if(ec) { target_ = fs::absolute(target); }
      if(fs::is_directory(target_, ec)) { throw dp::WriteError("cannot write " + path_utf8(target) + ": it is a folder"); }
      // The rename would replace a FIFO or a device (/dev/null as root), not write to it.
      if(is_special_output(target) or is_special_output(target_))
        {
          throw dp::InvalidArgumentError("the output " + path_utf8(target) + " is not a regular file (-o - writes to stdout)");
        }
      // An unguessable name, so no link can be planted at it in a shared folder (a seeded generator's names can be predicted).
      std::random_device rd;
      const std::uint64_t tag = (std::uint64_t(rd()) << 32) | rd();
      temp_ = target_.parent_path() / utf8_path("." + path_utf8(target_.filename()) + "." + std::to_string(tag) + ".tmp");
      file_.open(temp_, std::ios::binary | std::ios::trunc);
      if(not file_) { throw dp::WriteError("cannot create a file in " + path_utf8(target_.parent_path())); }
      open_ = true;
    }
    ~FileSink() override { discard(); }

    void write(std::string_view bytes) override
    {
      file_.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      if(not file_) { fail("cannot write"); }
    }

    void commit() override
    {
      file_.close();
      if(file_.fail()) { fail("cannot write"); }
      // Two outputs of one command that the file system makes one file (links, Unicode case or normalization) are
      // refused: an existing file's canonical path is its on-disk spelling. shortcut: process-wide, one command per process.
      static std::mutex m;
      static std::set<fs::path> committed;
      std::lock_guard<std::mutex> lock(m);
      std::error_code ec;
      const fs::path now = fs::weakly_canonical(target_, ec);
      if(not ec and committed.contains(now))
        {
          discard();
          throw dp::InvalidArgumentError("two outputs of this command are one file: " + path_utf8(target_));
        }
      fs::rename(temp_, target_, ec);
      if(ec) { fail("cannot rename the temporary file onto"); }
      open_ = false;
      committed.insert(fs::weakly_canonical(target_, ec));
    }

    void discard() noexcept override
    {
      if(not open_) { return; }
      open_ = false;
      file_.close();
      std::error_code ec;
      fs::remove(temp_, ec);
    }

    const fs::path& temporary_path() const { return temp_; }

  private:
    [[noreturn]] void fail(const std::string& what)
    {
      discard();
      throw dp::WriteError(what + " " + path_utf8(target_));
    }

    fs::path target_, temp_;
    std::ofstream file_;
    bool open_ = false;
  };

  // `-o`: a file, or "-" (and no -o) for stdout.
  inline std::unique_ptr<Sink> open_output(const std::string& output)
  {
    if(output.empty() or output == "-") { return std::make_unique<StdoutSink>(); }
    return std::make_unique<FileSink>(utf8_path(output));
  }

  // One whole file through a FileSink: render's and images' file per page. `input` is checked by the file system's own
  // lookup, so a link the name-based preflight missed (another letter case or Unicode form) cannot replace it (§1.7).
  inline void write_file(const fs::path& target, std::string_view bytes, const fs::path& input)
  {
    if(same_file(target, input))
      {
        throw dp::InvalidArgumentError("the output " + path_utf8(target) + " is the input " + path_utf8(input));
      }
    FileSink sink(target);
    sink.write(bytes);
    sink.commit();
  }

  // ---- the per-file writer ----------------------------------------------------

  // The pages of one output in page order (text, table, page, geometry; §1.7, §2.6). Pages are put as they are
  // serialized, in any order and from any thread; each is written once every page before it is put, the ones that
  // came early wait here. A failed page (nullopt) counts as done and writes nothing. `header` goes first,
  // `separator` between two written pages; the sink is committed when the last page is put.
  class PageOrderWriter
  {
  public:
    PageOrderWriter(std::unique_ptr<Sink> sink, std::vector<int> pages, std::string header = {}, std::string separator = {}):
      sink_(std::move(sink)), pages_(std::move(pages)), separator_(std::move(separator))
    {
      std::lock_guard<std::mutex> lock(m_);
      guarded([&] {
        if(not header.empty()) { sink_->write(header); }
        flush();
      });
    }
    ~PageOrderWriter() { discard(); }

    PageOrderWriter(const PageOrderWriter&) = delete;
    PageOrderWriter& operator=(const PageOrderWriter&) = delete;

    // Throws WriteError when the sink fails (the output is then discarded) and InvalidArgumentError for a page not
    // selected or put twice; a put after a failure or discard() is ignored.
    void put(int page_number, std::optional<std::string> chunk)
    {
      std::lock_guard<std::mutex> lock(m_);
      if(state_ != state::open) { return; }
      if(not std::binary_search(pages_.begin() + static_cast<std::ptrdiff_t>(next_), pages_.end(), page_number) or
         held_.contains(page_number))
        {
          throw dp::InvalidArgumentError("page " + std::to_string(page_number) + " is not awaited");
        }
      held_.emplace(page_number, std::move(chunk));
      guarded([&] { flush(); });
    }

    bool committed() const
    {
      std::lock_guard<std::mutex> lock(m_);
      return state_ == state::committed;
    }

    // Serialized pages waiting for their turn.
    std::size_t held() const
    {
      std::lock_guard<std::mutex> lock(m_);
      return held_.size();
    }

    // A stopped command: nothing more is written and no file is left (a committed file stays).
    void discard() noexcept
    {
      std::lock_guard<std::mutex> lock(m_);
      if(state_ != state::open) { return; }
      state_ = state::discarded;
      held_.clear();
      sink_->discard();
    }

  private:
    enum class state { open, committed, discarded };

    template<typename F> void guarded(F&& f)
    {
      try
        {
          f();
        }
      catch(...)
        {
          state_ = state::discarded;
          held_.clear();
          sink_->discard();
          throw;
        }
    }

    void flush()
    {
      while(next_ < pages_.size())
        {
          const auto it = held_.find(pages_[next_]);
          if(it == held_.end()) { return; }
          if(it->second)
            {
              if(wrote_any_ and not separator_.empty()) { sink_->write(separator_); }
              sink_->write(*it->second);
              wrote_any_ = true;
            }
          held_.erase(it);
          ++next_;
        }
      sink_->commit();
      state_ = state::committed;
    }

    mutable std::mutex m_;
    std::unique_ptr<Sink> sink_;
    std::vector<int> pages_; // sorted
    std::string separator_;
    std::map<int, std::optional<std::string>> held_;
    std::size_t next_ = 0;
    bool wrote_any_ = false;
    state state_ = state::open;
  };

  // ---- the run window -----------------------------------------------------------

  // The output in memory is bounded by runs (§2.6, rev 4.1): run r (0, 1, 2, … in order) is admitted only when every
  // page of the runs before r - 1 is done (written or failed), so queued, serializing and held pages never exceed two
  // runs. A run is a group of files or one slice of a large file; the single-file reads run their slices through it too.
  class RunWindow
  {
  public:
    // Blocks until run `run` may start; false after stop().
    bool admit(std::size_t run, std::size_t pages)
    {
      std::unique_lock<std::mutex> lock(m_);
      cv_.wait(lock, [&] { return stopped_ or run < 2 or finished_before(run - 1); });
      if(stopped_) { return false; }
      if(remaining_.size() <= run) { remaining_.resize(run + 1, 0); }
      remaining_[run] = pages;
      return true;
    }

    // One page of run `run` is done.
    void done(std::size_t run)
    {
      std::lock_guard<std::mutex> lock(m_);
      if(run < remaining_.size() and remaining_[run] > 0) { --remaining_[run]; }
      cv_.notify_all();
    }

    void stop()
    {
      std::lock_guard<std::mutex> lock(m_);
      stopped_ = true;
      cv_.notify_all();
    }

    // Pages admitted and not yet done, over all runs.
    std::size_t outstanding() const
    {
      std::lock_guard<std::mutex> lock(m_);
      std::size_t n = 0;
      for(const std::size_t r : remaining_) { n += r; }
      return n;
    }

  private:
    bool finished_before(std::size_t run) const
    {
      for(std::size_t r = 0; r < run and r < remaining_.size(); ++r)
        {
          if(remaining_[r] > 0) { return false; }
        }
      return true;
    }

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::vector<std::size_t> remaining_;
    bool stopped_ = false;
  };

  // ---- the writer pool ------------------------------------------------------------

  // Serializing and writing off the reading thread (§2.6): tasks run on `threads` threads as they are posted, in no
  // order, and never wait for the engine. The first task that throws fails the pool: the tasks still queued are
  // dropped, later posts are ignored, and finish() rethrows it. With 0 threads a task runs inline in post().
  class WriterPool
  {
  public:
    explicit WriterPool(unsigned threads)
    {
      try
        {
          for(unsigned i = 0; i < threads; ++i) { workers_.emplace_back([this] { work(); }); }
        }
      catch(...) // a thread that cannot start: join the started ones, or their destruction terminates the process
        {
          join(true);
          throw;
        }
    }
    ~WriterPool() { join(true); } // a stopped command: queued tasks are dropped, running ones finish

    WriterPool(const WriterPool&) = delete;
    WriterPool& operator=(const WriterPool&) = delete;

    void post(std::function<void()> task)
    {
      if(workers_.empty())
        {
          if(not failed()) { execute(task); }
          return;
        }
      {
        std::lock_guard<std::mutex> lock(m_);
        if(failed_) { return; }
        queue_.push_back(std::move(task));
      }
      cv_.notify_one();
    }

    bool failed() const
    {
      std::lock_guard<std::mutex> lock(m_);
      return failed_;
    }

    // Waits for every posted task, joins the threads and rethrows the first task's exception.
    void finish()
    {
      join(false);
      if(error_) { std::rethrow_exception(error_); }
    }

    // A stopped command: drops the queued tasks, joins the threads and rethrows the first task's exception.
    void stop()
    {
      join(true);
      if(error_) { std::rethrow_exception(error_); }
    }

  private:
    void execute(std::function<void()>& task)
    {
      try
        {
          task();
        }
      catch(...)
        {
          std::lock_guard<std::mutex> lock(m_);
          if(not failed_) { error_ = std::current_exception(); }
          failed_ = true;
          queue_.clear();
        }
    }

    void work()
    {
      while(true)
        {
          std::function<void()> task;
          {
            std::unique_lock<std::mutex> lock(m_);
            cv_.wait(lock, [&] { return closing_ or not queue_.empty(); });
            if(queue_.empty()) { return; }
            task = std::move(queue_.front());
            queue_.pop_front();
          }
          execute(task);
        }
    }

    void join(bool drop)
    {
      {
        std::lock_guard<std::mutex> lock(m_);
        if(drop) { queue_.clear(); }
        closing_ = true;
      }
      cv_.notify_all();
      for(std::thread& w : workers_)
        {
          if(w.joinable()) { w.join(); }
        }
    }

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::thread> workers_;
    std::exception_ptr error_;
    bool failed_ = false, closing_ = false;
  };
}

#endif
