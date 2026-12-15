/* SPDX-License-Identifier: MIT */

/* Private entries of libdocling_pdf (5b.1, L158): exported (dpdf_private_*, inside the dpdf_* export
 * list) but not part of the API. Unsupported diagnostics (docs/api/spec.md §1.6): no stability
 * promise, outside ABI 1 and the freeze baseline; they may change or go in any release. Not installed,
 * not read by bindgen; no C++ SDK or Rust wrapper. Owner: the docling-pdf maintainers; code area: the
 * render references and scripts/inspect_rendering.py. */

#ifndef DOCLING_PDF_PRIVATE_H
#define DOCLING_PDF_PRIVATE_H

#include <docling_pdf.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The render diagnostics of a renderable page, the shapes the render references are written in:
 * `instructions` is the legacy export_render_instructions_json as compact JSON text, `bitmaps` the
 * legacy export_bitmap_artifacts as a JSON array whose rows hold "raw_data": null and
 * "encoded_data": null; row i's bytes are buffers[2 i] (the decoded samples) and buffers[2 i + 1]
 * (their PNG/JPEG/raw encoding), so buffer_count is twice the rows. Built on the first call; owned by
 * the page and valid while it is retained. MISSING_CONTENT without renderable; INVALID_ARGUMENT (NULL);
 * text that is not UTF-8 is INTERNAL (the legacy export raised too). */
DPDF_API dpdf_status dpdf_private_page_render_export(const dpdf_page_t* page, dpdf_span_t* instructions,
                                                     dpdf_span_t* bitmaps, const dpdf_span_t** buffers,
                                                     int64_t* buffer_count, dpdf_error_t** err);

#ifdef __cplusplus
}
#endif

#endif
