# docling-pdf: decision log

This is the condensed decision log of the docling-parse → docling-pdf port, 2026-11-25 to 2026-12-17.
The full ledger, the host prompt, plan revisions 1 and 2 and the step reports are in
`archive/planning-archive.zip`; the other working records (scoping notes, review outputs, prompts) are only in the
git history before this compression. Every ID keeps its original number, so the tags in code, docs and tests
(`(L194, D12)`, `(Q149)`, `B25`, `4f.1`) still resolve here. A later entry supersedes an earlier one; the last
column of each table names the entry that replaced or refined it. Sub-items (A1, D5, (3)) are named inline.
See also the [design record](design-record.md), the [open findings](open-findings.md) and the
[plan](standalone-multilanguage-bindings.md).

## User directives

| ID | Directive (as it stands) |
|----|--------------------------|
| U1 | docling-pdf is a language-neutral standalone library, very fast from Python, with one aligned, uniform API in every binding. |
| U2 | No mem-copies or costly serialization between the caller's language and C++; no docling-core dependency. |
| U3 | Remove legacy: the non-threaded parser facade and other dead code. |
| U4 | Python bindings use nanobind, not pybind11. |
| U5 | The new name is docling-pdf. |
| U6 | Work runs in sized, reviewed steps; the decision log allows resumption after context loss. |
| U7 | At most two subagents at a time; serial commits on one branch (`docling-pdf`, L200); each step is validated externally before the next. |
| U8 | Uniform 1-based page numbers on every public surface, in every language (the pypdf shim is the one exception, L10). |
| U9 | Rust and other bindings are wanted soon and must not need retrofits later. |

## Decisions

