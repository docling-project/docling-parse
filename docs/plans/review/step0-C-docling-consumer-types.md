# Step 0 / Investigation C — How Docling consumes the docling-core page types, and how to replace them

Status: investigation report for an independent review (ledger step 0, item C). Read-only, apart from the
throw-away probes listed in §6. Directive under test: **U2** in [../LEDGER.md](../LEDGER.md). Plan sections it touches:
§2 (object model), §3, §7 Python, §9 and C18 of [../standalone-multilanguage-bindings.md](../standalone-multilanguage-bindings.md).

## 0. Inputs and baselines

| Item | Version used | Note |
|---|---|---|
| docling-pdf | `2c1d106` (v7.28.0) | this repo |
| Docling | `<dev>/docling_pr5538` at `785ec27e` | `main` `4c0a96de` (2026-11-23) plus one unrelated table-structure commit. It is newer than the plan's C18 checkout `48b9b8ce`, which it contains. |
| docling-core | 2.108.0, installed in that checkout's `.venv` | Docling's floor (`docling-core>=2.108.0`, docling `pyproject.toml:51`). Its `docling_core/types/doc/page.py` has the same line numbers as the local checkout `docling-core@65f1b1ab`. All `page.py:N` references below use those numbers. |
| pydantic | 2.14.1, pydantic-core 2.50.1, CPython 3.13 | the versions installed with Docling |
| Other consumers | `docling-eval@f998acb`, `docling-jobkit@10f5b57` (branch `cau/extract-endpoint`), `docling-serve@c104930` | local checkouts |
| Machine for timings | Apple M3 Max, one thread | |

Docling was read only; none of its code was run. The probes in §6 import docling-core, pydantic and the
installed docling-parse 7.27.0 wheel.

---

## 1. Where the cost is today (producer side, docling-pdf)

### 1.1 Python
- `PageParseResult.get_page()` (`docling_parse/pdf_parser.py:1527-1592`) converts lazily and caches per
  `ContentConfig.cache_key()` (`:1584-1591`) by calling `segmented_page_from_decoder` (`:833-886`).
- `_to_cells_from_decoder` (`:621-655`) walks a pybind container. Per cell it does:
  - about 16 attribute reads, each a pybind crossing (`app/pybind_parse.cpp:407-433`, `def_readonly`), with 3 `std::string`→`str` conversions;
  - one validated `BoundingRectangle(...)`, a `rgba` `model_copy()` (`:589-597`: this already works around about 11 `deepcopy` calls per cell), a validated `PdfTextCell(...)` with `**kwargs`, and the `TextDirection` mapping.
- The other converters follow the same pattern: geometry (`:567-587`), shapes (`:658-695`, one `Coord2D` per point and `get_x`/`get_y` copied into lists), widgets (`:698-724`), hyperlinks (`:727-748`), bitmaps (`:751-830`, which also decodes images through PIL and builds `ImageRef.from_pil` when bytes are requested), and marked content (`:889-919`).

### 1.2 C++
- The decoder's cells are `page_item<PAGE_CELL>` structs held in `pdf_decoder<PAGE>`. They are exposed with
  `reference_internal` (`app/pybind_parse.cpp:620-650`), so the Python objects borrow C++ memory. The copy
  happens field by field, in Python.
- `get_x`/`get_y` return `std::vector<double>&` with `reference_internal`. pybind11's `stl.h` still copies
  them into Python lists.

### 1.3 Measured split (PDF32000_2008.pdf, first 80 pages)

Docling's production content selection (§2.1): words and lines materialized, chars computed but not
materialized, shapes skipped, bitmaps without bytes, no render. Results:

| Stage | ms / page | µs / cell |
|---|---:|---:|
| native decode, 1 thread (including load) | 7.9–8.4 | – |
| `get_page()` Python materialization | 4.8–5.1 | 8.2–8.8 |
| of which: getter crossings only | – | 1.42 |
| Docling's post-pass in `get_segmented_page` (flip + NUL replace) | 0.98 | 1.67 |

There are 585 cells per page (534 words, 51 lines). **Python materialization plus Docling's post-pass
cost about 70% of the native decode time, and all of it runs under the GIL.** About 80% of the
materialization is pydantic construction and per-cell Python glue; the getter crossings are about 17%.

---

## 2. How consumers use the types (Docling `785ec27e`)

