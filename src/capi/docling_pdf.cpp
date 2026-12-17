// SPDX-License-Identifier: MIT

// The C ABI (include/docling_pdf.h, docs/api/spec.md). The whole of it is this
// one translation unit: the header-only core defines statics and functions out
// of line in its headers, so a second TU including it would not link.
// Nothing throws across extern "C": every entry point catches everything. Helpers stay outside extern "C"
// blocks: MSVC's /EHsc assumes a function with C linkage never throws and drops the try around its call (W1).

#include <docling_pdf.h>
#include <capi/docling_pdf_private.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <edit/attachment_ops.h>
#include <edit/catalog_ops.h>
#include <edit/document_info.h>
#include <edit/text_layout.h>
#include <capi/pdf_password.h>
#include <capi/pdf_syntax.h>
#include <capi/write_path.h>
#include <capi/xmp_text.h>
#include <engine/docling_editor.h>
#include <engine/docling_threaded_parser.h>
#include <parse/utils/render_instructions_export.h>
#include <render/blend2d_renderer.h>

static_assert(sizeof(int) == 4 and sizeof(bool) == 1 and sizeof(std::uint32_t) == 4,
              "the I32 and U8 columns read int, uint32_t and bool members");

namespace
{
  // A failure with its category; everything else becomes DPDF_ERR_INTERNAL.
  struct dpdf_failure : std::runtime_error
  {
    dpdf_failure(dpdf_status status, const std::string& message);
    dpdf_status status;
  };

  dpdf_failure::dpdf_failure(dpdf_status status, const std::string& message):
    std::runtime_error(message), status(status)
  {
  }

  [[noreturn]] void fail(dpdf_status status, const std::string& message)
  {
    throw dpdf_failure(status, message);
  }

  template<typename T>
  T& require(T* handle, const char* what)
  {
    if(handle == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
    return *handle;
  }

  void require_out(const void* out, const char* what)
  {
    if(out == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
  }

  struct refcounted
  {
    std::atomic<std::int64_t> refs{1};
  };

  template<typename T>
  void retain(T* handle)
  {
    if(handle != nullptr) { handle->refs.fetch_add(1, std::memory_order_relaxed); }
  }

  template<typename T>
  void release(T* handle)
  {
    if(handle != nullptr and handle->refs.fetch_sub(1, std::memory_order_acq_rel) == 1)
      {
        delete handle;
      }
  }

  dpdf_status status_of_load_category(const std::string& category)
  {
    if(category == pdflib::load_error::PASSWORD) { return DPDF_ERR_PASSWORD; }
    if(category == pdflib::load_error::DAMAGED) { return DPDF_ERR_DAMAGED; }
    if(category == pdflib::load_error::UNSUPPORTED) { return DPDF_ERR_UNSUPPORTED; }
    if(category == pdflib::load_error::IO) { return DPDF_ERR_IO; }
    if(category == pdflib::load_error::INTERNAL) { return DPDF_ERR_INTERNAL; }
    if(category == pdflib::load_error::OVER_LIMIT) { return DPDF_ERR_OVER_LIMIT; }
    return DPDF_ERR_UNKNOWN;
  }

  std::string doc_key(std::uint64_t doc) { return std::to_string(doc); }

  dpdf_status status_of_edit_category(const std::string& category)
  {
    if(category == pdflib::edit_error::INVALID_EDIT) { return DPDF_ERR_INVALID_EDIT; }
    if(category == pdflib::edit_error::STALE_HANDLE) { return DPDF_ERR_STALE_HANDLE; }
    if(category == pdflib::edit_error::WRITE) { return DPDF_ERR_WRITE; }
    return status_of_load_category(category);
  }

  // An editor engine call; its pdf_edit_error becomes the category's status. A read asked for no
  // edit, so the engine's INVALID_EDIT (an argument it refuses) is INVALID_ARGUMENT there.
  template<typename F>
  decltype(auto) editor_call(F&& call, bool read = false)
  {
    try
      {
        return call();
      }
    catch(const pdflib::pdf_edit_error& exc)
      {
        const dpdf_status status = status_of_edit_category(exc.get_category());
        fail(read and status == DPDF_ERR_INVALID_EDIT ? DPDF_ERR_INVALID_ARGUMENT : status, exc.what());
      }
  }

  // An editor value-set number (Q84) as the engine's name: names[value]; a number past the end, or one whose
  // entry is NULL, is INVALID_ARGUMENT (IC4: as an unknown DPDF_BOX_* is for dpdf_page_box).
  template<std::size_t N>
  std::string value_name(std::int32_t value, const char* const (&names)[N], const char* what)
  {
    if(value < 0 or static_cast<std::size_t>(value) >= N or names[value] == nullptr)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string("unknown ") + what + " " + std::to_string(value));
      }
    return names[value];
  }

  // The engine's names of the value sets, by number ("": NONE, which the engine reads as no value).
  constexpr const char* box_names[] = {nullptr, "media", "crop", "bleed", "trim", "art"};
  constexpr const char* layout_names[] = {"", "/SinglePage", "/OneColumn", "/TwoColumnLeft", "/TwoColumnRight",
                                          "/TwoPageLeft", "/TwoPageRight"};
  constexpr const char* mode_names[] = {"", "/UseNone", "/UseOutlines", "/UseThumbs", "/FullScreen", "/UseOC",
                                        "/UseAttachments"};
  constexpr const char* label_style_names[] = {"", "/D", "/R", "/r", "/A", "/a"};
  constexpr const char* object_streams_names[] = {nullptr, "preserve", "generate", "disable"};
  constexpr const char* colorspace_names[] = {nullptr, "gray", "rgb", "cmyk"};
  constexpr const char* font_names[] = {nullptr, "Helvetica", "Helvetica-Bold", "Helvetica-Oblique",
                                        "Helvetica-BoldOblique", "Times-Roman", "Times-Bold", "Times-Italic",
                                        "Times-BoldItalic", "Courier", "Courier-Bold", "Courier-Oblique",
                                        "Courier-BoldOblique"};

  // The asset folder the first parser or editor loads (spec §1.7).
  void require_assets()
  {
    const auto assets = resource_utils::get_resources_dir(false);
    if(not std::filesystem::is_directory(assets))
      {
        fail(DPDF_ERR_IO, "asset folder not found: " + utils::filesystem::to_utf8(assets)
             + " (dpdf_set_resources_dir or DOCLING_PDF_RESOURCES)");
      }
  }
}

struct dpdf_error
{
  dpdf_status category = DPDF_ERR_INTERNAL;
  std::string message;
  std::optional<std::int32_t> page_number;
};

struct dpdf_source : refcounted
{
  // Shared read-only with every decoder that loads it (input is copied once).
  std::shared_ptr<std::string> bytes;
  // The passwords every consumer opens it with, in order, the next only after a PASSWORD error (4f.1): prepared
  // once when the source is made (text: SASLprep, then Latin-1, then raw UTF-8; bytes: as given).
  std::optional<std::string> password;
  std::vector<std::string> alternatives;
};

struct dpdf_run;

struct dpdf_editor : refcounted
{
  explicit dpdf_editor(bool preserve_page_labels);

  mutable docling::docling_editor engine; // every call takes the engine's lock (b3)
  bool read_only = false;                 // F7: set at open, immutable after
};

dpdf_editor::dpdf_editor(bool preserve_page_labels) : engine("fatal", preserve_page_labels)
{
}

// Python's PdfEditorPage (4e.2b): a page of an editor by its index when taken and the page-list generation
// of then; the engine's generation check makes every read of it STALE_HANDLE once the page list changed.
struct dpdf_page_view : refcounted
{
  dpdf_page_view(dpdf_editor_t* editor, int index, std::int64_t generation);
  ~dpdf_page_view();

  dpdf_editor_t* const editor;
  const int index;
  const std::int64_t generation;
};

dpdf_page_view::dpdf_page_view(dpdf_editor_t* editor, int index, std::int64_t generation):
  editor(editor), index(index), generation(generation)
{
  editor->refs.fetch_add(1, std::memory_order_relaxed); // retains its editor, as Python's view its owner
}

struct dpdf_parser : refcounted
{
  dpdf_parser(int threads, int max_pending_results, int release_every_n);

  static pdflib::decode_config engine_config(int release_every_n);

  docling::docling_threaded_parser engine;

  // The bookkeeping below: a run's last release may come from any thread and ends the run.
  mutable std::mutex mutex;
  std::uint64_t next_doc = 1;
  std::vector<std::uint64_t> docs;
  dpdf_run* active = nullptr; // the attached run (not retained); NULL once it is detached or gone
};

dpdf_parser::dpdf_parser(int threads, int max_pending_results, int release_every_n):
  engine(std::nullopt, threads, max_pending_results, engine_config(release_every_n))
{
}

pdflib::decode_config dpdf_parser::engine_config(int release_every_n)
{
  pdflib::decode_config config;
  config.release_native_memory_every_n_pages = release_every_n;
  return config;
}

struct dpdf_request
{
  std::uint64_t doc = 0;
  enum class selection { all, range, pages } kind = selection::all;
  std::int32_t first = 0, last = 0;
  std::vector<std::int32_t> pages;
  bool renderable = false;
  bool keep_image_bytes = false; // 4c.2, b12
  pdflib::decode_config config; // the decode options; the defaults are decode_config's
  std::shared_ptr<const pdflib::render_config> eager; // the eager render, or null (4c.1)
};

struct dpdf_render_config
{
  pdflib::render_config config; // scale and canvas size -1: unset (scale 1)
  std::optional<std::array<double, 4>> crop; // x0, y0, x1, y1 in the cell frame
};

struct dpdf_run : refcounted
{
  dpdf_parser* parser = nullptr; // retained; NULL until the run started
  std::int64_t total = 0;
  std::vector<std::uint64_t> docs; // the documents its requests name
  std::vector<bool> renderable;    // by request index (the engine result's `request`)
  std::vector<bool> keep_image_bytes; // by request index
  std::vector<std::shared_ptr<const pdflib::decode_config>> configs; // by request index
  std::vector<std::shared_ptr<const pdflib::render_config>> eagers;   // by request index; null: none
  // Set when a later run or a load detached this one: what next() keeps returning.
  docling::run_state final_state = docling::run_state::done;
  std::string fatal_message;

  ~dpdf_run();
};

dpdf_run::~dpdf_run()
{
  if(parser == nullptr) { return; }
  try
    {
      std::lock_guard<std::mutex> guard(parser->mutex);
      if(parser->active == this)
        {
          parser->active = nullptr;
          parser->engine.end_run(); // cancel, wake, join: the parser takes a new run
        }
    }
  catch(...)
    {
      // end_run throws only while an unload joins, which an attached run rules out
    }
  release(parser);
}

struct dpdf_page : refcounted
{
  std::shared_ptr<pdflib::page_storage> storage;
  bool renderable = false;
  bool keep_image_bytes = false;
  std::shared_ptr<const pdflib::decode_config> config; // what the page was decoded with
  // The eager render (4c.1): its config, or null, and its image, shared with every Image of it.
  std::shared_ptr<const pdflib::render_config> eager;
  std::shared_ptr<std::vector<std::uint8_t>> eager_pixels;
  std::int32_t eager_width = 0, eager_height = 0;
  // dpdf_page_crop's one slot (L194): the page rendered at crop_scale, under crop_mutex; freed with the page
  // or by dpdf_page_release_render_cache (Q72). Shared with every crop being cut from it.
  mutable std::mutex crop_mutex;
  mutable float crop_scale = 0.0f;
  mutable std::shared_ptr<std::vector<std::uint8_t>> crop_pixels;
  mutable std::int32_t crop_width = 0, crop_height = 0;
  // dpdf_page_text by mode - 1: built on the first call, under the once_flag (b2)
  mutable std::once_flag text_once[2];
  mutable std::string text[2];
  // dpdf_private_page_render_export (5b.1, L158): built on the first call, under the once_flag
  mutable std::once_flag render_export_once;
  mutable std::string render_instructions, bitmap_artifacts;
  mutable std::vector<std::shared_ptr<std::vector<std::uint8_t>>> bitmap_raw;
  mutable std::vector<std::vector<std::uint8_t>> bitmap_encoded;
  mutable std::vector<dpdf_span_t> bitmap_buffers; // raw 0, encoded 0, raw 1, ...
};

namespace
{
  // One field of a table kind: a scalar member of the stored row item (a strided column over
  // the stored rows, nothing copied) or, for the span dtypes, the row's span.
  struct field_def
  {
    const char* name;
    int32_t dtype;
    const void* (*at)(const void* item);   // scalar dtypes: the element in the item
    dpdf_span_t (*span)(const void* item); // span dtypes: the row
  };

  // A span column, built on its first read (b3); the once_flag serialises concurrent first reads.
  struct lazy_spans
  {
    std::once_flag once;
    std::vector<dpdf_span_t> rows;
  };

  struct timing_row
  {
    std::string step;
    double seconds;
  };

  // A destination record (b6) as columns: has_page ... arguments, the same names in every table.
  struct destination_record
  {
    std::vector<double> arguments;
    double x = 0, y = 0, page_width = 0, page_height = 0;
    std::int32_t page = 0, kind = DPDF_DESTINATION_NONE;
    bool has_page = false, has_point = false;
  };

  struct outline_row : destination_record
  {
    std::string title, url;
    std::int32_t level = 0, object = 0;
    bool open = true;
  };

  struct named_destination_row : destination_record
  {
    std::string name;
  };

  // INFO (key, value) and SCRIPTS (name, script)
  struct text_pair_row
  {
    std::string key, value;
  };

  struct attachment_row
  {
    std::string name, filename, description, mime_type, creation_date, modification_date;
    std::int64_t file_size = 0; // the attachment's `size` in the editor's JSON
  };
}

// A detached snapshot (b2): owned rows, no QPDF reference; its tables retain it.
struct dpdf_document_info : refcounted
{
  std::optional<std::string> language;
  std::optional<std::string> xmp;
  std::optional<std::string> xmp_text; // xmp decoded (4f.1, b6)
  bool marked = false;
  std::optional<std::string> structure_tree; // the structure reader's JSON as compact text (5b.1, L159)
  std::vector<outline_row> outline;

  std::string pdf_version;
  std::int32_t extension_level = 0;
  bool encrypted = false;
  std::int32_t revision = 0, version = 0, permissions = 0;
  std::int32_t stream_method = DPDF_CRYPT_NONE, string_method = DPDF_CRYPT_NONE, file_method = DPDF_CRYPT_NONE;
  std::vector<std::string> page_labels; // by 0-based page offset; read by 1-based page number
  std::optional<std::string> page_layout, page_mode, viewer_preferences;
  std::vector<text_pair_row> info, scripts;
  std::vector<named_destination_row> named_destinations;
  std::vector<destination_record> open_destination; // 0 or 1 rows
  std::vector<attachment_row> attachments;
};

struct dpdf_table : refcounted
{
  ~dpdf_table();

  std::shared_ptr<pdflib::page_storage> storage; // a page table: co-owns what the columns point into
  dpdf_document_info* info = nullptr;            // a DocumentInfo table: retained, owns the rows
  int32_t kind = 0;
  const char* first = nullptr; // row 0 of the stored items; NULL when rows == 0
  int64_t rows = 0;
  int64_t stride = 0;
  const field_def* fields = nullptr;
  std::size_t field_count = 0;
  std::unique_ptr<lazy_spans[]> spans; // by field index
  // SHAPES: the per-shape bounds x0, y0, x1, y1, four contiguous columns of `rows` each;
  // a box table: its rows, in the same layout.
  mutable std::once_flag bounds_once;
  mutable std::vector<double> bounds;
  std::vector<timing_row> timings; // TIMINGS: the rows, owned by the table
  std::vector<pdflib::annotation_row> annotations; // an editor view's ANNOTATIONS: the rows, owned by the table
};

dpdf_table::~dpdf_table() { release(info); }

namespace
{
  // The kind of the box tables of dpdf_page_shape_lines and dpdf_page_connected_shape_bounds:
  // no fields, only x0 ... y1 in `bounds`, filled when the table is made. Not a DPDF_TABLE_*.
  constexpr int32_t box_table_kind = -1;

  void require_shapes(const dpdf_page& pg)
  {
    if(not pg.config->keep_shapes) { fail(DPDF_ERR_MISSING_CONTENT, "shapes were not kept"); }
  }

  void require_bitmaps(const dpdf_page& pg)
  {
    if(not pg.config->keep_bitmaps) { fail(DPDF_ERR_MISSING_CONTENT, "bitmaps were not kept"); }
  }

  // A box table owning `boxes` as four contiguous columns x0, y0, x1, y1.
  dpdf_table* box_table(const std::vector<std::array<double, 4>>& boxes)
  {
    auto table = std::make_unique<dpdf_table>();
    const auto n = boxes.size();
    table->kind = box_table_kind;
    table->rows = static_cast<int64_t>(n);
    table->bounds.resize(4 * n);
    for(std::size_t i = 0; i < n; ++i)
      {
        for(std::size_t b = 0; b < 4; ++b) { table->bounds[b * n + i] = boxes[i][b]; }
      }
    return table.release();
  }

  void require_tolerance(double tolerance)
  {
    if(not std::isfinite(tolerance) or tolerance < 0.0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "tolerance must be finite and >= 0");
      }
  }
}

struct dpdf_image : refcounted
{
  std::shared_ptr<std::vector<std::uint8_t>> pixels;
  std::int32_t width = 0;
  std::int32_t height = 0;
};

struct dpdf_encoded_image : refcounted
{
  std::vector<std::uint8_t> bytes; // owned: it outlives the page (b13)
  std::string name;                // the resource name the page draws it under (4f.1, b8)
  std::int32_t format = 0, color_model = 0, width = 0, height = 0, bits_per_component = 0;
  std::array<double, 4> box{};
};

namespace
{
  bool has_filter(const pdflib::page_item<pdflib::PAGE_IMAGE>& item, const char* filter)
  {
    return std::find(item.filters.begin(), item.filters.end(), filter) != item.filters.end();
  }

  // What get_image_as_bytes() hands back, named after the branch it takes (L79 A2): a JPEG
  // (passed through, corrected, or the Flate-only re-encode), a JPEG 2000, the defiltered
  // samples, or else the codec's own bytes, which QPDF does not invert (JBIG2, CCITT).
  std::int32_t encoded_format(const pdflib::page_item<pdflib::PAGE_IMAGE>& item)
  {
    const std::string legacy = item.get_image_format();
    if(legacy == "jp2") { return DPDF_IMAGE_FORMAT_JPX; }
    const bool decoded = item.decoded_stream_data and item.decoded_stream_data->getSize() > 0;
    if(has_filter(item, "/DCTDecode") or (legacy == "jpeg" and decoded)) { return DPDF_IMAGE_FORMAT_JPEG; }
    if(decoded) { return DPDF_IMAGE_FORMAT_RAW; }
    if(has_filter(item, "/JBIG2Decode")) { return DPDF_IMAGE_FORMAT_JBIG2; }
    if(has_filter(item, "/CCITTFaxDecode")) { return DPDF_IMAGE_FORMAT_CCITT; }
    return DPDF_IMAGE_FORMAT_RAW; // shortcut: also an undefiltered stream (no enum fits it); revisit with B35
  }

  // get_pil_mode()'s colour spaces, with OTHER where it falls back to "RGB" (/Indexed, /Lab, ...).
  std::int32_t encoded_color_model(const pdflib::page_item<pdflib::PAGE_IMAGE>& item)
  {
    if(item.image_mask) { return DPDF_COLOR_MODEL_BILEVEL; }
    const auto by_components = [](int n) {
      return n == 1 ? DPDF_COLOR_MODEL_GRAY : n == 3 ? DPDF_COLOR_MODEL_RGB : n == 4 ? DPDF_COLOR_MODEL_CMYK
                                                                                   : DPDF_COLOR_MODEL_OTHER;
    };
    const auto& cs = item.color_space;
    if(cs == "/DeviceGray") { return DPDF_COLOR_MODEL_GRAY; }
    if(cs == "/DeviceRGB") { return DPDF_COLOR_MODEL_RGB; }
    if(cs == "/DeviceCMYK") { return DPDF_COLOR_MODEL_CMYK; }
    if(cs.find("/ICCBased") != std::string::npos and item.icc_components > 0) { return by_components(item.icc_components); }
    if(cs.find("/DeviceN") != std::string::npos and item.device_n_components > 0)
      {
        return by_components(item.device_n_components);
      }
    return DPDF_COLOR_MODEL_OTHER;
  }

  std::size_t encoded_image_count(const dpdf_page& pg)
  {
    require_bitmaps(pg);
    if(not pg.keep_image_bytes) { fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without keep_image_bytes = true"); }
    return pg.storage->get_page_images().size();
  }
}

namespace
{
  // validate_render_config's refusals are argument errors (the setters check each value).
  void require_valid(const pdflib::render_config& config)
  {
    try
      {
        pdflib::validate_render_config(config);
      }
    catch(const std::runtime_error& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, exc.what());
      }
  }

