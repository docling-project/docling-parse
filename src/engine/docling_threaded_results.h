//-*-C++-*-

#ifndef ENGINE_DOCLING_THREADED_RESULTS_H
#define ENGINE_DOCLING_THREADED_RESULTS_H

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <parse.h>

namespace docling
{
  struct page_decode_timings
  {
    double make_page_decoder_s = 0.0;
    double decode_page_s = 0.0;
    double create_word_cells_s = 0.0;
    double create_line_cells_s = 0.0;
    double total_s = 0.0;
  };

  struct page_task_result
  {
    std::string doc_key;
    std::uint32_t request = 0; // index into the run's requests
    int page_number = 0;
    bool success = false;
    std::string error_message;
    std::string error_category = pdflib::load_error::UNKNOWN; // of a page error (L190)
    // The finished page; its decoder is destroyed in the worker (plan §8).
    std::shared_ptr<pdflib::page_storage> page;
  };

  struct page_decode_result : page_task_result
  {
    page_decode_timings timings;

    // The eager render of the request (4c.1): RGBA, {height, width, 4}; null without one.
    std::shared_ptr<std::vector<unsigned char>> eager_image;
    std::array<int, 3> eager_shape{0, 0, 4};
  };
}

#endif
