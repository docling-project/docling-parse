// SPDX-License-Identifier: MIT
// Retained memory per page (step 3a.1, plan §15.2): the in-use heap that kept
// page results hold. One probe, no allocator accounting beyond the in-use total.
// Build: cmake -S . -B build -DDOCLING_PDF_BUILD_MEMORY_PROBE=ON
//        cmake --build build --target probe_retained_memory
// Run:   DOCLING_PDF_RESOURCES=... probe_retained_memory <pdf-dir> [every_n=25] [threads=12]
// Samples every n-th page of the sorted corpus (global page index % n == 0),
// renders it eagerly in the parser with the gate's configuration (run_scaling
// render-with-text), keeps each finished page (page storage since 3a.2, the page
// decoder before) and drops its image, whose bytes are reported separately.
// retained_bytes_per_page = (in use with all results kept - in use after they
// are freed) / pages, so caches that outlive the pages are not counted.
#include <engine/docling_threaded_parser.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <malloc/malloc.h>
#include <sys/resource.h>
#elif defined(__GLIBC__)
#include <malloc.h>
#include <sys/resource.h>
#else
#error "This probe supports macOS and glibc."
#endif

namespace
{
std::int64_t heap_in_use()
{
  docling::release_native_memory();
#if defined(__APPLE__)
  malloc_statistics_t stats{};
  malloc_zone_statistics(nullptr, &stats);
  return static_cast<std::int64_t>(stats.size_in_use);
#else
  const auto info = mallinfo2();
  return static_cast<std::int64_t>(info.uordblks + info.hblkhd);
#endif
}

std::int64_t peak_rss_bytes()
{
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
  return usage.ru_maxrss;
#else
  return static_cast<std::int64_t>(usage.ru_maxrss) * 1024;
#endif
}

pdflib::render_config eager_render()
{
  pdflib::render_config render;
  render.scale = 1.0f;
  return render;
}

docling::docling_threaded_parser make_engine(int threads)
{
  pdflib::decode_config decode;
  decode.create_word_cells = true;
  decode.create_line_cells = true;
  decode.release_native_memory_every_n_pages = 128;
  // what the C API sets for a renderable request with an eager render at scale 1
  decode.extract_font_programs = true;
  decode.extract_bitmap_pixels = true;
  decode.bitmap_target_pixels_per_unit = eager_render().scale;
  return docling::docling_threaded_parser("fatal", threads, 32, decode);
}
}

int main(int argc, char* argv[])
{
  if(argc < 2)
    {
      std::cerr << "usage: probe_retained_memory <pdf-dir> [every_n=25] [threads=12]\n";
      return 2;
    }
  const std::filesystem::path root = argv[1];
  const int every_n = argc > 2 ? std::stoi(argv[2]) : 25;
  const int threads = argc > 3 ? std::stoi(argv[3]) : 12;

  std::vector<std::filesystem::path> pdfs;
  for(const auto& entry : std::filesystem::recursive_directory_iterator(root))
    {
      if(entry.is_regular_file() and entry.path().extension() == ".pdf")
        {
          pdfs.push_back(entry.path());
        }
    }
  std::sort(pdfs.begin(), pdfs.end());

  // The first engine does the process-wide initialisation; keep it out.
  std::cout << make_engine(threads).get_decode_config().to_string() << std::flush;
  const std::int64_t base = heap_in_use();

  std::vector<std::shared_ptr<pdflib::page_storage>> kept;
  std::int64_t image_bytes = 0;
  std::int64_t global_page = 0;
  int errors = 0;
  for(const auto& path : pdfs)
    {
      std::ifstream in(path, std::ios::binary);
      const auto data = std::make_shared<std::string>((std::istreambuf_iterator<char>(in)),
                                                      std::istreambuf_iterator<char>());
      auto engine = make_engine(threads);
      const std::string key = path.string();
      if(not engine.load_document_from_buffer(key, data, std::nullopt))
        {
          throw std::runtime_error("failed to load " + key);
        }
      const int pages = engine.number_of_pages(key);

      std::vector<int> sample;
      for(int page = 0; page < pages; ++page, ++global_page)
        {
          if(global_page % every_n == 0) { sample.push_back(page); }
        }
      if(sample.empty()) { continue; }

      engine.start_run({{key, sample, std::make_shared<const pdflib::decode_config>(engine.get_decode_config()),
                         std::make_shared<const pdflib::render_config>(eager_render())}});
      while(true)
        {
          auto [state, result] = engine.next();
          if(state == docling::run_state::done) { break; }
          if(state == docling::run_state::fatal) { throw std::runtime_error(result.error_message); }
          if(not result.success) { ++errors; continue; }
          image_bytes += static_cast<std::int64_t>(result.eager_image->size());
          kept.push_back(std::move(result.page));
        }
      engine.unload_document(key);
    }

  const std::int64_t held = heap_in_use();
  const std::int64_t pages = static_cast<std::int64_t>(kept.size());
  kept.clear();
  const std::int64_t freed = heap_in_use();

  std::cout << "{\"documents\": " << pdfs.size() << ", \"every_n\": " << every_n
            << ", \"threads\": " << threads << ", \"pages\": " << pages
            << ", \"errors\": " << errors
            << ", \"heap_in_use_base\": " << base << ", \"heap_in_use_held\": " << held
            << ", \"heap_in_use_freed\": " << freed
            << ", \"retained_bytes_per_page\": " << (pages ? (held - freed) / pages : 0)
            << ", \"image_bytes_per_page\": " << (pages ? image_bytes / pages : 0)
            << ", \"peak_rss_bytes\": " << peak_rss_bytes() << "}\n";
  return errors == 0 ? 0 : 1;
}