### 2.1 Producer configuration (confirms C18)
`docling/backend/docling_parse_backend.py:96-127`, `:384-391`:
- chars `COMPUTE` (not materialized unless `_materialize_char_cells`);
- words and lines `COMPUTE_AND_MATERIALIZE`;
- shapes `COMPUTE` only when rendering;
- bitmaps materialized, with `include_bitmap_bytes` off by default.

### 2.2 Mutation (in place, on objects shared by reference)
docling-core's page models declare no `model_config` (`page.py` 104-761), so they are mutable and
assignments are not validated. Docling relies on this:

| Site | Mutation |
|---|---|
| `docling_parse_backend.py:159-177` (`get_segmented_page`) | For **every** line, char and word cell: `tc.to_top_left_origin(h)` (replaces `tc.rect`, `page.py:341-347`), `tc.text = …replace("\x00","�")`, `tc.orig = …` |
| `base_ocr_model.py:667-669` | `cell.index = i` on the merged OCR+PDF list |
| `base_ocr_model.py:677-693`, `layout_postprocessor.py:214-216` | Replace `parsed_page.textline_cells`, `word_cells` and `char_cells` with new lists and set the `has_*` flags |
| `table_structure_model.py:300-301`, `:439-448` | `copy.deepcopy(cell)`, then `new_cell.rect = BoundingRectangle.from_bounding_box(...)` |
| `layout_postprocessor.py` 206, 413-418, 600-603, 653-687 | `cluster.cells = …`, `best.cells.extend(...)`. Cells are shared by identity between `parsed_page.textline_cells` and `Cluster.cells`, and deduplicated by `.index` (`:638-646`). |
| `base_pipeline.py:402-403`, `standard_pdf_pipeline.py:771-774`, `:1188-1190` | Drop `parsed_page`, or replace it with `retain_parsed_lines()` |

### 2.3 Pydantic field typing and model construction (validation runs here)
- `Page.parsed_page: SegmentedPdfPage | None` (`datamodel/base_models.py:593`). `Page` has
  `arbitrary_types_allowed` but **no `validate_assignment`** (`:587-588`). The three assignment sites
  (`native_pdf_pipeline.py:253`, `page_preprocessing_model.py:108`, `vlm_pipeline.py:264`) therefore
  accept any object. Serialization and `Page.model_validate` do not (§2.5).
- `Cluster.cells: list[TextCell]` (`base_models.py:369-374`) is **validated at construction**:
  - `layout_postprocessor.py:257-263` builds `Cluster(..., cells=[cell])` for every orphan cell;
  - `base_table_model.py:92-98` builds `Cluster(..., cells=cells)`.
- `heading_hierarchy_model.py:518-550` (`retain_parsed_lines`) builds `SegmentedPdfPage(dimension=parsed.dimension, textline_cells=lines)`, which validates `PdfPageGeometry` and `list[PdfTextCell | TextCell]` (`page.py:754-769`). It runs whenever heading style is on; docling-jobkit turns that on (`convert/manager.py:1926-1938`).
- `base_ocr_model.py:52-…` (`_empty_segmented_page`) and the pypdfium2, METS and image backends construct docling-core types themselves. **Docling will always have docling-core cells as well** (OCR cells, pypdfium2), mixed in the same lists as PDF cells (`base_ocr_model.py:640-669`).

### 2.4 Type checks (nominal)
`isinstance(cell, PdfTextCell)` distinguishes PDF cells from OCR cells at:
- `docling_parse_backend.py:77` (visible cells);
- `base_ocr_model.py:139-144` (`is_invisible`, used to replace a broken text layer);
- `heading_hierarchy_model.py:290` (font style).

### 2.5 Serialization, copy and pickle
- `ConversionAssets.save` (`datamodel/document.py:454-509`) writes `pages.json` with `Page.model_dump(mode="json")`. That includes `parsed_page` (when it is retained) and **always** `predictions.layout.clusters[].cells`, which are the same cell objects. `load` uses `Page.model_validate` (`:578`).
- docling-eval stores `{p.page_no: p.parsed_page}` (`prediction_providers/docling_provider.py:111`) in `Dict[int, SegmentedPage]` fields and dumps them with `TypeAdapter(...).dump_json` (`datamodels/dataset_record.py:24`, `:90`, `:170`, `:425`, `:497`). It forces `generate_parsed_pages=True` (`cli/main.py:446`).
- `copy.deepcopy` runs per cell in `table_structure_model.py` and in docling-core's own `SegmentedPdfPage.get_cells_in_bbox` (`page.py:771-796`). The latter deep-copies **every** word cell on the page, once per table: 9.9 µs per cell (§6).
- Pickle: no path was found that pickles `ConversionResult.pages`. The jobkit multiprocessing and Ray code pickles inputs and options (`cli/multiproc.py:325`, `ray/serve_deployment.py:2057`). Not exhaustively proven.

