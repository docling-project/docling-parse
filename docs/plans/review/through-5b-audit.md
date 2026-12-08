# docling-pdf through Step 5b

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - "Docling fit", crop numbers: the 72 ms for 7.28.0 includes its ~50 ms first render of a process. With Docling's real calls, per-crop rendering is 2.2× slower than 7.28.0, and render once and slice 1.08× ([6a §1.5](audit-6a-render-geometry-options.md#15-why-per-crop-rendering-is-slow-now-and-why-the-two-earlier-audits-disagreed)).
> - "Types and Python versions": the owner settled Python ≥ 3.11; Docling drops 3.10 too (L184 (1)).
> - "Release checks", RSS trimming (B57) "queued for a measured client need": the owner made it a public option (L184 (3)).

## Release judgment

Keep the native architecture. Hold the ABI freeze until clean installation and CI work and the editor's public contract is settled. The migration removed docling-core and Pydantic from the runtime, and the measured parallel Python workload is close to native C++.

Reviewed docling-parse `v7.28.0` (`2c1d106`) through Step 5b sign-off `f8ff92f` for parallel batch processing and user-supplied PDFs. Step 5a still requires publishing and pinning the converted corpus. Hosted CI has yet to run. [Ledger L156, L175, L183 and Q16](../LEDGER.md)

## What changed in the engine

The text contraction and Blend2D painting algorithms carried over. Keep immutable page finalization, worker failure containment and cancellation, and synchronized font initialization. The new lifetime and concurrency contracts need them. Keep locale isolation for clients with a comma decimal separator and qpdf 11 outline fixes for the supported RHEL build. Page coordinates, crop and image behavior, missing-content errors and metadata have deliberate API differences. I would have deferred L114's reinterpretation of malformed local bookmark destinations. It was approved, with zero examples among 2,602 corpus outline entries. Keep it documented as an intentional difference. [Engine changes and attribution](through-5b-output-audit.md#core-scope) · [Ledger L114](../LEDGER.md#L109)

## Output fidelity and legacy removal

