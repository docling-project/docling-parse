//-*-C++-*-

#ifndef PDF_BITMAP_STATE_H
#define PDF_BITMAP_STATE_H

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>

#include <parse/qpdf/stream_filters.h>
#include <parse/utils/ccitt/ccitt_utils.h>
#include <parse/utils/jpx/jpx_utils.h>
#include <third_party/pdfium_jbig2.h>

namespace pdflib
{
  namespace detail
  {
    // Where Do_image() spends its time. pdf_state<BITMAP> has no pdf_timings
    // of its own and threading one through its constructor would touch every
    // graphics-state copy, so the phases accumulate here and
    // pdf_decoder<STREAM>::do_image() reads the delta across one image.
    // thread_local, so render workers do not share a counter; read as a
    // before/after delta, so nesting or another caller cannot corrupt it.
    struct image_phase_seconds
    {
      double samples_jpeg = 0.0;  // DCTDecode
      double samples_jpx = 0.0;   // JPXDecode
      double samples_jbig2 = 0.0; // JBIG2Decode
      double samples_ccitt = 0.0; // CCITTFaxDecode
      double indexed = 0.0;       // /Indexed palette expansion
      double decode_array = 0.0;  // /Decode array application
      double soft_mask = 0.0;     // alpha compositing and colour-plane resampling
    };

    inline image_phase_seconds& current_image_phases()
    {
      thread_local image_phase_seconds phases;
      return phases;
    }

    // Adds its lifetime to one of the counters above, *excluding* the time
    // taken by any phase timer nested inside it. The /Decode application runs
    // inside the codec branches, so without this the phases overlap and sum to
    // more than the parent they are meant to break down.
    class image_phase_timer
    {
    public:

      explicit image_phase_timer(double image_phase_seconds::*slot):
        slot_(slot),
        beg_(std::chrono::steady_clock::now()),
        child_seconds_(0.0),
        enclosing_(active())
      {
        active() = this;
      }

      ~image_phase_timer()
      {
        const std::chrono::duration<double> elapsed =
          std::chrono::steady_clock::now() - beg_;

        active() = enclosing_;
        current_image_phases().*slot_ += elapsed.count() - child_seconds_;

        if(enclosing_ != nullptr)
          {
            enclosing_->child_seconds_ += elapsed.count();
          }
      }

      image_phase_timer(const image_phase_timer&) = delete;
      image_phase_timer& operator=(const image_phase_timer&) = delete;

    private:

      static image_phase_timer*& active()
      {
        thread_local image_phase_timer* innermost = nullptr;
        return innermost;
      }

      double image_phase_seconds::*slot_;
      std::chrono::steady_clock::time_point beg_;
      double child_seconds_;
      image_phase_timer* enclosing_;
    };

    // How far a stored image may be decoded down before it stops covering the
    // area it is drawn into. Returns the exponent r of a 1/2^r reduction, 0
    // meaning "decode at full resolution".
    //
    // The bound is one stored sample per device pixel: a level is only taken
    // when the image is still at least as large as the region it is painted
    // into, so the rasteriser goes on minifying and is never asked to magnify
    // samples it used to have. A 600 dpi A4 scan drawn full-page onto a scale-2
    // canvas has ~8x the samples it needs in each direction and yields r = 3;
    // an image drawn at or above its stored resolution yields 0 and decodes
    // exactly as it does today.
    //
    // `drawn_*_units` is the axis-aligned extent of the drawn quad in PDF
    // units. For a rotated or sheared image that overestimates the extent
    // along each axis, so the reduction chosen is conservative.
    inline int codec_reduction_shift(double drawn_width_units,
                                     double drawn_height_units,
                                     int source_width,
                                     int source_height,
                                     double target_pixels_per_unit)
    {
      // libjpeg implements 1/2, 1/4 and 1/8 as a reduced inverse DCT; beyond
      // that it resamples, which is not obviously cheaper than letting the
      // rasteriser do it. OpenJPEG has no such limit, but the same cap keeps
      // the two codecs answering the same question.
      constexpr int MAX_SHIFT = 3;

      // Small images are never worth the fidelity risk: the whole point is the
      // multi-megapixel scans, and a reduction that leaves a thumbnail with a
      // few dozen samples per side is where a resampling artefact would show.
      constexpr int MIN_SOURCE_EXTENT = 64;

      if(target_pixels_per_unit <= 0.0
         or source_width <= 0 or source_height <= 0
         or drawn_width_units <= 0.0 or drawn_height_units <= 0.0)
        {
          return 0;
        }

      const double target_width = drawn_width_units * target_pixels_per_unit;
      const double target_height = drawn_height_units * target_pixels_per_unit;

      int shift = 0;
      while(shift < MAX_SHIFT)
        {
          const int next_width = source_width >> (shift + 1);
          const int next_height = source_height >> (shift + 1);

          if(next_width < MIN_SOURCE_EXTENT or next_height < MIN_SOURCE_EXTENT)
            {
              break;
            }

          if(static_cast<double>(next_width) < target_width
             or static_cast<double>(next_height) < target_height)
            {
              break;
            }

          ++shift;
        }

      return shift;
    }
  }


  template<>
  class pdf_state<BITMAP>
  {
  public:

    pdf_state(const decode_config& config_,
              const pdf_state<GRPH>& grph_state_,
              std::array<double, 9>&    trafo_matrix_,
              page_item<PAGE_IMAGES>& page_images_,
              pdf_render_instructions&  instructions_);

    pdf_state(const pdf_state<BITMAP>& other);

    ~pdf_state();

    pdf_state<BITMAP>& operator=(const pdf_state<BITMAP>& other);

    void Do_image(const std::string& xobject_key,
                  const pdf_resource<PAGE_XOBJECT_IMAGE>& xobj,
                  clip_state_instruction clip_state = clip_state_instruction());

    void Do_inline_image(const std::string& xobject_key,
                         int image_width,
                         int image_height,
                         int bits_per_component,
                         const std::string& color_space,
                         const std::vector<std::string>& filters,
                         QPDFObjectHandle decode_parms,
                         bool decode_present,
                         const std::vector<double>& decode_array,
                         bool image_mask,
                         const ccitt::decode_parameters& ccitt_params,
                         std::shared_ptr<Buffer> stream_data,
                         int indexed_hival,
                         std::shared_ptr<std::vector<uint8_t>> indexed_rgb_palette,
                         clip_state_instruction clip_state = clip_state_instruction());

    // Set while a Type3 CharProc runs: its images are the glyph's ink, so
    // they are tagged as glyph bitmaps.
    bool paints_type3_glyph = false;

    // Decodes the image's samples, at 1/2^decode_reduction_shift of the
    // stored resolution where the codec supports it. Depends on nothing but
    // the image, so a bitmap_instruction can call it again at render time,
    // and dpdf_page_decoded_image at full resolution (5c part 2).
    static bitmap_samples decode_samples(const page_item<PAGE_IMAGE>& image,
                                         int decode_reduction_shift);

    // The decode size of every render route (L236): the reduction shift for a
    // render at `pixels_per_unit` (0: full resolution). The decode when the
    // page is parsed (at decode_config::bitmap_target_pixels_per_unit) and a
    // later render's re-decode (bitmap_instruction::redecoded_for) both ask it.
    static int decode_shift(const page_item<PAGE_IMAGE>& image, double pixels_per_unit);

  private:

    enum visible_bbox_state
    {
      VISIBLE_BBOX_NONE,
      VISIBLE_BBOX_CLIPPED,
      VISIBLE_BBOX_EMPTY,
    };

    void add_bitmap_instruction(const page_item<PAGE_IMAGE>& image,
                                clip_state_instruction clip_state,
                                bitmap_source source);

    void populate_geometry(page_item<PAGE_IMAGE>& image,
                           const clip_state_instruction& clip_state) const;

    bool get_clip_path_bbox(const clip_path_instruction& clip_path,
                            std::array<double, 4>& bbox) const;

    bool intersect_bbox(std::array<double, 4>& bbox,
                        const std::array<double, 4>& clip_bbox) const;

    visible_bbox_state compute_visible_bbox(
      const page_item<PAGE_IMAGE>& image,
      const clip_state_instruction& clip_state,
      std::array<double, 4>& visible_bbox) const;

    const decode_config& config;
    const pdf_state<GRPH>& grph_state;

    std::array<double, 9>& trafo_matrix;

