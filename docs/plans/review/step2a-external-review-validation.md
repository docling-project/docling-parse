# Step 2a external review: validation

- Reviews: `step2a-external-review-codex.md` (Codex, GPT 6.1 Sol: **APPROVE**, no findings) and `step2a-external-review-opencode.md` (opencode, GLM 5.3: **APPROVE WITH CHANGES**, 1 should-fix, 1 minor).
- Change: `git diff b35fd54..03bcb54`. Sources: ledger U5, L10, L19, L20, **L21**; plan §2, §7.3, §14 "2a".
- Every claim below was checked against the code at `825d2fd` (tree identical to `03bcb54` outside `docs/plans/`). Nothing in the repository was changed apart from this file. mypy used `--cache-dir /tmp/v2a-mypy`, and the relock test ran on a copy in `/tmp/v2a/lock`.

**Verdict.** The rename is complete and correct. **Approve after a small fix-up round.** Codex's "no findings" is wrong: CI's pre-commit job fails on the 3 mypy errors, so M2a ("CI green") cannot be met as the tree stands. opencode is right on that point. L21 also adds work the reviewers could not have seen: semantic-release would release **7.29.0**, not 8.0.0, unless a commit carries a breaking-change marker.

## 1. Findings

| ID | Source | Claim | Classification | Evidence | Now / later | Fix |
|---|---|---|---|---|---|---|
| O1 | opencode (should-fix) | The 3 mypy errors come from step 1b.1, commit `43e2469`, and they block M2a's "CI green" | **LEGITIMATE** | Reproduced at HEAD with `mypy docling_pdf tests scripts`: exactly 3 errors, `tests/test_regression_parse.py:643` twice (both on `set(page_numbers)`, `arg-type`) and `:659` (`union-attr`). `git blame` assigns lines 625-633 (`page_numbers = None` at 627) to `43e2469` "test(1b.1): run the groundtruth writer on the threaded parser", which lies inside `85a48f2..af0bdac`. At `43e2469~1` both branches assign lists (old lines 632/634). The 1b.1 report (`step1b1-implementation-report.md:194`) says mypy was not run, and 1b.2 ran mypy on `pdf_parser.py` only. CI: `checks.yml:72` runs `uv run pre-commit run --all-files`, and `.pre-commit-config.yaml:19-24` runs `uv run mypy docling_pdf tests scripts`. **checks.yml fails**, and through it `ci.yml` `code-checks` and `cd.yml` `code-checks` (which gates `release`) | **now** | Insert `assert page_numbers is not None` as the first statement of the `else:` at `tests/test_regression_parse.py:642` (before current line 643). Checked with `mypy --shadow-file`: "Success: no issues found in 143 source files" |
| O1b | opencode | Optionally add a symmetric `assert page_numbers is None` in the `if` branch | **OVER-CAUTIOUS** | mypy does not need it. The `if` branch reassigns `page_numbers` to a list, which is what makes line 659 type-check | — | none |
| C1 | Codex | The mypy errors were introduced by `43e2469` in 1b.1. The implementer's "predates 2a" is correct | **LEGITIMATE** | Same evidence as O1. **Agrees** with opencode on the cause | — | covered by O1 |
| C2 | Codex | "No blocking, should-fix, or minor findings"; APPROVE | **WRONG** | Codex names the cause of the errors but files no finding. CI's pre-commit job fails on them (O1), and §14 2a's exit M2a requires "CI green". **Contradicts** opencode's severity. The validation sides with opencode | — | O1 |
| O2 | opencode (minor) | `ThreadedDoclingParsePageBackend` keeps the old name in CamelCase, outside the grep gate and outside the report's classification | **LEGITIMATE-MINOR** (keep the name) | `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:901` (definition) and `:1272` (only use). The `docling[_-]parse` gate cannot match CamelCase. The class is a standalone replay of Docling's backend, and Docling's class has **exactly this name**: `docling_release/docling/backend/docling_parse_backend.py:127` `class ThreadedDoclingParsePageBackend(PdfPageBackend)`. opencode calls it "`DoclingParsePageBackend`", which is a small error; the true name makes the case for keeping it stronger. It falls in the report's existing class "external identifier: Docling's `docling_parse_backend.py`" (the same file the header links at `:7`). Codex's 125-hit check also missed it (see C4). The other case-insensitive `docling parse` hits (`scripts/benchmarking/README.md:438`, `run_performance_analysis.py:700`, `run_performance_report.py:964`) are generic prose ("Docling parse-only throughput"), not the package name | — | No code change. The decision is recorded here: CamelCase was considered, and the name mirrors Docling's upstream class. Renaming it would break the one-to-one mirror |
| D5 | Codex + opencode (accepted) | Ruff `target-version = "py310"` with a 3.11 floor is justified | **LEGITIMATE** (the acceptance is right) | `pyproject.toml:110` vs `:30`. `ruff check --target-version py311` gives 5 findings: 3 × UP017 (`datetime.UTC`, auto-fixable) and 2 × UP042 (`docling_pdf/pdf_errors.py:14,75`, `(str, Enum)` → `StrEnum`, unsafe fix only, changes `str()`/`format()` of the members, i.e. behaviour). CI's hook runs `ruff check --fix`, so a raised target would also rewrite files in CI. A lower target only means fewer suggestions. It declares no Python support. **Both reviewers agree** | — | none. Small inaccuracy in report D5: "not auto-fixable" is true only for UP042 (see H5) |
| D3 | Codex + opencode (accepted) | Dropping `where = [".", "docling_parse*"]` keeps behaviour | **LEGITIMATE** | Baseline `pyproject.toml:100-102`: `where` named a non-existent directory. HEAD `pyproject.toml:97-98` keeps `include = ["docling_pdf*"]`, which also matches `docling_pdf.compat` and `docling_pdf.compat.pypdf`. opencode checked in the setuptools source that `where` is not globbed. The report compared wheel file lists (516 entries, identical). **Both agree** | — | none |
| D6 | Codex + opencode (accepted) | `PdfPage`, `PdfPages` and `PdfEditablePage` losing their public import path is acceptable | **LEGITIMATE** | Baseline `docling_parse/pdf_reader.py:26` `__all__ = ["PdfBox", "PdfImage", "PdfPage", "PdfPages", "PdfReader"]` and `pdf_writer.py:32-39` (also `STANDARD_FONTS`, `PdfEditablePage`). HEAD `docling_pdf/compat/pypdf/__init__.py` exports only `PdfReader`, `PdfWriter` (§2 row, §7.3). `PdfBox`, `PdfImage` and `STANDARD_FONTS` stay public in `docling_pdf/pdf_editor.py:50-57`. Nothing in the repo, its docs or Docling (`docling_release`, grep for `docling_parse.pdf_reader|pdf_writer|PdfReader|PdfEditablePage`: no hits) imports the page classes from those modules. pypdf code does not name these classes either; it uses `pypdf.PageObject`. **Both agree** | — | none |
| C4 | Codex | The 125 grep hits match the report's classification | **LEGITIMATE** (incomplete) | Recount agrees: 72 + 46 + 5 + 1 + 1. It does not cover the CamelCase identifier (O2), which the gate cannot see. opencode's recount agrees | — | none (O2) |
| O3 | opencode | The report's "renamed inside all seven workflows" is loosely worded: only 4 changed | **NOISE** | True: `git diff --stat b35fd54..03bcb54 -- .github/workflows` touches `checks`, `ci`, `regression`, `wheels`; `cd`, `release` and `dco-advisor` have no package name. L20 is met | — | none (the report is a historical record) |
| O4 | opencode | actionlint `wheels.yml:27` is pre-existing | **NOISE** | Already in the report §3 and unchanged by the diff | — | none |
| O5 | opencode | An untracked Codex review file appeared during the review | **NOISE** | It was the parallel review, since committed in `825d2fd` | — | none |
| C5/O6 | both | "Version 0.1.0 consistently" in `pyproject.toml:3`, `CMakeLists.txt:4`, `uv.lock` | **NOISE** (superseded) | Correct against the prompt and the old §2 row. L21 (decided during the review) changes the target to 8.0.0, see §2 | now (§2) | §2 |

