# Validation of the CLI external review (Codex, REQUEST CHANGES)

Validates `cli-external-review-codex.md` (9 findings) and four findings from the README agent (section "Found while
writing the README"). Code at `55b6928`; `8ddc17e` changes only `README.md`. The binary used is the gate's rebuild,
`/tmp/cli/a1/build/docling-pdf`, built after the last commit that touches `app/` (`6d9ae58`). Every reproduction ran on
macOS arm64 (APFS, case-insensitive and normalization-insensitive) under `/tmp/cli/validate/`, with
`DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources`. `R=<repo>/tests/conformance`, `B=/tmp/cli/a1/build/docling-pdf`.
Windows code was judged by reading only (L293).

Rule 7 decides fix-now: a legitimate bug **introduced** by this step is fixed now. Pre-existing and upstream bugs go to
the Post-v1 backlog unless they are critical.

## Finding 1: a differently cased link lets `render` or `images` replace the input. LEGITIMATE (BLOCKER), introduced, fix now

**Claim.** `output_folder()` (`app/docling_pdf_cli.cpp:827-842`) preflights only the entries whose spelling starts with
`<stem>-<digit>`. On a case-insensitive file system a link `out/REPORT-1.png -> report.pdf` is skipped. The page file
`out/report-1.png` then resolves to the link. `FileSink` (`app/cli/output.h:104`, `weakly_canonical`) follows the link,
and the rename replaces `report.pdf`.

**Reproduction (single file, the review's scenario):**
```
mkdir -p f1/out && cd f1 && cp $R/pages.pdf report.pdf && ln -s ../report.pdf out/REPORT-1.png
shasum report.pdf                  # b8b4a755...
$B render report.pdf --pages 1 -o out; echo $?     # 0
shasum report.pdf; file report.pdf # 17a29e76...  report.pdf: PNG image data, 200 x 200
```
The input was destroyed with exit status 0 and no `--in-place` (against Q142). `images` uses the same
`output_folder()` (line 1362), so it has the same bug.

**The batch has it too, with non-ASCII names.** `batch_inputs()` folds case with `folded()` (lines 896-901), but only
for ASCII:
```
mkdir -p f1b/docs f1b/out/docs && cd f1b && cp $R/pages.pdf docs/ä.pdf && cp $R/pages.pdf docs/b.pdf
ln -s ../../docs/ä.pdf "out/docs/Ä-1.png"          # Ä = U+00C4
$B render docs -o out --pages 1; echo $?           # 0
file docs/ä.pdf                                    # PNG image data, 200 x 200
```
**Counter-evidence for hard links:** with `ln report.pdf out/REPORT-1.png`, the input survives (`PDF document, 5
pages`). The rename replaces the directory entry, not the inode. Only symbolic links lose data. The existing test
already refuses a correctly cased hard link.

**Smallest fix (two parts, both needed):**
1. In `output_folder()`, compare case-folded: `folded(it->path().filename())` with `folded(stem) + "-"`. Move
   `folded()` above it; it already exists for the batch. This keeps the ASCII case a refusal *before anything is
   written* (§1.7).
2. Add a per-destination guard that uses the file system's own lookup, so that Unicode case and normalization
   variants, a non-listable `-o` folder, and a link planted after the preflight are all caught. Give
   `write_file(target, bytes)` (`output.h:168`) a third parameter, the input, and refuse with `InvalidArgumentError`
   when `same_file(target, input)`, before the `FileSink` is made. There are three callers: lines 882, 1089 and 1395.
   `same_file` on a missing target costs a failed `stat` plus two `realpath` calls, which is nothing next to a PNG
   encode. For `render`, the guard's error stops the command with status 20; pages already written stay. For
   `images`, the error comes out of the serializer, so it counts as that page's failure (status 20, the other pages go
   on). Both keep the input intact.

**Test** (`tests/test_unit_cli.py::test_render_refusals`, extended):
- A link `out/IN-2.png -> in.pdf`. If the file system is case-insensitive (`(tmp_path / "IN.PDF").exists()`),
  expect 20 and no PNG written. Otherwise expect 0. Always assert that the input bytes are unchanged.
- The same with `ä.pdf` and a link `Ä-2.png`, single-file and batch: on macOS, 20 and the input unchanged.

## Finding 2: batch collisions are checked by spelling, not by resolved destination. LEGITIMATE-MINOR, introduced, fix now

**Claim.** If `out/a.txt` and `out/b.txt` both link to `shared.txt`, `text a.pdf b.pdf -o out` writes both into
`shared.txt`, and the last write wins.

**Reproduction.** The review's scenario holds:
```
touch shared.txt; ln -s ../shared.txt out3/a.txt; ln -s ../shared.txt out3/b.txt
$B text a.pdf b.pdf -o out3; echo $?     # 0; shared.txt holds one of the two results
```
Taken alone, this is **over-cautious**: the user planted the links, a shell loop over the single-file command does
exactly the same, and no input is harmed. But the same gap also loses an output **with no link at all**, because
`folded()` folds only ASCII:
```
d1/ä.pdf (NFC, pages.pdf)  d2/ä.pdf (NFD "a"+U+0308, content.pdf)
$B text d1/ä.pdf d2/ä.pdf -o out; echo $?   # 0; out holds one file, equal to d2's single-file output
d1/ä.pdf  d3/Ä.pdf                          # 0; out holds one file
e1/a.pdf  e2/A.pdf (ASCII)                  # 20: "would write the same output" (the L287 rule works for ASCII)
```
In this case one input's result is silently lost with status 0, which breaks §2.6's refusal and L287's "names
differing only by letter case count as one". This variant is the legitimate part.

**Smallest fix.** Keep a set of the targets this process has committed, and check it in `FileSink::commit()`
(`output.h:127-135`), so that the file system decides what counts as the same file:
```
static std::mutex m; static std::set<fs::path> committed;   // shortcut: process-wide, the CLI writes one command
std::lock_guard<std::mutex> lock(m);
const fs::path now = fs::weakly_canonical(target_, ec);       // an existing file comes back in its on-disk spelling
if(committed.contains(now)) { discard(); throw dp::InvalidArgumentError("two outputs of this command are one file: " + …); }
fs::rename(...); committed.insert(fs::weakly_canonical(target_, ec));
```
This works because `weakly_canonical` returns the on-disk spelling of an existing file. That was checked with libc++
on APFS: `weakly_canonical("outc/Ä.txt")` and `weakly_canonical("outc/<NFD ä>.txt")` both return `outc/ä.txt`. On
Windows it uses `GetFinalPathNameByHandleW`, which also returns the stored case (by reading). The planted-link case is
caught too, because both sinks already resolved to `shared.txt` when they were made. The refusal comes late (after
the first file is written), which is acceptable for an edge case that the preflight cannot see without a Unicode case
fold. Renames are serialized under the lock, which is cheap. Check `tests/cpp/test_cli_writer.cpp`: it never commits
two sinks onto one target (line 166 writes `stopped` once, and its second sink is discarded).

**Test** (`test_batch_one_output_path_refused`, extended):
- The two links: status 20 on every platform.
- NFC and NFD `ä.pdf` from two folders: on a normalization-insensitive file system, status 20 and exactly one output,
  equal to one of the two single-file outputs (the order depends on the writers). On Linux, 0 with two files.

## Finding 3: a writer failure can exit 0. LEGITIMATE-MINOR, introduced, fix now

**Claim, confirmed by reading.** A writer task that throws something other than a `dp::Error` (`std::bad_alloc`,
`std::length_error` while it builds a PNG or a JSON string) goes through `post_page`'s `catch(...)` (line 390), which
calls `window.stop()` and rethrows. `WriterPool::execute` then stores it in `error_`. When the reader sees
`pool.failed()` (line 1207) or a refused `admit` (line 1191), it throws `Stopped`. `catch(const Stopped&) {}`
(line 1215) skips `pool.finish()` (line 1213), the only place that rethrows `error_`. `~WriterPool` joins and drops the
error. With no earlier entry in `failures`, unfinished files are discarded (line 1232) and the batch returns 0. Whether
the reader takes that path depends on timing: if it reaches `pool.finish()` first, the error is ranked and reported
correctly. The single-file path (`run_page_read`, line 447) always reaches `finish()`, so it is not affected. It could
not be reproduced without fault injection. It is reachable only when memory runs out, but the result then is a silent
exit 0 with missing outputs, against Q140.

**Smallest fix.** Add `void stop() { join(true); if(error_) std::rethrow_exception(error_); }` to `WriterPool`. In
`run_batch`, nest the current `try` so that the `Stopped` handler's rethrow reaches the existing ranking handlers:
```
try {
  try { …loop…; pool.finish(); }
  catch(const Stopped&) { pool.stop(); }        // rethrows a writer's own exception
} catch(const Stopped&) {} catch(const dp::Error& e) {…} catch(const std::bad_alloc&) {…} catch(const std::exception& e) {…}
```
This adds about four lines and no copy of the handlers. Using `stop()` rather than `finish()` drops the queued tasks,
as the failure path does now. The error is ranked with `stop_input`, the input being read, as L287 accepted for
batch-stopping failures. It is not ranked with the writer's own input.

**Test.** `tests/cpp/test_cli_writer.cpp`: a task throws `std::runtime_error`; `stop()` rethrows it, also after
`failed()` was seen. The batch wiring is checked by reading; injecting a fault into the batch itself would be more than
the fix needs.

## Finding 4: the temporary file is predictable and opened with truncation. LEGITIMATE-MINOR (security), introduced, fix now

**Claim, confirmed by reading.** `FileSink` (`output.h:107-115`) names the temporary file
`.<name>.<mt19937_64 output>.tmp` and opens it with `ofstream(trunc)`, which follows a link. The generator is seeded
once, and every name it produces can be seen in the folder. After 312 observed names (for example a render of more
than 312 pages into a shared `/tmp/x`), its state can be recovered and the next names predicted. An attacker who can
write to the output folder could then plant `.<name>.<next>.tmp -> ~/victim`, so that the open truncates the victim
and writes the PNG into it. Linux's `fs.protected_symlinks` blocks this in sticky world-writable folders; macOS does
not. This needs a hostile local user and a shared output folder, so it is minor, but it is cheap to close.

**Smallest fix.** Make each tag unpredictable: `std::random_device rd; const std::uint64_t tag =
(std::uint64_t(rd()) << 32) | rd();`. Delete the static generator and its mutex, so the change is about one line net.
`random_device` is a CSPRNG on all three targets (macOS arc4random, Linux getrandom or urandom, MSVC `rand_s`). An
attacker cannot plant an unguessable name in advance. Once the file exists it is the CLI's own, and the open has
already happened. Exclusive creation (`O_EXCL`, C23 or C11 `"wbx"`, C++23 `noreplace`) would also work, but it would
mean replacing `ofstream` or changing the language standard. Rule 8: not needed once the name cannot be guessed.

**Test.** None meaningful (unpredictability cannot be tested). The existing writer tests cover the sink.

**Interaction.** Finding 4 does not fix README finding (a), and (a)'s fix does not fix 4. Both changes go in the same
constructor.

## Finding 5: a partial writer-thread start-up terminates the process. LEGITIMATE-MINOR, introduced, fix now

**Claim, confirmed by reading.** `WriterPool::WriterPool` (`output.h:350-353`) calls `workers_.emplace_back` in the
constructor body. If the second `std::thread` throws `std::system_error` (threads exhausted), the constructor unwinds,
`~WriterPool` does not run, and destroying the joinable first thread calls `std::terminate`. The process aborts
instead of exiting with 25. This happens only when the system runs out of threads, not on ordinary documents, but it
is introduced and the fix is trivial.

**Smallest fix.** `try { for(…) workers_.emplace_back(…); } catch(...) { join(true); throw; }`. `join()` already skips
threads that are not joinable. `run()`'s `catch(const std::exception&)` (line 1850) then reports `internal`.

**Test.** None (a trivial change; thread exhaustion cannot be forced portably).

## Finding 6: floating-point options accept trailing text. LEGITIMATE-MINOR, introduced, fix now

**Reproduction:**
```
$B text $R/pages.pdf --min-visible-clip-extent 0.1oops >/dev/null; echo $?   # 0
$B render $R/pages.pdf --pages 1 --scale 1,5 -o s15; echo $?                 # 0
cmp s15/pages-1.png s1/pages-1.png   # identical to --scale 1
$B render … --scale abc  -> 20;  $B text … --max-num-lines 3x -> 20 (integers are checked fully)
```
cxxopts parses a `double` with `stringstream >> value` and checks only `!in` (`externals/include/cxxopts.hpp:1018-1024`).
It also uses the global locale. Four options are affected: `min-visible-clip-extent` (lines 221 and 233), `scale`
(769, 788), `min-stroke-width` (773, 796) and `font-similarity-cutoff` (774, 797). §1.8: a malformed number is 20.

**Smallest fix.** Declare the four as `cxxopts::value<std::string>()` and read them with the existing locale-free
`number_list(option, text, 1)[0]` (line 723), through one small helper used at the four reads.

**Test.** `--min-visible-clip-extent 0.1oops` and `--scale 1,5` give 20; the existing `--scale 1.5` tests stay green.

## Finding 7: edit output options are checked after the edit. LEGITIMATE-MINOR, introduced, fix now

**Reproduction:**
```
$B remove-encryption missing.pdf --object-streams bogus -o out.pdf        # io: could not open file  -> 4
$B remove-encryption $R/encrypted.pdf --object-streams bogus -o out.pdf   # password                 -> 1
$B remove-page missing.pdf --pages 1 --object-streams bogus -o out.pdf    # 4
$B append missing.pdf $R/pages.pdf --object-streams bogus -o out.pdf      # 4
$B remove-page $R/pages.pdf --pages 1 --object-streams bogus -o out.pdf   # 20, nothing written
```
`write_edit` (line 1569) parses `--object-streams`, `--[no-]compress-streams` and `--[no-]linearize` only after
`open_editor` and the edit. §1.8 says a syntax error is 20 before any file is opened. Nothing is written in any of
these cases; only the status category is wrong.

**Smallest fix.** Parse the three options in `get_edit_output` (line 1539), which every edit already calls before
`open_editor` (lines 1591, 1614, 1773). Return them with the path, and let `write_edit` apply them where it does now.
Do not move the `set_output_options` call itself before the edit: the spec (§11 table, line 1500) counts it as an
edit.

**Test.** In `test_edit_refusals`: `remove-encryption missing.pdf --object-streams bogus -o x.pdf` gives 20, and so
does `remove-page pages.pdf --pages 1 --linearize --no-linearize -o x.pdf` with a missing input.

## Finding 8: unescaped values break the one-line message. LEGITIMATE-MINOR, introduced, fix now

**Reproduction:**
```
$B text $R/pages.pdf --mode "$(printf 'x\nFORGED: line')"
docling-pdf: invalid_argument: --mode x
FORGED: line: not one of layout|plain                      (two lines, status 20)
$B text "$(printf 'no\nsuch.pdf')"
docling-pdf: io: could not open file: no
such.pdf                                                   (two lines, status 4)
```
§1.8: a message is one line. A batch over a folder with a file name containing a newline gives a forged-looking
record. Control characters in a name could also reach the terminal.

**Smallest fix.** Escape in `report()` (lines 77-84), the only stderr writer for messages: `\n`, `\r` and `\t` become
`\n`, `\r` and `\t` written out, other bytes below 0x20 and 0x7f become `\xNN`, and `\` becomes `\\`. Bytes at or above
0x80 stay as they are, so UTF-8 names stay readable. This changes no existing message (none has a control character).

**Test.** The two commands above: stderr is exactly one line and ends with `\n` once.

## Finding 9: the probe names the VM. WRONG

`docs/plans/review/cli-q147-probe.md` lines 7, 26, 64 and 86 say `windows-vm`. That is the placeholder the privacy
rule prescribes (HOST-PROMPT "Hard rules", `.claude/CLAUDE.md`), not the VM's host name. A scan of
`git log -p f196216..HEAD` for the private VM host name, home-folder paths, `/private/`, `/var/folders`,
session-folder names, `*-inner` repositories and private addresses found only the owner's own git identity in the
commit headers. No change.

---

## Found while writing the README

### (a) `-o /dev/null` fails with `write: cannot create a file in /dev`, exit 12. LEGITIMATE, introduced, fix now

**Reproduction:**
```
$B text $R/pages.pdf -o /dev/null      # write: cannot create a file in /dev   -> 12
$B info $R/pages.pdf -o /dev/null      # the same                              -> 12
$B remove-page $R/pages.pdf --pages 1 -o /dev/null   # write: PDF output target is not a regular file: /dev/null -> 12 (library)
mkfifo ff; (cat ff > fifo.out &); $B text $R/pages.pdf -o ff   # 0, and ff is now a regular file
```
The failure itself is harmless. The cause is not: `FileSink` always writes a temporary file beside the target and
renames it onto the target, and it refuses only folders (`output.h:106`). Any other non-regular target is
**replaced**. The FIFO was replaced by a 14-byte regular file, and its reader blocked forever (stopped by hand). As
root, for example in a container, `/dev` is writable, and `-o /dev/null` would replace `/dev/null` with a regular
file. That corrupts the system for every later process. This was not run as root; the reasoning is the same code path
as the FIFO case. The library's edit path already refuses such a target (`PDF output target is not a regular file`).

**Smallest fix.** In the `FileSink` constructor, replace the folder check with "an existing target that is not a
regular file is refused" (`WriteError`, 12, the library's wording). Keep the folder message, which tests expect.
About one line. `-o /dev/null` still exits 12, now with a clear message; `-o -` and `> /dev/null` are the way to throw
output away.

**Alternative (host decision).** Write straight to a device or FIFO, without a temporary file or rename, which would
make `-o /dev/null` and `-o >(gzip)` work. That is about six more lines (a direct mode in `commit()` and `discard()`).
It is not asked for by the scoping, and it differs from `write_to_path`. Recommendation: refuse, which is library
parity and rule 8.

**Test.** `-o <fifo>` gives 12 and the path is still a FIFO (`stat.S_ISFIFO`; skip where `os.mkfifo` is missing).
`-o /dev/null` gives 12 with "not a regular file" (POSIX only).

### (b) A wrong password shows `parsing of 1 from bytesio: invalid password`. LEGITIMATE-MINOR, pre-existing, backlog (B128)

Reproduced: `$B text $R/encrypted.pdf --password wrong` prints `docling-pdf: password: parsing of 1 from bytesio:
invalid password` (status 1, which is correct). The text comes from the library: `src/engine/docling_threaded_base.h:327`,
`"parsing of " + key + " from bytesio"`, where `key` is the internal document number. That line was there before the
CLI step (`29cc304`). It is the same kind of wording issue as B118 ("page 2 of 68"), but a different message. New
backlog item **B128**: reword the load error so it does not show the internal document key (wording only). It is
not critical: the category and status are right.

### (c) `text` output has no final newline. NOISE (as designed)

This is by design (L284, A1's accepted deviation): `Page.text` per page, joined by a form feed. The tests compare
`"\f".join(…)` byte for byte (`tests/test_unit_cli.py:150`, 157, 352), and the batch's byte rule (Q146 (d)) holds
either way. Nothing breaks. Adding a newline would change every text output and those comparisons. No change. The
README can say so in one phrase if it shows a shell prompt after the output.

### (d) `--fields page_number` is refused. LEGITIMATE-MINOR, introduced, fix now

Reproduced: `table --kind word_cells --fields page_number,text` prints `invalid_argument: --fields: unknown name
'page_number'` (20), although the header the user sees starts with `page_number`. §1.7 makes `page_number` the column
that is always first, so naming it has one sensible meaning.

**Smallest fix.** In `command_table` (lines 561-562), accept `page_number` in `--fields` and drop it from the list. It
stays the first column and is written once. `--fields page_number` alone then gives the page-number column only;
`tsv_header` and `put_page_rows` handle an empty field list.

**Test.** `--fields page_number,text` gives the same bytes as `--fields text`.

---

## Summary

| # | Finding | Class | Origin | Action |
|---|---|---|---|---|
| 1 | case-variant link: render or images replaces the input | LEGITIMATE (BLOCKER, reproduced; also in the batch for non-ASCII names) | introduced | fix now |
| 2 | batch outputs collide by resolved destination | LEGITIMATE-MINOR (planted links alone: over-cautious; NFC/NFD and Unicode-case names lose an output with status 0, reproduced) | introduced | fix now |
| 3 | writer exception lost: exit 0 | LEGITIMATE-MINOR (by reading; memory exhaustion only) | introduced | fix now |
| 4 | predictable temporary name, truncating open | LEGITIMATE-MINOR (security, needs a hostile local writer) | introduced | fix now (1 line) |
| 5 | thread start-up failure: `std::terminate` | LEGITIMATE-MINOR (by reading) | introduced | fix now |
| 6 | float options accept trailing text | LEGITIMATE-MINOR (reproduced) | introduced | fix now |
| 7 | edit output options checked after the edit | LEGITIMATE-MINOR (reproduced) | introduced | fix now |
| 8 | control characters break the one-line message | LEGITIMATE-MINOR (reproduced) | introduced | fix now |
| 9 | `windows-vm` in the probe | WRONG (it is the prescribed placeholder) | — | none |
| a | `-o /dev/null`: a non-regular target is replaced by rename | LEGITIMATE (a FIFO replaced, reproduced; `/dev/null` as root) | introduced | fix now |
| b | the password message shows the internal document key | LEGITIMATE-MINOR | pre-existing (library) | backlog B128 |
| c | `text` has no final newline | NOISE (by design, L284) | — | none |
| d | `--fields page_number` refused | LEGITIMATE-MINOR | introduced | fix now |

## Fix-up list, in order

The fixes touch three areas. Findings 1, 2, 4 and (a) share the output-path code, and one agent should do them
together. Expect about 50-70 lines of code and 50 of tests.

1. **`FileSink` (`app/cli/output.h`)**
   - (a): refuse an existing non-regular target, in the constructor.
   - 4: `random_device` tag, in the constructor.
   - 2: the committed-target set, in `commit()` under one mutex.

   One constructor and one `commit()`. These must not change the replacement of an existing regular file, the "link as
   target writes its target" rule of §1.7, or the writer tests.
2. **The input guard (finding 1):** fold case in `output_folder()`; give `write_file()` the input and check
   `same_file` (three callers). Finding 2's set does not do this job: it guards outputs against each other, not
   against inputs.
3. **The pool (findings 3 and 5):** `WriterPool::stop()` and the nested `try` in `run_batch`; the constructor's
   `try`/`join(true)`.
4. **Syntax (findings 6, 7, 8, d):** the four double options through `number_list`; the edit output options parsed in
   `get_edit_output`; escaping in `report()`; `page_number` accepted in `--fields`.
5. **Tests**, as listed for each finding. Then `tests/test_unit_cli.py`, `test_unit_cli_entry_point.py` and ctest
   `cli_writer` once, and the full suite once at the end (L40).

**What the fixes must not break:**
- The byte-for-byte rule (Q146 (d)): no fix changes an output's bytes. The escaping touches stderr only.
- Exit statuses (Q140, §1.8). The new refusals are 20, and a non-regular target is 12. Finding 3 turns a wrong 0 into
  25 or the writer's category. Finding 7 turns 4 or 1 into 20, as §1.8 says. The first failure by input order stays
  the exit status.
- No input modified unless `--in-place` (Q142). Findings 1 and (a) strengthen this. The guard must not refuse
  `--in-place`: edits do not use `FileSink` (`write_to_path`), so it is not touched.
- Exiting with 0 on success: no fix adds a check that can fail on a normal run. The set refuses only a second commit
  onto one file within one process; the writer test never does that.

## Missed by the review (briefly)

- **Non-regular targets are replaced** (README finding (a)): a FIFO, or as root a device, is replaced by the rename.
  Closed by fix 1(a).
- **The batch's case fold is ASCII-only.** Under finding 1 this destroys an input (reproduced). Under finding 2 it
  loses an output with no link involved (reproduced). Both are closed by the per-destination checks.
- **`output_folder()` ignores a listing error** (`directory_iterator(dir, ec)`, line 833). A folder with write and
  search rights but no read right is not preflighted at all. Closed by the input guard of fix 2. No separate change.
- The review's other notes (tests that do not force the 64 MiB group bound, PNG size limits, empty, NUL or invalid
  UTF-8 password files, and that the entry-point test compares only a positive status) describe test coverage, not
  bugs. Rule 8: no new tests for them now. They are not backlog items either, since no defect is shown.

## Owner decisions

None. Each fix carries out the scoping (§1.7, §1.8, §2.6) or an owner answer (Q140, Q142). None changes behaviour
that an owner answer fixed. Two choices belong to the host:
- (a): refuse a non-regular `-o` (recommended, library parity), or write straight to devices and FIFOs.
- (d): accept `page_number` in `--fields` (recommended), or keep refusing it with a clearer message.

Not checked: the batch exception path of finding 3 and the thread start-up of finding 5 by fault injection; root
behaviour on `/dev/null`; any Windows behaviour (L293: reading only).
