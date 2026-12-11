# Step 5c part 3 idiom check: C, C++, Python and Rust

Read-only check of the API at `6e1d136` (scoping §4, L206): does each binding read as natural code in its
language, within plan §3 "One API spec"? Two agents: 5a wrote C and C++ (sections 1 and 2, as drafted), 5b Python
and Rust (sections 3 and 4) and the merge. Nothing in the repo was changed by the check.

How: a clone at `6e1d136` in `/tmp/step5c3/idioms/src`. C and C++: built Release with the C API on and Python off
in `/tmp/step5c3/idioms/build/`; the tasks and probes in `/tmp/step5c3/idioms/c/` and `/tmp/step5c3/idioms/cpp/`,
Apple clang 21 (`-std=c99` and `-std=c++20`, `-Wall -Wextra -Wpedantic`). Python: `_native` built from the same
clone in `/tmp/step5c3/idioms/build-py/` (Release, C API and Python on, the repo venv's Python 3.15 and nanobind),
a package copy on `PYTHONPATH` (`/tmp/step5c3/idioms/py/pkg`), the tasks and probes in `/tmp/step5c3/idioms/py/`
(`tasks.py`, `probes.py`, `typed.py`, the last under `mypy --strict`). Rust: a scratch crate in
`/tmp/step5c3/idioms/rust/` with a path dependency on the clone's `rust/docling-pdf`, Rust 1.100.1, linked to the
C build's library (`src/main.rs` the tasks, `src/bin/probe_*.rs` the probes, three of which must not compile). All
runs use `tests/conformance/` and `DOCLING_PDF_RESOURCES` pointing at the clone's `docling_pdf/pdf_resources`.

Line numbers: `h` is `include/docling_pdf.h`, `hpp` is `include/docling_pdf.hpp`, `spec` is `docs/api/spec.md`,
`plan` is `docs/plans/standalone-multilanguage-bindings.md`; Python and Rust cite `docling_pdf/…` and
`rust/docling-pdf/src/…` (`editor.rs`, `page.rs`, `run.rs`, `error.rs`, `info.rs`, `lib.rs`).

Tasks: **A** parse `content.pdf` with 8 threads, read word text and boxes (and the two new timing steps); **B** render
page 1 at scale 2 (and once through a render config with `glyph_bbox_cache_capacity`); **C** open `editor.pdf`,
rotate page 1, write to a file (and read `to_bytes`); **D** `offset_crop.pdf` page 2 (`/Rotate 90`): the link box
from the page frame to PDF user space and back, then the user-space rect into the editor's `add_link`; **E**
`annotations.pdf` page 1: the annotation table (parser and editor view), a crop at scale 3, and decoded image 0 of
`images.pdf` page 1.

Results, the same in all four languages: A prints the words (`Range 72.00 717.52 107.35 728.62`) and both timing
steps `>= 0` on every page; B gives 1224 x 1584, stride 4896; C writes a 2,184-byte PDF; D maps `240 350 260 450`
(page frame) to `100 300 200 320` (user space, the stored `/Rect`) and back exactly; E lists annotation indexes 0,
2, 3, 4, 5 (`/Link`, `/Square`, empty, `/Link`, `/Widget`), crops 300 x 150, decodes 256 x 256.

Each finding gives what a reader of that language expects, what the API does, the evidence, the ABI effect (none,
additive, breaking), the size and a recommendation (fix in part 3, provisional on the freeze list or an owner
question, backlog). The owner decides each (L206).

## 1. C

### 1.1 The tasks in short

```c
#define CHECK(call) do { dpdf_status s_ = (call); if (s_ != DPDF_OK) { /* print, release err, exit */ } } while (0)
#define ROW(col, T, i) (*(const T*)((const char*)(col).data + (i) * (col).stride))

/* A */
CHECK(dpdf_source_from_file(path, 0, NULL, 0, &src, &err));        /* no password: 0, NULL, 0 */
CHECK(dpdf_parser_create(8, 32, 0, &parser, &err));
CHECK(dpdf_parser_load(parser, src, &doc, &err));
CHECK(dpdf_request_create(doc, &req, &err));
CHECK(dpdf_run_create(parser, (const dpdf_request_t* const*)&req, 1, &run, &err));  /* cast, see IC5 */
for (;;) {
    CHECK(dpdf_run_next(run, &state, &d, &pno, &page, &err));       /* d, pno: required, see IC3 */
    if (state == DPDF_RUN_DONE || state == DPDF_RUN_CANCELLED) break;
    if (state == DPDF_RUN_PAGE_ERROR) { dpdf_error_release(err); err = NULL; continue; }  /* OK with *err */
    CHECK(dpdf_page_table(page, DPDF_TABLE_WORD_CELLS, &words, &err));
    CHECK(dpdf_table_column(words, "text", &text, &err));           /* and x0 ... y1 */
    for (int64_t i = 0; i < rows; ++i) { dpdf_span_t s = ROW(text, dpdf_span_t, i);
        printf("%.*s %.2f\n", (int)s.length, (const char*)s.data, ROW(x0, double, i)); }
    /* timings: compare a span with a literal by length and memcmp */
    if (s.length == 10 && memcmp(s.data, "page_total", 10) == 0) ...
}
/* B */
CHECK(dpdf_page_render(page, 2.0, &img, &err));
CHECK(dpdf_image_info(img, &w, &h, &stride, &fmt));                 /* NULL for stride, fmt is refused (IC3) */
CHECK(dpdf_render_config_create(&cfg, &err));
CHECK(dpdf_render_config_set_scale(cfg, 2.0, &err));
CHECK(dpdf_render_config_set_glyph_bbox_cache_capacity(cfg, 0, &err));
CHECK(dpdf_page_render_with_config(page, cfg, &img2, &err));
/* C */
CHECK(dpdf_editor_open(src, DPDF_EDITOR_PRESERVE_PAGE_LABELS, &ed, &err));
CHECK(dpdf_editor_rotate_page(ed, 1, 90, &err));
CHECK(dpdf_editor_write_to_path(ed, "out.pdf", &err));
/* D */
CHECK(dpdf_page_to_user_space(page, fx0, fy0, fx1, fy1, &ux0, &uy0, &ux1, &uy1, &err));   /* 10 parameters */
CHECK(dpdf_page_from_user_space(page, ux0, uy0, ux1, uy1, &bx0, &by0, &bx1, &by1, &err));
const double rect[4] = {ux0, uy0, ux1, uy1};                        /* the editor wants double[4] (IC2) */
CHECK(dpdf_editor_add_link(ed, 2, rect, 1, &err));
CHECK(dpdf_page_view_box(view, DPDF_BOX_CROP, crop, &err));          /* out: double[4] */
/* E */
CHECK(dpdf_page_table(page, DPDF_TABLE_ANNOTATIONS, &annots, &err)); /* index, subtype, rect_*, x0 ... y1 */
CHECK(dpdf_page_crop(page, 0, 0, 100, 50, 3.0, &img, &err));
dpdf_page_release_render_cache(page);
CHECK(dpdf_page_decoded_image(page, 0, &img, &err));
CHECK(dpdf_page_view_annotation_table(view, &annots, &err));        /* the view's: no x0 ... y1 */
CHECK(dpdf_page_view_annotations(view, &json, &err)); dpdf_text_release(json);
```

What reads well: one status per call, `err` last and optional, release functions that take NULL, named flags on
`dpdf_editor_open`, the field name in a runtime error (`unknown field 'rect_X0' for this table`), the dtype in the
column for a check. What a C reader notices: every call needs the check macro (normal for C); a strided column needs
a row macro; a span needs `%.*s` and a length-plus-`memcmp` compare (zero-copy by design, no finding); a wrong
column type (an I32 field read as `double`) compiles and reads garbage unless the caller checks `dtype` (C has no
generics; the dtype field is the guard, no finding).

### 1.2 Kept audit-4 findings, re-checked

| # | Then | Now | Evidence |
|---|---|---|---|
| C1 | Good: status codes, `err` last, opaque counted handles, `extern "C"`, visibility macro, NULL-tolerant release | **Still true.** | h:33-55, h:172-186, h:14-24 |
| C2 | `dpdf_run_next`: `OK` with `*err` set on a page error | **Changed (documented, L190).** The header says it (h:407-410), spec §6.2's state table says it (spec:690). Left over: spec §1.3's general rule ("on success `*err` is NULL", spec:71) has no pointer to the exception; see IC10 | h:407-410; spec:71, spec:690 |
| C3 | Three bare booleans on `dpdf_editor_open` | **Gone.** `uint32_t flags` with `DPDF_EDITOR_STRICT`, `_READ_ONLY`, `_PRESERVE_PAGE_LABELS`; an unknown bit is refused. The same pattern remains on other calls: IC1 | h:572-582 |
| C4 | Enums as ints on the parser, as strings on the editor | **Still true.** Eight string kinds in ten parameters (scoping §5.2 (1), Q84). New fact: a wrong string is `INVALID_EDIT`, a wrong int is `INVALID_ARGUMENT`: IC4 | h:641, h:612, h:698-709, h:816-834; probe |
| C5 | `dpdf_request_t`, `dpdf_render_config_t` without `retain` | **Still true, documented** (typedef comments; spec §6.1 and §7 "caller-owned builder"). `dpdf_error_t` has none either. Left over: spec §1.2's first rule says every handle is counted (IC10). No reader cost beyond that line | h:174, h:177, h:182; spec:37, spec:626, spec:741 |
| C6 | JSON out with no schema | **Still true.** The input dictionaries have a schema (`docs/api/schemas/pdf-dictionary.v1.schema.json`, h:859); the reads do not: `get_fields`, view `annotations`, `add_annotation`'s created JSON, `get_object` / `trailer` / `root_object`, `viewer_preferences`, `structure_tree`. This is Q86 | h:556-562, h:616-623, h:869-870, h:910-912, h:942-945 |

### 1.3 New C findings

**IC1. Bare booleans remain on other calls (the C3 pattern).** A C reader expects a call to say what each literal
means, as `dpdf_editor_open` now does. What the API does: `dpdf_editor_overlay_page(ed, 1, view, true, false, NULL,
true, false, &err)` (over, fit, ctm, crop, expand; h:681-684), `dpdf_editor_remove_page(ed, 1, false, true, &err)`
(h:630), `dpdf_page_shape_lines(page, true, false, tol, ...)` (h:469), `dpdf_editor_set_output_options(ed, true,
"generate", false, ...)` (h:613), three each on `add_text_field`, `add_checkbox`, `add_choice_field`,
`add_radio_group` (h:772-787), one on `append` (h:674). Classes (scoping §5.1): `overlay_page` shim (frozen),
`remove_page` and `append` core, `shape_lines` parser (frozen), the rest provisional. ABI: breaking. Size:
`overlay_page` alone as a flags word like `editor_open` is about 40 lines in C plus the three bindings' call sites
and the C runner's row parser. **Recommendation:** fix in part 3 for `overlay_page` only (four booleans and a
pointer in one frozen call, the case C3 fixed); keep `remove_page` and `shape_lines` (two booleans with distinct
names in the other three languages); the provisional ones stay provisional.