### Host-found items (not in either review)

| ID | Claim | Classification | Evidence | Now / later | Fix |
|---|---|---|---|---|---|
| H1 | Setting 8.0.0 in `pyproject.toml` alone does **not** produce an 8.0.0 release | **LEGITIMATE** | `pyproject.toml:178-183` `[tool.semantic_release] version_source = "tag_only"` (python-semantic-release 7.34.6, `uv.lock:2602`). The next version comes from the latest tag plus the commit types, not from `pyproject`. `cd.yml` runs `semantic-release print-version`, then `.github/scripts/release.sh` writes it into `project.version` with `toml set`, relocks, prepends `CHANGELOG.md`, tags `v<version>`. Latest tag `v7.28.0`. `semantic-release print-version` at HEAD prints **`7.29.0`** (driven by `39b2b28 feat(1b.1)`). `git log v7.28.0..HEAD` (50 commits) has no `!` subject and no `BREAKING CHANGE:` paragraph. The angular parser (`semantic_release/history/parser_angular.py:44,70-85`) gives a major bump for `type(scope)!:` or a paragraph starting `BREAKING CHANGE:`. Tested with the installed parser: a `build(2a)!: …` message with a `BREAKING CHANGE: …` paragraph before the trailers gives bump 3 and the description; without the marker, bump 0. 7.29.0 plus a major bump gives 8.0.0 | **now** | The fix-up commit that sets 8.0.0 uses a `!` subject and a `BREAKING CHANGE:` paragraph (§2). Note: `python-semantic-release>=7.32.2,<8.0.0` (`pyproject.toml:69`) pins the tool's own version and has nothing to do with ours |
| H2 | `tag_only` needs docling-parse's `v7.x` tags in the new repository | **user decision** | With no tags, PSR 7 starts from 0.0.0. The breaking marker and `major_on_zero=true` (default, `defaults.cfg:29`) then give 1.0.0, not 8.0.0. The tags exist in this clone (123, up to `v7.28.0`). The remotes are still `cau-git/docling-parse` and `docling-project/docling-parse` | later: before the first docling-pdf release (repository setup, outside the plan steps) | Push the existing tags (at least `v7.28.0`) when `docling-project/docling-pdf` is created |
| H3 | The font variables were renamed (`DOCLING_PARSE_{,CJK_,ARABIC_}FALLBACK_FONT` → `DOCLING_PDF_*`, commit `3554352`). A user who still sets an old name has it **silently ignored** | **LEGITIMATE-MINOR** | `README.md:188-196` documents only the new names. No alias (§2: "every `DOCLING_PARSE_*` option becomes `DOCLING_PDF_*`"). Unlike the 3.10 floor, which pip enforces, nothing tells the user | now (one bullet in the v7→v8 entry) | §3 bullet 4. L21 lists two items, so the user confirms (U-2) |
| H4 | The rename shifted a comment-table column | **LEGITIMATE-MINOR** | `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:15` `# docling-pdf rendering         |` is two characters shorter than its neighbours (`docling-parse` → `docling-pdf`). This is the only misalignment found in the diff | now (optional, cosmetic) | Add two spaces before the `|` at `:15` |
| H5 | Report D5: the 5 py311 findings are "not auto-fixable and a behaviour change" | **NOISE** | 3 UP017 are auto-fixable and change nothing. Only 2 UP042 are unsafe and change behaviour. The conclusion (stay on `py310`) holds | — | none |