### 2.6 Read-only attribute surface actually used

| Object | Attributes and methods read |
|---|---|
| Cells | `text`, `orig`, `index`, `rect` (`to_bounding_box()`, `height`, `to_top_left_origin`/`to_bottom_left_origin`), `to_bounding_box()`, `confidence`, `from_ocr`, `rendering_mode`, `font_name` |
| Never read on cells | `font_key`, `text_direction`, `rgba`, `widget`, `clip_bbox` (grep counts are 0) |
| Page | `dimension.height`, `iterate_cells(unit)` (`native_pdf_pipeline.py:369`), `get_cells_in_bbox(WORD, bbox)` (`table_structure_model.py:284`), `textline_cells`/`word_cells`/`char_cells`, `bitmap_resources[].rect/.image` (an `ImageRef`, passed to `doc.add_picture`, `native_pdf_pipeline.py:402-416`; `.pil_image` in `docling_parse_backend.py:252`), `hyperlinks[].uri/.rect` (`page_assemble_model.py:65-82`), `widgets[].widget_text/widget_field_type/widget_field_flags/widget_appearance_state/rect` (`form_field_model.py:376-385`, `:489-490`) |
| Shapes | **never read from `SegmentedPdfPage`**. `get_thin_shape_boxes` reaches the private `self._result._require_page_decoder().get_page_shapes()` (`docling_parse_backend.py:312`). |
| Public API | user-supplied VLM `build_prompt(page: SegmentedPage)` (`datamodel/pipeline_options_vlm_model.py:98-100`) and `ConversionResult.pages[i].parsed_page`. Third-party code can read anything on these. |

Other per-cell cost on the consumer side, independent of the producer: every `rect.to_bounding_box()`
builds a validated `BoundingBox` (1.0 µs). `layout_postprocessor.py:706-710` calls it 4× per cell per
refinement pass (up to 3 passes).

### 2.7 docling-core itself
The page types live only in `docling_core/types/doc/page.py`. They are re-exported in `types/doc/__init__.py:150-174`
and used in `transforms/visualizer/layout_visualizer.py`. `DoclingDocument` does not embed them: its
provenance uses `BoundingBox`, and pictures use `ImageRef`. docling-pdf's own `docling_parse/visualize.py`
uses `SegmentedPdfPage.render_as_image`.

---

## 3. Hard constraints established by the probes (§6)

1. **Nominal `isinstance` only.** pydantic's `ModelMetaclass` inherits from `ABCMeta`, but in the installed pydantic it sets `__instancecheck__ = type.__instancecheck__` and warns on `register()` (`pydantic/_internal/_model_construction.py:293-306`). After `PdfTextCell.register(Native)`, `isinstance(native, PdfTextCell)` is still `False`.
2. **No inheritance from a nanobind type.** A class cannot derive from both a native type and `BaseModel`. Both "instance lay-out conflict" (BaseModel's slots `__dict__`, `__pydantic_fields_set__`, …) and "metaclass conflict" (nanobind's `nb_type` metaclass against `ModelMetaclass`) reproduce.
3. **Validation rejects duck types.** A field typed with a docling-core model class rejects any non-instance:
   - `Cluster`-like `list[TextCell]` raises a `ValidationError`;
   - `SegmentedPdfPage(textline_cells=[native])` crashes in `PdfTextCell`'s `mode="before"` validator (`"left_to_right" in data`, `page.py:375-383`);
   - `from_attributes` would *copy* the object, which costs as much as today and breaks identity and mutation sharing.

   `__get_pydantic_core_schema__` on the native class does **not** help: the schema comes from the
   annotation (`TextCell`), not from the value.
4. **Serialization rejects duck types.** With a native object assigned into a list (no `validate_assignment`), `model_dump()` warns, and `model_dump(mode="json")` and `model_dump_json()` raise `PydanticSerializationError: Unable to serialize unknown type`. That breaks `ConversionAssets.save` and docling-eval.
5. **Genuine instances filled without validation work end to end.** A real `PdfTextCell` built with `object.__new__` and filled through `__dict__` keeps its identity through `Cluster(cells=[c])` and `SegmentedPdfPage(...)`. It dumps and round-trips JSON identically, deep-copies, pickles, and accepts mutation. One caveat: `__pydantic_fields_set__` must be a fresh mutable `set`; a shared `frozenset` breaks `cell.index = i`.

