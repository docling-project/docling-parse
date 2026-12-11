**Verdict: REQUEST CHANGES**

1. **P2 — The fix-up report includes local scratch paths.**  
   Evidence: `docs/plans/review/step5c-part1-implementation-report.md:545`; privacy rule: `docs/plans/LEDGER.md:54` (L201).  
   **Classification: introduced**, in `6375243`. The new paragraph records concrete temporary build and virtual-environment directories. L201 explicitly prohibits temporary/session paths in tracked files.  
   **Fix:** replace them with `<session>/build` and `<session>/venv-parity`, sanitize the affected commit, and rescan the reviewed history.

No other introduced findings. The implementation satisfies L214:

- The shared form scope counts all three entry points once. Its destructor unwinds the stack on errors; ordinary `Do` retains its cycle check.
- Box ordering changes reported widget/link fields. Raw drawing inputs remain unchanged. C, C++, Python, Rust and legacy JSON consume the corrected fields.
- The spec and header describe per-run counting correctly. The B57 wording matches the recorded measurements.
- Existing assertions remain intact. The parity adjustment orders only the accepted legacy boxes; the new-side ordering check remains active.
- The reference comparison found exactly the authorized widget record’s two swapped fields. The reviewed range contains no unrelated changes.

What I ran:

- **45 focused pytest cases passed**, including all 20 new conformance rows, using `-p no:cacheprovider`, disabled bytecode, and memory-only capture.
- Against the saved pre-fix package, **18 new rows failed**: four form-limit rows and all 14 box rows. The two healthy boundary rows passed.
- Repeated error-then-healthy decoding passed for all three form routes: 12 editor pairs and six single-worker parser runs per route.
- The two-run memory probe produced two release records. The fillable-form identity and ordered-box assertion passed.
- Pre-fix/fixed comparisons on both parser and editor routes changed only expected box fields; render pixels, shapes and other compared values matched.
- Fixture generation matched committed bytes. C11 and C++20 syntax checks passed. Commit messages and changed file contents were inspected for privacy.
- Protected-tree file counts, sizes and modification-time inventories remained unchanged; the worktree stayed clean.

Not rerun: the full suite or C/C++/Rust runtime suites; four-language agreement was traced through the shared ABI.  
Remaining issue: the introduced report paths violate L201 and need sanitizing before approval.