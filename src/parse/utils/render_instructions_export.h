//-*-C++-*-

// SPDX-License-Identifier: MIT

#ifndef PDF_RENDER_INSTRUCTIONS_EXPORT_H
#define PDF_RENDER_INSTRUCTIONS_EXPORT_H

// The render-instruction and bitmap-artifact exports of a decoded page, the diagnostic shapes the
// render references are written in (5b.1, L158). Moved here from the pybind11 module's visitors so it
// and the private C entry share one implementation; ordered_json keeps the visitors' key order.
// For translation units that include <parse.h> (the codecs, loguru).

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pdflib
{
  // The bitmap artifacts of a page: one row per bitmap instruction, whose "raw_data" and
  // "encoded_data" are null; their bytes are raw[i] (null: none) and encoded[i].
  struct bitmap_artifact_export
  {
    nlohmann::ordered_json rows = nlohmann::ordered_json::array();
    std::vector<std::shared_ptr<std::vector<uint8_t>>> raw;
    std::vector<std::vector<uint8_t>> encoded;
  };

  namespace render_export_detail
  {
    inline const char* pixel_format_name(pixel_format fmt)
    {
      switch(fmt)
        {
        case PIXEL_FORMAT_GRAY: return "gray";
        case PIXEL_FORMAT_RGB: return "rgb";
        case PIXEL_FORMAT_CMYK: return "cmyk";
        default: return "unknown";
        }
    }

    inline const char* instruction_name(RENDER_INSTRUCTION_NAME name)
    {
      switch(name)
        {
        case SIZE_INSTRUCTION: return "size";
        case TEXT_RENDER_INSTRUCTION: return "text";
        case TEXT_WIDGET_RENDER_INSTRUCTION: return "widget";
        case BITMAP_RENDER_INSTRUCTION: return "bitmap";
        case SHAPE_RENDER_INSTRUCTION: return "shape";
        case SHADING_RENDER_INSTRUCTION: return "shading";
        default: return "unknown";
        }
    }

    template<typename I>
    nlohmann::ordered_json quad_of(const I& instr)
    {
      nlohmann::ordered_json quad;
      quad["r_x0"] = instr.get_r_x0();
      quad["r_y0"] = instr.get_r_y0();
      quad["r_x1"] = instr.get_r_x1();
      quad["r_y1"] = instr.get_r_y1();
      quad["r_x2"] = instr.get_r_x2();
      quad["r_y2"] = instr.get_r_y2();
      quad["r_x3"] = instr.get_r_x3();
      quad["r_y3"] = instr.get_r_y3();
      return quad;
    }

    struct render_instruction_visitor
    {
      nlohmann::ordered_json root = {{"instructions", nlohmann::ordered_json::array()}};

      void append(nlohmann::ordered_json row) { root["instructions"].push_back(std::move(row)); }

      void set_size(size_instruction& instr)
      {
        nlohmann::ordered_json size;
        size["type"] = instruction_name(SIZE_INSTRUCTION);
        size["media_bbox"] = instr.media_bbox;
        size["crop_bbox"] = instr.crop_bbox;
        size["angle"] = instr.angle;
        root["size_instruction"] = std::move(size);
      }

      void render_text(text_instruction& instr)
      {
        nlohmann::ordered_json row;
        row["type"] = instruction_name(TEXT_RENDER_INSTRUCTION);
        row["text"] = instr.get_text();
        row["font_enc"] = instr.get_font_enc();
        row["font_key"] = instr.get_font_key();
        row["font_name"] = instr.get_font_name();
        row["encoding_name"] = instr.get_encoding_name();
        row["base_font"] = instr.get_base_font();
        row["font_size"] = instr.get_font_size();
        row["font_ascent_norm"] = instr.get_font_ascent_norm();
        row["font_descent_norm"] = instr.get_font_descent_norm();
        row["base_x0"] = instr.get_base_x0();
        row["base_y0"] = instr.get_base_y0();
        row["char_code"] = instr.get_char_code();
        row["glyph_name"] = instr.get_glyph_name();
        // Embedded font metadata only — never the raw font bytes.
        row["has_embedded_font"] = instr.has_embedded_font();
        if(instr.has_embedded_font())
          {
            const auto& blob = instr.get_embedded_font();
            nlohmann::ordered_json embedded;
            embedded["source_key"] = blob->get_source_key();
            embedded["format"] = to_string(blob->get_format());
            embedded["byte_size"] = blob->byte_size();
            embedded["cache_key"] = blob->get_cache_key();
            embedded["is_cid_font"] = blob->get_is_cid_font();
            embedded["cid_to_gid_identity"] = blob->get_cid_to_gid_identity();
            row["embedded_font"] = std::move(embedded);
          }
        row["quad"] = quad_of(instr);
        append(std::move(row));
      }

      void render_widget(text_widget_instruction& instr)
      {
        nlohmann::ordered_json row;
        row["type"] = instruction_name(TEXT_WIDGET_RENDER_INSTRUCTION);
        row["text"] = instr.get_text();
        row["bbox"] = std::array<double, 4>{instr.get_x0(), instr.get_y0(), instr.get_x1(), instr.get_y1()};
        row["quad"] = quad_of(instr);
        append(std::move(row));
      }

      void render_bitmap(bitmap_instruction& instr)
      {
        nlohmann::ordered_json row;
        row["type"] = instruction_name(BITMAP_RENDER_INSTRUCTION);
        row["xobject_key"] = instr.get_key();
        row["source"] = to_string(instr.get_source());
        row["shape"] = instr.get_shape();
        row["pixel_format"] = pixel_format_name(instr.get_pixel_format());
        row["image_mask"] = instr.is_image_mask();
        row["has_soft_mask"] = instr.has_alpha_data();
        row["rgb_filling"] = instr.get_rgb_filling();
        row["quad"] = quad_of(instr);
        append(std::move(row));
      }

      void render_shape(shape_instruction& instr)
      {
        nlohmann::ordered_json row;
        row["type"] = instruction_name(SHAPE_RENDER_INSTRUCTION);

        nlohmann::ordered_json subpaths = nlohmann::ordered_json::array();
        for(const auto& sp : instr.get_subpaths())
          {
            nlohmann::ordered_json sub;
            sub["x0"] = sp.get_x0();
            sub["y0"] = sp.get_y0();

            nlohmann::ordered_json ops = nlohmann::ordered_json::array();
            for(const auto op : sp.get_ops())
              {
                ops.push_back(static_cast<int>(op));
              }
            sub["ops"] = std::move(ops);
            sub["px"] = sp.get_px();
            sub["py"] = sp.get_py();

            sub["closing_type"] = static_cast<int>(sp.get_closing_type());
            sub["shape_type"] = static_cast<int>(sp.get_shape_type());
            subpaths.push_back(std::move(sub));
          }
        row["subpaths"] = std::move(subpaths);

        row["paint_mode"] = static_cast<int>(instr.get_paint_mode());
        row["fill_rule"] = static_cast<int>(instr.get_fill_rule());
        row["line_width"] = instr.get_line_width();
        row["line_cap"] = instr.get_line_cap();
        row["line_join"] = instr.get_line_join();
        row["miter_limit"] = instr.get_miter_limit();
        row["dash_array"] = instr.get_dash_array();
        row["dash_phase"] = instr.get_dash_phase();
        row["rgb_stroking"] = instr.get_rgb_stroking();
        row["rgb_filling"] = instr.get_rgb_filling();
        row["stroke_alpha"] = instr.get_stroke_alpha();
        row["fill_alpha"] = instr.get_fill_alpha();
        append(std::move(row));
      }

      void render_shading(shading_instruction& instr)
      {
        nlohmann::ordered_json row;
        row["type"] = instruction_name(SHADING_RENDER_INSTRUCTION);
        row["shading_key"] = instr.get_key();
        row["geometry"] = static_cast<int>(instr.get_geometry());
        row["coords"] = instr.get_coords();
        row["matrix"] = instr.get_matrix();
        row["extend_start"] = instr.get_extend_start();
        row["extend_end"] = instr.get_extend_end();
        row["fill_alpha"] = instr.get_fill_alpha();

        // The colour ramp is a fixed-resolution resampling; only its endpoints
        // and its length are stable enough to be worth exporting.
        nlohmann::ordered_json stops = nlohmann::ordered_json::array();
        for(const auto& stop : instr.get_stops())
          {
            nlohmann::ordered_json entry;
            entry["offset"] = stop.get_offset();
            entry["rgb"] = stop.get_rgb();
            stops.push_back(std::move(entry));
          }
        row["stops"] = std::move(stops);

        append(std::move(row));
      }
    };

    struct bitmap_artifact_visitor
    {
      bitmap_artifact_export out;
      int bitmap_index = 0;

      void set_size(size_instruction&) {}
      void render_text(text_instruction&) {}
      void render_widget(text_widget_instruction&) {}
      void render_shape(shape_instruction&) {}
      void render_shading(shading_instruction&) {}

      void render_bitmap(bitmap_instruction& instr)
      {
        ++bitmap_index;

        nlohmann::ordered_json row;
        row["index"] = bitmap_index;
        row["xobject_key"] = instr.get_key();
        row["source"] = to_string(instr.get_source());
        // The decode path the samples came out of, as the PDF spells it. It is
        // what says whether these bytes are reproducible: only /JPXDecode is
        // inverse-transformed in floating point, and only it can round a sample
        // differently on a different machine.
        row["filters"] = instr.get_filters();
        row["shape"] = instr.get_shape();
        row["pixel_format"] = pixel_format_name(instr.get_pixel_format());
        row["image_mask"] = instr.is_image_mask();
        row["has_soft_mask"] = instr.has_alpha_data();
        row["rgb_filling"] = instr.get_rgb_filling();
        row["quad"] = quad_of(instr);

        std::vector<uint8_t> encoded;
        std::string extension = ".bin";

        auto const& data = instr.get_data();
        auto const& alpha_data = instr.get_alpha_data();
        row["raw_data"] = nullptr; // the bytes: out.raw (null: none)

        if(instr.has_data())
          {
            auto const& shape = instr.get_shape();
            const int height = shape[0];
            const int width = shape[1];

            if(instr.get_pixel_format() == PIXEL_FORMAT_GRAY)
              {
                encoded = ccitt::encode_debug_png(*data, width, height);
                extension = ".png";
              }
            else if(instr.get_pixel_format() == PIXEL_FORMAT_RGB
                    or instr.get_pixel_format() == PIXEL_FORMAT_CMYK)
              {
                std::vector<uint8_t> composited;
                auto const* export_data = data.get();
                if(instr.get_pixel_format() == PIXEL_FORMAT_RGB
                   and instr.has_alpha_data()
                   and alpha_data->size() >= static_cast<size_t>(width) * height)
                  {
                    composited.resize(static_cast<size_t>(width) * height * 3);
                    for(int i = 0; i < width * height; ++i)
                      {
                        const uint8_t alpha = alpha_data->at(i);
                        for(int c = 0; c < 3; ++c)
                          {
                            const uint8_t src = data->at(static_cast<size_t>(i) * 3 + c);
                            composited[static_cast<size_t>(i) * 3 + c] =
                              static_cast<uint8_t>((static_cast<unsigned int>(src) * alpha
                                                    + 255u * (255u - alpha)) / 255u);
                          }
                      }
                    export_data = &composited;
                  }

                jpeg::jpeg_parameters params;
                params.width = width;
                params.height = height;
                params.bits_per_component = 8;
                params.color_space =
                  (instr.get_pixel_format() == PIXEL_FORMAT_RGB)
                  ? jpeg::ColorSpace::RGB
                  : jpeg::ColorSpace::CMYK;
                encoded = jpeg::write_jpeg_from_raw_pixels_to_memory(
                  reinterpret_cast<unsigned char const*>(export_data->data()),
                  export_data->size(),
                  params);
                extension = ".jpg";
              }

            if(encoded.empty())
              {
                encoded.assign(data->begin(), data->end());
                extension = ".bin";
              }
          }

        row["extension"] = extension;
        row["encoded_data"] = nullptr; // the bytes: out.encoded
        out.rows.push_back(std::move(row));
        out.raw.push_back(data);
        out.encoded.push_back(std::move(encoded));
      }
    };
  }

  // {"instructions": [...], "size_instruction": {...}} in decode order.
  template<typename instructions_type>
  nlohmann::ordered_json export_render_instructions(instructions_type& instructions)
  {
    render_export_detail::render_instruction_visitor visitor;
    instructions.iterate_over_instructions(visitor);
    return std::move(visitor.root);
  }

  // One row per bitmap instruction: the decoded samples (raw) and an inspectable encoding of them.
  template<typename instructions_type>
  bitmap_artifact_export export_bitmap_artifacts(instructions_type& instructions)
  {
    render_export_detail::bitmap_artifact_visitor visitor;
    instructions.iterate_over_instructions(visitor);
    return std::move(visitor.out);
  }
}

#endif