    page_item<PAGE_IMAGES>& page_images;

    pdf_render_instructions&  instructions;
  };

  pdf_state<BITMAP>::pdf_state(const decode_config& config_,
                               const pdf_state<GRPH>& grph_state_,
                               std::array<double, 9>& trafo_matrix_,
                               page_item<PAGE_IMAGES>& page_images_,
                               pdf_render_instructions& instructions_):
    config(config_),
    grph_state(grph_state_),
    trafo_matrix(trafo_matrix_),
    page_images(page_images_),
    instructions(instructions_)
  {}

  pdf_state<BITMAP>::pdf_state(const pdf_state<BITMAP>& other):
    paints_type3_glyph(other.paints_type3_glyph),
    config(other.config),
    grph_state(other.grph_state),
    trafo_matrix(other.trafo_matrix),
    page_images(other.page_images),
    instructions(other.instructions)
  {}

  pdf_state<BITMAP>::~pdf_state()
  {}

  pdf_state<BITMAP>& pdf_state<BITMAP>::operator=(const pdf_state<BITMAP>& other)
  {
    this->paints_type3_glyph = other.paints_type3_glyph;

    return *this;
  }

  bool pdf_state<BITMAP>::get_clip_path_bbox(const clip_path_instruction& clip_path,
                                             std::array<double, 4>& bbox) const
  {
    if(clip_path.empty())
      {
        return false;
      }

    const auto& xs = clip_path.get_x();
    const auto& ys = clip_path.get_y();
    const size_t n = clip_path.size();

    double x_min = xs[0];
    double x_max = xs[0];
    double y_min = ys[0];
    double y_max = ys[0];

    for(size_t i = 1; i < n; i++)
      {
        x_min = std::min(x_min, xs[i]);
        x_max = std::max(x_max, xs[i]);
        y_min = std::min(y_min, ys[i]);
        y_max = std::max(y_max, ys[i]);
      }

    if(x_max - x_min <= config.min_visible_clip_extent or
       y_max - y_min <= config.min_visible_clip_extent)
      {
        return false;
      }

    bbox = {x_min, y_min, x_max, y_max};
    return true;
  }

  bool pdf_state<BITMAP>::intersect_bbox(std::array<double, 4>& bbox,
                                         const std::array<double, 4>& clip_bbox) const
  {
    const double x0 = std::max(bbox[0], clip_bbox[0]);
    const double y0 = std::max(bbox[1], clip_bbox[1]);
    const double x1 = std::min(bbox[2], clip_bbox[2]);
    const double y1 = std::min(bbox[3], clip_bbox[3]);

    if(x1 <= x0 or y1 <= y0)
      {
        return false;
      }

    bbox = {x0, y0, x1, y1};
    return true;
  }

  pdf_state<BITMAP>::visible_bbox_state pdf_state<BITMAP>::compute_visible_bbox(
    const page_item<PAGE_IMAGE>& image,
    const clip_state_instruction& clip_state,
    std::array<double, 4>& visible_bbox) const
  {
    if(not clip_state.has_clip())
      {
        return VISIBLE_BBOX_NONE;
      }

    visible_bbox = {image.x0, image.y0, image.x1, image.y1};

    bool applied_clip = false;
    for(const auto& clip_path : clip_state.get_paths())
      {
        // Glyph outlines are collected by the renderer. Keep the extracted
        // image placement consistent with the parse-only pipeline.
        if(not clip_path.get_outline().is_empty()) { continue; }

        std::array<double, 4> clip_bbox = {0.0, 0.0, 0.0, 0.0};
        if(not get_clip_path_bbox(clip_path, clip_bbox))
          {
            continue;
          }

        std::array<double, 4> candidate = visible_bbox;
        if(not intersect_bbox(candidate, clip_bbox))
          {
            LOG_S(INFO) << "bitmap: empty visible bbox after clip"
                        << " for xobject_key=" << image.xobject_key
                           << " clip=(" << clip_bbox[0] << ", " << clip_bbox[1]
                           << ", " << clip_bbox[2] << ", " << clip_bbox[3] << ")"
                           << " image=(" << image.x0 << ", " << image.y0
                           << ", " << image.x1 << ", " << image.y1 << ")";
            return VISIBLE_BBOX_EMPTY;
          }

        visible_bbox = candidate;
        applied_clip = true;
      }

    return applied_clip ? VISIBLE_BBOX_CLIPPED : VISIBLE_BBOX_NONE;
  }

  void pdf_state<BITMAP>::Do_image(const std::string& xobject_key,
                                   const pdf_resource<PAGE_XOBJECT_IMAGE>& xobj,
                                   clip_state_instruction clip_state)
  {
    if(not config.keep_bitmaps) { LOG_S(WARNING) << "skipping " << __FUNCTION__; return; }

    LOG_S(INFO) << "starting to do " << __FUNCTION__ << " for xobject_key=" << xobject_key;

    page_item<PAGE_IMAGE> image;
    image.xobject_key = xobject_key;

    // --- Compute quad corners and bounding box via the CTM ---
    populate_geometry(image, clip_state);

    // --- Populate image properties from the XObject ---
    {
      image.xobject_key        = xobject_key;
      image.image_width        = xobj.get_image_width();
      image.image_height       = xobj.get_image_height();
      image.bits_per_component = xobj.get_bits_per_component();
      image.color_space        = xobj.get_color_space();
      image.intent             = xobj.get_intent();
      image.filters            = xobj.get_filters();
      image.raw_stream_data    = xobj.get_raw_stream_data();
      image.codec_stream_data  = xobj.get_codec_stream_data();
      image.decoded_stream_data = xobj.get_decoded_stream_data();
      image.soft_mask_data     = xobj.get_soft_mask_data();
      image.soft_mask_width    = xobj.get_soft_mask_width();
      image.soft_mask_height   = xobj.get_soft_mask_height();
      image.soft_mask_matte    = xobj.get_soft_mask_matte();

      LOG_S(INFO) << "image with ("
		  << image.x0 << ", " << image.y0 << ") x ("
		  << image.x1 << ", " << image.y1 << "): "
		  << image.raw_stream_data
		  << " xobject_key=" << image.xobject_key;

      // propagate PDF semantics for JPEG correction
      image.decode_present  = xobj.has_decode_array();
      image.decode_array    = xobj.get_decode_array();
      image.image_mask      = xobj.is_image_mask();

      // propagate /CCITTFaxDecode parameters
      image.ccitt_params     = xobj.get_ccitt_parameters();
      image.icc_components  = xobj.get_icc_components();
      image.device_n_components = xobj.get_device_n_components();
      image.device_n_names = xobj.get_device_n_names();
      image.tint_colorspace = xobj.get_tint_colorspace();
      image.tint_components = xobj.get_tint_components();
      image.jbig2_globals_data = xobj.get_jbig2_globals_data();

      // propagate /Indexed color space data
      image.indexed_hival   = xobj.get_indexed_hival();
      image.indexed_base_cs = xobj.get_indexed_base_cs();
      image.indexed_palette = xobj.get_indexed_palette();
      image.indexed_base_device_n_names = xobj.get_indexed_base_device_n_names();
      image.indexed_base_device_n_single_black =
        xobj.get_indexed_base_device_n_single_black();

      // propagate graphics state
      image.has_graphics_state = true;
      image.rgb_stroking_ops   = grph_state.get_rgb_stroking_ops();
      image.rgb_filling_ops    = grph_state.get_rgb_filling_ops();
    }

    page_images.push_back(image);

    add_bitmap_instruction(image, std::move(clip_state),
                           paints_type3_glyph ? BITMAP_SOURCE_TYPE3_GLYPH : BITMAP_SOURCE_XOBJECT);
  }

