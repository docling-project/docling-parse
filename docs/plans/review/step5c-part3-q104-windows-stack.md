# Q104: deep form chains overflow the stack on Windows (5c part 3, gate finding W5c3-1)

Read-only investigation for the owner question Q104. Nothing in the repo was changed; the two code changes measured
below were made in a copy of the sources inside `windows-vm` only and are gone with it. Scratch: `/tmp/step5c3/q104/`
(the fixture generator `scripts/gen.py`, the stack probe `scripts/stk.c` and `scripts/bs.sh`, the corpus scanner
`depth/depth.cpp`, the Windows scripts `win/run*.ps1`, the two experimental patches `patch/`).

Machines: macOS arm64, Apple clang, the gate's build `/tmp/step5c3/build-11` (Release, `-O3`); `windows-vm`
(Windows ARM64, MSVC 19.44, the gate's configure, Release `/O2`), the sources `git archive ec749bf` the gate used
(no source change between `ec749bf` and the tip). The VM's work folder and every scratch file there are removed
(checked; 8.94 GB free on C: before and after).

## Summary

- **The cause is not the depth cap but MSVC's frame for one function.** One level of form nesting costs **5.2 KB of
  stack on macOS and 30.9 KB on Windows**. 25.7 KB of the 30.9 KB is the frame of `execute_operator`: its 72
  `LOG_S(INFO) << "executing " << ...` lines each build a temporary logger holding a `std::ostringstream`, and MSVC
  gives every one of them its own stack slot (clang reuses one). On top of that, a page error thrown at depth (the
  `over_limit` at level 33, a cycle) costs Windows about **15 KB more per level** on the way out, because the
  exception is caught and thrown again at every level, and on Windows a throw from inside a `catch` block runs on
  top of the frames it leaves.
- **Measured on Windows, a 1 MB thread:** 32 levels need 1,044 KB (4.5 KB short of the limit, so any caller frames
  break it: the gate's runners); 33 levels (the `over_limit` page) crash in the parser and the editor.
- **Two small changes, measured together on Windows:** 32 levels need **223 KB**, the 33-level `over_limit` page
  **226 KB**; all six fixture pages give their expected result (`ok` / `over_limit`) in the parser and the editor.
  No output changes.
- **7.28.0** has no form guard at all (`src/parse/pdf_decoders/stream.h:2007` at `v7.28.0`) and the same 72 log
  lines and the same rethrow; on macOS it parses the three fixtures (both pages each), crashes on chains of about
  3,150 levels and on `form_self.pdf` / `form_cycle.pdf` page 2. On Windows it would overflow at about the same depth
  as the tip does today (estimate; not run there).
- **Real documents nest shallowly:** the deepest form nesting in 1,659 documents (regression, all of bo767, the test
  folders, one more local set) is **4 levels**.
- **Recommendation:** smaller frames (option (b): the log line out of line, and no rethrow through QPDF), keeping the
  cap at 32. Reasons below.

## 1. What 7.28.0 did

Code at tag `v7.28.0`:
- `src/parse/pdf_decoders/stream.h:2007` `do_form`: no cycle check and no depth count; a form drawn inside a form
  recurses until the stack ends. The only nesting guards are the tiling cell (`max_tiling_depth = 4`,
  `stream.h:187`) and the Type 3 glyph's.
- `src/parse/pdf_decoders/stream.h:2747` `execute_operator`: the same 72 `LOG_S(INFO) << "executing " <<
  to_string(name);` lines as the tip.
- `src/parse/qpdf/stream_decoder.h:419-420`: the same `catch(...) { consumer_failure = ...; throw; }` in
  `handleObject`.

Run on macOS (PyPI `docling-parse` 7.28.0, the gate's parity venv, `get_page` on the main thread, 8 MB stack):

| File, page | Levels | 7.28.0 | Tip (part 1's cap) |
|---|---|---|---|
| `form_deep.pdf` p. 1 / p. 2 | 32 / 33 | parsed: 4 chars ("Deep") / parsed: 4 chars | `ok` / `over_limit` |
| `form_appearance_deep.pdf` p. 1 / p. 2 | 32 / 33 | parsed: 1 shape / parsed: 1 shape | `ok` / `over_limit` |
| `form_smask_deep.pdf` p. 1 / p. 2 | 32 / 33 | parsed: 1 shape / parsed: 1 shape | `ok` / `over_limit` |
| `form_self.pdf`, `form_cycle.pdf` p. 2 | cycle | **crash** (signal 11) | `damaged` |
| generated chains (`gen.py`) of 100, 1,000, 2,000, 3,000, 3,100 | | parsed | `over_limit` |
| generated chains of 3,150, 3,200, 4,000, 5,000, 10,000 | | **crash** (signal 11) | `over_limit` |

So 7.28.0 on macOS fits about 3,100 levels in 8 MB (about 2.7 KB per level in that build). This is the change the
owner accepted in L205 (6) (Q67): "form chains deeper than 32, which 7.28.0 parsed on Linux, now fail the page".
7.28.0 on Windows was not run (no Python on `windows-vm`); its code path is the tip's, so it would cost about the
tip's 31 KB per level and crash at about 32 levels in a 1 MB thread (estimate).

## 2. Where the stack goes

One form level is this call chain (the same for the parser and the editor; the editor only starts it on another
thread):

`do_form` (`stream.h:2040`) → `decode_and_interprete` (`stream.h:425`) → `qpdf_stream_decoder::decode`
(`src/parse/qpdf/stream_decoder.h:99`) → QPDF `parseContentStream` → `parseContentStream_internal` →
`parseContentStream_data` → `qpdf_stream_decoder::handleObject` (`stream_decoder.h:327`) → the consumer lambda →
`consume_instruction` (`stream.h:558`) → `execute_operator` (`stream.h:2795`) → `do_form`.

An annotation appearance (`src/parse/pdf_decoders/page.h:1330`) and a soft-mask group (`stream.h:2503`) enter the
same chain at its root; tiling cells and Type 3 glyphs also run it (through `execute_operator`), without counting a
form level.

**Frame per function** (from the prologues: Apple clang from the gate's build, MSVC from the `windows-vm` build's
map file), bytes:

| Function | macOS clang | Windows MSVC | MSVC, both changes |
|---|---|---|---|
| `do_form` | 1,520 | 1,712 | 1,712 |
| `decode_and_interprete` | 304 | 256 | 256 |
| `qpdf_stream_decoder::decode` | 432 | 448 | 432 |
| `parseContentStream` / `_internal` / `_data` | 64 / 144 / 816 | 112 / 192 / 1,120 | 112 / 192 / 1,120 |
| `qpdf_stream_decoder::handleObject` | 672 | 720 | 736 |
| `consume_instruction` | 464 | 528 | 528 |
| **`execute_operator`** | **800** | **25,680** | **784** |
| **sum per level** | **5,216** | **30,768** | **5,872** |

**Measured per level** (the probe decodes one page on a thread of a set size after using up part of it; bisection
of the part to 64 bytes; editor path, generated chains of 2–32 levels):

| | Per level | 32 levels (page `ok`) | 33 levels (page `over_limit`) | Deepest chain that fits 1 MB |
|---|---|---|---|---|
| macOS (tip) | 5,216 B | 166 KB | 175 KB | about 200 levels (about 95 in a 512 KB parser worker) |
| Windows (tip) | 30,869 B | **1,044 KB** | crash (> 1 MB) | 32 levels with less than 4.5 KB of caller frames; an error at depth about 20 or deeper crashes (throw cost below) |
| Windows, log line out of line (b1) | 5,971 B | 223 KB | **718 KB** | 1 MB holds the 33-level `over_limit` page with 330 KB to spare |
| Windows, b1 and no rethrow (b2) | 5,971 B | 223 KB | **226 KB** | about 170 levels |

The macOS sum of frames equals the measured 5,216 B exactly; on Windows the measured value is 100 B over the sum
(the lambda). The entry routes differ only at the root: on macOS the 32-level appearance and soft-mask pages use 161
and 164 KB against `Do`'s 166 KB. The base below the first level is about 56 KB on Windows (31 KB after b1).

**The cost of the throw on Windows.** The `over_limit` page (33 levels) needs 718 KB with b1 against 223 KB for the
32-level `ok` page: about 15 KB per level on the way out. At every level the exception is caught and thrown again
twice (`handleObject`'s `catch(...) { ...; throw; }`, and `decode`'s `catch(std::exception&)` with
`std::rethrow_exception`); on Windows a catch block runs on top of the frames below it, so each new throw adds the
exception dispatch frames instead of reusing them. On macOS the frames are unwound before the catch block runs: the
33-level page costs 9 KB more than the 32-level one. With b2 the Windows cost is 3.5 KB.

**Windows runs (both paths, a 1 MB thread):**

| Build | `do_32` p. 2 (32) | `do_33` p. 2 (33) | `form_deep`, `form_appearance_deep`, `form_smask_deep` p. 1 (32) / p. 2 (33) |
|---|---|---|---|
| tip | parser and editor `ok` (just fits) | parser: stack overflow (0xC00000FD); editor: process ends (0xE06D7363) | not run separately (the gate: crash in the runners) |
| b1 | `ok` | parser `over_limit` (page error), editor `over_limit` | all `ok` / `over_limit` as expected, parser and editor |
| b1 + b2 | `ok` | the same | the same |

The gate's crash on page 1 (32 levels, row 41) fits these numbers: the runner's own frames take more than the 4.5 KB
left.

## 3. Which threads run it

- **The parser:** worker threads from `std::thread` (`src/engine/docling_threaded_base.h:220`, started at `:585`).
  `std::thread` has no stack-size setting, so the workers get the platform default: Windows the program file's
  reserve (1 MB for C, C++ and Rust programs built with MSVC defaults; CPython's `python.exe` is built with about
  2 MB, per its build files, not checked here), macOS 512 KB for any thread but the main one, Linux glibc 8 MB
  (the `ulimit -s` value). The library can set a size only by starting its workers another way
  (`pthread_attr_setstacksize` on macOS and Linux, `_beginthreadex` with a size on Windows); that works on every
  platform it builds for.
- **The editor:** `dpdf_editor_page` (`src/capi/docling_pdf.cpp:2822`) → `docling_editor::decode_finalized_page`
  (`src/engine/docling_editor.h:1059`) → `decode_page` decodes on **the caller's thread**: the Python, Rust or C++
  program's own thread, which the library cannot size. Every editor call that decodes page content goes through
  this one function (the C++ SDK's and Python's and Rust's editor page and text calls); the editor's other calls do
  not draw content. Rendering a decoded page replays the stored instructions and does not run the chain.
- The C++ SDK's other synchronous calls (document info, page count) decode no content.

## 4. How deep real documents nest

`depth/depth.cpp` (QPDF 12.4.2) walks every page's content, its annotations' normal appearances and the forms they
draw, counting form levels as the guard counts them (`Do` of a form, an appearance, a soft-mask group; tiling cells
and Type 3 glyphs pass through without a level). Checked on the fixtures: the three deep ones report 33, the chains
2 and 100 their length, `form_self` and `form_cycle` a cycle.

| Corpus | Documents | Levels 0 / 1 / 2 / 3 / 4 | Deeper than 4 | Unreadable | Time |
|---|---|---|---|---|---|
| regression (`tests/data/regression`) | 466 | 368 / 70 / 15 / 12 / 1 | 0 | 0 | 2 s |
| bo767, all 767 (the gate's sample is 39 of them) | 767 | 517 / 177 / 47 / 22 / 4 | 0 | 0 | 11 s |
| the other test folders (`tests/`, without regression) | 50 | 22 / 15 / 2 / 3 / 1 | 3 (the deep fixtures, 33) | 4 (encrypted fixtures) | 3 s |
| ExtractBench (a local public set, not a repo corpus) | 376 | 297 / 53 / 6 / 9 / 2 | 0 | 9 | 4 s |

The deepest real documents: `PLAW-117publ169.pdf` (regression) and four bo767 files, 4 levels each. No cycle in any
real document. Any cap of 4 or more changes no corpus document.

## 5. The options

| Option | What it is | Size | Windows result | Output against part 1 | Against 7.28.0 |
|---|---|---|---|---|---|
| (a) lower cap | `form_level::max_depth` 32 → N | 1 constant; the three fixtures regenerated at N and N+1 (`make_fixtures.py`), `tests/test_unit_form_recursion.py`, the spec (`docs/api/spec.md` lines 86, 124; no header, binding or README text names the number), L205 (2) | with today's frames the `over_limit` page costs about 56 KB + (N+1) × 46 KB (the 15 KB throw share measured with b1, assumed the same): **N ≤ 20** fits a bare 1 MB thread, **N ≤ 17** leaves 128 KB for the caller; Type 3 glyphs (up to 8) and tiling cells (up to 4) add uncounted levels, so a cap that is safe in every case is about **N ≤ 8** | pages nesting N+1 to 32 levels now fail as `over_limit`; the `page_error` / `editor_page` rows stay, on new fixtures; no corpus document (max 4) | a further output change on top of L205 (6) |
| (b1) log line out of line | one `noinline` helper `log_operator(name)` before `execute_operator`; the 72 identical lines call it | 8 added + 72 one-line changes (mechanical) | per level 30.9 → 6.0 KB; 32 levels 223 KB; the 33-level page fits (718 KB) | none (the INFO log text is the same) | none |
| (b2) no rethrow through QPDF | `handleObject` keeps the exception and stops QPDF's parse (`terminateParsing()`), `decode` throws it after QPDF returns, outside any catch block | 4 lines measured; a fix also needs `decode_each_stream` / `decode_damaged_stream` to stop after a consumer failure (a few lines) | the throw costs 3.5 KB instead of 495 KB; the 33-level page 226 KB | none | none |
| (c) larger worker stacks | start the parser's workers with a set stack size (for example 8 MB reserved) instead of `std::thread` | about 40–60 lines, platform code in `docling_threaded_base.h` | the parser fits; **the editor does not** (caller's thread), nor any program calling the editor on a 1 MB thread | none | none |
| (d) loop instead of recursion | tokenize each form first (the tiling path's cached replay exists) and interpret with an explicit stack of decoder states | several hundred lines in `stream.h` across `Do`, appearances, soft masks, tiling, Type 3; touches the per-operator recovery and the graphics-state scopes | depth limited by memory only | none if right; high risk for a port | none |
| (e) stack-budget guard | at each form entry, compare the remaining stack (Windows `GetCurrentThreadStackLimits`, macOS `pthread_get_stackaddr_np`, Linux `pthread_getattr_np`) with a margin and fail as `over_limit` when short | about 30–40 lines, platform code | never crashes, on any thread | a page can fail on one platform or thread and parse on another: the result depends on where it runs | — |
| (f) editor decodes on a library thread | `decode_finalized_page` hands the decode to a library-owned thread of a set size and waits | about 30–50 lines; a thread hop per editor page; the locale scope and logging move with it | the editor fits | none | none |

(b1) and (b2) together are the measured case; b1 alone already makes every fixture row pass on a bare 1 MB thread,
with 330 KB to spare on the `over_limit` page.

## 6. Other deep recursion in the library (a quick look, L42)

All other recursions on file data have a low cap, and none was seen near the Windows limit; their MSVC frames were
not measured:
- the outline (`src/edit/outline_ops.h:87`, `MAX_DEPTH = 64`; the parser's reader uses QPDF's walk, which already
  caps and breaks cycles, `src/parse/qpdf/outline.h:166`); the structure tree (`src/parse/qpdf/structure.h`, 64
  levels, cycles broken); the editor's structure prune (`src/edit/structure_ops.h:77`, 256 levels); the object JSON
  view (depth 1..32 by the API, `include/docling_pdf.h:698`);
- functions (`src/parse/pdf_resources/pdf_function.h:267`, 8 levels), Type 3 glyphs (`stream.h`, 8 levels), tiling
  cells (4 levels), the renderer's curve flattening (20 levels);
- nested arrays and dictionaries: QPDF's parser uses its own stack, not recursion, and ignores nesting deeper than
  its limit (`QPDFParser.cc`, `parser_max_nesting`); the page tree: QPDF refuses a too deeply nested `/Pages`.

The one that compounds with Q104 is the content path itself: Type 3 glyphs and tiling cells run the same chain
through `execute_operator`, so on today's Windows frames a page can reach up to 32 + 8 + 4 = 44 decoder levels
(about 1.4 MB, more on an error); with (b1) that is about 290 KB.

## Recommendation

**(b1) and (b2), cap unchanged at 32.** They remove the cause (83 % of each level's Windows frame is temporaries of a
log line that is off by default, and the rethrow cost is a Windows artefact of two catch blocks), change no output
against part 1 or beyond what L205 (6) accepted against 7.28.0, are small and mechanical (about 90 lines, nearly all
the one-line log calls), and were measured on `windows-vm`: every deep-form fixture row's result is right in the
parser and the editor on a bare 1 MB thread, with 223–226 KB used out of 1,024. They also help the threads the
library cannot size (the editor's caller), which (c) does not. A lower cap (a) alone would have to go to about 8 to
be safe with today's frames and changes output; (d) is a rewrite; (e) makes the result depend on the platform.
Not covered: Windows x64 (the VM is ARM64; MSVC's x64 frames are expected to be similar), and Python and Rust on
Windows (not run; the editor's caller thread there is the program's).
