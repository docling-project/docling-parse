// SPDX-License-Identifier: MIT

// Run cancel and destroy through the C++ SDK and the C ABI (scoping §3.4, step 4a.2's exit):
// cancel from another thread with an empty and a full queue, cancel of one of two documents,
// destruction with blocked producers, the parser released before its run, and a run released
// on another thread while the owner loads (the parser's bookkeeping mutex); and (4b.2) four threads
// making the first reads of one page's text and one table's built columns at once; and (4c.1, b9) four
// eager-render workers, then four threads rendering, reading and querying one page at once and (4c fix-up,
// L85) building its encoded images; and (4d.2, b16) document_info from three other threads while the owner
// consumes a run of the same documents; and (4e.1, b5) editor pages read after their editor is gone, and
// an editor's detached page used while three other threads edit, decode, write and query the editor. Each
// case loops at random cancel points. A plain run checks the results and that nothing crashes or hangs;
// proving there are no data races needs a TSan build (about 200 iterations), which CI does not run.
//
//   run_lifecycle <conformance dir> <asset dir> [iterations] [case]
//
// With `case`, only the case of that name runs.

#include <docling_pdf.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace dp = docling_pdf;

namespace
{
  std::string pages_pdf, content_pdf, images_pdf, docinfo_pdf, slice_pdf;
  int failures = 0;
  std::mt19937 rng(4242);

  void expect(bool cond, const char* what, int iteration)
  {
    if(not cond)
      {
        std::fprintf(stderr, "FAIL %s (iteration %d)\n", what, iteration);
        ++failures;
      }
  }

  std::chrono::microseconds random_delay(int max_us)
  {
    return std::chrono::microseconds(std::uniform_int_distribution<int>(0, max_us)(rng));
  }

  // Pages delivered until next() ends; every result must be a page.
  int drain(dp::Run& run, int iteration)
  {
    int n = 0;
    while(auto result = run.next())
      {
        expect(bool(*result), "a page error", iteration);
        ++n;
      }
    return n;
  }

  // Empty queue: the owner waits in next() while another thread cancels at a random point.
  void cancel_while_waiting(int iteration)
  {
    dp::Parser parser({.threads = 1, .max_pending_results = 1});
    auto doc = parser.load(dp::Source::from_file(pages_pdf));
    auto run = parser.run({dp::PageRequest::all(doc)});
    const auto delay = random_delay(2000);
    std::thread canceller([&run, delay] {
      std::this_thread::sleep_for(delay);
      run.cancel();
    });
    const int n = drain(run, iteration);
    canceller.join();
    expect(n <= 5, "more pages than requested", iteration);
    expect(not run.next(), "next() after cancel", iteration);
  }

  // Full queue: producers blocked on max_pending_results while another thread cancels.
  void cancel_with_full_queue(int iteration)
  {
    dp::Parser parser({.threads = 4, .max_pending_results = 1});
    auto source = dp::Source::from_file(pages_pdf);
    auto a = parser.load(source);
    auto b = parser.load(source);
    auto run = parser.run({dp::PageRequest::all(a), dp::PageRequest::all(b)});
    std::this_thread::sleep_for(random_delay(3000)); // let the producers fill the queue
    std::thread canceller([&run] { run.cancel(); });
    canceller.join();
    expect(not run.next(), "a page after cancel", iteration);
  }

  // One of two documents cancelled from another thread while the owner consumes: the other
  // document's pages all arrive.
  void cancel_one_document(int iteration)
  {
    dp::Parser parser({.threads = 2, .max_pending_results = 1});
    auto source = dp::Source::from_file(pages_pdf);
    auto a = parser.load(source);
    auto b = parser.load(source);
    auto run = parser.run({dp::PageRequest::all(a), dp::PageRequest::all(b)});
    const auto delay = random_delay(2000);
    std::thread canceller([&run, a, delay] {
      std::this_thread::sleep_for(delay);
      run.cancel_document(a);
    });
    int of_b = 0;
    while(auto result = run.next())
      {
        if(result->document() == b) { ++of_b; }
      }
    canceller.join();
    expect(of_b == 5, "the other document lost pages", iteration);
  }

  // Destroy with nothing consumed: the run's release wakes blocked producers and joins them,
  // then the parser's release; and the parser released before its run.
  void destroy(int iteration)
  {
    {
      dp::Parser parser({.threads = 4, .max_pending_results = 1});
      auto doc = parser.load(dp::Source::from_file(pages_pdf));
      auto run = parser.run({dp::PageRequest::all(doc)});
      std::this_thread::sleep_for(random_delay(2000));
      run.close();
    }
    dp::Run run;
    {
      dp::Parser parser({.threads = 2, .max_pending_results = 2});
      auto doc = parser.load(dp::Source::from_file(pages_pdf));
      run = parser.run({dp::PageRequest::all(doc)});
    } // the run retains the parser
    expect(drain(run, iteration) == 5, "the run lost pages after its parser was released", iteration);
  }