  // Every option but the geometry (and the cache size, which changes no pixel).
  bool same_options(const pdflib::render_config& a, const pdflib::render_config& b)
  {
    const auto options = [](const pdflib::render_config& c) {
      return std::tie(c.render_text, c.render_shapes, c.render_shadings, c.render_non_rect_clip_masks,
                      c.render_soft_masks, c.min_stroke_width, c.draw_text_bbox, c.draw_text_basepoint,
                      c.display_widgets, c.color_widgets, c.fit_glyph_bbox_to_target, c.resolve_fonts,
                      c.use_embedded_fonts, c.font_similarity_cutoff);
    };
    return options(a) == options(b);
  }

  // Whether `config` gives the eager image: the same canvas size, the same scale its images decode for and every
  // option (b4, L255).
  bool is_eager(const dpdf_page& pg, const pdflib::render_config& config)
  {
    if(not pg.eager) { return false; }
    const auto crop = pg.storage->get_page_dimension().get_crop_bbox(); // the canvas (rotated)
    const double w = crop[2] - crop[0], h = crop[3] - crop[1];
    const auto size = pdflib::resolve_canvas_size(w, h, config);
    const auto eager_size = pdflib::resolve_canvas_size(w, h, *pg.eager);
    // the scale the render decodes images for (blend2d_renderer.h decode_scale): a ulp off costs a reuse only
    const auto decode_scale = [&](const pdflib::render_config& c, std::pair<int, int> s) {
      return c.scale > 0.0f ? double(c.scale) : std::max(s.first / w, s.second / h);
    };
    return size == eager_size and decode_scale(config, size) == decode_scale(*pg.eager, eager_size)
      and same_options(config, *pg.eager);
  }

  // The page image for `config`, uncut: the eager image when it matches, else a render of the
  // finished page with fresh caches.
  void render_full(const dpdf_page& pg, const pdflib::render_config& config, dpdf_image& image)
  {
    if(is_eager(pg, config))
      {
        image.pixels = pg.eager_pixels;
        image.width = pg.eager_width;
        image.height = pg.eager_height;
        return;
      }
    pdflib::renderer<pdflib::BLEND2D> renderer(config);
    pg.storage->get_instructions().iterate_over_instructions(renderer);
    image.pixels = renderer.get_canvas();
    if(not image.pixels) { image.pixels = std::make_shared<std::vector<std::uint8_t>>(); }
    const auto& shape = renderer.get_shape(); // {height, width, 4}
    image.height = shape[0];
    image.width = shape[1];
  }

  // Cuts `box` (cell frame) out of the page image (b8). The canvas is the crop box; the cell
  // frame's origin is the page_boundary box's. Edges round half to even, as legacy's round().
  void cut(const dpdf_page& pg, const std::array<double, 4>& box, dpdf_image& image)
  {
    const auto& dim = pg.storage->get_page_dimension();
    const auto c = dim.get_crop_bbox();
    const auto b = pg.config->page_boundary == "media_box" ? dim.get_media_bbox() : c;
    const double sx = image.width / (c[2] - c[0]), sy = image.height / (c[3] - c[1]);
    const auto edge = [](double v, int limit) {
      return static_cast<int>(std::clamp(std::nearbyint(v), 0.0, static_cast<double>(limit)));
    };
    const int left = edge((box[0] + b[0] - c[0]) * sx, image.width);
    const int right = edge((box[2] + b[0] - c[0]) * sx, image.width);
    const int top = edge((c[3] - (box[3] + b[1])) * sy, image.height);
    const int bottom = edge((c[3] - (box[1] + b[1])) * sy, image.height);
    if(right <= left or bottom <= top) { fail(DPDF_ERR_INVALID_ARGUMENT, "the crop is empty on the page"); }
    const std::size_t row = static_cast<std::size_t>(right - left) * 4;
    auto pixels = std::make_shared<std::vector<std::uint8_t>>(row * static_cast<std::size_t>(bottom - top));
    for(int y = top; y < bottom; ++y)
      {
        std::copy_n(image.pixels->data() + (static_cast<std::size_t>(y) * image.width + left) * 4, row,
                    pixels->data() + static_cast<std::size_t>(y - top) * row);
      }
    image.pixels = std::move(pixels);
    image.width = right - left;
    image.height = bottom - top;
  }

  dpdf_image* render_page_image(const dpdf_page& pg, const dpdf_render_config& config)
  {
    if(not pg.renderable) { fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without renderable = true"); }
    auto image = std::make_unique<dpdf_image>();
    render_full(pg, config.config, *image);
    if(config.crop) { cut(pg, *config.crop, *image); }
    return image.release();
  }

  // dpdf_page_crop (L194): render(crop=box) with the page's eager options (defaults without one) at `scale`.
  // The eager image when it matches, else the slot: rendered on a miss, replaced at a new scale. The cut runs
  // outside the lock; the image's shared buffer keeps a replaced slot alive until the cut is done.
  dpdf_image* crop_page_image(const dpdf_page& pg, float scale, const std::array<double, 4>& box)
  {
    if(not pg.renderable) { fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without renderable = true"); }
    pdflib::render_config config = pg.eager ? *pg.eager : pdflib::render_config{};
    config.scale = scale;
    config.canvas_width = config.canvas_height = -1;
    auto image = std::make_unique<dpdf_image>();
    if(is_eager(pg, config)) { render_full(pg, config, *image); }
    else
      {
        std::lock_guard<std::mutex> guard(pg.crop_mutex);
        if(not pg.crop_pixels or pg.crop_scale != scale)
          {
            pg.crop_pixels.reset(); // the old slot goes before the new render
            dpdf_image full;
            render_full(pg, config, full);
            LOG_S(INFO) << "rendered the crop slot at scale " << scale; // the render count test's record
            pg.crop_pixels = std::move(full.pixels);
            pg.crop_width = full.width;
            pg.crop_height = full.height;
            pg.crop_scale = scale;
          }
        image->pixels = pg.crop_pixels;
        image->width = pg.crop_width;
        image->height = pg.crop_height;
      }
    cut(pg, box, *image);
    return image.release();
  }
}

namespace
{
  void set_error(dpdf_error_t** err, dpdf_status category, const char* message,
                 std::optional<std::int32_t> page_number = std::nullopt) noexcept
  {
    if(err == nullptr) { return; }
    *err = nullptr;
    try
      {
        *err = std::make_unique<dpdf_error>(dpdf_error{category, message, page_number}).release();
      }
    catch(...)
      {
        // out of memory for the detail: the status still says what happened
      }
  }

  // Runs `body`, turning every exception into a status and an error (rule 3).
  template<typename F>
  dpdf_status guarded(dpdf_error_t** err, F&& body) noexcept
  {
    if(err != nullptr) { *err = nullptr; }
    try
      {
        return body();
      }
    catch(const dpdf_failure& exc)
      {
        set_error(err, exc.status, exc.what());
        return exc.status;
      }
    catch(const std::exception& exc)
      {
        set_error(err, DPDF_ERR_INTERNAL, exc.what());
      }
    catch(...)
      {
        set_error(err, DPDF_ERR_INTERNAL, "unknown exception");
      }
    return DPDF_ERR_INTERNAL;
  }

  using cell_type = pdflib::page_item<pdflib::PAGE_CELL>;
  using shape_type = pdflib::page_item<pdflib::PAGE_SHAPE>;
  using image_type = pdflib::page_item<pdflib::PAGE_IMAGE>;
  using widget_type = pdflib::page_item<pdflib::PAGE_WIDGET>;
  using link_type = pdflib::page_item<pdflib::PAGE_HYPERLINK>;
  using annotation_type = pdflib::annotation_row;

  dpdf_span_t span_of(const std::string& s) { return {s.data(), static_cast<int64_t>(s.size())}; }
  dpdf_span_t span_of(const std::vector<double>& v) { return {v.data(), static_cast<int64_t>(v.size())}; }

  // The item a field reads: `p` points at a T.
  template<typename T>
  const T& item(const void* p)
  {
    return *static_cast<const T*>(p);
  }

  const field_def cell_fields[] = {
    {"r_x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_x0; }, nullptr},
    {"r_y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_y0; }, nullptr},
    {"r_x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_x1; }, nullptr},
    {"r_y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_y1; }, nullptr},
    {"r_x2", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_x2; }, nullptr},
    {"r_y2", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_y2; }, nullptr},
    {"r_x3", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_x3; }, nullptr},
    {"r_y3", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).r_y3; }, nullptr},
    {"x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).x0; }, nullptr},
    {"y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).y0; }, nullptr},
    {"x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).x1; }, nullptr},
    {"y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).y1; }, nullptr},
    {"rendering_mode", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<cell_type>(p).rendering_mode; }, nullptr},
    {"left_to_right", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<cell_type>(p).left_to_right; }, nullptr},
    {"text", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<cell_type>(p).text); }},
    {"space_width", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<cell_type>(p).space_width; }, nullptr},
    {"font_name", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<cell_type>(p).font_name); }},
    {"font_key", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<cell_type>(p).font_key); }},
    {"widget", DPDF_DTYPE_U8, [](const void* p) -> const void* { return &item<cell_type>(p).widget; }, nullptr},
    {"has_clip_bbox", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<cell_type>(p).has_clip_bbox; }, nullptr},
    {"clip_x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).clip_x0; }, nullptr},
    {"clip_y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).clip_y0; }, nullptr},
    {"clip_x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).clip_x1; }, nullptr},
    {"clip_y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<cell_type>(p).clip_y1; }, nullptr},
    {"mcid", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<cell_type>(p).mcid; }, nullptr},
    {"artifact_type", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<cell_type>(p).get_artifact_type()); }},
    {"artifact_subtype", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<cell_type>(p).get_artifact_subtype()); }},
    {"visibility", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<cell_type>(p).visibility; }, nullptr},
  };
  static_assert(sizeof(pdflib::text_visibility_name) == sizeof(std::int32_t), "visibility is read as I32");
  static_assert(pdflib::TEXT_VISIBILITY_PAINTED == DPDF_TEXT_VISIBILITY_PAINTED
                  and pdflib::TEXT_VISIBILITY_OCCLUDED == DPDF_TEXT_VISIBILITY_OCCLUDED,
                "DPDF_TEXT_VISIBILITY_* are the engine's values");

  // x0 ... y1 of SHAPES are the computed bounds (dpdf_table::bounds), not in this list.
  const field_def shape_fields[] = {
    // the raw members: page_item<PAGE_SHAPE>::get() rounds them in place (B7)
    {"x", DPDF_DTYPE_SPAN_F64, nullptr, [](const void* p) { return span_of(item<shape_type>(p).get_x()); }},
    {"y", DPDF_DTYPE_SPAN_F64, nullptr, [](const void* p) { return span_of(item<shape_type>(p).get_y()); }},
    {"has_graphics_state", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_has_graphics_state(); }, nullptr},
    {"line_width", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_line_width(); }, nullptr},
    {"miter_limit", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_miter_limit(); }, nullptr},
    {"line_cap", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_line_cap(); }, nullptr},
    {"line_join", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_line_join(); }, nullptr},
    {"dash_phase", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_dash_phase(); }, nullptr},
    {"dash_array", DPDF_DTYPE_SPAN_F64, nullptr,
     [](const void* p) { return span_of(item<shape_type>(p).get_dash_array()); }},
    {"flatness", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_flatness(); }, nullptr},
    {"rgb_stroking_r", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_stroking_ops()[0]; }, nullptr},
    {"rgb_stroking_g", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_stroking_ops()[1]; }, nullptr},
    {"rgb_stroking_b", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_stroking_ops()[2]; }, nullptr},
    {"rgb_filling_r", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_filling_ops()[0]; }, nullptr},
    {"rgb_filling_g", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_filling_ops()[1]; }, nullptr},
    {"rgb_filling_b", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<shape_type>(p).get_rgb_filling_ops()[2]; }, nullptr},
  };

  const field_def image_fields[] = {
    {"x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<image_type>(p).x0; }, nullptr},
    {"y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<image_type>(p).y0; }, nullptr},
    {"x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<image_type>(p).x1; }, nullptr},
    {"y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<image_type>(p).y1; }, nullptr},
    {"is_visible", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<image_type>(p).is_visible; }, nullptr},
    {"has_visible_bbox", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<image_type>(p).has_visible_bbox; }, nullptr},
    {"visible_x0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<image_type>(p).visible_x0; }, nullptr},
    {"visible_y0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<image_type>(p).visible_y0; }, nullptr},
    {"visible_x1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<image_type>(p).visible_x1; }, nullptr},
    {"visible_y1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<image_type>(p).visible_y1; }, nullptr},
    {"image_width", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<image_type>(p).image_width; }, nullptr},
    {"image_height", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<image_type>(p).image_height; }, nullptr},
  };

  const field_def widget_fields[] = {
    {"x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<widget_type>(p).x0; }, nullptr},
    {"y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<widget_type>(p).y0; }, nullptr},
    {"x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<widget_type>(p).x1; }, nullptr},
    {"y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<widget_type>(p).y1; }, nullptr},
    {"text", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<widget_type>(p).text); }},
    {"description", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<widget_type>(p).description); }},
    {"field_name", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<widget_type>(p).field_name); }},
    {"field_type", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<widget_type>(p).field_type); }},
    // a uint32_t; /Ff uses bits 1-28 (b5)
    {"field_flags", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<widget_type>(p).field_flags; }, nullptr},
    {"appearance_state", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<widget_type>(p).appearance_state); }},
    {"annotation", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<widget_type>(p).annotation; }, nullptr},
  };

  const field_def link_fields[] = {
    {"x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<link_type>(p).x0; }, nullptr},
    {"y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<link_type>(p).y0; }, nullptr},
    {"x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<link_type>(p).x1; }, nullptr},
    {"y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<link_type>(p).y1; }, nullptr},
    {"uri", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<link_type>(p).uri); }},
    {"annotation", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<link_type>(p).annotation; }, nullptr},
  };

  // The editor view's ANNOTATIONS fields; the page table's add the page-frame box.
  const field_def view_annotation_fields[] = {
    {"index", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<annotation_type>(p).index; }, nullptr},
    {"subtype", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<annotation_type>(p).subtype); }},
    {"rect_x0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_x0; }, nullptr},
    {"rect_y0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_y0; }, nullptr},
    {"rect_x1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_x1; }, nullptr},
    {"rect_y1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_y1; }, nullptr},
  };
  const field_def annotation_fields[] = {
    {"index", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<annotation_type>(p).index; }, nullptr},
    {"subtype", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<annotation_type>(p).subtype); }},
    {"rect_x0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_x0; }, nullptr},
    {"rect_y0", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_y0; }, nullptr},
    {"rect_x1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_x1; }, nullptr},
    {"rect_y1", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<annotation_type>(p).rect_y1; }, nullptr},
    {"x0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<annotation_type>(p).x0; }, nullptr},
    {"y0", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<annotation_type>(p).y0; }, nullptr},
    {"x1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<annotation_type>(p).x1; }, nullptr},
    {"y1", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<annotation_type>(p).y1; }, nullptr},
  };

  const field_def timing_fields[] = {
    {"step", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<timing_row>(p).step); }},
    {"seconds", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<timing_row>(p).seconds; }, nullptr},
  };

  const field_def outline_fields[] = {
    {"title", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<outline_row>(p).title); }},
    {"level", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<outline_row>(p).level; }, nullptr},
    {"has_page", DPDF_DTYPE_U8, [](const void* p) -> const void* { return &item<outline_row>(p).has_page; }, nullptr},
    {"page", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<outline_row>(p).page; }, nullptr},
    {"kind", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<outline_row>(p).kind; }, nullptr},
    {"has_point", DPDF_DTYPE_U8, [](const void* p) -> const void* { return &item<outline_row>(p).has_point; }, nullptr},
    {"x", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<outline_row>(p).x; }, nullptr},
    {"y", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<outline_row>(p).y; }, nullptr},
    {"page_width", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<outline_row>(p).page_width; }, nullptr},
    {"page_height", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<outline_row>(p).page_height; }, nullptr},
    {"arguments", DPDF_DTYPE_SPAN_F64, nullptr, [](const void* p) { return span_of(item<outline_row>(p).arguments); }},
    {"url", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<outline_row>(p).url); }},
    {"open", DPDF_DTYPE_U8, [](const void* p) -> const void* { return &item<outline_row>(p).open; }, nullptr},
    {"object", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<outline_row>(p).object; }, nullptr},
  };

  const field_def named_destination_fields[] = {
    {"name", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<named_destination_row>(p).name); }},
    {"has_page", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).has_page; }, nullptr},
    {"page", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).page; }, nullptr},
    {"kind", DPDF_DTYPE_I32,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).kind; }, nullptr},
    {"has_point", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).has_point; }, nullptr},
    {"x", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<named_destination_row>(p).x; }, nullptr},
    {"y", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<named_destination_row>(p).y; }, nullptr},
    {"page_width", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).page_width; }, nullptr},
    {"page_height", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<named_destination_row>(p).page_height; }, nullptr},
    {"arguments", DPDF_DTYPE_SPAN_F64, nullptr,
     [](const void* p) { return span_of(item<named_destination_row>(p).arguments); }},
  };

  const field_def open_destination_fields[] = {
    {"has_page", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<destination_record>(p).has_page; }, nullptr},
    {"page", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<destination_record>(p).page; }, nullptr},
    {"kind", DPDF_DTYPE_I32, [](const void* p) -> const void* { return &item<destination_record>(p).kind; }, nullptr},
    {"has_point", DPDF_DTYPE_U8,
     [](const void* p) -> const void* { return &item<destination_record>(p).has_point; }, nullptr},
    {"x", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<destination_record>(p).x; }, nullptr},
    {"y", DPDF_DTYPE_F64, [](const void* p) -> const void* { return &item<destination_record>(p).y; }, nullptr},
    {"page_width", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<destination_record>(p).page_width; }, nullptr},
    {"page_height", DPDF_DTYPE_F64,
     [](const void* p) -> const void* { return &item<destination_record>(p).page_height; }, nullptr},
    {"arguments", DPDF_DTYPE_SPAN_F64, nullptr,
     [](const void* p) { return span_of(item<destination_record>(p).arguments); }},
  };

  const field_def info_fields[] = {
    {"key", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<text_pair_row>(p).key); }},
    {"value", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<text_pair_row>(p).value); }},
  };

  const field_def script_fields[] = {
    {"name", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<text_pair_row>(p).key); }},
    {"script", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<text_pair_row>(p).value); }},
  };

  const field_def attachment_fields[] = {
    {"name", DPDF_DTYPE_SPAN_UTF8, nullptr, [](const void* p) { return span_of(item<attachment_row>(p).name); }},
    {"filename", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<attachment_row>(p).filename); }},
    {"description", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<attachment_row>(p).description); }},
    {"mime_type", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<attachment_row>(p).mime_type); }},
    {"creation_date", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<attachment_row>(p).creation_date); }},
    {"modification_date", DPDF_DTYPE_SPAN_UTF8, nullptr,
     [](const void* p) { return span_of(item<attachment_row>(p).modification_date); }},
    {"file_size", DPDF_DTYPE_I64,
     [](const void* p) -> const void* { return &item<attachment_row>(p).file_size; }, nullptr},
  };

  // Points the table at `rows` stored items of type T, starting at `first`.
  template<typename T, std::size_t N>
  void bind_rows(dpdf_table& t, T* first, std::size_t rows, const field_def (&fields)[N])
  {
    static_assert(sizeof(T) % sizeof(double) == 0, "a stride must be a multiple of every element size");
    t.first = rows > 0 ? reinterpret_cast<const char*>(first) : nullptr;
    t.rows = static_cast<int64_t>(rows);
    t.stride = static_cast<int64_t>(sizeof(T));
    t.fields = fields;
    t.field_count = N;
    t.spans = std::make_unique<lazy_spans[]>(N);
  }

  template<typename C>
  void bind_container(dpdf_table& t, C& items, const auto& fields)
  {
    bind_rows(t, items.size() > 0 ? &*items.begin() : nullptr, items.size(), fields);
  }

  std::int32_t destination_code(pdflib::pdf_destination_kind kind)
  {
    switch(kind)
      {
      case pdflib::DESTINATION_XYZ: return DPDF_DESTINATION_XYZ;
      case pdflib::DESTINATION_FIT: return DPDF_DESTINATION_FIT;
      case pdflib::DESTINATION_FIT_H: return DPDF_DESTINATION_FIT_H;
      case pdflib::DESTINATION_FIT_V: return DPDF_DESTINATION_FIT_V;
      case pdflib::DESTINATION_FIT_R: return DPDF_DESTINATION_FIT_R;
      case pdflib::DESTINATION_FIT_B: return DPDF_DESTINATION_FIT_B;
      case pdflib::DESTINATION_FIT_BH: return DPDF_DESTINATION_FIT_BH;
      case pdflib::DESTINATION_FIT_BV: return DPDF_DESTINATION_FIT_BV;
      default: return DPDF_DESTINATION_UNKNOWN;
      }
  }

  std::int32_t crypt_code(const std::string& method)
  {
    if(method == "none") { return DPDF_CRYPT_NONE; }
    if(method == "rc4") { return DPDF_CRYPT_RC4; }
    if(method == "aes") { return DPDF_CRYPT_AES; }
    if(method == "aesv3") { return DPDF_CRYPT_AESV3; }
    return DPDF_CRYPT_UNKNOWN;
  }

  // Text from the editor's readers: PDF names may hold any bytes; the surface is UTF-8 (spec §1.5).
  std::string utf8(const std::string& text) { return utils::string::fix_into_valid_utf8(text); }

  // The destination record of a walked item (b6): kind and arguments with any destination array, the
  // page fields only with a resolved page.
  void copy_destination(pdflib::pdf_outline_item& item, destination_record& row)
  {
    if(item.has_destination)
      {
        row.kind = destination_code(item.kind);
        row.arguments = std::move(item.arguments);
      }
    row.has_page = item.has_page;
    if(item.has_page)
      {
        row.page = item.page_number; // already 1-based: nothing adds 1 (plan §10)
        row.has_point = item.has_point;
        row.x = item.x;
        row.y = item.y;
        row.page_width = item.page_width;
        row.page_height = item.page_height;
      }
  }

  // A section whose reader throws fails the whole call (L97): qpdf's errors keep their category.
  template<typename F>
  void read_section(const char* name, F&& read)
  {
    const std::string where = std::string("document info: cannot read the ") + name + ": ";
    try
      {
        read();
      }
    catch(const std::bad_alloc&)
      {
        throw;
      }
    catch(const QPDFExc& exc)
      {
        fail(status_of_load_category(pdflib::load_error::category_of(exc.getErrorCode())), where + exc.what());
      }
    catch(const std::exception& exc)
      {
        fail(DPDF_ERR_UNKNOWN, where + exc.what());
      }
  }

  void copy_encryption(const pdflib::pdf_encryption_info& encryption, dpdf_document_info& info)
  {
    info.encrypted = encryption.is_encrypted();
    info.revision = encryption.get_revision();
    info.version = encryption.get_version();
    info.permissions = encryption.get_permissions();
    info.stream_method = crypt_code(encryption.get_stream_method());
    info.string_method = crypt_code(encryption.get_string_method());
    info.file_method = crypt_code(encryption.get_file_method());
  }

  // The DocumentInfo of `qpdf` (b3): the existing readers, their output copied into rows. The
  // document mutex is held. Only page dictionaries are read (destination geometry), no content.
  std::unique_ptr<dpdf_document_info> build_document_info(QPDF& qpdf)
  {
    auto info = std::make_unique<dpdf_document_info>();
    std::vector<QPDFObjectHandle> pages = qpdf.getAllPages(); // the readers take a mutable list
    QPDFObjectHandle root = qpdf.getRoot();

    read_section("language", [&] {
      const auto language = pdflib::extract_language_in_json(qpdf, root);
      if(language.is_string()) { info->language = language.get<std::string>(); }
    });
    read_section("document info", [&] { // version, /Info, XMP (raw bytes, L87), encryption: one editor reader
      const auto read = pdflib::pdf_document_info::read(qpdf);
      info->xmp = read.get_xmp();
      if(info->xmp) { info->xmp_text = dpdf_xmp::decode(*info->xmp); }
      info->pdf_version = read.get_pdf_version();
      info->extension_level = read.get_extension_level();
      for(const auto& [key, value] : read.get_info()) { info->info.push_back({utf8(key), utf8(value)}); }
      copy_encryption(read.get_encryption(), *info);
    });
    read_section("structure", [&] {
      const auto structure = pdflib::pdf_structure(qpdf, pages).get();
      info->marked = structure.is_object() and structure.value("marked", false);
      if(not structure.is_null()) // as viewer_preferences: invalid UTF-8 replaced
        {
          info->structure_tree = structure.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }
    });
    read_section("outline", [&] {
      auto items = pdflib::pdf_outline(qpdf, pages).get_items();
      if(not items) { return; }
      for(auto& item : *items)
        {
          outline_row row;
          row.title = std::move(item.title);
          row.url = std::move(item.url);
          row.level = item.level;
          row.open = item.open;
          row.object = item.object;
          copy_destination(item, row);
          info->outline.push_back(std::move(row));
        }
    });
    read_section("page labels", [&] {
      for(auto& label : pdflib::pdf_catalog_ops::page_labels(qpdf)) { info->page_labels.push_back(utf8(label)); }
    });
    read_section("viewer settings", [&] {
      const auto settings = pdflib::pdf_catalog_ops::read_settings(qpdf);
      const auto text = [&](const char* key) -> std::optional<std::string> {
        if(not settings[key].is_string()) { return std::nullopt; }
        return utf8(settings[key].get<std::string>());
      };
      info->page_layout = text("page_layout");
      info->page_mode = text("page_mode");
      if(not settings["viewer_preferences"].is_null()) // b10: JSON text, invalid UTF-8 replaced
        {
          info->viewer_preferences =
            settings["viewer_preferences"].dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }
    });
    // Named and open destinations: the editor's resolver gives the array (catalog_ops.h), the outline
    // walk's rules make the record (b5, b6). The names as the editor lists them: /Dests, then the
    // /Names /Dests tree, which wins for a name in both; sorted by name.
    read_section("named destinations", [&] {
      pdflib::pdf_outline reader(qpdf, pages);
      QPDFOutlineDocumentHelper resolver = pdflib::make_outline_helper(qpdf);
      std::map<std::string, named_destination_row> rows;
      const auto add = [&](const std::string& name, QPDFObjectHandle value) {
        pdflib::pdf_outline_item item;
        reader.read_destination(pdflib::pdf_object_json::resolve_destination(value, resolver), item);
        if(not item.has_destination) { return; }
        named_destination_row row;
        row.name = utf8(name);
        copy_destination(item, row);
        rows[row.name] = std::move(row);
      };
      QPDFObjectHandle dictionary = root.getKey("/Dests");
      if(dictionary.isDictionary())
        {
          for(const std::string& key : dictionary.getKeys()) { add(key.substr(1), dictionary.getKey(key)); }
        }
      QPDFObjectHandle names = root.getKey("/Names");
      if(names.isDictionary() and names.getKey("/Dests").isDictionary())
        {
          QPDFNameTreeObjectHelper tree(names.getKey("/Dests"), qpdf);
          for(auto itr = tree.begin(); itr != tree.end(); ++itr) { add(itr->first, itr->second); }
        }
      for(auto& entry : rows) { info->named_destinations.push_back(std::move(entry.second)); }
    });
    read_section("open destination", [&] {
      pdflib::pdf_outline reader(qpdf, pages);
      QPDFOutlineDocumentHelper resolver = pdflib::make_outline_helper(qpdf);
      pdflib::pdf_outline_item item;
      reader.read_destination(pdflib::pdf_object_json::resolve_destination(root.getKey("/OpenAction"), resolver),
                              item);
      if(not item.has_destination) { return; }
      destination_record row;
      copy_destination(item, row);
      info->open_destination.push_back(std::move(row));
    });
    read_section("attachments", [&] {
      for(const auto& entry : pdflib::pdf_attachment_ops::read(qpdf))
        {
          attachment_row row;
          row.name = utf8(entry.value("name", ""));
          row.filename = utf8(entry.value("filename", ""));
          row.description = utf8(entry.value("description", ""));
          row.mime_type = utf8(entry.value("mime_type", ""));
          row.creation_date = utf8(entry.value("creation_date", ""));
          row.modification_date = utf8(entry.value("modification_date", ""));
          row.file_size = entry.value("size", std::int64_t(0)); // b11: 0 when unknown, as the editor
          info->attachments.push_back(std::move(row));
        }
    });
    read_section("scripts", [&] {
      const auto scripts = pdflib::pdf_attachment_ops::javascript(qpdf); // items() does not own it
      for(const auto& [name, script] : scripts.items())
        {
          info->scripts.push_back({utf8(name), utf8(script.get<std::string>())});
        }
    });
    return info;
  }

  // The decode config of a request's pages, for a run and for an editor page (b4); refuses the
  // option combinations the decode cannot honour.
  std::shared_ptr<pdflib::decode_config> decode_config_of(const dpdf_request& q)
  {
    // a render draws the shapes and images (plan §5), and the text only when a cell table is built (L77)
    if(q.renderable
       and not(q.config.keep_shapes and q.config.keep_bitmaps
               and (q.config.keep_char_cells or q.config.create_word_cells or q.config.create_line_cells)))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "a renderable request keeps shapes, bitmaps and at least one cell table");
      }
    // the eager render draws from the finished page, which only a renderable request keeps (b3)
    if(q.eager and not q.renderable) { fail(DPDF_ERR_INVALID_ARGUMENT, "an eager render needs renderable = true"); }
    auto config = std::make_shared<pdflib::decode_config>(q.config);
    config->extract_font_programs = q.renderable;
    // parse-only pages skip image XObject samples (b8; inline images still decode, B34) unless
    // the image bytes are kept (b12)
    config->extract_bitmap_pixels = q.renderable or q.keep_image_bytes;
    return config;
  }

  // The parser's mutex is held. Detaches a terminal attached run: it keeps its terminal state,
  // and the engine is reset for a new run or a load. False while the attached run is running.
  bool detach_terminal_run(dpdf_parser& p)
  {
    if(p.active == nullptr) { return true; }
    if(not p.engine.run_is_terminal()) { return false; }
    auto [state, result] = p.engine.next(); // terminal: returns at once
    p.active->final_state = state;
    p.active->fatal_message = std::move(result.error_message);
    p.active = nullptr;
    p.engine.end_run(); // already claimed pages finish first
    return true;
  }

  bool has_doc(const dpdf_parser& p, std::uint64_t doc)
  {
    return std::find(p.docs.begin(), p.docs.end(), doc) != p.docs.end();
  }

  // The request's 0-based pages in a document of `count` pages.
  std::vector<int> resolve(const dpdf_request& q, int count)
  {
    std::vector<int> pages;
    switch(q.kind)
      {
      case dpdf_request::selection::all:
        for(int i = 0; i < count; ++i) { pages.push_back(i); }
        break;
      case dpdf_request::selection::range:
        for(int i = q.first; i <= std::min(q.last, count); ++i) { pages.push_back(i - 1); }
        break;
      case dpdf_request::selection::pages:
        for(auto page : q.pages)
          {
            if(page > count)
              {
                fail(DPDF_ERR_INVALID_ARGUMENT, "page " + std::to_string(page) + " of document "
                     + std::to_string(q.doc) + " is out of range (" + std::to_string(count) + " pages)");
              }
            pages.push_back(page - 1);
          }
        break;
      }
    return pages;
  }

  // ---- logging ------------------------------------------------------------------

  // The level and the callback, behind a mutex that the trampoline never takes.
  struct log_target
  {
    dpdf_log_fn fn;
    void* user_data;
  };
  std::mutex log_mutex;
  std::int32_t log_level = DPDF_LOG_ERROR;
  log_target* log_box = nullptr;
  constexpr const char* log_callback_id = "dpdf_log_callback";

  loguru::Verbosity verbosity_of(std::int32_t level)
  {
    static const loguru::Verbosity table[] = {loguru::Verbosity_INFO, loguru::Verbosity_WARNING,
                                              loguru::Verbosity_ERROR, loguru::Verbosity_FATAL};
    return table[level];
  }

  void log_trampoline(void* user_data, const loguru::Message& message)
  {
    const auto* target = static_cast<const log_target*>(user_data);
    const std::int32_t level = message.verbosity >= loguru::Verbosity_INFO ? DPDF_LOG_INFO
      : message.verbosity == loguru::Verbosity_WARNING                     ? DPDF_LOG_WARNING
      : message.verbosity == loguru::Verbosity_ERROR                       ? DPDF_LOG_ERROR
                                                                           : DPDF_LOG_FATAL;
    target->fn(target->user_data, level, message.message);
  }

  // log_mutex is held. The new box is registered before the old one goes (no gap); loguru
  // removes the first entry with the id, the old one, and no call of it is in flight after.
  void apply_log_state(log_target* box)
  {
    if(box != nullptr)
      {
        loguru::add_callback(log_callback_id, &log_trampoline, box, verbosity_of(log_level));
      }
    if(log_box != nullptr) { loguru::remove_callback(log_callback_id); }
    if(log_box != box) { delete log_box; }
    log_box = box;
    loguru::g_stderr_verbosity = box != nullptr ? loguru::Verbosity_OFF : verbosity_of(log_level);
  }

  // A2 (L60): ERROR unless the caller sets a level. Only this library's copy of loguru is set,
  // except in a system-loguru build, where every loguru user in the process shares it.
  [[maybe_unused]] const bool default_log_level = (loguru::g_stderr_verbosity = loguru::Verbosity_ERROR, true);
}

