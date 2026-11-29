# Step 4a scoping: parser slice (`PageRequest`/`Run` contract) and the Rust start

Read-only investigation at `0621d48` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1, U7–U9, L26, L29–L32, L40,
L42, L46, L52–L59, the 3a–3c step-log rows, backlog B1–B21, Q16), plan §3 rules 1–5, §4, §6, §9.1–§9.4, §10, §12.3,
§12.4, §13.2, §13.5, §14 "4a" and "4b"–"4d", §15.1, `review/step3c-scoping.md`, `review/step3b-scoping.md` §5.4 and §9,
`review/step3b2-implementation-report.md` §4.4, `review/step3c2-implementation-report.md`, and the code
(`include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/engine/*.h`,
`src/python/native.cpp`, `app/pybind_parse.cpp`, `app/run_scaling.cpp`, `docling_pdf/{__init__,pdf_parser,pdf_errors}.py`,
`src/parse/config.h`, `src/parse/qpdf/load_error.h`, `src/edit/editor.h`, `docs/api/spec.md`, `CMakeLists.txt`,
`cmake/extlib_loguru.cmake`, `.github/workflows/checks.yml`, `tests/conformance/`, `tests/c/`, `tests/cpp/`, every
caller found by `git grep`). Also read: loguru's `loguru.cpp` in the existing `build/_deps/` (not in the tree) for its
callback locking. Nothing was built, installed, downloaded or contacted (no VM, no container). Line numbers are at
`0621d48`.

**Short version.**

- 4a needs **four serial sub-steps**, reviewed together:
  - **4a.1** the engine's run contract and the legacy port (the deletion sub-step);
  - **4a.2** the C ABI and C++ SDK contract, C/C++ conformance, the TSan exit;
  - **4a.3** the Python surface over it, the re-export, the GIL-safe log callback;
  - **4a.4** the Rust crates and their conformance, the Linux container run, the final checks.
- **Deletion scope is small.** 4a deletes the engine's `has_tasks`/`get_task` and their end-of-stream sentinel (the
  C ABI and the pybind11 module move to one typed engine `next()`), the public `DoclingThreadedPdfParser.has_tasks()`/
  `get_task()` (5 callers, all portable), and the dead `do_thread_safe`. **`DoclingThreadedPdfParser` itself cannot
  go in 4a**: every other caller reads `get_page()`, `get_image()` or `get_annotations()`, which land in 4b–4d, and the
  regression truth is `SegmentedPdfPage` until 5a. The parser/renderer split waits for eager render (4c), and
  `release_native_memory_every_n_pages`/`native_memory.h` wait for Docling (A5).
- **The surface delta** is one request builder, cancel, unload, multiple sequential runs, `page_count(Source)`, a log
  callback, a default log level, per-category error types, a `CANCELLED` state and 1-based page-error messages.
  Nothing else (§1.3 lists what 4a does not add).
- **Genuine user decisions:** freeze the ABI or not (A1), the default log level (A2), how Python receives log
  records (A3), how a cancelled run ends (A4), when allocator trimming goes (A5), the Rust toolchain/MSRV/bindgen route
  (A6), the Windows VM (A7).
- **Host finding:** `cargo`/`rustc` are not on `PATH`, but a Rust **1.88.0** toolchain sits in `~/.rustup`
  (485 MB, minimal profile, no `~/.cargo` proxies); it runs (`rustc 1.88.0`, `cargo 1.88.0`).

---

## 1. Surface delta

### 1.1 What exists (the 3b/3c slice)

- C: 36 `dpdf_*` (`include/docling_pdf.h:115-191`). `dpdf_parser_create(threads, max_pending_results, renderable, …)`
  (`:141`); `dpdf_run_create(parser, &run, err)` covers every loaded document (`:153`); states `PAGE`, `PAGE_ERROR`,
  `DONE`, `FATAL` (`:63-66`); `DPDF_ERR_CANCELLED` reserved (`:52`, spec §1.3 "reserved (4a)").
- The C ABI keeps parser bookkeeping in unsynchronised fields (`src/capi/docling_pdf.cpp:100-110`: `next_doc`, `docs`,
  `run_created`); one run per parser for life (`:406`); `run_created = true` is set **before** the workers start
  (`:410-413`); page errors are `UNKNOWN` (`:469`).
- C++: one `Error` type (`include/docling_pdf.hpp:49-63`), `ParserOptions{threads, max_pending_results, renderable}`
  (`:613-618`), `Parser::run()` without arguments (`:646-653`).
- Python: `docling_pdf._native` 1:1 (`src/python/native.cpp`), `Error(RuntimeError)` (`:174-195`), `Parser`/`Run`
  behind `guarded<T>` (`:97-123`: every call releases the GIL, then takes the adapter mutex). Not re-exported
  (`docling_pdf/__init__.py:12-15` lists only `PdfEditor`, `PdfExtractionMode`).
- Spec status: "UNFROZEN until step 4a" (`docs/api/spec.md:3`); threads are undefined for release-during-call
  (`:84-91`); default log level is loguru's (`:111-112`).

### 1.2 What 4a adds

Names follow plan §2, §6 and §9.1. "No public structs" (rule 4) means a request crosses as an opaque builder handle,
which also lets 4b/4c add options as setters without breaking anything.

| Family | C (new or changed) | C++ SDK | Python (`docling_pdf`) | Plan |
|---|---|---|---|---|
| request | `dpdf_request_create(uint64_t doc, dpdf_request_t** out, err)` (all pages); `dpdf_request_set_range(req, int32_t first, int32_t last, err)` (inclusive, 1-based, end clipped as today); `dpdf_request_set_pages(req, const int32_t* pages, size_t n, err)` (sorted and de-duplicated as today); `dpdf_request_set_renderable(req, bool, err)`; `dpdf_request_release(req)` (caller-owned, no retain, like `dpdf_error_t`) | `PageRequest::all(doc, DecodeOptions = {})`, `::pages(doc, {…}, opts)`, `::range(doc, first, last, opts)`; `DecodeOptions{bool renderable = false;}` | `PageRequest.all(doc, renderable=False)`, `.pages(doc, [..], …)`, `.range(doc, first, last, …)` | §6, §5 (only `renderable` in 4a) |
| parser | `dpdf_parser_create(threads, max_pending_results, out, err)` **loses `renderable`** (it moves to the request); `dpdf_parser_unload(parser, doc, err)` | `Parser::unload(DocumentId)`; `ParserOptions` loses `renderable` | `Parser(threads=4, max_pending_results=32)`; `unload(doc)` | §6, §9.1 |
| run | `dpdf_run_create(parser, const dpdf_request_t* const* requests, size_t n, out, err)` (n ≥ 1); `dpdf_run_cancel(run, err)`; `dpdf_run_cancel_document(run, doc, err)`; state `DPDF_RUN_CANCELLED 5` | `Parser::run(std::span<const PageRequest>)` (+ an `initializer_list` overload); `Run::cancel()`, `Run::cancel_document(DocumentId)` | `Parser.run(requests)`; `Run.cancel()`, `Run.cancel_document(doc)` | §6, §9.1 |
| lib | `dpdf_page_count(const dpdf_source_t*, int32_t* count, err)`; `dpdf_set_log_callback(dpdf_log_fn fn_or_null, void* user_data, err)` with `typedef void (*dpdf_log_fn)(void* user_data, int32_t level, const char* message)`; the library's default level (A2) | `page_count(const Source&)`; `set_log_callback(std::function<void(LogLevel, std::string_view)>)` (SDK-side trampoline) | `page_count(source)`; `set_log_callback(fn \| None)` (A3) | §6, §9.1, §3 rule 4, L32, L52 A2/L53 |
| source | `dpdf_source_has_password(const dpdf_source_t*, bool* out)` (status-returning getter) | used by the SDK to fill `PasswordError::password_supplied()` | `PasswordError.password_supplied` | §3 rule 3 ("with `password_supplied`") |
| errors | unchanged codes; page-error **messages** name the 1-based page | one class per category, `PasswordError`, `DamagedError`, `UnsupportedError`, `IoError`, `UnknownError`, `InvalidArgumentError`, `MissingContentError`, `ClosedError`, `CancelledError`, `FatalError`, `InternalError`, all `: Error` (the three edit categories come with 4e) | the same names, all subclasses of `Error(RuntimeError)`; `IoError`, not `IOError` (a builtin alias of `OSError`) | §3 rule 3, L52 b13, L56 b13, §10 "Errors naming a page" |