  // A finished run released on another thread while the owner loads, unloads and starts the
  // next run: both touch the parser's bookkeeping (bite (b) removes its mutex).
  void release_races_load(int iteration)
  {
    dp::Parser parser({.threads = 2, .max_pending_results = 2});
    auto source = dp::Source::from_file(pages_pdf);
    auto doc = parser.load(source);
    auto run = parser.run({dp::PageRequest::all(doc)});
    if(iteration % 2 == 0) { drain(run, iteration); }
    else { run.cancel(); }
    const auto delay = random_delay(500);
    std::thread releaser([old = std::move(run), delay]() mutable {
      std::this_thread::sleep_for(delay);
      old.close();
    });
    auto extra = parser.load(source); // detaches the finished run
    parser.unload(extra);
    auto next = parser.run({dp::PageRequest::all(doc)});
    releaser.join();
    expect(drain(next, iteration) == 5, "the new run lost pages", iteration);
  }

  // Four threads read one page's text (both modes, in turn) and one fresh table's span columns and shape
  // bounds at once: each is built on its first read, once, under std::call_once (b2, b3, 4b.1 D2).
  void first_reads_race(int iteration)
  {
    dp::Parser parser({.threads = 1, .max_pending_results = 1});
    auto doc = parser.load(dp::Source::from_file(content_pdf));
    auto run = parser.run({dp::PageRequest::pages(doc, {1})});
    auto result = run.next();
    const dp::Page page = result->page();
    const auto words = page.cells(dp::CellKind::word_cells);
    const auto shapes = page.shapes();
    std::atomic<int> waiting{4};
    std::string texts[4], fonts[4];
    double bounds[4] = {};
    std::vector<std::thread> threads;
    for(int t = 0; t < 4; ++t)
      {
        threads.emplace_back([&, t] {
          waiting.fetch_sub(1);
          while(waiting.load() > 0) {} // start together
          texts[t] = page.text(dp::TextMode::plain) + page.text(dp::TextMode::layout);
          const auto font = words.font_name();
          const auto text = words.text();
          fonts[t] = std::string(font[0]) + std::string(text[1]);
          bounds[t] = shapes.x0()[0];
        });
      }
    for(auto& thread : threads) { thread.join(); }
    expect(texts[0] == texts[1] and texts[0] == texts[2] and texts[0] == texts[3]
             and texts[0].rfind("Range 1-2\n", 0) == 0,
           "page text", iteration);
    for(int t = 0; t < 4; ++t)
      {
        expect(fonts[t] == "/Helvetica1-2" and bounds[t] == 300, "first column reads", iteration);
      }
  }

  std::uint64_t checksum(const dp::Image& image)
  {
    const auto px = image.pixels();
    std::uint64_t h = 1469598103934665603ull;
    for(auto b : px.as_span()) { h = (h ^ b) * 1099511628211ull; }
    return h ^ std::uint64_t(image.width()) << 32 ^ std::uint64_t(image.height());
  }

