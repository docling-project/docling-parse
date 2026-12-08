// Throughput client over the public C++ SDK (include/docling_pdf.hpp), doing the same per-page work as
// perf_client.py --impl new-col: word and line cells (8 quad coordinates, rendering mode, text, font name and key),
// visible image placements, widgets, hyperlinks, shape lines, connected shape bounds; with --workload render also
// the eager image at scale 1, converted RGBA -> RGB into a fresh buffer (what PIL's convert("RGB") does).
//
// Usage: perf_client <parse|render> <threads> <pdf-dir> <file-list> [perdoc|all]
// Prints one JSON line with the same fields as the Python client.
#include <docling_pdf.hpp>

#include <sys/resource.h>
#include <unistd.h>
#include <stdlib.h>

#include <chrono>
#include <ctime>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace dp = docling_pdf;

struct Acc
{
  double s = 0;
  long long n = 0, k = 0, pages = 0, errors = 0;
  double wait = 0;
};

template<class T> static double sum_col(const dp::Column<T>& c)
{
  double s = 0;
  for(std::size_t i = 0; i < c.size(); ++i) { s += c[i]; }
  return s;
}

static long long sum_len(const dp::TextColumn& c)
{
  long long n = 0;
  for(std::size_t i = 0; i < c.size(); ++i) { n += static_cast<long long>(c[i].size()); }
  return n;
}

template<class Tbl> static void boxes(const Tbl& t, Acc& a)
{
  a.s += sum_col(t.x0()) + sum_col(t.y0()) + sum_col(t.x1()) + sum_col(t.y1());
  a.k += static_cast<long long>(t.size());
}

static void consume(const dp::Page& page, bool render, Acc& a)
{
  for(auto kind : {dp::CellKind::word_cells, dp::CellKind::line_cells})
    {
      auto t = page.cells(kind);
      a.s += sum_col(t.r_x0()) + sum_col(t.r_y0()) + sum_col(t.r_x1()) + sum_col(t.r_y1()) + sum_col(t.r_x2()) +
             sum_col(t.r_y2()) + sum_col(t.r_x3()) + sum_col(t.r_y3()) + sum_col(t.rendering_mode());
      a.n += sum_len(t.text()) + sum_len(t.font_name()) + sum_len(t.font_key());
      a.k += static_cast<long long>(t.size());
    }
  {
    auto im = page.images();
    auto vis = im.is_visible();
    auto hv = im.has_visible_bbox();
    auto x0 = im.x0(), y0 = im.y0(), x1 = im.x1(), y1 = im.y1();
    auto vx0 = im.visible_x0(), vy0 = im.visible_y0(), vx1 = im.visible_x1(), vy1 = im.visible_y1();
    for(std::size_t i = 0; i < im.size(); ++i)
      {
        if(not vis[i]) { continue; }
        a.s += hv[i] ? vx0[i] + vy0[i] + vx1[i] + vy1[i] : x0[i] + y0[i] + x1[i] + y1[i];
        ++a.k;
      }
  }
  {
    auto w = page.widgets();
    boxes(w, a);
    a.n += sum_len(w.text()) + sum_len(w.field_name());
    auto h = page.hyperlinks();
    boxes(h, a);
    a.n += sum_len(h.uri());
  }
  boxes(page.shape_lines(), a);
  boxes(page.connected_shape_bounds(), a);
  if(render)
    {
      auto img = page.render(1.0);  // the eager image (same scale, other options default)
      const int w = img.width(), h = img.height();
      const auto stride = img.stride();
      auto px = img.pixels();
      const auto span = px.as_span();
      std::vector<std::uint8_t> rgb(static_cast<std::size_t>(w) * h * 3);
      for(int y = 0; y < h; ++y)
        {
          const std::uint8_t* src = span.data() + y * stride;
          std::uint8_t* dst = rgb.data() + static_cast<std::size_t>(y) * w * 3;
          for(int x = 0; x < w; ++x)
            {
              dst[3 * x] = src[4 * x];
              dst[3 * x + 1] = src[4 * x + 1];
              dst[3 * x + 2] = src[4 * x + 2];
            }
        }
      a.s += w + h + rgb[(static_cast<std::size_t>(h / 2) * w + w / 2) * 3];
    }
}