**IC2. A box has four C forms, and spec §1.11 names one.** A C reader expects one way to pass a rect. What the API
does: four scalars in (`dpdf_page_from_user_space`, `dpdf_page_crop`, `dpdf_page_intersects`,
`dpdf_render_config_set_crop`: h:430, h:458, h:462, h:354), four out pointers (`dpdf_page_box`, the converters'
results: h:426, h:430), `double[4]` in (`add_link`, `add_text_field` and the other field adders,
`dpdf_field_changes_t.rect`: h:873, h:772, h:804), `double[4]` out (`dpdf_page_view_box`, h:937), and scalars named
left, bottom, right, top (`set_page_box`, h:641). Task D shows the cost: the converter's four outputs are packed by
hand into an array for `add_link`, and the crop box comes back as an array where `dpdf_page_box` gives four
pointers. Spec:514 says "C passes them as four arguments", which is wrong for the editor. ABI: none for the doc fix;
breaking to unify. Size: one spec sentence. **Recommendation:** fix the spec sentence in part 3 (four arguments on
the parser, `double[4]` left, bottom, right, top on the editor); no ABI change.

**IC3. Getters with several outputs refuse NULL for an output the caller does not need.** A C reader expects to
pass NULL for an unwanted output (the common C idiom). What the API does: `dpdf_image_info(img, &w, &h, NULL, NULL)`
returns 20 with no message (the call has no `err`); the same for `dpdf_encoded_image_info` (ten outputs),
`dpdf_document_info_encryption` (seven), and `dpdf_run_next` with NULL `doc` and `page_number` (20, "doc is NULL"),
which a one-document caller does not need. Evidence: `src/capi/docling_pdf.cpp:2474`, `:2503`, `:2589`; probe
output `run_next with NULL doc and page_number -> status 20: doc is NULL`; task B hit it first. ABI: additive
(accepting NULL where it is refused today). Size: about 30 lines and one spec rule. **Recommendation:** backlog.

**IC4. A wrong value is `INVALID_EDIT` as a string, `INVALID_ARGUMENT` as an int.** A C reader expects one category
for "I passed a value the call does not know". What the API does: `dpdf_editor_set_page_box(ed, 1, "CropBox", ...)`
-> 10 (`unknown page box 'CropBox': expected media, crop, bleed, trim or art`), `set_output_options(..., "Generate",
...)` -> 10; `dpdf_page_box` with an unknown `DPDF_BOX_*` int -> 20 (spec §7), a negative cache capacity -> 20. Spec
§1.3 documents the editor's form ("an option value it does not know", spec:84), so this is by design; Q84 (c) as
drafted says a refused value is `INVALID_ARGUMENT`, which would change it. A caller that treats 20 as "my bug" and 10
as "the document refused the edit" files a typo as a document problem. ABI: breaking (a category). Size: small with
Q84, a handful of lines in the editor's option parsing. **Recommendation:** provisional on the freeze list, decided
with Q84 (int enums remove the case; under Q84 (c) choose the category).

**IC5. The natural `&req` for one request draws a warning.** A C reader passes `&req` for a one-element array. What
the API does: `requests` is `const dpdf_request_t* const*` (h:404); C has no implicit conversion from
`dpdf_request_t**`, so clang warns ("discards qualifiers in nested pointer types"; probe `c/probe_const.c`). The fix
in user code is `const dpdf_request_t* reqs[] = {req};` (what audit-4 wrote) or a cast. Not checked with GCC. The
same holds for the `const char* const*` lists (`add_metadata`, `update_form_field_values`, `remove_annotations`)
when the caller has a `char**`. ABI: none. Size: one header comment. **Recommendation:** backlog (doc).

**IC6. No password is `0, NULL, 0`, and 0 is not a named kind.** A C reader expects a named constant or a shorter
call for the common case. What the API does: `dpdf_source_from_file(path, 0, NULL, 0, &src, &err)`; the kinds are
`DPDF_PASSWORD_TEXT 1` and `_BYTES 2` (h:150-151); the header says the kind is ignored when the password is NULL
(h:237-239). Every C source creation writes the three placeholders. ABI: additive (`#define DPDF_PASSWORD_NONE 0`).
Size: one line and one spec row. **Recommendation:** backlog.

**IC7. The obvious count for `dpdf_page_decoded_image` fails on a page where the decode works.** A C reader looks
for the count next to the call. What the API does: `dpdf_page_encoded_image_count` needs `keep_image_bytes` and
returns 21 (`MISSING_CONTENT`) on a renderable page without it, where `dpdf_page_decoded_image(page, 0, ...)`
succeeds (probe: `encoded_image_count without keep_image_bytes -> 21`, then `decoded image 0 256x256`). The count to
loop with is the `IMAGES` table's row count; h:481 says "IMAGES row `index`" but not where the count comes from. C++
has the same shape (`encoded_images()` throws, `images().size()` is the count; hpp:1000, hpp:1020). ABI: none.
Size: one header line and one spec clause. **Recommendation:** fix in part 3 (doc).