  // Eager render in four workers at once (the shared embedded-font cache, the process font resolver,
  // per-worker caches), then four threads use one finished page at once: renders at the eager scale
  // (the eager image), at a finer scale (images.pdf decodes its JPEG again) and with a crop, the text,
  // a table, a query and every encoded image (built on each call: copies, and images.pdf page 2's Flate
  // image encoded to JPEG, L85). Every thread must see the same results (spec §1.4, b9).
  void same_page_concurrency(int iteration)
  {
    dp::Parser parser({.threads = 4, .max_pending_results = 8});
    const dp::DecodeOptions eager{
      .renderable = true, .keep_image_bytes = true, .eager = dp::RenderConfig{.scale = 1.0}};
    std::vector<dp::PageRequest> requests;
    for(const auto* path : {&images_pdf, &content_pdf, &images_pdf, &content_pdf})
      {
        requests.push_back(dp::PageRequest::all(parser.load(dp::Source::from_file(*path)), eager));
      }
    auto run = parser.run(requests);
    std::vector<dp::Page> shared; // images.pdf pages 1 and 2 and content.pdf page 1, first of each
    while(auto result = run.next())
      {
        expect(bool(*result), "a page error", iteration);
        const auto doc = result->document();
        if((doc == requests[0].document() and result->page_number() <= 2)
           or (doc == requests[1].document() and result->page_number() == 1))
          {
            shared.push_back(result->page());
          }
      }
    expect(shared.size() == 3, "the shared pages", iteration);
    for(const auto& page : shared)
      {
        std::atomic<int> waiting{4};
        std::uint64_t sums[4] = {};
        std::vector<std::thread> threads;
        for(int t = 0; t < 4; ++t)
          {
            threads.emplace_back([&, t] {
              waiting.fetch_sub(1);
              while(waiting.load() > 0) {} // start together
              dp::RenderConfig cropped{.scale = 2.0};
              cropped.crop = dp::Rect{50, 50, 150, 150};
              std::uint64_t h = checksum(page.render(1.0)) ^ checksum(page.render(2.0)) * 3
                                ^ checksum(page.render(cropped)) * 5;
              h ^= std::hash<std::string>{}(page.text(dp::TextMode::plain));
              const auto words = page.cells(dp::CellKind::word_cells);
              h ^= std::uint64_t(words.size()) * 7 ^ std::uint64_t(page.images().size()) * 11;
              h ^= std::uint64_t(page.intersects({0, 0, 1000, 1000}, dp::ContentMask::bitmaps)) * 13;
              for(const auto& image : page.encoded_images())
                {
                  const auto bytes = image.bytes();
                  for(auto b : bytes.as_span()) { h = (h ^ b) * 1099511628211ull; }
                }
              sums[t] = h;
            });
          }
        for(auto& thread : threads) { thread.join(); }
        expect(sums[0] == sums[1] and sums[0] == sums[2] and sums[0] == sums[3], "same-page results", iteration);
      }
  }
}

namespace
{
  // document_info (b2) from three threads, two on one document, while the owner consumes a run of both
  // documents: built under the document mutex, which the workers take to copy a page out; every
  // snapshot is complete, and the run loses no page.
  void document_info_during_run(int iteration)
  {
    dp::Parser parser({.threads = 2, .max_pending_results = 1});
    auto source = dp::Source::from_file(docinfo_pdf);
    auto a = parser.load(source);
    auto b = parser.load(source);
    auto run = parser.run({dp::PageRequest::all(a), dp::PageRequest::all(b)});
    std::atomic<int> incomplete{0};
    auto reader = [&parser, &incomplete](dp::DocumentId doc, std::chrono::microseconds delay) {
      std::this_thread::sleep_for(delay);
      for(int k = 0; k < 3; ++k)
        {
          const auto info = parser.document_info(doc);
          const auto named = info.named_destinations();
          const auto names = named.name(); // a text row borrows from its column
          if(info.outline().size() != 8 or info.page_label(2) != "p-1" or named.size() != 4 or
             names.at(3) != "wrapped" or info.info().size() != 2 or not info.viewer_preferences())
            {
              ++incomplete;
            }
        }
    };
    std::thread t1(reader, a, random_delay(500)), t2(reader, a, random_delay(500)), t3(reader, b, random_delay(500));
    const int n = drain(run, iteration);
    t1.join();
    t2.join();
    t3.join();
    expect(n == 4, "the run lost pages", iteration);
    expect(incomplete == 0, "an incomplete document info", iteration);
  }
}

namespace
{
  // Everything a reader sees of one editor page: renders at two scales, the text, a table, a query and
  // the encoded images' bytes.
  std::uint64_t page_sum(const dp::Page& page)
  {
    std::uint64_t h = checksum(page.render(1.0)) ^ checksum(page.render(2.0)) * 3;
    h ^= std::hash<std::string>{}(page.text(dp::TextMode::plain));
    const auto words = page.cells(dp::CellKind::word_cells);
    h ^= std::uint64_t(words.size()) * 7 ^ std::uint64_t(page.images().size()) * 11;
    h ^= std::uint64_t(page.intersects({0, 0, 1000, 1000}, dp::ContentMask::chars)) * 13;
    for(const auto& image : page.encoded_images())
      {
        const auto bytes = image.bytes();
        for(auto b : bytes.as_span()) { h = (h ^ b) * 1099511628211ull; }
      }
    return h;
  }

  const dp::DecodeOptions editor_options{.renderable = true, .keep_image_bytes = true};