**Where the reviewers agree:** the cause of the mypy errors (`43e2469`), the 125-hit classification, and all three deviations (D3, D5, D6). **Where they disagree:** severity. Codex approves without findings; opencode files the mypy errors as should-fix because of M2a. opencode is right. Neither saw the CamelCase class except opencode, and neither saw H1, H3 or H4.

## 2. L21: version 0.1.0 → 8.0.0

Search: `git grep -F '0.1.0'` outside `docs/plans`, `.plans`. Assertions searched with `__version__|metadata.version(|VERSION_INFO`. Only three files are live:

| Where | Now | Change |
|---|---|---|
| `pyproject.toml:3` | `version = "0.1.0"` | `version = "8.0.0"` |
| `CMakeLists.txt:4` | `project(docling_pdf VERSION 0.1.0 LANGUAGES CXX C)` | `project(docling_pdf VERSION 8.0.0 LANGUAGES CXX C)`. It only feeds `VERSION_INFO` (`CMakeLists.txt:265`), which nothing in `src/`, `app/`, `tests/`, `docling_pdf/` reads. `release.sh` bumps only `pyproject.toml`, so this value will drift at 8.0.1, as upstream's `1.0.0` did. That is harmless |
| `uv.lock:782` | `version = "0.1.0"` (root `docling-pdf`) | Run `uv lock` after the pyproject edit. Tested on a copy: "Updated docling-pdf v0.1.0 -> v8.0.0", and the only change is line 782. **Required**: the pre-commit `uv-lock` hook (`uv lock --check`) fails otherwise |

Not changed:
- `CHANGELOG.md:965` `## [v0.1.0]…` is docling-parse's 2024 history.
- No test, doc or script asserts the version. The benchmark scripts record `importlib.metadata.version(...)` at run time.
- No workflow reads the version (`wheels.yml` uses only Python and platform tags).
- Historical review docs and the 2a report keep 0.1.0 as records. Plan §2 is already struck through.