**IC8. `glyph_bbox_cache_capacity` too large fails as `INTERNAL` with the message "vector".** New in part 3 (L234).
A C reader expects a refused size to say which option. What the API does: the setter takes any `int64_t >= 0`
(h:394-397, no upper bound by L188); a render with `INT64_MAX` returns 25 with the message `vector` (probe). Agent
1a reported it (implementation report, agent 1a's known limits item 2) and kept it as a new contract question. The
category `INTERNAL` matches spec §1.3 ("including out of memory"); the message is the cost. ABI: none (a message).
Size: a few lines where the cache reserves. **Recommendation:** fix in part 3 (message only, naming the option and
the value; category unchanged).

**IC9. Timing step names (C and C++).** New in part 3 (L231, L234). The steps are verb phrases (`decode_page`,
`create_word_cells`, `create_line_cells`, `render_page`, `make_page_decoder`); `page_total` is the one that is not.
Both languages find a step by comparing strings (C: length and `memcmp`; C++: `step[i] == "page_total"`); the
header lists the names in a comment (h:77-79, hpp:570-571), which is enough to find them. ABI: none (strings), but
an output change once frozen. **Recommendation:** provisional until Q89 (the owner's naming question) is answered;
no other change.

**IC10. Two spec §1 rules that the header contradicts.** A C reader learns the rules from §1 and meets the
exceptions per call. Spec:37 "Every handle is reference-counted", while `dpdf_request_t`, `dpdf_render_config_t`
and `dpdf_error_t` have no retain (C5); spec:71 "on success `*err` is NULL", while `dpdf_run_next` returns `OK` with
`*err` on a page error (C2). ABI: none. Size: two clauses. **Recommendation:** fix in part 3 (doc).

Checked, no finding: the converter names `dpdf_page_from_user_space` / `_to_user_space` read as directions from the
page's point of view and round-trip exactly on task D; `dpdf_page_crop` versus `DPDF_BOX_CROP` (one renders a
region, the other names a box; the types tell them apart); `dpdf_page_decoded_image` / `dpdf_page_encoded_image`
pair cleanly; the annotation calls (`dpdf_page_table(..., DPDF_TABLE_ANNOTATIONS)`,
`dpdf_page_view_annotation_table`, `dpdf_page_view_annotations` for JSON) have distinct names and types in C; the
three buffer forms (`dpdf_span_t` owned by a handle, `char*` with `dpdf_text_release`, `uint8_t*` with
`dpdf_bytes_release`) differ in type, so the compiler catches a wrong release; mixed index types (`int64_t` rows,
`size_t` image index) warn only under `-Wsign-conversion`.

## 2. C++

### 2.1 The tasks in short

```cpp
namespace dp = docling_pdf;
// A
dp::Parser parser({.threads = 8});
auto doc = parser.load(dp::Source::from_file(path));
auto run = parser.run({dp::PageRequest::all(doc)});
for (const dp::PageResult& r : run) {
  if (not r) { std::cerr << r.error()->what() << '\n'; continue; }
  auto words = r.page().cells(dp::CellKind::word_cells);
  auto text = words.text(); auto x0 = words.x0();                  // bind the columns: rows borrow
  for (std::size_t i = 0; i < words.size(); ++i) std::cout << text[i] << ' ' << x0[i] << '\n';  // size_t -> int64 (X2)
  std::cout << *std::ranges::max_element(words.x1()) ...;          // does not compile on a temporary: bind first
  auto t = r.page().timings(); auto step = t.step(); auto secs = t.seconds();
  for (std::size_t i = 0; i < t.size(); ++i) if (step[i] == "page_total") ...;
}
// B
auto run2 = parser.run({dp::PageRequest::pages(doc, {1}, {.renderable = true})});
dp::Image img = run2.next()->page().render(2.0);                   // safe in one expression; see ICPP1
dp::RenderConfig cfg{.scale = 2.0}; cfg.glyph_bbox_cache_capacity = 0;
page.render(cfg);
// C
dp::PdfEditor ed(dp::Source::from_file(path));
ed.rotate_page(1, 90);
ed.write_to_path("out.pdf");
auto bytes = ed.to_bytes();                                        // Column<std::uint8_t>
auto again = dp::Source::from_bytes(std::as_bytes(bytes.as_span())); // ICPP3
// D
auto links = page.hyperlinks();
dp::Rect frame{links.x0()[0], links.y0()[0], links.x1()[0], links.y1()[0]};
dp::Rect user = page.to_user_space(frame), back = page.from_user_space(user);   // back == frame: no operator== (ICPP5)
auto [px, py] = page.from_user_space(100, 500);
ed.add_link(2, user, 1);
auto crop = ed.get_page(2).cropbox();
// E
auto annots = page.annotations();                                  // AnnotationTable
dp::Image c = page.crop({0, 0, 100, 50}, 3.0); page.release_render_cache();
dp::Image d = page2.decoded_image(0);
std::string json = ed.get_page(1).annotations();                   // same name, JSON text (ICPP2)
dp::PdfEditorAnnotationTable t = ed.get_page(1).annotation_table();
```

Clean under `-Wall -Wextra -Wpedantic`. `Column<double>` is a `std::ranges::random_access_range` and `Run` a
`std::ranges::input_range` (static asserts pass). Designated initialisers, `enum class` kinds, typed exceptions
and the `&&`-deleted overloads (a column method on a temporary does not compile) read as modern C++.

### 2.2 Kept audit-4 findings, re-checked

| # | Then | Now | Evidence |
|---|---|---|---|
| X1 | Good: RAII, copy = retain, move-only `Parser`/`Run`/`PdfEditor`, typed exceptions, `enum class`, designated initialisers, `&&`-deleted overloads, `const` reads | **Still true**, with one gap in the `&&` rule: ICPP1 | hpp:167-200, hpp:373-405, hpp:1414-1500 |
| X2 | `at()` throws `InvalidArgumentError`, not `std::out_of_range`; `operator[]` takes `std::int64_t`, `size()` is `std::size_t` | **Still true.** Probe: `at(99999)` is not caught by `catch (const std::out_of_range&)`, it is `InvalidArgumentError 'row out of range'`; the natural `for (std::size_t i ...) col[i]` gives two sign-conversion warnings per line under `-Wsign-conversion` (off in `-Wall -Wextra`). ABI none; C++ source change. **Backlog** | hpp:365, hpp:373-380; spec:300 |
| X3 | Flags are `Column<std::uint8_t>` | **Still true.** Concrete cost: `std::cout << ltr[0]` prints the control character `^A`, not `1` (probe); `if (ltr[i])` works. Spec §8 fixes U8 as "0 or 1 for flags" in every language. ABI none; C++ source change (`Column<bool>` reading U8). **Backlog** | hpp:465, hpp:470-471, hpp:511; spec:797 |
| X4 | `to_bytes()` is `Column<std::uint8_t>`; `set_page_box` takes a string | **Still true, and wider:** see ICPP3 (byte types) and ICPP6 (string enums) | hpp:1830, hpp:1894 |
| X5 | A `PdfEditorPage` copy shares a live view that goes stale | **Still true, by design** (spec §11, `StaleHandleError`, the same in every language). **No change** | hpp:1701-1704 |

### 2.3 New C++ findings

**ICPP1. `const Page& p = run.next()->page();` compiles and reads freed memory.** A C++ reader of this SDK expects
the house rule (X1, spec:306-309) that a borrow cannot be taken from a temporary. What the API does:
`PageResult::page()` returns `const Page&` with no ref-qualifier (hpp:1399), and `next()` returns
`std::optional<PageResult>` by value (hpp:1433), so the reference dangles at the semicolon. No warning under `-Wall
-Wextra -Wpedantic`; the probe crashes (exit 139), and a memory-checking build reports use of a stack object after
its scope inside `handle::get` (hpp:187). `auto p = run.next()->page();` (a copy) and the one-expression form
`run.next()->page().render(2.0)` are safe. `error()` (hpp:1404) has the same shape. ABI: none (header only; an
added `Page page() const&&` returning a copy keeps every existing call compiling). Size: about 6 lines and one
spec clause. **Recommendation:** fix in part 3.

**ICPP2. `annotations()` is a table on `Page` and JSON text on `PdfEditorPage`.** A C++ reader expects one member
name to mean one thing across the two page types. What the API does: `AnnotationTable Page::annotations()`
(hpp:996), `std::string PdfEditorPage::annotations()` (hpp:1739), and the view's table is
`annotation_table()` (hpp:1748); the parser's `AnnotationTable` derives from `PdfEditorAnnotationTable` (hpp:548,
hpp:562), so the base class is named after the editor. The compiler catches a mix-up (probe 5: no conversion from
`std::string` to `AnnotationTable`), so the cost is reading, not wrong results. The names follow Python (pypdf's
`annotations`) and are the same in every binding, so a rename here is a rename everywhere. ABI: none for a comment.
**Recommendation:** backlog (doc: a "see also" line on each).

