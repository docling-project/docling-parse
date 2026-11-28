// SPDX-License-Identifier: MIT

// L29: the first parsers of a process, created concurrently through the C ABI,
// initialise the process-wide font tables once (pdf_resource<PAGE_FONT>::initialise
// runs under its mutex). The claim is proven under TSan (step 3b.2 report); without
// TSan this is a smoke test. The tables load once per process, so this test must
// be the first thing in its process to create a parser.
//
//   font_init_concurrency        (assets from DOCLING_PDF_RESOURCES)

#include <docling_pdf.h>

#include <atomic>
#include <barrier>
#include <cstdio>
#include <thread>
#include <vector>

int main()
{
  if(dpdf_set_log_level(DPDF_LOG_FATAL, nullptr) != DPDF_OK) { return 1; } // first (L53)

  constexpr int threads = 8;
  std::barrier start(threads);
  std::atomic<int> failures{0};
  std::vector<std::thread> pool;
  for(int i = 0; i < threads; ++i)
    {
      pool.emplace_back([&] {
        start.arrive_and_wait();
        dpdf_parser_t* parser = nullptr;
        dpdf_error_t* err = nullptr;
        if(dpdf_parser_create(1, 1, false, &parser, &err) != DPDF_OK)
          {
            std::fprintf(stderr, "dpdf_parser_create: %s\n", dpdf_error_message(err));
            ++failures;
          }
        dpdf_error_release(err);
        dpdf_parser_release(parser);
      });
    }
  for(auto& t : pool) { t.join(); }

  // The tables are loaded now: the asset setter refuses (L24).
  dpdf_error_t* err = nullptr;
  if(dpdf_set_resources_dir(".", &err) != DPDF_ERR_INVALID_ARGUMENT)
    {
      std::fprintf(stderr, "dpdf_set_resources_dir after the first parsers was not refused\n");
      ++failures;
    }
  dpdf_error_release(err);

  std::printf("%d concurrent dpdf_parser_create, %d failures\n", threads, failures.load());
  return failures == 0 ? 0 : 1;
}