**Release machinery:**
- `cd.yml` (manual dispatch) computes the version with `semantic-release print-version` (`tag_only`).
- `release.sh` writes it into `pyproject.toml`, runs `uv lock`, prepends the changelog, then commits, pushes and creates the release and tag.
- `release.yml` (on `release: published`) builds the wheels and publishes them.

8.0.0 therefore needs H1's breaking marker (now) and H2's tags (before the first release). After the fix-up commit, `uv run --no-sync semantic-release print-version` should print `8.0.0`.

Suggested commit message for the version part of the fix-up (blank line before the trailers; L15 trailer order):

```
build(2a)!: version 8.0.0 and the README v7 -> v8 migration entry

BREAKING CHANGE: the package is renamed docling-pdf (import docling_pdf); PdfReader and PdfWriter moved to docling_pdf.compat.pypdf.
```

## 3. Drafted README v7 → v8 entry

Insert above `### v6 -> v7 migration` (`README.md:55`), newest first. Everything below is taken from the 2a diff. Bullet 4 is beyond L21's two items (U-2).

```markdown
### v7 -> v8 migration

v8 renames the package: docling-parse is now docling-pdf. The API is unchanged
apart from the pypdf compat classes.

- install `docling-pdf` instead of `docling-parse`
- `import docling_parse` -> `import docling_pdf`; every module moves with it,
  for example `docling_parse.pdf_parser` -> `docling_pdf.pdf_parser`
- `PdfReader` and `PdfWriter` moved to `docling_pdf.compat.pypdf`:
  old `from docling_parse import PdfReader, PdfWriter` -> `from docling_pdf.compat.pypdf import PdfReader, PdfWriter`
- the font override variables `DOCLING_PARSE_FALLBACK_FONT`,
  `DOCLING_PARSE_CJK_FALLBACK_FONT` and `DOCLING_PARSE_ARABIC_FALLBACK_FONT`
  are now `DOCLING_PDF_FALLBACK_FONT`, `DOCLING_PDF_CJK_FALLBACK_FONT` and
  `DOCLING_PDF_ARABIC_FALLBACK_FONT`; the old names are ignored

There is no `docling_parse` alias: old imports fail with `ModuleNotFoundError`.
```

Fact checks:
- `docling_pdf/pdf_parser.py` exists.
- Baseline `README.md` and `docs/editing.md:150` documented `from docling_parse import PdfReader, PdfWriter`.
- The variable names come from `README.md:192-194`.
- "No alias" comes from the report §5 and opencode's runtime check.
- "API unchanged apart from…": D6 also dropped the page-class re-exports from the old `pdf_reader`/`pdf_writer` modules, but no documented import used them, so the entry does not mention them.

## 4. Consolidated fix-up list (2a fix-up round)

1. `tests/test_regression_parse.py:642`: first statement of the `else:` becomes `assert page_numbers is not None` (O1).
2. `pyproject.toml:3` and `CMakeLists.txt:4` → `8.0.0`, then `uv lock` (only `uv.lock:782` changes) (L21).
3. The commit carrying item 2 has a `!` subject and a `BREAKING CHANGE:` paragraph (H1).
4. `README.md:55`: insert the §3 v7 → v8 entry (L21, H3).
5. Optional: `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:15`, realign the column (H4).

Verification:
- `uv run pre-commit run --all-files` passes (ruff, mypy, `uv lock --check`).
- `uv run --no-sync semantic-release print-version` prints `8.0.0` after the commit.
- A targeted `pytest tests/test_regression_parse.py` run is enough for item 1. No rebuild is needed for the rest.
- CI green itself still needs a push.

Rejected: opencode's optional symmetric assert (O1b), renaming `ThreadedDoclingParsePageBackend` (O2), raising the ruff target (D5), editing the historical 2a report.

## 5. User decisions

- **U-1 (H2): carry docling-parse's `v7.x` tags into `docling-project/docling-pdf`.** Without them `tag_only` semantic-release computes 1.0.0 instead of 8.0.0. Recommendation: push the existing tags (at least `v7.28.0`) when the repository is created. Needed before the first release, not for the fix-up.
- **U-2 (H3): include the font-variable bullet in the v7 → v8 entry**, beyond L21's two items. Recommendation: **yes**. An old variable name is silently ignored, while the other breaks fail loudly.
- No other item needs the user. The breaking-change marker (H1) carries out L21, and keeping the CamelCase name (O2) is a host decision.
