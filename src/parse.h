//-*-C++-*-
// SPDX-License-Identifier: MIT

// std libraries
#include <set>
#include <map>
#include <mutex>
#include <iomanip>
#include <vector>
#include <assert.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <memory>
#include <regex>
#include <fstream>
#include <iostream>
#include <cmath>

#ifdef _WIN32
#include <share.h> // to define _SH_DENYNO for loguru
//#define _SH_DENYNO
#endif

// specific libraries
// NOTE: json.hpp must be included *before* cxxopts.hpp.
// See https://github.com/docling-project/docling-parse/pull/248 for details.
#include <nlohmann/json.hpp>
#include <cxxopts.hpp>

#define LOGURU_WITH_STREAMS 1
#include <loguru.hpp>

//#include <utf8/utf8.h>
#include <utf8.h>

#define POINTERHOLDER_TRANSITION 0 // eliminate warnings from QPDF
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/Buffer.hh>

// code to locate pdf-resources (eg fonts)
#include <parse/utils/utf8_path.h>
#include <resources.h>

// third-party includes
// #include <third_party/pdfium_jbig2.h>

// specifics of parser
#include <parse/enums.h>
#include <parse/config.h>

#include <parse/utils.h>
#include <parse/utils/pdf_timings.h>
#include <parse/utils/color/device_cmyk.h>

#include <parse/qpdf/to_json.h>
#include <parse/qpdf/object.h>
#include <parse/qpdf/annots.h>
#include <parse/qpdf/stream_instruction.h>
#include <parse/qpdf/stream_decoder.h>

// pdf-resource names and the primary template, ahead of the page items: a
// decoded image carries the /ColorSpace resource it was sampled in
#include <parse/pdf_resource.h>

// page-item
#include <parse/page_item.h>
#include <parse/page_items/page_dimension.h>
#include <parse/page_items/page_cell.h>
#include <parse/page_items/page_cells.h>
#include <parse/page_items/page_shape.h>
#include <parse/page_items/page_shapes.h>
#include <parse/page_items/page_image.h>
#include <parse/page_items/page_images.h>
#include <parse/page_items/page_widget.h>
#include <parse/page_items/page_widgets.h>
#include <parse/page_items/page_hyperlink.h>
#include <parse/page_items/page_hyperlinks.h>
#include <parse/page_items/render_instructions.h>
#include <parse/page_items/soft_mask_instruction.h>

// the outline and the structure tree resolve their pages against the page geometry, so they come
// after the page items rather than next to the other qpdf extractors
#include <parse/qpdf/outline.h>
#include <parse/qpdf/structure.h>

// pdf-resource
#include <parse/pdf_resources/page_font/glyphs.h>
#include <parse/pdf_resources/page_font/builtin_encoding.h>
#include <parse/pdf_resources/page_font/font_cid.h>
#include <parse/pdf_resources/page_font/font_cids.h>
#include <parse/pdf_resources/page_font/encoding.h>
#include <parse/pdf_resources/page_font/encodings.h>
#include <parse/pdf_resources/page_font/base_font.h>
#include <parse/pdf_resources/page_font/base_fonts.h>
#include <parse/pdf_resources/page_font/cmap_value.h>
#include <parse/pdf_resources/page_font/cmap.h>
#include <parse/pdf_resources/page_font/embedded_font_program.h>

#include <parse/pdf_resources/page_font.h>
#include <parse/pdf_resources/page_fonts.h>

// pdf_function carries the colour ramp of a shading, the tint transform of a
// /Separation or /DeviceN colour space and the transfer function of a soft
// mask, so it comes before the resources that hold those
#include <parse/pdf_resources/pdf_function.h>

#include <parse/pdf_resources/page_grph.h>
#include <parse/pdf_resources/page_grphs.h>

#include <parse/pdf_resources/page_colorspace.h>
#include <parse/pdf_resources/page_colorspaces.h>

#include <parse/pdf_resources/page_shading.h>
#include <parse/pdf_resources/page_shadings.h>
#include <parse/pdf_resources/page_pattern.h>
#include <parse/pdf_resources/page_patterns.h>

#include <parse/pdf_resources/page_xobject_image.h>
#include <parse/pdf_resources/page_xobject_form.h>
#include <parse/pdf_resources/page_xobject_postscript.h>
#include <parse/pdf_resources/page_xobjects.h>

#include <parse/pdf_sanitator.h>
#include <parse/page_item_sanitator.h>
#include <parse/pdf_sanitators/constants.h>
#include <parse/page_item_sanitators/shapes.h>
#include <parse/page_item_sanitators/cells.h>
#include <parse/page_item_sanitators/page_dimension.h>

#include <parse/pdf_state.h>
#include <parse/pdf_states/grph.h>
#include <parse/pdf_states/shape.h>
#include <parse/pdf_states/text.h>
#include <parse/pdf_states/bitmap.h>
#include <parse/pdf_states/global.h>

#include <parse/pdf_decoder.h>
#include <parse/pdf_decoders/stream_enums.h>
#include <parse/pdf_decoders/text_visibility_tracker.h>
#include <parse/pdf_decoders/stream.h>
#include <parse/pdf_decoders/page.h>
#include <parse/pdf_decoders/document.h>

#include <parse/parser.h>
