# Step 3c external review: validation

Review: `step3c-external-review-codex.md` (REQUEST CHANGES, two findings), against `main` at `567c978`.
Both findings were checked against the code and reproduced on macOS arm64 (CPython 3.15). Scratch
directories lived under `/tmp` and are deleted.

| # | Finding | Classification | Origin |
|---|---|---|---|
| 1 | sdist omits `include/docling_pdf.h` and `include/docling_pdf.hpp` | **LEGITIMATE** (P1 stands) | introduced by 3c |
| 2 | closing a row-accessed `CellTable` keeps its page storage alive | **LEGITIMATE** (P2 stands) | introduced by 3c |

## Finding 1: headers missing from the sdist

**Code.** `MANIFEST.in` lists `app`, `cmake`, `src` and `tests`, never `include/`. `src/capi/docling_pdf.cpp:8`
and `src/python/native.cpp` include `<docling_pdf.h>` / `<docling_pdf.hpp>` from `include/`
(`CMakeLists.txt:316`, `target_include_directories(docling_pdf PUBLIC ... include)`). Since 3c.2 (`15d818e`)
`DOCLING_PDF_BUILD_C_API` defaults to ON (`CMakeLists.txt:312`) and `_native` links it, so every
setuptools build compiles those translation units. Before 3c the option was OFF and the omission was harmless:
the omission is old, the failure is introduced by 3c.

**Reproduction.**

- `uv build --sdist --out-dir /tmp/dpdf3cfix/sdist-old` from the tree: 980 entries, `src/capi/docling_pdf.cpp`
  is in, no `include/` entry at all.
- `uv build --wheel /tmp/.../docling_pdf-8.0.0.tar.gz` (build isolation, unpacked by uv into a temp dir
  under the scratch directory): after the full externals build (about 8 min),
  `src/capi/docling_pdf.cpp:8:10: fatal error: 'docling_pdf.h' file not found`, `build_wheel` exit status 1.

**Reach.** Wider than the review says: plain `uv build` (no flag), as `checks.yml:103` and `wheels.yml:31`
run it, builds the wheel *from the sdist*, so both CI steps fail too, besides any `pip install` from the
sdist. cibuildwheel builds from the checkout and is not affected. CI not run here (no push).

**Fix.** The reviewer's line, `recursive-include include *.h *.hpp`, is the smallest change. It does not touch
B13 (in-tree binaries in a local sdist), which stays in the backlog.

## Finding 2: a closed `CellTable` retains its page

**Code.** `cell_table::row()` (`src/python/native.cpp:204-213`) caches
`std::shared_ptr<const cell_columns>` in `cell_table::columns`; `cell_columns` holds eleven `dp::Column` /
`dp::TextColumn` objects (8 + 1 + 1 + 1, as the review counts), each co-owning the table handle and so the
page storage. `CellTable` inherits `close()` and `__exit__` from `handle_idioms<dp::Table>`
(`native.cpp:240-248`), whose lambdas call the non-virtual `dp::Table::close()`: the cache is never reset.
The cache is released only when the Python `CellTable` object itself is destroyed. Added in 3c.2 (`15d818e`).

**Reproduction** (native heap in use via `malloc_zone_statistics`, after `gc.collect()`; one page of
60 000 words; the parser, source, run, result and page are all dropped, only the named objects survive):

| Case | Closed `CellTable` still referenced | After `del` of the table |
|---|---|---|
| `t = page.cells(WORD); t.close()` (no row access) | 1.80 MB | 1.80 MB |
| `t[0]; t.close()` | **242.98 MB** | 1.80 MB |
| `t[0]; with t: pass` | **242.98 MB** | 1.80 MB |
| `row = t[0]; t.close()`, row kept | 242.98 MB (the row's own share, correct) | 1.81 MB |

(1.80 MB is process-wide cache common to all cases.) So `close()` does not release the page once a row was
taken, contradicting its docstring ("Releases this wrapper's reference") and plan §3 rule 2. Not a leak: the
storage goes with the wrapper. But code that keeps closed tables around (lists of results, caches) keeps
every page they came from.

**Fix.** As proposed: a `cell_table::close()` that calls the base `close()` and resets `columns`, bound as
`close` and `__exit__` on `CellTable`; rows already returned keep their own `shared_ptr`.

## Other review statements

Spot-checked, no disagreement: the column count, the inherited close path, the CI `uv build` lines. The
review's positive statements (ASan proof, GIL/lock ordering, MSVC export check, L57 O8) were not re-verified
here; they are not findings.
