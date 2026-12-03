// SPDX-License-Identifier: MIT
//
// Page finalization proof (plan §8 item 5, parser path; step 3a.3). A finished
// page must render and answer every query from its own storage once
// everything else is gone: the page decoder with its resources and QPDF
// handles, the one-page QPDF and its buffer, the document, the engine and the
// source bytes. Run under ASan/UBSan, a read of any of those is a
// use-after-free; in a plain build it shows as a difference from a reference
// taken with everything alive (values and logged warnings). Each page is checked on two routes:
//   direct: decode, finalize, destroy the decoder and document (weak_ptrs
//           expire), then the first render and query;
//   engine: the renderer engine decodes, renders eagerly and finalizes in its
//           worker; the document is unloaded and the engine destroyed first.
// Usage: page_finalization <tests/data>; skips when the corpus is missing.

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <engine/docling_threaded_renderer.h>

namespace
{
  // ctest's SKIP_RETURN_CODE
  constexpr int skipped = 77;

  // The scoping report's slice pages (step3a-scoping.md §3), first page each; its
  // fourth, cases/case_10.pdf, has an empty /Pattern dictionary, so 14911938… brings the tiling pattern.
  const std::vector<std::string> slice_pages = {
    "regression/14445963425523837694-2.pdf",
    "errors/4858995.pdf",
    "regression/71fcd26c-8105-4690-8958-cf10be9b9787-2.pdf",
    "regression/14911938403731335361-1.pdf",
  };

  // No slice page is rotated or has its crop box off the origin, so their page frame is the identity. These two
  // are, with the crop box as the file holds it (qpdf): the frame must map it onto [0, 0, width, height].
  const std::vector<std::pair<std::string, std::array<double, 4>>> frame_pages = {
    {"regression/3b2181f5-2213-44d1-8ae8-a7c4cdedbe2d-51.pdf", {0, 0, 841.92, 595.2}},  // /Rotate 270
    {"regression/rotated_text_01.pdf", {122.727, 328.366, 490.906, 749.728}},
  };

  // The JPEG of 71fcd26c is reduced at scale 1; the finer render reaches its redecoder.
  constexpr float eager_scale = 1.0f;
  constexpr float finer_scale = 2.0f;

  void require(bool condition, const std::string& message)
  {
    if(not condition)
      {
        std::cerr << "FAILED: " << message << std::endl;
        std::exit(EXIT_FAILURE);
      }
  }

  // Warnings and errors logged while a snapshot is taken (rendering logs some on its own).
  int* warnings = nullptr;

  void count_warning(void*, const loguru::Message&)
  {
    if(warnings) { (*warnings)++; }
  }

  std::uint64_t fnv1a(const void* data, std::size_t size, std::uint64_t hash = 1469598103934665603ull)
  {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for(std::size_t i = 0; i < size; i++)
      {
        hash = (hash ^ bytes[i]) * 1099511628211ull;
      }
    return hash;
  }

  pdflib::decode_config renderable_config()
  {
    // what docling_threaded_renderer sets for an eager render at eager_scale
    pdflib::decode_config config;
    config.extract_font_programs = true;
    config.extract_bitmap_pixels = true;
    config.bitmap_target_pixels_per_unit = eager_scale;
    return config;
  }

  pdflib::render_config at_scale(float scale)
  {
    pdflib::render_config config;
    config.scale = scale;
    return config;
  }

  std::string image_digest(const std::shared_ptr<std::vector<unsigned char>>& canvas,
                           const std::array<int, 3>& shape)
  {
    require(canvas and not canvas->empty(), "empty render");
    return std::to_string(shape[0]) + "x" + std::to_string(shape[1]) + "x" + std::to_string(shape[2])
      + ":" + std::to_string(fnv1a(canvas->data(), canvas->size()));
  }

  // The re-render path of PageParseResult.get_image: a fresh renderer on process-default caches.
  std::string render(pdflib::page_storage& page, float scale)
  {
    pdflib::renderer<pdflib::BLEND2D> rnd(at_scale(scale));
    page.get_instructions().iterate_over_instructions(rnd);
    return image_digest(rnd.get_canvas(), rnd.get_shape());
  }

  // Every byte of every retained image buffer (stream, codec, decoded, soft mask, palette, JBIG2 globals).
  std::uint64_t image_buffers_digest(pdflib::page_storage& page)
  {
    std::uint64_t hash = 0;
    const auto add = [&hash](const std::shared_ptr<Buffer>& buffer)
    {
      if(buffer) { hash = fnv1a(buffer->getBuffer(), buffer->getSize(), hash ^ buffer->getSize()); }
    };
    for(auto& image : page.get_page_images())
      {
        add(image.raw_stream_data);
        add(image.codec_stream_data);
        add(image.decoded_stream_data);
        add(image.jbig2_globals_data);
        for(const auto& bytes : {image.soft_mask_data, image.indexed_palette})
          {
            if(bytes) { hash = fnv1a(bytes->data(), bytes->size(), hash ^ bytes->size()); }
          }
      }
    return hash;
  }