  void pdf_state<BITMAP>::Do_inline_image(
      const std::string& xobject_key,
      int image_width,
      int image_height,
      int bits_per_component,
      const std::string& color_space,
      const std::vector<std::string>& filters,
      QPDFObjectHandle decode_parms,
      bool decode_present,
      const std::vector<double>& decode_array,
      bool image_mask,
      const ccitt::decode_parameters& ccitt_params,
      std::shared_ptr<Buffer> stream_data,
      int indexed_hival,
      std::shared_ptr<std::vector<uint8_t>> indexed_rgb_palette,
      clip_state_instruction clip_state)
  {
    if(not config.keep_bitmaps) { LOG_S(WARNING) << "skipping " << __FUNCTION__; return; }
    if(not stream_data or stream_data->getSize() == 0)
      {
        LOG_S(WARNING) << "inline image has no data for xobject_key=" << xobject_key;
        return;
      }

    page_item<PAGE_IMAGE> image;
    image.xobject_key = xobject_key;
    populate_geometry(image, clip_state);

    image.image_width        = image_width;
    image.image_height       = image_height;
    image.bits_per_component = bits_per_component;
    image.color_space        = color_space;
    image.filters            = filters;
    image.raw_stream_data    = stream_data;

    // A /CS that named an /Indexed resource arrives with its palette already
    // flattened to RGB, so the expansion below is the ordinary /DeviceRGB one.
    if(indexed_rgb_palette and not indexed_rgb_palette->empty())
      {
        image.indexed_hival   = indexed_hival;
        image.indexed_base_cs = "/DeviceRGB";
        image.indexed_palette = indexed_rgb_palette;
      }

    // An inline image carries its own /Filter chain (ISO 32000-1, 8.9.7) and
    // nothing has defiltered it yet. Undo the transport filters in front of
    // the image codec so the codec decoders below get the bytes they expect;
    // when the chain is nothing but transport filters, undoing all of them
    // leaves the samples themselves.
    {
      const std::size_t codec_index = stream_filters::image_codec_index(filters);

      auto encoded = stream_filters::apply_filters(stream_data,
                                                   filters,
                                                   codec_index,
                                                   decode_parms);
      if(not encoded)
        {
          LOG_S(WARNING) << "failed to undo the transport filters of inline image "
                         << xobject_key << " -- using its encoded bytes";
          encoded = stream_data;
        }

      image.codec_stream_data = encoded;
      if(codec_index == filters.size())
        {
          image.decoded_stream_data = encoded;
        }
    }
    image.decode_present     = decode_present;
    image.decode_array       = decode_array;
    image.image_mask         = image_mask;
    image.ccitt_params       = ccitt_params;

    if(image.image_mask and not image.decode_present)
      {
        image.decode_present = true;
        image.decode_array = {0.0, 1.0};
      }

    image.has_graphics_state = true;
    image.rgb_stroking_ops   = grph_state.get_rgb_stroking_ops();
    image.rgb_filling_ops    = grph_state.get_rgb_filling_ops();

    page_images.push_back(image);
    add_bitmap_instruction(image, std::move(clip_state),
                           paints_type3_glyph ? BITMAP_SOURCE_TYPE3_GLYPH : BITMAP_SOURCE_INLINE);
  }

  void pdf_state<BITMAP>::populate_geometry(
      page_item<PAGE_IMAGE>& image,
      const clip_state_instruction& clip_state) const
  {
    // FIXME clean up this crap
    std::array<double, 9> ctm = trafo_matrix;

    std::array<double, 3> u_0 = {{0, 0, 1}};
    std::array<double, 3> u_1 = {{0, 1, 1}};
    std::array<double, 3> u_2 = {{1, 1, 1}};
    std::array<double, 3> u_3 = {{1, 0, 1}};

    std::array<double, 3> d_0 = {{0, 0, 0}};
    std::array<double, 3> d_1 = {{0, 0, 0}};
    std::array<double, 3> d_2 = {{0, 0, 0}};
    std::array<double, 3> d_3 = {{0, 0, 0}};

    // p 120
    for(int j=0; j<3; j++){
      for(int i=0; i<3; i++){
        d_0[j] += u_0[i]*ctm[i*3+j];
        d_1[j] += u_1[i]*ctm[i*3+j];
        d_2[j] += u_2[i]*ctm[i*3+j];
        d_3[j] += u_3[i]*ctm[i*3+j];
      }
    }

    std::array<double, 4> img_bbox;
    img_bbox[0] = std::min(std::min(d_0[0], d_1[0]), std::min(d_2[0], d_3[0]));
    img_bbox[2] = std::max(std::max(d_0[0], d_1[0]), std::max(d_2[0], d_3[0]));
    img_bbox[1] = std::min(std::min(d_0[1], d_1[1]), std::min(d_2[1], d_3[1]));
    img_bbox[3] = std::max(std::max(d_0[1], d_1[1]), std::max(d_2[1], d_3[1]));

    image.x0 = img_bbox[0];
    image.y0 = img_bbox[1];
    image.x1 = img_bbox[2];
    image.y1 = img_bbox[3];

    image.r_x0 = d_0[0]; image.r_y0 = d_0[1];
    image.r_x1 = d_1[0]; image.r_y1 = d_1[1];
    image.r_x2 = d_2[0]; image.r_y2 = d_2[1];
    image.r_x3 = d_3[0]; image.r_y3 = d_3[1];

    std::array<double, 4> visible_bbox = {0.0, 0.0, 0.0, 0.0};
    const visible_bbox_state bbox_state =
      compute_visible_bbox(image, clip_state, visible_bbox);
    if(bbox_state == VISIBLE_BBOX_CLIPPED)
      {
        image.has_visible_bbox = true;
        image.visible_x0 = visible_bbox[0];
        image.visible_y0 = visible_bbox[1];
        image.visible_x1 = visible_bbox[2];
        image.visible_y1 = visible_bbox[3];
      }
    else if(bbox_state == VISIBLE_BBOX_EMPTY)
      {
        image.is_visible = false;
      }
  }

  void pdf_state<BITMAP>::add_bitmap_instruction(const page_item<PAGE_IMAGE>& image,
                                                 clip_state_instruction clip_state,
                                                 bitmap_source source)
  {
    const int decode_reduction_shift = decode_shift(image, config.bitmap_target_pixels_per_unit);

    bitmap_samples samples = decode_samples(image, decode_reduction_shift);

    bitmap_instruction binstr(image.xobject_key,
                              std::move(samples.data),
                              image.soft_mask_data,
                              samples.cmyk_conv,
                              samples.shape,
                              samples.fmt,
                              image.image_mask,
                              image.rgb_filling_ops,
                              grph_state.get_fill_alpha(),
                              image.r_x0, image.r_y0,
                              image.r_x1, image.r_y1,
                              image.r_x2, image.r_y2,
                              image.r_x3, image.r_y3,
                              source,
                              std::move(clip_state));
    binstr.set_blend_mode(grph_state.get_blend_mode());
    binstr.set_soft_mask(grph_state.get_soft_mask_instruction());
    binstr.set_filters(image.filters);
    binstr.set_matte_color(image.soft_mask_matte);

    // The samples fit a render at the configured scale only (none: full
    // resolution). A render at any other scale decodes the image again from
    // its encoded bytes, which the page keeps anyway, at the size decode_shift
    // picks for that scale, finer or coarser. Only an image that reduces at
    // some scale gets the re-decoder (the smallest target reduces most).
    if(binstr.has_data() and decode_shift(image, std::numeric_limits<double>::min()) > 0)
      {
        binstr.set_redecoder(
          [image, decode_reduction_shift](double target_pixels_per_unit) -> bitmap_samples
          {
            const int shift = decode_shift(image, target_pixels_per_unit);
            return shift == decode_reduction_shift ? bitmap_samples{} : decode_samples(image, shift);
          });
      }

    instructions.add_bitmap_instruction(std::move(binstr));
  }

  int pdf_state<BITMAP>::decode_shift(const page_item<PAGE_IMAGE>& image, double pixels_per_unit)
  {
    // An oversampled image is decoded down to the resolution it is drawn at,
    // when the codec can do that natively. Three cases are held back:
    //
    //  - /Indexed images, whose bytes are palette indices rather than colour;
    //    a codec resampling them would interpolate between index values, which
    //    means nothing.
    //  - stencil masks (/ImageMask), which are bilevel and go through CCITT or
    //    JBIG2 anyway, neither of which decodes at a reduced resolution.
    //  - images carrying a soft mask or /Mask, whose alpha plane is resolved on
    //    its own grid; shrinking the colour plane would only make the resampling
    //    at the end of add_bitmap_instruction pull it straight back up again.
    //
    // Only /DCTDecode and /JPXDecode decode reduced; every other branch of
    // decode_samples (Flate, raw, CCITT, JBIG2, or a stream QPDF already
    // decoded) returns full-resolution samples, so it gets 0.
    const bool codec_reduces =
      not image.soft_mask_data
      and not image.image_mask
      and not (image.indexed_palette and not image.indexed_palette->empty())
      and not (image.decoded_stream_data and image.decoded_stream_data->getSize() > 0)
      and std::any_of(image.filters.begin(), image.filters.end(),
                      [](const std::string& f) { return f == "/DCTDecode" or f == "/JPXDecode"; });
    return codec_reduces
      ? detail::codec_reduction_shift(image.x1 - image.x0,
                                      image.y1 - image.y0,
                                      image.image_width,
                                      image.image_height,
                                      pixels_per_unit)
      : 0;
  }