**ICPP3. Bytes go in as `std::byte` and come out as `std::uint8_t`.** A C++ reader expects bytes out of one call to
go into the next. What the API does: inputs are `std::span<const std::byte>` (`Source::from_bytes` hpp:1331,
`add_attachment` hpp:2270, `set_xmp_metadata` hpp:1990, `Password::bytes` hpp:1292); outputs are
`Column<std::uint8_t>` (`to_bytes` hpp:1830, `Image::pixels`, `EncodedImage::bytes`, `Source::bytes`) or
`std::vector<std::uint8_t>` (`get_attachment` hpp:2286). None of these compile (probes 1, 2, 4):
`Source::from_bytes(ed.to_bytes())`, `Source::from_bytes(std::vector<char>)`,
`ed.add_attachment("y", ed.get_attachment("x"))`; each needs `std::as_bytes(...as_span())` or
`std::as_bytes(std::span(v))`. ABI: none (header only); additive overloads taking `std::span<const std::uint8_t>`
and `const Column<std::uint8_t>&`. Size: about 20 lines. **Recommendation:** backlog.

**ICPP4. Python's keyword arguments became positional default chains on several editor calls.** A C++ reader of
this SDK expects the option structs it already uses (`DecodeOptions`, `RenderConfig`, `ShapeLineOptions`,
`AppendOptions`, `OverlayOptions`, `EditorOptions`). What the API does: `add_text_field(page_no, name, rect, value,
multiline, font_size, read_only, required, tooltip)` (hpp:2152): marking a field required is
`ed.add_text_field(1, "n", r, std::nullopt, false, 12, false, true)`; the same on `add_checkbox`,
`add_choice_field`, `add_radio_group`, `add_signature_field`, `draw_text`, `add_table_of_contents`, `add_images`,
`remove_page(int, bool clean, bool detach_references)` (hpp:1875) and `set_output_options(bool, string, bool)`
(hpp:1851). ABI: none; an options-struct overload is additive in C++. Size: about 15 lines per call. Most are
provisional (scoping §5.1). **Recommendation:** backlog.

**ICPP5. `Rect` and `Geometry` have no `operator==`.** A C++20 reader expects an aggregate value type to compare
(`= default`). What the API does: `page.from_user_space(page.to_user_space(r)) == r` does not compile (probe 3:
"invalid operands to binary expression"); task D compares four members by hand. Python's `Rect` lacks value
equality too (audit-4 P1, B80). ABI: none; additive, two lines. **Recommendation:** backlog, with B80.

**ICPP6. String enums in C++ where the SDK has typed enums.** Q84 (c) leaves typed enums in C++, Python and Rust
to this check. A C++ reader expects `enum class` for a closed set, as `PageBoundary`, `CellKind`, `ErrorCategory`
are. What the API does: `set_page_box(int, const std::string& box, const Rect&)` (hpp:1894) takes `"crop"` while
the same SDK names that box `PageBoundary::crop` and `PdfEditorPage::cropbox()`; `set_page_layout`,
`set_page_mode`, `set_page_label`'s style, `set_output_options`' `object_streams`, `Picture::colorspace` and the
page size names are strings too. A typo is a runtime `InvalidEditError` (IC4). ABI: none in C++ (additive
overloads); under Q84 (a) or (b) the C change carries over. **Recommendation:** decided with Q84; under (c),
backlog (additive `enum class` overloads for the three shim parameters: box, layout, label style).

**ICPP7. No `std::filesystem::path` overload for files.** A C++17/20 reader passes a `std::filesystem::path`. What
the API does: `Source::from_file(const std::string& utf8_path, ...)` (hpp:1317) and `write_to_path(const
std::string&)` (hpp:1840) take UTF-8 strings. On POSIX a `path` converts implicitly (probe compiles here); on
Windows `path::string_type` is `std::wstring`, so the same line does not compile, and `p.string()` gives the
active code page, not UTF-8, so a non-ASCII path fails. The portable form is
`reinterpret_cast<const char*>(p.u8string().c_str())`. Windows not run here (by the standard). ABI: none; additive
overload, about 10 lines. **Recommendation:** backlog.