extern "C" {

// ---- lib -------------------------------------------------------------------

DPDF_API uint32_t dpdf_abi_version(void)
{
  return DPDF_ABI_VERSION;
}

DPDF_API const char* dpdf_version(void)
{
  return DPDF_VERSION;
}

DPDF_API dpdf_status dpdf_set_log_level(int32_t level, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    if(level < DPDF_LOG_INFO or level > DPDF_LOG_FATAL)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "unknown log level " + std::to_string(level));
      }
    std::lock_guard<std::mutex> guard(log_mutex);
    log_level = level;
    apply_log_state(log_box); // re-registers the callback at the new level
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_set_log_callback(dpdf_log_fn fn_or_null, void* user_data,
                                           dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto box = fn_or_null ? std::make_unique<log_target>(log_target{fn_or_null, user_data}) : nullptr;
    std::lock_guard<std::mutex> guard(log_mutex);
    apply_log_state(box.get());
    box.release(); // log_box owns it now; released only once add_callback has not thrown
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_set_resources_dir(const char* utf8_path, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(utf8_path, "utf8_path");
    const auto path = utils::filesystem::from_utf8(utf8_path);
    if(not std::filesystem::is_directory(path))
      {
        fail(DPDF_ERR_IO, std::string("not a directory: ") + utf8_path);
      }
    if(pdflib::pdf_resource<pdflib::PAGE_FONT>::is_initialised())
      {
        fail(DPDF_ERR_INVALID_ARGUMENT,
             "assets are loaded once per process; call dpdf_set_resources_dir before the first parser");
      }
    resource_utils::set_resources_dir(path);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_count(const dpdf_source_t* source, int32_t* count,
                                     dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& s = require(source, "source");
    require_out(count, "count");
    // The load's own QPDF calls and error categories, without a parser.
    auto decoder = std::make_unique<pdflib::pdf_decoder<pdflib::DOCUMENT>>();
    auto password = s.password;
    bool opened = decoder->process_document_from_bytesio(s.bytes, password, "page count", false);
    for(const auto& next : s.alternatives)
      {
        if(opened or decoder->get_load_error_category() != pdflib::load_error::PASSWORD) { break; }
        decoder = std::make_unique<pdflib::pdf_decoder<pdflib::DOCUMENT>>();
        password = next;
        opened = decoder->process_document_from_bytesio(s.bytes, password, "page count", false);
      }
    if(not opened)
      {
        fail(status_of_load_category(decoder->get_load_error_category()), decoder->get_load_error_message());
      }
    *count = decoder->get_number_of_pages();
    return DPDF_OK;
  });
}

// ---- error -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_error_category(const dpdf_error_t* error)
{
  return error ? error->category : DPDF_ERR_INVALID_ARGUMENT;
}

DPDF_API const char* dpdf_error_message(const dpdf_error_t* error)
{
  return error ? error->message.c_str() : "";
}

DPDF_API dpdf_status dpdf_error_page_number(const dpdf_error_t* error, bool* has_page,
                                            int32_t* page_number)
{
  if(error == nullptr or has_page == nullptr or page_number == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *has_page = error->page_number.has_value();
  *page_number = error->page_number.value_or(0);
  return DPDF_OK;
}

DPDF_API void dpdf_error_release(dpdf_error_t* error)
{
  delete error;
}

// ---- source ----------------------------------------------------------------

} // extern "C"

namespace
{
  std::unique_ptr<dpdf_source> file_source(const char* utf8_path)
  {
    require(utf8_path, "utf8_path");
    auto source = std::make_unique<dpdf_source>();
    try
      {
        source->bytes = utils::filesystem::read_binary_file(utf8_path);
      }
    catch(const std::exception& exc)
      {
        fail(DPDF_ERR_IO, exc.what());
      }
    return source;
  }

  std::unique_ptr<dpdf_source> bytes_source(const void* data, size_t size)
  {
    require_out(data, "data");
    if(size == 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "size is 0"); }
    auto source = std::make_unique<dpdf_source>();
    source->bytes = std::make_shared<std::string>(static_cast<const char*>(data), size);
    return source;
  }

  // A password of a DPDF_PASSWORD_* kind (4f.1), prepared now (_pdf_password.input_passwords): the reader takes
  // a C string, so no NUL byte; text that is not UTF-8 is refused.
  void set_password(dpdf_source& source, int32_t kind, const uint8_t* password, size_t size)
  {
    if(kind != DPDF_PASSWORD_TEXT and kind != DPDF_PASSWORD_BYTES)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "password_kind is DPDF_PASSWORD_TEXT or DPDF_PASSWORD_BYTES");
      }
    require_out(password, "password");
    const std::string_view given(reinterpret_cast<const char*>(password), size);
    if(given.find('\0') != std::string_view::npos)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "the PDF password API cannot represent a NUL byte");
      }
    try
      {
        std::tie(source.password, source.alternatives) = dpdf_password::input_passwords(given, kind == DPDF_PASSWORD_TEXT);
      }
    catch(const dpdf_password::refused& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, exc.what());
      }
  }

}

extern "C" {

DPDF_API dpdf_status dpdf_source_from_file(const char* utf8_path, int32_t password_kind,
                                           const uint8_t* password_or_null, size_t password_size,
                                           dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    auto source = file_source(utf8_path);
    if(password_or_null) { set_password(*source, password_kind, password_or_null, password_size); }
    *out = source.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_source_from_bytes(const void* data, size_t size, int32_t password_kind,
                                            const uint8_t* password_or_null, size_t password_size,
                                            dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    auto source = bytes_source(data, size);
    if(password_or_null) { set_password(*source, password_kind, password_or_null, password_size); }
    *out = source.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_source_has_password(const dpdf_source_t* source, bool* has_password)
{
  if(source == nullptr or has_password == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *has_password = source->password.has_value();
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_source_bytes(const dpdf_source_t* source, const uint8_t** data, size_t* size)
{
  if(source == nullptr or data == nullptr or size == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *data = reinterpret_cast<const uint8_t*>(source->bytes->data());
  *size = source->bytes->size();
  return DPDF_OK;
}

DPDF_API void dpdf_source_retain(dpdf_source_t* source) { retain(source); }
DPDF_API void dpdf_source_release(dpdf_source_t* source) { release(source); }

// ---- parser ----------------------------------------------------------------

DPDF_API dpdf_status dpdf_parser_create(int32_t threads, int32_t max_pending_results,
                                        int32_t release_native_memory_every_n_pages,
                                        dpdf_parser_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    // threads = 0 drops every page; max_pending_results = 0 blocks the workers forever.
    if(threads < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "threads must be >= 1"); }
    if(max_pending_results < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "max_pending_results must be >= 1"); }
    if(release_native_memory_every_n_pages < 0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "release_native_memory_every_n_pages must be >= 0");
      }

    require_assets();

    *out = std::make_unique<dpdf_parser>(threads, max_pending_results, release_native_memory_every_n_pages).release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_load(dpdf_parser_t* parser, const dpdf_source_t* source,
                                      uint64_t* doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    const auto& s = require(source, "source");
    require_out(doc, "doc");
    std::uint64_t id = 0;
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not detach_terminal_run(p)) { fail(DPDF_ERR_INVALID_ARGUMENT, "cannot load while a run is running"); }
      id = p.next_doc++;
    }
    // Outside the bookkeeping lock: the load logs. No run can start meanwhile (one thread at a time).
    const std::string key = doc_key(id);
    if(not p.engine.load_document_from_buffer(key, s.bytes, s.password, s.alternatives))
      {
        const auto reason = p.engine.take_load_error(key);
        const auto category = reason.find("category");
        const auto message = reason.find("message");
        fail(category == reason.end() ? DPDF_ERR_UNKNOWN : status_of_load_category(category->second),
             message == reason.end() ? std::string("load failed") : message->second);
      }
    std::lock_guard<std::mutex> guard(p.mutex);
    p.docs.push_back(id);
    *doc = id;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_page_count(const dpdf_parser_t* parser, uint64_t doc,
                                            int32_t* count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& p = require(parser, "parser");
    require_out(count, "count");
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not has_doc(p, doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(doc)); }
    }
    *count = p.engine.number_of_pages(doc_key(doc));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_unload(dpdf_parser_t* parser, uint64_t doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not detach_terminal_run(p))
        {
          fail(DPDF_ERR_INVALID_ARGUMENT, "cannot unload while pages of a run are outstanding; cancel first");
        }
      if(not has_doc(p, doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(doc)); }
      p.docs.erase(std::find(p.docs.begin(), p.docs.end(), doc));
    }
    // Outside the bookkeeping lock: the decoder's destruction logs. Pages already returned survive.
    p.engine.unload_document(doc_key(doc));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_parser_document_info(const dpdf_parser_t* parser, uint64_t doc,
                                               dpdf_document_info_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& p = require(parser, "parser");
    require_out(out, "out");
    *out = nullptr;
    decltype(p.engine.find_document("")) decoder;
    {
      std::lock_guard<std::mutex> guard(p.mutex);
      if(not has_doc(p, doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(doc)); }
      decoder = p.engine.find_document(doc_key(doc)); // shared: a later unload cannot free it under us
    }
    // under the document mutex, which the workers take to copy a page out
    *out = decoder->with_qpdf([](QPDF& qpdf) { return build_document_info(qpdf); }).release();
    return DPDF_OK;
  });
}