  // What the page covers, read from its storage: plan §14 "3a"'s slice-page list,
  // then the §8 item-1 buffer kinds the scoping report added the last two pages for.
  struct coverage
  {
    bool text = false, shapes = false, reduced_jpeg = false, clipping = false;
    bool embedded_font = false, type3_font = false, marked_content = false, widget = false;
    bool tint_colorspace = false, indexed_palette = false, soft_mask = false, shading = false, tiling = false;

    coverage& operator|=(const coverage& other)
    {
      text |= other.text; shapes |= other.shapes; reduced_jpeg |= other.reduced_jpeg;
      clipping |= other.clipping; embedded_font |= other.embedded_font; type3_font |= other.type3_font;
      marked_content |= other.marked_content; widget |= other.widget; tint_colorspace |= other.tint_colorspace;
      indexed_palette |= other.indexed_palette; soft_mask |= other.soft_mask; shading |= other.shading;
      tiling |= other.tiling;
      return *this;
    }

    std::string missing() const
    {
      std::string result;
      for(auto [flag, name] : {std::pair{text, "text"}, {shapes, "shapes"}, {reduced_jpeg, "reduced JPEG"},
                               {clipping, "clipping"}, {embedded_font, "embedded font"}, {type3_font, "Type3 font"},
                               {marked_content, "marked content"}, {widget, "widget"},
                               {tint_colorspace, "tint colour space"}, {indexed_palette, "indexed palette"},
                               {soft_mask, "soft mask"}, {shading, "shading"}, {tiling, "tiling pattern"}})
        {
          if(not flag) { result += std::string(" ") + name; }
        }
      return result;
    }
  };

  coverage covered(pdflib::page_storage& page)
  {
    coverage result;
    const auto& instructions = page.get_instructions();
    for(const auto& text : instructions.get_text_instructions())
      {
        result.text = true;
        result.embedded_font |= text.has_embedded_font();
        result.type3_font |= text.is_type3();
        result.clipping |= text.has_clip_state();
      }
    for(const auto& shape : instructions.get_shape_instructions())
      {
        result.shapes = true;
        result.clipping |= shape.get_clip_state().has_clip();
        result.tiling |= shape.has_tiling_paint();
        result.soft_mask |= shape.has_soft_mask();
      }
    for(const auto& bitmap : instructions.get_bitmap_instructions())
      {
        result.clipping |= bitmap.get_clip_state().has_clip();
        result.soft_mask |= bitmap.has_soft_mask();
        bool jpeg = false;
        for(const auto& filter : bitmap.get_filters()) { jpeg |= filter == "/DCTDecode"; }
        // runs the redecoder: the encoded bytes it captured must still be there
        result.reduced_jpeg |= jpeg and bitmap.redecoded_for(finer_scale).has_value();
      }
    result.shading = not instructions.get_shading_instructions().empty();
    for(auto& image : page.get_page_images())
      {
        result.tint_colorspace |= image.tint_colorspace != nullptr;
        result.indexed_palette |= image.indexed_palette and not image.indexed_palette->empty();
        result.soft_mask |= image.soft_mask_data != nullptr;
      }
    result.marked_content = not page.get_marked_content().empty();
    result.widget = page.get_page_widgets().size() > 0;
    return result;
  }

  // Every table and query the storage exposes, plus renders at both scales.
  std::string snapshot(pdflib::page_storage& page, const pdflib::decode_config& config)
  {
    auto json = page.get(config);
    json.erase("timings");
    // get() holds the dimension, char cells, shapes, images, widgets and links
    json["words"] = page.get_word_cells().get();
    json["lines"] = page.get_line_cells().get();
    json["marked_content"] = page.get_marked_content();
    json["shape_lines"] = page.get_shape_lines();
    json["connected_shapes"] = page.get_connected_shape_bounding_boxes(1.0);
    json["page_frame_point"] = page.to_page_frame_point(10.0, 20.0);

    // intersects_with over a 4x4 grid of the crop box, each kind on its own
    const auto crop = page.get_page_dimension().get_crop_bbox();
    std::string hits;
    for(int i = 0; i < 4; i++)
      {
        for(int j = 0; j < 4; j++)
          {
            const double w = (crop[2] - crop[0]) / 4, h = (crop[3] - crop[1]) / 4;
            const std::array<double, 4> cell = {crop[0] + i * w, crop[1] + j * h,
                                                crop[0] + (i + 1) * w, crop[1] + (j + 1) * h};
            hits += std::to_string(page.intersects_with(cell, true, false, false))
              + std::to_string(page.intersects_with(cell, false, true, false))
              + std::to_string(page.intersects_with(cell, false, false, true));
          }
      }
    json["intersects"] = hits;
    json["image_buffers"] = std::to_string(image_buffers_digest(page));
    json["render_eager"] = render(page, eager_scale);
    json["render_finer"] = render(page, finer_scale);
    return json.dump();
  }