| ID | Decision (as it stands) | Superseded or refined by |
|----|-------------------------|--------------------------|
| L3 | docling-pdf does not own docling-core compatibility; it defines its own native types. Any adapter to docling-core objects lives outside the library. | |
| L4 | The non-threaded parser facade (and `plib::parser`) is removed; the groundtruth is regenerated from the threaded path. | Done in step 1b |
| L5 | Keep the pypdf-compatible `PdfReader`/`PdfWriter` shims, now `docling_pdf.compat.pypdf`. | |
| L6 | The C ABI is in v1 and is the one stable boundary: core → C ABI (opaque handles, status codes, columnar buffers) → header-only C++ SDK → bindings. | Supersedes L2 |
| L7 | nanobind binds the public C++ SDK classes, not core internals. | |
| L8 | Pages are addressed by 1-based page number everywhere, never by 0-based sequence index. | L10 (Q5): pypdf shim excepted |
| L10 | Q5–Q12: the pypdf shim is the one 0-based surface; `PdfEditor` everywhere; native storage is canonical; no free-threaded wheels; Windows builds with MSVC `/MD`. | Q8 (old CLI apps dropped) amended by L281 |
| L11 | Keep the system-library build option (`USE_SYSTEM_DEPS`). | |
| L12 | System libraries are a per-library opt-in; the default bundles every dependency (Blend2D and jbig2 always bundled). | |
| L24 | Asset lookup order: a C++ setter, then `DOCLING_PDF_RESOURCES`, then the folder beside the library; no source-tree fallback. | Q164 (L332) adds `<prefix>/share/docling-pdf` |
| L29 | The font-table initialisation race gets a mutex, since native callers build engines on several threads. | |
| L31 | A worker that cannot start is undone on the caller thread; a deterministic wake-up hook makes it testable. | |
| L38 | With system qpdf 11.8 the parse regression expects one known extra link on `annots_01.pdf` and `annots_02.pdf`. | Confirmed by L196 |
| L40 | Verification in proportion to the claim; the full suite once per step. | |
| L42 | Port, not bug hunt: a step fixes only what it introduces, what blocks its exit, and critical bugs; everything else goes to the backlog. | |
| L45 | The plan sets no fixed performance gates (§15.2); performance is measured and reported. | |
| L46 | The Python-vs-C++ throughput investigation waits until the new path is complete. | After 0.1.0: B156 |
| L53 | Tests set the log level first; a comma-decimal locale gives identical rows, so no locale guard. | Default level: L60 A2 |
| L54 | The C++ SDK forbids borrowing from temporaries (`&&` overloads deleted); views borrow from columns the caller holds. | |
| L56 | 3c: (A1) columns and `Image.pixels` are `memoryview`s with an owner that retains the page or table; (A2) linked per-version wheels; nanobind's split mode (abi3) is built once per route as a probe only. | A2's "adopt split at 5b": superseded by L62 (linked per-version wheels for v1) |
| L57 | Columns are strided views over the existing cell structs; no second contiguous store, no text arena. | |
| L60 | 4a: A1 no ABI freeze yet; A2 default log level ERROR; A3 Python log records delivered on the calling thread when a call returns; A4 a cancelled run ends quietly (`CANCELLED`, status OK). | A5 superseded by L184 (3), L195 (1); split: L189 |
| L62 | No random page access in the parser: (1) pages arrive in completion order, one consumer per run; editor `page(n)` excepted. (d) `PathLike` sources; (f) a missing reference fails. | (5) wheels: L332; (6) Q14 closed, B25 |
| L63 | Test growth rule: the conformance file gains a row only if it checks API behaviour. | |
| L67 | 4a fixes: (1) a Rust log callback cannot change the callback or level from inside itself; (2) a parser and its runs share one call mutex; (3) a failing-page test. | |
| L69 | A1: per-request `keep_shapes` opt-out; with it off every shape read gives `MISSING_CONTENT`; with `renderable` it is refused. | |
| L70 | Content and limit decode options are per request. | Memory option: L184 (3); `do_sanitization`: L189; A2 caps: L188 |
| L71 | Cell switches are per-request decode options; a table switched off reads `MISSING_CONTENT`. | `rotation` rule: L195 (2) |
| L77 | A render draws text only when a cell table is built; all three cell switches off with `renderable` is refused. | |
| L79 | A1: `RenderConfig` exposes the render fields; A2: `EncodedImage` bytes are `get_image_as_bytes`' bytes with native enums. | A1's glyph-cache exclusion: L231 (1) |
| L80 | A3: RGBA8 is the only `Image` pixel format; RGB8 can come later without an ABI break (B82). | Crop part (b8/b17): L194 |
| L82 | D5: CCITT fixture images; the shim keeps reporting CCITT as raw. | |
| L85 | Render floats are checked after narrowing; the same-page concurrency test covers encoded images. | |
| L87 | XMP in `DocumentInfo` is the raw packet bytes, not normalised text (Q20). | |
| L88 | No form in `DocumentInfo`; form widgets are the page's widget table (Q19). | |
| L91 | D1: `docinfo.tsv` stays its own conformance table. | Tables on the dataset: L376 |
| L97 | A failing `DocumentInfo` section fails the whole `document_info` call (Q21). | |
| L99 | Q22–Q26: the editor API is today's Python `PdfEditor` (names, keywords, 1-based pages, page views); dictionaries cross as JSON text. | |
| L101 | 4e.1: the editor handle without edits (open, page, info, `to_bytes`). | `to_bytes` rule: L204 (5) |
| L102 | D9: C `before_page_no = 0` appends after the last page, resolved under the editor lock. | |
| L103 | 4e.2c: insert, add and overlay take a page view. | |
| L110 | Native password preparation: vendored utf8proc NFKC plus the RFC 3454 SASLprep tables, made by a committed script (Q27). | Limits: B47, B48 |
| L111 | Typed functions for fixed-field editor inputs; JSON text only for the annotation and viewer-preference dictionaries (Q28). | |
| L112 | Native `write_to_path` ports `_pdf_output.py` (atomic replace, mode, owner, ACLs) in every language (Q29). | |
| L114 | A bare integer destination page is a 0-based page index everywhere, reported 1-based (Q31, B42). | |
| L115 | Q32–Q35: the Python password, syntax, XMP and TOC-layout helpers are deleted once native ones pass. | Done |
| L117 | 4f.1: (1) a C++ string password with a NUL is refused, not cut; (4) view images move to 4f.6. | |
| L125 | Python `write_path` and its ACL helpers are deleted; pywin32 is removed. | Done |
| L129 | Python `PdfEditor` keeps the pre-4f page-size input: numeric strings accepted, a wrong length raises `ValueError`. | |
| L132 | Editor text with a NUL byte is refused as `INVALID_ARGUMENT`, not cut; the Windows symlink case is fixed. | |
| L139 | Fidelity: output matches docling-parse 7.28.0 to the letter and pixel, or each difference is explained and approved; references are never adjusted. | |
| L140 | Four placeholder fields (`rgba`, `orig`, `index`, `parent_id`) are dropped from the output after checking their values. | L363: constants for upstream's comparator |
| L147 | Embedded bitmap data is dropped from the reference format (Q43). | Supersedes L144 |
| L158 | Render-instruction references are checked through a private C export, bound under underscore names. | L189 (D6): an unsupported diagnostic |
| L159 | The structure tree is one JSON text in `DocumentInfo`, in the legacy `get_structure` shape (Q18). | |
| L160 | `PdfEditor.annotations` is dropped; `info()`, the structure JSON and page widgets cover it (Q47). | |
| L161 | The parser's raw document-level form dump is dropped; forms stay on page widgets and `get_fields` (Q48). | |
| L163 | Q50: the benchmark scripts are ported to the native parser; replay numbers before 5b are historical. | Q51: L184 (3) |
| L165 | Tests that read the dropped dumps are ported to `info()`, widgets and `get_fields` (Q52c). | |
| L173 | 5b.2 differences, native value kept: D1 no `orig`; D2 only `do_sanitization=True`; D3 `shapes()` raises `MissingContentError`; D4 native load-error wording; D5 `page_count` raises; D6 native missing-resources message; D7 flat outline. | |
| L179 | A-D7: the benchmark does one untimed render first, as the old warm-up; A-D5: per-page total and decoder times after v1. | A-D5: L231 (1) |
| L184 | Post-5b audit: (1) Python ≥ 3.11; (2) one Python editor; (3) the memory-release option is public; (4) no random-access parser path. | (5): L195 (3); (6): L195 (5); (7): L197 |
| L187 | D2: the ABI freeze covers the parser and core edits; the long tail stays provisional; what a pypdf-shim user expects must work. | Freeze at 1.0.0: L290; L253 |
| L188 | D3: before v1 only crash fixes (the form recursion guard); new limits go to B88–B93; D17: `max_num_lines` and `max_num_bitmaps` work now. | |
| L189 | D4: `run_scaling` on the public SDK, then the old renderer engine and dead engine paths deleted. D6: the private render export ships as an unsupported diagnostic. | |
| L190 | D5 fix list: one password preparation in `Source`, page-error categories, a version accessor, source and run API fixes. | Details: L204, L205 |
| L191 | Upstream fixes are ported once, near the end. | L268, L292 (two ports); archive dropped: L353 |
| L192 | The Docling integration is a separate effort, not part of finishing docling-pdf. | |
| L194 | D12: `page.crop(rect, scale)` is cheap at any scale: one render cache slot per page, freed on drop or `release_render_cache()`. | Supersedes L80 b8/b17 |
| L195 | API before v1: (1) memory option on the parser; (2) `rotation` is the applied `/Rotate`; (3) timings `key` → `step`; (4) one annotation table; (5) `decoded_image(i)`; (6) ordered axis box on rotated pages. | (4) refined by L199 |
| L197 | D13: (1) parser values in the page frame (rotated, origin at the visible box); (2) editor and shim in PDF user space; (3) converters bridge them. | (1) refined by L202 |
| L199 | One annotation table: the raw `/Rect` in user space on every row, plus a page-frame rect on parser rows (Q55). | |
| L200 | The work lives on the branch `docling-pdf`; serial commits; pushes are fast-forward, after a privacy scan. | (3): L367; (4): L368 |
| L201 | Nothing private in tracked files or commit messages: no local paths, host names, private repositories, personal data or credentials. | L215: generic `/tmp/<step>/` allowed |
| L202 | Document-level destination points always use the crop box; raw arguments stay in PDF user space (Q56). | |
| L204 | Q62–Q66: (1) `dpdf_run_next` returns OK with the page error; (2) one source constructor per form; (3) no `CANCELLED` code; (4) editor open flags word; (5) `to_bytes()` is bytes only. | |
| L205 | Q57–Q61: (1) `OVER_LIMIT` = 6; (2) form nesting cap; (3) `max_num_lines` counts shape rows; (4) axis box fixed on 180 too; (5) memory option is a `dpdf_parser_create` parameter. | (2) cap 32 → 8: L255 |
| L207 | An out-of-memory error on any editor call reads `INTERNAL`. | |
| L211 | Parser widget boxes are ordered (x0 ≤ x1, y0 ≤ y1) whatever corner order the file stores. | |
| L212 | Link boxes are ordered too; the raw `/Rect` column stays as stored (Q68). | |
| L213 | (1) The memory option's page count restarts with every run. | (3): L272 |
| L214 | Form depth is also counted through annotation appearances and soft-mask groups. | |
| L217 | Q69–Q73: native error classes in the editor; 22 pypdf gaps after v1 (B104); 16-bit `decoded_image` refused; crop slot freed on page drop; `info()` points per L202. | |
| L219 | The Python editor keeps `allow_*`, `"#rrggbb"` colours and `open()`. | |
| L221 | Conformance rows compare floats with a 1e-9 tolerance. | |
| L225 | 5c part 2 fixes: A1 `open(Source)` copies the bytes before releasing Python's global lock; A2 the shim's append refuses a stale view. | |
| L231 | Q79–Q83: (1) `page_total` and `make_page_decoder` timing steps and a glyph-bbox-cache render option; (3) the MinGW-only test dropped; (4) `rendering_mode` and `text_direction` compared. | |
| L236 | Lazy renders equal eager renders: pixels never depend on the render route. | Refined by L242, L255, L258 |
| L242 | Each render decodes every image for the scale it actually draws at (canvas size over page size) (Q93). | |
| L244 | Part 3 idiom fixes (IC1, IC2, IC4, IC7, IC8, IC10, IPY1, IPY2) and Q84–Q91, Q94; see Questions and Idioms. | ICPP1 refusal: L250 (Q95) |
| L247 | Value sets: (1) out-of-set raw values are tested in C and C++ only; (2) Python names an unknown value. | |
| L248 | A delta report against docling-parse 7.28.0 once step 5c is done. | |
| L250 | Q95: C++ `PageResult::page()` and `error()` return a copy; Q96: overlay flags keep the UNDER bit. | |
| L252 | ABI evolution (Q97–Q103): value sets, status codes, table fields and JSON keys grow by addition only; message texts are not frozen. | |
| L253 | Q101: provisional items are marked; a provisional C function changes parameters only under a new name. | |
| L255 | Part 3 review: F1 eager reuse checks the scale; F2 pattern images no coarser than the page; F3 Python types unknown statuses; Q104 form nesting cap 8. | Cap rule: L266 |
| L257 | P1: every tile at any depth decodes at the page's floor, as in 7.28.0. | |
| L258 | The owner's render decisions stand; Q106: a tiling-cell copy shifted by a step decodes as the cell itself. | |
| L261 | The delta report gives a pdfium reference for every difference. | |
| L266 | The form-nesting cap is twice the deepest nesting in the regression corpus, at most 32; so it stays 8. | |
| L267 | The delta report is accepted. | |
| L268 | The upstream port (fixes since 7.28.0) is its own step before release. | Refines L191 |
| L269 | Q119–Q125: upstream #501 is ported (text render mode, visibility column, occlusion option on by default). | |
| L272 | Q126: reversed annotation boxes are ordered; three stored reference boxes stay reversed. | L363: ordered in the comparator |
| L276 | The upstream port's output changes against 7.28.0 are accepted (Q129, Q130). | |
| L278 | Q132: the quadratic text-clip check is fixed now, with no output change and a scaling test. | |
| L281 | A native CLI, `docling-pdf` (Q134–Q146): PNG only; exit status is the `dpdf_status`; no input changed without `--in-place`; batch output equals single-file output. | Amends L10 (Q8) |
| L282 | Q148: in a batch, the measured timings durations are exempt from the byte-for-byte rule. | |
| L284 | Q147: the CLI ships in the native install and inside the wheel; Q149: its log level is fatal by default. | |
| L285 | The first release is 0.x, because the ABI is not final; the CLI ships in the system packages. | Supersedes L21's 8.0.0; L290 |
| L287 | A PDF with no pages fails alike in the CLI's single-file and batch routes. | |
| L288 | Distribution: an offline source release that needs only distribution tools; GitHub release archives; self-contained wheels that fit on PyPI. | Wheel count: L332 (Q160) |
| L290 | (a) First release 0.1.0; (b) ABI number 0 during 0.x, library file named per 0.x minor; (b') 0.1.x patches keep the ABI; full freeze at 1.0.0; (c) tag `v0.1.0`. | (b) start-up check: L312; (c) README: L313; tag `dpdf-v0.1.0`: L378 |
| L291 | 5d checks the CLI: `--version` and one text call from every shipped artifact. | (4) refined by L313 |
| L292 | A last upstream port before packaging takes all three new upstream commits (Q153). | |
| L299 | CLI output-path checks ask the file system; the Windows device `NUL` is named explicitly. | |
| L304 | After the last upstream port, one merge commit records upstream `main` as merged, tree unchanged. | |
| L305 | Upstream takes no new pull requests until the port is in. | Merge of #513: L367; lock end: Q182 |
| L312 | 0.x: no start-up minor check; the per-minor library file name is the guard. | Supersedes L290 (b) in part |
| L313 | README and docs rules: a short README front page; the migration guide lives in the docs (`readme-requirements.md`). | |
| L314 | The docs are built with Zensical from `mkdocs.yml`; the site deploy waits for the release. | Deploy from `main` before the release: L379 (2) |
| L318 | Log levels: benign fallbacks log WARNING or INFO, real failures ERROR; the default level stays ERROR in every language. | L361 (Q180), L377 |
| L323 | CLI batch: one parser; a group closes at 64 × threads pages or 1 GiB of files; no overlapping runs. | |
| L324 | Four small fixes align the docs with the code; other quality fixes stay in the backlog. | |
| L330 | CI must pass on the upstream PR only; the fork need not run CI. | |
| L332 | Packaging (Q160–Q167): abi3 wheels, CI-green criteria, deterministic trailer `/ID`, resources under `share/docling-pdf`, Windows on ARM tested in CI. | Supersedes L62 (5), L193 |
| L338 | Checks that need what system qpdf 11 cannot process are skipped when tests run against it. | B151 |
| L340 | Comma decimals are fixed at the cause: every JSON parse in the C API runs inside the numeric-locale guard. | Closes B152 |
| L343 | The RHEL job's parse regression runs in its own step, so the unit-test step's result means what it says. | |
| L347 | The regression dataset is published and pinned; step 5a is done. | (2), (4): L354; format 2: L363 |
| L349 | Memory- and time-measuring tests live in `tests/test_measured_*.py`, which CI does not run. | |
| L353 | docling-parse is not archived; after the merge the owner renames the repository to docling-pdf. | "#513 merged": L367 |
| L354 | The format-2 references are a new revision of the docling-parse dataset, with one pin. | (1)–(2): L363 |
| L356 | 5d part 1 answers: no crates.io for 0.1.0 (Q150); pydantic removed; licence notices; `__all__` (Q158); missing-Unicode log rule (Q159). | Q159 refined by L361 |
| L361 | Q180: the first lost character of a font on a page logs ERROR, the rest WARNING; the 0.1 ABI record lives in `docs/api/abi/`. | |
| L362 | Leak, data-race and fuzz findings of 5d part 1 are recorded, not fixed; the JPEG buffer fix stays (Q181). | |
| L363 | The parse regression reads the unmodified docling-parse dataset at `f6556eca` through docling-core (dev only), with upstream's comparator plus marked docling-pdf hunks. | Supersedes L354 (1)–(2), L347 |
| L367 | Delivery path: the four-PR stack P → A → B → C, squash-merged bottom-up into upstream `main`; #513 only tracks the full branch. | Supersedes L305, part of L353 |
| L368 | Stack mechanics: a change goes on the lowest layer that needs it, then merges forward; C's tree equals `docling-pdf`'s; no rebase or force push. | |
| L369 | Squash merge: four commits with the PR titles; release and CD are frozen until 4/4 is merged. | |
| L370 | Every reply or code change prompted by review needs the owner's approval first. | Restated by L375 |
| L372 | Naming rule: snake_case for functions, methods, members, parameters and locals in the interface layer only; type names stay CamelCase; the core is untouched. | |
| L373 | The planning archive is compressed only after all four PRs are approved. | |
| L374 | (1) Pillow is the optional extra `pil`; (2) `native_memory.h` stays; (4) the stream-state lifetime hooks are removed; (5) dead font-program code is removed. | (1) supersedes L162 |
| L375 | With Auto-fix on, review work only reports and proposes; nothing changes without the owner's approval. | |
| L376 | Conformance fixtures live on the Hugging Face regression dataset at one pin; only `make_fixtures.py` stays in git; output-only rows run in C only. | |
| L377 | Recoverable fallbacks (malformed page box, crop box beyond media box) log at WARNING; lost-glyph fonts are kept in a hash set. The descendant-font dump stays an INFO line with no catch: `qpdf_object::debug` returns a text on error. | |
| L378 | 2026-12-16 owner decisions: (1) the final-pass review of the stack (Codex gpt-6.3-astra and a Claude pass) is done; A, B and C fix its findings except nine, deferred as B162–B170; the follow-up review of those fixes found more, fixed on A and C: the installed consumer requests the build's own minor (`check_install.cmake`), `release.sh` tags the version commit (`--target`), CD checks the last `dpdf-v` tag against `project.version` before it computes or writes a release, the publishers run only for `dpdf-v` tags, the C API releases the new log-callback box only after it is registered, and `building.md`, `releasing.md`, the FAQ, the error concepts page and the README stability note promise no command line on A and B; it deferred B171 and B172; (2) the upstream ruleset no longer requires `run-checks (3.10)` and `rhel-build / run-checks`; `code-checks / rhel10-system-deps` is added once the stack is merged; (3) releases are tagged `dpdf-v{version}` (old tags stay; CD keeps only these in its clone and refuses to run until `dpdf-v0.1.0` exists); the release script writes the version into every manifest and `check_versions.sh` checks they agree; the conformance `version` row compares with the build's own version; (4) tracked files call PR reviewers "the maintainers"; (5) ruff targets Python 3.11. | Refines L290 (c) |
| L379 | 2026-12-17 owner decisions after the merge: (1) CI runs on pushes to `main` for now, so the merged `main` is checked without waiting for the nightly run; this is temporary, and `main` is excluded again once that run passes; (2) the docs build runs on every push, and `main` deploys the site to GitHub Pages (as in docling), at `site_url` https://docling-project.github.io/docling-pdf/, linked from the repository's About; (3) the `main` ruleset also requires `code-checks / rhel10-system-deps`, not `run-checks (3.13)` to `(3.15)`. | Supersedes L314's "deploy waits for the release" |
| L380 | 2026-12-17, before the first release: (1) `major_on_zero = false`, so a breaking change during 0.x raises the minor version; release tool 7 defaults it to true, and a test without a `dpdf-v` tag gave 1.0.0 from the history's `feat!`; (2) `dpdf-v0.1.0` tags the merge commit of the release-prep PR, which has the hand-written 0.1.0 entry of `CHANGELOG.md`, not 528's; (3) the PyPI trusted publisher for `docling-project/docling-pdf`, workflow `release.yml`, environment `pypi`, is added; GitHub Pages is on and the About section links the docs. | Refines L290 (a), L378 (3) |
| L381 | 2026-12-17, the first release: (1) 0.1.0 is released: the tag `dpdf-v0.1.0` on `f460aebe`, the GitHub release with 29 files, PyPI with the same 11 packages; (2) PyPI's trusted publisher names the workflow `wheels.yml`: PyPI matches the workflow that holds the publish job (the `job_workflow_ref` claim), not `release.yml`, which calls it; the first publish failed on this, and its rerun failed because the release already held the files; (3) the uploads to the GitHub release replace files of the same name (`--clobber`), so a failed job can be rerun; (4) the `pypi` environment accepts only `dpdf-v*` tags; (5) PyPI provenance (`attestations`) is on from the next release; 0.1.0 has none, so PyPI warns that the placeholder `0.0.0.dev0` had provenance and 0.1.0 does not. | Corrects L380 (3) |

## Questions

| Q | Question | Answer (by L…) |
|---|----------|----------------|
| Q14 | Restore the regression page-selection generator? | No; selections kept by hand, B25 (L62 (6)). |
| Q22 | What is the uniform `PdfEditor` API? | Today's Python `PdfEditor`: names, keywords, 1-based pages, page views (L99). |
| Q24 | What does step 4e cover? | Plain-value edits; passwords, encryption and PDF syntax go to 4f (L99). |
| Q26 | How do editor fields, annotations and raw objects cross the ABI? | As JSON text with 1-based `"page"` values (L99). |
| Q69 | Which errors do the editor and `compat.pypdf` raise? | The native error classes; the migration guide maps the v7 names (L217). |
| Q71 | What does `decoded_image` do with 16-bit images? | Refuses them as `UNSUPPORTED` until B95 is fixed (L217). |
| Q72 | When is a page's render and crop slot freed? | On page drop or `release_render_cache()`, not on document unload (L217). |
| Q73 | Which frame do editor `info()` destination points use? | The page frame on the crop box (L217, per L202). |
| Q84 | How are the editor's string enums exposed? | As numbered C constants, with typed enums per binding (L244). |
| Q85 | How can the editor input structs grow? | Each of the three starts with `uint32_t struct_size` (L244). |
| Q86 | How are the four frozen JSON reads specified? | Spec tables, no schema files (L244). |
| Q88 | Which freeze-list items are core? | The draft classes; the editor's `page_view_annotation_table` is core (L244). |
| Q89 | Keep the `page_total` and `make_page_decoder` timing steps? | Yes (L244). |
| Q91 | Does `run_scaling`'s page-error message name the file? | Yes, again (L244). |
| Q94 | May output value sets grow within the ABI? | Yes (pixel format, image format, colour model, encryption); bindings accept unknown values (L244). |
| Q95 | What do C++ `PageResult::page()` and `error()` return? | A copy (a retain), safe on temporaries (L250). |
| Q96 | Do overlay flags keep the UNDER bit? | Yes; 0 means over the page, every binding's default (L250). |
| Q97 | May input value sets grow? | Yes; an old library refuses a new value as `invalid_argument` before any change (L252). |
| Q98 | May status codes grow? | Yes; run states, column dtypes and destination kinds stay closed (L252). |
| Q99 | How may tables and JSON reads change? | By addition of fields and keys only (L252). |
| Q100 | Are the timing step names frozen? | The six the spec names; other names are diagnostic (L252). |
| Q101 | How do provisional items change? | They are marked; a provisional C function changes parameters only under a new name (L253). |
| Q102 | Accept the freeze list's classes? | Yes (L252). |
| Q103 | Are error message texts frozen? | No; they may change in any release (L252). |
| Q104 | How deep may form XObjects nest? | 8 levels (was 32); deeper pages fail as `over_limit` (L255; rule L266). |
| Q106 | How does a tiling-cell copy shifted by a step decode? | As the cell itself, on every route (L258). |
| Q119 | Port upstream #501? | Yes; a text render mode column, 0 when the stream never sets `Tr` (L269). |
| Q120 | How is visibility exposed? | An integer column with named constants or enums in all four languages (L269). |
| Q121 | Is occlusion detection optional? | A public request option, on by default (L269). |
| Q122 | A separate editor call for invisible text? | No; filter cells on visibility (L269). |
| Q132 | Fix the quadratic text-clip check? | Now, with no output change and a scaling test (L278). |
| Q139 | Which image format does the CLI write? | PNG only (L281). |
| Q142 | May the CLI modify an input file? | Only with `--in-place` (L281). |
| Q144 | CLI `append` or `remove-page` on an encrypted input? | Refused; run `remove-encryption` first (L281). |
| Q146 | How does CLI batch output relate to single-file output? | Byte for byte equal per file (L281). |
| Q148 | Are timings in a batch byte-for-byte equal? | No; measured durations are exempt (L282). |
| Q149 | The CLI's default log level? | Fatal; `--log-level` brings library lines back (L284). |
| Q150 | How do C, C++ and Rust users get docling-pdf? | Offline source release and GitHub archives (L288); no crates.io for 0.1.0 (L356). |
| Q158 | An `__all__` for `docling_pdf`? | Yes, matching `docs/reference/python.md` (L356). |
| Q159 | Log level for a code without Unicode? | WARNING; ERROR only when a visible character is lost (L356; refined by Q180). |
| Q175 | A fuzz program for the C interface? | Yes, behind a build switch that is off by default (L356). |
| Q160 | How many wheels per release? | One `cp312-abi3` wheel for 3.12+ plus one 3.11 wheel per platform (L332). |
| Q161 | When is packaging green on CI? | All unit, native and Rust tests, the RHEL build, every wheel, archives, offline build and docs; abi3 tested on 3.12 and the newest Python (L332). |
| Q162 | Regression CI jobs before the dataset is published? | They stay failing, no skip (L332); moot since L363. |
| Q163 | Should the same edit give the same bytes? | Yes: unencrypted output gets a content-digest trailer `/ID`; encrypted keeps the clock ID (L332). |
| Q164 | Where do installed `pdf_resources` go? | `<prefix>/share/docling-pdf`, one more lookup path (L332). |
| Q168 | CLI stderr line ends on Windows? | Unix line ends, like stdout (L348). |
| Q180 | One error line per lost glyph? | The first lost character per font and page logs ERROR, the rest WARNING (L361). |
| Q182 | When does the lock on new upstream pull requests end? | Open (L367). |

## Backlog

Post-v1 items (L42). Rows cited in code first, then other open items still relevant after v1.

| B | Item | Status |
|---|------|--------|
| B1 | Outline trees whose parents share a child chain grow quadratically. | Open, after v1 |
| B2 | Blend modes do not render on win_arm64: the pinned Blend2D fork disables its JIT under MSVC ARM64. | Open |
| B7 | The shapes getter rounds stored coordinates in place; the C ABI reads raw members to avoid it. | Open |
| B8 | `dpdf_set_log_level` writes a global that workers read (a benign data race); set the level at start-up. | Open |
| B9 | Every engine construction logs `pdf_resources_dir` at WARNING. | Open |
| B11 | `dpdf_set_resources_dir` racing a first `dpdf_parser_create` is a data race. | Open |
| B12 | `local_build.py:102,105` passes `-DCMAKE_BUILD_TYPE` twice, so `checks.yml`'s `CMAKE_BUILD_TYPE: Debug` never applies (always Release). | Open |
| B13 | `MANIFEST.in` shipped local build binaries in an sdist. | Closed by L360 |
| B17 | Every `uv sync` rebuilds all native objects (no build cache across syncs). | Open |
| B18 | The native build parallelises poorly (long serial tail). | Open |
| B25 | The regression page-selection generator was removed upstream and is not restored; selections are kept by hand. | Open, after v1 |
| B27 | loguru's `current_verbosity_cutoff()` reads `s_max_out_verbosity` without its mutex, while `add_callback`/`remove_callback` write it: setting the log callback while workers log is a benign race (a stale cutoff for one statement), like B8. | Open |
| B30 | The `page_error` conformance row has no fixture that system qpdf 11 can recover. | Open (test gap) |
| B31 | A `/Rotate` below 0 or at or above 360 is never normalised. | Open, after v1 |
| B33 | 30,000 words placed outside a 200 × 200 page had not finished decoding after 100 s (1.9 s for the same words inside the page). | Open |
| B34 | Inline images are defiltered and kept even on parse-only pages (memory peak). | Open |
| B35 | Legacy image bytes were unusable for 9% of placements. | Closed by `decoded_image` (L195 (5)) |
| B36 | The process-wide FreeType font cache refuses new files past 24, so a render can depend on earlier renders. | Open, upstream |
| B38 | Rendering depends on the caller's floating-point rounding mode; the spec assumes the default mode. | Open |
| B39 | No conformance fixture contains an embedded font program, so the embedded-font render cache is not exercised by the TSV or the TSan case. | Open |
| B40 | A huge render scale fails as `INTERNAL`, not `INVALID_ARGUMENT`. | Open, after v1 |
| B41 | The legacy `meta_xml` mangled XMP whitespace. | Closed: raw bytes (L87); legacy parser gone |
| B42 | Integer destination pages were read differently per surface. | Closed by L114 |
| B43 | A refused first edit sets `is_modified` without changing the document. | Open |
| B46 | A refused `add_metadata` leaves earlier keys written; documented in spec §11. | Open |
| B47 | Password NFKC uses utf8proc's Unicode version, not RFC 4013's Unicode 3.2. | Kept (L42) |
| B48 | RC4 and AES-128 text passwords are Latin-1 then UTF-8, not PDFDocEncoding. | Kept (L42) |
| B50 | A refused form-field add leaves `is_modified` true (an instance of B43). | Open |
| B51 | On Linux arm64 the pixel row `slice.tsv:294` fails (system fonts differ from macOS). | Open |
| B57 | `release_native_memory_every_n_pages` had no Python route. | Resolved by L195 (1) (D14) |
| B58 | Timings sum repeats into one value per step; no per-occurrence values. | Open, after v1 (L178) |
| B60 | No continuous fuzzing of the content interpreter, fonts, CMaps and the C ABI. | Open, after v1 |
| B61 | One retained view or column keeps its whole page storage alive. | Open |
| B62 | Non-renderable pages keep their render instructions, which nothing can read (`finalize()` moves them unconditionally, `page.h:1561`). | Open |
| B63 | Decoded bitmap samples and retained stream bytes are 68 % of the retained page storage (3a.2 sample). | Open |
| B64 | The result queue is bounded by count only, with no byte budget. | Open |
| B67 | `shape_lines` and `connected_shape_bounds` recompute on every call. | Open |
| B69 | The thread-safe one-page copy (`make_page_decoder_s`) waits on its mutex: 2.5 % of page time at 1 thread, 10.8 % at 12. | Open |
| B70 | A full-page render at scale 2 is about 15% slower than 7.28.0. | Open |
| B72 | The engine, not the binding, limits multi-thread scaling. | Open |
| B74 | A rotated cell's axis box was unordered. | Fixed before v1 (5c part 1) |
| B75 | The file of a `/FileAttachment` annotation outside `/EmbeddedFiles` cannot be reached by the parser or the editor (7.28.0 the same). | Open |
| B76 | `get_fields` reports no page for most fields of some forms (qpdf's widget-to-page lookup). | Open |
| B77 | XFA content is not readable (stream references only, old and new). | Open |
| B78 | A typed `metadata()` on `DocumentInfo` (title, author, dates), on request. | Open |
| B79 | The ligature, space and quote folds of `sanitize_text` have no opt-out (old and new). | Open |
| B80 | Python value types have no `repr`, equality or hash; tables cannot be sliced. | Open, additive |
| B81 | No text-in-rectangle query (Docling's `get_text_in_rect`). | Open, additive |
| B82 | RGB8 output for `Image` (reverses L80 A3; the owner decides). | Open |
| B84 | The XMP text pair (`xmp_text.h`, 316 lines, two ABI functions): bytes only. | Open |
| B86 | `docs/api/spec.md` reads as a project log (≈257 step and ledger ids, "legacy"), and the public headers carry ledger ids. | Open |
| B87 | A page cannot be interrupted once it starts; no per-page work budget. | Open, after v1 |
| B88–B93 | Hostile-input limits: render pixels, decoded-image pixels, decompressed bytes, attachment `max_bytes`, object-JSON nodes, image-import budget. | Open, after v1 (L188) |
| B89 | No decoded-image pixel limit: a small JBIG2, CCITT or Flate stream can describe a gigapixel image. | Open |
| B90 | No decompressed-byte limit on streams (a flate stream that inflates to gigabytes); after v1. | Open |
| B91 | `get_attachment` has no `max_bytes`: a 510 KiB file returned 512 MiB, with 1.5 GiB more peak memory. | Open |
| B92 | `get_object` has no JSON node budget: a 220 KB form gave 1.03 GB of JSON with a 10.3 GB peak (7.28.0 the same). | Open |
| B94 | Decoded images ignore ICC profiles; `/Lab`, colour-key masks and `/Matte` are unsupported. | Open, after v1 |
| B95 | 16-bit images draw wrong; `decoded_image` refuses them (Q71). | Open, after v1 |
| B96 | Re-check B2 (blend modes on win_arm64) on real Windows ARM64 hardware. | Open |
| B97 | Destination points ignored the visible-box offset, so Docling's `page_height - y` was wrong. | Fixed by L197 |
| B98 | With `keep_image_bytes` and no render, the worker still decodes every image placement into the render instructions, which the finished page keeps: work and memory that no render uses. | Open |
| B101 | CentOS Stream 10's `libutf8proc.pc` reports a wrong version; CMake reads `utf8proc.h` instead. | Open (worked around) |
| B102 | A widget whose `/Rect` is stored inverted is still drawn from the raw box: the text-field overlay, the appearance anchor without `/BBox`, and the frame check (a negative height keeps the frame, so it is painted). | Open |
| B103 | An annotation appearance resolves its `Do` names through the page's `/XObject` resources, not the appearance's own `/Resources /XObject`. | Open |
| B104 | 22 pypdf calls `compat.pypdf` lacks, all failing the same way in 7.28.0's shim. | Open, after v1 (L217) |
| B108 | The page decoder's JSON debug path has no setter; remove or expose it. | Open |
| B113 | An eager canvas page decodes each reducible image twice. | Open |
| B115 | No fixture combines 8 form levels with Type 3 glyphs and tiling cells inside. | Open |
| B117 | Annotation appearance streams drop the bitmaps they draw and never tile patterns. | Open |
| B118 | The self-drawing form error names an internal document number that reads like a page count. | Open (wording) |
| B119 | Rerun the quality benchmark (#491's refresh script) on the full bo767 set for docling-pdf and add its section to `docs/quality_benchmarks.md`. | Open |
| B120 | Exported CMYK JPEGs carry an Adobe marker, so Adobe-aware viewers invert them. | Open, upstream |
| B122 | A zero-area filled path counts as an opaque cover in the occlusion tracker. | Open, upstream |
| B123 | A fully transparent paint makes clip-only text count as painted. | Open, upstream |
| B124 | `c_consumer`, `c_consumer_comma_locale` and `sdk_conformance` all write `dpdf-write-row.pdf` in the build folder, so they collided under `ctest -j`. | Fixed: one `RESOURCE_LOCK` |
| B125 | An unreadable sub-folder in a CLI batch aborted the batch. | Fixed: reported and skipped |
| B127 | The same edit gave different bytes (random trailer `/ID`). | Closed by Q163 (L332) |
| B128 | A wrong password reported the engine's internal text and document key. | Fixed in packaging |
| B129 | After upstream #519 the shapes table drops off-page shapes, but instruction-based shape queries still report them. | Open, upstream |
| B130 | Render caches outlive a document; keyed by a 64-bit hash plus length. | Open |
| B132 | A user's Rust program built against `DOCLING_PDF_LIB_DIR` does not start on macOS (`Library not loaded: @rpath/libdocling_pdf.dylib`): `rust/docling-pdf/build.rs` adds the run-time path for the crate's own tests only. | Open |
| B133 | A page error's message shows the internal document key: `Error decoding page 2 of 1: …` ("1" is the key, not the file). | Open |
| B134 | Python `Rect` has no readable printout: `print(page.geometry.crop)` gives `<docling_pdf._native.Rect object at 0x…>`. | Open |
| B137–B148 | CMap and font parsing defects found in the log-level review (uninitialised counts, odd operands, empty ranges). | Open, pre-existing |
| B149 | A `/Rotate` that is not a multiple of 90 is applied by the parser but not by the renderer. | Open |
| B150 | A missing-glyph fallback font depends on what the process rendered before. | Open |
| B151 | Tests skip system-qpdf-11 checks by an environment setting, not by the linked qpdf version. | Open |
| B152 | Comma-locale number parsing in the C API's JSON input. | Closed by L340, L342 |
| B153 | The missing-asset error names only the folder beside the library, not `share/docling-pdf`. | Open |
| B156 | The Python-vs-C++ throughput investigation (L46). | After 0.1.0 |
| B157 | Evidence for the README's feature claims. | After 0.1.0 |
| B158 | The vendored PDFium JBIG2 code records no source revision; two headers point to an unshipped licence. | Open, upstream |
| B159 | Windows zlib paths with backslashes break the bundled qpdf's configure. | Open |
| B160 | An Identity-H font without `/ToUnicode` logs "Unknown CIDSystemInfo" at ERROR; could be WARNING. | Open |
| B161 | The undefined-behaviour checker flags two places in the bundled Blend2D (suppressed for the runs). | Open, upstream |
| B162 | An interrupted fixture fetch followed by a return to the old pin can leave `.hf_revision` beside the other pin's `.listing.json`, so the fetch skips the listing (`cmake/conformance_fixtures.cmake` lines 20–37, 75–76). | Open |
| B163 | `CMakeLists.txt` (~475) takes a tree with `tests/conformance/slice.tsv` and no `.git` for the offline source release, so a half-fetched unpacked tree never fetches again. | Open |
| B164 | `cmake/source_release.cmake` accepts locally edited fixtures (the hash mismatch is kept) into a release built locally. | Open |
| B165 | `tests/c/c_consumer.c` `read_fixture()` accepts an empty second table (`nrows` is cumulative) and does not check `ferror()`. | Open |
| B166 | The sdist ships `tests/test_unit_public_names.py` and `tests/test_unit_performance_docs.py` without the files they read (`MANIFEST.in`). | Open |
| B167 | The regression job configures the C API tests and downloads conformance fixtures it does not need (`regression.yml` ~74–80; fix: `-DDOCLING_PDF_BUILD_C_API=OFF`). | Open |
| B168 | `tests/README.md` (~126) and L363 name `f6556eca` as the dataset pin; `tests/constants.py` has `c9f81898` (L376). | Open |
| B169 | The Intel macOS wheel step in `wheels.yml` (~149–198) is unreachable: no matrix entry is `macosx_x86_64`. | Open, upstream |
| B170 | `pyproject.toml` (~132) copies `docs/migration/docling-parse.md` into the wheel tests, which do not read it. | Open |
| B171 | Publishing does not check that the release tag is `dpdf-v` plus the manifest version, and a release made by hand (the first one) bypasses `check_versions.sh` (`wheels.yml`, `release.yml`). | Open |
| B172 | No test makes the first log-callback registration fail on allocation, in the C++ SDK or the C API (needs fault injection; L378). | Open |

## Idioms

From the part 3 idiom check (L206, answered in L244).

| ID | Fix |
|----|-----|
| IC1 | `dpdf_editor_overlay_page`'s four booleans became one flags word, like `dpdf_editor_open`. |
| IC2 | The spec names all four rect forms of the coordinate calls. |
| IC4 | An unknown value-set number is `INVALID_ARGUMENT`, checked before any change (with Q84). |
| IC7 | Docs: `encoded_image_count` is not the count to loop `decoded_image` over. |
| IC8 | A too-large `glyph_bbox_cache_capacity` gives a message naming the option. |
| IC10 | Spec §1.2 and §1.3 rules and the C++ wrapper list made consistent. |
| IPY1 | The Python editor accepts a `Rect` wherever it takes a rect. |
| IPY2 | The one or two obvious arguments of about 15 Python editor calls may be positional. |

## Steps

| Step | What it delivered |
|------|-------------------|
| 0, 0b | Plan scrutiny against the code and directives; plan rev 3. |
| 1a | Legacy removal: dead code and docs. |
| 1b | Non-threaded facade removed: 1b.1 moved every caller off it, 1b.2 deleted it. |
| 2a | Rename to docling-pdf. |
| 2b | Python-free core target: 2b.1 moved engine headers, 2b.2 the engine builds without Python. |
| 2c | Worker containment: a catch-all around every worker entry. |
| 2d | Locale independence under a comma-decimal `LC_NUMERIC`. |
| 2e | Packaging: 2e.1 RHEL 10 system-library build, 2e.2 Windows amd64 wheels on MSVC. |
| 3a | Baseline and page finalization: 3a.1 benchmark baseline, 3a.2 immutable page storage on the parser path, 3a.3 closure proof test. |
| 3b | C ABI slice and header-only C++ SDK (3b.1 C ABI and plain-C test, 3b.2 SDK). |
| 3c | nanobind slice: 3c.1 MSVC C ABI, 3c.2 binding, 3c.3 Linux and its benchmark, 3c.4 Windows wheels. |
| 4a | Parser slice: 4a.1 engine run contract, 4a.2 request and run contract in C and C++, 4a.3 Python, 4a.4 Rust crate start. |
| 4b | Page content and queries: 4b.1 content tables and geometry (C, C++), 4b.2 text, shape queries, decode options, 4b.3 Python, 4b.4 Rust. |
| 4c | Render and images: 4c.1 render config, native crop, eager render (C, C++), 4c.2 encoded images, 4c.3 Python, 4c.4 Rust. |
| 4d | DocumentInfo: 4d.1 handle and parser sections, 4d.2 editor-read sections, 4d.3 Python, 4d.4 Rust; 4d.S the structure tree (L159). |
| 4e | PdfEditor: 4e.1 handle without edits; 4e.2 edits (4e.2a page edits and append, 4e.2b document and form edits, 4e.2c page views); 4e.3 Python; 4e.4 Rust. |
| 4f | Editor semantics: 4f.1 passwords, encryption, XMP text, image name; 4f.2 JSON dictionaries, outline and form specs; 4f.3 atomic `write_to_path`; 4f.4 Python; 4f.5 Rust; 4f.6 Python rebase (4f.6a) and legacy removal (4f.6b); 4f.7 compat and final checks. |
| 5a | docling-pdf groundtruth: 5a.1 docling-core-free module, 5a.2 reference conversion, 5a.3 truth tests switched, missing-reference rule. |
| 5b | Old Python path removed: 5b.1 last legacy reads native, 5b.2 tests ported (D1–D7), Part A (5b.3–5b.5) and Part B (5b.6). |
| 5c | API completion: part 1 page limits, memory option, rotated cell boxes; part 2 page frame, crops, decoded images, one `PdfEditor`, pypdf shim; part 3 ABI freeze rules, idiom fixes, value sets. |
| Upstream port | Upstream fixes since 7.28.0 ported once (L268–L280); a last port of three commits (L292). |
| CLI | The native `docling-pdf` command-line tool (L281–L300, L323). |
| 0.x version | Version 0.1.0 everywhere; the full freeze moves to 1.0.0 (L290, L312). |
| Log levels | Engine log levels sorted into ERROR, WARNING and INFO (L318). |
| Packaging | Install tree, offline source release, archives, abi3 wheels; W1–W4 (L327–L357). |
| 5d | Release: part 1 (dataset cleanup, licence notices, leak, race and fuzz runs, ABI record, `AGENTS.md`); part 2 waits for the merge (M1 to M6 below). |
| PR stack | Delivery as four upstream PRs P → A → B → C (L367–L377). |

## After the merge

State on 2026-12-17: the four PRs were squash-merged into upstream `main` at 10:48 as `f4f50da6` (#525), `eb7e34e0`
(#526), `219d066f` (#527) and `becb0d1d` (#528); `main`'s tree equals the last stack tree `0f1ec4a3`. #513 is closed
unmerged, the upstream stack branches are deleted, and the repository is renamed to `docling-pdf`. #592 (`c716c36a`)
deployed the docs to https://docling-project.github.io/docling-pdf/ and ran CI on `main`, which passed (L379). 0.1.0 is released on GitHub and PyPI (L381), so the release and CD freeze is
over. Do the steps in order; each names the entries it rests on.

| Step | What to do |
|------|------------|
| M1 | **Merge** 525 → 526 → 527 → 528 into upstream `main`, bottom-up, by squash merge: four commits titled with the PR titles, each keeping its `Signed-off-by` lines for DCO (L367, L369). Merging a PR of a GitHub stack also merges the ones below it; one at a time lets CI on `main` be checked after each. Then close #513 unmerged; it only tracks the full branch. **Done 2026-12-17**: the stack merged all four at once, each as one squash commit signed off for DCO; #513 is closed. |
| M2 | **Clean up.** In the `main` ruleset (repository ruleset "main") make `code-checks / rhel10-system-deps` required, optionally also `run-checks (3.13)` to `(3.15)` (L378 (2)). Delete the upstream branches `pr513-stack/p`, `/a`, `/b`, `/c`; move the fork's `docling-pdf` branch and the local `main` to the new upstream `main`; remove the local stack worktree. Decide Q182 (when new upstream pull requests are taken again) and, when the lock ends, revert the "paused" note of #524. Once the first CI run on `main` passes, exclude `main` from CI's push trigger again (L379 (1)). **Done**: `rhel10-system-deps` is required (L379 (3)); the stack branches were deleted on merge; the stack worktree is removed; CI's push trigger excludes `main` again (release-prep PR). **Open**: the fork branch and local `main`, Q182, #524's note. |
| M3 | **Rename** the repository to `docling-pdf` before the release (L353): the README and the `pyproject.toml` URLs already point there (open finding 9), and PyPI trusted publishing checks the repository name. **Done 2026-12-17.** |
| M4 | **Prepare PyPI.** The `docling-pdf` project holds only the placeholder `0.0.0.dev0`. Add a trusted publisher for the renamed repository, workflow `wheels.yml` (it holds the publish job; L381 (2)), environment `pypi`, after M3; the `pypi` environment exists. The docs site deploys from `main` (L379 (2)); turn on GitHub Pages with GitHub Actions as its source and set the About link. **Done 2026-12-17** (L380 (3)). |
| M5 | **First release, by hand** (L290 (c), L378 (3), `docs/development/releasing.md`). The release-prep PR adds the hand-written 0.1.0 entry of `CHANGELOG.md` (only CD writes entries). On its merge commit (L380 (2)) run `.github/scripts/check_versions.sh` (a release made by hand skips it, B171) and compare the exports with the 0.1 record in `docs/api/abi/` (the C header changed only in a comment since the record). Then `git tag dpdf-v0.1.0 <merge commit>`, push the tag to the upstream repository, `gh release create dpdf-v0.1.0`. The published release starts `release.yml`: wheels, sdist, release archives and the offline source release; PyPI only after the source release job passes. From then on CD counts on from `dpdf-v0.1.0`. **Done 2026-12-17** (L381 (1)). |
| M6 | **5d part 2** and the rest: the remainder of step 5d's release list, then the Post-v1 backlog (to B172) and the open findings; none blocks the release. |
