# Step 3b external review: validation

Review: `step3b-external-review-codex.md` (Codex, REQUEST CHANGES, two blocking findings), at `b8dd8b9`.
Validation only: the tree is unchanged apart from this file. The scratch programs lived in `/tmp/step3b-val/`,
built against the existing C API build `/tmp/step3b1/build-native/libdocling_pdf.dylib` (uninstrumented, at
`70269c2`, the last commit that touches `src/capi` or `include`), and were deleted afterwards.

| # | Finding | Classification | Origin | Fix now |
|---|---|---|---|---|
| 1 | SDK spans and rows can outlive their storage | **LEGITIMATE** (the review's "retain the owner in every span/row" route would be over-cautious; ref-qualified accessors are enough) | introduced by 3b | yes, option (b) |
| 2 | Error handling depends on argument evaluation order | **LEGITIMATE**, blocking: 7 of 49 C rows fail on the CI compiler | introduced by 3b | yes |

## Finding 1: borrowed views outlive their owner

### Claim versus code

`Column<T>` (`include/docling_pdf.hpp:209–286`) holds `owner_`, a retained reference to its table or image,
so the column itself is an owning view and behaves as rule 2 requires. Everything it hands out is borrowed
from that column and holds no owner of its own:

| Accessor | Returns | Borrows from |
|---|---|---|
| `Column<T>::as_span()` (`:276`) | `std::span<const T>` | the column's `owner_` |
| `TextColumn::operator[]`, `at()`, `iterator::operator*`/`[]` (`:228–229`, `:260–265`, traits `:151–159`) | `std::string_view` | the column's `owner_` |
| `SpanColumn<double>::operator[]`, `at()`, iterator (traits `:160–168`) | `std::span<const double>` | the column's `owner_` |
| `Column<T>::begin()`/`end()` (`:267–268`) | `iterator` holding `const Column*` (`:244`) | the column object itself, for **every** `T`, scalars included |
| `Run::begin()` (`:588`) | `Run::iterator` holding `Run*` (`:584`) | the run object |
| `PageResult::page()` (`:510`) | `const Page&` | the `PageResult` (ordinary C++ reference semantics, like `std::optional::value()`) |
| `Error::what()` (`:56`) | `const char*` | the `Error` (standard `std::exception` contract) |
| `Run::iterator::operator*`/`->` (`:572–573`) | `const PageResult&`/`*` | the iterator (standard input-iterator contract) |

Scalar `operator[]`/`at()` return by value and are safe. The last three rows are standard library semantics
and need no change.

The claim holds: when the column is a temporary, every borrowed result dangles at the end of the full
expression. `spec.md §1.8` (line 120) says that `TextColumn` and `SpanColumn` "(rows are `std::string_view` /
`std::span<const double>`) **retain their owner**", which the rows do not do; only the column does. The
ASan test `view_after_release` (`tests/cpp/test_sdk_conformance.cpp:368–389`) keeps whole columns, so it never
exercises a borrow from a temporary.

### Reproduction (macOS, Apple clang, `-fsanitize=address -O1`)

A scratch program takes the first page of `tests/conformance/slice.pdf` (renderable), keeps one borrowed view
past its full expression, calls `page.close()` and reads the view:

| Mode | Code | Result |
|---|---|---|
| `pixels` | `auto px = page.render(1.0).pixels().as_span();` | `heap-use-after-free`, READ of size 1; freed by `dpdf_image_release` |
| `text` | `std::string_view t = page.cells(word_cells).text()[0];` | `heap-use-after-free`, READ of size 1; freed by `pdflib::page_storage::~page_storage()` |
| `shape` | `std::span<const double> x = page.shapes().x()[0];` | `heap-use-after-free`, READ of size 8; freed by `page_item<3>::~page_item()` |
| `iter` | `auto it = page.cells(word_cells).r_x0().begin(); *it` | `stack-use-after-scope` in `Column<double>::operator[]` via `iterator::operator*`; a **scalar** column too, which the review did not name |
| `retained` (control) | `auto pixels = …pixels(); auto text = …text();`, then `pixels.as_span()`, `text[0]`, `page.close()`, read | clean, rc 0 |

No compiler warned on any of these. Neither clang `-Wall -Wextra` nor GCC 16 `-Wall -Wextra` did. With
`[[clang::lifetimebound]]` added to `as_span()` and `operator[]`, clang reports `-Wdangling` for the first
three modes, but not for `iter`.

### Options