DPDF_API void dpdf_parser_retain(dpdf_parser_t* parser) { retain(parser); }
DPDF_API void dpdf_parser_release(dpdf_parser_t* parser) { release(parser); }

// ---- run -------------------------------------------------------------------

// ---- request ---------------------------------------------------------------

DPDF_API dpdf_status dpdf_request_create(uint64_t doc, dpdf_request_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = std::make_unique<dpdf_request>(dpdf_request{doc}).release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_range(dpdf_request_t* request, int32_t first, int32_t last,
                                            dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(first < 1 or last < first)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "invalid page range [" + std::to_string(first) + ", "
             + std::to_string(last) + "]");
      }
    q.kind = dpdf_request::selection::range;
    q.first = first;
    q.last = last;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_pages(dpdf_request_t* request, const int32_t* pages,
                                            size_t n, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(n > 0) { require_out(pages, "pages"); }
    std::vector<std::int32_t> sorted(pages, pages + n);
    for(auto page : sorted)
      {
        if(page < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "invalid page number " + std::to_string(page)); }
      }
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    q.kind = dpdf_request::selection::pages;
    q.pages = std::move(sorted);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_renderable(dpdf_request_t* request, bool renderable,
                                                 dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").renderable = renderable;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_shapes(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.keep_shapes = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_bitmaps(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.keep_bitmaps = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_clips(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.keep_clips = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_char_cells(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.keep_char_cells = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_create_word_cells(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.create_word_cells = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_create_line_cells(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.create_line_cells = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_glyphs(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.keep_glyphs = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_char_normalization(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.do_char_normalization = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_apply_actual_text(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.apply_actual_text = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_detect_occluded_text(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.do_detect_occluded_text = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_remove_duplicate_cells(dpdf_request_t* request, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").config.do_remove_duplicate_cells = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_keep_image_bytes(dpdf_request_t* request, bool keep, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(request, "request").keep_image_bytes = keep;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_page_boundary(dpdf_request_t* request, int32_t box,
                                                    dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(box != DPDF_BOX_CROP and box != DPDF_BOX_MEDIA)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "the page boundary must be DPDF_BOX_CROP or DPDF_BOX_MEDIA");
      }
    q.config.page_boundary = box == DPDF_BOX_MEDIA ? "media_box" : "crop_box";
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_min_visible_clip_extent(dpdf_request_t* request,
                                                              double extent, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(not std::isfinite(extent) or extent < 0.0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "min_visible_clip_extent must be finite and >= 0");
      }
    q.config.min_visible_clip_extent = extent;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_max_num_lines(dpdf_request_t* request, int32_t max, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(max < -1) { fail(DPDF_ERR_INVALID_ARGUMENT, "max_num_lines must be -1 (no cap) or >= 0"); }
    q.config.max_num_lines = max;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_max_num_bitmaps(dpdf_request_t* request, int32_t max, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(max < -1) { fail(DPDF_ERR_INVALID_ARGUMENT, "max_num_bitmaps must be -1 (no cap) or >= 0"); }
    q.config.max_num_bitmaps = max;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_request_set_eager_render(dpdf_request_t* request,
                                                   const dpdf_render_config_t* config_or_null,
                                                   dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& q = require(request, "request");
    if(config_or_null == nullptr)
      {
        q.eager.reset();
        return DPDF_OK;
      }
    require_valid(config_or_null->config);
    if(config_or_null->crop) { fail(DPDF_ERR_INVALID_ARGUMENT, "an eager render has no crop: it is the page image"); }
    q.eager = std::make_shared<const pdflib::render_config>(config_or_null->config);
    return DPDF_OK;
  });
}

DPDF_API void dpdf_request_release(dpdf_request_t* request)
{
  delete request;
}

// ---- render config -------------------------------------------------------------

