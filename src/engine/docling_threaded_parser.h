//-*-C++-*-

#ifndef ENGINE_THREADED_PDF_PARSER_H
#define ENGINE_THREADED_PDF_PARSER_H

#include <chrono>
#include <memory>

#include <engine/docling_threaded_base.h>
#include <parse/qpdf/page_error.h>
#include <render/blend2d_renderer.h>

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

  private:

    // Eager render (4c.1): shared by the workers, so embedded font programs load once per parser;
    // entries are keyed by a content hash of the font bytes, so they are safe across documents.
    std::shared_ptr<pdflib::blend2d_embedded_font_cache> embedded_font_cache_
      = std::make_shared<pdflib::blend2d_embedded_font_cache>();
  };

  inline void docling_threaded_parser::worker_loop()
  {
    using clock_type = std::chrono::steady_clock;
    // Per worker, created on its first eager render: FT_Face objects change their size and
    // charmap while building an outline, so no shared lock; the canvas buffer is reused across
    // this worker's pages and owned here, not by a thread_local (docling-parse#357).
    std::shared_ptr<pdflib::freetype_font_cache> freetype_font_cache;
    std::shared_ptr<pdflib::glyph_bbox_cache> glyph_bbox_cache;
    std::shared_ptr<BLImage> canvas_pool;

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

                // Eager render from the finished storage, the path of every later render.
                if(request->eager)
                  {
                    if(not canvas_pool)
                      {
                        freetype_font_cache = std::make_shared<pdflib::freetype_font_cache>();
                        canvas_pool = std::make_shared<BLImage>();
                      }
                    // Each request's own capacity (a render option since 5c part 3).
                    if(not glyph_bbox_cache
                       or glyph_bbox_cache->capacity() != request->eager->glyph_bbox_cache_capacity)
                      {
                        glyph_bbox_cache = std::make_shared<pdflib::glyph_bbox_cache>(
                          request->eager->glyph_bbox_cache_capacity);
                      }
                    stage_start = clock_type::now();
                    {
                      pdflib::renderer<pdflib::BLEND2D> rnd(*request->eager,
                                                            nullptr, // the process-wide resolver
                                                            embedded_font_cache_,
                                                            freetype_font_cache,
                                                            glyph_bbox_cache,
                                                            canvas_pool);
                      result.page->get_instructions().iterate_over_instructions(rnd);
                      result.eager_image = rnd.get_canvas();
                      result.eager_shape = rnd.get_shape();
                      result.page->get_timings().merge(rnd.get_timings());
                    }
                    result.page->get_timings().add_timing(
                      pdflib::pdf_timings::KEY_RENDER_PAGE,
                      std::chrono::duration<double>(clock_type::now() - stage_start).count());
                  }

                result.timings.total_s
                  = std::chrono::duration<double>(clock_type::now() - total_start).count();
                result.page->get_timings().add_timing(pdflib::pdf_timings::KEY_MAKE_PAGE_DECODER,
                                                      result.timings.make_page_decoder_s);
                result.page->get_timings().add_timing(pdflib::pdf_timings::KEY_PAGE_TOTAL, result.timings.total_s);
                result.success = true;
              }
          }
        catch(const std::exception& exc)
          {
            result.success = false;
            result.error_category = pdflib::page_error_category(std::current_exception());
            result.error_message = "Error decoding page " + std::to_string(page_number + 1)
              + " of " + doc_key + ": " + exc.what();
          }

        publish_result(std::move(result));
        maybe_release_native_memory();
      }
  }

}

#endif
