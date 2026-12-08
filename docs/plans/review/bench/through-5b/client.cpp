#include "docling_pdf.hpp"
#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <sys/resource.h>

using namespace docling_pdf;
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv)
{
  if (argc != 4) return 2;
  const int threads = std::stoi(argv[1]);
  const std::string profile = argv[2];
  const bool render = (profile == "render");
  const RenderConfig config{.scale=1.0};
  DecodeOptions options;
  options.renderable = render;
  if (render) options.eager = config;
  set_log_level(LogLevel::error);

  std::int64_t pages = 0, cells = 0, utf8 = 0, text_crc = 0, image_px = 0, red = 0;
  double x_sum = 0, y_sum = 0, wall = 0, consumer = 0;
  std::ifstream manifest(argv[3]);
  if (!manifest) return 2;
  std::string entry;
  while (std::getline(manifest, entry))
    {
      const auto sep = entry.find('\t');
      const auto path = entry.substr(0, sep);
      const auto expected = std::stoi(entry.substr(sep + 1));
      std::ifstream in(path, std::ios::binary);
      if (!in) return 2;
      const std::string data{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
      const auto start = Clock::now();
      {
        Parser parser({.threads=threads, .max_pending_results=32});
        const auto key = parser.load(Source::from_bytes(std::as_bytes(std::span(data))));
        auto run = parser.run({PageRequest::all(key, options)});
        if (parser.page_count(key) != expected || run.total() != expected) return 2;
        int n = 0;
        while (auto result = run.next())
          {
            const auto consume_start = Clock::now();
            const auto page = result->page();
            for (const auto kind : {CellKind::word_cells, CellKind::line_cells})
              {
                const auto rows = page.cells(kind);
                const auto text = rows.text();
                const auto xs = rows.r_x0();
                const auto ys = rows.r_y0();
                const auto count = rows.size();
                std::string joined;
                double xs_total = 0, ys_total = 0;
                for (std::size_t i = 0; i < count; ++i)
                  {
                    if (i) joined += '\0';
                    joined += text[i];
                    xs_total += xs[i];
                    ys_total += ys[i];
                  }
                cells += count;
                utf8 += joined.size();
                text_crc += crc32(0, reinterpret_cast<const Bytef*>(joined.data()), joined.size());
                x_sum += xs_total;
                y_sum += ys_total;
              }
            if (render)
              {
                const auto image = page.render(config);
                const auto w = image.width(), h = image.height();
                const auto stride = image.stride();
                const auto pixels = image.pixels();
                image_px += std::int64_t(w) * h;
                for (int y = 0; y < h; y += std::max(1, h / 16))
                  for (int x = 0; x < w; x += std::max(1, w / 16))
                    red += pixels[y * stride + x * 4];
              }
            consumer += std::chrono::duration<double>(Clock::now() - consume_start).count();
            ++n;
          }
        if (n != expected) return 2;
        pages += n;
        run.close();
        parser.unload(key);
      }
      wall += std::chrono::duration<double>(Clock::now() - start).count();
    }
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  std::cout << "cpp " << profile << ' ' << threads << ' ' << std::setprecision(6) << std::fixed
            << wall << ' ' << usage.ru_maxrss << ' ' << pages << ' ' << cells << ' ' << utf8 << ' '
            << text_crc << ' ' << std::setprecision(4) << x_sum << ' ' << y_sum << ' ' << image_px
            << ' ' << red << ' ' << std::setprecision(6) << consumer << '\n';
}