DPDF_API dpdf_status dpdf_render_config_create(dpdf_render_config_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = std::make_unique<dpdf_render_config>().release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_scale(dpdf_render_config_t* config, double scale,
                                                 dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    const auto s = static_cast<float>(scale); // the renderer keeps a float
    if(not(std::isfinite(s) and s > 0.0f)) { fail(DPDF_ERR_INVALID_ARGUMENT, "scale must be finite and > 0 as a float"); }
    c.config.scale = s;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_canvas_size(dpdf_render_config_t* config, int32_t width,
                                                       int32_t height, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    if(width < 0 or height < 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "a canvas side must be >= 0"); }
    c.config.canvas_width = width > 0 ? width : -1;
    c.config.canvas_height = height > 0 ? height : -1;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_crop(dpdf_render_config_t* config, double x0, double y0,
                                                double x1, double y1, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    if(not(std::isfinite(x0) and std::isfinite(y0) and std::isfinite(x1) and std::isfinite(y1)) or x1 <= x0
       or y1 <= y0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "a crop needs finite x0 < x1 and y0 < y1");
      }
    c.crop = std::array<double, 4>{x0, y0, x1, y1};
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_format(dpdf_render_config_t* config, int32_t format,
                                                  dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config");
    if(format != DPDF_PIXEL_RGBA8) { fail(DPDF_ERR_INVALID_ARGUMENT, "the pixel format must be DPDF_PIXEL_RGBA8"); }
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_render_text(dpdf_render_config_t* config, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.render_text = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_render_shapes(dpdf_render_config_t* config, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.render_shapes = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_render_shadings(dpdf_render_config_t* config, bool value,
                                                            dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.render_shadings = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_render_non_rect_clip_masks(dpdf_render_config_t* config, bool value,
                                                                       dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.render_non_rect_clip_masks = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_render_soft_masks(dpdf_render_config_t* config, bool value,
                                                              dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.render_soft_masks = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_resolve_fonts(dpdf_render_config_t* config, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.resolve_fonts = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_use_embedded_fonts(dpdf_render_config_t* config, bool value,
                                                               dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.use_embedded_fonts = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_fit_glyph_bbox_to_target(dpdf_render_config_t* config, bool value,
                                                                     dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.fit_glyph_bbox_to_target = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_draw_text_bbox(dpdf_render_config_t* config, bool value, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.draw_text_bbox = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_draw_text_basepoint(dpdf_render_config_t* config, bool value,
                                                                dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.draw_text_basepoint = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_display_widgets(dpdf_render_config_t* config, bool value,
                                                            dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(config, "config").config.display_widgets = value;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_min_stroke_width(dpdf_render_config_t* config, double width,
                                                            dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    const auto w = static_cast<float>(width); // the renderer keeps a float
    if(not(std::isfinite(w) and w >= 0.0f)) { fail(DPDF_ERR_INVALID_ARGUMENT, "min_stroke_width must be finite and >= 0 as a float"); }
    c.config.min_stroke_width = w;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_font_similarity_cutoff(dpdf_render_config_t* config, double cutoff,
                                                                  dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    if(not(cutoff >= 0.0 and cutoff <= 1.0)) { fail(DPDF_ERR_INVALID_ARGUMENT, "font_similarity_cutoff must be in [0, 1]"); }
    c.config.font_similarity_cutoff = static_cast<float>(cutoff);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_glyph_bbox_cache_capacity(dpdf_render_config_t* config,
                                                                     int64_t capacity, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    if(capacity < 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "glyph_bbox_cache_capacity must be >= 0"); }
    c.config.glyph_bbox_cache_capacity = static_cast<std::size_t>(capacity);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_render_config_set_color_widgets(dpdf_render_config_t* config, int32_t r, int32_t g,
                                                         int32_t b, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& c = require(config, "config");
    for(int32_t channel : {r, g, b})
      {
        if(channel < 0 or channel > 255) { fail(DPDF_ERR_INVALID_ARGUMENT, "color_widgets channels must be in [0, 255]"); }
      }
    c.config.color_widgets = {r, g, b};
    return DPDF_OK;
  });
}

DPDF_API void dpdf_render_config_release(dpdf_render_config_t* config)
{
  delete config;
}

// ---- run -------------------------------------------------------------------

DPDF_API dpdf_status dpdf_run_create(dpdf_parser_t* parser,
                                     const dpdf_request_t* const* requests, size_t n,
                                     dpdf_run_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& p = require(parser, "parser");
    require_out(out, "out");
    *out = nullptr;
    if(requests == nullptr or n == 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "a run needs at least one request"); }

    std::lock_guard<std::mutex> guard(p.mutex);
    if(not detach_terminal_run(p)) { fail(DPDF_ERR_INVALID_ARGUMENT, "a run of this parser is running"); }

    auto run = std::make_unique<dpdf_run>();
    std::vector<docling::run_request> engine_requests;
    std::map<std::uint64_t, std::vector<bool>> selected; // L62: no (document, page) twice
    for(std::size_t i = 0; i < n; ++i)
      {
        const auto& q = require(requests[i], "a request");
        if(not has_doc(p, q.doc)) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document " + std::to_string(q.doc)); }
        auto config = decode_config_of(q);
        const int count = p.engine.number_of_pages(doc_key(q.doc));
        auto pages = resolve(q, count);
        auto& seen = selected[q.doc];
        seen.resize(count);
        for(int page : pages)
          {
            if(seen[page])
              {
                fail(DPDF_ERR_INVALID_ARGUMENT, "two requests select page " + std::to_string(page + 1)
                     + " of document " + std::to_string(q.doc));
              }
            seen[page] = true;
          }
        run->total += static_cast<std::int64_t>(pages.size());
        // decode oversampled images for the eager scale (L236; the canvas form's scale depends on each
        // page's size, so its render decodes them again for it, L242)
        if(q.eager and q.eager->scale > 0.0f) { config->bitmap_target_pixels_per_unit = q.eager->scale; }
        run->renderable.push_back(q.renderable);
        run->keep_image_bytes.push_back(q.keep_image_bytes);
        run->configs.push_back(config);
        run->eagers.push_back(q.eager);
        run->docs.push_back(q.doc);
        engine_requests.push_back({doc_key(q.doc), std::move(pages), std::move(config), q.eager});
      }
    try
      {
        p.engine.start_run(std::move(engine_requests));
      }
    catch(const std::exception& exc)
      {
        fail(DPDF_ERR_FATAL, exc.what()); // nothing started: the parser stays usable
      }
    retain(parser);
    run->parser = parser;
    p.active = run.get();
    *out = run.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_total(const dpdf_run_t* run, int64_t* total)
{
  if(run == nullptr or total == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *total = run->total;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_run_next(dpdf_run_t* run, int32_t* state, uint64_t* doc,
                                   int32_t* page_number, dpdf_page_t** page,
                                   dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    require_out(state, "state");
    require_out(doc, "doc");
    require_out(page_number, "page_number");
    require_out(page, "page");
    *page = nullptr;
    *doc = 0;
    *page_number = 0;

    bool attached = false;
    {
      std::lock_guard<std::mutex> guard(r.parser->mutex);
      attached = r.parser->active == &r;
    }
    // A detached run's state is final; an attached one asks the engine (one thread at a time,
    // so no other run of the parser can start meanwhile).
    auto [outcome, result] = attached ? r.parser->engine.next()
                                      : std::pair{r.final_state, docling::page_decode_result{}};
    if(not attached) { result.error_message = r.fatal_message; }
    if(outcome == docling::run_state::fatal)
      {
        *state = DPDF_RUN_FATAL;
        fail(DPDF_ERR_FATAL, result.error_message);
      }
    if(outcome == docling::run_state::done or outcome == docling::run_state::cancelled)
      {
        *state = outcome == docling::run_state::done ? DPDF_RUN_DONE : DPDF_RUN_CANCELLED; // A4: status OK
        return DPDF_OK;
      }

    *doc = std::stoull(result.doc_key);
    *page_number = result.page_number + 1; // the one 0-based -> 1-based conversion (rule 1)
    if(not result.success or not result.page)
      {
        *state = DPDF_RUN_PAGE_ERROR;
        set_error(err, status_of_load_category(result.error_category), result.error_message.c_str(),
                  *page_number);
        return DPDF_OK;
      }

    auto handle = std::make_unique<dpdf_page>();
    handle->storage = std::move(result.page);
    handle->renderable = r.renderable.at(result.request); // the request's, not the parser's (L62)
    handle->keep_image_bytes = r.keep_image_bytes.at(result.request);
    handle->config = r.configs.at(result.request);
    handle->eager = r.eagers.at(result.request);
    if(handle->eager)
      {
        handle->eager_pixels = std::move(result.eager_image);
        if(not handle->eager_pixels) { handle->eager_pixels = std::make_shared<std::vector<std::uint8_t>>(); }
        handle->eager_height = result.eager_shape[0];
        handle->eager_width = result.eager_shape[1];
      }
    *page = handle.release();
    *state = DPDF_RUN_PAGE;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_cancel(dpdf_run_t* run, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    std::lock_guard<std::mutex> guard(r.parser->mutex);
    if(r.parser->active == &r) { r.parser->engine.cancel_run(); } // a detached run: no-op
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_run_cancel_document(dpdf_run_t* run, uint64_t doc, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& r = require(run, "run");
    std::lock_guard<std::mutex> guard(r.parser->mutex);
    if(r.parser->active == &r and std::find(r.docs.begin(), r.docs.end(), doc) != r.docs.end())
      {
        r.parser->engine.cancel_document(doc_key(doc));
      }
    return DPDF_OK;
  });
}

DPDF_API void dpdf_run_retain(dpdf_run_t* run) { retain(run); }
DPDF_API void dpdf_run_release(dpdf_run_t* run) { release(run); }

// ---- page ------------------------------------------------------------------

DPDF_API dpdf_status dpdf_page_number(const dpdf_page_t* page, int32_t* page_number)
{
  if(page == nullptr or page_number == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *page_number = page->storage->get_page_number() + 1;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_is_renderable(const dpdf_page_t* page, bool* renderable)
{
  if(page == nullptr or renderable == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *renderable = page->renderable;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_box(const dpdf_page_t* page, int32_t box, double* x0, double* y0,
                                   double* x1, double* y1, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(x0, "x0");
    require_out(y0, "y0");
    require_out(x1, "x1");
    require_out(y1, "y1");
    const auto& dimension = pg.storage->get_page_dimension();
    std::array<double, 4> b{};
    switch(box)
      {
      case DPDF_BOX_MEDIA: b = dimension.get_media_bbox(); break;
      case DPDF_BOX_CROP: b = dimension.get_crop_bbox(); break;
      case DPDF_BOX_BLEED: b = dimension.get_bleed_bbox(); break;
      case DPDF_BOX_TRIM: b = dimension.get_trim_bbox(); break;
      case DPDF_BOX_ART: b = dimension.get_art_bbox(); break;
      default: fail(DPDF_ERR_INVALID_ARGUMENT, "unknown box " + std::to_string(box));
      }
    // the stored boxes are turned by /Rotate; the page frame also starts at the page_boundary box (L197)
    const auto origin = pg.storage->get_page_frame_origin();
    *x0 = b[0] - origin.first;
    *y0 = b[1] - origin.second;
    *x1 = b[2] - origin.first;
    *y1 = b[3] - origin.second;
    return DPDF_OK;
  });
}

namespace
{
  // Both corners into the page frame (or back to user space), the result ordered (x0 <= x1, y0 <= y1).
  dpdf_status map_rect(const dpdf_page_t* page, double x0, double y0, double x1, double y1, double* out_x0,
                       double* out_y0, double* out_x1, double* out_y1, dpdf_error_t** err, bool to_user)
  {
    const auto map = [to_user](const pdflib::page_storage& s, double x, double y) {
      return to_user ? s.from_page_frame_point(x, y) : s.to_page_frame_point(x, y);
    };
    return guarded(err, [&]() {
      const auto& pg = require(page, "page");
      require_out(out_x0, "out_x0");
      require_out(out_y0, "out_y0");
      require_out(out_x1, "out_x1");
      require_out(out_y1, "out_y1");
      const auto a = map(*pg.storage, x0, y0), b = map(*pg.storage, x1, y1);
      *out_x0 = std::min(a.first, b.first);
      *out_y0 = std::min(a.second, b.second);
      *out_x1 = std::max(a.first, b.first);
      *out_y1 = std::max(a.second, b.second);
      return DPDF_OK;
    });
  }
}

DPDF_API dpdf_status dpdf_page_from_user_space(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                               double* out_x0, double* out_y0, double* out_x1, double* out_y1,
                                               dpdf_error_t** err)
{
  return map_rect(page, x0, y0, x1, y1, out_x0, out_y0, out_x1, out_y1, err, false);
}

DPDF_API dpdf_status dpdf_page_to_user_space(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                             double* out_x0, double* out_y0, double* out_x1, double* out_y1,
                                             dpdf_error_t** err)
{
  return map_rect(page, x0, y0, x1, y1, out_x0, out_y0, out_x1, out_y1, err, true);
}

DPDF_API dpdf_status dpdf_page_size(const dpdf_page_t* page, double* width, double* height)
{
  if(page == nullptr or width == nullptr or height == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  const auto bbox = page->storage->get_page_dimension().get_bbox();
  *width = bbox[2] - bbox[0];
  *height = bbox[3] - bbox[1];
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_rotation(const dpdf_page_t* page, int32_t* degrees)
{
  if(page == nullptr or degrees == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *degrees = ((page->storage->get_page_frame_angle() % 360) + 360) % 360;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_user_unit(const dpdf_page_t* page, double* user_unit)
{
  if(page == nullptr or user_unit == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *user_unit = page->storage->get_page_dimension().get_user_unit();
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_page_table(const dpdf_page_t* page, int32_t kind,
                                     dpdf_table_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    auto& storage = *pg.storage;

    auto table = std::make_unique<dpdf_table>();
    table->storage = pg.storage;
    table->kind = kind;
    switch(kind)
      {
      case DPDF_TABLE_CHAR_CELLS:
        if(not pg.config->keep_char_cells) { fail(DPDF_ERR_MISSING_CONTENT, "char cells were not kept"); }
        bind_container(*table, storage.get_char_cells(), cell_fields);
        break;
      case DPDF_TABLE_WORD_CELLS:
        if(not storage.has_word_cells()) { fail(DPDF_ERR_MISSING_CONTENT, "word cells were not created"); }
        bind_container(*table, storage.get_word_cells(), cell_fields);
        break;
      case DPDF_TABLE_LINE_CELLS:
        if(not storage.has_line_cells()) { fail(DPDF_ERR_MISSING_CONTENT, "line cells were not created"); }
        bind_container(*table, storage.get_line_cells(), cell_fields);
        break;
      case DPDF_TABLE_SHAPES:
        require_shapes(pg);
        bind_container(*table, storage.get_page_shapes(), shape_fields);
        break;
      case DPDF_TABLE_IMAGES:
        require_bitmaps(pg);
        bind_container(*table, storage.get_page_images(), image_fields);
        break;
      case DPDF_TABLE_WIDGETS: bind_container(*table, storage.get_page_widgets(), widget_fields); break;
      case DPDF_TABLE_HYPERLINKS: bind_container(*table, storage.get_page_hyperlinks(), link_fields); break;
      case DPDF_TABLE_ANNOTATIONS:
        bind_container(*table, storage.get_page_annotations(), annotation_fields);
        break;
      case DPDF_TABLE_TIMINGS:
        {
          const auto sums = storage.get_timings().to_sum_map();
          const std::map<std::string, double> sorted(sums.begin(), sums.end());
          for(const auto& [step, seconds] : sorted) { table->timings.push_back({step, seconds}); }
          bind_container(*table, table->timings, timing_fields);
          break;
        }
      default: fail(DPDF_ERR_INVALID_ARGUMENT, "unknown table kind " + std::to_string(kind));
      }
    *out = table.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_render(const dpdf_page_t* page, double scale,
                                      dpdf_image_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    const auto s = static_cast<float>(scale); // the renderer keeps a float
    if(not(std::isfinite(s) and s > 0.0f))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "scale must be finite and > 0 as a float");
      }
    dpdf_render_config config;
    config.config.scale = s;
    *out = render_page_image(pg, config);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_render_with_config(const dpdf_page_t* page, const dpdf_render_config_t* config,
                                                  dpdf_image_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    const auto& cfg = require(config, "config");
    require_out(out, "out");
    *out = nullptr;
    require_valid(cfg.config);
    *out = render_page_image(pg, cfg);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_crop(const dpdf_page_t* page, double x0, double y0, double x1, double y1,
                                    double scale, dpdf_image_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    const auto s = static_cast<float>(scale);
    if(not(std::isfinite(s) and s > 0.0f)) { fail(DPDF_ERR_INVALID_ARGUMENT, "scale must be finite and > 0 as a float"); }
    if(not(std::isfinite(x0) and std::isfinite(y0) and std::isfinite(x1) and std::isfinite(y1)) or x1 <= x0
       or y1 <= y0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "a crop needs finite x0 < x1 and y0 < y1");
      }
    *out = crop_page_image(pg, s, {x0, y0, x1, y1});
    return DPDF_OK;
  });
}

DPDF_API void dpdf_page_release_render_cache(const dpdf_page_t* page)
{
  if(page == nullptr) { return; }
  std::shared_ptr<std::vector<std::uint8_t>> slot; // freed outside the lock
  std::lock_guard<std::mutex> guard(page->crop_mutex);
  slot = std::move(page->crop_pixels);
}

DPDF_API dpdf_status dpdf_private_page_render_export(const dpdf_page_t* page, dpdf_span_t* instructions,
                                                     dpdf_span_t* bitmaps, const dpdf_span_t** buffers,
                                                     int64_t* buffer_count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(instructions, "instructions");
    require_out(bitmaps, "bitmaps");
    require_out(buffers, "buffers");
    require_out(buffer_count, "buffer_count");
    if(not pg.renderable) { fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without renderable = true"); }
    std::call_once(pg.render_export_once, [&] {
      pg.bitmap_buffers.clear(); // a call that threw part-way did not set the flag
      auto& recorded = pg.storage->get_instructions();
      pg.render_instructions = pdflib::export_render_instructions(recorded).dump();
      auto artifacts = pdflib::export_bitmap_artifacts(recorded);
      pg.bitmap_artifacts = artifacts.rows.dump();
      pg.bitmap_raw = std::move(artifacts.raw);
      pg.bitmap_encoded = std::move(artifacts.encoded);
      for(std::size_t i = 0; i < pg.bitmap_raw.size(); ++i)
        {
          const auto& raw = pg.bitmap_raw[i];
          const auto& encoded = pg.bitmap_encoded[i];
          pg.bitmap_buffers.push_back(raw ? dpdf_span_t{raw->data(), static_cast<int64_t>(raw->size())}
                                          : dpdf_span_t{nullptr, 0});
          pg.bitmap_buffers.push_back({encoded.data(), static_cast<int64_t>(encoded.size())});
        }
    });
    *instructions = span_of(pg.render_instructions);
    *bitmaps = span_of(pg.bitmap_artifacts);
    *buffers = pg.bitmap_buffers.empty() ? nullptr : pg.bitmap_buffers.data();
    *buffer_count = static_cast<int64_t>(pg.bitmap_buffers.size());
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_intersects(const dpdf_page_t* page, double x0, double y0,
                                          double x1, double y1, uint32_t content_mask,
                                          bool* out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    constexpr uint32_t all = DPDF_CONTENT_CHARS | DPDF_CONTENT_SHAPES | DPDF_CONTENT_BITMAPS;
    if(content_mask == 0 or (content_mask & ~all) != 0)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "content_mask must be a non-empty set of DPDF_CONTENT_* bits");
      }
    const auto& config = *pg.config;
    if((content_mask & DPDF_CONTENT_CHARS) != 0
       and not(config.keep_char_cells or config.create_word_cells or config.create_line_cells))
      {
        fail(DPDF_ERR_MISSING_CONTENT, "no cells were created");
      }
    if((content_mask & DPDF_CONTENT_SHAPES) != 0) { require_shapes(pg); }
    if((content_mask & DPDF_CONTENT_BITMAPS) != 0) { require_bitmaps(pg); }
    *out = pg.storage->intersects_with({x0, y0, x1, y1},
                                       content_mask & DPDF_CONTENT_CHARS,
                                       content_mask & DPDF_CONTENT_SHAPES,
                                       content_mask & DPDF_CONTENT_BITMAPS);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_text(const dpdf_page_t* page, int32_t mode, dpdf_span_t* out,
                                    dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    auto& storage = *pg.storage;
    if(mode == DPDF_TEXT_PLAIN and not storage.has_line_cells())
      {
        fail(DPDF_ERR_MISSING_CONTENT, "line cells were not created");
      }
    if(mode == DPDF_TEXT_LAYOUT and not storage.has_word_cells())
      {
        fail(DPDF_ERR_MISSING_CONTENT, "word cells were not created");
      }
    if(mode != DPDF_TEXT_PLAIN and mode != DPDF_TEXT_LAYOUT)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "unknown text mode " + std::to_string(mode));
      }
    const auto i = static_cast<std::size_t>(mode - 1);
    std::call_once(pg.text_once[i], [&] {
      pg.text[i] = mode == DPDF_TEXT_PLAIN ? pdflib::pdf_text_layout::plain(storage.get_line_cells())
                                           : pdflib::pdf_text_layout::layout(storage.get_word_cells());
    });
    *out = span_of(pg.text[i]);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_shape_lines(const dpdf_page_t* page, bool horizontal, bool vertical,
                                           double tolerance, dpdf_table_t** out,
                                           dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    require_tolerance(tolerance);
    if(not horizontal and not vertical)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "shape_lines needs horizontal, vertical or both");
      }
    require_shapes(pg);
    *out = box_table(pg.storage->get_shape_lines(horizontal, vertical, tolerance));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_connected_shape_bounds(const dpdf_page_t* page, double tolerance,
                                                      dpdf_table_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    require_tolerance(tolerance);
    require_shapes(pg);
    *out = box_table(pg.storage->get_connected_shape_bounding_boxes(tolerance));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_encoded_image_count(const dpdf_page_t* page, size_t* count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(count, "count");
    *count = encoded_image_count(require(page, "page"));
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_encoded_image(const dpdf_page_t* page, size_t index, dpdf_encoded_image_t** out,
                                             dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    const std::size_t count = encoded_image_count(pg);
    if(index >= count)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "image " + std::to_string(index) + " is out of range ("
             + std::to_string(count) + " images)");
      }
    const auto& item = pg.storage->get_page_images()[index];
    auto image = std::make_unique<dpdf_encoded_image>();
    image->bytes = item.get_image_as_bytes(); // a copy, or a JPEG encode (spec §1.4)
    image->format = encoded_format(item);
    image->color_model = encoded_color_model(item);
    image->width = item.image_width;
    image->height = item.image_height;
    image->bits_per_component = item.bits_per_component;
    image->box = {item.x0, item.y0, item.x1, item.y1};
    // a PDF name may hold any bytes: fixed as utf8() fixes the other names (4f.5 F2; utf8 alone is ambiguous here)
    image->name = utils::string::fix_into_valid_utf8(item.xobject_key);
    *out = image.release();
    return DPDF_OK;
  });
}

namespace
{
  // dpdf_page_decoded_image (L195 (5), D20): the placement's samples at full resolution through the renderer's
  // colour step, straight alpha; a soft mask or /Mask is the alpha, a stencil the placement's fill colour. Nothing
  // is kept.
  dpdf_image* decode_page_image(const pdflib::page_item<pdflib::PAGE_IMAGE>& item)
  {
    if(item.bits_per_component == 16) { fail(DPDF_ERR_UNSUPPORTED, "16-bit images are not decoded yet (B95, Q71)"); }
    // an array colour space is stored as its JSON text, ["/Lab", {...}]
    if(item.color_space == "/Lab" or item.color_space.rfind("[\"/Lab\"", 0) == 0)
      {
        fail(DPDF_ERR_UNSUPPORTED, "/Lab images are not decoded (B94)");
      }
    const auto samples = pdflib::pdf_state<pdflib::BITMAP>::decode_samples(item, 0);
    const int h = samples.shape[0], w = samples.shape[1], sc = samples.shape[2];
    const std::size_t n = static_cast<std::size_t>(std::max(h, 0)) * static_cast<std::size_t>(std::max(w, 0));
    if(not samples.data or n == 0 or sc < 1 or samples.data->size() < n * static_cast<std::size_t>(sc))
      {
        fail(DPDF_ERR_DAMAGED, "the image's samples could not be decoded");
      }
    // as the renderer: a soft mask on another grid is ignored
    const std::vector<std::uint8_t>* alpha =
      item.soft_mask_data and not item.image_mask and item.soft_mask_data->size() >= n ? item.soft_mask_data.get()
                                                                                        : nullptr;
    auto image = std::make_unique<dpdf_image>();
    image->pixels = std::make_shared<std::vector<std::uint8_t>>(n * 4);
    image->width = w;
    image->height = h;
    auto* px = image->pixels->data();
    for(std::size_t p = 0; p < n; ++p)
      {
        const auto rgba = pdflib::renderer<pdflib::BLEND2D>::bitmap_sample_rgba(
          *samples.data, p * static_cast<std::size_t>(sc), sc, samples.fmt, samples.cmyk_conv, item.image_mask,
          item.rgb_filling_ops, alpha, p);
        std::copy(rgba.begin(), rgba.end(), px + 4 * p);
      }
    return image.release();
  }
}

DPDF_API dpdf_status dpdf_page_decoded_image(const dpdf_page_t* page, size_t index, dpdf_image_t** out,
                                             dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& pg = require(page, "page");
    require_out(out, "out");
    *out = nullptr;
    require_bitmaps(pg);
    if(not(pg.renderable or pg.keep_image_bytes))
      {
        fail(DPDF_ERR_MISSING_CONTENT, "the page was parsed without renderable = true or keep_image_bytes = true");
      }
    auto& images = pg.storage->get_page_images(); // size() and [] are not const
    if(index >= images.size())
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "image " + std::to_string(index) + " is out of range ("
             + std::to_string(images.size()) + " images)");
      }
    *out = decode_page_image(images[index]);
    return DPDF_OK;
  });
}

DPDF_API void dpdf_page_retain(dpdf_page_t* page) { retain(page); }
DPDF_API void dpdf_page_release(dpdf_page_t* page) { release(page); }

// ---- table -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_table_row_count(const dpdf_table_t* table, int64_t* rows)
{
  if(table == nullptr or rows == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *rows = table->rows;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_table_column(const dpdf_table_t* table, const char* field,
                                       dpdf_column_t* out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& t = require(table, "table");
    require(field, "field");
    require_out(out, "out");
    const std::string_view name(field);

    for(std::size_t f = 0; f < t.field_count; ++f)
      {
        const field_def& def = t.fields[f];
        if(name != def.name) { continue; }
        if(def.span == nullptr)
          {
            *out = {t.first ? def.at(t.first) : nullptr, t.rows, t.stride, def.dtype, 0};
            return DPDF_OK;
          }
        lazy_spans& column = t.spans[f];
        std::call_once(column.once, [&] {
          column.rows.reserve(static_cast<std::size_t>(t.rows));
          for(int64_t i = 0; i < t.rows; ++i) { column.rows.push_back(def.span(t.first + i * t.stride)); }
        });
        *out = {column.rows.empty() ? nullptr : column.rows.data(), t.rows,
                static_cast<int64_t>(sizeof(dpdf_span_t)), def.dtype, 0};
        return DPDF_OK;
      }

    if(t.kind == DPDF_TABLE_SHAPES or t.kind == box_table_kind)
      {
        static constexpr const char* bound_names[] = {"x0", "y0", "x1", "y1"};
        for(int b = 0; b < 4; ++b)
          {
            if(name != bound_names[b]) { continue; }
            // a box table's bounds are its rows, filled when it was made
            if(t.kind == DPDF_TABLE_SHAPES) { std::call_once(t.bounds_once, [&] {
              const auto n = static_cast<std::size_t>(t.rows);
              t.bounds.assign(4 * n, std::numeric_limits<double>::quiet_NaN()); // NaN: no points
              const auto& shapes = t.storage->get_page_shapes();
              for(std::size_t i = 0; i < n; ++i)
                {
                  const auto& xs = shapes[i].get_x();
                  const auto& ys = shapes[i].get_y();
                  if(xs.empty() or ys.empty()) { continue; }
                  const auto [x0, x1] = std::minmax_element(xs.begin(), xs.end());
                  const auto [y0, y1] = std::minmax_element(ys.begin(), ys.end());
                  t.bounds[i] = *x0;
                  t.bounds[n + i] = *y0;
                  t.bounds[2 * n + i] = *x1;
                  t.bounds[3 * n + i] = *y1;
                }
            }); }
            *out = {t.rows > 0 ? t.bounds.data() + b * t.rows : nullptr, t.rows,
                    static_cast<int64_t>(sizeof(double)), DPDF_DTYPE_F64, 0};
            return DPDF_OK;
          }
      }
    fail(DPDF_ERR_INVALID_ARGUMENT, "unknown field '" + std::string(name) + "' for this table");
  });
}

DPDF_API void dpdf_table_retain(dpdf_table_t* table) { retain(table); }
DPDF_API void dpdf_table_release(dpdf_table_t* table) { release(table); }

// ---- image -----------------------------------------------------------------

DPDF_API dpdf_status dpdf_image_info(const dpdf_image_t* image, int32_t* width, int32_t* height,
                                     int64_t* stride, int32_t* format)
{
  if(image == nullptr or width == nullptr or height == nullptr or stride == nullptr or format == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *width = image->width;
  *height = image->height;
  *stride = static_cast<int64_t>(image->width) * 4;
  *format = DPDF_PIXEL_RGBA8;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_image_pixels(const dpdf_image_t* image, const uint8_t** data,
                                       size_t* size)
{
  if(image == nullptr or data == nullptr or size == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *data = image->pixels->empty() ? nullptr : image->pixels->data();
  *size = image->pixels->size();
  return DPDF_OK;
}

DPDF_API void dpdf_image_retain(dpdf_image_t* image) { retain(image); }
DPDF_API void dpdf_image_release(dpdf_image_t* image) { release(image); }

// ---- encoded image -----------------------------------------------------------

DPDF_API dpdf_status dpdf_encoded_image_info(const dpdf_encoded_image_t* image, int32_t* format,
                                             int32_t* color_model, int32_t* width, int32_t* height,
                                             int32_t* bits_per_component, double* x0, double* y0,
                                             double* x1, double* y1)
{
  if(image == nullptr or format == nullptr or color_model == nullptr or width == nullptr or height == nullptr
     or bits_per_component == nullptr or x0 == nullptr or y0 == nullptr or x1 == nullptr or y1 == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *format = image->format;
  *color_model = image->color_model;
  *width = image->width;
  *height = image->height;
  *bits_per_component = image->bits_per_component;
  *x0 = image->box[0];
  *y0 = image->box[1];
  *x1 = image->box[2];
  *y1 = image->box[3];
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_encoded_image_bytes(const dpdf_encoded_image_t* image, const uint8_t** data,
                                              size_t* size)
{
  if(image == nullptr or data == nullptr or size == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *data = image->bytes.empty() ? nullptr : image->bytes.data();
  *size = image->bytes.size();
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_encoded_image_name(const dpdf_encoded_image_t* image, dpdf_span_t* name)
{
  if(image == nullptr or name == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *name = span_of(image->name);
  return DPDF_OK;
}

DPDF_API void dpdf_encoded_image_retain(dpdf_encoded_image_t* image) { retain(image); }
DPDF_API void dpdf_encoded_image_release(dpdf_encoded_image_t* image) { release(image); }

// ---- document info ---------------------------------------------------------

DPDF_API dpdf_status dpdf_document_info_language(const dpdf_document_info_t* info, bool* has_language,
                                                 dpdf_span_t* language)
{
  if(info == nullptr or has_language == nullptr or language == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *has_language = info->language.has_value();
  *language = info->language ? span_of(*info->language) : dpdf_span_t{nullptr, 0};
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_xmp(const dpdf_document_info_t* info, bool* has_xmp,
                                            const uint8_t** data, size_t* size)
{
  if(info == nullptr or has_xmp == nullptr or data == nullptr or size == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *has_xmp = info->xmp.has_value();
  *data = info->xmp and not info->xmp->empty() ? reinterpret_cast<const uint8_t*>(info->xmp->data()) : nullptr;
  *size = info->xmp ? info->xmp->size() : 0;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_xmp_text(const dpdf_document_info_t* info, bool* has_xmp, dpdf_span_t* text)
{
  if(info == nullptr or has_xmp == nullptr or text == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *has_xmp = info->xmp_text.has_value();
  *text = info->xmp_text ? span_of(*info->xmp_text) : dpdf_span_t{nullptr, 0};
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_marked(const dpdf_document_info_t* info, bool* marked)
{
  if(info == nullptr or marked == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *marked = info->marked;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_version(const dpdf_document_info_t* info, dpdf_span_t* pdf_version,
                                                int32_t* extension_level)
{
  if(info == nullptr or pdf_version == nullptr or extension_level == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  *pdf_version = span_of(info->pdf_version);
  *extension_level = info->extension_level;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_encryption(const dpdf_document_info_t* info, bool* encrypted,
                                                   int32_t* revision, int32_t* version, int32_t* permissions,
                                                   int32_t* stream_method, int32_t* string_method,
                                                   int32_t* file_method)
{
  if(info == nullptr or encrypted == nullptr or revision == nullptr or version == nullptr or permissions == nullptr or
     stream_method == nullptr or string_method == nullptr or file_method == nullptr)
    {
      return DPDF_ERR_INVALID_ARGUMENT;
    }
  *encrypted = info->encrypted;
  *revision = info->revision;
  *version = info->version;
  *permissions = info->permissions;
  *stream_method = info->stream_method;
  *string_method = info->string_method;
  *file_method = info->file_method;
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_document_info_page_label(const dpdf_document_info_t* info, int32_t page,
                                                   dpdf_span_t* label, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& di = require(info, "info");
    require_out(label, "label");
    if(page < 1 or static_cast<std::size_t>(page) > di.page_labels.size())
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "page " + std::to_string(page) + " is not in 1.." +
                                          std::to_string(di.page_labels.size()));
      }
    *label = span_of(di.page_labels[static_cast<std::size_t>(page) - 1]);
    return DPDF_OK;
  });
}

} // extern "C"
namespace
{
  // `text` is a member of the info, NULL with a NULL info; the span points into it.
  dpdf_status optional_text(const std::optional<std::string>* text, bool* has, dpdf_span_t* out)
  {
    if(text == nullptr or has == nullptr or out == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
    *has = text->has_value();
    *out = *text ? span_of(**text) : dpdf_span_t{nullptr, 0};
    return DPDF_OK;
  }
}
extern "C" {

DPDF_API dpdf_status dpdf_document_info_page_layout(const dpdf_document_info_t* info, bool* has_layout,
                                                    dpdf_span_t* layout)
{
  return optional_text(info ? &info->page_layout : nullptr, has_layout, layout);
}

DPDF_API dpdf_status dpdf_document_info_page_mode(const dpdf_document_info_t* info, bool* has_mode,
                                                  dpdf_span_t* mode)
{
  return optional_text(info ? &info->page_mode : nullptr, has_mode, mode);
}

DPDF_API dpdf_status dpdf_document_info_viewer_preferences(const dpdf_document_info_t* info,
                                                           bool* has_preferences, dpdf_span_t* json)
{
  return optional_text(info ? &info->viewer_preferences : nullptr, has_preferences, json);
}

DPDF_API dpdf_status dpdf_document_info_structure_tree(const dpdf_document_info_t* info, bool* has_structure,
                                                       dpdf_span_t* json)
{
  return optional_text(info ? &info->structure_tree : nullptr, has_structure, json);
}

DPDF_API dpdf_status dpdf_document_info_table(const dpdf_document_info_t* info, int32_t kind,
                                              dpdf_table_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& di = require(info, "info");
    require_out(out, "out");
    *out = nullptr;
    auto table = std::make_unique<dpdf_table>();
    switch(kind)
      {
      case DPDF_TABLE_OUTLINE: bind_container(*table, di.outline, outline_fields); break;
      case DPDF_TABLE_INFO: bind_container(*table, di.info, info_fields); break;
      case DPDF_TABLE_NAMED_DESTINATIONS:
        bind_container(*table, di.named_destinations, named_destination_fields);
        break;
      case DPDF_TABLE_OPEN_DESTINATION: bind_container(*table, di.open_destination, open_destination_fields); break;
      case DPDF_TABLE_ATTACHMENTS: bind_container(*table, di.attachments, attachment_fields); break;
      case DPDF_TABLE_SCRIPTS: bind_container(*table, di.scripts, script_fields); break;
      default: fail(DPDF_ERR_INVALID_ARGUMENT, "unknown document info table kind " + std::to_string(kind));
      }
    table->info = const_cast<dpdf_document_info*>(&di); // the refcount is the only thing written
    retain(table->info);
    table->kind = kind;
    *out = table.release();
    return DPDF_OK;
  });
}

DPDF_API void dpdf_document_info_retain(dpdf_document_info_t* info) { retain(info); }
DPDF_API void dpdf_document_info_release(dpdf_document_info_t* info) { release(info); }

// ---- editor (spec §11) ---------------------------------------------------------

} // extern "C"
namespace
{
  // The bounded JSON view of an object as caller-owned text (b10).
  char* json_text(const nlohmann::json& json)
  {
    const std::string text = json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    auto out = std::make_unique<char[]>(text.size() + 1); // zeroed: the last byte is the terminator
    std::copy(text.begin(), text.end(), out.get());
    return out.release();
  }

  // The engine's object view: `id` is an object number, 0 the trailer, -1 the catalog.
  dpdf_status object_text(const dpdf_editor_t* editor, int id, int32_t depth, char** json)
  {
    const auto& ed = require(editor, "editor");
    require_out(json, "json");
    *json = nullptr;
    *json = json_text(editor_call([&] { return ed.engine.object_json(id, depth); }, true));
    return DPDF_OK;
  }

  // A source handle sharing `bytes` (no copy).
  dpdf_source_t* source_of(std::shared_ptr<std::string> bytes, std::optional<std::string> password)
  {
    auto source = std::make_unique<dpdf_source>();
    source->bytes = std::move(bytes);
    source->password = std::move(password);
    // the bytes the document was opened or written with: one exact candidate
    return source.release();
  }

  void editor_flags(uint32_t flags, uint32_t known)
  {
    if(flags & ~known) { fail(DPDF_ERR_INVALID_ARGUMENT, "flags holds a bit that is no DPDF_EDITOR_* flag here"); }
  }
}
extern "C" {

DPDF_API dpdf_status dpdf_editor_open(const dpdf_source_t* source, uint32_t flags, dpdf_editor_t** out,
                                      dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& s = require(source, "source");
    require_out(out, "out");
    *out = nullptr;
    editor_flags(flags, DPDF_EDITOR_STRICT | DPDF_EDITOR_READ_ONLY | DPDF_EDITOR_PRESERVE_PAGE_LABELS);
    require_assets();
    auto editor = std::make_unique<dpdf_editor>((flags & DPDF_EDITOR_PRESERVE_PAGE_LABELS) != 0);
    // the editor shares the source's bytes, as a parser does
    if(not editor->engine.open_buffer(s.bytes, s.password, s.alternatives))
      {
        const auto reason = editor->engine.take_open_error();
        const auto category = reason.find("category");
        const auto message = reason.find("message");
        fail(category == reason.end() ? DPDF_ERR_UNKNOWN : status_of_load_category(category->second),
             message == reason.end() ? std::string("open failed") : message->second);
      }
    if(flags & DPDF_EDITOR_STRICT) { editor_call([&] { editor->engine.validate_strict(); }); } // F1: DAMAGED after repairs
    editor->read_only = (flags & DPDF_EDITOR_READ_ONLY) != 0;
    *out = editor.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_create_empty(uint32_t flags, dpdf_editor_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    editor_flags(flags, DPDF_EDITOR_PRESERVE_PAGE_LABELS);
    require_assets();
    auto editor = std::make_unique<dpdf_editor>((flags & DPDF_EDITOR_PRESERVE_PAGE_LABELS) != 0);
    editor_call([&] { editor->engine.create_empty(); });
    *out = editor.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_page_count(const dpdf_editor_t* editor, int32_t* count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(count, "count");
    *count = editor_call([&] { return ed.engine.page_count(); }, true);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_is_modified(const dpdf_editor_t* editor, bool* modified)
{
  if(editor == nullptr or modified == nullptr) { return DPDF_ERR_INVALID_ARGUMENT; }
  try
    {
      *modified = editor->engine.is_editing(); // B43: also true after a refused first edit
    }
  catch(...)
    {
      return DPDF_ERR_INTERNAL; // a failed lock; nothing throws across extern "C"
    }
  return DPDF_OK;
}

DPDF_API dpdf_status dpdf_editor_page(const dpdf_editor_t* editor, int32_t page_number,
                                      const dpdf_request_t* options_or_null, dpdf_page_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(out, "out");
    *out = nullptr;
    const dpdf_request defaults{};
    const dpdf_request& q = options_or_null != nullptr ? *options_or_null : defaults; // b4: options only
    if(q.eager) { fail(DPDF_ERR_INVALID_ARGUMENT, "an editor page is decoded now: render it instead of an eager render"); }
    auto config = decode_config_of(q);
    const int count = editor_call([&] { return ed.engine.page_count(); }, true);
    if(page_number < 1 or page_number > count)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "page " + std::to_string(page_number) + " is out of range ("
             + std::to_string(count) + " pages)");
      }
    auto page = std::make_unique<dpdf_page>();
    page->storage = editor_call([&] { return ed.engine.decode_finalized_page(page_number - 1, *config); }, true);
    page->renderable = q.renderable;
    page->keep_image_bytes = q.keep_image_bytes;
    page->config = std::move(config);
    *out = page.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_info(const dpdf_editor_t* editor, dpdf_document_info_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(out, "out");
    *out = nullptr;
    auto info = editor_call([&] {
      return ed.engine.read_current_document([&](QPDF& qpdf) {
        auto built = build_document_info(qpdf);
        // b7: an edited document reports the encryption it is written with, as the legacy document_info()
        if(ed.engine.is_editing()) { copy_encryption(ed.engine.document_info().get_encryption(), *built); }
        return built;
      });
    }, true);
    *out = info.release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_source(const dpdf_editor_t* editor, dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(out, "out");
    *out = nullptr;
    const auto source = editor_call([&] { return ed.engine.get_source(); }, true);
    *out = source_of(source.get_buffer(), source.get_password());
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_to_bytes(const dpdf_editor_t* editor, dpdf_source_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(out, "out");
    *out = nullptr;
    const auto written = editor_call([&] { return ed.engine.write_source(); });
    *out = source_of(written.get_buffer(), std::nullopt); // bytes only (L204 (5)): source() has the password
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_write_to_path(const dpdf_editor_t* editor, const char* utf8_path, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require(utf8_path, "utf8_path");
    const auto written = editor_call([&] { return ed.engine.write_source(); }); // to_bytes's bytes (L101)
    try
      {
        dpdf_write_path::write(utf8_path, written.get_buffer()->data(), written.get_buffer()->size());
      }
    catch(const dpdf_write_path::failed& exc)
      {
        fail(DPDF_ERR_WRITE, exc.what());
      }
    catch(const std::invalid_argument& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, exc.what());
      }
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_set_output_options(dpdf_editor_t* editor, bool compress_streams,
                                                    dpdf_object_streams object_streams, bool linearize,
                                                    dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = require(editor, "editor");
    if(ed.read_only) { fail(DPDF_ERR_INVALID_EDIT, "the editor is read-only"); }
    const auto streams = value_name(object_streams, object_streams_names, "object streams value");
    editor_call([&] { ed.engine.set_output_options(compress_streams, streams, linearize); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_get_object(const dpdf_editor_t* editor, int32_t object_id, int32_t depth,
                                            char** json, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    if(json != nullptr) { *json = nullptr; }
    // 0 and -1 are the engine's trailer and catalog: named calls here (plan §7.1)
    if(object_id < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "object numbers start at 1"); }
    return object_text(editor, object_id, depth, json);
  });
}

DPDF_API dpdf_status dpdf_editor_trailer(const dpdf_editor_t* editor, int32_t depth, char** json, dpdf_error_t** err)
{
  return guarded(err, [&]() { return object_text(editor, 0, depth, json); });
}

DPDF_API dpdf_status dpdf_editor_root_object(const dpdf_editor_t* editor, int32_t depth, char** json,
                                             dpdf_error_t** err)
{
  return guarded(err, [&]() { return object_text(editor, -1, depth, json); });
}

DPDF_API void dpdf_text_release(char* text)
{
  delete[] text;
}

} // extern "C"

// ---- editor: page edits (4e.2, spec §11) ----------------------------------------

namespace
{
  // The editor of an edit: a read_only editor refuses every edit (F7).
  dpdf_editor& editable(dpdf_editor_t* editor)
  {
    auto& ed = require(editor, "editor");
    if(ed.read_only) { fail(DPDF_ERR_INVALID_EDIT, "the editor is read-only"); }
    return ed;
  }

  // A 1-based page number of the current document as the engine's index, checked first as today's
  // Python PdfEditor does (an IndexError there); insertion: page_count + 1 appends.
  int page_index(const dpdf_editor& ed, int32_t page_no, const char* what = "page_no", bool insertion = false)
  {
    const int last = editor_call([&] { return ed.engine.page_count(); }, true) + (insertion ? 1 : 0);
    if(page_no < 1 or page_no > last)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " " + std::to_string(page_no)
             + " out of range; expected 1.." + std::to_string(last));
      }
    return page_no - 1;
  }

  // An insertion position: 0 is after the last page, which the engine resolves under its lock (its
  // negative `at`), so no page count read in a call of its own can go stale (L102 D9).
  int position(const dpdf_editor& ed, int32_t before_page_no)
  {
    return before_page_no == 0 ? -1 : page_index(ed, before_page_no, "before_page_no", true);
  }

  // An edit's source with the first of its passwords that opens it (the engine's rule for an open: the next
  // one only after a wrong password); the last one unchecked, so the edit reports its error.
  pdflib::pdf_source source_arg(const dpdf_source_t* source)
  {
    const auto& s = require(source, "source");
    auto password = s.password;
    for(const auto& next : s.alternatives)
      {
        pdflib::pdf_decoder<pdflib::DOCUMENT> decoder;
        auto tried = password;
        if(decoder.process_document_from_bytesio(s.bytes, tried, "source", false)
           or decoder.get_load_error_category() != pdflib::load_error::PASSWORD)
          {
            break;
          }
        password = next;
      }
    return pdflib::pdf_source(s.bytes, password);
  }

  // A page edit: the engine call on the page's index, any generation (page numbers are resolved now).
  template<typename F>
  dpdf_status page_edit(dpdf_editor_t* editor, int32_t page_no, dpdf_error_t** err, F&& edit)
  {
    return guarded(err, [&]() {
      auto& ed = editable(editor);
      const int page = page_index(ed, page_no);
      editor_call([&] { edit(ed.engine, page); });
      return DPDF_OK;
    });
  }

  constexpr std::int64_t any_generation = docling::docling_editor::ANY_GENERATION;

  // An edit that reads pages of `source`. The engine names a page of it outside the document by its
  // 0-based index: on that error path only, the source's page count names the 1-based one (U8).
  template<typename F>
  void other_pages_edit(const dpdf_source_t* source, const std::vector<int32_t>& page_nos, const char* what, F&& edit)
  {
    try
      {
        editor_call(edit);
      }
    catch(const dpdf_failure& failure)
      {
        std::int32_t count = 0;
        dpdf_error_t* ignored = nullptr;
        if(failure.status == DPDF_ERR_INVALID_EDIT and dpdf_page_count(source, &count, &ignored) == DPDF_OK)
          {
            for(const std::int32_t page_no : page_nos)
              {
                if(page_no > count)
                  {
                    fail(DPDF_ERR_INVALID_EDIT, std::string(what) + " " + std::to_string(page_no)
                         + " out of range; the source has " + std::to_string(count) + " pages");
                  }
              }
          }
        dpdf_error_release(ignored);
        throw;
      }
  }

  // A page view as an edit's source page (Python's page._owner._native and other_generation): the bytes its
  // editor holds now, STALE_HANDLE once that editor's page list changed, and the page's index in them.
  std::pair<pdflib::pdf_source, int> view_source(const dpdf_page_view_t* view, const char* what)
  {
    const auto& v = require(view, what);
    return {editor_call([&] { return v.editor->engine.get_source(v.generation); }, true), v.index};
  }

  // Hands built views to the caller. The array is allocated first, so nothing can throw once a view is released.
  void hand_over_views(std::vector<std::unique_ptr<dpdf_page_view>>& list, dpdf_page_view_t*** views,
                       size_t* count)
  {
    auto out = std::make_unique<dpdf_page_view_t*[]>(list.size());
    for(size_t i = 0; i < list.size(); ++i) { out[i] = list[i].release(); }
    *count = list.size();
    *views = out.release();
  }

  // The view of an edit's new page, from the index and generation the engine returned under its lock.
  void new_view(dpdf_editor_t* editor, docling::docling_editor::page_handle handle, dpdf_page_view_t** out)
  {
    *out = std::make_unique<dpdf_page_view>(editor, handle.first, handle.second).release();
  }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_remove_page(dpdf_editor_t* editor, int32_t page_no, bool clean,
                                             bool detach_references, dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.remove_page(page, any_generation, clean, detach_references);
  });
}

DPDF_API dpdf_status dpdf_editor_move_page(dpdf_editor_t* editor, int32_t page_no, int32_t to_page_no,
                                           dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const int from = page_index(ed, page_no), to = page_index(ed, to_page_no, "to_page_no");
    editor_call([&] { ed.engine.move_page(from, to, any_generation); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_rotate_page(dpdf_editor_t* editor, int32_t page_no, int32_t angle,
                                             dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.rotate_page(page, any_generation, angle, true);
  });
}

DPDF_API dpdf_status dpdf_editor_set_page_rotation(dpdf_editor_t* editor, int32_t page_no, int32_t angle,
                                                   dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.rotate_page(page, any_generation, angle, false);
  });
}

DPDF_API dpdf_status dpdf_editor_set_page_box(dpdf_editor_t* editor, int32_t page_no, dpdf_box box,
                                              double left, double bottom, double right, double top,
                                              dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.set_page_box(page, any_generation, value_name(box, box_names, "page box"), {left, bottom, right, top});
  });
}

DPDF_API dpdf_status dpdf_editor_scale_page(dpdf_editor_t* editor, int32_t page_no, double sx, double sy,
                                            dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.scale_page(page, any_generation, sx, sy);
  });
}

DPDF_API dpdf_status dpdf_editor_scale_page_to(dpdf_editor_t* editor, int32_t page_no, double width,
                                               double height, dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    // Python's scale_page_to: the factors from the media box as it is now (a second lock, as there)
    const auto box = engine.page_info(page, any_generation).get_media_box();
    const double box_width = box[2] - box[0], box_height = box[3] - box[1];
    if(not (box_width > 0 and box_height > 0))
      {
        throw pdflib::pdf_edit_error(pdflib::edit_error::INVALID_EDIT, "the page has an empty media box");
      }
    engine.scale_page(page, any_generation, width / box_width, height / box_height);
  });
}

DPDF_API dpdf_status dpdf_editor_transform_page(dpdf_editor_t* editor, int32_t page_no, const double ctm[6],
                                                dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    require(ctm, "ctm");
    engine.transform_page(page, any_generation, {ctm[0], ctm[1], ctm[2], ctm[3], ctm[4], ctm[5]});
  });
}

DPDF_API dpdf_status dpdf_editor_transfer_page_rotation_to_content(dpdf_editor_t* editor, int32_t page_no,
                                                                   dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.flatten_page_rotation(page, any_generation);
  });
}

DPDF_API dpdf_status dpdf_editor_duplicate_page(dpdf_editor_t* editor, int32_t page_no, int32_t before_page_no,
                                                dpdf_page_view_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    auto& ed = editable(editor);
    const int page = page_index(ed, page_no), at = position(ed, before_page_no);
    new_view(editor, editor_call([&] { return ed.engine.duplicate_page(page, any_generation, at); }), out);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_insert_blank_page(dpdf_editor_t* editor, int32_t before_page_no, double width,
                                                   double height, dpdf_page_view_t** out, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(out, "out");
    *out = nullptr;
    auto& ed = editable(editor);
    const int at = page_index(ed, before_page_no, "before_page_no", true);
    new_view(editor, editor_call([&] { return ed.engine.insert_blank_page(at, width, height); }), out);
    return DPDF_OK;
  });
}

} // extern "C"
namespace
{
  // Python's _insert_page: a copy of the view's page at `at` (negative: after the last, under the lock).
  dpdf_status copy_page(dpdf_editor_t* editor, const dpdf_page_view_t* page, const int32_t* before_page_no,
                        dpdf_page_view_t** out, dpdf_error_t** err)
  {
    return guarded(err, [&]() {
      require_out(out, "out");
      *out = nullptr;
      auto& ed = editable(editor);
      require(page, "page");
      const int at = before_page_no == nullptr ? -1 : page_index(ed, *before_page_no, "before_page_no", true);
      const auto [source, index] = view_source(page, "page");
      new_view(editor, editor_call([&] {
        return ed.engine.append_pages(source, std::vector<int>{index}, at, false, std::nullopt);
      }), out);
      return DPDF_OK;
    });
  }
}
extern "C" {

DPDF_API dpdf_status dpdf_editor_insert_page(dpdf_editor_t* editor, const dpdf_page_view_t* page,
                                             int32_t before_page_no, dpdf_page_view_t** out, dpdf_error_t** err)
{
  return copy_page(editor, page, &before_page_no, out, err);
}

DPDF_API dpdf_status dpdf_editor_add_page(dpdf_editor_t* editor, const dpdf_page_view_t* page,
                                          dpdf_page_view_t** out, dpdf_error_t** err)
{
  return copy_page(editor, page, nullptr, out, err);
}

DPDF_API dpdf_status dpdf_editor_draw_text(dpdf_editor_t* editor, int32_t page_no, const char* text, double x,
                                           double y, double size, dpdf_standard_font font, double r, double g,
                                           double b, dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    require(text, "text");
    engine.draw_text(page, any_generation, text, x, y, size, value_name(font, font_names, "standard font"), {r, g, b});
  });
}

DPDF_API dpdf_status dpdf_editor_append(dpdf_editor_t* editor, const dpdf_source_t* source,
                                        const int32_t* page_nos_or_null, size_t count, int32_t before_page_no,
                                        bool import_outline, const char* outline_item_or_null, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const auto other = source_arg(source);
    std::optional<std::vector<int>> pages;
    std::vector<int32_t> page_nos;
    if(page_nos_or_null != nullptr)
      {
        page_nos.assign(page_nos_or_null, page_nos_or_null + count);
        pages.emplace();
        for(const int32_t page_no : page_nos)
          {
            // as Python's append (a ValueError there); the upper end is the engine's (INVALID_EDIT)
            if(page_no < 1) { fail(DPDF_ERR_INVALID_ARGUMENT, "page_nos start at 1"); }
            pages->push_back(page_no - 1);
          }
      }
    const int at = position(ed, before_page_no);
    std::optional<std::string> outline_item;
    if(outline_item_or_null != nullptr) { outline_item = outline_item_or_null; }
    other_pages_edit(source, page_nos, "page_nos", [&] { ed.engine.append_pages(other, pages, at, import_outline, outline_item); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_overlay_page(dpdf_editor_t* editor, int32_t page_no,
                                              const dpdf_page_view_t* source_page, uint32_t flags,
                                              const double* ctm_or_null, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    require(source_page, "source_page");
    constexpr uint32_t known = DPDF_OVERLAY_UNDER | DPDF_OVERLAY_FIT | DPDF_OVERLAY_CROP | DPDF_OVERLAY_EXPAND;
    if(flags & ~known) { fail(DPDF_ERR_INVALID_ARGUMENT, "flags holds a bit that is no DPDF_OVERLAY_* flag"); }
    const bool under = (flags & DPDF_OVERLAY_UNDER) != 0, fit = (flags & DPDF_OVERLAY_FIT) != 0;
    const bool crop = (flags & DPDF_OVERLAY_CROP) != 0, expand = (flags & DPDF_OVERLAY_EXPAND) != 0;
    // as Python's overlay_page: a ValueError there
    if(fit and ctm_or_null != nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, "choose either fit or ctm for overlay placement"); }
    const int page = page_index(ed, page_no);
    std::array<double, 6> matrix{1, 0, 0, 1, 0, 0};
    if(ctm_or_null != nullptr) { std::copy(ctm_or_null, ctm_or_null + 6, matrix.begin()); }
    const auto [other, other_page] = view_source(source_page, "source_page");
    editor_call([&] { ed.engine.overlay_page(page, any_generation, other, other_page, under, fit, matrix, crop, expand); });
    return DPDF_OK;
  });
}

DPDF_API void dpdf_editor_retain(dpdf_editor_t* editor) { retain(editor); }
DPDF_API void dpdf_editor_release(dpdf_editor_t* editor) { release(editor); }

} // extern "C"

// ---- editor: document edits, forms, annotations, attachments, scripts, reads, page views (4e.2b) ----

dpdf_page_view::~dpdf_page_view() { release(editor); }

namespace
{
  // A non-NULL text argument.
  std::string text_arg(const char* text, const char* what)
  {
    if(text == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
    return text;
  }

  std::optional<std::string> optional_text(const char* text_or_null)
  {
    return text_or_null == nullptr ? std::nullopt : std::optional<std::string>(text_or_null);
  }

  // An edit of the whole document (no page argument).
  template<typename F>
  dpdf_status document_edit(dpdf_editor_t* editor, dpdf_error_t** err, F&& edit)
  {
    return guarded(err, [&]() {
      auto& ed = editable(editor);
      editor_call([&] { edit(ed.engine); });
      return DPDF_OK;
    });
  }

  // name -> value pairs of two parallel arrays; count 0 needs neither.
  void require_pairs(const char* const* names, const void* values, size_t count, const char* what)
  {
    if(count > 0 and (names == nullptr or values == nullptr))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL");
      }
  }

  // The engine's JSON with each "page" (0-based) one higher (U8, L99 Q26).
  void one_based_pages(nlohmann::json& items, const char* key)
  {
    for(auto& item : items)
      {
        if(not item.contains(key)) { continue; }
        auto& pages = item[key];
        if(pages.is_array())
          {
            for(auto& page : pages) { page = page.get<int>() + 1; }
          }
        else if(pages.is_number_integer()) { pages = pages.get<int>() + 1; }
      }
  }

  const dpdf_page_view& view_of(const dpdf_page_view_t* view) { return require(view, "view"); }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_add_metadata(dpdf_editor_t* editor, const char* const* keys,
                                              const char* const* values, size_t count, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    require_pairs(keys, values, count, "keys or values");
    std::map<std::string, std::optional<std::string>> infos;
    for(size_t i = 0; i < count; ++i) { infos[text_arg(keys[i], "key")] = optional_text(values[i]); }
    engine.set_info(infos);
  });
}

DPDF_API dpdf_status dpdf_editor_set_xmp_metadata(dpdf_editor_t* editor, const uint8_t* packet_or_null,
                                                  size_t size, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    std::optional<std::string> packet;
    if(packet_or_null != nullptr) { packet.emplace(reinterpret_cast<const char*>(packet_or_null), size); }
    engine.set_xmp(packet);
  });
}

DPDF_API dpdf_status dpdf_editor_set_xmp_metadata_text(dpdf_editor_t* editor, const char* text, size_t size,
                                                       dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    require_out(text, "text");
    std::string packet;
    try
      {
        packet = dpdf_xmp::encode(std::string_view(text, size));
      }
    catch(const dpdf_xmp::refused& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, exc.what());
      }
    editor_call([&] { ed.engine.set_xmp(packet); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_set_page_layout(dpdf_editor_t* editor, dpdf_page_layout layout, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    engine.set_page_layout(value_name(layout, layout_names, "page layout"));
  });
}

DPDF_API dpdf_status dpdf_editor_set_page_mode(dpdf_editor_t* editor, dpdf_page_mode mode, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    engine.set_page_mode(value_name(mode, mode_names, "page mode"));
  });
}

DPDF_API dpdf_status dpdf_editor_set_open_destination(dpdf_editor_t* editor, int32_t page_no, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const int page = page_no == 0 ? -1 : page_index(ed, page_no);
    editor_call([&] { ed.engine.set_open_destination(page); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_set_page_label(dpdf_editor_t* editor, int32_t first_page_no, int32_t last_page_no,
                                                dpdf_label_style style, const char* prefix_or_null,
                                                int32_t start, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const int from = page_index(ed, first_page_no, "first_page_no"), to = page_index(ed, last_page_no, "last_page_no");
    const auto style_name = value_name(style, label_style_names, "page label style");
    editor_call([&] {
      ed.engine.set_page_label(from, to, style_name, prefix_or_null ? prefix_or_null : "", start);
    });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_add_named_destination(dpdf_editor_t* editor, const char* title, int32_t page_no,
                                                       dpdf_error_t** err)
{
  return page_edit(editor, page_no, err, [&](auto& engine, int page) {
    engine.add_named_destination(text_arg(title, "title"), page);
  });
}

DPDF_API dpdf_status dpdf_editor_remove_outline_item(dpdf_editor_t* editor, int32_t item_id, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.remove_outline_item(item_id); });
}

DPDF_API dpdf_status dpdf_editor_move_outline_item(dpdf_editor_t* editor, int32_t item_id, int32_t parent,
                                                   int32_t index, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.move_outline_item(item_id, parent, index); });
}

DPDF_API dpdf_status dpdf_editor_clear_outline(dpdf_editor_t* editor, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.clear_outline(); });
}

DPDF_API dpdf_status dpdf_editor_update_form_field_values(dpdf_editor_t* editor, const char* const* names,
                                                          const char* const* values, size_t count, bool flatten,
                                                          int32_t* updated, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    require_out(updated, "updated");
    require_pairs(names, values, count, "names or values");
    std::map<std::string, std::string> fields;
    for(size_t i = 0; i < count; ++i) { fields[text_arg(names[i], "name")] = text_arg(values[i], "value"); }
    *updated = engine.set_form_values(fields, flatten);
  });
}

DPDF_API dpdf_status dpdf_editor_set_need_appearances_writer(dpdf_editor_t* editor, bool state, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.set_need_appearances(state); });
}

DPDF_API dpdf_status dpdf_editor_flatten_annotations(dpdf_editor_t* editor, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.flatten_annotations(); });
}

DPDF_API dpdf_status dpdf_editor_remove_form_field(dpdf_editor_t* editor, const char* name, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) { engine.remove_form_field(text_arg(name, "name")); });
}