  bitmap_samples pdf_state<BITMAP>::decode_samples(const page_item<PAGE_IMAGE>& image,
                                                   int decode_reduction_shift)
  {
    std::shared_ptr<std::vector<uint8_t>> pixel_data;
    std::array<int, 3> pixel_shape = {0, 0, 0};
    pixel_format fmt = PIXEL_FORMAT_UNKNOWN;
    cmyk_convention cmyk_conv = CMYK_CONVENTION_UNKNOWN;

    int channels = 0;

    auto has_default_adobe_cmyk_decode = [&](std::vector<double> const& decode_array) -> bool
      {
        static constexpr double expected_decode[8] = {
          1.0, 0.0, 1.0, 0.0,
          1.0, 0.0, 1.0, 0.0
        };
        if(decode_array.size() < 8)
          {
            return false;
          }
        for(int i = 0; i < 8; ++i)
          {
            if(std::abs(decode_array[static_cast<std::size_t>(i)] - expected_decode[i]) > 1e-12)
              {
                return false;
              }
          }
        return true;
      };
    auto apply_decode_to_u8_samples = [&](std::shared_ptr<std::vector<uint8_t>>& dst,
                                          int ncomps) -> void
      {
        if(not dst or ncomps <= 0 or not image.decode_present or image.decode_array.size() < 2)
          {
            return;
          }

        detail::image_phase_timer phase(&detail::image_phase_seconds::decode_array);

        if(ncomps == 1)
          {
            const double dmin = image.decode_array[0];
            const double dmax = image.decode_array[1];
            if(dmin == 0.0 and dmax == 1.0) { return; }

            // Amortize the table over at least one full byte alphabet; tiny
            // images keep the scalar path. Use the existing mapping function
            // so lookup preserves its floating-point rounding and clamping.
            if(dst->size() >= 256)
              {
                std::array<uint8_t, 256> mapping;
                for(size_t sample = 0; sample < mapping.size(); ++sample)
                  {
                    mapping[sample] = jpeg::apply_decode_component(
                      static_cast<uint8_t>(sample), dmin, dmax);
                  }
                for(auto& sample : *dst) { sample = mapping[sample]; }
                return;
              }
          }

        const int pair_count = static_cast<int>(image.decode_array.size() / 2);
        for(size_t i = 0; i < dst->size(); ++i)
          {
            const int comp = static_cast<int>(i % static_cast<size_t>(ncomps));
            if(comp < pair_count)
              {
                (*dst)[i] = jpeg::apply_decode_component(
                  (*dst)[i],
                  image.decode_array[2 * comp + 0],
                  image.decode_array[2 * comp + 1]);
              }
          }
      };

    auto expand_indexed_samples = [&](int ncomps,
                                      const uint8_t* indices,
                                      size_t n_indices,
                                      int w,
                                      int h) -> bool
      {
        detail::image_phase_timer phase(&detail::image_phase_seconds::indexed);

        if(ncomps <= 0 or not image.indexed_palette or image.indexed_palette->empty() or not indices)
          {
            return false;
          }

        const auto& palette = *image.indexed_palette;
        auto expanded = std::make_shared<std::vector<uint8_t>>();
        expanded->reserve(static_cast<size_t>(w) * h * ncomps);

        for(size_t i = 0; i < n_indices; ++i)
          {
            int idx = static_cast<int>(indices[i]);
            if(image.indexed_hival >= 0 and idx > image.indexed_hival)
              {
                idx = image.indexed_hival;
              }

            const size_t palette_offset = static_cast<size_t>(idx) * ncomps;
            if(palette_offset + ncomps <= palette.size())
              {
                for(int c = 0; c < ncomps; ++c)
                  {
                    expanded->push_back(palette[palette_offset + c]);
                  }
              }
            else
              {
                for(int c = 0; c < ncomps; ++c)
                  {
                    expanded->push_back(0);
                  }
              }
          }

        pixel_data = std::move(expanded);
        pixel_shape = {h, w, ncomps};
        channels = ncomps;
        if(fmt == PIXEL_FORMAT_CMYK
           and detail::device_n_names_are_process_cmyk_subset(image.indexed_base_device_n_names))
          {
            cmyk_conv = CMYK_CONVENTION_PROCESS;
          }

        if(image.indexed_base_device_n_single_black and ncomps == 1)
          {
            for(auto& sample : *pixel_data)
              {
                sample = static_cast<uint8_t>(255 - sample);
              }
            LOG_S(INFO) << "bitmap: inverted Indexed single-Black DeviceN palette "
                        << "for xobject_key=" << image.xobject_key;
          }
        return true;
      };

    auto unpack_subbyte_samples_to_u8 =
      [&](std::shared_ptr<Buffer> const& src,
          int w,
          int h,
          int ncomps,
          int bits_per_component,
          std::vector<double> const& decode_array) -> bool
      {
        // QPDF's getStreamData() decodes the filter chain, but it does not
        // expand sub-8-bit image samples into one byte per component. For a
        // `/FlateDecode` image with `/BitsPerComponent 1`, the decoded stream
        // therefore still contains packed bits (with producer-dependent row
        // padding), while the renderer expects a dense 8-bit-per-component
        // buffer. This helper performs that expansion and applies the image's
        // `/Decode` mapping while unpacking.
        if(not src or src->getSize() == 0 or w <= 0 or h <= 0 or ncomps <= 0)
          {
            return false;
          }
        if(bits_per_component <= 0 or bits_per_component >= 8)
          {
            return false;
          }

        const std::size_t row_bits =
          static_cast<std::size_t>(w) * static_cast<std::size_t>(ncomps)
          * static_cast<std::size_t>(bits_per_component);
        const std::size_t min_row_bytes = (row_bits + 7u) / 8u;
        if(min_row_bytes == 0)
          {
            return false;
          }

        const std::size_t src_size = src->getSize();
        const std::size_t min_total = min_row_bytes * static_cast<std::size_t>(h);
        if(src_size < min_total)
          {
            LOG_S(WARNING) << "bitmap: packed decoded_stream_data too small ("
                           << src_size << " < " << min_total
                           << ") for sub-byte image xobject_key=" << image.xobject_key
                           << " width=" << w
                           << " height=" << h
                           << " channels=" << ncomps
                           << " bpc=" << bits_per_component;
            return false;
          }

        // Per the PDF spec, rows are exactly min_row_bytes wide. QPDF's
        // getStreamData() may return more bytes than width*height*bpc/8 (e.g.
        // trailing data), but those extra bytes are not per-row padding and must
        // not be used to inflate the row stride.
        const std::size_t row_stride = min_row_bytes;

        const std::uint32_t sample_max = (1u << bits_per_component) - 1u;

        // An /Indexed sample is a palette index, not a colour value: it is
        // looked up, never scaled. Stretching it to 0..255 the way a
        // continuous-tone sample is stretched sends every pixel to the wrong
        // palette slot -- at 4 bpc, index 1 becomes 17 -- so a flag or a logo
        // keeps its shape and loses all of its colours.
        const bool indexed_samples =
          image.indexed_palette and not image.indexed_palette->empty();

        // The default /Decode of an /Indexed image spans the bit depth,
        // [0, 2^bpc - 1] (ISO 32000-1, table 89), which is the identity on
        // indices; a decode array equal to it carries no information and is
        // ignored so the indices pass through untouched.
        const bool decode_is_index_identity =
          decode_array.size() == 2 and
          std::abs(decode_array[0]) < 1e-9 and
          std::abs(decode_array[1] - static_cast<double>(sample_max)) < 1e-9;

        auto decode_sample =
          [&](int component_index, std::uint32_t raw_sample) -> std::uint8_t
          {
            if(indexed_samples)
              {
                // /Decode on an /Indexed image remaps index range, not colour,
                // and its default [0, 2^bpc - 1] is the identity. Anything
                // else here is a decode array synthesised for continuous tone,
                // and applying it scales index 1 of a 4-bit image to 17, which
                // the palette lookup then clamps to the last entry: the whole
                // picture collapses onto one or two colours.
                (void)decode_is_index_identity;
                return static_cast<std::uint8_t>(
                  raw_sample > 255u ? 255u : raw_sample);
              }

            const int pair_count = static_cast<int>(decode_array.size() / 2);
            if(component_index < pair_count)
              {
                const double dmin = decode_array[2 * component_index + 0];
                const double dmax = decode_array[2 * component_index + 1];
                const double norm =
                  static_cast<double>(raw_sample) / static_cast<double>(sample_max);
                const double decoded = dmin + norm * (dmax - dmin);
                const double clamped = std::clamp(decoded, 0.0, 1.0);
                return static_cast<std::uint8_t>(std::lround(clamped * 255.0));
              }

            // Absent /Decode entry: fall back to PDF's identity mapping.
            const double norm =
              static_cast<double>(raw_sample) / static_cast<double>(sample_max);
            return static_cast<std::uint8_t>(std::lround(norm * 255.0));
          };

        const auto* bytes = reinterpret_cast<const std::uint8_t*>(src->getBuffer());
        auto expanded = std::make_shared<std::vector<uint8_t>>();
        expanded->reserve(static_cast<std::size_t>(w) * h * ncomps);

        for(int row = 0; row < h; ++row)
          {
            const auto* row_ptr = bytes + static_cast<std::size_t>(row) * row_stride;
            std::size_t bit_offset = 0;
            for(int col = 0; col < w; ++col)
              {
                for(int comp = 0; comp < ncomps; ++comp)
                  {
                    std::uint32_t raw_sample = 0u;
                    for(int bit = 0; bit < bits_per_component; ++bit)
                      {
                        const std::size_t absolute_bit = bit_offset + static_cast<std::size_t>(bit);
                        const std::size_t byte_index = absolute_bit / 8u;
                        const int bit_in_byte = 7 - static_cast<int>(absolute_bit % 8u);
                        const std::uint8_t byte = row_ptr[byte_index];
                        raw_sample = (raw_sample << 1u)
                          | static_cast<std::uint32_t>((byte >> bit_in_byte) & 1u);
                      }
                    expanded->push_back(decode_sample(comp, raw_sample));
                    bit_offset += static_cast<std::size_t>(bits_per_component);
                  }
              }
          }

        pixel_data = std::move(expanded);
        pixel_shape = {h, w, ncomps};
        channels = ncomps;

        LOG_S(INFO) << "bitmap: unpacked sub-byte decoded_stream_data"
                    << " for xobject_key=" << image.xobject_key
                    << " width=" << w
                    << " height=" << h
                    << " channels=" << ncomps
                    << " bpc=" << bits_per_component
                    << " row_stride=" << row_stride
                    << " output_size=" << pixel_data->size();
        return true;
      };

    if(image.image_mask)
      {
        fmt = PIXEL_FORMAT_GRAY; channels = 1;
      }
    else if(image.color_space == "/DeviceGray")
      {
        fmt = PIXEL_FORMAT_GRAY; channels = 1;
      }
    else if(image.color_space == "/DeviceRGB")
      {
        fmt = PIXEL_FORMAT_RGB; channels = 3;
      }
    else if(image.color_space == "/DeviceCMYK")
      {
        fmt = PIXEL_FORMAT_CMYK; channels = 4;
      }
    else if(image.color_space.find("/ICCBased") != std::string::npos
            and image.icc_components > 0)
      {
        LOG_S(INFO) << "bitmap: ICCBased color space with N=" << image.icc_components
                    << " for xobject_key=" << image.xobject_key;
        if(image.icc_components == 1)
          {
            LOG_S(INFO) << "bitmap: treating ICCBased N=1 as DeviceGray";
            fmt = PIXEL_FORMAT_GRAY; channels = 1;
          }
        else if(image.icc_components == 3)
          {
            LOG_S(INFO) << "bitmap: treating ICCBased N=3 as DeviceRGB";
            fmt = PIXEL_FORMAT_RGB; channels = 3;
          }
        else if(image.icc_components == 4)
          {
            LOG_S(INFO) << "bitmap: treating ICCBased N=4 as DeviceCMYK";
            fmt = PIXEL_FORMAT_CMYK; channels = 4;
          }
        else
          {
            LOG_S(WARNING) << "bitmap: ICCBased with unsupported N=" << image.icc_components
                           << " for xobject_key=" << image.xobject_key;
          }
      }
    else if(image.tint_colorspace and image.tint_components > 0)
      {
        // /Separation and /DeviceN samples are tints. They are loaded at their
        // own component count and turned into RGB once the pixels are in hand,
        // because only the tint transform knows what colour a tint is.
        LOG_S(INFO) << "bitmap: tint color space with "
                    << image.tint_components << " colorant(s)"
                    << " for xobject_key=" << image.xobject_key;

        fmt = PIXEL_FORMAT_RGB;
        channels = image.tint_components;
      }
    else if(image.device_n_components > 0)
      {
        // A tint space with no usable tint transform: the colorant count is
        // all there is to go on, so the tints are read as device components.
        // /Separation reaches this too, which is why the colour-space name is
        // not part of the test.
        LOG_S(INFO) << "bitmap: tint color space read as N=" << image.device_n_components
                    << " device component(s)"
                    << " for xobject_key=" << image.xobject_key;
        if(image.device_n_components == 1)
          {
            fmt = PIXEL_FORMAT_GRAY; channels = 1;
          }
        else if(image.device_n_components == 3)
          {
            fmt = PIXEL_FORMAT_RGB; channels = 3;
          }
        else if(image.device_n_components == 4)
          {
            fmt = PIXEL_FORMAT_CMYK; channels = 4;
          }
        else
          {
            LOG_S(WARNING) << "bitmap: DeviceN with unsupported N="
                           << image.device_n_components
                           << " for xobject_key=" << image.xobject_key;
          }
      }
    else if(image.indexed_palette and not image.indexed_palette->empty())
      {
        // /Indexed: expand palette indices into base color space pixels.
        // Base color space channels determine the output format.
        int ncomps = 0;
        if(image.indexed_base_cs == "/DeviceGray")
          {
            fmt = PIXEL_FORMAT_GRAY; ncomps = 1;
          }
        else if(image.indexed_base_cs == "/DeviceRGB")
          {
            fmt = PIXEL_FORMAT_RGB; ncomps = 3;
          }
        else if(image.indexed_base_cs == "/DeviceCMYK")
          {
            fmt = PIXEL_FORMAT_CMYK; ncomps = 4;
          }
        else
          {
            LOG_S(WARNING) << "bitmap: Indexed with unsupported base color space '"
                           << image.indexed_base_cs
                           << "' for xobject_key=" << image.xobject_key;
          }

        channels = ncomps;

        if(ncomps > 0 and image.decoded_stream_data and image.decoded_stream_data->getSize() > 0)
          {
            const int w = image.image_width;
            const int h = image.image_height;

            // Below 8 bits per component the samples are packed several to a
            // byte, and an /Indexed sample is one palette index. They have to
            // be unpacked to one index per pixel before the palette is
            // applied: reading the packed bytes as indices yields a fraction
            // of the pixels, and the short buffer is then dropped for a
            // placeholder rather than drawn.
            std::shared_ptr<std::vector<uint8_t> > unpacked_indices;
            if(image.bits_per_component > 0 and image.bits_per_component < 8 and
               unpack_subbyte_samples_to_u8(image.decoded_stream_data,
                                            w, h, 1,
                                            image.bits_per_component,
                                            image.decode_array))
              {
                unpacked_indices = pixel_data;
              }

            const auto* indices =
              unpacked_indices ? unpacked_indices->data()
                               : reinterpret_cast<const uint8_t*>(
                                   image.decoded_stream_data->getBuffer());
            const size_t n_indices =
              unpacked_indices ? unpacked_indices->size()
                               : image.decoded_stream_data->getSize();

            if(expand_indexed_samples(ncomps, indices, n_indices, w, h))
              {
                channels = ncomps;
                LOG_S(INFO) << "bitmap: expanded Indexed palette for xobject_key="
                            << image.xobject_key
                            << " (" << n_indices << " indices -> "
                            << pixel_data->size() << " bytes, ncomps=" << ncomps << ")";
              }
          }
        else if(ncomps > 0)
          {
            LOG_S(WARNING) << "bitmap: Indexed color space but no decoded_stream_data "
                           << "for xobject_key=" << image.xobject_key;
          }
      }
    else
      {
        LOG_S(WARNING) << "bitmap: unsupported color space '" << image.color_space
                       << "' for xobject_key=" << image.xobject_key;
      }

    if (channels > 0 and not pixel_data)
      {
        // Pick the best source of raw pixel bytes.
        //
        // Priority:
        //   1. decoded_stream_data — QPDF has already fully decoded the stream
        //      (available for /FlateDecode and some /DCTDecode cases).
        //   2. an image codec — /DCTDecode, /JPXDecode, /CCITTFaxDecode or
        //      /JBIG2Decode — decoded here from codec_stream_data, which holds
        //      the codec's own bytes with anything wrapped around them (e.g.
        //      /ASCII85Decode) already undone.
        //   3. raw_stream_data with no filter — the stream is already raw pixels.

        const bool has_dct = std::find(image.filters.begin(), image.filters.end(),
                                       "/DCTDecode") != image.filters.end();
        const bool has_flate = std::find(image.filters.begin(), image.filters.end(),
                                         "/FlateDecode") != image.filters.end();
        const bool has_jpx = std::find(image.filters.begin(), image.filters.end(),
                                       "/JPXDecode") != image.filters.end();

        const auto codec_data = image.get_codec_stream_data();

        if (image.decoded_stream_data and image.decoded_stream_data->getSize() > 0)
          {
            const int w           = image.image_width;
            const int h           = image.image_height;
            const auto src        = image.decoded_stream_data;

            if(image.bits_per_component > 0 and image.bits_per_component < 8)
              {
                // An /Indexed pixel is a single palette index whatever the
                // base space is; unpacking it with the base space's component
                // count reads several indices per pixel and runs off the end
                // of the row, leaving a buffer too small to draw.
                const int unpack_components =
                  (image.indexed_palette and not image.indexed_palette->empty())
                    ? 1 : channels;

                if(not unpack_subbyte_samples_to_u8(src,
                                                    w,
                                                    h,
                                                    unpack_components,
                                                    image.bits_per_component,
                                                    image.decode_array))
                  {
                    LOG_S(WARNING) << "bitmap: failed to unpack sub-byte decoded_stream_data "
                                   << "for xobject_key=" << image.xobject_key;
                  }
              }
            else
              {
                const size_t expected = static_cast<size_t>(w) * h * channels;
                if (src->getSize() >= expected)
                  {
                    const auto* raw = reinterpret_cast<const uint8_t*>(src->getBuffer());
                    pixel_data  = std::make_shared<std::vector<uint8_t>>(raw, raw + expected);
                    apply_decode_to_u8_samples(pixel_data, channels);
                    pixel_shape = {h, w, channels};
                  }
                else
                  {
                    LOG_S(WARNING) << "bitmap: decoded_stream_data too small ("
                                   << src->getSize() << " < " << expected
                                   << ") for xobject_key=" << image.xobject_key;
                  }
              }
          }
        else if (has_dct and codec_data and codec_data->getSize() > 0)
          {
            LOG_S(INFO) << "bitmap: decoded_stream_data unavailable for /DCTDecode image, "
                        << "decoding JPEG via libjpeg "
                        << "for xobject_key=" << image.xobject_key;

            jpeg::ColorSpace cs = jpeg::to_color_space(image.color_space);
            if (cs == jpeg::ColorSpace::Unknown and image.icc_components > 0)
              {
                cs = jpeg::icc_n_to_color_space(image.icc_components);
              }

            jpeg::jpeg_parameters params;
            params.color_space = cs;
            params.width       = image.image_width;
            params.height      = image.image_height;
            params.decode      = image.decode_array;
            params.has_decode  = image.decode_present and not image.decode_array.empty();
            params.scale_denom = 1 << decode_reduction_shift;

            LOG_S(INFO) << "bitmap: JPEG fallback parameters"
                        << " xobject_key=" << image.xobject_key
                        << " declared_cs=" << image.color_space
                        << " icc_components=" << image.icc_components
                        << " requested_cs=" << jpeg::color_space_name(cs)
                        << " size=" << params.width << "x" << params.height
                        << " decode_len=" << params.decode.size();

            detail::image_phase_timer codec_phase(&detail::image_phase_seconds::samples_jpeg);
            auto decoded = jpeg::decode_pdf_jpeg_stream_to_raw_pixels(
                reinterpret_cast<unsigned char const*>(codec_data->getBuffer()),
                static_cast<std::size_t>(codec_data->getSize()),
                has_flate,
                params);

            if (not decoded.empty())
              {
                const int w = decoded.width  > 0 ? decoded.width  : image.image_width;
                const int h = decoded.height > 0 ? decoded.height : image.image_height;
                const int decoded_channels = decoded.components;
                pixel_data  = std::make_shared<std::vector<uint8_t>>(std::move(decoded.pixels));
                pixel_shape = {h, w, decoded_channels};
                channels    = decoded_channels;

                if(decoded_channels == 1)
                  {
                    fmt = PIXEL_FORMAT_GRAY;
                  }
                else if(decoded_channels == 3)
                  {
                    fmt = PIXEL_FORMAT_RGB;
                  }
                else if(decoded_channels == 4)
                  {
                    fmt = PIXEL_FORMAT_CMYK;

                    // Which way to read the four bytes is not in the JPEG:
                    // libjpeg's CMYK and YCCK paths both return whatever
                    // convention the encoder put in, and the corpus has Adobe
                    // APP14 files with transform 2 in both polarities, so the
                    // marker cannot decide it either.
                    //
                    // What decides it is the image dictionary. A /DeviceCMYK
                    // image is fully specified: its samples are ink amounts
                    // mapped by /Decode, which defaults to [0 1 0 1 0 1 0 1]
                    // (ISO 32000-1, 8.9.5.2), and a conforming file that stored
                    // Adobe's inverted ink says so with [1 0 1 0 1 0 1 0].
                    // Reading those files as inverted turned a page with almost
                    // no ink solid black.
                    //
                    // Only when the dictionary contradicts its own data -- a
                    // three-component /ColorSpace over a four-component JPEG,
                    // which 8.9.5.1 does not allow -- is there nothing left to
                    // trust. Then the APP14 marker is the only statement about
                    // the samples on offer, and Adobe's convention is that they
                    // hold 255 minus the ink. This is a deliberate deviation:
                    // the standard has nothing to say about a file that already
                    // broke it.
                    const bool dictionary_says_cmyk = (cs == jpeg::ColorSpace::CMYK);
                    // The JPEG decoder already applied /Decode. For a
                    // declared CMYK space its output is always process ink.
                    // In the fallback for a mismatched declaration, /Decode
                    // can flip the polarity inferred from the JPEG marker.
                    const bool decode_inverts =
                      image.decode_present
                      and has_default_adobe_cmyk_decode(image.decode_array);

                    const bool read_inverted =
                      not dictionary_says_cmyk and (decoded.adobe_marker != decode_inverts);
                    cmyk_conv = read_inverted
                      ? CMYK_CONVENTION_ADOBE_INVERTED
                      : CMYK_CONVENTION_PROCESS;

                    LOG_S(INFO) << "bitmap: CMYK JPEG convention"
                                << " for xobject_key=" << image.xobject_key
                                << " declared_cs=" << image.color_space
                                << " adobe_marker=" << (decoded.adobe_marker ? "true" : "false")
                                << " decode_inverts=" << (decode_inverts ? "true" : "false")
                                << " -> " << (cmyk_conv == CMYK_CONVENTION_ADOBE_INVERTED
                                              ? "adobe-inverted" : "process");
                  }
                else
                  {
                    fmt = PIXEL_FORMAT_UNKNOWN;
                  }

                LOG_S(INFO) << "bitmap: libjpeg decode succeeded "
                            << "for xobject_key=" << image.xobject_key
                            << " actual_cs=" << jpeg::color_space_name(decoded.color_space)
                            << " actual_shape=" << h << "x" << w << "x" << decoded_channels;
              }
            else
              {
                LOG_S(WARNING) << "bitmap: libjpeg decode failed "
                               << "for xobject_key=" << image.xobject_key;
              }
          }
        else if (has_jpx and codec_data and codec_data->getSize() > 0)
          {
            LOG_S(INFO) << "bitmap: decoded_stream_data unavailable for /JPXDecode image, "
                        << "decoding JPEG2000 via OpenJPEG "
                        << "for xobject_key=" << image.xobject_key;

            detail::image_phase_timer codec_phase(&detail::image_phase_seconds::samples_jpx);
            auto decoded = jpx::decode_jpx_to_raw_pixels(
                reinterpret_cast<uint8_t const*>(codec_data->getBuffer()),
                static_cast<std::size_t>(codec_data->getSize()),
                static_cast<unsigned int>(decode_reduction_shift));

            if(not decoded.empty())
              {
                if(image.indexed_palette and not image.indexed_palette->empty())
                  {
                    LOG_S(INFO) << "bitmap: Indexed JPX fallback metadata "
                                << "xobject_key=" << image.xobject_key
                                << " base_cs=" << image.indexed_base_cs
                                << " expected_components=" << channels
                                << " palette_bytes=" << image.indexed_palette->size()
                                << " decoded_components=" << decoded.components;

                    if(decoded.components == 1
                       and expand_indexed_samples(channels,
                                                  decoded.pixels.data(),
                                                  decoded.pixels.size(),
                                                  decoded.width,
                                                  decoded.height))
                      {
                        LOG_S(INFO) << "bitmap: OpenJPEG decode succeeded for Indexed image "
                                    << "xobject_key=" << image.xobject_key
                                    << " actual_shape=" << decoded.height << "x"
                                    << decoded.width << "x" << decoded.components
                                    << " expanded_shape=" << pixel_shape[0] << "x"
                                    << pixel_shape[1] << "x" << pixel_shape[2];
                      }
                    else if(decoded.components == channels)
                      {
                        pixel_data = std::make_shared<std::vector<uint8_t>>(std::move(decoded.pixels));
                        pixel_shape = {decoded.height, decoded.width, decoded.components};

                        LOG_S(INFO) << "bitmap: OpenJPEG returned already-expanded pixels "
                                    << "for Indexed image xobject_key=" << image.xobject_key
                                    << " actual_cs=" << jpeg::color_space_name(decoded.color_space)
                                    << " actual_shape=" << decoded.height << "x"
                                    << decoded.width << "x" << decoded.components;
                      }
                    else
                      {
                        LOG_S(WARNING) << "bitmap: OpenJPEG decode for Indexed image returned "
                                       << decoded.components
                                       << " components, expected 1, for xobject_key="
                                       << image.xobject_key;
                      }
                  }
                else
                  {
                    pixel_data = std::make_shared<std::vector<uint8_t>>(std::move(decoded.pixels));
                    apply_decode_to_u8_samples(pixel_data, decoded.components);
                    pixel_shape = {decoded.height, decoded.width, decoded.components};
                    channels = decoded.components;

                    if(decoded.components == 1)
                      {
                        fmt = PIXEL_FORMAT_GRAY;
                      }
                    else if(decoded.components == 3)
                      {
                        fmt = PIXEL_FORMAT_RGB;
                      }
                    else if(decoded.components == 4)
                      {
                        fmt = PIXEL_FORMAT_CMYK;
                        cmyk_conv = CMYK_CONVENTION_PROCESS;
                      }
                    else
                      {
                        fmt = PIXEL_FORMAT_UNKNOWN;
                      }

                    LOG_S(INFO) << "bitmap: OpenJPEG decode succeeded "
                                << "for xobject_key=" << image.xobject_key
                                << " actual_cs=" << jpeg::color_space_name(decoded.color_space)
                                << " actual_shape=" << decoded.height << "x"
                                << decoded.width << "x" << decoded.components;
                  }
              }
            else
              {
                LOG_S(WARNING) << "bitmap: OpenJPEG decode failed "
                               << "for xobject_key=" << image.xobject_key;
              }
          }
        else if (std::find(image.filters.begin(), image.filters.end(),
                           "/JBIG2Decode") != image.filters.end()
                 and ((codec_data and codec_data->getSize() > 0)
                      or (image.decoded_stream_data and image.decoded_stream_data->getSize() > 0)))
          {
            const int w = image.image_width;
            const int h = image.image_height;

            std::shared_ptr<Buffer> page_stream_data;
            const char*             page_stream_source = "none";
            if (image.decoded_stream_data and image.decoded_stream_data->getSize() > 0)
              {
                page_stream_data   = image.decoded_stream_data;
                page_stream_source = "decoded";
              }
            else if (codec_data and codec_data->getSize() > 0)
              {
                page_stream_data   = codec_data;
                page_stream_source = "encoded";
              }

            const auto* page_buf =
                reinterpret_cast<const uint8_t*>(page_stream_data->getBuffer());
            const std::size_t page_size = page_stream_data->getSize();

            const uint8_t*  globals_buf  = nullptr;
            std::size_t     globals_size = 0;
            if (image.jbig2_globals_data and image.jbig2_globals_data->getSize() > 0)
              {
                globals_buf  = reinterpret_cast<const uint8_t*>(
                    image.jbig2_globals_data->getBuffer());
                globals_size = image.jbig2_globals_data->getSize();
              }

            LOG_S(INFO) << "bitmap: /JBIG2Decode image is getting decoded"
                        << " for xobject_key=" << image.xobject_key
                        << " page_stream_source=" << page_stream_source
                        << " page_size=" << page_size
                        << " has_globals="
                        << ((image.jbig2_globals_data and image.jbig2_globals_data->getSize() > 0) ? "true" : "false")
                        << " width=" << image.image_width
                        << " height=" << image.image_height
                        << " bpc=" << image.bits_per_component
                        << " image_mask=" << (image.image_mask ? "true" : "false");

            detail::image_phase_timer codec_phase(&detail::image_phase_seconds::samples_jbig2);
            auto bits = jbig2_decode(
                {page_buf,    page_size},
                {globals_buf, globals_size},
                static_cast<uint32_t>(w),
                static_cast<uint32_t>(h));

            if (not bits.empty())
              {
                // Expand the packed 1bpp filter output to one 8-bit sample per
                // pixel. jbig2_decode() hands back bits in PDF convention —
                // 0 = black, 1 = white — because the vendored PDFium decoder
                // inverts JBIG2's native "1 is black" before returning (see
                // Decode() in jbig2_decoder.cpp). So the sample value under the
                // identity /Decode is the bit itself: 0 → 0.0 (black, and for an
                // /ImageMask the value that paints), 1 → 1.0.
                const uint32_t pitch = (static_cast<uint32_t>(w) + 7u) / 8u;
                auto expanded = std::make_shared<std::vector<uint8_t>>();
                expanded->reserve(static_cast<std::size_t>(w) * h);
                for (int row = 0; row < h; ++row)
                  {
                    for (int col = 0; col < w; ++col)
                      {
                        const uint8_t byte = bits[row * pitch + col / 8];
                        const bool    bit = ((byte >> (7 - (col % 8))) & 1u) != 0;
                        expanded->push_back(bit ? 0xFFu : 0x00u);
                      }
                  }

                fmt         = PIXEL_FORMAT_GRAY;
                pixel_data  = std::move(expanded);
                pixel_shape = {h, w, 1};

                // Apply the image dictionary's /Decode array on top of the
                // filter output (ISO 32000-1, 8.9.5.2), as every other pixel
                // path does. For an /ImageMask this is what flips which samples
                // paint: [0 1] paints on 0, [1 0] paints on 1.
                apply_decode_to_u8_samples(pixel_data, 1);

                LOG_S(INFO) << "bitmap: /JBIG2Decode decode succeeded"
                            << " for xobject_key=" << image.xobject_key
                            << " shape=" << h << "x" << w
                            << " pixel_data_size=" << pixel_data->size();
              }
            else
              {
                LOG_S(WARNING) << "bitmap: /JBIG2Decode decode failed"
                               << " for xobject_key=" << image.xobject_key;
              }
          }
        else if (std::find(image.filters.begin(), image.filters.end(),
                           "/CCITTFaxDecode") != image.filters.end()
                 and codec_data
                 and codec_data->getSize() > 0)
          {
            LOG_S(INFO) << "bitmap: decoded_stream_data unavailable for /CCITTFaxDecode image, "
                        << "decoding via built-in CCITT decoder "
                        << "for xobject_key=" << image.xobject_key;

            const int w = image.image_width;
            const int h = image.image_height;

            detail::image_phase_timer codec_phase(&detail::image_phase_seconds::samples_ccitt);
            auto decoded = ccitt::decode(
                reinterpret_cast<const uint8_t*>(codec_data->getBuffer()),
                static_cast<size_t>(codec_data->getSize()),
                w, h,
                image.ccitt_params);

            if(not decoded.empty())
              {
                // --- TEMPORARY DEBUG: save the raw decoded pixels as a PNG ---
		bool export_to_png_for_debug = false; // should always be false in production!!
		if(export_to_png_for_debug)
  {
    // Strip the leading '/' that PDF keys always carry (e.g. "/Im0" → "Im0").
    std::string tmp_name = image.xobject_key;
    if(not tmp_name.empty() and tmp_name[0] == '/')
      {
			tmp_name = tmp_name.substr(1);
      }
    std::string dbg_path = "./tmp/ccitt_debug_" + tmp_name + ".png";

    LOG_S(WARNING) << "saving PNG image at: " << dbg_path;
    ccitt::save_debug_png(decoded, w, h, dbg_path);
  }

                if(image.indexed_palette and not image.indexed_palette->empty())
                  {
                    // ccitt::decode() returns display-oriented 8-bit bilevel
                    // grayscale samples. For an /Indexed image those bytes are
                    // not RGB pixels; they need to become palette indices first.
                    auto indices = std::make_shared<std::vector<uint8_t>>();
                    indices->reserve(decoded.size());
                    for(auto sample : decoded)
                      {
                        indices->push_back(sample < 128u ? 0u : 1u);
                      }

                    if(expand_indexed_samples(channels,
                                              indices->data(),
                                              indices->size(),
                                              w,
                                              h))
                      {
                        LOG_S(INFO) << "bitmap: expanded CCITT Indexed palette "
                                    << "for xobject_key=" << image.xobject_key
                                    << " (" << indices->size() << " indices -> "
                                    << pixel_data->size() << " bytes, ncomps="
                                    << channels << ")";
                      }
                  }
                else
                  {
                    pixel_data  = std::make_shared<std::vector<uint8_t>>(std::move(decoded));
                    pixel_shape = {h, w, channels};

                    // ccitt::decode resolves /BlackIs1 and returns one 8-bit sample
                    // per pixel, i.e. the filter's output bit widened under the
                    // identity /Decode. The image dictionary's own /Decode array
                    // (ISO 32000-1, 8.9.5.2) still has to be applied on top, exactly
                    // as the unpack_subbyte path does for a QPDF-decoded stream.
                    // /CCITTFaxDecode images routinely carry [1 0], which inverts
                    // the image -- and for an /ImageMask flips which samples paint.
                    apply_decode_to_u8_samples(pixel_data, channels);
                  }
              }
            else
              {
                LOG_S(WARNING) << "bitmap: CCITT decode failed "
                               << "for xobject_key=" << image.xobject_key;
              }
          }
        else if (image.filters.empty() and image.raw_stream_data and image.raw_stream_data->getSize() > 0)
          {
            LOG_S(WARNING) << "bitmap: decoded_stream_data unavailable, "
                           << "falling back to raw_stream_data (no filter) "
                           << "for xobject_key=" << image.xobject_key;

            const int w           = image.image_width;
            const int h           = image.image_height;
            const size_t expected = static_cast<size_t>(w) * h * channels;
            const auto src        = image.raw_stream_data;

            if (src->getSize() >= expected)
              {
                const auto* raw = reinterpret_cast<const uint8_t*>(src->getBuffer());
                pixel_data  = std::make_shared<std::vector<uint8_t>>(raw, raw + expected);
                pixel_shape = {h, w, channels};
              }
            else
              {
                LOG_S(WARNING) << "bitmap: raw_stream_data too small ("
                               << src->getSize() << " < " << expected
                               << ") for xobject_key=" << image.xobject_key;
              }
          }
        else
          {
            LOG_S(WARNING) << "bitmap: no usable pixel data "
                           << "for xobject_key=" << image.xobject_key;
          }
      }

    // Tints become colour here, once the samples exist: one tint tuple per
    // pixel goes through the tint transform into the alternate space and out
    // as RGB. A single colorant -- which is what /Separation always is, and
    // most /DeviceN images in practice -- has only 256 possible tints, so it
    // goes through a lookup table instead of the transform per pixel.
    if(image.tint_colorspace and image.tint_components > 0
       and pixel_data and pixel_shape[2] == image.tint_components)
      {
        const int n = image.tint_components;
        const std::size_t pixels = pixel_data->size() / static_cast<std::size_t>(n);

        auto rgb_data = std::make_shared<std::vector<uint8_t>>(pixels * 3u, 0u);

        std::vector<std::array<int, 3>> lut;
        if(n == 1)
          {
            lut.resize(256);
            for(int v = 0; v < 256; v++)
              {
                if(not image.tint_colorspace->map_to_rgb({v / 255.0}, lut[v]))
                  {
                    lut[v] = {0, 0, 0};
                  }
              }
          }

        std::vector<double> tints(static_cast<std::size_t>(n), 0.0);
        std::array<int, 3> rgb = {0, 0, 0};

        for(std::size_t p = 0; p < pixels; p++)
          {
            if(n == 1)
              {
                rgb = lut[(*pixel_data)[p]];
              }
            else
              {
                for(int d = 0; d < n; d++)
                  {
                    tints[static_cast<std::size_t>(d)] =
                      (*pixel_data)[p * static_cast<std::size_t>(n) + d] / 255.0;
                  }

                if(not image.tint_colorspace->map_to_rgb(tints, rgb))
                  {
                    rgb = {0, 0, 0};
                  }
              }

            (*rgb_data)[p * 3u + 0u] = static_cast<uint8_t>(rgb[0]);
            (*rgb_data)[p * 3u + 1u] = static_cast<uint8_t>(rgb[1]);
            (*rgb_data)[p * 3u + 2u] = static_cast<uint8_t>(rgb[2]);
          }

        pixel_data = std::move(rgb_data);
        pixel_shape[2] = 3;
        channels = 3;
        fmt = PIXEL_FORMAT_RGB;
        cmyk_conv = CMYK_CONVENTION_UNKNOWN;

        LOG_S(INFO) << "bitmap: converted " << pixels << " tint sample(s) to RGB"
                    << " for xobject_key=" << image.xobject_key;
      }

    // The soft mask may have been resolved onto a finer grid than the colour
    // plane (see init_soft_mask_data). Compositing needs both on one grid, so
    // upsample the colour to match; nearest-neighbour mirrors how the mask
    // itself is resampled, and is exact for the flat swatches this affects.
    if(pixel_data
       and pixel_shape.size() == 3
       and image.soft_mask_data
       and image.soft_mask_width > pixel_shape[1]
       and image.soft_mask_height > pixel_shape[0])
      {
        detail::image_phase_timer phase(&detail::image_phase_seconds::soft_mask);

        const int src_h = pixel_shape[0];
        const int src_w = pixel_shape[1];
        const int ncomp = pixel_shape[2];
        const int dst_w = image.soft_mask_width;
        const int dst_h = image.soft_mask_height;

        if(src_h > 0 and src_w > 0 and ncomp > 0
           and pixel_data->size() >= static_cast<size_t>(src_h) * src_w * ncomp)
          {
            auto scaled = std::make_shared<std::vector<uint8_t>>();
            scaled->resize(static_cast<size_t>(dst_w) * dst_h * ncomp);

            for(int row = 0; row < dst_h; ++row)
              {
                const size_t src_row = (static_cast<size_t>(row) * src_h) / dst_h;
                for(int col = 0; col < dst_w; ++col)
                  {
                    const size_t src_col = (static_cast<size_t>(col) * src_w) / dst_w;
                    const size_t si = (src_row * src_w + src_col) * ncomp;
                    const size_t di = (static_cast<size_t>(row) * dst_w + col) * ncomp;
                    for(int c = 0; c < ncomp; ++c)
                      {
                        (*scaled)[di + c] = (*pixel_data)[si + c];
                      }
                  }
              }

            LOG_S(INFO) << "bitmap: upsampled colour plane to the soft-mask grid "
                        << "for xobject_key=" << image.xobject_key
                        << " " << src_w << "x" << src_h
                        << " -> " << dst_w << "x" << dst_h;

            pixel_data  = std::move(scaled);
            pixel_shape = {dst_h, dst_w, ncomp};
          }
      }

    return {std::move(pixel_data), pixel_shape, fmt, cmyk_conv};
  }

}

#endif