- **Public clients matched on 1,021 pages from 466 PDFs.** Raw char, word and line text, double-precision quads, font data, cell widget flags, crop boxes, shape and placement counts, and 2× RGBA bytes matched exactly with four workers on macOS ARM64. This sweep used the default crop frame. Editor output, encoded image bytes and other platforms need separate evidence. [Output audit](through-5b-output-audit.md#stored-groundtruth-and-independently-checked-output)
- **The conversion preserved all carried values.** The audit checked 8,111 file pairs, including 7,090 byte-identical PDFs or reference files. Approved changes dropped parser-only bitmap payloads and redundant fields, and represented some missing text as empty strings. Separate render bitmap references still contain the original data. Assertions changed for retired entry points, structure-role resolution, form dumps and error conventions. The inherited text, geometry and PNG comparators are looser than the independent client check. [Reference and assertion audit](through-5b-output-audit.md#stored-groundtruth-and-independently-checked-output)
- **The legacy runtime is gone.** L158 deliberately ships `_page_render_export`, which bypasses the SDK and serializes the renderer's internal data through an exported C symbol. Move it to a developer build if the inspection script can use that build. Otherwise define the support policy. Remove the unused annotation wrapper, test-only page serializer and no-op driver limits. Use the public SDK for comparative benchmarks and keep only the internal probes with a distinct job. [Legacy audit](through-5b-output-audit.md#cleanup-and-decisions)

## Throughput and peak memory

Neutral public clients read the same 2,387 pages from 25 PDFs on an M3 Max. Both Python clients used CPython 3.12. The current Python and C++ clients loaded the same native library. They consumed words, lines and coordinates, with eager RGBA in the render profile. The clients agreed on text and coordinate aggregates and sampled pixel checks. Three fresh-process observations per 12-thread cell gave these medians.

| Work at 12 parser threads | 7.28.0 Python | Current Python | Current C++ |
| --- | ---: | ---: | ---: |
| Text and geometry, seconds | 6.36 | **2.82** | 3.00 |
| Text and geometry, peak GiB | 1.39 | **0.56** | 0.56 |
| Text, geometry and eager rendering, seconds | 9.99 | **5.95** | 5.91 |
| Text, geometry and eager rendering, peak GiB | 1.74 | **0.92** | 0.91 |

Current Python is **2.26× faster** at text and geometry and **1.68× faster** with eager rendering. The text consumer fell from 4.84 seconds materializing and reading pages to 0.16 seconds consuming columns. The single one-thread comparison per profile was close across clients. Upstream wheel toolchain and dependency versions can differ. [Method, raw timings and clients](through-5b-performance-audit.md)

## Code delta

`git diff -M --numstat v7.28.0 f8ff92f` gives 1,107 files, +77,591 / −22,615, for **+54,976 net lines**. The line totals exclude 71 binary deltas. There are 499 exact renames, including the 498 resource files. The groups below partition the net total.

| Area | Net lines |
| --- | ---: |
| Docs, assets and API specification, including +29,920 plans and review records | +31,352 |
| Tests, fixtures and tools, including +11,557 under `tests/` | +11,634 |
| Generated Rust FFI and Python stub | +4,201 |
| Maintained library and native apps | +9,231 |
| Build, CI, packaging and lockfiles | −1,442 |

The C implementation adds 5,548 lines, public headers 3,294, handwritten Rust and its tests 6,674, and nanobind 1,848. Removing pybind code and native apps and simplifying the Python package offsets 8,182. Parser and renderer core are down 477 combined. Engine, editor and top-level native headers add 526 net. The C, C++ and Python conformance runners alone add 7,835 test lines. The long-term cost is maintaining the API surface and testing it across languages.

## Binding coherence and PdfEditor

The parser has a coherent shared model. C uses opaque handles and status codes, C++ RAII and exceptions, Python context managers and memoryviews, and Rust `Result` and ownership. The 0-based pypdf facade is the intended exception to 1-based pages. Fix the C++ SDK's file-path truncation at an embedded NUL, which the Python and Rust clients reject. [Binding audit](through-5b-api-audit.md)

Keep the inherited QPDF editor for mutable documents. It and its page views account for 82 of 198 public C symbols, and Python has a 2,792-line primary editor wrapper. It rejects its own `Source` at open or append and a shallow copy shares close state. Editor-prepared text passwords can fail on parser reopen, and the pypdf facade can read the wrong page during a concurrent structural edit. Fix `Source` interoperability and accidental copying. Specify shared password semantics and enforce or explicitly narrow the stale-view guarantee. Put required compatibility in the existing facade and settle which layer is primary before ABI 1. [Binding and editor audit](through-5b-api-audit.md)

## Docling fit

Docling `0814d649` still uses docling-parse for PDF and DrawingML. A backend-only swap would still build the mutable `SegmentedPdfPage` that preprocessing, OCR, tables, forms and headings use. Feed native views to read-only consumers and allocate mutable OCR or export structures at their point of use. [Current backend](../../../../docling_release/docling/backend/docling_parse_backend.py) · [OCR mutations](../../../../docling_release/docling/models/base_ocr_model.py) · [Plan §11](../standalone-multilanguage-bindings.md#11-docling-and-docling-core-u2-l3-r1)

On a 14-page PDF at four threads, Docling's model-free pipeline spent **54 of 87 ms** materializing pages. A direct native projection built the same 769 ordered text items with matching provenance in **50 ms** total. The existing pipeline also produced ten picture items. This is a feasibility probe for text and geometry. [Reproducer](bench/through-5b/docling_text_projection.py)

Reuse the canvas for OCR crops. After eager rendering at 1×, twelve 3× crops took **72 ms** with the old cache, **162 ms** with repeated native crop calls, and **21 ms** by rendering once and cropping from the retained native canvas. All crop hashes matched. [Crop probe](through-5b-performance-audit.md)

## Memory and hardening

The recorded controlled retention experiment in 3a.2 fell from 9.47 to 7.09 MB per retained page. Most of the remaining tested storage was image samples and stream bytes. Each view retains its page, so keeping a numeric view after processing a renderable page can keep images and renderer state live. The first optimization to test is releasing these views promptly and reducing bitmap retention and queue depth for the intended workload. Then measure canvas-to-RGBA transfer and Pillow conversion at real requested sizes. The small public-client timing spent in bulk column access makes a second cell store or a text arena a lower priority. [Performance audit](through-5b-performance-audit.md)

Targeted address, undefined-behavior and race sanitizer runs found real issues during the port. Their coverage and dependency instrumentation were limited, and the early ASan runs disabled leak detection. Peak RSS and retained allocations answer separate questions from leaks. For the release build, run a small repeatable sanitizer matrix with symbolized failures, leak detection across repeated open/run/cancel/close cycles, and a coverage-guided smoke run through public parse, render and editor entry points. Use a heap allocation profile under long-lived parallel load to distinguish live references, caches and allocator retention. [Performance audit](through-5b-performance-audit.md) · [Clang address sanitizer](https://clang.llvm.org/docs/AddressSanitizer.html) · [Clang race sanitizer](https://clang.llvm.org/docs/ThreadSanitizer.html) · [LLVM fuzzing guide](https://llvm.org/docs/LibFuzzer.html)

## Conformance to Docling's AGENTS.md

- **Types and Python versions.** The package has typed public bindings and project-local `uv` dependency groups. The new `>=3.11` floor is an explicit fork decision that conflicts with Docling's `>=3.10` requirement. A default backend migration must support Python 3.10 or retain the existing backend for that interpreter until Docling formally raises its floor. Align Ruff's target with the chosen contract. Keep native table types for the parser and reserve JSON for genuinely open PDF dictionaries. [Docling standards](../../../../docling_release/AGENTS.md#code-standards) · [Package metadata](../../../pyproject.toml)
- **Paths and interfaces.** Parsed data and most public interfaces are typed. The Python editor's source, image, and forwarding code uses attribute probes to infer what it received. Keep narrowly documented file-like and pypdf compatibility. Replace runtime guesses on the primary API as its contract is settled. [Editor source handling](../../../docling_pdf/_pdf_document.py#L523)
- **Behavior tests.** Preserve comparisons to pre-port outputs, negative cases that exercise public contracts, and real round trips. Cross-language fixture equality shows agreement at the binding boundary. Independent references and real clients are needed for fidelity. Adopt one documented read-only check command and one validation command in this repo. Docling's `make` commands and groundtruth environment variable are repository-specific. The current equivalent uses pre-commit, pytest and CTest, and the fork documents explicit update mode. [Docling validation](../../../../docling_release/AGENTS.md#before-finishing) · [Test instructions](../../../tests/README.md)
- **Untrusted input.** Parser work can outlive a caller's timeout, and pending results are bounded by count. The ledger contains concrete evidence of excess work and memory in outlines, clipped text and inline images. Define the supported service limits on decoded pixels, total work, and memory, then verify them on representative documents and the smallest known regressions. Use process-level limits as the deployment backstop where the native call cannot be interrupted. Docling's ZIP, XML and external-program requirements apply to the code that performs those operations. [Docling input requirements](../../../../docling_release/AGENTS.md#security-input-documents-are-not-trusted) · [Ledger B1, B33, B34](../LEDGER.md#post-v1-backlog-l42)

## Release checks

1. **Fix the clean CI and install paths.** The regression jobs fail before collection when the converted manifest is absent. Publish and pin the checked references, and connect both workflow jobs to the pinned corpus or explicitly build it there until publication. The Ubuntu native job also omits `pdf_syntax` and `write_path` before running all CTest entries. The standalone CMake install rules list the library and headers. A C99 client linked in that layout returned `IO` for missing `lib/pdf_resources` and successfully loaded the same two-page PDF when the asset directory was supplied. Finish the planned installed layout and verify C, C++, Python and Rust from a clean staging directory. [CI reproduction](through-5b-output-audit.md#release-blockers) · [Install rules](../../../CMakeLists.txt#L337)
2. **Choose the release contract before ABI 1.** Resolve the Python version floor, the supported platforms and the editor surface. Document the layout of the new public editor input structs and verify that additive updates can load an existing client. Decide whether to fix Windows ARM64 blend modes before shipping or declare the unsupported mode. Fix wrong-path and source interoperability issues. Prevalidate metadata keys so a refused batch cannot keep an earlier write (B46). [Binding audit](through-5b-api-audit.md) · [Ledger B2, Q15, Q16](../LEDGER.md#open-questions-for-the-user)
3. **Make direct Docling consumption an adoption milestone.** Compare final output, wall time, and peak and retained memory on the actual Docling pipeline. Include a text PDF, a scan or embedded-image PDF, and a document with forms. Check cancellation, page lifetime and pixel materialization under the same queue and batch limits as the deployment.

Keep per-occurrence timings (B58) and RSS trimming (B57) queued for a measured client need. Remove unused diagnostics and the dead document annotation path (B26, B59) after checking their remaining test and tool callers. Retain meaningful editor and pypdf round-trip tests. Defer unrelated formatting and malformed-PDF fidelity improvements and report upstream work at the layer that owns it.

## Decisions to revisit

- **Support and upgrade path.** Decide whether docling-pdf should still cover every interpreter and platform targeted by the default Docling backend. Choosing a narrower set is viable if Docling keeps an explicit fallback. The Python floor was treated as packaging scope when it also affects the downstream upgrade contract.
- **First stable surface.** Confirm which editor operations and developer diagnostics get the compatibility commitment of ABI 1. The ledger records approval of the editor port and render diagnostic. The design review should have asked separately which portions needed stable installed support, informed by actual users. Default to one editor implementation and keep compatibility adapters only where a client needs that interface.
- **Definition of done for the port.** Ask for evidence from one direct client and one real downstream pipeline before finalizing a slice's success criteria. The plan explicitly moved the performance comparison to 5c, and it put the Docling migration outside the library's release gates. I would keep ownership with each repository and give adoption a measurable checkpoint. The overlooked release questions are what a clean installed consumer can find, what a retained view pins, what can interrupt long processing, and which published output differences are accepted on each supported platform.

## Verification scope

The focused Python binding, editor and pypdf suites passed **1,100 tests**. C and C++ conformance clients compiled against the public headers and passed **1,021 rows each** with the 5b library. The evidence also includes the independent upstream comparison, neutral benchmarks and a direct Docling projection. The shipped-artifact matrix, release-wide leak check and full Docling OCR and layout pipeline remain open.
