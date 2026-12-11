# External review: the docling-pdf CLI step

You are an independent reviewer. Work **read-only** in this repository (the current directory). Do not modify, create
or delete any file, do not build into the repository, and do not run git commands that change state. Write your review
to standard output only.

## Context

docling-pdf turns the docling-parse fork into a standalone native PDF library: a C ABI (`include/docling_pdf.h`), a
header-only C++ SDK, and Python (nanobind) and Rust bindings. This step adds a native command-line tool, `docling-pdf`,
written in C++ on the SDK, whose commands, options and values follow the API names in `docs/api/spec.md`. The step is
**experimental in v1**: no stability promise (owner, Q143).

Resources:
- The design, final: `docs/plans/review/cli-scoping.md` **rev 4.1** (§1 naming rule and shared rules, §2 the commands,
  §2.6 the batch mode, §5 build and tests, §6 the agent split, §7 the owner's answers).
- The owner's decisions and the host's: `docs/plans/LEDGER.md` rows **L281–L294** (Q134–Q149; L284 Q147 and Q149;
  L287 a PDF with no pages; L293 the Windows checks deferred; L294 the `near` rename). Rows L285, L288, L290–L292 belong
  to other work (release and distribution) and are out of scope.
- The implementation report: `docs/plans/review/cli-implementation-report.md` (sections A1, A2a, A2b, B, C, Gate, each
  with its deviations from the scoping and their reasons).
- The packaging probe: `docs/plans/review/cli-q147-probe.md`.
- The commit range: `f196216..HEAD` (CLI code, tests, README, packaging, plus host-only plan commits you may skip:
  those touching only `docs/plans/LEDGER.md` and `docs/plans/HOST-PROMPT.md`).

Code: `app/docling_pdf_cli.cpp`, `app/cli/*.h` (`selection.h`, `tables.h`, `output.h`, `png.h`), `docling_pdf/_cli.py`,
the CLI parts of `CMakeLists.txt`, `pyproject.toml`; tests `tests/test_unit_cli.py`, `tests/test_unit_cli_entry_point.py`,
`tests/cpp/test_cli_writer.cpp`; the README section "Command-line tool (experimental)"; the one library change
`src/parse/page_item_sanitators/cells.h` (a rename).

## What to check

1. **Fidelity to the design and the owner's answers.** Every command, option and value follows the API name rule
   (scoping §1); the answers Q134–Q149 are carried out; each deviation listed in the report is justified and does not
   break a rule of the scoping or an owner answer. Flag anything built beyond the scoping, and anything missing from it.
2. **Correctness.** The `--pages` grammar; output-path checks (an output that is an input, also through hard and
   symbolic links; `--in-place`; no input modified unless asked); temporary file and rename; error reporting and the
   exit status (`dpdf_status` number; a batch exits with the first failed file's, by input order); password files (one
   trailing newline removed; no password echoed anywhere); TSV and JSON lines with NaN; the PNG writer.
3. **The batch mode (§2.6)** and the shared writer: the byte-for-byte rule (each file's batch output equals its
   single-file output, the `timings` durations excepted, Q148); groups bounded by pages and bytes, an oversized file in
   slices; two parsers in turn; the writer pool; memory bounded by runs (at most two runs of pages outstanding);
   page-order assembly only for `text`, `table`, `page`, `geometry`; a failure of the batch itself stops it cleanly with
   no temporary file left; input-list rules (files or folders, never both; links not followed; duplicates, colliding
   outputs and an `-o` inside an input refused). **Threading**: data races, deadlocks, lost wake-ups, use after free,
   exceptions escaping threads, a writer or parser thread outliving its data.
4. **The edits** `append` (its source-option split), `remove-page`, `remove-encryption`; the encrypted-input refusal
   (Q144).
5. **Packaging (Q147, L284):** the native install (`pdf_resources` beside the library, the relative run path), the wheel
   (the binary inside `docling_pdf/`, the console script, exit status and standard streams passed through), the
   Windows DLL finder. **The Windows code is not compiled or run in this step (L293):** review it by reading, and
   say what a Windows run must check.
6. **Tests:** do they prove what the report claims (comparisons with the Python API, the refusals, the batch rules,
   the writer unit tests)? Name claims with no test behind them.
7. **Security and robustness at the trust boundary:** hostile file names, paths and option values; integer overflow
   in page counts, byte bounds and PNG sizes; resource exhaustion on ordinary documents.
8. **Privacy:** no tracked file in the range may contain local machine paths (home folders, `/private/…`,
   `/var/folders/…`, session folders), machine or host names, private repository names, personal data beyond the
   owner's git identity, or credentials.

Known and accepted (do not report again unless you find them wrong): the backlog items **B124** (three ctests share an
output file under `ctest -j`), **B125** (an unreadable folder stops a batch), **B126** (the old-name map kept twice;
the `append` splitter's option list); the batch's peak memory about twice a shell loop's (L287); Windows unverified
(L293). The project rule **"port, not bug hunt"** (ledger L42): classify every finding as **introduced** by this step,
**pre-existing**, or **upstream**.

## Output

A list of findings, most severe first. Each finding: a severity (**BLOCKER**, **MAJOR**, **MINOR**, **NIT**), the class
(introduced / pre-existing / upstream), `file:line`, what is wrong, a concrete failure scenario (inputs → wrong output,
crash or hang), and the smallest fix. Then an overall verdict: **APPROVE**, **APPROVE WITH CHANGES**, or **REQUEST
CHANGES**. Say what you could not check. The host writes your output to
`docs/plans/review/cli-external-review-codex.md`.