  // b5: page(n) is decoded and finalized under the editor lock and owns its content: taken from an editor
  // whose page 1 is then edited (rotated, cropped, drawn on, removed) and that is released with its source
  // (read and edit mode), every page renders and reads as the pages of an editor still open on the same file.
  void editor_page_after_release(int iteration)
  {
    if(iteration != 0) { return; } // no race: once is the proof
    for(const auto* path : {&slice_pdf, &content_pdf, &images_pdf})
      {
        for(bool edited : {false, true})
          {
            std::vector<dp::Page> pages;
            {
              dp::PdfEditor editor(dp::Source::from_file(*path));
              if(edited) { editor.set_output_options(); }
              for(int n = 1; n <= editor.page_count(); ++n) { pages.push_back(editor.page(n, editor_options)); }
              // b5: edits of a decoded page change nothing the page shows
              editor.rotate_page(1, 90);
              editor.set_page_box(1, dp::PageBox::crop, {0, 0, 100, 100});
              editor.draw_text(1, "Zed", 10, 10);
              if(editor.page_count() > 1) { editor.remove_page(1); }
            } // the editor and its source go before any read of the pages
            dp::PdfEditor reference(dp::Source::from_file(*path));
            for(std::size_t i = 0; i < pages.size(); ++i)
              {
                expect(page_sum(pages[i]) == page_sum(reference.page(int(i) + 1, editor_options)),
                       "an editor page read after its editor's release", iteration);
              }
          }
      }
  }

  // A page taken from an editor is detached (spec §1.4): one thread renders and reads it while another
  // edits the editor (set_output_options), decodes its pages, reads info() and writes to_bytes(), and a
  // third asks page_count and is_modified. The page's results never change.
  void editor_pages_detached(int iteration)
  {
    dp::PdfEditor editor(dp::Source::from_file(content_pdf));
    const dp::Page page = editor.page(1, editor_options);
    const std::uint64_t reference = page_sum(page);
    const int count = editor.page_count();
    std::atomic<bool> done{false};
    std::atomic<int> wrong{0};
    std::thread writer([&] {
      std::this_thread::sleep_for(random_delay(300));
      for(int k = 0; k < 3; ++k)
        {
          const auto streams = k == 1 ? dp::ObjectStreams::disable : dp::ObjectStreams::preserve;
          editor.set_output_options(k % 2 == 0, streams, false);
          (void)editor.page(1 + k % count, editor_options).text(dp::TextMode::plain);
          (void)editor.info().outline().size();
          if(editor.to_bytes().size() == 0) { ++wrong; }
        }
      done = true;
    });
    std::thread reader([&] {
      for(int k = 0; k < 2; ++k)
        {
          if(page_sum(page) != reference) { ++wrong; }
        }
    });
    std::thread asker([&] {
      while(not done)
        {
          if(editor.page_count() != count) { ++wrong; }
          (void)editor.is_modified();
        }
    });
    writer.join();
    reader.join();
    asker.join();
    expect(wrong == 0, "a detached editor page changed, or an editor read failed", iteration);
    expect(editor.is_modified(), "set_output_options did not edit", iteration);
  }
}

int main(int argc, char** argv)
{
  if(argc < 3)
    {
      std::fprintf(stderr, "usage: run_lifecycle <conformance dir> <asset dir> [iterations]\n");
      return 2;
    }
  pages_pdf = std::string(argv[1]) + "/pages.pdf";
  content_pdf = std::string(argv[1]) + "/content.pdf";
  images_pdf = std::string(argv[1]) + "/images.pdf";
  docinfo_pdf = std::string(argv[1]) + "/docinfo.pdf";
  slice_pdf = std::string(argv[1]) + "/slice.pdf";
  const int iterations = argc > 3 ? std::atoi(argv[3]) : 20;
  const std::string only = argc > 4 ? argv[4] : "";
  const std::vector<std::pair<std::string, void (*)(int)>> cases = {
    {"cancel_while_waiting", cancel_while_waiting},
    {"cancel_with_full_queue", cancel_with_full_queue},
    {"cancel_one_document", cancel_one_document},
    {"destroy", destroy},
    {"release_races_load", release_races_load},
    {"first_reads_race", first_reads_race},
    {"same_page_concurrency", same_page_concurrency},
    {"document_info_during_run", document_info_during_run},
    {"editor_page_after_release", editor_page_after_release},
    {"editor_pages_detached", editor_pages_detached}};
  try
    {
      dp::set_log_level(dp::LogLevel::fatal);
      dp::set_resources_dir(argv[2]);
      for(int i = 0; i < iterations; ++i)
        {
          for(const auto& [name, run_case] : cases)
            {
              if(only.empty() or only == name) { run_case(i); }
            }
        }
    }
  catch(const dp::Error& e)
    {
      std::fprintf(stderr, "FAIL: %s\n", e.what());
      return 1;
    }
  std::printf("%d iterations, %d failures\n", iterations, failures);
  return failures == 0 ? 0 : 1;
}
