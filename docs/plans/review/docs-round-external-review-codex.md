What this change does: It replaces the README with a short front page and adds a documentation site covering installation, concepts, usage, migration and development. The requested structure is present, but I found three major issues and several smaller corrections.

1. **MAJOR — The C quick start silently succeeds after a page fails.**  
   [docs/getting_started/quickstart.md:61](docs/getting_started/quickstart.md:61), also lines 205 and 355. **Introduced by `c573905`.**

   `dpdf_run_next()` returns `DPDF_OK` for `DPDF_RUN_PAGE_ERROR`. The examples then stop or skip their body and return zero without reporting the error. A direct C-interface probe on `tests/conformance/damaged_page.pdf` returned status `0`, state `2`, page `2`, and a populated error. The documented branch treats that as successful completion and leaks the error.

   **Fix:** Handle `DPDF_RUN_PAGE_ERROR` separately. Report and release its error, then either continue or exit unsuccessfully.

2. **MAJOR — The native build commands fail with the default Visual Studio generator.**  
   [docs/getting_started/installation.md:55](docs/getting_started/installation.md:55), repeated in the native usage and development commands. **Pre-existing in the old README; carried into `c573905`.**

   `CMakeLists.txt:83` restricts Visual Studio configurations to `Release`. However, CMake’s Visual Studio build command selects `Debug` when `--config` is omitted. The documented command therefore requests a configuration this project does not generate. This is inferred from the [CMake generator source](https://github.com/Kitware/CMake/blob/v4.2.0/Source/cmGlobalVisualStudio10Generator.cxx#L1165); Windows was not run.

   **Fix:** Use `cmake --build … --config Release` and matching install commands. Add `-C Release` to Windows test commands.

3. **MAJOR — Encoded-image extraction is incorrectly described as preserving the stored bytes.**  
   [docs/concepts/rendering.md:56](docs/concepts/rendering.md:56), also `concepts/documents-and-pages.md:35`, `usage/python.md:285` and `usage/cli.md:120`. **Introduced by `c573905`.**

   These passages promise bytes “as stored” in the PDF. Spec §9 explicitly allows re-encoding: Flate images become JPEG, and some JPEG images are corrected and re-encoded. A live probe of `tests/conformance/images.pdf`, page 2, returned `/Im2` as `ImageFormat.jpeg`, beginning `ffd8ffe0`, although its source uses Flate compression.

   **Fix:** Describe these as encoded extraction bytes. Explain the re-encoding cases and avoid implying lossless preservation.

4. **MINOR — The C error-checking helper depends on argument evaluation order.**  
   [docs/getting_started/quickstart.md:51](docs/getting_started/quickstart.md:51), repeated throughout all three C examples. **Introduced by `c573905`.**

   In `check(dpdf_source_from_file(..., &err), err)`, C permits reading the second argument before the first call updates `err`. The helper can receive the previous null pointer and print an empty diagnostic. `src/capi/docling_pdf.cpp:1292` returns `""` for `dpdf_error_message(NULL)`.

   **Fix:** Store the status first, then call `check(status, err)`, or pass `&err` to a helper that dereferences it after entering.

5. **MINOR — The migration map omits two load-error categories.**  
   [docs/migration/docling-parse.md:82](docs/migration/docling-parse.md:82). **Pre-existing in the old README; carried into `c573905`.**

   The replacement for `PdfLoadError` lists only `DamagedError`, `IoError` and `PasswordError`. Baseline `2c1d106:docling_parse/pdf_errors.py` also defines `UNSUPPORTED` and `UNKNOWN` load categories. The new `UnsupportedError` and `UnknownError` exist, so translating a catch using the listed three classes loses coverage.

   **Fix:** Include all five load categories, or explain catching `dp.Error` around the load operation.

6. **MINOR — Two migration-table rows change the old meaning.**  
   [docs/migration/docling-parse.md:276](docs/migration/docling-parse.md:276) and line 282. **Pre-existing mappings, carried into `c573905`.**

   - `dimension.rect` represented the selected boundary. Baseline `_get_boundary_bbox()` chooses media or crop. Mapping it unconditionally to `geometry.crop` is wrong for media-boundary requests.
   - Baseline `has_chars`, `has_words` and `has_lines` were set from `len(cells) > 0`. They did not merely indicate availability. A live blank-page probe returned three available, empty tables without `MissingContentError`.

   **Fix:** Map the rectangle according to `page_boundary`. Map the flags to table non-emptiness, while explaining separately how disabled content raises `MissingContentError`.

7. **MINOR — Pinning fallback files does not guarantee identical rendering across machines.**  
   [docs/getting_started/installation.md:196](docs/getting_started/installation.md:196), also `docs/faq.md:16`. **Pre-existing claim, carried into `c573905`.**

   `src/render/blend2d_font_resolver.h:349` tries name resolution before fallback selection. It returns a usable local match immediately. Machines with different matching fonts can therefore render differently despite identical fallback variables.

   **Fix:** Limit the promise to fonts actually selected through fallback. Explain that reproducibility also requires matching resolved fonts and rendering dependencies.

8. **MINOR — `renderable` is not always the second positional argument.**  
   [docs/usage/python.md:118](docs/usage/python.md:118). **Introduced by `c573905`.**

   The stubs declare `all(doc, renderable=False)`, `pages(doc, pages, renderable=False)` and `range(doc, first, last, renderable=False)`. It is respectively the second, third and fourth positional argument.

   **Fix:** Remove the positional-argument aside or qualify it as applying only to `all()`.

9. **MINOR — The developer guide promises an installed benchmark executable that is not installed.**  
   [docs/development/building.md:52](docs/development/building.md:52). **Introduced by `c573905`.**

   “Installs them” includes `run_scaling.exe` from the preceding sentence. `CMakeLists.txt` creates that executable but has no install rule for it. The existing install manifest likewise contains no `run_scaling.exe`.

   **Fix:** State that installation covers the library, headers, resources and command-line tool; the benchmark remains in the build directory.

10. **MINOR — “Everything else is quick” contradicts the linked specification.**  
    [docs/concepts/threads-errors-memory.md:44](docs/concepts/threads-errors-memory.md:44). **Introduced by `c573905`.**

    Spec §1.4 identifies other costly calls. In particular, connected-shape grouping runs on every call and can take quadratic work; `src/parse/pdf_decoders/page_storage.h:523` contains the nested scans. `document_info()` also builds its snapshot eagerly.

    **Fix:** Remove the blanket sentence and name these exceptions.

11. **MINOR — Required not-final markers are missing from several passages.**  
    **Introduced by `c573905` and `28d1a6e`.** The requirements explicitly cover every relevant passage. Confirmed gaps include:

    | Topic | Unmarked passages |
    |---|---|
    | `cli` | `README.md:8`, `:23`, `:211`; `docs/index.md:3`, `:7`, `:38`; `docs/concepts/index.md:5`; `docs/concepts/threads-errors-memory.md:78`; `docs/faq.md:23`, `:28`; `docs/usage/index.md:13`; `docs/reference/index.md:14`; `docs/migration/docling-parse.md:268` |
    | `cli` | `docs/getting_started/installation.md:25`, `:41`, `:65`; `docs/development/building.md:4`, `:17`, `:51` |
    | `packaging` | `docs/index.md:36`; `docs/migration/docling-parse.md:14–18`, `:29–30`; `docs/development/building.md:17–18`, `:52`; `docs/reference/c.md:4–5`; `docs/reference/cpp.md:4–5` |
    | `versioning` | `docs/index.md:42`; `docs/reference/c.md:3`, `:13–14`; `docs/development/releasing.md:10–23`, which has only a packaging marker |

    **Fix:** Add nearby markers with the matching topic and recheck condition. Explicit page-wide markers can cover pages devoted to one topic.

12. **MINOR — The Python build-cache workaround lacks both required markings.**  
    [docs/development/building.md:34](docs/development/building.md:34). **Introduced by `c573905`; the underlying build behavior is pre-existing.**

    Removing `build/` after switching Python versions is presented as ordinary guidance. The framework report describes it as the remedy for producing an extension for the previous interpreter. It has neither a visible warning box nor a not-final marker, as L317 requires for workarounds.

    **Fix:** Put this advice in a `!!! warning "Workaround"` box and add a packaging marker stating when to recheck it.

13. **MINOR — Some prose still uses unexplained tool acronyms.**  
    [docs/getting_started/installation.md:117](docs/getting_started/installation.md:117) uses “CRB and EPEL”; `docs/development/building.md:38`, `:72` and `docs/development/testing.md:22` use “CI”. **Introduced in the new documentation by `c573905`.**

    These are clear exceptions to the owner’s plain-language requirement.

    **Fix:** Explain the package repositories and replace “CI” with “automated checks”.

The README otherwise meets the requested order, length—247 lines—full-URL requirement and restriction on legacy discussion. All requested documentation sections exist. Zensical parsed the configuration; all 41 navigation targets exist, plans are excluded, and all 89 explicit Python reference targets resolve statically. The workflow installs only the docs group and does not invoke the native build.

The lockfile adds 18 packages and removes none. No existing package version changes, although existing dependency markers and lock metadata are also normalized. The listed bundled-library licenses match the fetched sources inspected; the accepted licensing questions remain excluded from these findings. I found no private paths, host names, credentials or private repository names in the scoped changes or commit messages; ordinary public credits and sign-offs remain.

Validation: 27 read-only Python snippets ran successfully, 14 read-only CLI invocations matched the documented behavior, and all 18 C/C++ examples passed syntax checks. No files were modified. Native and site builds were not rerun; Rust compilation could not complete under the filesystem write restriction.

**Verdict: REQUEST CHANGES.**