DPDF_API dpdf_status dpdf_editor_add_link(dpdf_editor_t* editor, int32_t page_no, const double rect[4],
                                          int32_t target_page_no, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    require(rect, "rect");
    const int page = page_index(ed, page_no), target = page_index(ed, target_page_no, "target_page_no");
    editor_call([&] { ed.engine.add_page_link(page, any_generation, {rect[0], rect[1], rect[2], rect[3]}, target); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_remove_annotations(dpdf_editor_t* editor, const char* const* subtypes_or_null,
                                                    size_t count, int32_t* removed, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    require_out(removed, "removed");
    std::set<std::string> subtypes;
    for(size_t i = 0; subtypes_or_null != nullptr and i < count; ++i)
      {
        const std::string subtype = text_arg(subtypes_or_null[i], "subtype");
        subtypes.insert(subtype.starts_with("/") ? subtype : "/" + subtype); // as Python's
      }
    // page by page, each under the lock, as Python's remove_annotations
    std::int32_t total = 0;
    for(int page = 0; page < editor_call([&] { return ed.engine.page_count(); }, true); ++page)
      {
        total += editor_call([&] { return ed.engine.remove_annotations(page, any_generation, subtypes); });
      }
    *removed = total;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_add_attachment(dpdf_editor_t* editor, const char* filename, const uint8_t* data,
                                                size_t size, const char* description_or_null,
                                                const char* mime_type_or_null, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    if(data == nullptr and size > 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "data is NULL"); }
    engine.add_attachment(text_arg(filename, "filename"),
                          size == 0 ? std::string() : std::string(reinterpret_cast<const char*>(data), size),
                          description_or_null ? description_or_null : "", mime_type_or_null ? mime_type_or_null : "");
  });
}

DPDF_API dpdf_status dpdf_editor_remove_attachment(dpdf_editor_t* editor, const char* name, bool* removed,
                                                   dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    require_out(removed, "removed");
    *removed = engine.remove_attachment(text_arg(name, "name"));
  });
}

