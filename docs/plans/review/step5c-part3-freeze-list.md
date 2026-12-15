# Step 5c part 3 — the ABI 1 freeze list

Agent 6 of step 5c part 3 (L187 D2, L244 Q87–Q89, L245; master 3.2). The list of everything the C ABI declares,
each item in a class, for the API as it stands after Q84, Q85, IC1 and Q94 (header at `340c1ba`). The owner decides;
nothing here changes code. Sources: `include/docling_pdf.h` (ground truth), `src/capi/docling_pdf_private.h`,
`include/docling_pdf.hpp`, `docling_pdf/_native.pyi`, `rust/docling-pdf/src/`, `docs/api/spec.md`; the draft classes
are `review/step5c-part3-scoping.md` §5.1, with Q88's change.

## 0. Summary

**Classes** (L187, scoping §5): **core** — L187's parser and core edits (open, page, rotate, insert, remove, append,
write, encrypt) and the handles and reads they need; frozen. **shim** — a `compat.pypdf` call of the D2 list needs
it; frozen too, with tests (L187's exception). **prov.** — provisional: shipped and tested, but it may change after
the freeze. One private export is outside ABI 1 (spec §1.6, D6).

| Item | Count | core | shim | prov. | outside |
|---|---:|---:|---:|---:|---:|
| C functions (`DPDF_API` in `include/docling_pdf.h`) | 206 | 148 | 27 | 31 | — |
| private export (`src/capi/docling_pdf_private.h`) | 1 | — | — | — | 1 |
| public structs | 5 | 2 | 1 | 2 | — |
| opaque handle types | 13 | 13 | — | — | — |
| other typedefs (`int32_t` sets, `dpdf_log_fn`) | 10 | 3 | 2 | 5 | — |
| constant sets (164 `#define` constants) | 27 | 17 | 4 | 6 | — |
| macros (`DPDF_ABI_VERSION`, `DPDF_API`) | 2 | 2 | — | — | — |

The parser side (121 functions, `dpdf_abi_version` … `dpdf_document_info_release`) is all core: L187 freezes the
parser. The editor side (85 functions) is 27 core, 27 shim, 31 provisional.

**How the functions were counted:** the declarations in `include/docling_pdf.h` that start a line with `DPDF_API`
(206, each name once; `grep -c '^DPDF_API' include/docling_pdf.h`), and the one in
`src/capi/docling_pdf_private.h` (`dpdf_private_page_render_export`). The library exports `dpdf_*` and nothing else
(`src/capi/docling_pdf.map`, `check_exports`), so these 207 are the exported symbols.

**What changed since the scoping's inventory** (§5.1, 83 editor functions, 26 core, 25 shim, 32 prov.):

1. Scope: the inventory listed the editor only; this list holds every public function, struct, type and constant.
2. **Q88:** `dpdf_page_view_annotation_table` moves from prov. to core, with the parser's annotation table.
3. Two functions the inventory left out: `dpdf_text_release` and `dpdf_bytes_release`, which free what the editor's
   reads return. Drafted shim here (they serve shim reads); the owner has not seen them (Q102).
4. **Q84** (agents 7a, 7b): the eight editor value sets are typedef'd `int32_t` sets with numbered constants
   (`dpdf_page_layout`, `dpdf_page_mode`, `dpdf_label_style`, `dpdf_object_streams`, `dpdf_page_size_name`,
   `dpdf_colorspace`, `dpdf_standard_font`; the box reuses `DPDF_BOX_*` under `typedef int32_t dpdf_box`, also on
   `dpdf_page_box`, `dpdf_page_view_box` and `dpdf_request_set_page_boundary`). The parameters `layout_or_null`,
   `mode_or_null`, `style_or_null` and `page_size_name_or_null` are now `layout`, `mode`, `style` and
   `page_size_name` (`_NONE` = 0 is Python's None). `DPDF_FONT_*` is the 12 fonts the engine writes, not 14. Typed
   enums of the same names in C++, Python and Rust.
5. **IC1** (agent 8; Q96): `dpdf_editor_overlay_page` takes one `uint32_t flags` (`DPDF_OVERLAY_UNDER`, `_FIT`,
   `_CROP`, `_EXPAND`; 0 = over, every binding's default) in place of four booleans.
6. **Q85** (agent 8): `uint32_t struct_size` first in `dpdf_outline_item_t`, `dpdf_field_changes_t` and
   `dpdf_picture_t`; no struct changed size.
7. **Q86** (agent 10): the four JSON reads have spec tables (spec §5.1, §11); their keys are frozen with their class.
8. **Q94** (agents 8, 10): the four output value sets may gain values (spec §1.6).
9. **Q89**: `page_total` and `make_page_decoder` keep their names. **Q95**: C++ `PageResult::page()` and `error()`
   return a copy (C++ only; the C call is unchanged).
10. IPY1, IPY2, IPY4, IRS1 (agent 9a) changed binding signatures only; no C declaration changed.

The function count is 206 public + 1 private before and after part 3's changes (agents 7a, 8: no exported symbol
added or removed).

**Open points for the owner:** Q97 (may an input value set gain values within ABI 1?), Q98 (the output value sets
Q94 did not name), Q99 (may a table gain a field, a JSON read a key?), Q100 (which `TIMINGS` step names are frozen),
Q101 (how a provisional item is marked and may change), Q102 (the classes this list drafted that the owner has not
seen), Q103 (are error message texts frozen?). Section 7. **All answered** as recommended (Q97–Q100, Q102, Q103:
L252; Q101: L253); agent 12 landed them (spec §1.3, §1.6, §8.6, §11; the header; the binding docs).

## 1. What "frozen" means here

For a core or shim item, ABI 1 keeps, for as long as `DPDF_ABI_VERSION` is 1:

- **A function:** its name, its parameter types and order, its return type, what each parameter means, and the
  status it returns for each condition the spec's Errors column names (spec §2–§11).
- **A struct:** its members, their order and types, so their offsets and the size (section 4). The three input
  structs may grow at the end under `struct_size` (Q85, spec §1.6); the two output descriptors have no size field (the library writes them into the caller's
  memory), so they cannot grow.
- **A handle type:** its name and its ownership (reference-counted, or one owner without retain: `dpdf_error_t`,
  `dpdf_request_t`, `dpdf_render_config_t`, spec §1.2).
- **A constant:** its name and number (section 5). A set's growth: section 2.
- **A table** (`DPDF_TABLE_*`): its kind number, and each field's name, dtype and meaning in spec §8.1–§8.13.
- **A JSON read:** the keys the library writes, their types and when they are present (section 6).
- **Strings the spec names:** the six `TIMINGS` steps of Q89 and spec §8.6 (Q100: the other step names are
  diagnostic), and the PDF names the editor writes for each value-set number. Error messages are not frozen (Q103;
  the categories are frozen with each status).

The C++ SDK, the Python module and the Rust crate follow the class of the C function under each call: a frozen C call
gives a frozen binding call (its name and parameters, in that language's idiom, spec §1.8–§1.10). Binding-only
items that have no C call of their own (Python's `open`, `write`, `add_uri`, `remove_links`,
`get_form_text_fields`, `add_image`, `from_images`, `encrypt`'s `allow_*`, `"#rrggbb"`; `docling_pdf.compat.pypdf`;
C++ and Rust option structs such as `OverlayOptions`) follow their package's version, not the ABI (scoping §5.1).

Provisional items are in the same library and the same ABI number (Q101, L253): marked `PROVISIONAL` in the header
and "Provisional" in the binding docs, listed in spec §11; they may change after the freeze, a C function's
parameters only under a new name (an older caller fails to load instead of passing wrong arguments), its behaviour
with a release note. **The ABI baseline dump (4.9) holds all 206 public functions with their class and fails only on
a change to a core or shim item.**

## 2. What may change within ABI 1, and what may not

| Change | Within ABI 1 | Source |
|---|---|---|
| a new function | yes | spec §1.6 |
| a new member at the end of `dpdf_outline_item_t`, `dpdf_field_changes_t`, `dpdf_picture_t` | yes: the caller sets `struct_size`; a smaller size is `INVALID_ARGUMENT`, a larger one is read up to the members the library knows | Q85, spec §1.6 |
| a new value in `DPDF_PIXEL_*`, `DPDF_IMAGE_FORMAT_*`, `DPDF_COLOR_MODEL_*`, `DPDF_CRYPT_*` (output sets) | yes: no binding fails on one (C++ the number, Python `unrecognized_<n>`, Rust `Unrecognized(i32)` on a `#[non_exhaustive]` enum) | Q94, spec §1.6 |
| a new value in an input set (the eight editor sets, `PageBoundary`, `TextMode`, `LogLevel`, `DPDF_OVERLAY_*`, …) | yes: an older library refuses it as `INVALID_ARGUMENT` before any change; Rust's input enums are `#[non_exhaustive]` | Q97 (a), L252, spec §1.6 |
| a new value in the other output sets (status codes, `DPDF_RUN_*`, `DPDF_DTYPE_*`, `DPDF_DESTINATION_*`, a log level in the callback) | status codes yes (each binding's base error); run states, dtypes, destination kinds no; a log level as the input sets | Q98 (a), L252, spec §1.6 |
| a new field in a table, a new key in a JSON read | yes, by addition only (nothing removed, renamed, retyped or changed in meaning) | Q99 (a), L252, spec §1.6 |
| a provisional item changed or removed | yes, after the freeze: a C function's parameters only under a new name, its behaviour with a release note | L187, Q101 (a), L253, spec §1.6 |
| renaming, removing or retyping a frozen function, parameter or struct member; renumbering a constant; a frozen JSON key or table field renamed, retyped or dropped; a status code changed for a condition the spec names | no (a new ABI number) | L187 |
| `dpdf_column_t` or `dpdf_span_t` growing; `dpdf_column_t.reserved` other than 0 | no (the library fills them in the caller's memory; no size field) | spec §8; Q99 |

## 3. Functions

Columns: the C function in header order, its class, the names that follow it in C++ (`docling_pdf::`), Python
(`docling_pdf._native`, re-exported by `docling_pdf`) and Rust (`docling_pdf::`), and what the row's class freezes
beyond the signature. Editor rows use the C name after `dpdf_editor_` on `PdfEditor` and page-view rows the name
after `dpdf_page_view_` on `PdfEditorPage`, in all three languages (Python's `docling_pdf.PdfEditor` is a subclass
of the native one). "(inside)": the binding calls it for the caller.

**Library** (spec §2)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 1 | `dpdf_abi_version` | core | `abi_version()` | `abi_version()` | `abi_version()` |  |
| 2 | `dpdf_version` | core | `version()` | `__version__` (`_native.version()`) | `version()` |  |
| 3 | `dpdf_set_log_level` | core | `set_log_level(LogLevel)` | `set_log_level(LogLevel)` | `set_log_level(LogLevel)` | `DPDF_LOG_*` (Q97) |
| 4 | `dpdf_set_log_callback` | core | `set_log_callback(LogCallback)` | `set_log_callback(callback)` | `set_log_callback(Option<LogCallback>)` | the callback gets a `DPDF_LOG_*` level (Q98) |
| 5 | `dpdf_set_resources_dir` | core | `set_resources_dir` | `set_resources_dir` | `set_resources_dir` |  |
| 6 | `dpdf_page_count` | core | `page_count(const Source&)` | `page_count(source)` | `page_count(&Source)` |  |

**Error** (spec §3)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 7 | `dpdf_error_category` | core | `Error::category()` | `Error.category` | `Error::kind` | `dpdf_status` codes (Q98) |
| 8 | `dpdf_error_message` | core | `Error::what()` | `str(e)` | `Error::message` |  |
| 9 | `dpdf_error_page_number` | core | `Error::page_number()` | `Error.page_number` | `Error::page_number` |  |
| 10 | `dpdf_error_release` | core | (inside the SDK) | (inside) | (inside) | one owner, no retain (§1.2) |

**Source** (spec §4)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 11 | `dpdf_source_from_file` | core | `Source::from_file` | `Source.from_file` | `Source::from_file` | `DPDF_PASSWORD_*` |
| 12 | `dpdf_source_from_bytes` | core | `Source::from_bytes` | `Source.from_bytes` | `Source::from_bytes` | `DPDF_PASSWORD_*` |
| 13 | `dpdf_source_has_password` | core | `PasswordError::password_supplied()` | `PasswordError.password_supplied` | `Error::password_supplied` |  |
| 14 | `dpdf_source_bytes` | core | `Source::bytes()` | `Source.bytes` | `Source::bytes` |  |
| 15 | `dpdf_source_retain` | core | copy | `copy.copy` | `Clone` |  |
| 16 | `dpdf_source_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Parser** (spec §5)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 17 | `dpdf_parser_create` | core | `Parser(ParserOptions)` | `Parser(threads=…, …)` | `Parser::new(ParserOptions)` |  |
| 18 | `dpdf_parser_load` | core | `Parser::load` | `Parser.load` | `Parser::load` |  |
| 19 | `dpdf_parser_page_count` | core | `Parser::page_count` | `Parser.page_count` | `Parser::page_count` |  |
| 20 | `dpdf_parser_unload` | core | `Parser::unload` | `Parser.unload` | `Parser::unload` |  |
| 21 | `dpdf_parser_document_info` | core | `Parser::document_info` | `Parser.document_info` | `Parser::document_info` |  |
| 22 | `dpdf_parser_retain` | core | (move-only) | — | — |  |
| 23 | `dpdf_parser_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Requests** (spec §6.1)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 24 | `dpdf_request_create` | core | `PageRequest::all` | `PageRequest.all` | `PageRequest::all` |  |
| 25 | `dpdf_request_set_range` | core | `PageRequest::range` | `PageRequest.range` | `PageRequest::range` |  |
| 26 | `dpdf_request_set_pages` | core | `PageRequest::pages` | `PageRequest.pages` | `PageRequest::pages` |  |
| 27 | `dpdf_request_set_renderable` | core | `DecodeOptions::renderable` | `renderable=` | `DecodeOptions::renderable`, `.renderable(bool)` |  |
| 28 | `dpdf_request_set_keep_shapes` | core | `DecodeOptions::keep_shapes` | `keep_shapes=` | `DecodeOptions::keep_shapes` |  |
| 29 | `dpdf_request_set_keep_bitmaps` | core | `DecodeOptions::keep_bitmaps` | `keep_bitmaps=` | `DecodeOptions::keep_bitmaps` |  |
| 30 | `dpdf_request_set_keep_clips` | core | `DecodeOptions::keep_clips` | `keep_clips=` | `DecodeOptions::keep_clips` |  |
| 31 | `dpdf_request_set_keep_char_cells` | core | `DecodeOptions::keep_char_cells` | `keep_char_cells=` | `DecodeOptions::keep_char_cells` |  |
| 32 | `dpdf_request_set_create_word_cells` | core | `DecodeOptions::create_word_cells` | `create_word_cells=` | `DecodeOptions::create_word_cells` |  |
| 33 | `dpdf_request_set_create_line_cells` | core | `DecodeOptions::create_line_cells` | `create_line_cells=` | `DecodeOptions::create_line_cells` |  |
| 34 | `dpdf_request_set_keep_glyphs` | core | `DecodeOptions::keep_glyphs` | `keep_glyphs=` | `DecodeOptions::keep_glyphs` |  |
| 35 | `dpdf_request_set_char_normalization` | core | `DecodeOptions::char_normalization` | `char_normalization=` | `DecodeOptions::char_normalization` |  |
| 36 | `dpdf_request_set_apply_actual_text` | core | `DecodeOptions::apply_actual_text` | `apply_actual_text=` | `DecodeOptions::apply_actual_text` |  |
| 37 | `dpdf_request_set_remove_duplicate_cells` | core | `DecodeOptions::remove_duplicate_cells` | `remove_duplicate_cells=` | `DecodeOptions::remove_duplicate_cells` |  |
| 38 | `dpdf_request_set_page_boundary` | core | `DecodeOptions::page_boundary` (`PageBoundary`) | `page_boundary=` | `DecodeOptions::page_boundary` | takes `dpdf_box` (crop or media only) |
| 39 | `dpdf_request_set_min_visible_clip_extent` | core | `DecodeOptions::min_visible_clip_extent` | `min_visible_clip_extent=` | `DecodeOptions::min_visible_clip_extent` |  |
| 40 | `dpdf_request_set_max_num_lines` | core | `DecodeOptions::max_num_lines` | `max_num_lines=` | `DecodeOptions::max_num_lines` |  |
| 41 | `dpdf_request_set_max_num_bitmaps` | core | `DecodeOptions::max_num_bitmaps` | `max_num_bitmaps=` | `DecodeOptions::max_num_bitmaps` |  |
| 42 | `dpdf_request_set_keep_image_bytes` | core | `DecodeOptions::keep_image_bytes` | `keep_image_bytes=` | `DecodeOptions::keep_image_bytes` |  |
| 43 | `dpdf_request_set_eager_render` | core | `DecodeOptions::eager` | `eager=` | `DecodeOptions::eager`, `.eager(RenderConfig)` |  |
| 44 | `dpdf_request_release` | core | (inside `Parser::run`) | (inside) | (inside) | caller-owned, no retain (§1.2) |

**Render config** (spec §7)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 45 | `dpdf_render_config_create` | core | `RenderConfig{}` | `RenderConfig(…)` | `RenderConfig::default()` |  |
| 46 | `dpdf_render_config_set_scale` | core | `RenderConfig::scale` | `RenderConfig.scale` | `RenderConfig::scale` |  |
| 47 | `dpdf_render_config_set_canvas_size` | core | `canvas_width`, `canvas_height` | `canvas_width`, `canvas_height` | `canvas_width`, `canvas_height` |  |
| 48 | `dpdf_render_config_set_crop` | core | `RenderConfig::crop` | `RenderConfig.crop` | `RenderConfig::crop` |  |
| 49 | `dpdf_render_config_set_format` | core | `RenderConfig::format` | `RenderConfig.format` | `RenderConfig::format` | `DPDF_PIXEL_*`, an input here (Q97) |
| 50 | `dpdf_render_config_set_render_text` | core | `render_text` | `render_text` | `render_text` |  |
| 51 | `dpdf_render_config_set_render_shapes` | core | `render_shapes` | `render_shapes` | `render_shapes` |  |
| 52 | `dpdf_render_config_set_render_shadings` | core | `render_shadings` | `render_shadings` | `render_shadings` |  |
| 53 | `dpdf_render_config_set_render_non_rect_clip_masks` | core | `render_non_rect_clip_masks` | `render_non_rect_clip_masks` | `render_non_rect_clip_masks` |  |
| 54 | `dpdf_render_config_set_render_soft_masks` | core | `render_soft_masks` | `render_soft_masks` | `render_soft_masks` |  |
| 55 | `dpdf_render_config_set_min_stroke_width` | core | `min_stroke_width` | `min_stroke_width` | `min_stroke_width` |  |
| 56 | `dpdf_render_config_set_resolve_fonts` | core | `resolve_fonts` | `resolve_fonts` | `resolve_fonts` |  |
| 57 | `dpdf_render_config_set_use_embedded_fonts` | core | `use_embedded_fonts` | `use_embedded_fonts` | `use_embedded_fonts` |  |
| 58 | `dpdf_render_config_set_font_similarity_cutoff` | core | `font_similarity_cutoff` | `font_similarity_cutoff` | `font_similarity_cutoff` |  |
| 59 | `dpdf_render_config_set_fit_glyph_bbox_to_target` | core | `fit_glyph_bbox_to_target` | `fit_glyph_bbox_to_target` | `fit_glyph_bbox_to_target` |  |
| 60 | `dpdf_render_config_set_draw_text_bbox` | core | `draw_text_bbox` | `draw_text_bbox` | `draw_text_bbox` |  |
| 61 | `dpdf_render_config_set_draw_text_basepoint` | core | `draw_text_basepoint` | `draw_text_basepoint` | `draw_text_basepoint` |  |
| 62 | `dpdf_render_config_set_display_widgets` | core | `display_widgets` | `display_widgets` | `display_widgets` |  |
| 63 | `dpdf_render_config_set_color_widgets` | core | `color_widgets` | `color_widgets` | `color_widgets` |  |
| 64 | `dpdf_render_config_set_glyph_bbox_cache_capacity` | core | `glyph_bbox_cache_capacity` | `glyph_bbox_cache_capacity` | `glyph_bbox_cache_capacity` | new in part 3 (L231); IC8's message |
| 65 | `dpdf_render_config_release` | core | (inside) | (inside) | (inside) | caller-owned, no retain (§1.2) |

**Runs** (spec §6.2)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 66 | `dpdf_run_create` | core | `Parser::run` | `Parser.run` | `Parser::run` |  |
| 67 | `dpdf_run_total` | core | `Run::total()` | `Run.total` | `Run::total` |  |
| 68 | `dpdf_run_next` | core | `Run::next()` (`PageResult`) | `Run.next()`, iteration | `Iterator for Run` (`PageResult`) | `DPDF_RUN_*` (Q98); `OK` with `*err` on a page error (§1.3); C++ `PageResult::page()` and `error()` return a copy (Q95) |
| 69 | `dpdf_run_cancel` | core | `Run::cancel` | `Run.cancel` | `Run::cancel`, `Canceller::cancel` |  |
| 70 | `dpdf_run_cancel_document` | core | `Run::cancel_document` | `Run.cancel_document` | `Run::cancel_document`, `Canceller::cancel_document` |  |
| 71 | `dpdf_run_retain` | core | (move-only) | — | `Run::canceller` |  |
| 72 | `dpdf_run_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Page** (spec §7)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 73 | `dpdf_page_number` | core | `Page::number()` | `Page.number` | `Page::number` |  |
| 74 | `dpdf_page_is_renderable` | core | `Page::is_renderable()` | `Page.is_renderable` | `Page::is_renderable` |  |
| 75 | `dpdf_page_box` | core | `Page::geometry()` (`media` … `art`) | `Page.geometry` | `Page::geometry` | takes `dpdf_box` |
| 76 | `dpdf_page_from_user_space` | core | `Page::from_user_space` | `Page.from_user_space` | `Page::from_user_space` |  |
| 77 | `dpdf_page_to_user_space` | core | `Page::to_user_space` | `Page.to_user_space` | `Page::to_user_space` |  |
| 78 | `dpdf_page_size` | core | `Page::geometry()` (`width`, `height`) | `Page.geometry` | `Page::geometry` |  |
| 79 | `dpdf_page_rotation` | core | `Page::geometry()` (`rotation`) | `Page.geometry` | `Page::geometry` |  |
| 80 | `dpdf_page_user_unit` | core | `Page::geometry()` (`user_unit`) | `Page.geometry` | `Page::geometry` |  |
| 81 | `dpdf_page_table` | core | `Page::cells(CellKind)`, `shapes()`, `images()`, `widgets()`, `hyperlinks()`, `annotations()`, `timings()` | the same names | the same names | `DPDF_TABLE_*`; fields in §8 (below, "Tables") |
| 82 | `dpdf_page_render` | core | `Page::render(double)` | `Page.render(scale)` | `Page::render` |  |
| 83 | `dpdf_page_render_with_config` | core | `Page::render(const RenderConfig&)` | `Page.render(config)` | `Page::render_with` |  |
| 84 | `dpdf_page_crop` | core | `Page::crop` | `Page.crop` | `Page::crop` |  |
| 85 | `dpdf_page_release_render_cache` | core | `Page::release_render_cache` | `Page.release_render_cache` | `Page::release_render_cache` |  |
| 86 | `dpdf_page_intersects` | core | `Page::intersects` | `Page.intersects` | `Page::intersects` | `DPDF_CONTENT_*` |
| 87 | `dpdf_page_text` | core | `Page::text(TextMode)` | `Page.text(mode)` | `Page::text` | `DPDF_TEXT_*` |
| 88 | `dpdf_page_shape_lines` | core | `Page::shape_lines` | `Page.shape_lines` | `Page::shape_lines` |  |
| 89 | `dpdf_page_connected_shape_bounds` | core | `Page::connected_shape_bounds` | `Page.connected_shape_bounds` | `Page::connected_shape_bounds` |  |
| 90 | `dpdf_page_encoded_image_count` | core | (inside `Page::encoded_images()`) | (inside `Page.encoded_images()`) | (inside `Page::encoded_images`) |  |
| 91 | `dpdf_page_encoded_image` | core | `Page::encoded_image(i)`, `encoded_images()` | `Page.encoded_image(i)`, `encoded_images()` | `Page::encoded_image`, `encoded_images` |  |
| 92 | `dpdf_page_decoded_image` | core | `Page::decoded_image` | `Page.decoded_image` | `Page::decoded_image` |  |
| 93 | `dpdf_page_retain` | core | copy | `copy.copy` | `Clone` |  |
| 94 | `dpdf_page_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Tables** (spec §8)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 95 | `dpdf_table_row_count` | core | `Table::size()` | `len(t)` | `len()` |  |
| 96 | `dpdf_table_column` | core | `Table::column<T>(field)` and one accessor per field | `column(field)` and one property per field | `column::<T>(field)` and one accessor per field | the field names and dtypes of §8 |
| 97 | `dpdf_table_retain` | core | copy | `copy.copy` | `Clone` |  |
| 98 | `dpdf_table_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Image** (spec §9)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 99 | `dpdf_image_info` | core | `Image::width()`, `height()`, `stride()`, `format()` | `Image.width`, `height`, `stride`, `format` | `Image::width`, `height`, `stride`, `format` | `DPDF_PIXEL_*` out (Q94) |
| 100 | `dpdf_image_pixels` | core | `Image::pixels()` | `Image.pixels` | `Image::pixels` |  |
| 101 | `dpdf_image_retain` | core | copy | `copy.copy` | `Clone` |  |
| 102 | `dpdf_image_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Encoded image** (spec §9)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 103 | `dpdf_encoded_image_info` | core | `EncodedImage::format()`, `color_model()`, `width()`, `height()`, `bits_per_component()`, `box()` | the same names (properties) | the same names; the box is `bbox()` | `DPDF_IMAGE_FORMAT_*`, `DPDF_COLOR_MODEL_*` out (Q94) |
| 104 | `dpdf_encoded_image_bytes` | core | `EncodedImage::bytes()` | `EncodedImage.bytes` | `EncodedImage::bytes` |  |
| 105 | `dpdf_encoded_image_name` | core | `EncodedImage::name()` | `EncodedImage.name` | `EncodedImage::name` |  |
| 106 | `dpdf_encoded_image_retain` | core | copy | `copy.copy` | `Clone` |  |
| 107 | `dpdf_encoded_image_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Document info** (spec §5.1)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 108 | `dpdf_document_info_language` | core | `DocumentInfo::language()` | `DocumentInfo.language` | `DocumentInfo::language` |  |
| 109 | `dpdf_document_info_xmp` | core | `DocumentInfo::xmp()` | `DocumentInfo.xmp` | `DocumentInfo::xmp` |  |
| 110 | `dpdf_document_info_xmp_text` | core | `DocumentInfo::xmp_text()` | `DocumentInfo.xmp_text` | `DocumentInfo::xmp_text` |  |
| 111 | `dpdf_document_info_marked` | core | `DocumentInfo::marked()` | `DocumentInfo.marked` | `DocumentInfo::marked` |  |
| 112 | `dpdf_document_info_version` | core | `DocumentInfo::pdf_version()`, `extension_level()` | `pdf_version`, `extension_level` | `pdf_version`, `extension_level` |  |
| 113 | `dpdf_document_info_encryption` | core | `DocumentInfo::encryption()` (`Encryption`) | `DocumentInfo.encryption` | `DocumentInfo::encryption` | `DPDF_CRYPT_*` out (Q94); `/P` as stored |
| 114 | `dpdf_document_info_page_label` | core | `DocumentInfo::page_label` | `DocumentInfo.page_label` | `DocumentInfo::page_label` |  |
| 115 | `dpdf_document_info_page_layout` | core | `DocumentInfo::page_layout()` | `DocumentInfo.page_layout` | `DocumentInfo::page_layout` | a PDF name as text, not `dpdf_page_layout` |
| 116 | `dpdf_document_info_page_mode` | core | `DocumentInfo::page_mode()` | `DocumentInfo.page_mode` | `DocumentInfo::page_mode` | a PDF name as text |
| 117 | `dpdf_document_info_viewer_preferences` | core | `DocumentInfo::viewer_preferences()` | `DocumentInfo.viewer_preferences` | `DocumentInfo::viewer_preferences` | JSON keys frozen (Q86, below) |
| 118 | `dpdf_document_info_structure_tree` | core | `DocumentInfo::structure_tree()` | `DocumentInfo.structure_tree` | `DocumentInfo::structure_tree` | JSON keys frozen (Q86, below) |
| 119 | `dpdf_document_info_table` | core | `DocumentInfo::outline()`, `info()`, `named_destinations()`, `open_destination()`, `attachments()`, `scripts()` | the same names | the same names | `DPDF_TABLE_OUTLINE` … `SCRIPTS` |
| 120 | `dpdf_document_info_retain` | core | copy | `copy.copy` | `Clone` |  |
| 121 | `dpdf_document_info_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Editor: open, read, write** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 122 | `dpdf_editor_open` | core | `PdfEditor(source, EditorOptions)` | `PdfEditor(source=…)` | `PdfEditor::open` | `DPDF_EDITOR_*` flags |
| 123 | `dpdf_editor_create_empty` | core | `PdfEditor(EditorOptions)` | `PdfEditor()` | `PdfEditor::new` |  |
| 124 | `dpdf_editor_page_count` | core | `PdfEditor::page_count` | `PdfEditor.page_count` | `PdfEditor::page_count` |  |
| 125 | `dpdf_editor_is_modified` | core | `PdfEditor::is_modified` | `PdfEditor.is_modified` | `PdfEditor::is_modified` |  |
| 126 | `dpdf_editor_page` | core | `PdfEditor::page` | `PdfEditor.page` | `PdfEditor::page` |  |
| 127 | `dpdf_editor_info` | core | `PdfEditor::info` | `PdfEditor.info` | `PdfEditor::info` | the parser's `DocumentInfo` (Q88) |
| 128 | `dpdf_editor_source` | core | `PdfEditor::source` | `PdfEditor.source` | `PdfEditor::source` |  |
| 129 | `dpdf_editor_to_bytes` | core | `PdfEditor::to_bytes` | `PdfEditor.to_bytes` | `PdfEditor::to_bytes` |  |
| 130 | `dpdf_editor_write_to_path` | core | `PdfEditor::write_to_path` | `PdfEditor.write_to_path` (`docling_pdf.PdfEditor` also `write`) | `PdfEditor::write_to_path` |  |
| 131 | `dpdf_editor_set_output_options` | prov. | `PdfEditor::set_output_options` | `PdfEditor.set_output_options` | `PdfEditor::set_output_options` | `dpdf_object_streams` (Q84); compression is a deferred gap (B104) |
| 132 | `dpdf_editor_get_object` | prov. | `PdfEditor::get_object` | `PdfEditor.get_object` | `PdfEditor::get_object` | raw object read (L187); no JSON table |
| 133 | `dpdf_editor_trailer` | prov. | `PdfEditor::trailer` | `PdfEditor.trailer` | `PdfEditor::trailer` | raw; no JSON table |
| 134 | `dpdf_editor_root_object` | prov. | `PdfEditor::root_object` | `PdfEditor.root_object` | `PdfEditor::root_object` | raw; no JSON table |
| 135 | `dpdf_text_release` | shim | (inside) | (inside) | (inside) | frees the JSON of the shim reads (`get_fields`, a view's `annotations`, `add_annotation`) and of the raw reads; not in the inventory (Q102) |

**Editor: page edits** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 136 | `dpdf_editor_remove_page` | core | `PdfEditor::remove_page` | `PdfEditor.remove_page` | `PdfEditor::remove_page` |  |
| 137 | `dpdf_editor_move_page` | prov. | `PdfEditor::move_page` | `PdfEditor.move_page` | `PdfEditor::move_page` | not a pypdf call (Q88) |
| 138 | `dpdf_editor_rotate_page` | core | `PdfEditor::rotate_page` | `PdfEditor.rotate_page` | `PdfEditor::rotate_page` |  |
| 139 | `dpdf_editor_set_page_rotation` | core | `PdfEditor::set_page_rotation` | `PdfEditor.set_page_rotation` | `PdfEditor::set_page_rotation` |  |
| 140 | `dpdf_editor_set_page_box` | shim | `PdfEditor::set_page_box` | `PdfEditor.set_page_box` | `PdfEditor::set_page_box` | takes `dpdf_box` (Q84) |
| 141 | `dpdf_editor_scale_page` | shim | `PdfEditor::scale_page` | `PdfEditor.scale_page` | `PdfEditor::scale_page` |  |
| 142 | `dpdf_editor_scale_page_to` | prov. | `PdfEditor::scale_page_to` | `PdfEditor.scale_page_to` | `PdfEditor::scale_page_to` | not in the D2 list |
| 143 | `dpdf_editor_transform_page` | shim | `PdfEditor::transform_page` | `PdfEditor.transform_page` | `PdfEditor::transform_page` |  |
| 144 | `dpdf_editor_transfer_page_rotation_to_content` | shim | `PdfEditor::transfer_page_rotation_to_content` | `PdfEditor.transfer_page_rotation_to_content` | `PdfEditor::transfer_page_rotation_to_content` |  |
| 145 | `dpdf_editor_duplicate_page` | prov. | `PdfEditor::duplicate_page` | `PdfEditor.duplicate_page` | `PdfEditor::duplicate_page` | not in the D2 list (Q88) |
| 146 | `dpdf_editor_insert_blank_page` | core | `PdfEditor::insert_blank_page` | `PdfEditor.insert_blank_page` | `PdfEditor::insert_blank_page` |  |
| 147 | `dpdf_editor_insert_page` | core | `PdfEditor::insert_page` | `PdfEditor.insert_page` | `PdfEditor::insert_page` |  |
| 148 | `dpdf_editor_add_page` | core | `PdfEditor::add_page` | `PdfEditor.add_page` | `PdfEditor::add_page` |  |
| 149 | `dpdf_editor_draw_text` | prov. | `PdfEditor::draw_text` | `PdfEditor.draw_text` | `PdfEditor::draw_text` | `dpdf_standard_font` (Q84) |
| 150 | `dpdf_editor_append` | core | `PdfEditor::append` | `PdfEditor.append` | `PdfEditor::append` |  |
| 151 | `dpdf_editor_overlay_page` | shim | `PdfEditor::overlay_page(…, OverlayOptions)` | `PdfEditor.overlay_page(…, over=, fit=, ctm=, crop=, expand=)` | `PdfEditor::overlay_page(…, OverlayOptions)` | one `uint32_t flags`, `DPDF_OVERLAY_*` (IC1; UNDER kept, Q96) |

**Editor: document edits** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 152 | `dpdf_editor_add_metadata` | shim | `PdfEditor::add_metadata` | `PdfEditor.add_metadata` | `PdfEditor::add_metadata` |  |
| 153 | `dpdf_editor_set_xmp_metadata` | prov. | `PdfEditor::set_xmp_metadata` | `PdfEditor.set_xmp_metadata` (bytes) | `PdfEditor::set_xmp_metadata` |  |
| 154 | `dpdf_editor_set_xmp_metadata_text` | prov. | `PdfEditor::set_xmp_metadata_text` | `PdfEditor.set_xmp_metadata` (str) | `PdfEditor::set_xmp_metadata_text` |  |
| 155 | `dpdf_editor_set_page_layout` | shim | `PdfEditor::set_page_layout` | `PdfEditor.set_page_layout` | `PdfEditor::set_page_layout` | `dpdf_page_layout`, `_NONE` removes (Q84) |
| 156 | `dpdf_editor_set_page_mode` | prov. | `PdfEditor::set_page_mode` | `PdfEditor.set_page_mode` | `PdfEditor::set_page_mode` | `dpdf_page_mode` (Q84); the setter is a deferred gap (B104) |
| 157 | `dpdf_editor_set_open_destination` | prov. | `PdfEditor::set_open_destination` | `PdfEditor.set_open_destination` | `PdfEditor::set_open_destination` |  |
| 158 | `dpdf_editor_set_page_label` | shim | `PdfEditor::set_page_label` | `PdfEditor.set_page_label` | `PdfEditor::set_page_label` | `dpdf_label_style` (Q84) |
| 159 | `dpdf_editor_add_named_destination` | shim | `PdfEditor::add_named_destination` | `PdfEditor.add_named_destination` | `PdfEditor::add_named_destination` |  |
| 160 | `dpdf_editor_remove_outline_item` | prov. | `PdfEditor::remove_outline_item` | `PdfEditor.remove_outline_item` | `PdfEditor::remove_outline_item` | rare outline setter (L187) |
| 161 | `dpdf_editor_move_outline_item` | shim | `PdfEditor::move_outline_item` | `PdfEditor.move_outline_item` | `PdfEditor::move_outline_item` | the shim's outline parent |
| 162 | `dpdf_editor_clear_outline` | prov. | `PdfEditor::clear_outline` | `PdfEditor.clear_outline` | `PdfEditor::clear_outline` | rare outline setter |
| 163 | `dpdf_editor_add_outline_item` | shim | `PdfEditor::add_outline_item` (`OutlineItem`) | `PdfEditor.add_outline_item` (keywords) | `PdfEditor::add_outline_item` (`OutlineItem`) | `dpdf_outline_item_t` with `struct_size` (Q85) |
| 164 | `dpdf_editor_update_outline_item` | prov. | `PdfEditor::update_outline_item` (`OutlineChanges`) | `PdfEditor.update_outline_item` (keywords) | `PdfEditor::update_outline_item` (`OutlineChanges`) | `dpdf_outline_item_t` (Q85) |

**Editor: forms** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 165 | `dpdf_editor_update_form_field_values` | prov. | `PdfEditor::update_form_field_values` | `PdfEditor.update_form_field_values` | `PdfEditor::update_form_field_values` | pypdf's form fill is a deferred gap (B104, Q88) |
| 166 | `dpdf_editor_set_need_appearances_writer` | shim | `PdfEditor::set_need_appearances_writer` | `PdfEditor.set_need_appearances_writer` | `PdfEditor::set_need_appearances_writer` |  |
| 167 | `dpdf_editor_flatten_annotations` | prov. | `PdfEditor::flatten_annotations` | `PdfEditor.flatten_annotations` | `PdfEditor::flatten_annotations` |  |
| 168 | `dpdf_editor_remove_form_field` | prov. | `PdfEditor::remove_form_field` | `PdfEditor.remove_form_field` | `PdfEditor::remove_form_field` | rare form setter |
| 169 | `dpdf_editor_add_text_field` | prov. | `PdfEditor::add_text_field` | `PdfEditor.add_text_field` | `PdfEditor::add_text_field` | rare form setter |
| 170 | `dpdf_editor_add_checkbox` | prov. | `PdfEditor::add_checkbox` | `PdfEditor.add_checkbox` | `PdfEditor::add_checkbox` | rare form setter |
| 171 | `dpdf_editor_add_choice_field` | prov. | `PdfEditor::add_choice_field` | `PdfEditor.add_choice_field` | `PdfEditor::add_choice_field` | rare form setter |
| 172 | `dpdf_editor_add_radio_group` | prov. | `PdfEditor::add_radio_group` | `PdfEditor.add_radio_group` | `PdfEditor::add_radio_group` | rare form setter |
| 173 | `dpdf_editor_add_signature_field` | prov. | `PdfEditor::add_signature_field` | `PdfEditor.add_signature_field` | `PdfEditor::add_signature_field` | rare form setter |
| 174 | `dpdf_editor_update_form_field` | prov. | `PdfEditor::update_form_field` (`FieldChanges`) | `PdfEditor.update_form_field` (keywords) | `PdfEditor::update_form_field` (`FieldChanges`) | `dpdf_field_changes_t` with `struct_size` (Q85) |

**Editor: contents pages and images** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 175 | `dpdf_editor_add_table_of_contents` | prov. | `PdfEditor::add_table_of_contents` | `PdfEditor.add_table_of_contents` | `PdfEditor::add_table_of_contents` | TOC (L187); `dpdf_standard_font`, `dpdf_page_size_name` (Q84) |
| 176 | `dpdf_editor_add_images` | prov. | `PdfEditor::add_images` (`Picture`) | `PdfEditor.add_images` (`Picture`; `docling_pdf.PdfEditor` also `add_image`, `from_images`) | `PdfEditor::add_images` (`Picture`) | image import (L187); `dpdf_picture_t` with `struct_size` (Q85) |

**Editor: dictionaries, annotations, attachments** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 177 | `dpdf_editor_set_viewer_preferences` | prov. | `PdfEditor::set_viewer_preferences` | `PdfEditor.set_viewer_preferences` | `PdfEditor::set_viewer_preferences` |  |
| 178 | `dpdf_editor_add_annotation` | shim | `PdfEditor::add_annotation` | `PdfEditor.add_annotation` | `PdfEditor::add_annotation` | the created JSON has the annotations shape (Q86) |
| 179 | `dpdf_editor_add_link` | prov. | `PdfEditor::add_link` | `PdfEditor.add_link` (`docling_pdf.PdfEditor` also `add_uri`) | `PdfEditor::add_link` |  |
| 180 | `dpdf_editor_remove_annotations` | shim | `PdfEditor::remove_annotations` | `PdfEditor.remove_annotations` | `PdfEditor::remove_annotations` |  |
| 181 | `dpdf_editor_add_attachment` | shim | `PdfEditor::add_attachment` | `PdfEditor.add_attachment` | `PdfEditor::add_attachment` |  |
| 182 | `dpdf_editor_remove_attachment` | prov. | `PdfEditor::remove_attachment` | `PdfEditor.remove_attachment` | `PdfEditor::remove_attachment` | attachments (L187) |
| 183 | `dpdf_editor_get_attachment` | shim | `PdfEditor::get_attachment` | `PdfEditor.get_attachment` | `PdfEditor::get_attachment` |  |
| 184 | `dpdf_bytes_release` | shim | (inside) | (inside) | (inside) | frees `get_attachment`'s bytes; not in the inventory (Q102) |

**Editor: encryption, scripts, form reads** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 185 | `dpdf_editor_encrypt` | core | `PdfEditor::encrypt` | `PdfEditor.encrypt` (`docling_pdf.PdfEditor` also `allow_*`) | `PdfEditor::encrypt` | `DPDF_PASSWORD_*`, `DPDF_ENCRYPT_*`, `DPDF_PERMIT_*` |
| 186 | `dpdf_editor_remove_encryption` | core | `PdfEditor::remove_encryption` | `PdfEditor.remove_encryption` | `PdfEditor::remove_encryption` | (Q88) |
| 187 | `dpdf_editor_add_js` | shim | `PdfEditor::add_js` | `PdfEditor.add_js` | `PdfEditor::add_js` |  |
| 188 | `dpdf_editor_remove_javascript` | prov. | `PdfEditor::remove_javascript` | `PdfEditor.remove_javascript` | `PdfEditor::remove_javascript` | scripts (L187) |
| 189 | `dpdf_editor_get_fields` | shim | `PdfEditor::get_fields` | `PdfEditor.get_fields` | `PdfEditor::get_fields` | JSON keys frozen (Q86, below) |
| 190 | `dpdf_editor_has_form` | shim | `PdfEditor::has_form` | `PdfEditor.has_form` | `PdfEditor::has_form` |  |
| 191 | `dpdf_editor_has_xfa` | shim | `PdfEditor::has_xfa` | `PdfEditor.has_xfa` | `PdfEditor::has_xfa` |  |
| 192 | `dpdf_editor_has_form_on_page` | prov. | `PdfEditor::has_form_on_page` | `PdfEditor.has_form_on_page` | `PdfEditor::has_form_on_page` | not in the D2 list |

**Editor: page views** (spec §11)

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| 193 | `dpdf_editor_get_page` | core | `PdfEditor::get_page` | `PdfEditor.get_page` | `PdfEditor::get_page` |  |
| 194 | `dpdf_editor_get_pages_showing_field` | shim | `PdfEditor::get_pages_showing_field` | `PdfEditor.get_pages_showing_field` | `PdfEditor::get_pages_showing_field` |  |
| 195 | `dpdf_page_views_release` | core | (inside) | (inside) | (inside) |  |
| 196 | `dpdf_editor_get_page_no` | core | `PdfEditor::get_page_no` | `PdfEditor.get_page_no` | `PdfEditor::get_page_no` |  |
| 197 | `dpdf_page_view_page_no` | core | `PdfEditorPage::page_no` | `PdfEditorPage.page_no` | `PdfEditorPage::page_no` |  |
| 198 | `dpdf_page_view_box` | shim | `PdfEditorPage::mediabox()` … `artbox()` | `PdfEditorPage.mediabox` … `artbox` | `PdfEditorPage::mediabox` … `artbox` | takes `dpdf_box` |
| 199 | `dpdf_page_view_rotation` | shim | `PdfEditorPage::rotation` | `PdfEditorPage.rotation` | `PdfEditorPage::rotation` |  |
| 200 | `dpdf_page_view_user_unit` | shim | `PdfEditorPage::user_unit` | `PdfEditorPage.user_unit` | `PdfEditorPage::user_unit` |  |
| 201 | `dpdf_page_view_annotations` | shim | `PdfEditorPage::annotations` | `PdfEditorPage.annotations` | `PdfEditorPage::annotations` | JSON keys frozen (Q86, below) |
| 202 | `dpdf_page_view_annotation_table` | core | `PdfEditorPage::annotation_table` | `PdfEditorPage.annotation_table` | `PdfEditorPage::annotation_table` | **core with the parser's table (Q88)**; was prov. in the draft |
| 203 | `dpdf_page_view_retain` | core | copy | — | `Clone` |  |
| 204 | `dpdf_page_view_release` | core | destructor | — | `Drop` |  |
| 205 | `dpdf_editor_retain` | core | (move-only) | — | — |  |
| 206 | `dpdf_editor_release` | core | destructor, `close()` | `close()`, `with` | `Drop` |  |

**Outside ABI 1** (spec §1.6, D6, L189 (b)):

| # | C function | Class | C++ | Python | Rust | Notes |
|---|---|---|---|---|---|---|
| P1 | `dpdf_private_page_render_export` | outside | — | `_native._page_render_export` | — | unsupported diagnostic in the uninstalled `src/capi/docling_pdf_private.h`; left out of the freeze baseline; owner: the docling-pdf maintainers |

## 4. Structs, handles and types

Offsets and sizes from a `offsetof` probe on arm64 (`/tmp/step5c3/freeze/layout.c`); every shipped platform is
64-bit, where they are the same.

| Name | Kind | Class | Frozen | C++ | Python | Rust |
|---|---|---|---|---|---|---|
| `dpdf_column_t` | output descriptor, the library fills | core | `data` 0, `length` 8, `stride` 16, `dtype` 24 (`DPDF_DTYPE_*`), `reserved` 28 (0); size 32 | `Column<T>`, `TextColumn`, `SpanColumn<T>` | `memoryview`, `list[str]` | `Column<T>`, `TextColumn`, `SpanColumn` |
| `dpdf_span_t` | output descriptor | core | `data` 0, `length` 8; size 16 | `std::string_view`, `std::span` | `str`, `bytes` | `&str`, `&[u8]`, `String` |
| `dpdf_outline_item_t` | input, `struct_size` | shim (`add_outline_item`; also prov. `update_outline_item`) | `struct_size` 0, `fields` 4 (`DPDF_OUTLINE_*`), `title` 8, `page_no` 16, `url_or_null` 24, `left_or_null` 32, `top_or_null` 40, `zoom_or_null` 48, `color_or_null` 56, `bold` 64, `italic` 65, `is_open` 66; size 72; may grow at the end | `OutlineItem`, `OutlineChanges` | keywords of `add_outline_item`, `update_outline_item` | `OutlineItem`, `OutlineChanges` |
| `dpdf_field_changes_t` | input, `struct_size` | prov. (`update_form_field`) | `struct_size` 0, `fields` 4 (`DPDF_FIELD_*`), `new_name` 8, `rect` 16, `read_only` 48, `required` 49, `tooltip_or_null` 56, `options` 64, `option_count` 72; size 80 | `FieldChanges` | keywords of `update_form_field` | `FieldChanges` |
| `dpdf_picture_t` | input, `struct_size` | prov. (`add_images`) | `struct_size` 0, `width` 4, `height` 8, `colorspace` 12 (`dpdf_colorspace`), `data` 16, `data_size` 24, `is_jpeg` 32, `invert` 33, `alpha_or_null` 40, `alpha_size` 48, `dpi_or_null` 56, `rotate` 64; size 72 | `Picture` | `Picture` | `Picture` |
| `dpdf_error_t` | handle, one owner, no retain | core | name, ownership | `Error` and its category classes | `Error` and its category classes | `Error` |
| `dpdf_source_t` | handle | core | name, reference count | `Source` | `Source` | `Source` |
| `dpdf_parser_t` | handle | core | name, reference count | `Parser` | `Parser` | `Parser` |
| `dpdf_request_t` | builder, caller-owned, no retain | core | name, ownership | `PageRequest`, `DecodeOptions` | `PageRequest` | `PageRequest`, `DecodeOptions` |
| `dpdf_run_t` | handle | core | name, reference count | `Run` | `Run` | `Run`, `Canceller` |
| `dpdf_page_t` | handle | core | name, reference count | `Page` | `Page` | `Page` |
| `dpdf_table_t` | handle | core | name, reference count | `Table` and its kinds | `Table` and its kinds | the table types |
| `dpdf_image_t` | handle | core | name, reference count | `Image` | `Image` | `Image` |
| `dpdf_render_config_t` | builder, caller-owned, no retain | core | name, ownership | `RenderConfig` | `RenderConfig` | `RenderConfig` |
| `dpdf_encoded_image_t` | handle | core | name, reference count | `EncodedImage` | `EncodedImage` | `EncodedImage` |
| `dpdf_document_info_t` | handle | core | name, reference count | `DocumentInfo` | `DocumentInfo` | `DocumentInfo` |
| `dpdf_editor_t` | handle | core | name, reference count | `PdfEditor` | `PdfEditor` | `PdfEditor` |
| `dpdf_page_view_t` | handle | core | name, reference count | `PdfEditorPage` | `PdfEditorPage` | `PdfEditorPage` |
| `dpdf_status` | `int32_t` | core | the status codes (section 5) | `ErrorCategory` | `ErrorCategory` | `ErrorKind` |
| `dpdf_box` | `int32_t` set | core | `DPDF_BOX_*` | `PageBox`, `PageBoundary` | `PageBox`, `PageBoundary` | `PageBox`, `PageBoundary` |
| `dpdf_log_fn` | `void (*)(void* user_data, int32_t level, const char* message)` | core | the signature | `LogCallback` | a callable | `LogCallback` |
| `dpdf_page_layout` | `int32_t` set | shim | `DPDF_PAGE_LAYOUT_*` | `PageLayout` | `PageLayout` | `PageLayout` |
| `dpdf_label_style` | `int32_t` set | shim | `DPDF_LABEL_STYLE_*` | `PageLabelStyle` | `PageLabelStyle` | `PageLabelStyle` |
| `dpdf_page_mode` | `int32_t` set | prov. | `DPDF_PAGE_MODE_*` | `PageMode` | `PageMode` | `PageMode` |
| `dpdf_object_streams` | `int32_t` set | prov. | `DPDF_OBJECT_STREAMS_*` | `ObjectStreams` | `ObjectStreams` | `ObjectStreams` |
| `dpdf_page_size_name` | `int32_t` set | prov. | `DPDF_PAGE_SIZE_*` | `PageSizeName` (in `PageSize`) | `PageSizeName` | `PageSizeName` (in `PageSize`) |
| `dpdf_colorspace` | `int32_t` set | prov. | `DPDF_COLORSPACE_*` | `Colorspace` | `Colorspace` | `Colorspace` |
| `dpdf_standard_font` | `int32_t` set | prov. | `DPDF_FONT_*` | `StandardFont` | `StandardFont` | `StandardFont` |

A set's class is that of the most frozen function that takes it (the box: `dpdf_page_box`, core; the layout:
`set_page_layout`, shim); a struct's likewise (`dpdf_outline_item_t`: `add_outline_item`, shim).

## 5. Constants

Names and numbers as the header defines them (the table is generated from the header and checked against it,
section 8). Macros: `DPDF_ABI_VERSION` (core; 0 = unfrozen today, 1 at the freeze, 4.9; a wrapper requires equality,
spec §1.6) and `DPDF_API` (core; the export decoration).

| Set | Constants and numbers | Class | In/out | C++ | Python | Rust | Within ABI 1 |
|---|---|---|---|---|---|---|---|
| status codes (`dpdf_status`) | `DPDF_OK` 0, `DPDF_ERR_PASSWORD` 1, `DPDF_ERR_DAMAGED` 2, `DPDF_ERR_UNSUPPORTED` 3, `DPDF_ERR_IO` 4, `DPDF_ERR_UNKNOWN` 5, `DPDF_ERR_OVER_LIMIT` 6, `DPDF_ERR_INVALID_EDIT` 10, `DPDF_ERR_STALE_HANDLE` 11, `DPDF_ERR_WRITE` 12, `DPDF_ERR_INVALID_ARGUMENT` 20, `DPDF_ERR_MISSING_CONTENT` 21, `DPDF_ERR_CLOSED` 22, `DPDF_ERR_FATAL` 24, `DPDF_ERR_INTERNAL` 25 | core | out | `ErrorCategory`; one `…Error` class each | `ErrorCategory`; one `…Error` class each | `ErrorKind` | may grow (Q98; 23 is unused) |
| log levels | `DPDF_LOG_INFO` 0, `DPDF_LOG_WARNING` 1, `DPDF_LOG_ERROR` 2, `DPDF_LOG_FATAL` 3 | core | in and out (the callback) | `LogLevel` | `LogLevel` | `LogLevel` | may grow (Q97, Q98) |
| run states | `DPDF_RUN_PAGE` 1, `DPDF_RUN_PAGE_ERROR` 2, `DPDF_RUN_DONE` 3, `DPDF_RUN_FATAL` 4, `DPDF_RUN_CANCELLED` 5 | core | out | `Run::next()` (`std::optional<PageResult>`) | `Run.next()` (`PageResult \| None`) | `Iterator for Run` | closed (Q98) |
| table kinds | `DPDF_TABLE_CHAR_CELLS` 1, `DPDF_TABLE_WORD_CELLS` 2, `DPDF_TABLE_LINE_CELLS` 3, `DPDF_TABLE_SHAPES` 4, `DPDF_TABLE_IMAGES` 5, `DPDF_TABLE_WIDGETS` 6, `DPDF_TABLE_HYPERLINKS` 7, `DPDF_TABLE_TIMINGS` 8, `DPDF_TABLE_OUTLINE` 9, `DPDF_TABLE_INFO` 10, `DPDF_TABLE_NAMED_DESTINATIONS` 11, `DPDF_TABLE_OPEN_DESTINATION` 12, `DPDF_TABLE_ATTACHMENTS` 13, `DPDF_TABLE_SCRIPTS` 14, `DPDF_TABLE_ANNOTATIONS` 15 | core | in | `CellKind` (1–3); one accessor per kind | `CellKind` (1–3); one method per kind | `CellKind` (1–3); one method per kind | may grow (Q97) |
| page boxes (`dpdf_box`) | `DPDF_BOX_MEDIA` 1, `DPDF_BOX_CROP` 2, `DPDF_BOX_BLEED` 3, `DPDF_BOX_TRIM` 4, `DPDF_BOX_ART` 5 | core | in | `PageBox`; `PageBoundary` (crop, media); `Geometry`'s fields | `PageBox`; `PageBoundary` | `PageBox`; `PageBoundary` | may grow (Q97) |
| text modes | `DPDF_TEXT_PLAIN` 1, `DPDF_TEXT_LAYOUT` 2 | core | in | `TextMode` | `TextMode` | `TextMode` | may grow (Q97) |
| column dtypes | `DPDF_DTYPE_F64` 1, `DPDF_DTYPE_I32` 2, `DPDF_DTYPE_U8` 3, `DPDF_DTYPE_SPAN_UTF8` 4, `DPDF_DTYPE_SPAN_F64` 5, `DPDF_DTYPE_I64` 6 | core | out | `Column<T>`, `TextColumn`, `SpanColumn<T>` | `memoryview` formats, `list[str]` | `Column<T>`, `TextColumn`, `SpanColumn` | closed (Q98) |
| content mask bits | `DPDF_CONTENT_CHARS` 1u, `DPDF_CONTENT_SHAPES` 2u, `DPDF_CONTENT_BITMAPS` 4u | core | in | `ContentMask` | `ContentMask` (`enum.Flag`) | `ContentMask` | may grow (Q97) |
| pixel formats | `DPDF_PIXEL_RGBA8` 1 | core | out (and in: `set_format`) | `PixelFormat` | `PixelFormat` | `PixelFormat` | may grow (Q94, Q97) |
| encoded image formats | `DPDF_IMAGE_FORMAT_JPEG` 1, `DPDF_IMAGE_FORMAT_JPX` 2, `DPDF_IMAGE_FORMAT_JBIG2` 3, `DPDF_IMAGE_FORMAT_CCITT` 4, `DPDF_IMAGE_FORMAT_RAW` 5 | core | out | `ImageFormat` | `ImageFormat` | `ImageFormat` | may grow (Q94) |
| colour models | `DPDF_COLOR_MODEL_GRAY` 1, `DPDF_COLOR_MODEL_RGB` 2, `DPDF_COLOR_MODEL_CMYK` 3, `DPDF_COLOR_MODEL_BILEVEL` 4, `DPDF_COLOR_MODEL_OTHER` 5 | core | out | `ColorModel` | `ColorModel` | `ColorModel` | may grow (Q94) |
| destination kinds | `DPDF_DESTINATION_NONE` 0, `DPDF_DESTINATION_XYZ` 1, `DPDF_DESTINATION_FIT` 2, `DPDF_DESTINATION_FIT_H` 3, `DPDF_DESTINATION_FIT_V` 4, `DPDF_DESTINATION_FIT_R` 5, `DPDF_DESTINATION_FIT_B` 6, `DPDF_DESTINATION_FIT_BH` 7, `DPDF_DESTINATION_FIT_BV` 8, `DPDF_DESTINATION_UNKNOWN` 9 | core | out (table column `kind`) | `DestinationKind` | `DestinationKind` | `DestinationKind` | closed (Q98; has `UNKNOWN`) |
| encryption methods | `DPDF_CRYPT_NONE` 0, `DPDF_CRYPT_RC4` 1, `DPDF_CRYPT_AES` 2, `DPDF_CRYPT_AESV3` 3, `DPDF_CRYPT_UNKNOWN` 4 | core | out | `EncryptionMethod` | `EncryptionMethod` | `EncryptionMethod` | may grow (Q94) |
| password kinds | `DPDF_PASSWORD_TEXT` 1, `DPDF_PASSWORD_BYTES` 2 | core | in | `Password::text`, `Password::bytes` | `str`, `bytes` | `Password::Text`, `Password::Bytes` | may grow (Q97) |
| output encryption algorithms | `DPDF_ENCRYPT_RC4_40` 1, `DPDF_ENCRYPT_RC4_128` 2, `DPDF_ENCRYPT_AES_128` 3, `DPDF_ENCRYPT_AES_256_R5` 4, `DPDF_ENCRYPT_AES_256` 5 | core | in | `EncryptionAlgorithm` | `EncryptionAlgorithm` | `EncryptionAlgorithm` | may grow (Q97) |
| permission bits (ISO 32000-1 table 22) | `DPDF_PERMIT_PRINT` 0x004u, `DPDF_PERMIT_MODIFY` 0x008u, `DPDF_PERMIT_EXTRACT` 0x010u, `DPDF_PERMIT_ANNOTATE` 0x020u, `DPDF_PERMIT_FILL_FORMS` 0x100u, `DPDF_PERMIT_ACCESSIBILITY` 0x200u, `DPDF_PERMIT_ASSEMBLE` 0x400u, `DPDF_PERMIT_PRINT_HIGH_QUALITY` 0x800u, `DPDF_PERMIT_ALL` 0xF3Cu | core | in (`encrypt`) and out (`/P` as stored) | the C constants | an `int` of bits (`docling_pdf.PdfEditor`: `allow_*`) | `PERMIT_*` | fixed by the PDF standard |
| `dpdf_page_layout` | `DPDF_PAGE_LAYOUT_NONE` 0, `DPDF_PAGE_LAYOUT_SINGLE_PAGE` 1, `DPDF_PAGE_LAYOUT_ONE_COLUMN` 2, `DPDF_PAGE_LAYOUT_TWO_COLUMN_LEFT` 3, `DPDF_PAGE_LAYOUT_TWO_COLUMN_RIGHT` 4, `DPDF_PAGE_LAYOUT_TWO_PAGE_LEFT` 5, `DPDF_PAGE_LAYOUT_TWO_PAGE_RIGHT` 6 | shim | in | `PageLayout` | `PageLayout` | `PageLayout` | may grow (Q97) |
| `dpdf_page_mode` | `DPDF_PAGE_MODE_NONE` 0, `DPDF_PAGE_MODE_USE_NONE` 1, `DPDF_PAGE_MODE_USE_OUTLINES` 2, `DPDF_PAGE_MODE_USE_THUMBS` 3, `DPDF_PAGE_MODE_FULL_SCREEN` 4, `DPDF_PAGE_MODE_USE_OC` 5, `DPDF_PAGE_MODE_USE_ATTACHMENTS` 6 | prov. | in | `PageMode` | `PageMode` | `PageMode` | may grow (Q97) |
| `dpdf_label_style` | `DPDF_LABEL_STYLE_NONE` 0, `DPDF_LABEL_STYLE_DECIMAL` 1, `DPDF_LABEL_STYLE_ROMAN_UPPER` 2, `DPDF_LABEL_STYLE_ROMAN_LOWER` 3, `DPDF_LABEL_STYLE_ALPHA_UPPER` 4, `DPDF_LABEL_STYLE_ALPHA_LOWER` 5 | shim | in | `PageLabelStyle` | `PageLabelStyle` | `PageLabelStyle` | may grow (Q97) |
| `dpdf_object_streams` | `DPDF_OBJECT_STREAMS_PRESERVE` 1, `DPDF_OBJECT_STREAMS_GENERATE` 2, `DPDF_OBJECT_STREAMS_DISABLE` 3 | prov. | in | `ObjectStreams` | `ObjectStreams` | `ObjectStreams` | may grow (Q97) |
| `dpdf_page_size_name` | `DPDF_PAGE_SIZE_NONE` 0, `DPDF_PAGE_SIZE_A3` 1, `DPDF_PAGE_SIZE_A4` 2, `DPDF_PAGE_SIZE_A5` 3, `DPDF_PAGE_SIZE_LETTER` 4, `DPDF_PAGE_SIZE_LEGAL` 5 | prov. | in | `PageSizeName` | `PageSizeName` | `PageSizeName` | may grow (Q97) |
| `dpdf_colorspace` | `DPDF_COLORSPACE_GRAY` 1, `DPDF_COLORSPACE_RGB` 2, `DPDF_COLORSPACE_CMYK` 3 | prov. | in | `Colorspace` | `Colorspace` | `Colorspace` | may grow (Q97) |
| `dpdf_standard_font` | `DPDF_FONT_HELVETICA` 1, `DPDF_FONT_HELVETICA_BOLD` 2, `DPDF_FONT_HELVETICA_OBLIQUE` 3, `DPDF_FONT_HELVETICA_BOLD_OBLIQUE` 4, `DPDF_FONT_TIMES_ROMAN` 5, `DPDF_FONT_TIMES_BOLD` 6, `DPDF_FONT_TIMES_ITALIC` 7, `DPDF_FONT_TIMES_BOLD_ITALIC` 8, `DPDF_FONT_COURIER` 9, `DPDF_FONT_COURIER_BOLD` 10, `DPDF_FONT_COURIER_OBLIQUE` 11, `DPDF_FONT_COURIER_BOLD_OBLIQUE` 12 | prov. | in | `StandardFont` | `StandardFont` | `StandardFont` | may grow (Q97) |
| editor open flags | `DPDF_EDITOR_STRICT` 0x1u, `DPDF_EDITOR_READ_ONLY` 0x2u, `DPDF_EDITOR_PRESERVE_PAGE_LABELS` 0x4u | core | in | `EditorOptions` | `PdfEditor(strict=, read_only=, preserve_page_labels=)` | `EditorOptions` | may grow (Q97) |
| overlay flags (IC1) | `DPDF_OVERLAY_UNDER` 0x1u, `DPDF_OVERLAY_FIT` 0x2u, `DPDF_OVERLAY_CROP` 0x4u, `DPDF_OVERLAY_EXPAND` 0x8u | shim | in | `OverlayOptions` (`over` is not UNDER) | `overlay_page(over=, fit=, crop=, expand=)` | `OverlayOptions` | may grow (Q97) |
| outline item members given (`fields`) | `DPDF_OUTLINE_TITLE` 0x001u, `DPDF_OUTLINE_PAGE` 0x002u, `DPDF_OUTLINE_URL` 0x004u, `DPDF_OUTLINE_LEFT` 0x008u, `DPDF_OUTLINE_TOP` 0x010u, `DPDF_OUTLINE_ZOOM` 0x020u, `DPDF_OUTLINE_COLOR` 0x040u, `DPDF_OUTLINE_BOLD` 0x080u, `DPDF_OUTLINE_ITALIC` 0x100u, `DPDF_OUTLINE_OPEN` 0x200u | shim | in | `OutlineItem`, `OutlineChanges` (filled inside) | keywords (filled inside) | `OutlineItem`, `OutlineChanges` (filled inside) | grow with the struct (Q85) |
| field change members given (`fields`) | `DPDF_FIELD_NAME` 0x01u, `DPDF_FIELD_RECT` 0x02u, `DPDF_FIELD_READ_ONLY` 0x04u, `DPDF_FIELD_REQUIRED` 0x08u, `DPDF_FIELD_TOOLTIP` 0x10u, `DPDF_FIELD_OPTIONS` 0x20u | prov. | in | `FieldChanges` (filled inside) | keywords (filled inside) | `FieldChanges` (filled inside) | grow with the struct (Q85) |

## 6. Tables, JSON reads and named strings

**Tables.** The 15 `DPDF_TABLE_*` kinds and their fields (name, dtype, meaning) are spec §8.1–§8.13, read with
`dpdf_table_column` by name. Page tables (1–8, 15) and DocumentInfo tables (9–14) are core. The editor view's
`dpdf_page_view_annotation_table` is the same `ANNOTATIONS` reader without the page-frame `x0` … `y1` and is core
with it (Q88).

**The four JSON reads** (Q86 (b); spec §5.1 "The JSON reads", §11). Frozen with their function's class: the keys
the library writes (in quotes below), their types and presence as the spec tables give them, the common rules
(compact UTF-8, keys sorted, invalid UTF-8 as U+FFFD), and the bounded view of a PDF value (names keep their slash,
`"[...]"` and `"<<...>>"` past the depth or on a cycle).

| Read | Class | Library keys | PDF keys |
|---|---|---|---|
| `dpdf_document_info_viewer_preferences` | core | none | each key of `/ViewerPreferences`, bounded view, 3 levels |
| `dpdf_document_info_structure_tree` | core | top: `"marked"`, `"role_map"`, `"namespaces"`, `"role_map_ns"`, `"elements"`; element: `"id"`, `"order"`, `"type"`, `"kind"`, `"namespace"`, `"title"`, `"lang"`, `"alt"`, `"actual_text"`, `"expansion"`, `"element_id"`, `"page_no"`, `"attributes"`, `"bbox"` (`"l"`, `"b"`, `"r"`, `"t"`, `"coord_origin"`), `"ref"`, `"kids"`; other kid: `"kind"` (`"mcid"`, `"objref"`), `"mcid"`, `"obj"`, `"subtype"`, `"page_no"` | role and attribute names with their slash |
| `dpdf_editor_get_fields` | shim | per field: `"name"`, `"partial_name"`, `"alternate_name"`, `"type"`, `"kind"` (`"text"`, `"checkbox"`, `"radio"`, `"pushbutton"`, `"choice"`, `"signature"`, `"other"`), `"value"`, `"default_value"`, `"flags"`, `"read_only"`, `"choices"`, `"states"`, `"rects"`, `"pages"` | the field names as the object's keys |
| `dpdf_page_view_annotations` (and `dpdf_editor_add_annotation`'s created JSON, shim) | shim | `"index"`, `"page"` | each key of the annotation's dictionary but `/P`, `/Parent`, `/Popup`, `/IRT`, `/AP`, `/Dest`; bounded view, 4 levels |

The raw reads `dpdf_editor_get_object`, `_trailer` and `_root_object` (prov.) have no table (scoping §5.2 (3)).

**Named strings.** `TIMINGS` steps: `make_page_decoder` and `page_total` keep their names (Q89), with
`decode_page`, `create_word_cells`, `create_line_cells` and `render_page`, the steps the header and spec §8.6 name;
the rest is Q100. The PDF names the editor writes for each value-set number (spec §11 "Value sets") are frozen with
the number.

## 7. Open points for the owner (Q97 onward)

**Q97. May an input value set gain values within ABI 1?**
**Answered (L252): (a), as recommended.**
(agent 10's hand-over.) The sets a caller passes in: the
eight editor sets (`dpdf_box` for `set_page_box`, `dpdf_page_layout`, `dpdf_page_mode`, `dpdf_label_style`,
`dpdf_object_streams`, `dpdf_page_size_name`, `dpdf_colorspace`, `dpdf_standard_font`), `PageBoundary` (crop,
media of `dpdf_box`), `TextMode`, `LogLevel`, the bit sets `DPDF_OVERLAY_*`, `DPDF_EDITOR_*`, `DPDF_CONTENT_*`,
`DPDF_OUTLINE_*`, `DPDF_FIELD_*`, `DPDF_PERMIT_*`, and `DPDF_TABLE_*`, `DPDF_PASSWORD_*`, `DPDF_ENCRYPT_*` and
`DPDF_PIXEL_*` as an input. Spec §1.6 speaks of output sets only. Facts:
- *A new caller on an old library* (a value the library does not know): every one of these is refused as
  `INVALID_ARGUMENT` before any change (IC4 for the editor sets; `src/capi/docling_pdf.cpp`: "unknown text mode",
  "unknown table kind", "algorithm is a DPDF_ENCRYPT_* value", the permission, flag and member bit checks; spec §2,
  §4, §6.1, §7). The ABI check does not catch it: both sides are ABI 1, and the C++ SDK and Rust crate require only
  equality (`docling_pdf.hpp:156`, `lib.rs:120`). The caller learns of it from the error; nothing reports which
  values a library knows. The Python wheel bundles its library, so Python never meets this; C, C++ and Rust can (the
  Rust crate links the library it finds in `DOCLING_PDF_LIB_DIR`).
- *An old caller on a new library:* it never passes the new value, so nothing changes for it, as long as a new value
  does not change what the old values or 0 mean.
- *Bindings:* adding a member is source-compatible in C++ (`enum class`) and Python (`enum.Enum`). Rust's eight
  editor enums, `PageBoundary`, `TextMode` and `LogLevel` are not `#[non_exhaustive]`; adding a variant to such an
  enum is a breaking change by Cargo's semver rules (an exhaustive `match` on it stops compiling), so growing a set in
  a minor crate release needs `#[non_exhaustive]` before the crate's first publication (5c), as Q94 did for the
  output enums.
- `LogLevel` is also an output: the log callback receives the level (Q98).

Options: (a) input sets may gain values within ABI 1; an old library refuses a new value as `INVALID_ARGUMENT`
before any change; one spec §1.6 sentence; Rust's input enums `#[non_exhaustive]` before publication (a few lines
each); (b) input sets are closed within ABI 1: a new value comes with a new function or a new ABI; (c) per set: open
for the editor sets and bit sets, closed for `TextMode`, `PageBoundary`, `LogLevel`. **Recommendation: (a)**: the
refusal is already the rule and already tested, so a new value behaves like a new function on an old library; only
the Rust attribute costs anything, and only now.

**Q98. The output value sets Q94 did not name.**
**Answered (L252): (a), as recommended.**
Q94 opened the pixel format, image format, colour model and
encryption method. Other numbers the library returns: the status codes (`dpdf_status`, `ErrorCategory`), the run
states (`DPDF_RUN_*`), the column dtypes (`DPDF_DTYPE_*`), the destination kinds (`DPDF_DESTINATION_*`, a table
column), and the log level the callback receives. The spec says nothing on them. Facts: a status code the binding
does not know becomes the plain `Error` in C++ (`throw_error`'s `default` arm) and Python (`make_error` picks the
base class), and `ErrorKind::Internal` in Rust (`error.rs:54`; `ErrorKind` is already `#[non_exhaustive]`); Python's
`e.category` for such a code was not probed (no library returns one). An unknown run state is C++'s
`InternalError("unknown run state …")` (`docling_pdf.hpp:1530`), so a run would stop. An unknown destination kind:
the C set already has `DPDF_DESTINATION_UNKNOWN` for "a kind this reader does not know", and the kinds are fixed by
ISO 32000; Rust's `DestinationKind::try_from` returns the number as an error. An unknown log level reaches a Rust
callback as `LogLevel::Fatal` (`lib.rs:215`, `_ => LogLevel::Fatal`), a wrong level rather than a refusal. A new
dtype would only come with a new field, which an old caller does not read. Options: (a) status codes may grow (a
new failure kind is the likely change, and every binding already falls back to a base error); run states, dtypes
and destination kinds are closed within ABI 1; log levels follow Q97; spec §1.6 says so in one sentence; (b) all
closed; (c) all open, with Q94's treatment in every binding. **Recommendation: (a)**, and send Rust's log-level
fallback to the backlog (map an unknown level to the nearest known one or carry the number; L42: not introduced
here, not exit-blocking).

**Q99. May a table gain a field, or a JSON read a key, within ABI 1?**
**Answered (L252): (a), as recommended.**
Facts: a field is read by name
(`dpdf_table_column(table, "field")`), so a new field is invisible to an old C caller; C++, Python and Rust add an
accessor or a property, which is additive; the spec's field tables already carry a "Since" column, and fields have
been added this way through 4b–5c. The JSON reads are "a shape the library sets and keeps" and "each table lists
every key the library writes" (spec §5.1): a new library key would surprise a consumer that validates strictly
against the table (no schema file exists, Q86 (b)), not one that reads the keys it knows; `viewer_preferences` and
`annotations` already pass the PDF's own keys through, which no table can close. `dpdf_column_t.reserved` is
documented as 0 and nothing reads it. Options: (a) both may grow by addition only (no field or key removed, renamed,
retyped or changed in meaning), `reserved` stays 0, one spec §1.6 sentence; (b) frozen as listed: a new field or
key needs a new table kind or read; (c) tables may grow, JSON keys may not. **Recommendation: (a)**: it is how the
API has grown so far, and an old reader is not affected.

**Q100. Which `TIMINGS` step names are frozen?**
**Answered (L252): (a), as recommended.**
Facts: Q89 keeps `page_total` and `make_page_decoder`; the header
(`DPDF_TABLE_TIMINGS`'s comment) and spec §8.6 name those two and `decode_page`, `create_word_cells`,
`create_line_cells`, `render_page`. A parser page holds 28 to 37 steps on `content.pdf` (idioms IC9), most of them
engine-internal and dotted (`create_word_cells.erase_spaces`, `font: font-chars`, `decode_fonts_total`,
`render_page.*`); they come from the engine's timers and change when the engine's code does. The values are times,
never frozen. Options: (a) the six named steps are frozen (name and what they measure); every other step name, and
the set of steps, is diagnostic and may change in any release; spec §8.6 says so; (b) every step name present today
is frozen; (c) no step name is frozen. **Recommendation: (a)**: the six are what `run_scaling` and the spec read;
freezing the rest would freeze the engine's internals.

**Q101. How a provisional item is marked, and how it may change.**
**Answered (L253): (a), as recommended.**
Facts: L187 keeps 31 functions, 2 structs, 5
typedefs and 6 constant sets provisional: they may change after the freeze. Nothing marks them today: the header,
the spec, the stub and the Rust docs never say "provisional" (a `grep -i provisional` finds none). They share the
library and `DPDF_ABI_VERSION` with the frozen part, and the ABI check is one number, so a provisional C function
whose parameters change under the same name would be called by an older C or Rust caller with the old arguments:
no error, wrong memory reads (Python is safe: its wheel bundles its library). 4.9 freezes ABI 1 "with a baseline
dump" (master plan); which functions it holds is not written down. Options: (a) mark each provisional item in the
header (one comment per block), spec §11 (a class column or note) and the binding docs; a provisional C function
changes its parameters only under a new name (the old one removed or kept), so an older caller fails to link or
load instead of passing wrong arguments; its behaviour may change with a release note; the baseline dump holds all
206 with their class, and the check fails on a change to a core or shim item only; (b) any change to a provisional
item also raises `DPDF_ABI_VERSION` (then "provisional" means only "expected to change"); (c) provisional calls go
behind an opt-in (a C macro, a Rust feature, a Python submodule), breaking for today's callers. **Recommendation:
(a)**: it keeps the promise of L187 without a second version number, and the rename rule turns a silent memory
error into a clear load error.

**Q102. Classes this list drafted that the owner has not seen.**
**Answered (L252): accepted.**
Q88 settled the inventory's 83 editor functions.
This list also classes: (1) `dpdf_text_release` and `dpdf_bytes_release` as shim (they free the JSON of `get_fields`,
a view's `annotations` and `add_annotation`, and the bytes of `get_attachment`; the provisional raw reads use the
first too); (2) all 121 parser-side functions as core, including the render options that are debug overlays
(`draw_text_bbox`, `draw_text_basepoint`, `display_widgets`, `color_widgets`) and the font options
(`resolve_fonts`, `use_embedded_fonts`, `font_similarity_cutoff`, `fit_glyph_bbox_to_target`), since L187 freezes
"the parser"; (3) each struct, typedef and constant set in the class of the most frozen function that takes it
(sections 4 and 5); (4) binding-only conveniences outside the ABI (section 1). Options: accept, or move any item.
**Recommendation: accept.** (2) is L187's wording; moving the debug overlays to provisional would be the one
choice worth weighing, and they cost nothing to keep.

**Q103. Are error message texts frozen?**
**Answered (L252): (a), as recommended.**
Facts: the status code and the page number are the structured part of an
error (spec §1.3, §3); the message is UTF-8 text for people. The spec quotes some messages: the page-error prefix
"Error decoding page N of …" (since 4a.1, plan §10), the `struct_size` refusal (§1.6) and IC8's glyph-cache message
(§7). `app/run_scaling.cpp` finds the SDK's page-error prefix by its text (agent 9a's backlog 4: a changed prefix
gives a doubled prefix, no crash). Messages have changed within steps before (Q91, IC8, 7a's "unknown page layout
-1"). Options: (a) messages are not frozen: they may change in any release; callers use the category and the page
number; spec §1.3 says so in one sentence; (b) the quoted messages are frozen, the rest not; (c) all frozen.
**Recommendation: (a)**: freezing text would stop every wording fix, and no binding needs it; `run_scaling` is the
repo's own and moves with the library.

## 8. How the list was checked

`/tmp/step5c3/freeze/check.py` reads this file and the two headers and compares, by name:

- the functions of section 3 against every `DPDF_API` declaration of `include/docling_pdf.h` and
  `src/capi/docling_pdf_private.h`;
- the structs, handle types and typedefs of section 4 against the header's `typedef struct … {`,
  `typedef struct … name;`, `typedef int32_t name;` and `typedef void (*name)(…)`;
- the constants of section 5 (name and number) against every `#define DPDF_…` of the header;
- the class counts against section 0's table;
- every C++, Python and Rust name in section 3 against `include/docling_pdf.hpp`, `docling_pdf/_native.pyi` (and
  `docling_pdf/pdf_editor.py`) and `rust/docling-pdf/src/`.

Result at `340c1ba` (output of `check.py <repo> docs/plans/review/step5c-part3-freeze-list.md`):

```text
public functions: header 206, list 206; missing none; extra none; duplicates none
private functions: header 1, list 1; missing none; extra none; duplicates none
function classes: {'core': 148, 'prov.': 31, 'shim': 27}
structs, handles and typedefs: header 28, list 28; missing none; extra none; duplicates none
type classes: {'core': 18, 'shim': 3, 'prov.': 7}
constants: header 165, list 165; missing none; extra none; duplicates none
numbers that differ from the header: none
constant sets: 27 {'core': 17, 'shim': 4, 'prov.': 6}
binding names not found in their sources: none
RESULT: OK
```

None missing and none extra in each comparison. Limits: the binding check finds each name somewhere in its
language's sources, not on the right class; the C++, Python and Rust columns were written from spec §2–§11 and
`grep`s of the three sources, and the editor rows' class column against a `git grep` of each name in
`docling_pdf/compat/pypdf/` (every shim function of the inventory is called there, `page_view_box` as `mediabox` … `artbox`; no provisional one is; the two release functions are called inside the bindings). The constant table is
generated from the header (`gen_const.py`), so its numbers are the header's by construction; its classes are this
list's.