**Consequence for U2:** a type that "behaves exactly like the pydantic types without being pydantic" is
impossible without changing docling-core's field typing and Docling's three `isinstance` checks. The
only zero-change path is to produce genuine docling-core instances.

---

## 4. Options

Per-cell figures come from §6. "Today" means 8.2–8.8 µs per cell of materialization plus 1.67 µs per cell of Docling post-pass.

### (a) Native nanobind classes that duck-type the pydantic API (no downstream change)
Fails on constraints 1, 3 and 4:
- the three `isinstance` sites take the wrong branch silently;
- `Cluster(cells=[cell])` raises on the first orphan cell;
- `retain_parsed_lines` crashes;
- `pages.json` and docling-eval dumps raise.

**Not viable on its own.** It becomes viable only together with (b).

### (b) docling-core widens its typing to structural protocols; native types conform
- **docling-core change:**
  - `@runtime_checkable` protocols (`TextCellLike`, `RectLike`, `PageGeometryLike`, `SegmentedPageLike`), and an `Annotated` cell type whose core schema accepts a `TextCell` (normal path), a dict (JSON load), or a protocol-conforming object kept by identity;
  - serialization through the object's own `model_dump()`-style method, emitting **the same JSON schema**, so `load` still yields pydantic cells;
  - use it in `SegmentedPage`/`SegmentedPdfPage` lists and export it for Docling's `Cluster.cells`;
  - `get_cells_in_bbox` must stop deep-copying, or delegate to a native query.
- **Docling change:**
  - replace the three `isinstance(…, PdfTextCell)` checks with a protocol or attribute test;
  - retype `Cluster.cells` and `Page.parsed_page`;
  - make `retain_parsed_lines` and `_empty_segmented_page` accept views;
  - move the flip and NUL replacement into producer options (see (c)).
- **Mutation:** native cells need writable `index`, `text`, `orig` and `rect` (a Python-side overlay on the proxy), or Docling stops mutating. The sites are §2.2's first four rows, about 6 call sites.
- **Cost:** a native proxy is about 0.2 µs (the `__slots__` stand-in; nanobind allocation is the same order).
- **Risk:**
  - cross-repo release coupling (docling-core first, then docling-pdf, then Docling);
  - third-party `build_prompt` code and docling-eval consumers that use `isinstance` or construct models;
  - docling-core methods called on cells (`to_bounding_box()` returns docling-core `BoundingBox`) need either a soft, lazy docling-core import inside docling-pdf, or call-site helpers in docling-core and Docling.

### (c) Lazy views over native columnar buffers, with cached per-cell proxies
- Per page, struct-of-arrays storage (coordinates as float64 columns, text in one UTF-8 arena with offsets, font ids, flags) inside the immutable native `Page` (plan §2, §3: "content crosses as a lazy view over `PageData`").
- `page.word_cells[i]` creates a proxy **once** and caches it, so identity and mutation are stable as §2.2 requires.
- Bulk accessors (NumPy or buffer protocol) and native queries replace the hot Python loops: `cells_in_bbox(unit, bbox)`, which replaces `get_cells_in_bbox`'s deepcopy; text-quality input; `iterate_cells`.
- **Who touches which cells:** Docling touches every line cell, but word cells only:
  - in its post-pass (removable by native origin and NUL options);
  - per table (`get_cells_in_bbox`);
  - with `text_cell_unit=WORD` in the native pipeline;
  - in full-page OCR filtering.

  Words were 91% of the cells in the sample. Expected Docling-path cost: about 0.01–0.05 ms per page instead of about 6 ms per page (line proxies eager, words on demand). This is an estimate; it is not measured end to end.
- **Prerequisite:** the docling-core and Docling changes of (b). On its own, (c) has the same blockers as (a).

### (d) Move the type definitions into docling-pdf; docling-core re-exports them
- This inverts the dependency: docling-core (used by every non-PDF backend, by OCR and by pypdfium2) would need the native PDF wheel.
- If the moved types stay pydantic, nothing is gained.
- A pure-Python shared types package has the same problem.

**Reject.**

### (e) Keep pydantic, construct with `model_construct`
Measured at **4.5 µs per cell, slower than validated construction (3.2–3.5 µs)**, because pydantic-core
validation is native while `model_construct` is Python. **Reject.**