DPDF_API dpdf_status dpdf_editor_get_attachment(const dpdf_editor_t* editor, const char* name, uint8_t** data,
                                                size_t* size, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(data, "data");
    require_out(size, "size");
    *data = nullptr;
    *size = 0;
    const std::string bytes = editor_call([&] { return ed.engine.attachment_data(text_arg(name, "name")); }, true);
    auto out = std::make_unique<std::uint8_t[]>(bytes.size() + 1); // + 1: a valid pointer for an empty file
    std::copy(bytes.begin(), bytes.end(), out.get());
    *data = out.release();
    *size = bytes.size();
    return DPDF_OK;
  });
}

DPDF_API void dpdf_bytes_release(uint8_t* data) { delete[] data; }

} // extern "C"

namespace
{
  // An encryption password of a DPDF_PASSWORD_* kind as written (_pdf_password.output_password).
  std::string output_password(int32_t kind, const uint8_t* data, size_t size, bool aes256, const char* what)
  {
    if(kind != DPDF_PASSWORD_TEXT and kind != DPDF_PASSWORD_BYTES)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + ": the kind is DPDF_PASSWORD_TEXT or DPDF_PASSWORD_BYTES");
      }
    require_out(data, what);
    try
      {
        return dpdf_password::output_password(std::string_view(reinterpret_cast<const char*>(data), size),
                                              kind == DPDF_PASSWORD_TEXT, aes256);
      }
    catch(const dpdf_password::refused& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + ": " + exc.what());
      }
  }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_encrypt(dpdf_editor_t* editor, int32_t user_kind, const uint8_t* user_password,
                                         size_t user_size, int32_t owner_kind, const uint8_t* owner_password_or_null,
                                         size_t owner_size, int32_t algorithm, uint32_t permissions,
                                         dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    static const char* const names[] = {"RC4-40", "RC4-128", "AES-128", "AES-256-R5", "AES-256"}; // the engine's
    if(algorithm < DPDF_ENCRYPT_RC4_40 or algorithm > DPDF_ENCRYPT_AES_256)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "algorithm is a DPDF_ENCRYPT_* value");
      }
    if((permissions & ~DPDF_PERMIT_ALL) != 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "permissions are DPDF_PERMIT_* bits"); }
    const bool print = (permissions & DPDF_PERMIT_PRINT) != 0;
    const bool high_quality = (permissions & DPDF_PERMIT_PRINT_HIGH_QUALITY) != 0;
    if(high_quality and not print)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "DPDF_PERMIT_PRINT_HIGH_QUALITY needs DPDF_PERMIT_PRINT");
      }
    const bool aes256 = algorithm >= DPDF_ENCRYPT_AES_256_R5;
    const std::string user = output_password(user_kind, user_password, user_size, aes256, "user_password");
    std::optional<std::string> owner;
    if(owner_password_or_null != nullptr)
      {
        owner = output_password(owner_kind, owner_password_or_null, owner_size, aes256, "owner_password");
      }
    pdflib::pdf_permissions allowed; // as Python's allow_print True / "low" / False: print level 0 / 1 / 2
    allowed.set_print(print ? (high_quality ? 0 : 1) : 2);
    allowed.set_modify((permissions & DPDF_PERMIT_MODIFY) != 0);
    allowed.set_extract((permissions & DPDF_PERMIT_EXTRACT) != 0);
    allowed.set_annotate((permissions & DPDF_PERMIT_ANNOTATE) != 0);
    allowed.set_fill_forms((permissions & DPDF_PERMIT_FILL_FORMS) != 0);
    allowed.set_accessibility((permissions & DPDF_PERMIT_ACCESSIBILITY) != 0);
    allowed.set_assemble((permissions & DPDF_PERMIT_ASSEMBLE) != 0);
    editor_call([&] { ed.engine.set_encryption(user, owner, allowed, names[algorithm - 1]); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_remove_encryption(dpdf_editor_t* editor, dpdf_error_t** err)
{
  return document_edit(editor, err, [](auto& engine) { engine.clear_encryption(); });
}

DPDF_API dpdf_status dpdf_editor_add_js(dpdf_editor_t* editor, const char* javascript, const char* name_or_null,
                                        dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    engine.add_javascript(optional_text(name_or_null), text_arg(javascript, "javascript"));
  });
}

DPDF_API dpdf_status dpdf_editor_remove_javascript(dpdf_editor_t* editor, int32_t* removed, dpdf_error_t** err)
{
  return document_edit(editor, err, [&](auto& engine) {
    require_out(removed, "removed");
    *removed = engine.remove_javascript();
  });
}

DPDF_API dpdf_status dpdf_editor_get_fields(const dpdf_editor_t* editor, char** json, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(json, "json");
    *json = nullptr;
    auto fields = editor_call([&] { return ed.engine.form(); }, true).at("fields");
    one_based_pages(fields, "pages");
    nlohmann::json by_name = nlohmann::json::object(); // Python's get_fields: by fully qualified name
    for(auto& field : fields)
    {
      const auto name = field.at("name").get<std::string>(); // before the move: C++17 evaluates the right side first
      by_name[name] = std::move(field);
    }
    *json = json_text(by_name);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_has_form(const dpdf_editor_t* editor, bool* has_form, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(has_form, "has_form");
    *has_form = editor_call([&] { return ed.engine.form_flags(); }, true).first;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_has_xfa(const dpdf_editor_t* editor, bool* has_xfa, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(has_xfa, "has_xfa");
    *has_xfa = editor_call([&] { return ed.engine.form_flags(); }, true).second;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_has_form_on_page(const dpdf_editor_t* editor, int32_t page_no, bool* has_form,
                                                  dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(has_form, "has_form");
    const int page = page_index(ed, page_no);
    *has_form = editor_call([&] { return ed.engine.has_form_on_page(page); }, true);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_get_page(const dpdf_editor_t* editor, int32_t page_no, dpdf_page_view_t** out,
                                          dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require_out(out, "out");
    *out = nullptr;
    // the count and the generation under one lock, as Python's PdfPages
    const auto [count, generation] = editor_call([&] { return ed.engine.page_list_state(); }, true);
    if(page_no < 1 or page_no > count)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "page_no " + std::to_string(page_no) + " out of range; expected 1.."
             + std::to_string(count));
      }
    *out = std::make_unique<dpdf_page_view>(const_cast<dpdf_editor_t*>(editor), page_no - 1, generation).release();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_get_pages_showing_field(const dpdf_editor_t* editor, const char* name,
                                                         dpdf_page_view_t*** views, size_t* count,
                                                         dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& ed = require(editor, "editor");
    require(name, "name");
    require_out(views, "views");
    require_out(count, "count");
    *views = nullptr;
    *count = 0;
    // the pages and the generation under one lock, as Python's _get_pages_showing_field
    const auto [pages, generation] = editor_call([&] { return ed.engine.field_pages(name); }, true);
    if(not pages) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string("the form has no field named '") + name + "'"); }
    std::vector<std::unique_ptr<dpdf_page_view>> list;
    list.reserve(pages->size());
    for(int index : *pages)
      {
        list.push_back(std::make_unique<dpdf_page_view>(const_cast<dpdf_editor_t*>(editor), index, generation));
      }
    hand_over_views(list, views, count);
    return DPDF_OK;
  });
}

DPDF_API void dpdf_page_views_release(dpdf_page_view_t** views, size_t count)
{
  if(views == nullptr) { return; }
  for(size_t i = 0; i < count; ++i) { release(views[i]); }
  delete[] views;
}

DPDF_API dpdf_status dpdf_editor_get_page_no(const dpdf_editor_t* editor, const dpdf_page_view_t* view,
                                             int32_t* page_no, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require(editor, "editor");
    const auto& v = view_of(view);
    require_out(page_no, "page_no");
    if(v.editor != editor) { fail(DPDF_ERR_INVALID_ARGUMENT, "the page belongs to another document"); }
    editor_call([&] { v.editor->engine.validate_page_handle(v.index, v.generation); }, true);
    *page_no = v.index + 1;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_page_no(const dpdf_page_view_t* view, int32_t* page_no, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(page_no, "page_no");
    editor_call([&] { v.editor->engine.validate_page_handle(v.index, v.generation); }, true);
    *page_no = v.index + 1;
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_box(const dpdf_page_view_t* view, int32_t box, double bounds[4], dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(bounds, "bounds");
    using info_type = pdflib::pdf_page_info;
    static const std::map<int32_t, const info_type::box_type& (info_type::*)() const> boxes = {
      {DPDF_BOX_MEDIA, &info_type::get_media_box}, {DPDF_BOX_CROP, &info_type::get_crop_box},
      {DPDF_BOX_BLEED, &info_type::get_bleed_box}, {DPDF_BOX_TRIM, &info_type::get_trim_box},
      {DPDF_BOX_ART, &info_type::get_art_box}};
    const auto getter = boxes.find(box);
    if(getter == boxes.end()) { fail(DPDF_ERR_INVALID_ARGUMENT, "unknown box " + std::to_string(box)); }
    const auto info = editor_call([&] { return v.editor->engine.page_info(v.index, v.generation); }, true);
    const auto& b = (info.*(getter->second))();
    std::copy(b.begin(), b.end(), bounds);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_rotation(const dpdf_page_view_t* view, int32_t* rotation, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(rotation, "rotation");
    *rotation = editor_call([&] { return v.editor->engine.page_info(v.index, v.generation); }, true).get_rotation();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_user_unit(const dpdf_page_view_t* view, double* user_unit, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(user_unit, "user_unit");
    *user_unit = editor_call([&] { return v.editor->engine.page_info(v.index, v.generation); }, true).get_user_unit();
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_annotations(const dpdf_page_view_t* view, char** json, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(json, "json");
    *json = nullptr;
    auto items = editor_call([&] { return v.editor->engine.page_annotations(v.index, v.generation); }, true);
    one_based_pages(items, "page"); // an integer destination page is the 0-based index (L114)
    *json = json_text(items);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_page_view_annotation_table(const dpdf_page_view_t* view, dpdf_table_t** out,
                                                     dpdf_error_t** err)
{
  return guarded(err, [&]() {
    const auto& v = view_of(view);
    require_out(out, "out");
    *out = nullptr;
    auto table = std::make_unique<dpdf_table>();
    table->kind = DPDF_TABLE_ANNOTATIONS;
    table->annotations =
      editor_call([&] { return v.editor->engine.page_annotation_rows(v.index, v.generation); }, true);
    bind_container(*table, table->annotations, view_annotation_fields);
    *out = table.release();
    return DPDF_OK;
  });
}

DPDF_API void dpdf_page_view_retain(dpdf_page_view_t* view) { retain(view); }
DPDF_API void dpdf_page_view_release(dpdf_page_view_t* view) { release(view); }

} // extern "C"

// ---- editor: JSON dictionaries (4f.2 (a); L111, b9, b10) --------------------------------------------------------

namespace
{
  // A JSON dictionary as PDF syntax (the port of Python's _pdf_syntax); what it refuses is INVALID_ARGUMENT.
  std::string pdf_dictionary(const char* json, const char* what)
  {
    try
      {
        return dpdf_syntax::dictionary(text_arg(json, what));
      }
    catch(const dpdf_syntax::refused& exc)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + ": " + exc.what());
      }
  }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_set_viewer_preferences(dpdf_editor_t* editor, const char* json_or_null,
                                                        dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const std::string dictionary = json_or_null == nullptr ? std::string() : pdf_dictionary(json_or_null, "preferences");
    editor_call([&] { ed.engine.set_viewer_preferences(dictionary); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_add_annotation(dpdf_editor_t* editor, int32_t page_no, const char* json,
                                                char** created_or_null, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    if(created_or_null != nullptr) { *created_or_null = nullptr; }
    auto& ed = editable(editor);
    require(json, "annotation");
    const int page = page_index(ed, page_no); // as Python: the page first, then the dictionary
    const std::string dictionary = pdf_dictionary(json, "annotation");
    auto created = editor_call([&] {
      return ed.engine.add_annotation(page, any_generation, dictionary, created_or_null != nullptr);
    });
    if(created_or_null != nullptr)
      {
        nlohmann::json items = nlohmann::json::array({std::move(created)});
        one_based_pages(items, "page");
        *created_or_null = json_text(items[0]);
      }
    return DPDF_OK;
  });
}

} // extern "C"

// ---- editor: typed outline items and form fields (4f.2 (b); L111) ----

namespace
{
  void known_fields(uint32_t fields, uint32_t all, const char* what)
  {
    if((fields & ~all) != 0) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string("unknown ") + what + " bits"); }
  }

  // Q85: the caller sets struct_size to sizeof(T); a smaller size is refused, a larger one (members a later header
  // appends) is read up to the members this library knows.
  template<typename T>
  const T& sized(const T* input, const char* what)
  {
    const T& value = require(input, what);
    if(value.struct_size < sizeof(T))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + "->struct_size is " + std::to_string(value.struct_size) +
                                            ", less than sizeof (" + std::to_string(sizeof(T)) + ")");
      }
    return value;
  }

  nlohmann::json number_or_null(const double* value)
  {
    return value == nullptr ? nlohmann::json(nullptr) : nlohmann::json(*value);
  }

  // _color: three numbers in 0..1, or None
  nlohmann::json outline_color(const double* color)
  {
    if(color == nullptr) { return nullptr; }
    if(not std::all_of(color, color + 3, [](double c) { return 0 <= c and c <= 1; }))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "a color is three numbers between 0 and 1");
      }
    return {color[0], color[1], color[2]};
  }

  // _outline_target: a page or a URL becomes the target; one given as None removes it. `given` holds the
  // DPDF_OUTLINE_* members passed (Python's arguments that are not _UNSET).
  nlohmann::json outline_target(uint32_t given, const dpdf_outline_item_t& item, int page)
  {
    const bool has_page = (given & DPDF_OUTLINE_PAGE) and item.page_no != 0;
    const bool has_url = (given & DPDF_OUTLINE_URL) and item.url_or_null != nullptr;
    const bool positioned = ((given & DPDF_OUTLINE_LEFT) and item.left_or_null)
                            or ((given & DPDF_OUTLINE_TOP) and item.top_or_null)
                            or ((given & DPDF_OUTLINE_ZOOM) and item.zoom_or_null);
    if(has_url and has_page) { fail(DPDF_ERR_INVALID_ARGUMENT, "a bookmark opens a page or a URL, not both"); }
    if(positioned and not has_page) { fail(DPDF_ERR_INVALID_ARGUMENT, "left, top and zoom need a page_number"); }
    nlohmann::json target = nlohmann::json::object();
    if(has_url) { target["url"] = item.url_or_null; }
    else if(has_page)
      {
        target["page"] = page;
        if(positioned)
          {
            target["left"] = number_or_null(given & DPDF_OUTLINE_LEFT ? item.left_or_null : nullptr);
            target["top"] = number_or_null(given & DPDF_OUTLINE_TOP ? item.top_or_null : nullptr);
            target["zoom"] = number_or_null(given & DPDF_OUTLINE_ZOOM ? item.zoom_or_null : nullptr);
          }
      }
    else if(given & (DPDF_OUTLINE_PAGE | DPDF_OUTLINE_URL)) { target["page"] = nullptr; }
    return target;
  }

  constexpr uint32_t all_outline_fields = 0x3FFu;
  constexpr uint32_t all_field_changes = 0x3Fu;

  nlohmann::json field_rect(const double* rect)
  {
    require(rect, "rect");
    return {rect[0], rect[1], rect[2], rect[3]};
  }

  nlohmann::json text_list(const char* const* texts, size_t count, const char* what)
  {
    if(count > 0 and texts == nullptr) { fail(DPDF_ERR_INVALID_ARGUMENT, std::string(what) + " is NULL"); }
    nlohmann::json list = nlohmann::json::array();
    for(size_t i = 0; i < count; ++i) { list.push_back(text_arg(texts[i], what)); }
    return list;
  }

  // _add_field: the common entries, then the engine on the page. Nothing is allocated before guarded():
  // its callers are extern "C" (MSVC /EHsc assumes they never throw).
  template<typename F>
  dpdf_status add_field(dpdf_editor_t* editor, int32_t page_no, const char* name, const char* kind, bool read_only,
                        bool required, const char* tooltip_or_null, dpdf_error_t** err, F&& complete)
  {
    return guarded(err, [&]() {
      nlohmann::json spec = {{"kind", kind}};
      auto& ed = editable(editor);
      const int page = page_index(ed, page_no);
      spec["name"] = text_arg(name, "name");
      complete(spec);
      spec["read_only"] = read_only;
      spec["required"] = required;
      if(tooltip_or_null != nullptr) { spec["tooltip"] = tooltip_or_null; }
      editor_call([&] { ed.engine.add_form_field(page, any_generation, spec); });
      return DPDF_OK;
    });
  }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_add_outline_item(dpdf_editor_t* editor, const dpdf_outline_item_t* item,
                                                  int32_t parent, int32_t* item_id, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const auto& it = sized(item, "item");
    require_out(item_id, "item_id");
    known_fields(it.fields, all_outline_fields, "DPDF_OUTLINE_*");
    const uint32_t given = it.fields | DPDF_OUTLINE_PAGE | DPDF_OUTLINE_URL; // Python's add passes both (None)
    if(not (it.fields & DPDF_OUTLINE_TITLE)) { fail(DPDF_ERR_INVALID_ARGUMENT, "title is required"); }
    nlohmann::json spec = {{"title", text_arg(it.title, "title")}, {"parent", parent}};
    const bool has_page = (it.fields & DPDF_OUTLINE_PAGE) and it.page_no != 0;
    const int page = has_page ? page_index(ed, it.page_no) : -1;
    dpdf_outline_item_t defaults = it; // members not given: Python's defaults (None)
    if(not (it.fields & DPDF_OUTLINE_PAGE)) { defaults.page_no = 0; }
    if(not (it.fields & DPDF_OUTLINE_URL)) { defaults.url_or_null = nullptr; }
    spec.update(outline_target(given, defaults, page));
    if((it.fields & DPDF_OUTLINE_COLOR) and it.color_or_null != nullptr) { spec["color"] = outline_color(it.color_or_null); }
    if((it.fields & DPDF_OUTLINE_BOLD) and it.bold) { spec["bold"] = true; }
    if((it.fields & DPDF_OUTLINE_ITALIC) and it.italic) { spec["italic"] = true; }
    if((it.fields & DPDF_OUTLINE_OPEN) and not it.is_open) { spec["open"] = false; }
    *item_id = editor_call([&] { return ed.engine.add_outline_entry(spec, any_generation); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_update_outline_item(dpdf_editor_t* editor, int32_t item_id,
                                                     const dpdf_outline_item_t* changes, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const auto& it = sized(changes, "changes");
    const uint32_t given = it.fields;
    known_fields(given, all_outline_fields, "DPDF_OUTLINE_*");
    nlohmann::json spec = nlohmann::json::object();
    if(given & DPDF_OUTLINE_TITLE) { spec["title"] = text_arg(it.title, "title"); }
    const bool has_page = (given & DPDF_OUTLINE_PAGE) and it.page_no != 0;
    const int page = has_page ? page_index(ed, it.page_no) : -1;
    if(given & (DPDF_OUTLINE_PAGE | DPDF_OUTLINE_URL)) { spec.update(outline_target(given, it, page)); }
    else if(given & (DPDF_OUTLINE_LEFT | DPDF_OUTLINE_TOP | DPDF_OUTLINE_ZOOM))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "left, top and zoom need a page_number");
      }
    if(given & DPDF_OUTLINE_COLOR) { spec["color"] = outline_color(it.color_or_null); }
    if(given & DPDF_OUTLINE_BOLD) { spec["bold"] = it.bold; }
    if(given & DPDF_OUTLINE_ITALIC) { spec["italic"] = it.italic; }
    if(given & DPDF_OUTLINE_OPEN) { spec["open"] = it.is_open; }
    editor_call([&] { ed.engine.update_outline_item(item_id, spec); });
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_add_text_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                const double rect[4], const char* value_or_null, bool multiline,
                                                double font_size, bool read_only, bool required,
                                                const char* tooltip_or_null, dpdf_error_t** err)
{
  return add_field(editor, page_no, name, "text", read_only, required, tooltip_or_null, err,
                   [&](nlohmann::json& spec) {
                     spec["rect"] = field_rect(rect);
                     spec["multiline"] = multiline;
                     spec["font_size"] = font_size;
                     if(value_or_null != nullptr) { spec["value"] = value_or_null; }
                   });
}

DPDF_API dpdf_status dpdf_editor_add_checkbox(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                              const double rect[4], bool checked, bool read_only, bool required,
                                              const char* tooltip_or_null, dpdf_error_t** err)
{
  return add_field(editor, page_no, name, "checkbox", read_only, required, tooltip_or_null, err,
                   [&](nlohmann::json& spec) {
                     spec["rect"] = field_rect(rect);
                     spec["checked"] = checked;
                   });
}

DPDF_API dpdf_status dpdf_editor_add_choice_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                  const double rect[4], const char* const* options, size_t count,
                                                  const char* value_or_null, bool editable, double font_size,
                                                  bool read_only, bool required, const char* tooltip_or_null,
                                                  dpdf_error_t** err)
{
  return add_field(editor, page_no, name, "choice", read_only, required, tooltip_or_null, err,
                   [&](nlohmann::json& spec) {
                     spec["rect"] = field_rect(rect);
                     spec["options"] = text_list(options, count, "options");
                     spec["editable"] = editable;
                     spec["font_size"] = font_size;
                     if(value_or_null != nullptr) { spec["value"] = value_or_null; }
                   });
}