static void drain(dp::Run& run, bool render, Acc& a)
{
  for(;;)
    {
      auto t = std::chrono::steady_clock::now();
      auto r = run.next();
      a.wait += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
      if(not r) { return; }
      if(not *r) { ++a.errors; continue; }
      consume(r->page(), render, a);
      ++a.pages;
    }
}

static double cpu_of(int who)
{
  rusage ru{};
  getrusage(who, &ru);
  return ru.ru_utime.tv_sec + ru.ru_utime.tv_usec * 1e-6 + ru.ru_stime.tv_sec + ru.ru_stime.tv_usec * 1e-6;
}

int main(int argc, char** argv)
{
  if(argc < 5)
    {
      std::cerr << "usage: perf_client <parse|render> <threads> <pdf-dir> <file-list> [perdoc|all]\n";
      return 2;
    }
  const bool render = std::string(argv[1]) == "render";
  const int threads = std::stoi(argv[2]);
  const std::string dir = argv[3];
  const std::string schedule = argc > 5 ? argv[5] : "perdoc";
  std::vector<std::string> paths;
  {
    std::ifstream in(argv[4]);
    for(std::string line; std::getline(in, line);)
      {
        if(not line.empty()) { paths.push_back(dir + "/" + line); }
      }
  }
  for(const auto& p : paths)  // warm the page cache outside the timer
    {
      std::ifstream f(p, std::ios::binary);
      std::vector<char> buf(1 << 20);
      while(f.read(buf.data(), buf.size()) or f.gcount() > 0) {}
    }

  dp::set_log_level(dp::LogLevel::fatal);  // as Docling sets loglevel="fatal" on the old parser
  dp::DecodeOptions opt;
  opt.keep_char_cells = false;
  if(render)
    {
      opt.renderable = true;
      dp::RenderConfig rc;
      rc.scale = 1.0;
      opt.eager = rc;
    }
  double load0 = 0;
  getloadavg(&load0, 1);
  Acc a;
  const double cpu0 = cpu_of(RUSAGE_SELF);
  timespec th0{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &th0);
  const auto t0 = std::chrono::steady_clock::now();
  if(schedule == "perdoc")
    {
      for(const auto& p : paths)
        {
          dp::Parser parser(dp::ParserOptions{.threads = threads, .max_pending_results = 32});
          auto doc = parser.load(dp::Source::from_file(p));
          std::vector<dp::PageRequest> req{dp::PageRequest::all(doc, opt)};
          {
            auto run = parser.run(req);
            drain(run, render, a);
          }
          parser.unload(doc);
        }
    }
  else
    {
      dp::Parser parser(dp::ParserOptions{.threads = threads, .max_pending_results = 32});
      std::vector<dp::PageRequest> req;
      for(const auto& p : paths) { req.push_back(dp::PageRequest::all(parser.load(dp::Source::from_file(p)), opt)); }
      auto run = parser.run(req);
      drain(run, render, a);
    }
  const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  const double cpu = cpu_of(RUSAGE_SELF) - cpu0;
  timespec th1{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &th1);
  const double main_cpu = (th1.tv_sec - th0.tv_sec) + (th1.tv_nsec - th0.tv_nsec) * 1e-9;
  rusage ru{};
  getrusage(RUSAGE_SELF, &ru);
  double load1 = 0;
  getloadavg(&load1, 1);
  std::printf("{\"client\": \"cpp-sdk\", \"workload\": \"%s\", \"threads\": %d, \"schedule\": \"%s\", \"pages\": %lld, "
              "\"errors\": %lld, \"wall_s\": %.3f, \"pages_per_s\": %.1f, \"cpu_s\": %.2f, \"main_thread_cpu_s\": %.2f, \"wait_s\": %.2f, "
              "\"peak_rss_mib\": %.1f, \"checksum\": [%.3f, %lld, %lld], \"load1_start\": %.2f, \"load1_end\": %.2f}\n",
              render ? "render" : "parse", threads, schedule.c_str(), a.pages, a.errors, wall, a.pages / wall, cpu,
              main_cpu, a.wait, ru.ru_maxrss / 1048576.0, a.s, a.n, a.k, load0, load1);
  return 0;
}