**Contract text that 4a writes into the spec** (§1.4, §5, §6 of `spec.md`):

- **One non-terminal run per parser.** `run_create` fails with `INVALID_ARGUMENT` while another run of the parser is
  still running. Once a run is terminal (`DONE`, `CANCELLED`, `FATAL`), a new run may start without releasing the old
  handle, which then keeps returning its terminal state. This is what retries need (plan §6: "Retries … are new
  requests").
- **Load** is refused while a run is running (as today, `docling_threaded_base.h:685-691`), and allowed between runs.
- **Unload** is refused with `INVALID_ARGUMENT` while any page of a running run is outstanding (as today, `:702-705`).
  It is allowed after `DONE`, or after the outstanding pages are cancelled (Docling's "cancel, then unload", plan §11).
  Pages already returned survive it (plan §6; storage owns no decoder since 3a).
- **Cancel.** `dpdf_run_cancel` and `dpdf_run_cancel_document` may be called from **any thread**, also while another
  thread is inside `dpdf_run_next` on the same run. They are the only run calls with that permission. A blocked
  `next()` wakes. After `cancel_document`, that document's undelivered pages vanish and the run goes on. After
  `cancel`, `next()` returns `CANCELLED` (A4). Repeated, unknown-document and after-terminal calls are no-ops.
- **Destroy.** The last release of a run cancels it, wakes blocked producers, joins the workers and makes the parser
  reusable. The last release of the parser shuts the engine down (today's `shutdown_workers`, `:265-284`). A run
  retains its parser, so "destroying the parser" while its run lives takes effect at the run's last release. This
  refines plan §6's sentence and must say so. Releasing a handle while another thread is inside a call **on that
  handle** stays a caller error in C. The C++ SDK and Rust rule it out by ownership. Python serialises it (§3.5).
- **Run total** is the sum of the request selection sizes, unchanged by cancel.
- **Requests** may name one document several times, for example pages 1–3 parse-only and page 5 renderable. Results
  are independent.

### 1.3 What 4a does not add (push-back; each item has a later home)

| Not in 4a | Why | Where |
|---|---|---|
| `document_info` | `docs/api/spec.md:356` lists it under 4a, but plan §14 4d owns `DocumentInfo` and §12.4 maps `get_annotations` there. **Disagreement: spec §11 is wrong; fix it in 4a.2.** | 4d |
| eager `RenderConfig` in a request, `render_target_ppu`, `keep_image_bytes` | `RenderConfig` does not exist yet | 4c |
| `DecodeTuning` (sanitization, duplicates, ActualText, …) | the fields shape content that 4b specifies | 4b |
| a `(doc, range)` cursor scheduler (plan §6) | the per-task key string goes once a task is `{uint32 request, int32 page}` (8 bytes). A cursor scheduler is a rewrite with no measured need (b5). | not planned |
| `unload_all` in the ABI (§12.4 "convenience") | bindings can loop; no caller of the new API | when a caller needs it |
| buffer-protocol `Source.from_bytes` input (3c scoping §1.6 put it in "4a (loader)") | no 4a caller; Docling's BytesIO path stays on the legacy parser until 4b+ | with Docling's move |
| an ABI-level fault-injection seam for `FATAL` | a production test hook in `libdocling_pdf`; the engine-level tests already prove the fatal path (`tests/cpp/test_worker_containment.cpp`) | not planned (§15.1's fatal conformance row stays engine-level, recorded) |
| a Python-vs-C++ throughput comparison | L46 | 5c |
| Rust installed/vendored builds, pkg-config, crates.io | plan §13.2, §14 5c | 5c |

### 1.4 What stays for 4b–4d (unchanged by 4a)

Geometry, every other table and field, `text(mode)`, `shape_lines`, `connected_shape_bounds`, timings, diagnostics
(4b); `RenderConfig`, `RenderContext`, eager render, crop, `EncodedImage`, `to_pil` (4c); `DocumentInfo`, one outline
reader (4d); the §10 page-number rows other than "threaded result", "end-of-stream" and "errors naming a page" (4b–4f).

---

## 2. Migration: what 4a can delete and what it must keep

### 2.1 The iteration machinery (`has_tasks`/`get_task`)

**Engine.** `has_tasks()` starts the batch and reports whether results remain
(`src/engine/docling_threaded_base.h:810-829`). `get_task()` blocks and returns a sentinel with `page_number = -1` at
the end (`:914-952`). 4a.1 replaces both with one typed call that the C ABI and the pybind11 module share:

```cpp
enum class run_state { page, page_error, done, cancelled, fatal };
void start_run(std::vector<run_request>);     // run_request = {key, 0-based pages, shared_ptr<const decode_config>}
std::pair<run_state, ResultType> next();      // blocks; no sentinel, no throw for fatal (state + message)
void cancel_run();                            // cancel_document for every document of the run
void end_run();                               // cancel, join, reset: the parser takes a new run
```

The legacy load-time selection (`key2scheduled_pages`, filled by `load_document*`, `:364-368`, `:449-453`) stays. The
pybind11 binding builds the legacy run from it lazily, on its first `next_result()`, as `has_tasks` does today. The
lazy start lives in the binding, not as a second mode in the engine.

| Caller of `has_tasks`/`get_task` | Where | 4a action |
|---|---|---|
| C ABI | `src/capi/docling_pdf.cpp:413`, `:450` | → `start_run`/`next` (4a.1 keeps 3b behaviour; 4a.2 adds requests) |
| pybind11 `_threaded_pdf_parser`, `_threaded_pdf_renderer` | `app/pybind_parse.cpp:1132-1150`, `:1401-1410` | replace both bindings with `next_result()` (GIL released) |
| `DoclingThreadedPdfParser.iterate_results` | `docling_pdf/pdf_parser.py:1606-1618` | loop over `next_result()`; same results, same `RuntimeError` on fatal (L30) |
| public `DoclingThreadedPdfParser.has_tasks()`, `get_task()` | `pdf_parser.py:1593-1604`, `:1620-1627` | **delete** (Docling does not call them, plan §11) |
| `tests/test_unit_threaded_cancellation.py:87-105` (`test_cancel_between_has_tasks_and_get_task`), `:118`, `:133-147`, `:166-167`, `:221` (subprocess scripts) | tests | port to `iterate_results()`. Drop the "between has_tasks and get_task" case: one `next()` call has no such window. The engine test covers cancel while the consumer waits (§3.4). |
| `tests/test_unit_worker_containment.py:47-49` | test | `list(parser.iterate_results())` twice (fatal stays terminal until unload) |
| `tests/test_regression_threaded_parse.py:404` | test | start through one `next()` of `iterate_results()`, then the unload raises as before |
| `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:1330-1331` (the frozen 3a.1 replay) | script | `for _ in parser.iterate_results(): pass`. It is a no-op drain after full consumption, so the measured work is unchanged (b12). |
| `app/run_scaling.cpp:813-867` (native benchmark driver) | app | mechanical port to `next()` |
| `tests/cpp/test_threaded_cancellation.cpp` (≈15 uses), `test_worker_containment.cpp` (≈12), `test_locale.cpp:132-134`, `test_page_finalization.cpp:353-355`, `probe_retained_memory.cpp:125-127` | C++ tests | mechanical port; the hooks `on_unload_joining`/`on_publish_waiting` (`:173-176`) stay |
| `README.md:165` ("leaves batch startup to `has_tasks()`"), `pdf_parser.py:1589` docstring | docs | reword |
| `docs/performance_benchmarks/python-binding-gate.md:25` (frozen spec text "drain (`has_tasks`/`get_task`)") | frozen doc | leave it; the 4a.1 report records the rename (b12) |

**Result: `has_tasks`/`get_task` and the `-1` sentinel are deleted in 4a.1**, and the §10 rows "threaded result
`page_number`" and "end-of-stream result" are closed at the engine. This satisfies §12.3's 4a row for these two.

### 2.2 `DoclingThreadedPdfParser` and `PageParseResult`: kept

What its callers read (`git grep` over `tests/` and `scripts/`, 33 files):

| Capability used | Files (examples) | Lands in |
|---|---|---|
| `get_page()` → `SegmentedPdfPage` | `test_regression_parse.py` (14 calls, the truth writer), `test_regression_threaded_parse.py`, `pdf_builder.py::parse_page` (≈16 test users), `test_unit_patterns.py`, `test_unit_acroform_widgets.py`, … | tables in 4b; the **truth** is docling-core JSON until **5a** |
| `get_image(scale/canvas/crop)` | `test_regression_threaded_render.py` (23), `test_unit_soft_masks.py`, `test_unit_transparency.py`, `run_quality_benchmarking.py`, … | 4c |
| `get_annotations()`, `get_marked_content()` | `test_regression_parse.py`, `test_unit_signed_form_json.py`, `test_unit_structure_classmap.py` | 4d (4b for the per-cell linkage) |
| `get_shape_lines`, `get_connected_shape_bounding_boxes`, `intersects_with` | `test_unit_shape_queries_page_frame.py`, `test_unit_shape_boundary_origin.py` | 4b (`intersects` exists, the others do not) |
| `get_timings`, `get_decoder_timings` | `run_performance_analysis.py`, `test_regression_threaded_parse.py` | 4b |
| `_export_render_instructions_json`, `_export_bitmap_artifacts` | `test_regression_embedded_fonts.py`, `inspect_rendering.py`, `test_unit_type3_fonts.py` | internal debug tooling (§12.4), pybind11 until 5b |
| only load / iterate / cancel / unload / load errors | `test_unit_threaded_cancellation.py`, `test_unit_threaded_page_range.py`, `test_unit_worker_containment.py`, `test_unit_load_failure*.py`, `test_unit_render_worker_exit.py` | 4a, but they test the **legacy class**, which stays, so they stay as its tests |

- Docling itself consumes `iterate_results` + `cancel` + `unload` and reads `get_page`/`get_image`/
  `_require_page_decoder().get_page_shapes()` (plan §11). It cannot move before 4b–4d.
- **Disagreement with plan §14's migration rule** ("deletes the old iteration machinery only once the page, render and
  info tests have moved (by 4d)", `standalone-multilanguage-bindings.md:423`): the parse regressions compare
  `get_page()` against docling-core truth, which only 5a converts. So `DoclingThreadedPdfParser`, `PageParseResult`,
  `ThreadedPdfParserConfig` and the pybind11 threaded classes live until **5b**, not 4d. This is a ledger note, not a
  4a change.
- 4a therefore **adds** the new `Parser` beside the old one. It moves no test off the legacy class except the
  `has_tasks`/`get_task` call sites above. New-API coverage comes from the conformance file and new tests (§5).

### 2.3 The other §12.3 "4a" items

| Item | Code | Callers | 4a? |
|---|---|---|---|
| `do_thread_safe` | `src/parse/config.h:92` (no reader: `git grep thread_safe -- src` finds only the field, its print at `:256` and the engine's forced write `docling_threaded_base.h:244`); pybind11 `def_readwrite` `app/pybind_parse.cpp:492`; `DecodeConfig.do_thread_safe` `pdf_parser.py:442`, `:476`; setters `app/run_scaling.cpp:300,1062`, `tests/cpp/test_stream_state_lifetimes.cpp:132`; field list `scripts/benchmarking/run_performance_benchmarking.py:528`; probe metadata `tests/cpp/run_memory_on_lines.py:731` | all setters of a no-op | **delete in 4a.1**. Pydantic's default `extra="ignore"` silently ignores a caller that still passes it. |
| `_threaded_pdf_parser` / `_threaded_pdf_renderer` split | `pdf_parser.py:1436-1450`; `docling_threaded_renderer.h` | every `render_config` user (Docling's eager render, `test_regression_threaded_render.py`) | **no**. The renderer engine *is* the eager-render pipeline. Its replacement, an eager `RenderConfig` per request, is 4c. The engine merge goes to 4c, the Python class to 5b (b13; deviation from §12.3). |
| `release_native_memory_every_n_pages`, `native_memory.h` | `config.h:93`; `docling_threaded_base.h:32,787-800`; `pdf_parser.py:443,477`; `run_scaling.cpp:302`; `probe_retained_memory.cpp:39,66`; frozen spec `python-binding-gate.md:28` (128 on both sides) | **Docling** (a Docling CLI option, plan §11), the frozen 3a.1 drivers, `run_performance_benchmarking*.py` | **user decision A5**. Deleting it silently turns off `malloc_trim` for Docling on glibc (pydantic ignores the stale field), and it breaks the frozen benchmark spec. Recommended: never public in the new API (it is not), keep it on the legacy path until 5b. |
| pybind11 page-count module functions (`get_number_of_pages*`, `app/pybind_parse.cpp:346-354,410-425,872-878`) | callers: `tests/test_unit_page_count.py`, the truth writer `test_regression_parse.py:27,660`, five benchmark scripts | keep until 5b: the frozen replay script uses them (`:1596`). New-API page counts get their own rows (§5). |
| `ThreadedPdfParserConfig.loglevel` / `pdf_parsers.set_loglevel` | the pybind11 module's own loguru | keep until 5b (legacy binary; Docling passes it) |

**Deletion scope in one line:** engine `has_tasks`/`get_task` and the sentinel, the public Python
`has_tasks()`/`get_task()`, and `do_thread_safe`. Everything else named for 4a stays for 4c (split) or 5b.

---

## 3. Concurrency items

### 3.1 The log callback (L32, L52 A2): what deadlocks, and the design that cannot

**Facts (verified).**
- loguru calls every callback while holding its process-wide `static std::recursive_mutex s_mutex`
  (`loguru.cpp:194`; `log_message` locks at `:1389`, the callback loop is `:1440-1450`).
- `add_callback`/`remove_callback` take the same mutex (`:922-930`, `:986-988`). So once `remove` returns, no call is
  in flight.
- The engine logs while holding `queue_mutex`: the whole load (`docling_threaded_base.h:318`, `:407` through
  `:413`/`:434`), `validate_load_state` (`:689`), and decoder destructors on unload (`:529`).
- The engine never logs `FATAL` (`git grep 'LOG_S(FATAL)' -- src` is empty). That matters because loguru aborts the
  process on a FATAL message (`log_message(..., abort_if_fatal)`).

**Why a callback that takes the GIL deadlocks**, even with 3c's adapters (which release the GIL before taking their
mutex, `native.cpp:107-112`):
1. A worker W logs, takes `s_mutex`, enters the callback and waits for the GIL. Python thread P holds the GIL and calls
   `set_log_callback(None)` (or any native call that logs with the GIL held: table creation, `intersects`). P waits for
   `s_mutex`. Deadlock.
2. Even without a deadlock, twelve workers contending for the GIL on every message throttle decoding (against U1's
   "super efficient").

**Design (recommended, b6):**
- **C ABI: direct delivery.** Wrap `fn`/`user_data` in one loguru callback. The level threshold is
  `dpdf_set_log_level`'s. While a callback is installed, stderr output is off. The message is
  `loguru::Message::message` (no preamble), valid during the call only.
- **Contract** (already in `spec.md:360-361`): calls are serialised; the callback must not call any `dpdf_` function
  and must not block on a lock that a thread inside `dpdf_` may hold; after `dpdf_set_log_callback(NULL)` returns, no
  call is in flight.
- **Every binding's trampoline takes no lock of its own.**
  - C++ SDK and Rust: the closure pointer *is* `user_data`. Replacing a callback registers the new one first, then
    frees the old box after the call returns. A binding-side mutex around the closure would recreate deadlock 1 with
    `s_mutex` (set → lock M → `s_mutex`; worker → `s_mutex` → M).
  - Rust also wraps the call in `catch_unwind` (a panic must not cross `extern "C"`).
- **Python: deferred delivery (A3).**
  - The trampoline pushes `(level, message)` into a bounded deque behind a **leaf** `std::mutex`. Nothing else is taken
    under it, and the trampoline never touches the GIL.
  - The binding drains the deque on the calling thread, with the GIL held, when a native call that released the GIL
    returns (`load`, `run`, `next`, `render`, `close`, destruction), and in `set_log_callback` itself.
  - On overflow it drops the newest records and delivers one "N records dropped" record.
  - An exception from the callable goes to `PyErr_WriteUnraisable`. A thread-local guard stops a callback that calls
    docling-pdf from recursing into the drain.
  - Lock order everywhere: `queue_mutex` → `s_mutex` → leaf. The GIL is never taken under any of them, so no cycle
    exists.

**Consequence for "the load under `queue_mutex`"** (3b scoping §5.4 put it into 4a because of the callback):
- With the design above, logging under `queue_mutex` cannot deadlock.
- The C ABI refuses loads during a running run, so no run call contends with a load either. One exception: `cancel`
  from another thread during a load between runs, which is a no-op wait.
- **Recommendation: do not move the QPDF parse out of `queue_mutex` in 4a** (b7). The remaining stall is on the legacy
  path: pybind11's `cancel_document` holds the GIL while it waits for `queue_mutex`, and `load_document(file)` holds the
  GIL for the whole parse (`app/pybind_parse.cpp:979-986`, `:1105-1107`). That is pre-existing and non-critical, a
  backlog candidate.

### 3.2 Default log level (L53)

- Today a C or `_native` user who never calls `dpdf_set_log_level` gets loguru's `Verbosity_0` (INFO,
  `loguru.cpp:177`): load chatter, plus a WARNING on every parser creation (B9, `docling_threaded_base.h:247`).
- The legacy Python default is `"fatal"` (`pdf_parser.py:990`).
- **Recommendation A2: ERROR.** It is quiet, shows real failures, keeps B9 invisible without touching it, and matches
  the engine's fallback for an unknown label (`:57-60`).
- Mechanism: one static initializer in `src/capi/docling_pdf.cpp`. It changes only `libdocling_pdf`'s own copy of
  loguru: bundled loguru is static per binary, and `libdocling_pdf` exports only `dpdf_*`. So it is not a process-state
  change under rule 5, **except in the system-loguru build** (`cmake/extlib_loguru.cmake:5-8`).
  - There, `find_package(loguru CONFIG)` most likely links EPEL's shared `libloguru`, and `pdf_parsers` and
    `libdocling_pdf` share one level and one callback list.
  - This also falsifies 3c scoping §1.6 ("`pdf_parsers`' log level does not reach `_native`") for that build.
  - **To verify once** in the CentOS container (`ldd`, b14). If it is shared, record it in the spec ("in a system-loguru
    build the level and the callback are shared with every loguru user in the process"). Do not engineer around it.

### 3.3 L31: `std::thread` start failure

- **Bug, verified.** `start_workers()` (`:759-784`) runs inside `has_tasks()` under `queue_mutex` (`:812-826`), after
  `started = true` and `build_task_queue()`. If `workers.emplace_back` throws (`std::system_error`, `std::bad_alloc`):
  - the exception leaves `has_tasks` with `started == true`, a partial worker set and `tasks_remaining > 0`;
  - with **zero** workers started, the next `get_task` sees `active_workers == 0` (`:921`) and returns the end
    sentinel, **silently dropping every page**;
  - in the C ABI, `run_created` is already `true` (`src/capi/docling_pdf.cpp:410`), so the parser can never run again.
    That part is introduced by 3b, latent.
- **Fix (4a.1).**
  - `start_run` builds the queue under the lock, then starts the threads.
  - On a start failure it records the fatal message, clears the queue and `tasks_remaining`, notifies, **unlocks**,
    joins the workers already started (they find an empty queue), resets the run state and rethrows.
  - `dpdf_run_create` maps that to `FATAL` ("could not start worker thread: …") and creates no run. The parser stays
    usable.
  - The legacy `iterate_results` raises `RuntimeError` (L30 contract).
- **Test:** a no-op hook `on_worker_starting(int index)` (the L29/L31 seam style). A test subclass throws at index 0
  and at index 1, in `tests/cpp/test_worker_containment.cpp`. It checks no page is lost silently, a second run works,
  and it is TSan-clean. **Bite:** without the fix, the index-0 case returns `DONE` with no pages.

### 3.4 Cancel and destroy with empty and full queues (the exit)

| Case | Empty queue (consumer waiting in `next()`, nothing buffered) | Full queue (`max_pending_results` buffered, producers blocked in `publish_result`, `:848-860`) |
|---|---|---|
| `cancel()` from another thread | the consumer wakes; `CANCELLED` | producers wake (`cancelled_keys` in the predicate, `:852`); buffered results destroyed **outside** the lock (L32 pattern, `cancel_document` `:555-596`); `CANCELLED` |
| `cancel_document(a)` of two documents | the run continues with `b` to `DONE` | `a`'s buffered results are evicted, `b`'s stay; `DONE` |
| destroy (release run, then parser), no consumer inside | workers joined | producers woken, joined (`shutdown_workers`, `:265-284`) |
| destroy the parser first, run alive | nothing until the run's last release | the same |
| thread-start failure (§3.3) | run not created, parser reusable | — |

- **Engine level (4a.1, deterministic):** `tests/cpp/test_threaded_cancellation.cpp` gains the rows above, using the
  existing `on_publish_waiting` hook for "full" and a new no-op `on_consumer_waiting` (called under the lock just before
  `next()` waits) for "empty".
- **C ABI level (4a.2, stress):** `tests/cpp/test_run_lifecycle.cpp` through the SDK: the same cases on the
  conformance fixtures, plus a loop with cancel from a second thread at random points. The load is sized per L40 to a
  concurrency claim: about 200 iterations under TSan, not 1000.
- **TSan route:** macOS Apple clang first, as in 3b.2 §4.4 (a scratch script outside CMake, `-fsanitize=thread -g -O1`
  for `libdocling_pdf` and the test, bundled static libraries uninstrumented). It worked there. Fallback: the
  `ubuntu:noble` arm64 container (GCC 13 TSan; aarch64 needs the kernel's 48-bit VA, the usual arm64 default).
- **Bites:**
  - (a) the `notify_all` removed from cancel: the empty-queue case hangs (ctest timeout);
  - (b) the new `dpdf_parser` bookkeeping mutex removed: TSan reports the run release racing the parser's `load`
    (§3.6).
- Python is not run under TSan: CPython is uninstrumented. Its cancel/close behaviour gets functional tests with
  timeouts (§5).

### 3.5 Python: cancel and close while `next()` runs

3c's `guarded<T>` makes `close()` wait for a running `next()` (`native.cpp:97-123`). With cancel, that wait must not
become unbounded:
- `Run.cancel()` and `cancel_document()` do **not** take the call mutex. The adapter keeps the SDK object in a
  `std::shared_ptr`, copies it under a short lock and calls the thread-safe C function.
- `Run.close()` and destruction call `cancel()` first, so a concurrent `next()` returns promptly. Then they take the
  call mutex and release.

### 3.6 Smaller C ABI items found on the way

- **`dpdf_parser` bookkeeping becomes shared.** A run's release (now any thread, and it ends the run) and
  `dpdf_parser_load` / `run_create` on the owning thread touch the same fields. They get one small mutex. That is
  introduced by 4a's contract, so it is designed in, not a bug.
- **Per-category C++ exceptions must not slice.**
  - `detail::take_error` returns `Error` by value and is thrown as such (`docling_pdf.hpp:68-77`, `:82`, `:569`).
  - `PageResult` stores `std::optional<Error>` and rethrows `*error_` (`:529-539`).
  - Both slice a subclass to `Error`. Fix: a `[[noreturn]] throw_error(status, err)` with a switch, and `PageResult`
    keeps the category and rethrows through it. A conformance row checks it: `catch (const DamagedError&)` on `not_a_pdf.bin`.
- **1-based page-error messages:** `"Error decoding page " + std::to_string(page_number)` (0-based) at
  `docling_threaded_parser.h:102` and `docling_threaded_renderer.h:190`. Make it `page_number + 1` in both. No test
  matches the text (`git grep`), and the legacy Python `error_message` becomes consistent with its own 1-based
  `page_number`. The category stays `UNKNOWN` (3b b13: the engine loses the exception type).
- **`dpdf_page_count(Source)`** reuses `pdf_editor_tools::get_number_of_pages(shared_ptr<string>, …)`
  (`src/edit/editor.h:65-100`). That function returns −1 and logs on failure, so the C ABI needs a typed variant: the
  same QPDF calls, with `QPDFExc::getErrorCode()` mapped through `load_error::category_of`
  (`src/parse/qpdf/load_error.h:22-32`). About 30 lines. No locale guard: it is the parse path L35/B4 evaluated
  (3b scoping §5.3).

---

## 4. Rust

### 4.1 Crate layout

```text
rust/                         Cargo workspace (members below), Cargo.lock committed, edition 2021
  docling-pdf-sys/            links = "docling_pdf"; src/bindings.rs (committed bindgen output); build.rs
  docling-pdf/                the safe crate; tests/conformance.rs reads ../../tests/conformance/
```

- `rust/target/` is already ignored (`.gitignore:222`, `target/`). `MANIFEST.in` does not include `rust/`, so the
  Python sdist is unchanged.
- **Zero third-party dependencies** in both crates. `std::ffi` covers `c_char`/`CStr`, so builds are offline and
  packager-friendly (RHEL AI, L11).

### 4.2 Bindings: bindgen, committed (A6)

- Plan §2 names bindgen.
- **Build-time bindgen** makes every consumer install libclang (painful on Windows), for a header that changes only
  with the ABI.
- **Recommended:** run the bindgen CLI by hand on `include/docling_pdf.h` and commit `src/bindings.rs`.
  - Flags: `--allowlist-function 'dpdf_.*' --allowlist-type 'dpdf_.*' --allowlist-var 'DPDF_.*'`, plus a
    `--rust-target` at the MSRV. Its generated layout tests check the two descriptor structs.
  - A drift check regenerates and diffs wherever bindgen exists: the container, and CI if cheap (§4.6).
  - Pin the bindgen version, since output differs between versions.
- Hand-written bindings (~45 functions) would deviate from plan §2. Mismatches would be silent UB, caught only by
  conformance.

### 4.3 Finding and linking `libdocling_pdf`

- `docling-pdf-sys/build.rs` reads **`DOCLING_PDF_LIB_DIR`** and emits `cargo:rustc-link-search=native=<dir>` and
  `cargo:rustc-link-lib=dylib=docling_pdf`. A missing or unset dir is a build error naming the variable. No guessing.
- Through `links`, it also exports `cargo:lib_dir=<dir>`. The safe crate's `build.rs` reads `DEP_DOCLING_PDF_LIB_DIR`
  and adds `-Wl,-rpath,<dir>` for its own tests on macOS and Linux.
  - `rustc-link-arg` does not propagate from a dependency.
  - `DYLD_LIBRARY_PATH` is stripped whenever a SIP-protected shell sits between the caller and the test (for example
    `sh -c`).
  - The macOS library's install name is `@rpath/libdocling_pdf.dylib` (3c.2 report §3).
- **In-tree sources of the library:**
  - `build-native/` (the `checks.yml` no-Python build, `:94-101`). The assets then come from
    `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`.
  - Or `docling_pdf/` after `uv sync`: `libdocling_pdf.dylib` sits beside `pdf_resources/`, so the lookup needs no
    variable.
- **Installed builds** (`find_package(DoclingPdf)`, pkg-config) and **vendored source** are 5c (plan §13.2, §14 5c).
  Windows (import `.lib`, DLL on `PATH`) is unverified in 4a (A7).

### 4.4 The safe crate (plan §9.4, L54)

- **Handles:** `Clone` = retain, `Drop` = release. No `close()`: ownership makes `CLOSED` unrepresentable, so the
  `closed` conformance row does not apply to Rust.
- **Errors:** `Error { kind: ErrorKind, message, page_number: Option<i32>, password_supplied: Option<bool> }`,
  implementing `std::error::Error`. Rule 3's "one type per category" is a `kind` enum in Rust (the language idiom).
- **Columns:** `Column<T>` retains its table (L54 rule).
  - `get(i)`, `len()`, `iter()` (stride-aware).
  - `as_slice(&self) -> Option<&[T]>` only for contiguous descriptors.
  - `TextColumn::get(&self, i) -> Result<&str, Error>` (UTF-8 checked), borrowed from the column.
  - `rustdoc` `compile_fail` doctests prove that `page.cells(Word)?.r_x0()?.as_slice()` on a temporary does not compile.
    No dependency needed.
- **Iteration:** `Item = Result<PageResult, Error>`, where `Err` is `FATAL` and ends the iteration, and `PageResult`
  carries `document()`, `page_number()`, `page() -> Result<&Page, &Error>`.
  - **Deviation from §9.4's sketch** (`Iterator<Item = Result<Page, Error>>`, `:266`): a page error must name its
    document in a multi-document run, and C++/Python already return `PageResult` (rule: uniform API).
- **Thread markers:**
  - `Source`, tables, columns, `Image`: `Send + Sync` (read-only, spec §1.4).
  - `Page`: `Send`, not `Sync` (§9.4).
  - `Parser`: `Send`.
  - `Run`: `Send + Sync`, with `cancel(&self)`/`cancel_document(&self)` and iteration through `impl Iterator for &Run`.
    A scoped thread can then cancel while the consumer iterates, with no extra canceller type. This needs the C run
    state to be thread-safe (§3.6).
- **Logging:** `set_log_callback(Option<Box<dyn Fn(LogLevel, &str) + Send + Sync>>)` (§3.1: no Rust lock in the
  trampoline).

### 4.5 Rust conformance

- `rust/docling-pdf/tests/conformance.rs` parses `tests/conformance/*.tsv` and runs every verb, as `tests/c/c_consumer.c`
  does: one `#[test]` that reports each failing row.
- It also has `view_after_release`: a column read after the page, run, parser and source are dropped.
- The `log_level 9` row: a Rust `LogLevel` enum cannot hold 9, so it is a compile-time impossibility, as in Python
  (spec §1.3, 3c.2 D1). Record it.

### 4.6 Where it runs, and CI

| Route | What | Notes |
|---|---|---|
| macOS arm64 (primary) | `cargo test` against the in-tree `libdocling_pdf` | toolchain per A6 |
| `ubuntu:noble` arm64 container (local image present) | no-Python CMake build, ctest (C/C++ rows on Linux), the Linux export check of the new symbols (the `.map` is a wildcard, `src/capi/docling_pdf.map`), `cargo test` with Ubuntu's `rustc` 1.75 (the MSRV check), bindgen generation and drift | apt inside an ephemeral container (A6) |
| Windows VM | not in 4a (A7) | first MSVC build of the 4a ABI and Rust on Windows later |
| CI (`checks.yml`, never run, Q16) | in the 3.12 leg, after "Test the native core and the C ABI without Python" (`:91-101`): add `run_lifecycle` to the target list; a new step `cargo test --manifest-path rust/Cargo.toml --locked` with `DOCLING_PDF_LIB_DIR=$PWD/build-native` and `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, and `rustup toolchain install 1.75 --profile minimal && cargo +1.75 test …` (GitHub's ubuntu-24.04 image ships rustup) | the drift check in CI only if the pinned bindgen installs in seconds; otherwise local only |

### 4.7 Toolchain (A6) and MSRV

- **What is here:** a Rust 1.88.0 toolchain (`~/.rustup/toolchains/stable-aarch64-apple-darwin`, minimal profile, July
  2025) without the `~/.cargo/bin` proxies. libclang ships with the Command Line Tools
  (`/Library/Developer/CommandLineTools/usr/lib/libclang.dylib`).
- **Option (i), recommended. No install on the Mac.**
  - Put that toolchain's `bin/` on `PATH` for the 4a.4 agent.
  - Generate the bindings and check the MSRV in the `ubuntu:noble` container with
    `apt-get install rustc cargo bindgen libclang-dev`. Noble's `rustc` is 1.75 and its `bindgen` CLI pins the
    generator version; both to be confirmed inside the container.
- **Option (ii):** `brew install rustup`, then `rustup toolchain install stable 1.75 --profile minimal` (network, about
  1–1.5 GB, and `cargo install bindgen-cli` compiles for a few minutes).
- **Option (iii):** the official `sh.rustup.rs` script with `--no-modify-path`.
- **MSRV: 1.75** (`rust-version = "1.75"`).
  - It is the oldest toolchain packaged on the routes in scope: Ubuntu 24.04's default. RHEL 10's toolset is newer (not
    checked here).
  - The crates need nothing newer: `std::ffi::c_char` since 1.64, `OnceLock` since 1.70, edition 2021.
  - Bindgen output is generated for `--rust-target 1.75`, or the highest the pinned bindgen supports at or below it.

---

## 5. Verification routes (plan §13.5, L40)

**Conformance additions** (one TSV, every language). New committed fixtures from `make_fixtures.py`:
- `pages.pdf`: five pages, one word each, `P1`…`P5`;
- `damaged_page.pdf`: page 2's content stream missing, the `test_unit_damaged_pages.py` construction;
- `encrypted.pdf`: password `secret`, written once with the dev-only pypdf.

| Verb | Checks |
|---|---|
| `select` `all` / `range a b` / `pages a,b,c` | delivered page numbers (threads = 1), clipping, sort and de-duplicate |
| `select_error` | page 0, page > n, `last < first` → `invalid_argument` |
| `run_total` with a selection | the selection size |
| `request_renderable` | two requests on one doc: the renderable page renders, the other gives `missing_content` |
| `second_run` | a retry run after `DONE` delivers again; a run while one is running → `invalid_argument` |
| `cancel_document` | two docs, cancel one before the first `next()` → only the other's pages, then `DONE` |
| `cancel_run` | → `cancelled`, repeated `next()` → `cancelled` |
| `unload` / `unload_active` / `view_after_unload` | ok after `DONE`; `invalid_argument` with pages outstanding; a page read after its document is unloaded |
| `page_error` | `damaged_page.pdf` → `page_error`, page 2, `unknown`, message contains "page 2" |
| `page_count_source` | count; `not_a_pdf.bin` → `damaged`; `encrypted.pdf` → `password` (and the right password → count) |
| `log_callback` | loading `not_a_pdf.bin` delivers ≥ 1 `error` record; after unsetting, none |
| error types (C++, Python, Rust) | `not_a_pdf.bin` raises `DamagedError`/`kind() == Damaged`; `password_supplied` false/true |

**Per sub-step:**

| Sub-step | Checkpoint commits | End of sub-step, once |
|---|---|---|
| 4a.1 | build + the touched C++ tests | ctest both builds (baseline 19/19, 11/11); `uv run pytest tests/test_unit_*.py` (the engine iteration underlies every parser test); `test_regression_threaded_parse.py` and `test_regression_threaded_render.py` (the parity gate for the iteration rewrite; corpus present, 466 regression files); macOS TSan of `threaded_cancellation` + `worker_containment` with bite (a) and the L31 bite |
| 4a.2 | build + `c_consumer`, `sdk_conformance` | ctest both builds; `run_lifecycle` under macOS TSan + bite (b); macOS ASan/UBSan of `c_consumer`, `sdk_conformance` and `run_lifecycle` once (request handles, run end, page after unload; it worked on macOS in the 3b fix-up); replay of the `checks.yml` no-Python step |
| 4a.3 | `uv sync --reinstall-package docling-pdf` + `test_unit_native_conformance.py` | the new rows; a subprocess deadlock test with a timeout (callback set; workers logging on damaged pages; the main thread toggling `set_log_callback` and calling GIL-held native methods) plus its bite (a direct GIL-taking trampoline hangs); cancel and close from a second thread while `next()` waits; stub regenerated and drift-clean; affected pytest (`test_unit_native_conformance.py`, `test_unit_threaded_*`, `test_unit_resource_lookup.py`) |
| 4a.4 | `cargo test` on macOS | container session (§4.6); the RHEL system-library replay of the `checks.yml` steps once (b14: the shared-loguru question and the C ABI in that build, ~40 min); then on macOS the **whole** `uv run pytest tests` (baseline 1350/2/15 of 1367, plus the new tests), ctest both builds, `cargo test`, `uv run pre-commit run --all-files` |

**Does 4a need the Windows VM? Recommendation: no (A7).**
- The exit names no platform.
- The new code is portable C++ (threads, condition variables, loguru) plus an export list that is a wildcard on every
  linker (3c.1 proved `dllexport` + `check_exports` on MSVC).
- The cost is a 1–1.5 h session and MSVC first-compile surprises found later. 3c.1 found two (`check_exports`, the L54
  evaluation order).
- The next VM session (4c, render, where MSVC and Blend2D matter more) builds the 4a ABI first. The 4a reports record
  "MSVC: not verified".

---

## 6. Proposed split

Serial, on `main`, one implementation agent and commit series per sub-step, reviewed together (as L17, L23, L37, L44,
L52, L56).

| Sub-step | Goal | Scope | Exit | Cost | Route |
|---|---|---|---|---|---|
| **4a.1 engine run contract + legacy port** | the engine API the C ABI needs; the 4a deletions | `start_run`/`next`/`cancel_run`/`end_run`, requests with a per-request `decode_config`, tasks `{request, page}` (§2.1); L31 fix + `on_worker_starting`; `on_consumer_waiting`; 1-based page-error messages; delete `has_tasks`/`get_task`, the sentinel, `do_thread_safe`; port the pybind11 bindings, `iterate_results`, the Python and C++ callers, `run_scaling.cpp`, the frozen script's drain, `README.md:165`; the C ABI moved to the new engine calls with 3b behaviour | every existing test green; threaded regressions unchanged; TSan clean with bites | ≈700–900 lines changed (much of it mechanical), 3–4 h | macOS |
| **4a.2 C ABI + C++ SDK** | the full `PageRequest`/`Run` contract in C and C++; the exit's TSan proof | §1.2 C and C++ rows; parser mutex; per-category SDK errors without slicing; default level ERROR; log callback; `dpdf_page_count`; fixtures + TSV rows; C and C++ runners; `test_run_lifecycle.cpp`; spec C/C++ columns, §1.4, §1.7, §11 (move `document_info` to 4d); `checks.yml` target list | conformance in C and C++; cancel/destroy with empty and full queues under TSan; ASan clean | ≈1,100–1,400 lines, 4–5 h; the host may cut it after "C rows pass" | macOS |
| **4a.3 Python** | the uniform Python surface | `_native` requests, `run(requests)`, `unload`, `cancel*` without the call mutex, `close()` = cancel + release, `page_count(source)`, exception classes with `password_supplied`, `set_log_callback` with deferred delivery; lazy re-export from `docling_pdf/__init__.py` (the existing `_LAZY_EXPORTS` pattern, `:12-27`); conformance runner for the new verbs; the tests of §5; stub; spec Python column | Python conformance; no deadlock in the callback test, bite caught | ≈700–900 lines, 3 h | macOS |
| **4a.4 Rust + final** | U9's start; the step's final checks | `rust/` crates (§4), Rust conformance, `checks.yml` Rust step; container session; RHEL replay; full suite + pre-commit | conformance in Rust on macOS and Linux arm64 (1.75 and 1.88); final checks equal the baseline plus new tests | ≈900–1,200 lines (bindings generated), 3–4 h plus ≈1.5 h of container runs | macOS, containers |

Then the Codex review of 4a.1–4a.4, its validation and fix-ups per L40.

**Alternatives:**
- Merge 4a.1 into 4a.2 (one agent). That saves a handover, but the engine rewrite and the new ABI then share one
  context, which is the size 3b.1 was cut at.
- Merge 4a.3 and 4a.4 if 4a.3's context stays small.

---

## 7. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | Does 4a **freeze** the ABI (`DPDF_ABI_VERSION 1`), as "UNFROZEN until step 4a" (`spec.md:3`) and 3c scoping ("unfrozen until 4a") imply? | (i) stay unfrozen (ABI 0) until 5c, the release; (ii) freeze in 4a | **(i)**. 4b–4f still reshape existing calls (`dpdf_page_render(scale)` gives way to `RenderConfig` in 4c; the cell fields grow in 4b). A freeze now forces pre-v1 deprecations for no consumer (D-K1). The spec line becomes "until 5c". |
| A2 | The library's default log level for a C, C++, Rust or `_native` user who never sets one (L53) | (i) ERROR; (ii) WARNING (shows B9's per-parser warning, which would then need a fix); (iii) loguru's INFO (today); (iv) FATAL (the legacy Python default) | **(i) ERROR** (§3.2) |
| A3 | How Python receives log records | (i) `set_log_callback(fn)`, the C name, delivered on the calling thread when a docling-pdf call returns (bounded; drops counted); (ii) no Python callback in 4a (`set_log_level` only); (iii) no callback, automatic forwarding to `logging.getLogger("docling_pdf")` | **(i)**: uniform name and capability (U1), with no GIL on worker threads, so no deadlock and no throttled workers (§3.1). The timing difference is documented. |
| A4 | How a run cancelled with `cancel()` ends | (i) quietly: state `CANCELLED` with status `OK`; C++ `next()` returns `nullopt`; Python and Rust iteration stop; `DPDF_ERR_CANCELLED` stays reserved; (ii) as an error: status `CANCELLED`; C++/Python raise `CancelledError`; Rust yields `Err` | **(i)**. Cancel is usually the consumer's own decision, or a watchdog's that the consumer expects. A loop that ends is what Docling's "cancel, then unload" wants. |
| A5 | `release_native_memory_every_n_pages` and `native_memory.h` (§12.3 lists them for 4a) | (i) keep them on the legacy path until 5b; the new API never exposes them (plan §6 "not public" holds already); (ii) delete in 4a | **(i)**. Docling sets the option (plan §11). Pydantic would silently ignore the stale field, so Docling on glibc loses `malloc_trim` with no error, and the frozen 3a.1 benchmark spec (`python-binding-gate.md:28`) loses its setting. They go with `DecodeConfig` in 5b. |
| A6 | Rust toolchain, bindings route, MSRV | toolchain (i) reuse `~/.rustup`'s 1.88.0 via `PATH` + apt `rustc`/`bindgen` in the noble container (network apt inside an ephemeral container), (ii) `brew install rustup` + toolchains, (iii) the rustup script; bindings: committed bindgen output (a) / build-time bindgen (b) / hand-written (c); MSRV 1.75 / newer | **(i), (a), 1.75** (§4.2, §4.7) |
| A7 | The Windows UTM VM in 4a | (i) no; the next VM session (4c) builds the 4a ABI first; (ii) one session at the end of 4a.2 (MSVC C ABI + ctest on both architectures, ≈1–1.5 h) | **(i)** (§5) |

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§6) | sized by context; 4a.1 is the deletion and parity half |
| b2 | Requests cross as an opaque, caller-owned builder handle with setters; `renderable` moves from the parser to the request; `n ≥ 1` requests | rule 4 forbids input structs; setters extend in 4b/4c without breaking; one way to do it |
| b3 | One non-terminal run per parser; terminal runs need not be released; load refused during a run; unload refused while pages are outstanding | today's engine rules, made explicit; retries need sequential runs (§1.2) |
| b4 | `cancel`/`cancel_document` callable from any thread; last run release = cancel + join; Python `close()` cancels first | the exit's semantics; prevents an unbounded `close()` wait (§3.5) |
| b5 | Tasks `{uint32 request, int32 page}`, no cursor scheduler | removes the per-task string (plan §6's intent) without a rewrite |
| b6 | Log callback: direct in C; no lock in any binding trampoline; Python deferred through a leaf-locked bounded queue | the only design with no lock cycle (§3.1) |
| b7 | The QPDF load stays under `queue_mutex` | no deadlock with b6; no C ABI contention; the legacy stall goes to the backlog |
| b8 | L31 fixed in `start_run` with rollback, an `on_worker_starting` seam and a bite | §3.3 |
| b9 | Per-category exception classes in C++ and Python (names above, `IoError`); Rust `ErrorKind`; edit categories in 4e; `dpdf_source_has_password` for `password_supplied` | rule 3; one place decides `password_supplied` |
| b10 | Page-error messages 1-based at the engine (both pipelines); category stays `UNKNOWN` | §10 row; no test depends on the text |
| b11 | No new-API caller migration in Python beyond the `has_tasks`/`get_task` sites; `DoclingThreadedPdfParser` and its tests stay until 5b (record the §14 "by 4d" disagreement in the ledger) | §2.2 |
| b12 | The frozen replay script's drain becomes `iterate_results()`; the frozen spec text stays, the report records it | a no-op drain; 5c rewrites the Python driver anyway (L46) |
| b13 | The parser/renderer split moves to 4c (engine) and 5b (Python class) | its replacement is the eager `RenderConfig` (§2.3) |
| b14 | One RHEL system-library replay in 4a.4, including `ldd` for a shared `libloguru` | the only build where the log level and callbacks may be process-wide (§3.2) |
| b15 | Rust: committed bindgen output, `DOCLING_PDF_LIB_DIR` + `links` rpath, zero dependencies, `PageResult` iteration, `Run: Send + Sync` | §4; plan §9.4's iterator sketch adjusted for uniformity |
| b16 | spec.md §11 corrected (`document_info` → 4d); README: only the `has_tasks` sentence changes, no new-API section until a page capability exists (4b) | the spec contradicts plan §14 4d; a README example that cannot read pages would mislead |
| b17 | TSan: macOS scratch build first, the noble container as fallback; ASan once on macOS; no Python under TSan | proven routes (3b.2 §4.4, 3b fix-up); proportional (L40) |

### Bugs and gaps noticed (classification, L42)

| Item | Class | Action |
|---|---|---|
| `std::thread` start failure leaves the batch half-started; with no worker started every page is silently dropped (`docling_threaded_base.h:759-784`, `:921`) | pre-existing (L31) | **fix in 4a.1** (L42 (b): the `Run`/fatal contract) |
| `dpdf_run_create` sets `run_created` before starting the workers, so a start failure bricks the parser (`src/capi/docling_pdf.cpp:410-413`) | introduced by 3b, latent | fixed with L31 in 4a.1 |
| Page-error messages name the 0-based page (`docling_threaded_parser.h:102`, `docling_threaded_renderer.h:190`) | pre-existing | fix in 4a.1 (§10 row assigned to 4a) |
| `do_thread_safe` has no reader; the setting is a no-op everywhere (`config.h:92`) | pre-existing dead code | delete in 4a.1 (§12.3) |
| `docs/api/spec.md:356` puts `document_info` in 4a; plan §14 puts `DocumentInfo` in 4d | introduced by 3b (doc) | fix in 4a.2 |
| Plan §14's migration rule says the old iteration machinery goes "by 4d", but the regression truth needs `get_page()` until 5a | plan inconsistency | ledger note (b11) |
| In a system-loguru build (`extlib_loguru.cmake:5-8`), `pdf_parsers` and `libdocling_pdf` likely share loguru's level and callbacks; 3c scoping §1.6 says they do not | pre-existing (3c), unverified | verify in 4a.4 (b14); document, do not engineer |
| pybind11 `load_document(file)` holds the GIL for the whole parse; `cancel_document` waits for `queue_mutex` with the GIL held (`app/pybind_parse.cpp:979-986`, `:1105-1107`) | pre-existing | **backlog candidate** (legacy path, gone in 5b) |
| The SDK's `take_error`/`PageResult` copy `Error` by value, which slices once subclasses exist (`docling_pdf.hpp:68-82`, `:529-539`) | latent in 3b, becomes real with b9 | designed in 4a.2 (§3.6) |
| The host's "no `cargo`/`rustc` on this Mac": true for `PATH`, but a 1.88.0 toolchain exists in `~/.rustup` | host note | A6 |

### Top risks

1. **The engine iteration rewrite sits under every legacy Python path, Docling's included.** Cancel/unload/fatal
   ordering is encoded only in the hook-driven C++ tests and the Python lifecycle tests. A subtle change (for example
   when the fatal state clears, or what `iterate_results` returns after a cancel) would pass the conformance and break
   Docling. Mitigation: keep every hook test, run the threaded regressions and `tests/test_unit_*.py` at the end of
   4a.1, and TSan with bites.
2. **Log-callback lock order.** Any trampoline that takes the GIL or its own mutex while loguru holds `s_mutex`
   deadlocks against a thread that sets the callback or logs with that lock held. In the system-loguru build the
   callback list may even be shared with `pdf_parsers`. Mitigation: b6, the subprocess deadlock test with its bite, and
   the RHEL replay.
3. **Rust linking and CI that have never run.** The `@rpath` dylib, the bindgen version pin versus MSRV 1.75 (whether
   noble's bindgen supports that target is unconfirmed), Windows Rust unverified, and the `checks.yml` Rust and MSRV
   steps only replayed locally (Q16). A surprise sends a fix back into 4a.4's build scripts.
4. Smaller: 4a.2's size (it may need the cut after "C rows pass"); MSVC compile issues surfacing only at the next VM
   session (A7).