  std::shared_ptr<std::string> read_file(const std::filesystem::path& path)
  {
    return utils::filesystem::read_binary_file(path.string());
  }

  // The tables a page holds, read alike from the decoder before finalize() and from the storage after it:
  // the reference is taken from the storage, so only this catches a field finalize() does not move.
  template<typename page_like>
  std::string tables(page_like& page)
  {
    auto& instructions = page.get_instructions();
    return nlohmann::json{{"dimension", page.get_page_dimension().get()}, {"chars", page.get_char_cells().get()},
                          {"words", page.get_word_cells().get()}, {"lines", page.get_line_cells().get()},
                          {"shapes", page.get_page_shapes().get()}, {"images", page.get_page_images().get()},
                          {"widgets", page.get_page_widgets().get()}, {"links", page.get_page_hyperlinks().get()},
                          {"text", instructions.get_text_instructions().size()},
                          {"shape", instructions.get_shape_instructions().size()},
                          {"bitmap", instructions.get_bitmap_instructions().size()},
                          {"shading", instructions.get_shading_instructions().size()}}.dump();
  }

  struct reference
  {
    std::string snapshot;
    coverage features;
  };

  // A snapshot that also records how many warnings its reads logged.
  std::string counted_snapshot(pdflib::page_storage& page)
  {
    int count = 0;
    warnings = &count;
    nlohmann::json result = nlohmann::json::parse(snapshot(page, renderable_config()));
    warnings = nullptr;
    result["warnings"] = count;
    return result.dump();
  }

  // Everything alive: the decoder and the document outlive the reads.
  reference take_reference(const std::filesystem::path& path)
  {
    const auto config = renderable_config();
    std::optional<std::string> password;
    auto document = std::make_unique<pdflib::pdf_decoder<pdflib::DOCUMENT>>();
    require(document->process_document_from_bytesio(read_file(path), password), "load " + path.string());
    auto decoder = document->make_thread_safe_page_decoder(0, false);
    decoder->decode_page(config);
    decoder->create_word_cells(config);
    decoder->create_line_cells(config);
    const std::string before = tables(*decoder);
    auto page = decoder->finalize();
    require(tables(*page) == before, path.string() + ": finalize() did not move every table");
    // the first reads warm process-wide font state, whose one-time warnings are not the page's
    counted_snapshot(*page);
    return {counted_snapshot(*page), covered(*page)};
  }

  // The page frame (angle, delta, origin) is not readable from the decoder, so check it against the file.
  void check_page_frame(const std::filesystem::path& path, const std::array<double, 4>& crop_in_file)
  {
    std::optional<std::string> password;
    auto document = std::make_unique<pdflib::pdf_decoder<pdflib::DOCUMENT>>();
    require(document->process_document_from_bytesio(read_file(path), password), "load " + path.string());
    auto decoder = document->make_thread_safe_page_decoder(0, false);
    decoder->decode_page(pdflib::decode_config{});
    auto page = decoder->finalize();
    const auto crop = page->get_page_dimension().get_crop_bbox();
    const auto [ax, ay] = page->to_page_frame_point(crop_in_file[0], crop_in_file[1]);
    const auto [bx, by] = page->to_page_frame_point(crop_in_file[2], crop_in_file[3]);
    const auto close_to = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    require(close_to(std::min(ax, bx), 0) and close_to(std::min(ay, by), 0)
              and close_to(std::max(ax, bx), crop[2] - crop[0]) and close_to(std::max(ay, by), crop[3] - crop[1]),
            path.string() + ": finalize() did not move the page frame");
  }

  // decode -> finalize -> destroy everything else; the caller does the first read.
  std::shared_ptr<pdflib::page_storage> direct_route(const std::filesystem::path& path)
  {
    const auto config = renderable_config();
    std::shared_ptr<pdflib::page_storage> page;
    std::weak_ptr<std::string> source;
    std::weak_ptr<pdflib::pdf_decoder<pdflib::PAGE>> decoder_alive;
    {
      std::optional<std::string> password;
      auto bytes = read_file(path);
      source = bytes;
      auto document = std::make_unique<pdflib::pdf_decoder<pdflib::DOCUMENT>>();
      require(document->process_document_from_bytesio(std::move(bytes), password), "load " + path.string());
      auto decoder = document->make_thread_safe_page_decoder(0, false);
      decoder_alive = decoder;
      decoder->decode_page(config);
      decoder->create_word_cells(config);
      decoder->create_line_cells(config);
      page = decoder->finalize();
    }
    require(decoder_alive.expired(), "the page decoder outlived its scope");
    require(source.expired(), "the source bytes outlived the document");
    return page;
  }