**(a) Owning spans and rows.** Each `string_view` or span row becomes a type that holds a
`shared_ptr` plus the view, and `as_span()` returns an owning span type. This costs an atomic increment and
decrement per row read in hot loops. It also replaces the `std::span` that §4 and §9.2 name ("`std::span`
only for contiguous descriptors") with a custom type, and it costs roughly 40–60 lines plus test changes. It
is not needed for safety once (b) is in place.

**(b) Ref-qualified borrowing accessors (recommended).** Borrowing is only allowed from a column that is an
lvalue, which means the caller keeps it alive:

```cpp
static constexpr bool borrows_rows = not std::is_arithmetic_v<T>;
T operator[](std::int64_t i) const& { … }
T operator[](std::int64_t i) const&& requires borrows_rows = delete;   // scalars stay usable on temporaries
T at(std::int64_t i) const&& requires borrows_rows = delete;
T at(std::int64_t i) const& { … }
iterator begin() const& { … }   iterator begin() const&& = delete;    // the iterator points at the column
iterator end() const& { … }     iterator end() const&& = delete;
std::span<const T> as_span() const&& = delete;                          // borrowed: keep the column
std::span<const T> as_span() const& requires std::is_arithmetic_v<T> { … }
// Run:
iterator begin() & { … }        iterator begin() && = delete;
```

This adds no copies and no per-row cost, and leaves `std::span`/`std::string_view` exactly as §4/§9.2 say.
It matches the Rust plan as well: there, `&[T]` borrows from a live owning column view, the same model
enforced by the borrow checker. Checked on a scratch copy of the header:

- All four escapes above become compile errors, with both Apple clang and GCC 16: "call to deleted member
  function 'as_span'", "overload resolution selected deleted operator '[]'" (text and shape), and "deleted
  'begin'".
- These stay valid: a scalar row from a temporary (`page.cells(w).r_x0()[0]`), range-for over a temporary
  column or run (`for (std::string_view t : page.cells(w).text())`, `for (const PageResult& r :
  parser.run())`, because the range is bound to a named reference), and `std::ranges::max_element` on a
  retained column.
- `tests/cpp/test_sdk_conformance.cpp` still compiles with `-Wall -Wextra -Wpedantic -Werror` (clang and
  GCC 16).
- The `retained` mode is ASan-clean with the patched header.

The rest of the contract is documentation. `spec.md §1.8` should say: "rows (`std::string_view`,
`std::span`), `as_span()` and iterators borrow from the column and are valid while that column object lives;
they cannot be taken from a temporary column." Optionally, plan §3 rule 2 should say that in C++ the
exported owning view is `Column`, and spans taken from it are borrows of it, as in Rust.

**(c) Other options.** `[[clang::lifetimebound]]` only gives a warning, only in clang, and misses the
iterator case. It could be added on top of (b) but does not replace it. Returning `std::ranges::dangling`
from rvalue calls does the same as deletion, but with worse error messages.

### Tests for (b)

1. **Compile-time guard** in `test_sdk_conformance.cpp`, about 6 lines:
   ```cpp
   template<typename C> concept span_from_temp = requires { std::declval<C>().as_span(); };
   template<typename C> concept row_from_temp  = requires { std::declval<C>()[0]; };
   template<typename C> concept iter_from_temp = requires { std::declval<C>().begin(); };
   static_assert(not span_from_temp<dp::Column<std::uint8_t>> and span_from_temp<const dp::Column<std::uint8_t>&>);
   static_assert(not row_from_temp<dp::TextColumn> and not row_from_temp<dp::SpanColumn<double>>);
   static_assert(row_from_temp<dp::Column<double>>);
   static_assert(not iter_from_temp<dp::Column<double>> and not iter_from_temp<dp::Run>);
   ```
   **Bite (done):** the same asserts against today's header fail 3/3, in clang and GCC 16 alike.
2. **ASan runtime case:** extend `view_after_release` to take `px.as_span()`, `text[0]` and a shape row
   `shapes.x()[0]` from retained columns before the release, then read them after the release. A macOS ASan
   build of `sdk_conformance` against the existing library is enough proof (shown above; L40). **Bite (done):**
   a borrow whose owning column is gone before the read gives `heap-use-after-free` (modes `pixels`, `text`
   and `shape` above). In-tree that form no longer compiles, so test 1 is the regression guard for it.

## Finding 2: error detail depends on argument evaluation order

### The rule

C++ [expr.call]/7 (C++17 and later): "The initialization of a parameter, including every associated value
computation and side effect, is indeterminately sequenced with respect to that of any other parameter."
In C11 6.5.2.2p10 the order is unspecified too. The read of `err` and the body of `dpdf_*` are indeterminately
sequenced. So the behaviour is not undefined, but it is unspecified. In `detail::check(dpdf_x(…, &err), err)`
the by-value second parameter may copy `err` (still `nullptr`) before `dpdf_x` writes it.

### What today's compilers do

`check(native(&err), err)`, with `native` and `check` `noinline`:

| Compiler, target | Order |
|---|---|
| Apple clang 21, arm64, C and C++, `-O0`/`-O2` | `err` read after the call |
| GCC 16 (Homebrew), aarch64, C and C++, `-O0`/`-O2` | after |
| clang 20.1, x86-64 (Compiler Explorer, executed) | after |
| **GCC 13.3 x86-64** (the `ubuntu-24.04` default), C `-O0`/`-O2` and C++20 `-O2` (Compiler Explorer, executed) | **before: `NULL`** |
| GCC 14.2 x86-64, C `-O2` and C++20 `-O0` (executed) | **before: `NULL`** |
| MSVC x64/ARM64 | not checked: Compiler Explorer's MSVC did not compile; 3c, the first MSVC build |