Checked, no finding: the converters' rect and point overloads (`Rect`, `std::pair<double, double>` with structured
bindings) read naturally; `Page::crop(Rect, double)` is unambiguous next to `Geometry::crop` (the box) because one
is a call that returns an `Image`; `decoded_image(std::size_t)` beside `encoded_image(std::size_t)` and
`encoded_images()` (no plural for decoded, see IC7); `RenderConfig::glyph_bbox_cache_capacity` is `std::int64_t`
where a C++ reader might pass `std::size_t` (one cast, as `run_scaling` needed; signed keeps the C rule "below 0
refused"); the column iterator reports `input_iterator_tag` with a random-access concept, correct because `*it`
returns by value; spec §1.8's wrapper list (spec:292-296) omits `AnnotationTable`, `PdfEditorAnnotationTable` and
`PdfEditorPage` (a one-word doc gap, folded into IC10's doc fix).


## 3. Python

### 3.1 The tasks in short

```python
import docling_pdf as dp
from docling_pdf import PdfEditor

with dp.Parser(threads=8) as parser:                                     # A
    doc = parser.load(dp.Source.from_file(path))                         # parser.load(path) is a TypeError
    for r in parser.run([dp.PageRequest.all(doc)]):
        if not r: print(r.page_number, r.error); continue
        words = r.page.cells(dp.CellKind.word_cells)
        for w in words: print(w.text, w.x0, w.y0, w.x1, w.y1)          # row views
        texts, x0 = words.text(), words.x0                               # method (list[str]), property (memoryview): P4
        steps = dict(zip(r.page.timings().step(), r.page.timings().seconds))   # "page_total", "make_page_decoder"
page = next(iter(parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]))).page   # B
img = page.render(2.0); pil = img.to_pil()                               # RGBA 1224 x 1584, no copy
page.render(dp.RenderConfig(scale=2.0, glyph_bbox_cache_capacity=0))
with PdfEditor(path) as ed:                                              # C
    ed.rotate_page(1, angle=90)                                          # rotate_page(1, 90): TypeError (IPY2)
    ed.write("out.pdf")                                                  # write_to_path("out.pdf"): TypeError (IPY2)
    data = ed.to_bytes()                                                 # memoryview; Source.from_bytes(data): TypeError (IPY3)
link = page.hyperlinks()[0]                                              # D (offset_crop.pdf p. 2)
user = page.to_user_space(dp.Rect(link.x0, link.y0, link.x1, link.y1))
back = page.from_user_space(user)                                        # back == frame is False (P1)
ed.add_link(2, rect=[user.x0, user.y0, user.x1, user.y1], target_page_no=1)   # rect=user: TypeError (IPY1)
for a in page.annotations(): print(a.index, a.subtype, a.x0)            # E
crop = page.crop(dp.Rect(0, 0, 100, 50), 3.0); page.release_render_cache()
img = page2.decoded_image(0).to_pil()
json_text = ed.get_page(1).annotations                                   # a str property; ed.page(1).annotations() is the table (IPY5)
```

Results equal 5a's: A prints `Range 72.00 717.52 107.35 728.62` and both timing steps; B 1224 x 1584, stride 4896,
`to_pil()` mode RGBA; C 2,184 bytes, two pages again; D `240 350 260 450` to `100 300 200 320` and back; E indexes
0, 2, 3, 4, 5, crop 300 x 150, decoded 256 x 256 (RGBA through `to_pil`).

What reads well: `with` on every handle; iteration and `len` on tables and the run; row views with `float`/`bool`
fields; keyword arguments for every option (`PageRequest.pages(doc, [1], renderable=True)`,
`RenderConfig(scale=2.0, ...)`), so no boolean trap of IC1 exists in Python; typed exceptions with `category` and
`page_number`; `np.asarray(cells.x0)` zero-copy and strided (`<f8`, strides `(456,)`, `OWNDATA False`);
`to_pil()` retains its image (a pixel read after the `Image` wrapper is gone works); a page, a column and a row
view outlive their run, parser, `with` blocks and `close()` (probe: `page after parser gone: text 'Range 1-2...'`,
`column after table+page close: 72.0`). The stub types the tasks well: `mypy --strict` on them reports exactly
the three run-time mismatches IPY1, IPY3 and IPY4, nothing else.

### 3.2 Kept audit-4 findings, re-checked

| # | Then | Now | Evidence |
|---|---|---|---|
| P1 | `Rect` has no value equality and cannot be unpacked | **Still true** (B80). New cost: task D's round trip `back == frame` is `False` with equal fields, and a `Rect` cannot go where the editor takes a rect: IPY1. `RenderConfig(scale=2.0) == RenderConfig(scale=2.0)` is `False` too | `_native.pyi:210-245`; probe `P1 Rect ==: False`, `unpack: TypeError` |
| P2 | No `__repr__` | **Still true** (B80): `Rect`, `Page`, `PageResult`, `Geometry`, `Cell`, `RenderConfig`, `PdfEditorPage` print as `<docling_pdf._native.X object at 0x…>`; task D's print of a `Rect` shows nothing of it | probe |
| P3 | No `to_pil()`, no buffer protocol on `Image` | **Changed (L190): `to_pil()` exists** for rendered and decoded images (spec:1068, `_native.pyi:1395`). Left over: the plan's §9.3 sentence "`Image` exposes the buffer protocol" (plan:433) is not what was built: `memoryview(img)` is a `TypeError`; the buffer is `img.pixels` (3-D, `(h, w, 4)`), as the spec says. Doc only | probe `buffer protocol Image: TypeError` |
| P4 | `cells.x0` a property, `cells.text()` a method | **Still true, by spec** (§1.9 "Fields": a span field copies). No change | `_native.pyi:311-315` |
| P5 | Page numbers keyword-only | **Changed (L190, D5): page numbers are positional.** Every later parameter stays keyword-only by spec (§1.9 "Editor"), so `rotate_page(1, 90)` is still a `TypeError`: IPY2 | `_native.pyi:2104` |
| P6 | No slicing on tables | **Still true** (B80): `cells[0:2]` is a `TypeError`; negative `i` works | probe |
| P7 | Lower-case enum members | **Still true, by spec** (§1.9 "Names": the C++ names). Taste only; a rename would be breaking. No change | `_native.pyi:47-52` |
| P8 | `to_bytes()` is a `memoryview` | **Still true, by spec** (§1.9, no copy). The cost is on the input side: IPY3 | `_native.pyi:2080` |
| P9 | Good: context managers, `copy`, zero-copy numpy, no pickle | **Still true**, and lifetimes hold (see 3.1) | probe |
| P10 | A wrong password prints `ERR|` lines and leaks internal words | **Still true**, now two lines per door: `document.h:287 ... parsing of 1 from bytesio: invalid password` and `docling_threaded_base.h:348 could not decode bytesio object for key=1` for the parser; `PDF buffer: invalid password` for the editor. The exception text is the same internal text (`PasswordError: parsing of 1 from bytesio: invalid password`). Rust shows the same lines and text. L190 kept it; no backlog row exists | probe output |

### 3.3 New Python findings

**IPY1. A `Rect` does not go where the editor takes a rect.** A Python reader passes the `Rect` the converter or
the view returned. What the API does: `to_user_space` / `from_user_space` return `Rect` (`_native.pyi`, the
`:1692-1706`), the view's five boxes are `Rect`, but the editor's rect inputs are `Sequence[float]`:
`add_link(rect=)` (`_native.pyi:2188`), `set_page_box(bounds=)` (`:2108`), the five form adders, `add_uri`. So
task D's `ed.add_link(2, rect=user, target_page_no=1)` is a `TypeError`, and so is
`ed.set_page_box(1, box="crop", bounds=ed.get_page(1).cropbox)`, the editor's own read fed back to its own setter
(probe). `mypy --strict` reports it (`incompatible type "Rect"; expected "Sequence[float]"`). C++ and Rust take
`Rect` in both places (IC2 is the C side of the same split). The converters are new in part 2 for exactly this
chain (page frame to the editor's user space). ABI: none; additive in Python (accept `Rect` as well, or make `Rect`
a four-item sequence, which is B80's unpacking). Size: about 15 lines in `native.cpp` plus the stub and one test.
**Recommendation:** fix in part 3 (the `Rect` input only; the rest of B80 stays backlog).

**IPY2. The second argument of an editor call is keyword-only, also when it is the only one.** A Python reader
writes `ed.rotate_page(1, 90)`, `ed.write_to_path("out.pdf")`, `ed.get_attachment("x")`,
`ed.remove_annotations("/Link")`, `ed.add_js("...")`, `ed.encrypt("pw")`, as pypdf (which the editor's names come
from) takes them. What the API does: each is a `TypeError` ("incompatible function arguments", or
`takes 1 positional argument but 2 were given` for `encrypt`), because spec §1.9 makes every parameter after the
page numbers keyword-only; the module's own example writes `rotate_page(1, angle=90)` (`pdf_editor.py:8`). Python's
`write(target)` is positional, so the write has a way out; the others do not. ABI: none; making a keyword-only
parameter positional-or-keyword is additive (every existing call keeps working), so it can wait. Size: the
nanobind argument lists of about 15 calls and the stub. **Recommendation:** backlog (additive); the owner may
prefer part 3 for the one-argument calls (`write_to_path`, `get_attachment`, `remove_attachment`,
`remove_form_field`, `add_js`, `set_page_layout`, `set_page_mode`, `remove_annotations`) and `rotate_page`'s angle.

**IPY3. `Source.from_bytes` takes only `bytes`, while every byte output is a `memoryview`.** A Python reader feeds
one call's bytes into the next. What the API does: `Source.from_bytes(ed.to_bytes())` and
`Source.from_bytes(bytearray(...))` are `TypeError` (probe); `to_bytes()`, `Source.bytes`, `EncodedImage.bytes`
and `DocumentInfo.xmp` are `memoryview`s (P8). The stub says `data: bytes` (`_native.pyi:1854`), so `mypy`
flags a `memoryview` while a type checker without strict bytes would pass a `bytearray`. Spec:552 still says
"`bytes` only in 3c", a step limit that stayed. The Python editor accepts any bytes-like (`pdf_editor.py`
`_source`, `bytes(source)`), so only the parser door has the gap; `ed.source()` is the no-copy route. ABI: none;
additive (accept the buffer protocol). Size: about 10 lines and the stub. **Recommendation:** backlog.

**IPY4. `Image.to_pil()` is typed `-> object`.** A typed Python reader expects the spec's `PIL.Image.Image`
(spec:1068). What the stub says: `def to_pil(self) -> object` (`_native.pyi:1395`), so `img.to_pil().save("x.png")`
fails `mypy --strict` (`"object" has no attribute "save"`). New in part 2. ABI: none. Size: one signature override
in `native.cpp` (`nb::sig`) and the regenerated stub. **Recommendation:** fix in part 3.

**IPY5. `annotations` is a table method on `Page` and a JSON-text property on `PdfEditorPage`.** The Python side of
ICPP2, where the compiler does not help. What the API does: `page.annotations()` returns `AnnotationTable`
(`_native.pyi:1642`), `view.annotations` is a `str` property (`:2017`), and the view's table is
`view.annotation_table()` (`:2022`). On one editor, `ed.page(1).annotations()` is the table and
`ed.get_page(1).annotations` the JSON. `view.annotations()` raises `TypeError: 'str' object is not callable`, and
`for a in view.annotations` runs without error over characters (`['[', '{', '"', ...]`, probe). The type checker
catches both (`str` has no `index`). ABI: none for a docstring; a rename is a rename in every binding and freezes
with the view's class (Q88). Size: two docstring lines. **Recommendation:** backlog (doc: a "see also" on each),
as ICPP2.

**IPY6. `IoError` is not an `OSError`.** A Python reader catches a missing file with `except FileNotFoundError` or
`except OSError`. What the API does: `Source.from_file("nope.pdf")` raises `IoError`, whose bases are `Error`,
`RuntimeError` (`_native.pyi:139`, `:160`; probe: `is FileNotFoundError False OSError False`), so both handlers
miss it. ABI: none; additive (`IoError` also derives from `OSError`), with a one-line spec note. Size: a few lines
where `native.cpp` registers the exception types (`:811`). **Recommendation:** backlog.

**IPY7. The editor's closed value sets are plain `str` in the stub.** The Python side of ICPP6 and Q84. What the API
does: `set_page_box(box: str)`, `set_page_layout(layout: str | None)`, `set_page_mode`, `set_page_label(style=)`,
`set_output_options(object_streams: str = 'preserve')`, `Picture(colorspace: str)`, the page size names and the
standard font names; `box="CropBox"` raises `InvalidEditError` at run time (IC4), and the type checker passes it,
while the same SDK has `PageBoundary.crop`. Under Q84 (c) a stub-only `Literal["media", "crop", "bleed", "trim",
"art"]` per closed set would let a type checker refuse a typo at no run-time or ABI cost; under (a) or (b) the
binding gets real enums. ABI: none in Python. Size: one `nb::sig` per parameter. **Recommendation:** decided with
Q84; under (c), backlog (stub `Literal`s for the three frozen ones first: box, layout, label style).

Cross-language notes. IC4 holds in Python: a wrong string is `InvalidEditError`, a wrong enum value is a
`TypeError` before the call. IC7 is softer here: the docstrings say "needs keep_image_bytes" (`encoded_images`)
and "needs renderable or keep_image_bytes" (`decoded_image`), and the natural count is `len(page.images())`; the
doc clause of IC7 is still the residue. IC8 holds as is: `glyph_bbox_cache_capacity=2**63 - 1` raises
`InternalError('vector')` (B109). IC9, facts for Q89: a parser page's `TIMINGS` holds 28 to 37 steps on
`content.pdf`, among them `content_parse_interprete_total`, `decode_fonts_total`, `do_image_total` and dotted
sub-steps (`create_word_cells.erase_spaces`, `font: font-chars`), so `page_total` follows existing `*_total` names,
as agent 1a said; the header and spec name only the top-level steps. ICPP1 has no Python counterpart: a `Page`
keeps its page alive through reference counting after its result, run and parser are gone (3.1). ICPP3 is IPY3.
ICPP5 is P1. ICPP7 has none: `Source.from_file` and `write_to_path` take `os.PathLike`.

Checked, no finding: `decoded_image(-1)` is a `TypeError` (an unsigned index) where a table's `t[-1]` works (one
message, no wrong result); `PageResult.page` raises the page's error, as the spec says; one editor rotated from two
threads ends at 180 (calls serialised); `PdfEditor` is not a sequence (`len(ed)`, `ed.pages` fail; the pypdf shape is
`compat.pypdf`'s, where `len(reader.pages)` works); `compat.pypdf` writer `write(BytesIO)` returns pypdf's
`(False, stream)`; the Python editor's conveniences (`PdfEditor(path | bytes | stream | Path)`, `write(path |
stream)`, `"#rrggbb"`, `add_uri`) behave as spec §1.9 lists them.

## 4. Rust

### 4.1 The tasks in short

```rust
use docling_pdf::*;
let parser = Parser::new(ParserOptions { threads: 8, ..Default::default() })?;          // A
let doc = parser.load(&Source::from_file(path, None)?)?;
for r in parser.run(&[PageRequest::all(doc)])? {
    let r = r?;                                                       // Err: the run failed
    let page = match r.page() { Ok(p) => p, Err(e) => { eprintln!("{e}"); continue } };  // `r.page()?` does not compile: IRS1
    let words = page.cells(CellKind::WordCells)?;
    let (text, x0) = (words.text()?, words.x0()?);
    for i in 0..words.len() { println!("{} {}", text.get(i)?, x0.get(i).unwrap()); }   // Result and Option: R4
    for (t, x) in text.iter().zip(x0.iter()) { println!("{} {x}", t?); }               // `for x in &x0`: IRS2
    let t = page.timings()?;
    for (s, v) in t.step()?.iter().zip(t.seconds()?.iter()) { if s? == "page_total" { /* … */ } }
}
let page = parser.run(&[PageRequest::pages(doc, &[1]).renderable(true)])?            // B
    .next().expect("one")?.into_page()?;
let img = page.render(2.0)?;                                          // width() i32, stride() i64: R5
page.render_with(&RenderConfig { scale: Some(2.0), glyph_bbox_cache_capacity: 0, ..Default::default() })?;
let ed = PdfEditor::open(&Source::from_file(path, None)?, EditorOptions::default())?;  // C
ed.rotate_page(1, 90)?;                                               // no `mut`: R2
ed.write_to_path("out.pdf")?;
let again = Source::from_bytes(&ed.to_bytes()?, None)?;               // Bytes derefs to [u8]
let user = page.to_user_space(frame)?; assert!(page.from_user_space(user)? == frame);  // D
ed.add_link(2, user, 1)?;                                             // the same Rect type
let annots = page.annotations()?;                                     // E
let crop = page.crop(Rect { x0: 0.0, y0: 0.0, x1: 100.0, y1: 50.0 }, 3.0)?; page.release_render_cache();
let img = page2.decoded_image(0)?;                                    // count: page2.images()?.len()
let json: String = ed.get_page(1)?.annotations()?;                    // vs AnnotationTable: the types differ
```

Built with Rust 1.100.1 in a scratch crate (`/tmp/step5c3/idioms/rust/`, path dependency on the clone's
`rust/docling-pdf`, the build's library), no warnings. Results equal 5a's and Python's; the round trip compares
with `==` (`back equal true`), and `Rect`'s `Debug` prints the values.

What reads well: `Result` everywhere with `?`; struct options with `..Default::default()` (`ParserOptions`,
`RenderConfig`, `EditorOptions`, `AppendOptions`, `OverlayOptions`, `ShapeLineOptions`), so `overlay_page` and
`append` have no boolean trap; `Rect` and `Geometry` are `Copy + PartialEq + Debug`; the byte round trips compile
(`Source::from_bytes(&ed.to_bytes()?, None)`, `std::fs::write(p, &*bytes)`), unlike ICPP3. Ownership holds the
lifetimes: a `Page` from `into_page()` renders after its run, document and parser are dropped (probe: `612x792`); a
`PdfEditorPage` reads after its editor is dropped (it retains it); a view after `remove_page` is `StaleHandle`
(X5, by design); one `Page` rendered from four scoped threads, one `Arc<PdfEditor>` edited from another thread.
ICPP1's shape does not compile: `let page: &Page = run.next().unwrap()?.page().unwrap();` is E0716 ("temporary
value dropped while borrowed"), as are the documented borrows from temporary columns and images.

### 4.2 Kept audit-4 findings, re-checked

| # | Then | Now | Evidence |
|---|---|---|---|
| R1 | Good: `Result`, `Clone`/`Drop`, borrows tied to kept columns, `Iterator + FusedIterator` on `Run`, `Canceller` | **Still true** (see 4.1). Gaps: IRS1, IRS2 | `run.rs:545-598`, `page.rs:483-610`, `lib.rs:24-60` |
| R2 | Edits take `&self` | **Still true, documented** (`lib.rs:41-44`, `editor.rs:352`, spec §1.10 "Threads"): it is what makes `Arc<PdfEditor>` work (probe). **No change** | `editor.rs:606` |
| R3 | `to_bytes() -> Result<Source>` | **Gone.** `to_bytes() -> Result<Bytes>`, `Bytes: Deref<Target = [u8]> + AsRef<[u8]>`, retained, no copy; task C's round trip compiles | `editor.rs:35-48`, `:544` |
| R4 | `Column::get -> Option<T>`, `TextColumn::get -> Result<&str>` | **Still true, and wider:** `TextColumn::iter` yields `Result<&str>` (`page.rs:575`), so a zip of a text and a number column needs `?` per row (task A); `SpanColumn::get` is `Option` (`:602`). The `Result` guards UTF-8, which the library guarantees (spec §8 SPAN_UTF8). See IRS2 | `page.rs:503`, `:564`, `:575`, `:602` |
| R5 | Signed sizes from C | **Still true:** `Image::width() -> i32`, `stride() -> i64`, `Column::stride() -> usize`, page numbers `i32`. A caller of an image crate casts (`w as u32`). **Backlog** | `page.rs:498`, `:955-966` |
| R6 | Two levels of `Result` per page | **Still true, by spec** (§1.10 "Run"); defensible. Its main cost is IRS1 | `run.rs:471` |
| R7 | Strings for enums, JSON as `&str` / `String` | **Still true:** `set_page_box(page_no, box_name: &str, Rect)`; JSON reads are `String` (`get_fields`, the view's `annotations`, `add_annotation`'s result). Under Q84 (c), a Rust enum for a value set is a Rust-source change (no overloading); free until the crate is published (5c), breaking for Rust callers after. Q84, Q86 | `editor.rs:615`, `:433`, `:1022`, `:1156` |

X findings as they touch Rust: X2 has no counterpart (`get(usize) -> Option<T>`); X3 does: flags are `Column<u8>`
(`left_to_right` row 0 reads `Some(1)`, probe), so a test is `== Some(1)` or `!= 0`; backlog with X3. X4 is R3 and
R7. X5 holds by design (probe above).

### 4.3 New Rust findings

**IRS1. `let page = r.page()?;` does not compile.** A Rust reader propagates a page error with `?` in a function
returning `docling_pdf::Result`. What the API does: `PageResult::page()` returns `Result<&Page, &Error>`
(`run.rs:471`), and there is no `From<&Error> for Error`, so `?` fails with E0277 ("`?` couldn't convert the error
to `docling_pdf::Error`"; probe `probe_q.rs`). The crate's own example and audit-4 write a `match` or
`let Ok(page) = r.page() else`. `Error` is `Clone` (`error.rs:61`), so the conversion is a clone. ABI: none;
additive. Size: about 5 lines and one test. **Recommendation:** fix in part 3 (it is the documented main loop of
every consumer).

**IRS2. Columns are not iterable by reference and not indexable.** A Rust reader writes `for x in &x0`, `x0[i]`
and `x0.iter().zip(text.iter())`. What the API does: `for x in &column` is E0277 (`&Column<f64>` is not an
iterator), `column[0]` is E0608 (probe `probe_iter.rs`); every scalar read is `x0.get(i).unwrap()` (task A and D
need eight), and a text row in a zip is `t?` (R4). `iter()` exists and works. ABI: none; additive (`IntoIterator for
&Column`, `&TextColumn`, `&SpanColumn`; `Index<usize>` on `Column`, panicking out of range as slices do). Size:
about 30 lines. **Recommendation:** backlog (with R4).

**IRS3. Four enum getters panic on a value newer than the crate, and the spec does not say whether output enums can
grow in ABI 1.** A Rust reader expects a library getter not to panic. What the crate does: `Image::format`,
`EncodedImage::format`, `EncodedImage::color_model` and `Encryption`'s method map an unknown C value to `panic!`
("... is newer than this crate", `page.rs:971`, `:1074`, `:1085`, `info.rs:67`), while `ErrorKind` is
`#[non_exhaustive]` and maps an unknown status to `Internal` (`error.rs:8`, `:54`). Today the panic cannot happen
(ABI 0, the crate and library ship together). After the freeze a wrapper requires only equal ABI versions
(spec §1.6, `lib.rs:117`), and §1.6 says the surface grows by adding functions but not whether a new
`DPDF_PIXEL_*`, `DPDF_IMAGE_FORMAT_*`, `DPDF_COLOR_MODEL_*` or encryption-method value may appear within ABI 1.
If it may, an ABI 1 library newer than the crate aborts a Rust program in a getter; C++ (a cast) and Python (the
enum conversion, not run here) have the same question. ABI: none (a contract sentence); for Rust, a non-panicking
form (an `Other(i32)` variant or `#[non_exhaustive]` plus a fallback) changes the crate's types, free before
its first publication (5c). Size: one spec sentence; about 20 lines if values may grow. **Recommendation:** fix in
part 3: one §1.6 sentence (output value sets closed in ABI 1, or open), and if open, the four getters stop panicking
before the crate is published. A new owner question at the freeze-list stop.

**IRS4. `PageRequest::options()` drops an earlier `renderable(true)` or `eager(...)` without an error.** A Rust
reader expects builder calls to add up. What the API does: `.renderable(true).eager(cfg).options(DecodeOptions {
keep_image_bytes: true, ..Default::default() })` leaves `renderable` false and no eager render (`run.rs:369-384`;
probe: `renderable after .options(): false`). The doc comment says "All decode options at once, `renderable`
included". A lost `renderable` fails later as `MissingContent`; a lost `eager` fails nowhere and only costs the
eager render. ABI: none. Size: a doc line, or order-independent fields (a few lines). **Recommendation:** backlog
(doc).

**IRS5. Positional chains and bare booleans on the editor.** The Rust side of IC1 and ICPP4. A Rust reader expects
the option structs the crate uses elsewhere. What the API does: `ed.remove_page(1, false, true)` (`clean`,
`detach_references`; core, `editor.rs:593`), `set_output_options(true, "generate", false)` (`:553`), and five calls
under `#[allow(clippy::too_many_arguments)]` (`draw_text`, `add_text_field`, `add_checkbox`, `add_choice_field`,
`add_radio_group`; `editor.rs:718`, `:1254`, `:1288`, `:1318`, `:1358`): marking a text field required is
`ed.add_text_field(1, "n", r, None, false, 12.0, false, true, None)`. `overlay_page`, `append` and `shape_lines`
already take structs. ABI: none; a Rust-source change (no overloading), free until the crate is published.
**Recommendation:** backlog; the frozen `remove_page` keeps its two named booleans, as 5a kept them in C.

Cross-language notes. IC4 holds in Rust (`set_page_box(1, "CropBox", …)` is `InvalidEdit`, probe). IC7 is stated
in the Rust docs (`encoded_images`: "`MissingContent` without `keep_image_bytes`", `page.rs:303`); the count is
`images()?.len()`. IC8 holds (`Internal` `"vector"`, probe). IC9 as in Python. ICPP2 is caught by the types
(`AnnotationTable` against `String`). ICPP3, ICPP5 and ICPP7 have no Rust counterpart (`&[u8]` throughout,
`PartialEq` on `Rect`, `impl AsRef<Path>` with a UTF-8 check). IC6's shape is mild here: every
`Source::from_file(path, None)` carries the `None`.

Checked, no finding: `Parser` and `Run` are `Send` and not `Sync` (documented, compile-fail doctests); `Drop` of a
`Run` cancels it; `Error` implements `std::error::Error` and `Display`, so `Box<dyn Error>` mains work; the
converters' point forms are `from_user_space_point` / `to_user_space_point` (no overloading in Rust, spec §7's Rust
column); `RenderConfig::glyph_bbox_cache_capacity` is `i64` (negative refused at use, as C).

## 5. All findings

Sorted by recommendation; within a group C, C++, Python, Rust. "Owner question" rows wait for the named question
at the freeze-list stop. Re-checked audit-4 findings that need nothing are at the end.

| Id | Language | What | Recommendation | ABI effect | Size |
|---|---|---|---|---|---|
| IC1 | C | Four bare booleans and a pointer on `overlay_page`; two on `remove_page`, `shape_lines`; more on provisional calls | **fix in part 3** for `overlay_page` (flags word); keep the two-boolean frozen calls; provisional stay provisional | breaking | ~40 lines + bindings |
| IC2 | C | Four rect forms; spec:514 names one | **fix in part 3** (doc) | none | one sentence |
| IC7 | C, C++ (Python, Rust docs already say it) | `encoded_image_count` is not the count for `decoded_image` | **fix in part 3** (doc) | none | one line + spec clause |
| IC8 | C, C++, Python, Rust | Too-large `glyph_bbox_cache_capacity`: `INTERNAL` "vector" (B109) | **fix in part 3** (message only) | none | a few lines |
| IC10 | C | Spec §1.2 / §1.3 rules contradicted by C5 / C2; §1.8 wrapper list incomplete | **fix in part 3** (doc) | none | three clauses |
| ICPP1 | C++ | `const Page& = run.next()->page()` dangles and crashes, silently (no Python or Rust counterpart) | **fix in part 3** | none | ~6 lines |
| IPY1 | Python | A `Rect` (converters, view boxes) is refused where the editor takes a rect (`add_link`, `set_page_box`, form adders) | **fix in part 3** (accept `Rect`) | none (additive in Python) | ~15 lines + stub + test |
| IPY4 | Python | `Image.to_pil()` typed `-> object`, not `PIL.Image.Image` | **fix in part 3** | none | one signature |
| IRS1 | Rust | `r.page()?` does not compile (no `From<&Error> for Error`) | **fix in part 3** | none (additive) | ~5 lines + test |
| IRS3 | Rust (C++, Python same question) | Four enum getters panic on a newer value; spec §1.6 silent on whether output enums grow in ABI 1 | **fix in part 3** (spec sentence; if open, the getters stop panicking before the crate is published); new owner question | none (contract); Rust types | one sentence; ~20 lines |
| C4 | C | Eight string enums in ten parameters | owner question **Q84** | breaking | ~+700/−200 all bindings |
| C6 | C | JSON reads without a schema | owner question **Q86** | none / additive | ~+500 |
| IC4 | C, C++, Python, Rust | Wrong string value `INVALID_EDIT`, wrong int `INVALID_ARGUMENT` | provisional, decided with **Q84** | breaking (category) | small |
| IC9 | C, C++, Python, Rust | `page_total`'s name (facts in 3.3: other `*_total` steps exist) | provisional until **Q89** | none (output strings) | — |
| ICPP6 | C++ | String enums where typed enums exist | **Q84**; under (c) backlog | none in C++ | per Q84 |
| IPY7 | Python | Closed value sets typed `str` in the stub | **Q84**; under (c) backlog (stub `Literal`s) | none | one `nb::sig` each |
| R7 | Rust | `&str` for value sets, JSON as `String` | **Q84**, **Q86**; a Rust enum is free only before the crate is published | none (Rust source) | per Q84 |
| IC3 | C | NULL refused for unwanted outputs | backlog | additive | ~30 lines |
| IC5 | C | `&req` to `const dpdf_request_t* const*` warns | backlog (doc) | none | one comment |
| IC6 | C | No password is `0, NULL, 0`; 0 unnamed | backlog | additive | one define |
| X2 | C++ | `at()` not `std::out_of_range`; signed index, unsigned size | backlog | none (C++ source) | small |
| X3 | C++, Rust | Flags as `Column<std::uint8_t>` / `Column<u8>` | backlog | none (source) | small |
| ICPP2 | C++ | `annotations()` table on `Page`, JSON on `PdfEditorPage` | backlog (doc) | none | comments |
| ICPP3 | C++ | Bytes in `std::byte`, out `std::uint8_t` | backlog | none (additive overloads) | ~20 lines |
| ICPP4 | C++ | Positional default chains (`add_text_field` 9 parameters) | backlog | none (additive overloads) | ~15 lines per call |
| ICPP5 | C++ | `Rect`, `Geometry` without `operator==` | backlog (with B80) | none (additive) | 2 lines |
| ICPP7 | C++ | No `std::filesystem::path` overload | backlog | none (additive) | ~10 lines |
| P1, P2, P6 | Python | No value equality, unpacking, `repr`, slicing (B80) | backlog (B80); IPY1 takes the `Rect` input part | additive | per B80 |
| P3 | Python | `to_pil()` done; plan:433's "`Image` exposes the buffer protocol" is stale (`img.pixels` is the buffer) | backlog (doc) | none | one sentence |
| P10 | Python, Rust | Wrong password: two `ERR|` lines on stderr, internal words in the message | backlog (new row; L190 kept it) | none (messages) | small |
| IPY2 | Python | Every editor parameter after the page numbers keyword-only: `rotate_page(1, 90)`, `write_to_path("x")` fail | backlog (additive; owner may want the one-argument calls in part 3) | none (additive) | ~15 arg lists |
| IPY3 | Python | `Source.from_bytes` takes only `bytes`; byte outputs are `memoryview` | backlog | none (additive) | ~10 lines |
| IPY5 | Python | `view.annotations` a JSON `str` property, `page.annotations()` a table; iterating the str runs silently | backlog (doc), as ICPP2 | none | two docstrings |
| IPY6 | Python | `IoError` is not an `OSError` | backlog | none (additive) | a few lines |
| R4 | Rust | `get` is `Option` on `Column`, `Result` on `TextColumn`; text `iter` yields `Result` | backlog (with IRS2) | none (Rust source) | small |
| R5 | Rust | `Image::width() -> i32`, `stride() -> i64`, `Column::stride() -> usize` | backlog | none (Rust source) | small |
| IRS2 | Rust | No `IntoIterator for &Column`, no `Index` | backlog | none (additive) | ~30 lines |
| IRS4 | Rust | `PageRequest::options()` silently drops an earlier `renderable` / `eager` | backlog (doc) | none | a doc line |
| IRS5 | Rust | `remove_page(1, false, true)`, `set_output_options(bool, &str, bool)`, five too-many-arguments calls | backlog | none (Rust source) | per call |
| C1, X1, P9, R1 | all | The good core conventions of each language | keep | none | — |
| C5 | C | Two builders without `retain` (documented; residue IC10) | keep | none | — |
| X5 | C++, Rust | Editor page views share a live view and go stale (by design) | keep | none | — |
| P4, P7, P8 | Python | Span fields are methods; lower-case enum members; `to_bytes` a `memoryview` (all by spec) | keep | none | — |
| R2, R6 | Rust | Edits on `&self`; two levels of `Result` per page (both by spec) | keep | none | — |
| C2, C3, P5, R3, X4 | C, Python, Rust, C++ | Fixed by parts 1 and 2 (L190): page-error rule documented, editor flags, positional page numbers, `Bytes`; X4 is ICPP3 / ICPP6 | done | — | — |

Counts of new findings: C and C++ 17 (fix in part 3: 6; owner question: 3; backlog: 8); Python 7 (fix: 2, IPY1 and
IPY4; owner question: 1, IPY7; backlog: 4); Rust 5 (fix: 2, IRS1 and IRS3; backlog: 3). All languages: **29 new
findings: 10 fix in part 3, 4 owner questions, 15 backlog.** Re-checked audit-4 findings: to Q84 / Q86: C4, C6, R7;
backlog: X2, X3, P1, P2, P6, P3 (doc residue), P10, R4, R5; keep: C1, C5, X1, X5, P4, P7, P8, P9, R1, R2, R6; done:
C2, C3, P5, R3 (X4 folded into ICPP3 and ICPP6).

## 6. Findings that tie to the open questions

- **Q84** (string enums): C4, IC4, ICPP6, IPY7, R7. For Python a stub-only `Literal` gives type-checker help under
  (c) at no cost; for Rust a typed enum is free only before the crate's first publication (5c), so Q84's answer
  for Rust is due before then.
- **Q86** (JSON schemas): C6, R7 (Rust `String`); Python returns the same JSON `str` (`json.loads` by the caller).
- **Q87** (where approved proposals land): every "fix in part 3" row above, if the owner takes it.
- **Q88** (borderline classes): IPY5 and ICPP2. The view's `annotations` / `annotation_table` names freeze with the
  class Q88 gives `page_view_annotation_table` and the shim's `page_view_annotations`; a rename after that is
  breaking.
- **Q89** (timing step names): IC9, with section 3.3's facts (`decode_fonts_total`, `do_image_total`,
  `content_parse_interprete_total` already exist, so `page_total` follows them).
- **Q85, Q90, Q91**: no idiom finding ties to them (the Python and Rust bindings fill the editor input structs
  inside, so a `struct_size` would not show; Q90 and Q91 are `run_scaling` only).
- **New question proposed** (IRS3): may an output enum (pixel format, image format, colour model, encryption
  method) gain values within ABI 1? The answer is one §1.6 sentence and decides whether Rust's four getters must
  stop panicking before the crate is published.

Not checked: GCC and MSVC (IC5's warning, ICPP7's Windows behaviour are stated from the language rules); Python's
behaviour on an enum value newer than the binding (IRS3, not producible here); Python below 3.15 and Rust 1.75
(the MSRV) for the probes; pyright (only `mypy --strict`); `compat.pypdf` beyond the few calls in the probes.