DPDF_API dpdf_status dpdf_editor_add_radio_group(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                 const char* const* states, const double* rects, size_t count,
                                                 const char* selected_or_null, bool read_only, bool required,
                                                 const char* tooltip_or_null, dpdf_error_t** err)
{
  return add_field(editor, page_no, name, "radio", read_only, required, tooltip_or_null, err,
                   [&](nlohmann::json& spec) {
                     const nlohmann::json names = text_list(states, count, "states");
                     if(count > 0) { require(rects, "rects"); }
                     nlohmann::json buttons = nlohmann::json::array();
                     std::set<std::string> seen;
                     for(size_t i = 0; i < count; ++i)
                       {
                         // Python's dict cannot repeat a state
                         if(not seen.insert(names[i].get<std::string>()).second)
                           {
                             fail(DPDF_ERR_INVALID_ARGUMENT, "radio button states must be distinct");
                           }
                         buttons.push_back({{"state", names[i]}, {"rect", field_rect(rects + 4 * i)}});
                       }
                     spec["options"] = buttons;
                     spec["selected"] = selected_or_null == nullptr ? nlohmann::json(nullptr)
                                                                    : nlohmann::json(selected_or_null);
                   });
}

DPDF_API dpdf_status dpdf_editor_add_signature_field(dpdf_editor_t* editor, int32_t page_no, const char* name,
                                                     const double rect[4], bool required,
                                                     const char* tooltip_or_null, dpdf_error_t** err)
{
  return add_field(editor, page_no, name, "signature", false, required, tooltip_or_null, err,
                   [&](nlohmann::json& spec) { spec["rect"] = field_rect(rect); });
}

DPDF_API dpdf_status dpdf_editor_update_form_field(dpdf_editor_t* editor, const char* name,
                                                   const dpdf_field_changes_t* changes, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    auto& ed = editable(editor);
    const std::string field = text_arg(name, "name");
    const auto& c = sized(changes, "changes");
    known_fields(c.fields, all_field_changes, "DPDF_FIELD_*");
    nlohmann::json spec = nlohmann::json::object();
    if(c.fields & DPDF_FIELD_NAME) { spec["name"] = text_arg(c.new_name, "new_name"); }
    if(c.fields & DPDF_FIELD_RECT) { spec["rect"] = field_rect(c.rect); }
    if(c.fields & DPDF_FIELD_READ_ONLY) { spec["read_only"] = c.read_only; }
    if(c.fields & DPDF_FIELD_REQUIRED) { spec["required"] = c.required; }
    if(c.fields & DPDF_FIELD_TOOLTIP)
      {
        spec["tooltip"] = c.tooltip_or_null == nullptr ? nlohmann::json(nullptr) : nlohmann::json(c.tooltip_or_null);
      }
    if(c.fields & DPDF_FIELD_OPTIONS) { spec["options"] = text_list(c.options, c.option_count, "options"); }
    editor_call([&] { ed.engine.update_form_field(field, spec); });
    return DPDF_OK;
  });
}

} // extern "C"

// ---- editor: contents pages and images (4f.2 (c); b11, b12) ----

namespace
{
  // _pdf_images.PAGE_SIZES and page_size_of: a name (any case) or (width, height); neither: none.
  std::optional<std::pair<double, double>> page_size_arg(dpdf_page_size_name name, const double* size)
  {
    if(name != DPDF_PAGE_SIZE_NONE and size != nullptr)
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "give a page size name or a size, not both");
      }
    if(name != DPDF_PAGE_SIZE_NONE)
      {
        static constexpr std::pair<double, double> sizes[] = { // by number: NONE (unused), A3, A4, A5, LETTER, LEGAL
          {0, 0}, {841.89, 1190.55}, {595.28, 841.89}, {419.53, 595.28}, {612.0, 792.0}, {612.0, 1008.0}};
        if(name < 0 or static_cast<std::size_t>(name) >= std::size(sizes))
          {
            fail(DPDF_ERR_INVALID_ARGUMENT, "unknown page size name " + std::to_string(name));
          }
        return sizes[name];
      }
    if(size == nullptr) { return std::nullopt; }
    if(not (size[0] > 0 and size[1] > 0 and std::isfinite(size[0]) and std::isfinite(size[1])))
      {
        fail(DPDF_ERR_INVALID_ARGUMENT, "a page size has a finite positive width and height");
      }
    return std::pair{size[0], size[1]};
  }

  // _win_ansi: the code points, each one WinAnsiEncoding (cp1252) cannot hold as "?" (an invalid UTF-8 sequence too)
  std::u32string win_ansi(std::string_view text)
  {
    static const std::set<char32_t> high = {0x152,  0x153,  0x160,  0x161,  0x178,  0x17d,  0x17e,
                                            0x192,  0x2c6,  0x2dc,  0x2013, 0x2014, 0x2018, 0x2019,
                                            0x201a, 0x201c, 0x201d, 0x201e, 0x2020, 0x2021, 0x2022,
                                            0x2026, 0x2030, 0x2039, 0x203a, 0x20ac, 0x2122};
    std::u32string result;
    const auto* data = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
    for(std::size_t at = 0; at < text.size();)
      {
        utf8proc_int32_t c = 0;
        const auto n = utf8proc_iterate(data + at, static_cast<utf8proc_ssize_t>(text.size() - at), &c);
        const bool shown = n > 0 and (c < 0x80 or (c >= 0xA0 and c <= 0xFF) or high.count(static_cast<char32_t>(c)));
        result.push_back(shown ? static_cast<char32_t>(c) : U'?');
        at += n > 0 ? static_cast<std::size_t>(n) : 1;
      }
    return result;
  }

  // _outline_entries: (depth, title, 0-based page or none), depth first
  void outline_entries(const nlohmann::json& items, int depth,
                       std::vector<std::tuple<int, std::string, std::optional<int>>>& out)
  {
    for(const auto& item : items)
      {
        std::optional<int> page;
        if(item["page"].is_number_integer()) { page = item["page"].get<int>(); }
        out.emplace_back(depth, item["title"].get<std::string>(), page);
        outline_entries(item["children"], depth + 1, out);
      }
  }

  // Python's float a // b (CPython's float_floor_div: through fmod, so 1 // 0.1 is 9, not floor(1 / 0.1))
  double python_floordiv(double a, double b)
  {
    double mod = std::fmod(a, b);
    double div = (a - mod) / b;
    if(mod != 0 and ((b < 0) != (mod < 0))) { div -= 1.0; }
    if(div == 0) { return std::copysign(0.0, a / b); }
    double floordiv = std::floor(div);
    if(div - floordiv > 0.5) { floordiv += 1.0; }
    return floordiv;
  }

  std::string bytes_of(const uint8_t* data, size_t size)
  {
    return data == nullptr ? std::string() : std::string(reinterpret_cast<const char*>(data), size);
  }

  // int(value) of a float, clamped so the cast is defined
  long long python_int(double value) { return static_cast<long long>(std::clamp(std::trunc(value), -1e18, 1e18)); }

  // The views of `n` new pages from the first one the engine returned.
  void new_views(dpdf_editor_t* editor, docling::docling_editor::page_handle first, size_t n,
                 dpdf_page_view_t*** views, size_t* count)
  {
    if(n == 0) { return; }
    std::vector<std::unique_ptr<dpdf_page_view>> list;
    list.reserve(n);
    for(size_t i = 0; i < n; ++i)
      {
        list.push_back(std::make_unique<dpdf_page_view>(editor, first.first + static_cast<int>(i), first.second));
      }
    hand_over_views(list, views, count);
  }
}

extern "C" {

DPDF_API dpdf_status dpdf_editor_add_table_of_contents(dpdf_editor_t* editor, int32_t before_page_no,
                                                       const char* title, dpdf_standard_font font, double size,
                                                       const int32_t* max_depth_or_null,
                                                       dpdf_page_size_name page_size_name,
                                                       const double* page_size_or_null, dpdf_page_view_t*** views,
                                                       size_t* count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(views, "views");
    require_out(count, "count");
    *views = nullptr;
    *count = 0;
    auto& ed = editable(editor);
    const int index = before_page_no == 0 ? -1 : page_index(ed, before_page_no, "before_page_no", true);
    const std::string heading = text_arg(title, "title");
    // Python's _add_table_of_contents, line for line
    const auto [pages_now, generation] = editor_call([&] { return ed.engine.page_list_state(); }, true);
    std::vector<std::tuple<int, std::string, std::optional<int>>> all, entries;
    outline_entries(editor_call([&] { return ed.engine.outline_tree(); }, true), 0, all);
    for(auto& entry : all)
      {
        if(max_depth_or_null == nullptr or std::get<0>(entry) <= *max_depth_or_null) { entries.push_back(std::move(entry)); }
      }
    if(entries.empty()) { return DPDF_OK; } // F6: before the size is checked

    if(not (size > 0 and std::isfinite(size))) { fail(DPDF_ERR_INVALID_ARGUMENT, "the font size must be finite and positive"); }
    const int position = index < 0 ? pages_now : index;
    const auto size_given = page_size_arg(page_size_name, page_size_or_null);
    double width = 595.28, height = 841.89; // PAGE_SIZES["a4"]
    if(size_given) { std::tie(width, height) = *size_given; }
    else if(pages_now > 0)
      {
        const auto box = editor_call([&] {
          return ed.engine.page_info(std::min(position, pages_now - 1), generation).get_media_box();
        }, true);
        width = box[2] - box[0], height = box[3] - box[1];
      }
    const std::string font_name = value_name(font, font_names, "standard font"); // after the size, as the engine did

    const double margin = 72.0, line_height = 1.6 * size, title_height = 3.0 * size;
    const long long per_page = std::max(1LL, python_int(python_floordiv(height - 2 * margin - title_height, line_height)));
    const double number_column = width - margin - 4 * size;
    const double ratio = font_name.starts_with("Courier") ? 0.6 : 0.5; // Helvetica and Times: about half an em

    std::vector<std::vector<docling::docling_editor::contents_line>> pages;
    for(std::size_t offset = 0; offset < entries.size(); offset += static_cast<std::size_t>(per_page))
      {
        double y = height - margin - size;
        std::vector<docling::docling_editor::contents_line> lines;
        if(offset == 0) { lines.emplace_back(dpdf_password::utf8(win_ansi(heading)), margin, y, 1.6 * size, std::nullopt); }
        y -= title_height;
        const std::size_t end = std::min(entries.size(), offset + static_cast<std::size_t>(per_page));
        for(std::size_t i = offset; i < end; ++i)
          {
            const auto& [depth, text, target] = entries[i];
            const double x = margin + 1.5 * size * depth;
            const long long room = python_int((number_column - x - size) / (ratio * size));
            std::u32string line = win_ansi(text);
            if(static_cast<long long>(line.size()) > room)
              {
                line = line.substr(0, static_cast<std::size_t>(std::max(room - 1, 1LL))) + U"…";
              }
            lines.emplace_back(dpdf_password::utf8(line), x, y, size, target);
            y -= line_height;
          }
        pages.push_back(std::move(lines));
      }

    const auto first = editor_call([&] {
      return ed.engine.insert_contents_pages(position, generation, width, height, font_name, number_column,
                                             width - margin, pages);
    });
    new_views(editor, first, pages.size(), views, count);
    return DPDF_OK;
  });
}

DPDF_API dpdf_status dpdf_editor_add_images(dpdf_editor_t* editor, const dpdf_picture_t* pictures, size_t count,
                                            int32_t before_page_no, dpdf_page_size_name page_size_name,
                                            const double* page_size_or_null, double margin,
                                            const double* dpi_or_null, dpdf_page_view_t*** views,
                                            size_t* view_count, dpdf_error_t** err)
{
  return guarded(err, [&]() {
    require_out(views, "views");
    require_out(view_count, "view_count");
    *views = nullptr;
    *view_count = 0;
    auto& ed = editable(editor);
    const int at = position(ed, before_page_no);
    // the array's stride is the callers' struct_size (Q85), so a later header's larger struct is walked right
    const std::size_t stride = count > 0 ? sized(pictures, "pictures").struct_size : 0;
    // Python's _add_image: the page size, then each picture's layout (_pdf_images.layout)
    const auto size = page_size_arg(page_size_name, page_size_or_null);
    std::vector<docling::docling_editor::image_page> prepared;
    for(size_t i = 0; i < count; ++i)
      {
        const dpdf_picture_t& picture =
          sized(reinterpret_cast<const dpdf_picture_t*>(reinterpret_cast<const char*>(pictures) + i * stride), "pictures");
        if(picture.struct_size != stride) { fail(DPDF_ERR_INVALID_ARGUMENT, "pictures differ in struct_size"); }
        if(not (margin >= 0 and std::isfinite(margin))) { fail(DPDF_ERR_INVALID_ARGUMENT, "the margin must be finite and nonnegative"); }
        double x_dpi = 72.0, y_dpi = 72.0;
        if(dpi_or_null != nullptr)
          {
            if(not (*dpi_or_null > 0 and std::isfinite(*dpi_or_null))) { fail(DPDF_ERR_INVALID_ARGUMENT, "dpi must be finite and positive"); }
            x_dpi = y_dpi = *dpi_or_null;
          }
        else if(const double* own = picture.dpi_or_null;
                own != nullptr and own[0] > 0 and own[1] > 0 and std::isfinite(own[0]) and std::isfinite(own[1]))
          {
            x_dpi = own[0], y_dpi = own[1]; // _dpi_of: an unusable resolution is none
          }
        const double stored_width = picture.width * 72.0 / x_dpi, stored_height = picture.height * 72.0 / y_dpi;
        const bool turned = picture.rotate == 90 or picture.rotate == 270;
        const double shown_width = turned ? stored_height : stored_width;
        const double shown_height = turned ? stored_width : stored_height;
        double page_width = 0, page_height = 0, draw_width = shown_width, draw_height = shown_height;
        if(not size)
          {
            page_width = shown_width + 2 * margin, page_height = shown_height + 2 * margin;
          }
        else
          {
            std::tie(page_width, page_height) = *size;
            const double room_width = page_width - 2 * margin, room_height = page_height - 2 * margin;
            if(not (room_width > 0 and room_height > 0)) { fail(DPDF_ERR_INVALID_ARGUMENT, "the margin leaves no room on the page"); }
            const double scale = std::min(room_width / shown_width, room_height / shown_height);
            draw_width = shown_width * scale, draw_height = shown_height * scale;
          }
        if(turned) // the page is stored unrotated and turned by /Rotate
          {
            std::swap(page_width, page_height);
            std::swap(draw_width, draw_height);
          }
        if(picture.data == nullptr and picture.data_size > 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "picture data is NULL"); }
        if(picture.alpha_or_null == nullptr and picture.alpha_size > 0) { fail(DPDF_ERR_INVALID_ARGUMENT, "picture alpha is NULL"); }
        prepared.emplace_back(picture.width, picture.height,
                              value_name(picture.colorspace, colorspace_names, "colorspace"),
                              bytes_of(picture.data, picture.data_size),
                              picture.is_jpeg, picture.invert,
                              bytes_of(picture.alpha_or_null, picture.alpha_size),
                              page_width, page_height,
                              std::array<double, 4>{(page_width - draw_width) / 2, (page_height - draw_height) / 2,
                                                    draw_width, draw_height},
                              picture.rotate);
      }
    if(prepared.empty()) { return DPDF_OK; }
    const auto first = editor_call([&] { return ed.engine.insert_image_pages(at, prepared); });
    new_views(editor, first, prepared.size(), views, view_count);
    return DPDF_OK;
  });
}

} // extern "C"