The arm64 passes in 3b.1/3b.2, including the GCC 13.3 aarch64 container, are therefore real. But they say
nothing about the x86-64 CI job (`checks.yml` job on `ubuntu-24.04`, which builds and runs `c_consumer` and
`sdk_conformance`).

### Affected call sites

- **SDK:** all 12 `detail::check(dpdf_…(…, &err), err)` sites, at `:195, 202, 311, 435, 443, 453, 471, 481,
  615, 623, 632, 642`. `Run::next()` (`:550`) is already sequenced. Calls without `err` are unaffected. On
  GCC x86-64 every SDK error keeps the right category (`take_error` falls back to `status`), but loses its
  native message and page number, and the native `dpdf_error_t` leaks. Reproduced by simulation: a header
  copy passing `nullptr` in place of `err` turns `Parser({.threads = 0})`'s `what()` from "threads must be
  >= 1" into "docling-pdf error 20". `sdk_conformance` would still pass, because it only checks for a
  nonempty message (`:157`).
- **C consumer:** the 5 `expect_status(r, f(&err), err)` sites the review lists (`:308, 324, 345, 492, 542`),
  plus 20 `ok(r, f(&err), err, …)` sites the review did not list (`:229–232, 241, 276, 285, 316, 343–344,
  358–361, 386–390, 503, 509`). The `parser_create` row (`:330–334`) is already sequenced. On GCC x86-64, the
  7 expected-error rows through `expect_status` (`log_level`, `resources_dir` ×2, `load_error`, `bad_field`
  ×2, `render_unrenderable`) receive `NULL` and fail with "the error does not match the status". So
  **`c_consumer` fails 7 of 49 rows on the first GitHub run**. The `ok()` sites only lose the message and leak
  on failure paths.

### Recommended fix (smallest correct)

Read `err` inside the callee, which is sequenced after every argument, instead of copying it as an argument:

- **SDK, 1 line plus a comment:**
  `inline void check(dpdf_status status, dpdf_error_t* const& err = nullptr)`. This binds a reference and
  does no read during argument evaluation, so all 12 call sites stay as they are.
- **C consumer:** `expect_status` and `ok` take `dpdf_error_t** err` and read `*err`. The 25 call sites
  change `), err` to `), &err`, a mechanical edit.
- Verified on Compiler Explorer, GCC 13.3 x86-64, `-O0` and `-O2`: both forms read `err` after the call.

The review's form, `const auto s = dpdf_…(…, &err); detail::check(s, err);` at every site, is equally
correct but touches 37 sites instead of 1 + 25.

**Test:** in `test_sdk_conformance.cpp` (for example beside `closed_case`), assert that
`dp::Parser({.threads = 0})` throws an `Error` whose `what()` is exactly `"threads must be >= 1"`, with
category `invalid_argument`. **Bite (done):** the `nullptr` header copy gives "docling-pdf error 20" and the
check fails, while today's header passes on macOS. The C runner needs no new assertion: `expect_status`
already requires a non-NULL error with a nonempty message, which is exactly what fails on x86-64 GCC.

**Limitation:** on arm64 (macOS, the container) both tests pass even with the old code. Only an x86-64 GCC or
MSVC build bites on the real order. So the proof that the fix holds on the CI compiler is the first GitHub
run (Q16) or the 3c MSVC build. The Compiler Explorer runs above are the evidence until then.

## Missed by the review (no bug hunt, L42)

- `Column<T>::begin()` on a temporary dangles for **scalar** columns too (stack-use-after-scope), and so does
  `Run::begin()` on a temporary run. These are the same defect class, introduced by 3b, and covered by
  option (b) (4 lines).
- The 20 C `ok()` sites have the same evaluation-order bug (diagnostics and leaks only), covered by the same
  C fix.

## Fix now

| Item | Files | Size |
|---|---|---|
| F1 (b): ref-qualified `as_span`/`operator[]`/`at`/`begin`/`end` on `Column`, `begin` on `Run` | `include/docling_pdf.hpp` | about 12 lines |
| F1 contract: rows, spans and iterators borrow from the column | `docs/api/spec.md §1.8` (and optionally one sentence in plan §3 rule 2) | 2–3 lines |
| F1 tests: static asserts, plus borrowed reads after release in `view_after_release`; macOS ASan run once | `tests/cpp/test_sdk_conformance.cpp` | about 12 lines |
| F2 SDK: `check(dpdf_status, dpdf_error_t* const& err = nullptr)` with a one-line why-comment | `include/docling_pdf.hpp` | 2 lines |
| F2 C: `expect_status`/`ok` take `dpdf_error_t**`; 25 call sites `err` → `&err` | `tests/c/c_consumer.c` | about 6 lines plus a mechanical edit |
| F2 test: exact native message through the SDK | `tests/cpp/test_sdk_conformance.cpp` | about 6 lines |

Verification per L40: rebuild `c_consumer` and `sdk_conformance` in the Python-off build and run both, run
`sdk_conformance` under macOS ASan once, run pre-commit, and repeat the two bites. No full suite is needed,
because nothing in `src/` changes.