### (e′) Genuine docling-core instances filled natively (`object.__new__` + `__dict__`), as an optional adapter
- An optional `docling_pdf[docling-core]` extra (lazy import, no hard dependency) whose C++ fills real `PdfTextCell` and `BoundingRectangle` objects straight from the columnar page.
- No validation, no per-field getters, a shared `rgba` default, a fresh `fields_set`.
- **Measured** 1.2 µs per cell when filled from Python. From C++ it is *estimated* at about 0.5 µs (not measured).
- Can also do the flip and NUL replacement during the fill, which removes Docling's 1.67 µs per cell post-pass.
- **Zero docling-core or Docling change.** It meets every constraint in §3.5.
- **Risks:**
  - it bypasses validation, so it is coupled to the docling-core field set: required fields, the not-yet-released `clip_bbox` (`pdf_parser.py:600-604`) and defaults. A conformance test against the installed docling-core version must gate it;
  - it relies on semi-private pydantic slots, the same ones `model_construct` uses;
  - it still creates O(cells) Python objects;
  - it keeps docling-core in the picture, against the letter of U2, and it is a conversion on the binding side.

### Ranking
1. **(b)+(c): the target.** It is the only design that meets U2 in full: no docling-core dependency, no re-conversion, cost proportional to what is touched. It needs a docling-core PR and a Docling PR (§5).
2. **(e′): a transitional adapter.** About 7–8× cheaper than today, with no downstream changes. Ship it only if the Phase 4 Docling migration cannot wait for the docling-core release. Mark it deprecated once (b) lands.
3. (a), (d) and (e): rejected. (a) is not viable without (b); (d) and (e) bring no benefit.

---

## 5. Changes required outside docling-pdf, and plan gaps

**docling-core** (it must be released first; Docling pins `>=2.108.0`):
- protocols plus the `Annotated` cell, page and geometry types with identity-preserving validation and a schema-identical serializer;
- `get_cells_in_bbox` without per-cell `deepcopy`;
- optional: `iterate_cells` and `crop_text` written against the protocol.

**Docling:**
- the three `isinstance(…, PdfTextCell)` sites;
- the types of `Cluster.cells` and `Page.parsed_page`;
- `retain_parsed_lines` and `_empty_segmented_page`;
- drop the flip and NUL post-pass and request a top-left frame and U+FFFD from the producer instead (*a behavior decision*);
- the index re-assignment and deepcopy-then-`rect` sites;
- a public successor for `_require_page_decoder().get_page_shapes()` (`docling_parse_backend.py:312`): a native thin-shape or per-path bounds query;
- `get_embedded_image` builds `ImageRef`/PIL from `EncodedImage`;
- the ThreadedDoclingParse backend's return types.

**docling-eval:** `Dict[int, SegmentedPage]` fields work unchanged under (b), as long as the serializer emits the existing schema.

**Plan gaps:**
- §7 Python says "no pydantic and no docling-core" but lists none of the downstream changes above.
- §11 Phase 4 ("Migrate Docling's current threaded backend") has no docling-core release gate.
- §9's retained-capability table misses Docling's private shape access and the `ImageRef` construction.
- O2 (eager versus lazy `PageData`) should note that Docling needs line cells eagerly and word cells lazily.

---

## 6. Probes (scratchpad only, reproducible)

Location: `/tmp/<session>/scratchpad/c_bench/`.
Run each with `docling_pr5538/.venv/bin/python -I`.

- `bench_e2e.py <pdf> 80`: native decode against `get_page()` against Docling's post-pass (§1.3).
- `bench_getters.py <pdf> 80`: getter crossings only. Result: 1.42 µs per cell.
- `bench_construct.py`: per cell, validated 3.2–3.5 µs; `model_construct` 4.5 µs; raw `__dict__` fill 0.9–1.2 µs; `__slots__` object 0.21 µs. Per operation: real `BoundingRectangle.to_top_left_origin` 1.15 µs; `rect.to_bounding_box()` 1.0 µs; `deepcopy(cell)` 9.9–10.4 µs; `model_copy()` 0.75 µs; validated `BoundingBox` 0.7 µs.
- `probe_semantics.py`: constraints 1–4 of §3. Its last line fails only because the stub lacks `to_top_left_origin`; that is not a finding.
- `probe_raw.py`: constraint 5.

The input PDF was `docs/PDF32000_2008.pdf`, pages 1–80: 42,753 words and 4,040 lines.
**Not measured:** nanobind proxy cost (no nanobind in the venv), a C++-side raw fill, multi-threaded GIL
effects, and pages with many tables, where `get_cells_in_bbox` would dominate.
