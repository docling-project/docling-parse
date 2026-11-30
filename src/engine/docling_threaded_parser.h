//-*-C++-*-

#ifndef ENGINE_THREADED_PDF_PARSER_H
#define ENGINE_THREADED_PDF_PARSER_H

#include <chrono>

#include <engine/docling_threaded_base.h>

namespace docling
{
  class docling_threaded_parser :
    public docling_threaded_base<docling_threaded_parser, page_decode_result>
  {
  public:

    docling_threaded_parser(std::optional<std::string> loglevel,
                            int num_threads,
                            int max_concurrent_results,
                            pdflib::decode_config config):
      docling_threaded_base<docling_threaded_parser, page_decode_result>(loglevel,
                                                                         num_threads,
                                                                         max_concurrent_results,
                                                                         config)
    {}

    ~docling_threaded_parser()
    {
      shutdown_workers();
    }

    void worker_loop();
  };

  inline void docling_threaded_parser::worker_loop()
  {
    using clock_type = std::chrono::steady_clock;

    while(auto task = take_task())
      {
        const auto& [request, page_number] = *task;
        const auto& doc_key = request->key;
        const pdflib::decode_config& page_config = *request->config;

        page_decode_result result;
        result.doc_key = doc_key;
        result.request = request_index(request);
        result.page_number = page_number;

        try
          {
            auto itr = key2doc.find(doc_key);
            if(itr == key2doc.end())
              {
                result.success = false;
                result.error_message = "Document key not found: " + doc_key;
              }
            else
              {
                auto& doc_decoder = itr->second;

                auto total_start = clock_type::now();

                auto stage_start = clock_type::now();
                auto page_decoder = doc_decoder->make_thread_safe_page_decoder(
                  page_number,
                  page_config.keep_qpdf_warnings);
                result.timings.make_page_decoder_s
                  = std::chrono::duration<double>(clock_type::now() - stage_start).count();

                stage_start = clock_type::now();
                page_decoder->decode_page(page_config);
                result.timings.decode_page_s
                  = std::chrono::duration<double>(clock_type::now() - stage_start).count();

                if(page_config.create_word_cells)
                  {
                    stage_start = clock_type::now();
                    page_decoder->create_word_cells(page_config);
                    result.timings.create_word_cells_s
                      = std::chrono::duration<double>(clock_type::now() - stage_start).count();
                  }

                if(page_config.create_line_cells)
                  {
                    stage_start = clock_type::now();
                    page_decoder->create_line_cells(page_config);
                    result.timings.create_line_cells_s
                      = std::chrono::duration<double>(clock_type::now() - stage_start).count();
                  }

                // Finalization: the decoder, its resources and QPDF handles, the
                // one-page QPDF and its buffer go before the page is published.
                result.page = page_decoder->finalize();
                page_decoder.reset();

                result.timings.total_s
                  = std::chrono::duration<double>(clock_type::now() - total_start).count();
                result.success = true;
              }
          }
        catch(const std::exception& exc)
          {
            result.success = false;
            result.error_message = "Error decoding page " + std::to_string(page_number + 1)
              + " of " + doc_key + ": " + exc.what();
          }

        publish_result(std::move(result));
        maybe_release_native_memory();
      }
  }

}

#endif
