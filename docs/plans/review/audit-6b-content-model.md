# Audit 6b — content model: caps, annotations, attachments, sanitization, laziness, images, forms, metadata

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - §2.4 and §11 (6b-2) call deleting the B59 chain in-plan cleanup. The owner's L182 chose to leave it, so it needs the owner (D18).
> - §6 says B35 is post-v1. The owner's S6 makes decoded images a requirement; shape and timing are D20.
> - §11: merged into the master list (6b-1 → D17, 6b-2 → D18, 6b-3 → D19, 6b-6 → D20, 6b-7 → D21; 6b-4 and 6b-5 are host work, B73 and step 3.7).
>
> **Note (2026-12-08, L196).** Audit-6d adds; the owner answered D17–D21 (L188, L195):
> - §6 "ICC (lcms2)" over-states it. lcms2 converts only `/Indexed` palettes with an ICC base; an `/ICCBased` image is read by its component count, its profile ignored ([6d §0](audit-6d-crops-coords-images-explained.md#0-corrections-found-on-the-way) item 4).
> - §1 recommends deleting `max_num_*`; the owner chose to make them work now (D17, L188). §2 puts the annotation table after v1; the owner wants it before v1 (D18, L195).

Re-investigation of nine questions the owner raised after the post-5b audit (L184). HEAD `80969cf`, fork base
`2c1d106` (docling-parse 7.28.0). Builds on audit-1 §2.3, audit-2 §2, audit-4 §1/§4.1 and audit-5 R5; where they
are wrong, this report says so (§10).

**Method.** Code read at both commits (`git show 2c1d106:…`). Probes ran in `/tmp/audit-runtime/venv-both`
(the HEAD module and the PyPI 7.28.0 wheel with docling-core 2.110.0 in one interpreter, as in
`bench/audit-runtime/run_all.sh`) on the 466-file dataset (`.references/docling-pdf-dataset/regression`) plus
`tests/data/forms` and `tests/data/cases` (486 files). Scripts and outputs: `bench/audit-6b/` (`scan.py`,
`probe_content.py`, `probe_fields.py`, `probe_images_lazy.py`, `probe_fileattachment.py`,
`probe_attachment_bomb.py`, `probe_sanitise_cost.py`, each with its `.out`). **(M)** = measured by a probe;
**(R)** = read in code only. Docling = `docling_release` at `0814d649`.

Corpus inventory (M, `scan.json`): 11,039 `/Link`, 547 `/Widget`, 9 `/FreeText`, 5 `/Popup`, 3 `/Highlight`,
1 `/Square`, 1 `/Stamp` annotations; 34 files with an AcroForm (1 with XFA); 18 with embedded files (all a
small `STOC` file); 167 with XMP; 433 with a `/Info` dictionary. No `/FileAttachment` annotation exists in the
corpus, so §3 uses a hand-built file.

---

## 1. The "fake" `max_num_*` caps

**What they claimed.** `max_num_lines` and `max_num_bitmaps` (`int`, `-1` = no cap) were documented as
"Maximum number of lines/bitmaps to keep" (`2c1d106:app/pybind_parse.cpp:365-366`, setters `:381-382`), in the
public `DecodeConfig` (`2c1d106:docling_parse/pdf_parser.py:437-438`) and copied into the C++ config
(`:474-475`; `2c1d106:src/parse/config.h:33-34`).

**Proof no decoder reads them.** `git grep -n "max_num_lines\|max_num_bitmaps"` at `2c1d106` finds only
`config.h` (declaration, JSON/print), the pybind docs and setters, `pdf_parser.py`, and the CLI apps
`app/parse.cpp:187-188`, `app/render.cpp:507-508`, `app/run_scaling.cpp:304-305,1315-1316` (all setters).
I also checked every commit that touched the names (`git log -S`): at their introduction in upstream **#208**
(`f01ce84`) they were already only declared, documented and set — **no decoder has ever read them**. The
ledger's "unused since upstream #278" (L74, B32) is wrong on the history; the conclusion (dead) is right.
At 7.28.0 they were not the only fake fields: `enforce_same_font`, `horizontal_cell_tolerance` and the three
`*_space_width_factor_for_merge` fields were equally unread (`2c1d106:src/parse/config.h:43-47` only); those five
were deleted in 5b (L62 (g), L181). Every other `decode_config` field has readers in `src/` at both commits (R,
grep count per field).

**HEAD.** Still declared (`src/parse/config.h:29-30`, JSON `:116-117,150-151`); set only by
`app/run_scaling.cpp:291-292,1044-1045`. Exposed in none of C, C++, Python, Rust (`git grep` finds no binding
hit; `docs/api/spec.md:561` lists them as not exposed).

**Decisions.** L70 A2 (**user**) asked for them as "work/limit options" because docling-pdf is a standalone
product. L74 D1 (**host**, "the user may override") did not expose them because no decoder reads them; no user
answer is recorded (audit-5 R5). The user's intent was limits, not these two names.

**Options.** (a) Delete both fields and the two `run_scaling` flags, close B32, and deliver the limits the user
wanted as real ones under audit-5 F1 (cells/shapes/images per page, decoded pixels, decompressed bytes), each
with an "over limit" error and a test that fails without the guard. (b) Implement the two caps as named: silently
truncating a page's line or image list loses content without telling the caller, and covers neither of the
measured denial-of-service cases (B1, B33). (c) Expose them as they are: a promise that does nothing.
**Recommend (a).** It needs the user's answer because it settles L70 A2's open half.

## 2. Annotations

### 2.1 Why `docling_editor::annotations()` is dead (B59)

`annotations()` (`src/engine/docling_editor.h:139,1231-1245`, identical at `2c1d106`) returns the
*document-level* bag `{form, meta_xml, language, table_of_contents, structure}`: from the parser's document
decoder before an edit (`document.h:216-221`), else rebuilt by `extract_document_annotations_in_json`
(`src/parse/qpdf/annots.h:156-170`). Despite its name it holds **no annotations**. Its only callers were the
pybind11 `PdfEditor.annotations` property (`2c1d106:docling_parse/pdf_editor.py:197-201`), dropped by **L160
(user)**, and the parser's `get_annotations()` (`2c1d106:app/pybind_parse.cpp:1007,1263,1544`), deleted with
pybind11. Every piece now has another home: language, XMP, outline and structure tree are `DocumentInfo`
fields (spec §5.1); the raw `/AcroForm` dump was dropped by **L161 (user)**. So the whole chain is unreached in
the product: `docling_editor::annotations`, `pdf_decoder<DOCUMENT>::get_annotations` / `ensure_annots_loaded` /
`load_annots` / `json_annots` (`document.h:58,123-128,180-221`), and `extract_document_annotations_in_json`,
`extract_acroform_in_json`, `extract_metadata_in_json` (`annots.h:45,…,156`). The only other caller is
`tests/cpp/test_structure_concurrency.cpp:33` (M: `git grep`). L182 (user) chose to leave it (B59, citing L70).

### 2.2 The annotation model, old and new

| Access path | 7.28.0 (`2c1d106`) | HEAD (C / C++ / Python / Rust) | Returns |
|---|---|---|---|
| Parser, per page: widgets | `SegmentedPdfPage.widgets` (`pdf_parser.py:698-725,870`) | `WIDGETS` table: `dpdf_page_table(…, DPDF_TABLE_WIDGETS)` (`docling_pdf.cpp:1960`) / `Page::widgets()` (`docling_pdf.hpp:960`) / `Page.widgets()` (`_native.pyi:1466`) / `Page::widgets()` (`page.rs:140`) | `/Widget` with a `/Rect`: box, `/V`, `/TU`, full name, `/FT`, `/Ff`, `/AS` (spec §8.4). Same 7 fields old and new |
| Parser, per page: links | `SegmentedPdfPage.hyperlinks` (`pdf_parser.py:727-749,871`) | `HYPERLINKS` table (`docling_pdf.cpp:1961`, `hpp:961`, `pyi:1468`, `page.rs:144`) | box + URI. Only a `/Link` **that has an `/A` action** (`page.h:804-810`; base `:1394`); `uri` filled only for a `/URI` action (`page.h:930-943`) |
| Parser, other subtypes | appearance drawn into page content (`annot_is_rendered`, base `page.h:1625`) | same (`page.h:1035-1061`, `decode_annot_appearance :1063`) | a FreeText/Stamp/Square/Highlight with `/AP /N`, not hidden, becomes ordinary cells/shapes/images; only widget text is marked (`widget` cell column) |
| Parser, `/Popup`, markup text | dropped (`page.h:1040`) | dropped | `/Contents`, `/T`, `/NM`, `/CreationDate`, `/IRT` of markup annotations: not reachable from the parser |
| Parser, document level | `get_annotations()` → `PdfAnnotations{form, language, meta_xml, table_of_contents, structure}` (`pdf_parser.py:109-127,954-976,1205-1233,1991`) | `DocumentInfo` (spec §5.1): language, XMP, outline, structure tree, attachments …; no form (L88, L161) | no annotations at document level, old or new |
| Editor, per page | `PdfEditablePage.annotations` → list of dicts (`2c1d106:pdf_editor.py:93`) | `dpdf_page_view_annotations` (`docling_pdf.cpp:3538`) / `PdfEditorPage::annotations()` (`hpp:1671`) / `PdfEditorPage.annotations` **property** (`native.cpp:1313`, `pyi:1789`) / `PdfEditorPage::annotations()` (`editor.rs:399`) | every `/Annots` entry as raw JSON (`annotation_ops.h:60-104`): all keys except `/P /Parent /Popup /AP /IRT /Dest` (`:72,84`), 4 levels; `"page"` (1-based) added for a link into the document (`:99`). Raw PDF user space |
| Editor, document level | `PdfEditor.annotations` (the bag above) | none (L160) | — |

**Measured on the corpus** (M, `probe_content.py annots`): the editor lists **11,039** links; the parser
returns **3,206** hyperlink rows. The other **7,833 links (71 %)** have no `/A` (they use `/Dest`) and are
absent from the parser, although the editor resolves a target page for 9,651 links. Of the 3,206 parser rows,
**2,311 (72 %) have an empty `uri`** (GoTo, Named, Launch … actions): a row says "a link is here" but not where
it goes. Widgets agree: 547 editor `/Widget` entries, 547 parser rows. 19 other annotations exist; the parser
shows only their appearance, and 9 of them carry `/Contents` text that only the editor shows.

### 2.3 Where the semantics are ill-defined or not harmonised

1. **"Hyperlink" means "a `/Link` with an `/A` action"**: destination links are dropped, non-URI actions give
   empty rows, and no row says its action kind or target page. Docling reads only `uri`
   (`page_assemble_model.py:65-81`, skips a missing URI), so the empty rows are noise to it.
2. **Frames differ.** Parser rows are in the page frame: rotated with the page (`page.h:1414-1415`) and shifted
   to the crop box (`page.h:356-357`). Editor JSON gives `/Rect` as stored. Outline points are PDF page space
   (L173 D7). Nothing in the spec relates the three.
3. **No row identity.** Parser rows and editor entries cannot be matched (no `/Annots` index, no object number);
   widgets match only by field name, links not at all.
4. **"Annotations" at document level** named a bag of non-annotations (old parser and old editor); the dead
   engine code keeps that name (§2.1).
5. **Appearance**: rendered annotation content joins the page text with no marker (except widgets), so a
   `/FreeText` comment looks like body text; a `/Popup` and markup `/Contents` are invisible to the parser.
6. **Spelling across bindings**: Python's `PdfEditorPage.annotations` is a property, C++/Rust a method.

### 2.4 One coherent model (proposal)

- **Page level, parser: one `ANNOTATIONS` table**, one row per `/Annots` entry in array order (`index`
  column = position in `/Annots`, the key the editor JSON shares), page frame like every other table:
  `subtype`, box, `/F` flags, `has_appearance`, `drawn` (its appearance went into the page content),
  `contents` (`/Contents`), `name` (`/NM`); link columns `action` (`uri|goto|goto_remote|launch|named|js|none`,
  `dest` for `/Dest`), `uri`, `target_page` (1-based, 0 = none), `target_x/y` (page frame of the target);
  widget columns as `WIDGETS`. `WIDGETS` and `HYPERLINKS` stay, defined as row subsets of it (so Docling's
  reads and 7.28.0 parity hold). Cells drawn from an annotation get its `index` (a column next to `widget`).
- **Page level, editor:** keep the raw JSON as the low-level read, plus an `"index"` member; spec states its
  frame (PDF user space).
- **Document level:** no "annotations" anywhere. `DocumentInfo` is the one document-level snapshot. Delete the
  B59 chain (§2.1) with its test line; reason: superseded by `DocumentInfo` (L159, L160, L161).
- **Size**: a new table kind in four bindings (≈ the 4b.1 widget/link work); post-v1 unless Docling needs
  link targets. **Decisions for the user:** (i) adopt this model (recommended, post-v1, ABI-additive);
  (ii) delete the B59 chain now (recommended: it is in-plan cleanup with a stated reason, L168).

## 3. Attachments (embedded files)

**7.28.0.** The parser could **not** give attachment bytes: its form dump writes streams as
`"N 0 R [stream]"` (`2c1d106:src/parse/qpdf/to_json.h:215-233`) and has no `/Names` read; the probe finds no
`EmbeddedFile` in `get_annotations()` (M). The **editor could**: `PdfEditor.get_attachment(name=…)`
(`2c1d106:docling_parse/pdf_editor.py:370`), `attachment_info` and `attachments` (name → `[bytes]`, decodes
every file; `_pdf_document.py:920-940`), over `pdf_attachment_ops::read/data`
(`2c1d106:src/edit/attachment_ops.h:67,107`), only for the `/Names /EmbeddedFiles` tree.

**HEAD.** Parser: `DocumentInfo.attachments()` table, metadata only (name, filename, description, MIME type,
dates, the `/Params /Size` the file claims; spec §8.11, `info.rs:260`, `hpp:1168`, `pyi:1599`). Editor, all
four bindings return the bytes: `dpdf_editor_get_attachment` (`docling_pdf.cpp:3266-3282`),
`PdfEditor::get_attachment` (`hpp:2207`), `_native.PdfEditor.get_attachment` (`native.cpp:1611`, `pyi:1960`),
`Editor::get_attachment` (`editor.rs:937`). Same engine code as 7.28.0 (`attachment_ops.h:67-135`, unchanged).
Probe (M): on 3 corpus files old editor and new editor return the same bytes (same SHA-256), and the parser
table lists the same names. audit-5's "reported as file specs, not read" (§4 table, line 395) holds for the parser only.

**Not reachable, old or new (M, `probe_fileattachment.py`):** the file of a `/FileAttachment` annotation that is
not also in the name tree. Both editors show its `/FS` dictionary in the page annotation JSON with the stream
reduced to its dictionary (`/Length`, `/Type`); `get_attachment("annot.txt")` raises "no attachment named"; the
parser shows nothing.

**Hostile input (M, `probe_attachment_bomb.py`):** a 510 KiB file whose attachment inflates to 512 MiB: HEAD's
`get_attachment` returns 512 MiB in 0.28 s and peak memory grows by **1.5 GiB**. The stream is inflated whole
(`attachment_ops.h:128`) and copied three more times (into a `std::string`, the C buffer `docling_pdf.cpp:3276`,
then Python `bytes` or a C++ vector). There is no limit and `/Params /Size` is not checked.

**Minimal accessor.** Keep `get_attachment(name)` and add `max_bytes` (default e.g. 256 MiB, 0 = no limit):
inflate through a counting qpdf pipeline that stops at the limit, and fail with a new "over limit" category
(audit-5 F1) instead of allocating. Return one buffer (decode straight into the caller-owned buffer: one copy
fewer). For annotation-attached files add `get_attachment(page_no, annotation_index, max_bytes)` (uses §2.4's
`index`). A parser-side bytes read is not needed (the snapshot is detached by design, spec §5.1). **Decision:**
add `max_bytes` before the ABI freeze (recommended: it is the only unbounded document-controlled allocation
on this path); the annotation variant post-v1.

## 4. `do_sanitization` and `orig`

**What "sanitization" does to cells** (HEAD `src/parse/pdf_decoders/page.h`, same steps at `2c1d106`):

| Step | Where | Always? | Effect on text/boxes |
|---|---|---|---|
| Orientation | `page.h:349-360` | yes | rotate by `/Rotate`, shift to the crop/media box origin |
| `sanitize_text` | `page.h:375`; `cells.h:2193-2222`; table `pdf_sanitators/constants.h:15-83` | yes | ligatures `ﬀ ﬁ ﬂ ﬃ ﬄ` and glyph names `f_f_i`, `/f_i`, `\f_l` … → `ffi`, `fi`, `fl`; U+2000–U+200A → space; zero-width U+200B–U+200F removed; U+2010/2011 → `-`; curly quotes → `'` `"`, U+201A → `,`; `/A_B` names → `AB`; with `char_normalization` also U+2012–U+2015, U+2212 → `-` |
| Overprint removal | `page.h:379-385`, `remove_overprinted_runs` | if `remove_duplicate_cells` | drops repeated drawing passes |
| `sanitise_contents` | `page.h:389-397,1423-1455` | **only this step is `do_sanitization`** | builds line cells (`create_line_cells`) into a cache |
| Word / line cells | `create_word_cells :1457`, `create_line_cells :1504-1531` | if requested | merge char boxes into words and lines; line cells reuse the cache when `do_sanitization` (`:1418-1421,1515`) |

**Replace or keep?** `sanitize_text` **replaces** `cell.text` in place (`cells.h:2201-2219`); the C++ keeps only
a private flag `text_was_normalized` (`page_cell.h:105`, used at `cells.h:1929`). No original text survives in
the C++ at either commit. 7.28.0's `orig` was filled in Python as a copy: `text=cell.text, orig=cell.text`
(`2c1d106:docling_parse/pdf_parser.py:639-640`, since upstream #201). Probe (M): 234,663 cells on 105 pages,
**0 with `orig != text`**. So **nothing is lost** by L140/L173 D1 (user) dropping `orig`.

**`do_sanitization` itself.** At `2c1d106` it also switched the debug JSON's `"sanitized"` section
(`2c1d106:page.h:847`, CLI only). In the typed output it changes nothing: probe (M) with the 7.28.0 wheel,
`do_sanitization=True` vs `False` on 60 documents / 105 pages: char, word and line cells identical (text and
boxes). L173 D2 (user) kept only the True half; L70 called it "a debug switch" — it is a cache switch. It costs
work when line cells are not wanted: HEAD always runs it (`config.h:15`, not exposed), so
`create_line_cells=False` still builds them: 0.10 s of 2.0 s decode on 114 pages, ≈ 5 % (M,
`probe_sanitise_cost.py`).

**Recommend:** no API change; no `orig`. In 5c or post-v1 (host-level cleanup, L42 performance): run
`sanitise_contents` only when line cells are requested, then delete the field and the `run_scaling` flag.
Document the `sanitize_text` table in the spec so users know the text is normalised and how to opt out
(`char_normalization` covers only the dashes; the ligature/space/quote folds have no opt-out, old or new).
Open for the user only if a raw-text field is wanted (it would be new capability: carry the pre-fold text).

## 5. Lazy fields

**In the worker, eagerly** (R, `docling_threaded_parser.h:76-100`; `page.h:finalize`): the whole decode,
char cells (dropped if `keep_char_cells=False`), word and line cells (if requested), shapes, image placements
(+ defiltered samples when `renderable` or `keep_image_bytes`, `docling_pdf.cpp:996`), widgets, links, render
instructions (if `renderable`), the eager render (if requested). The document's decoder is destroyed when the
page is published (L70 note, 3a.2), so **nothing below needs the document**.

| Accessor | When computed | Cost on access (M, `probe_images_lazy.py`, 580-word page) | View or copy |
|---|---|---|---|
| `cells/shapes/images/widgets/hyperlinks` table open | on call | ~10 µs | view over page storage (`docling_pdf.cpp:1926-1970`) |
| numeric column (`x0` …) | first read | 30 µs, then 1 µs | C/C++/Rust: strided view; Python: `memoryview`, zero-copy |
| text column (`text()`, `font_name()` …) | span index on first read (`lazy_spans`, `:296-301`) | 56 µs first, 13 µs after | C/C++/Rust: spans; **Python: a new `list[str]` every call** (`native.cpp:388`) |
| shape bounds `x0…y1` | first read (`bounds_once`, `:364`) | ~3 µs | view |
| `timings()` | copied at table open (`:1962`) | small | copy |
| `text(mode)` | built once per mode (`:2094`) | 10 µs first, 1 µs after | Python/C++/Rust: a copy of the string each call |
| `encoded_images()` / `encoded_image(i)` | **every call** (`:2160`) | 15 µs here (passthrough JPEG); a Flate image is **JPEG-encoded on each call** | new buffer per call |
| `render(scale/config)` | **every call** (`:557`); crop = full render then cut (`:561-562`) | 76 ms first, 29–35 ms after (scale 1/2) | `Image` owns RGBA pixels; Python `memoryview` |
| eager render | in the worker | free if the config matches | shared pixels |

**After close (M):** with the run closed, the document unloaded and the parser closed, `cells`, `text`,
`render` and `encoded_images` on a held page all work. After `page.close()` the wrapper raises `ClosedError`;
tables and columns taken before keep working (they retain the storage). Lazy calls can fail only for content
not kept — `MISSING_CONTENT` (no line cells, shapes, bitmaps, image bytes, or not `renderable`) — or out of
memory; an empty encoded image is returned, not raised (7 of 1,207 rows, §6).

**7.28.0** (R): `PageParseResult.get_page(content_config)` built the whole pydantic `SegmentedPdfPage` on call
in the consumer thread (`pdf_parser.py:1527`, `:833`), including, by default (`include_bitmap_bytes=True`,
`:404`), a Pillow decode, RGBA conversion and PNG re-encode of every visible bitmap (`:751-830`); `get_image()`
rendered per call. So old = one heavy materialisation per page; new = cheap per-accessor reads.

**Recommend:** put this table in spec §1.4/§7 (it is the "zero-copy" cost list L62 (c) asked for). No decision.

## 6. "No decoding of images" (B35)

**Who is "the client".** In audit-1 §2.3 "the client decodes" means the program that calls docling-pdf (Docling's
PDF backend, or any user code): decoding moved out of the library into its caller.

**7.28.0 gave** (R, M): (i) embedded bitmaps: `bitmap_resources[i].image`, a docling-core `ImageRef` built by
`ImageRef.from_pil(pil.convert("RGBA"))` (`pdf_parser.py:774-805`) — a PNG **data URI**; `pil_image` decodes that
PNG again on access (`docling_core/.../reference.py:239-266`) and refuses a PNG above 20 MiB
(`settings.py:22`). Probe: 1,155 of 1,203 visible placements had a PNG data URI; none had a cached PIL image
before access; all decoded as RGBA. 48 were placeholders (no image). (ii) page image:
`get_image(scale, cropbox)` → PIL RGBA.

**HEAD gives** (all four bindings): (i) `encoded_images()` → `EncodedImage{format JPEG|JPX|JBIG2|CCITT|RAW,
color_model GRAY|RGB|CMYK|BILEVEL|OTHER, width, height, bits_per_component, box, name, bytes}` (spec §8.3/§9,
`pyi:1481`, `hpp:965`, `page.rs:244`, L79 A2). The bytes are the codec stream for JPEG/JPX/JBIG2, a **lossy JPEG
re-encode for Flate images** (`page_image.h:375-397,437-480`), raw samples for RAW; masks (`/SMask`) are not
applied. (ii) `render()` → `Image`, RGBA8 straight alpha, `pixels` memoryview (L80 A3). There is **no PIL
helper** in the native API: the user builds `PIL.Image.frombuffer("RGBA", (w, h), img.pixels, "raw", "RGBA",
img.stride, 1)` or, for encoded images, `Image.open(BytesIO(bytes))` / `Image.frombytes(mode, …)` with a mode
mapping of their own. The only `to_pil`/PIL renders live in the v7-shaped Python editor
(`_pdf_document.py:322-337`, `pdf_editor.py:221-240`), which L184 D1 removes.

**Coverage (M, 60 documents):** Pillow decodes 1,159 of 1,207 HEAD rows (the 4 extra are invisible placements
7.28.0 skipped); the 48 failures are the same kinds as 7.28.0's placeholders: 41 CCITT (bytes labelled
bilevel, no Pillow path), 7 empty (re-encode failed). Corpus-wide B35 counts 9 % unusable (JBIG2, CCITT,
`/Indexed`, bpc ≠ 8). CMYK JPEG colour correctness was not checked.

**Proposal: one decoded-image type for both kinds.**
- Native: `dpdf_page_decoded_image(page, index, max_pixels, &image, err)` returning the existing
  `dpdf_image_t` (RGBA8, same as `render`): decode `/Decode`, bpc 1–16, `/Indexed`, ICC (lcms2), CMYK,
  DeviceN, `/SMask`/`/Mask`/stencil applied. C++ `Image Page::decoded_image(std::size_t i) const`; Rust
  `Page::decoded_image(&self, i) -> Result<Image>`. Needs `keep_image_bytes` or `renderable` (the samples are
  then kept, `docling_pdf.cpp:996`), else `MISSING_CONTENT`. Lazy: decoded on call, not cached (the caller holds
  the `Image`).
- Python: the same plus **`Image.to_pil()`** (Pillow is already the wheel's one dependency, L181):
  `frombuffer` over `pixels`, zero-copy, keeps the native image alive. Then `page.render(cfg).to_pil()` and
  `page.decoded_image(i).to_pil()` are the uniform pair; `EncodedImage` stays for lossless pass-through.
- Decoders: all already in the tree for rendering — libjpeg (`utils/jpeg`), OpenJPEG (`utils/jpx`), pdfium
  JBIG2 (`src/third_party/pdfium_jbig2`), CCITT (`utils/ccitt`), qpdf for Flate/LZW/RunLength, lcms2 and
  `device_cmyk.h` for colour. The work is the plumbing from an `IMAGES` row to the render path's decoded
  samples (`bitmap_instruction`, `render_instructions.h:822-856`) and a pixel cap.
- Cost/risk: ~1–2 weeks across four bindings plus conformance rows; output is RGBA at 4 bytes per pixel, so
  `max_pixels` (default e.g. 100 M px) is required — a 1 MB JBIG2 can describe a gigapixel image (audit-5 P-cases);
  colours follow the renderer, not Pillow, so pixels differ from 7.28.0's PIL path for CMYK/ICC (better, but a
  documented difference under L139).
- **Decisions for the user:** (i) adopt this shape (recommended); (ii) v1 or post-v1 — B35 is post-v1 today;
  Docling's `get_embedded_image` (`docling_parse_backend.py:210-258`) needs decoded pixels when
  `generate_picture_images` is on, so I recommend **v1** if Docling integration is in v1, else at least
  `Image.to_pil()` in v1 (one small method).

## 7. Form data

**7.28.0.** Low level: `PdfAnnotations.form` = the catalog's `/AcroForm` dictionary dumped to JSON by the generic
walker (`2c1d106:src/parse/qpdf/annots.h:47-70`, `to_json.h:150-300`): `/Fields` tree with `/Kids`, `/T`, `/V`,
`/FT`, `/Ff`, `/Rect`, `/DA`, `/DR`, `/NeedAppearances`, `/SigFlags`, `/XFA`; `/P`, `/Parent`, `/Annots`, `/B` and
pages skipped; every stream (appearances, XFA packets) as `"N 0 R [stream]"`; depth ≤ 32, no node budget. Probe
(M): `registration.pdf` 5.7 KB JSON, 15 fields; `f1040.pdf` 72.6 KB, XFA as 11 stream references, 427 skip
markers; a signed file 85.9 KB with the signature's binary `/Contents` as garbled text. High level: page
widgets (§2.2), editor `get_fields()` (typed dict per field, `2c1d106:pdf_editor.py:280-293`), editor page
annotations (raw widget dicts).

**HEAD.** High level: parser `WIDGETS` (Docling's form surface, L88: `form_field_model.py:159,181`); editor
`get_fields()` JSON text in all four bindings (`docling_pdf.cpp:3372`, `hpp:2254`, `native.cpp:1819`,
`editor.rs:974`) with name, partial/alternate name, `/FT`, kind, value, default, flags, read-only, choices,
states, rects, pages (`form_ops.h:365-428`). Low level: editor page annotation JSON (raw widgets), and
`root_object` / `get_object(object_id, depth)` raw object JSON (`docling_pdf.h:562-566`). The parser's dump is
gone (**L161, user**).

**Missing or weak (M):**
- The raw form is reachable but **unbounded**: `root_object` cuts at 3 levels (`/Fields: ["<<...>>"]`), and
  `get_object(2422, depth=32)` on the 220 KB `f1040.pdf` returns **1.03 GB of JSON in 16 s with a 10.3 GB peak**
  (depth 16: 211 MB). 7.28.0's editor behaves the same (depth 16: 235 MB). The old parser dump stayed small only
  because it skipped `/P` and pages.
- `get_fields` lists rects but not per-widget pages or `/AS` (L88 already noted); on `registration.pdf` 14 of 15
  fields report **no page** although 17 widgets sit on page 1 (same in 7.28.0: pre-existing, qpdf's widget→page
  lookup).
- XFA content: not readable (stream references only), old and new.
- Parser has no typed fields and no field↔widget link except the field name (by L161's design).

**Proposal.** Two levels, stated in the spec: *high* = page `WIDGETS` (parser, per page) + `get_fields()` (editor,
document); *low* = editor raw object JSON. (1) Give the raw object JSON a node budget and skip `/P`/`/Parent`
like the parser's walker (`to_json(…, max_nodes)`, `src/parse/qpdf/to_json.h:319`; the editor's `object_json.h` has no budget) — a hostile-input fix for F1, v1.
(2) Post-v1: per-widget records in `get_fields` (page, rect, `/AS`, annotation `index` of §2.4), and an
optional `xfa_packets()` editor read with a byte limit if a user asks. **Decision:** (1) recommended for v1;
(2) post-v1. No return of the parser dump (L161 stands).

## 8. XMP and document metadata

**7.28.0.** Parser: `meta_xml` = the `/Metadata` stream with all `\r`/`\n` removed, whitespace runs collapsed
and invalid UTF-8 fixed (`2c1d106:src/parse/qpdf/annots.h:72-128`, `:93-99`). `PdfDocument.get_meta()`
(`pdf_parser.py:1126-1144`) wrapped it in docling-core `PdfMetaData`, whose `initialise()` runs one regex
`<ns:tag>value</ns:tag>` and keeps `data[tag] = value` (`docling_core/types/doc/page.py:1466-1486`). It is not a
real XMP parse: nested values (`dc:title`, `dc:creator` in `rdf:Alt`/`rdf:Seq`) and attributes are lost, and the
`/Info` dictionary is never read. Probe (M): two XMP files gave `data == {}`; a third gave 6 flat fields
(`Producer`, `CreatorTool`, `ModifyDate`, `CreateDate`, `DocumentID`, `InstanceID`). The parser had **no**
`/Info` access. The editor had `metadata` (`/Info` strings, `2c1d106:_pdf_document.py:827`) and `xmp_metadata`
(`:832`). Docling calls none of these (grep in `docling_release`: no `get_meta`, `meta_xml`, `PdfMetaData`).

**HEAD.** Parser and editor share `DocumentInfo` (four bindings): `xmp` raw packet bytes (**L87, user**;
`docling_pdf.h:480`, `hpp:1088`, `pyi:1547`, `info.rs:141`), `xmp_text` decoded by BOM/XML declaration
(`docling_pdf.h:486`), and the `INFO` table: every string entry of `/Info`, UTF-8, sorted (spec §8.8;
`hpp:1162`, `pyi:1593`, `info.rs:246`) — **new for the parser**. Dates are raw (`D:20080508101017+09'00'`).
Editor writes: `add_metadata`, `set_xmp_metadata`. The v7-shaped `metadata`/`xmp_metadata` dicts
(`_pdf_document.py:629-640`) go with L184 D1.

**Answer:** `PdfMetaData` was a convenience wrapper, not a better representation; HEAD's raw packet plus `/Info`
table carries strictly more. **Recommend:** keep L87 for v1, do not port `PdfMetaData`. Post-v1, if a user
asks: one typed `metadata()` on `DocumentInfo` (title, author, subject, keywords, creator, producer, creation
and modification dates parsed; `/Info` first, XMP `dc:`/`xmp:`/`pdf:` fallback), with a real XML parser that
refuses external entities and caps size. No decision needed now.

## 9. Non-threaded parser and random page access: confirmed gone

Grep at HEAD (`git grep` over `src include rust/docling-pdf/src docling_pdf app scripts tests`, excluding data):
no `DoclingPdfParser`, no `PdfDocument` parser class, no `get_page_decoder`, `load_all_pages`,
`get_page_with_timings`. The parser surface is `dpdf_parser_{create,load,page_count,unload,document_info}`,
`dpdf_request_*`, `dpdf_run_{create,total,next,cancel,cancel_document}` (`docling_pdf.h`); Rust `Parser`
`load/unload/page_count/document_info/run` (`run.rs:181-232`); no synchronous `page(n)` in C++ or Python
(`pyi`: `Parser.load/unload/page_count/document_info/run`). **Confirmed in all four bindings** (L62, L184 (4)).

Residue (none a parser random-access path):
- `PageRequest.pages(doc, [n])`: a one-page run, by design (results still arrive through the run).
- Engine: load-time page selection (`page_numbers`, `scheduled_run`, `load_document_from_bytesio`,
  `docling_threaded_base.h:114-178,346-398`), test/benchmark-only (audit-2 §2.1).
- The v7-shaped `docling_pdf.PdfEditor` / `_PdfDocument` (`_pdf_document.py:493`, `pdf_editor.py:292`
  `get_page`): editor paths, allowed, and removed by L184 D1. Note: `docling_pdf/compat/pypdf` is built on it
  (`compat/pypdf/_compat.py:23`), so D1 must move compat to `_native.PdfEditor` or drop it.
- `pypdfium2.PdfDocument` hits in scripts/tests are the comparison library, not ours.

## 10. Corrections to earlier reports

| Report | Said | Correct |
|---|---|---|
| L74 D1, B32, audit-5 R5 | `max_num_*` "unused since upstream #278" | never read since added in #208 (`f01ce84`) |
| audit-2 §2.1, L70 | `do_sanitization` "a debug switch" | a line-cell cache switch; output identical either way (M); wastes ≈ 5 % decode when line cells are off |
| audit-5 §4 table | attachments "reported as file specs, not read" | true for the parser; the editor returns the bytes in all four bindings, unbounded (512 MiB from 510 KiB, +1.5 GiB peak) |
| audit-1 §2.3 row 1 | old bitmaps "decoded RGBA" | Pillow-decoded, then stored as a PNG data URI; `pil_image` decodes the PNG again on access; same 48 unusable placements as HEAD's encoded bytes (M) |
| audit-1 §2.3 row 2 | form dump dropped | dropped (L161), but the raw `/AcroForm` stays reachable through the editor's object JSON, which can explode (1 GB from 220 KB) |
| audit-2 §2.1 B59 row | `annotations()` + `get_annotations()` | the dead chain also includes `load_annots`/`json_annots` and three `annots.h` extractors |

## 11. Decisions that remain

| # | Question | Recommendation | Who |
|---|---|---|---|
| 6b-1 | `max_num_*` | delete; real limits under F1 | user (closes L70 A2's open half) |
| 6b-2 | Annotation model | adopt §2.4 post-v1; delete the B59 chain now | user (model); in-plan cleanup (deletion) |
| 6b-3 | Attachment limit | `max_bytes` on `get_attachment` before the ABI freeze; annotation files post-v1 | user |
| 6b-4 | `do_sanitization` / `orig` | nothing lost; run the line-cell cache only when asked, then delete the switch; spec the text folds | host (perf cleanup); user only for a raw-text field |
| 6b-5 | Lazy fields | document §5's table in the spec | host |
| 6b-6 | Decoded images | `decoded_image(i)` + `Image.to_pil()`; v1 if Docling integration is v1, else `to_pil()` only | user |
| 6b-7 | Forms | node budget on object JSON (v1); per-widget records in `get_fields` (post-v1) | user |
| 6b-8 | Metadata | keep raw (L87); typed `metadata()` only on demand | none now |
| 6b-9 | Parser random access | confirmed gone; move compat off the v7 editor with D1 | host (with D1) |

**Not checked:** Windows/Linux; colour correctness of CMYK/ICC images; rotated-page link boxes against the
editor's `/Rect` (read only); the decoded-image plumbing cost (estimate, not prototyped); C++ and Rust laziness
was read from the C layer they wrap, not timed.
