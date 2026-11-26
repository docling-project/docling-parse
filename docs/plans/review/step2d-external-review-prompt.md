# Step 2d external review prompt (locale)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L33** (this step's scope), L23–L32, the step log row "2d — locale".
- `docs/plans/standalone-multilanguage-bindings.md` §13.3 and §14 "2d"; rev 2
  `docs/plans/standalone-multilanguage-bindings.rev2-2026-11-20.md` D-K9, D-N11.
- Commit range `629e58f..8535cd3` (`git diff 629e58f..8535cd3`); report
  `docs/plans/review/step2d-implementation-report.md`.

## Check
1. **Inventory completeness.** Is every locale-sensitive numeric parse in our code (`src/`, `app/`) routed through
   `src/parse/utils/numeric.h` or covered by the guard: raw `getNumericValue()`, `std::stod`/`stof`/`atof`/
   `strtod`/`sscanf`, stream extraction of reals, `std::to_string`/`printf`/stream output of reals in `src/edit`?
   Is the lint effective (does it catch the forms it claims; false positives)?
2. **`numeric.h` correctness.** Does the new parser match `atof`/`strtod` in the C locale for every valid PDF real
   (leading `+`/`-`, `.5`, `5.`, many digits, exponents if accepted)? **Behaviour changes:** the Type-4 parser
   now rejects `0x10`, `inf`, `nan`; out-of-`double`-range reals now **throw** where `atof` returned a value.
   Can a damaged or unusual real in a content stream, a font, a function or an annotation now fail a page or a
   document that parsed before? Recommend clamping or the old value where that is safer.
3. **The per-thread guard** (`uselocale`/`newlocale` RAII; the Windows `_configthreadlocale` branch, never
   compiled yet). Correct restore on every exit path, exceptions included; no leaked `locale_t`; thread-safety;
   cost per call. Coverage: worker entry, the editor's `guarded()` and `load_buffer`. **Not** at the parser's
   caller-thread `load` and page count, because no test showed a difference: plan §13.3 says "every native entry
   that parses on the caller's thread (editor methods, `load`, page count)". Does `load`/page count reach any
   QPDF real parsing (xref, trailer, `/Rotate`, page-tree inheritance, linearization)? Give a verdict.
4. **Tests.** `tests/cpp/test_locale.cpp` (registered in ctest, in the no-Python `checks.yml` step, `locale-gen`
   added there) and `tests/test_regression_locale_safety.py`: do they fail without the fixes (the report's bite
   checks), skip cleanly without a comma locale, assert the process locale is unchanged? Is anything flaky?
5. **The `setlocale` removal** and the README note; the `fix(locale)!:` commit's effect on semantic-release (the
   version is meant to stay 8.0.0, L21/L22).
6. **Scope:** nothing beyond L33.

## Known caveats (do not re-report unless you disagree)
Not verified: Windows (2e compiles the guard's Windows branch), Linux, CI (nothing is pushed). The existing
`test_widgets_and_hyperlinks_under_comma_locale` has a weak ±10000 bound (the report notes it).

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Findings with severity (blocking / should-fix /
minor), `file:line`, evidence, concrete fix; mark what can wait for a later step. No findings is a valid answer.
The host writes your stdout to `docs/plans/review/step2d-external-review-codex.md`.