  // The renderer engine's worker decodes, renders and finalizes; then unload and destroy the engine.
  std::pair<std::shared_ptr<pdflib::page_storage>, std::string> engine_route(const std::filesystem::path& path)
  {
    std::shared_ptr<pdflib::page_storage> page;
    std::shared_ptr<std::vector<unsigned char>> image;
    std::array<int, 3> shape{};
    {
      docling::docling_threaded_renderer engine("fatal", 1, 1, pdflib::decode_config{}, at_scale(eager_scale));
      auto bytes = read_file(path);
      require(engine.load_document_from_bytesio("doc", std::as_bytes(std::span(bytes->data(), bytes->size())),
                                                std::nullopt, std::nullopt, std::pair<std::int64_t, std::int64_t>{1, 1}),
              "engine load " + path.string());
      engine.start_run(engine.scheduled_run());
      while(true)
        {
          auto [state, result] = engine.next();
          if(state == docling::run_state::done) { break; }
          require(state != docling::run_state::fatal, result.error_message);
          require(result.success, path.string() + ": " + result.error_message);
          page = result.page;
          image = result.image_data;
          shape = result.image_shape;
        }
      engine.unload_all_documents();
    }
    require(page != nullptr, "the engine published no page for " + path.string());
    // read only now, with the engine and its workers gone
    return {page, image_digest(image, shape)};
  }

  std::string first_difference(const std::string& expected, const std::string& actual)
  {
    std::size_t at = 0;
    while(at < expected.size() and at < actual.size() and expected[at] == actual[at]) { at++; }
    const std::size_t from = at < 80 ? 0 : at - 80;
    return " at byte " + std::to_string(at) + ":\n  expected ..." + expected.substr(from, 160)
      + "\n  actual   ..." + actual.substr(from, 160);
  }
}

int main(int argc, char** argv)
{
  require(argc == 2, "usage: page_finalization <tests/data>");
  const std::filesystem::path data = argv[1];
  std::vector<std::string> pages = slice_pages;
  for(const auto& [page, crop] : frame_pages) { pages.push_back(page); }
  for(const auto& page : pages)
    {
      if(not std::filesystem::exists(data / page))
        {
          std::cout << "SKIPPED: " << (data / page).string() << " is missing (the regression dataset)" << std::endl;
          return skipped;
        }
    }

  // decode chatter logs at WARNING; the callback still sees it
  loguru::g_stderr_verbosity = loguru::Verbosity_FATAL;
  loguru::add_callback("snapshot_warnings", count_warning, nullptr, loguru::Verbosity_WARNING);

  // the font tables the engine loads in its constructor; the reference decodes before any engine exists
  nlohmann::json font_config = {{pdflib::pdf_resource<pdflib::PAGE_FONT>::RESOURCE_DIR_KEY,
                                 utils::filesystem::to_utf8(resource_utils::get_resources_dir(true))}};
  std::unordered_map<std::string, double> font_timings;
  pdflib::pdf_resource<pdflib::PAGE_FONT>::initialise(font_config, font_timings);

  coverage all;
  for(const auto& name : slice_pages)
    {
      const auto path = data / name;
      const reference expected = take_reference(path);
      all |= expected.features;

      const std::string direct = counted_snapshot(*direct_route(path));
      require(direct == expected.snapshot, name + ": direct route differs" + first_difference(expected.snapshot, direct));

      const auto [engine_page, eager] = engine_route(path);
      const std::string engine = counted_snapshot(*engine_page);
      require(engine == expected.snapshot, name + ": engine route differs" + first_difference(expected.snapshot, engine));
      const std::string eager_expected = nlohmann::json::parse(expected.snapshot)["render_eager"];
      require(eager == eager_expected, name + ": the eager render " + eager + " differs from " + eager_expected);
      std::cout << "ok " << name << " missing:" << expected.features.missing() << std::endl;
    }

  require(all.missing().empty(), "the slice pages do not cover:" + all.missing());
  for(const auto& [page, crop] : frame_pages)
    {
      check_page_frame(data / page, crop);
      std::cout << "ok " << page << " page frame" << std::endl;
    }
  std::cout << "ok: " << slice_pages.size() << " pages, every feature covered" << std::endl;
  return EXIT_SUCCESS;
}
