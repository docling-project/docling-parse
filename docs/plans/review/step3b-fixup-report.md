# Step 3b fix-up report

Decision L54 accepted option (b) of `step3b-external-review-validation.md`. The base was `45a575d`, with a
clean tree. One code commit, **`25347ee`**, followed by this report. Both are authored as the configured git
user with sign-off.

## Changes (`25347ee`, +95/−38 in 5 files)

| Finding | File | Change |
|---|---|---|
| F1 | `include/docling_pdf.hpp` | `Column`: `as_span() const&&`, `begin()/end() const&&` and, for `string_view`/`span` rows only (`requires borrows_rows`), `operator[]`/`at() const&&` are deleted. `Run::begin() &&` is deleted. The remaining overloads are `const&` (`&` for `Run`). |
| F1 | `tests/cpp/test_sdk_conformance.cpp` | New concept-based static asserts: no span, borrowed row or iterator from a temporary column or run; a scalar row or a borrow from an lvalue still works. `view_after_release` now also takes `px.as_span()`, `text[0]` and `shapes().x()[0]` from the retained columns, and reads them after every wrapper is released. |
| F1 | `docs/api/spec.md` §1.8 | The "Views" bullet says the column retains its owner. A new "Borrows" bullet says rows, `as_span()` and iterators borrow from the column object and cannot come from a temporary. |
| F1 | plan §3 rule 2 | One sentence: a C++ `std::span` or Rust `&[T]` borrows from a column view that retains the owner, and lives no longer than that view (§4, §9.2, §9.4). |
| F2 | `include/docling_pdf.hpp` | `detail::check(dpdf_status, dpdf_error_t* const& err = nullptr)`, with a one-line reason. The 12 call sites are unchanged. |
| F2 | `tests/c/c_consumer.c` | `expect_status` and `ok` take `dpdf_error_t**` (`ok` also accepts `NULL` for its two calls without an error). The 25 call sites pass `&err`, and the sequenced `parser_create` row also passes `&err`. |
| F2 | `tests/cpp/test_sdk_conformance.cpp` | New `message_case()`: `Parser({.threads = 0})` must throw `invalid_argument` with `what()` equal to `"threads must be >= 1"`. |

The first ctest run after the C change segfaulted in `c_consumer`: the two `ok(…, NULL, …)` calls
dereferenced NULL. The `errp ? *errp : NULL` guard fixed it before the commit.

## Verification (macOS arm64, L40)

| Check | Result |
|---|---|
| ctest, Python off with the C API (`/tmp/step3b1/build-native`, rebuilt) | **11/11** |
| ctest, Python on (`/tmp/step3b1/build-py`, rebuilt) | **19/19** |
| **ASan/UBSan** on macOS (`-fsanitize=address,undefined`, against the existing library; ASan intercepts its allocator): `c_consumer` (C99, `-Wpedantic -Werror`) | **49 rows, 0 failures**, no report |
| **ASan/UBSan** on macOS: `sdk_conformance`, including the new borrowed reads after release | **49 rows + closed, 0 failures**, no report |
| Header with `-Wall -Wextra -Wpedantic -Werror`, Apple clang and GCC 16 (syntax) | clean |
| `uv run pre-commit run --all-files` | all passed, no file changed |

The container was not needed, because macOS ASan started. No full pytest was run, since nothing on the
Python path changed.

## Bites (once each)

| Bite | Result |
|---|---|
| The new test against the old header (`git show 45a575d:include/docling_pdf.hpp`) | **does not compile**: 3 static asserts fail (`span_from_temporary<Column<uint8_t>>`, `row_from_temporary<TextColumn>`, `iterator_from_temporary<Column<double>>`) |
| Simulated reorder: a header copy passing `nullptr` in place of `err` at all 12 `check` sites, which is what x86-64 GCC copies | `message_case` fails: `got: docling-pdf error 20`, **1 failure**, rc 1 |
| The ASan read: a scratch copy where `px_span` comes from a column that dies before the read | `heap-use-after-free`, READ of size 1 in `run_row` at the span checksum, rc 134 |

## Not verified

- x86-64 GCC and MSVC execution. That proof comes from the first GitHub run (Q16) and the 3c MSVC build.
  On arm64 the message test passes even with the old code; it only bites through the simulation above.

The scratch files in `/tmp/step3b-fix/` were deleted.
