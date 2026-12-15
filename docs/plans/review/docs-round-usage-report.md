# Docs round: usage, concepts and migration pages (report)

Agent report for L313/L314: the usage, concept and migration pages of the new documentation, with every example
run. Nothing was committed or staged; the files are in the working tree.

## Pages written

| File | Content |
|---|---|
| `docs/getting_started/quickstart.md` | three tasks (text of every page, words of a page, render a page), each in tabs Python, C, C++, Rust, Command line, with the shared output |
| `docs/usage/index.md` | a map of the usage guides |
| `docs/usage/python.md` | the parser: load, requests and options, results, page text, cells and columns (NumPy), other tables, rendering, crop, eager render, images, parallel parsing, cancelling (also from another thread), errors, logging, memory and closing, a link to the editing guide |
| `docs/usage/c.md` | build and link from a checkout, the interface rules, a full parse program with page errors and cleanup, requests, columns, render (pointer to the quick start), edit, errors, threads, logging |
| `docs/usage/cpp.md` | build and link, parse, tables and columns, render (eager, crop, canvas), edit, errors (typed catches), cancelling from a thread, logging |
| `docs/usage/rust.md` | build and link (path dependency, `DOCLING_PDF_LIB_DIR`, a `build.rs` for the run-time path), parse, columns, render, edit, errors, cancelling with a `Canceller`, logging |
| `docs/usage/cli.md` | the README's command-line guide, moved and re-run on a new example file, marked experimental |
| `docs/concepts/index.md` | a map of the concept pages |
| `docs/concepts/documents-and-pages.md` | sources, parsers, documents; requests and their options; runs and results; 1-based pages; coordinates and page boxes (run example); cells and their fields; the other tables |
| `docs/concepts/text.md` | plain and layout text; the text clean-up and its options (run example); duplicate removal (run); clipped text (run); hidden text (run) |
| `docs/concepts/rendering.md` | renderable pages, scale and canvas, eager vs later, crops, images in a page, fonts (links `../getting_started/installation.md#system-fonts`) |
| `docs/concepts/threads-errors-memory.md` | parser options, who may call what, cancelling, which calls take time, errors, the status code table, page errors, memory and ownership per language, logging |
| `docs/migration/docling-parse.md` | "docling-parse 7.x → docling-pdf 0.1" (the README list rewritten and grouped), side by side old and new calls, the `SegmentedPdfPage` name table; no v6 → v7 section |

The README's deep Python topics (page request options, duplicate removal, clipped text, hidden text, parallel
parsing), its CLI section, its migration list and its `SegmentedPdfPage` table are all in these pages. The
README's "System fonts" section is left to the installation page (the other writer); `rendering.md` links to its
`#system-fonts` anchor, which must exist there.

Not-final markers (`grep -rn "not-final:" docs`): `cli` on the three command-line tabs of the quick start and the
top of `usage/cli.md`; `packaging` on how C, C++ and Rust users get the library (`usage/c.md`, `cpp.md`,
`rust.md`) and how the command is installed (`usage/cli.md`); `versioning` on the `--version` output
(`usage/cli.md`) and on "docling-pdf 0.1" in the migration page.

Checks on the pages: no local paths, host names, private names or e-mail addresses; no legacy talk outside the
migration page; every relative link resolves to a file of this round or one of the other writer's fixed paths,
and every anchor into my pages and the spec exists (a small slug checker; the docs site build itself was not run,
as the docs environment is the other writer's).

## How the examples were run

- **Library build.** `build/` reported `docling-pdf 0.1.0 (ABI 0)`, but its library has no install tree, so the
  documented commands were run as written into `/tmp/docs-round` (only the build folder differs):
  `cmake -B /tmp/docs-round/build -DDOCLING_PDF_BUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release`,
  `cmake --build /tmp/docs-round/build -j 12`, `cmake --install /tmp/docs-round/build --prefix /tmp/docs-round/prefix`:
  exit 0; `prefix/bin/docling-pdf --version` prints `docling-pdf 0.1.0 (ABI 0)`. The bundled dependencies came
  from the checkout's `externals/` cache, so a first build on a clean checkout takes longer than this one did.
- **A checker** (`/tmp/docs-round/examples/check_docs.py`, outside the repo) reads each page, runs every
  `python`, `c`, `cpp`, `rust` program and every `console` command, and compares the output with the `text`
  block shown after it (`...` matches any lines; `<!-- any-order -->` lets page sections come in any order).
  Each page runs in a fresh copy of a fixtures folder: `report.pdf` = `tests/data/cases/case_11.pdf` (three
  pages, an English paper), `locked.pdf` = `tests/conformance/encrypted.pdf` (password `secret`), `pw.txt`,
  `pdfs/a.pdf` = `pages.pdf`, `pdfs/b.pdf` = `editor.pdf`, `pdfs/2024/c.pdf` = `slice.pdf`, `content.pdf`,
  `visibility.pdf`, `damaged.pdf` = `damaged_page.pdf`, `rotated.pdf`, `offset.pdf` = `offset_crop.pdf`. Every
  output shown in the pages was pasted by the checker from a run.
- Python: the repo `.venv` (`docling_pdf 0.1.0`, editable), `.venv/bin/python <snippet>`; the CLI is
  `.venv/bin/docling-pdf`, run with bash.
- C: `cc -std=c99 -Wall -Wextra ... -I$PREFIX/include -L$PREFIX/lib -ldocling_pdf -Wl,-rpath,$PREFIX/lib`; C++:
  `c++ -std=c++20 -Wall -Wextra ...` (Apple clang 21). A compile warning counts as a failure; there were none.
- Rust: toolchain 1.100.1 from `~/.rustup`, a user crate under `/tmp/docs-round/examples/rust-quickstart`
  (path dependency on `rust/docling-pdf`, the `build.rs` shown in `usage/rust.md`, byte for byte),
  `DOCLING_PDF_LIB_DIR=$PREFIX/lib`, `CARGO_TARGET_DIR=/tmp/docs-round/cargo-target`, `cargo build`, then the
  binary in the work folder.
- **Result:** 67 of 67 examples pass (quick start 15, Python 17, C 3, C++ 6, Rust 6, CLI 10, concepts 5,
  migration 5), three full runs in a row. The rendered PNG of the Python quick start, the PAM file of the C/C++/Rust
  quick start (converted with ImageMagick) and the CLI's `render` PNG have identical pixels; the C edit example's
  output reads `rotation 90` on page 1.

## Bugs and findings

No code was changed.

1. **Log noise at the default level (pre-existing engine levels plus the 0.x default; owner decision).** The
   default log level is `error` (L60 A2), and the engine logs benign fallbacks at ERROR (for example
   `properties does not have key 'Ascender': falling back on the 'FontBBox'`, `src/parse/pdf_resources/page_font/base_font.h:245`, the
   same `LOG_S(ERROR)` as in 7.28.0). The plainest Python example on the README's former `report.pdf`
   (`case_03.pdf`) prints 6 such lines on stderr; 15 of the 18 `tests/data/cases` PDFs print some. 7.x hid
   them: its parsers defaulted to `loglevel="fatal"`. I chose `case_11.pdf`, which prints none, for the docs, and
   the migration page says how to get the quiet 7.x behaviour. To decide: the default level, or lowering those
   engine records to warning/info.
2. **CLI help says "Experimental in v1"** in every `--help` (introduced: wording older than the 0.x numbering,
   L312 kept output unchanged). Minor; the docs do not quote it.
3. **The README's `--do-remove-duplicate-cells=false` is wrong** (pre-existing README text): the CLI option is
   `--no-remove-duplicate-cells`. The new pages use the right one; the README rewrite must drop the old one.
4. **Rust programs need their own run-time path** (pre-existing design: `rust/docling-pdf/build.rs` adds the
   rpath for the crate's own tests only). A user binary built against `DOCLING_PDF_LIB_DIR` stops at start on
   macOS (`Library not loaded: @rpath/libdocling_pdf.dylib`); `cargo run` does not help. Documented with a
   `build.rs` workaround under a `packaging` marker; worth fixing in the packaging step.
5. **A page error's message shows the internal document key** (pre-existing, the family of B128):
   `Error decoding page 2 of 1: page references /Contents 7 0 R, ...` ("of 1" is the key, not the file). The
   password message `parsing of 1 from bytesio: invalid password` is B128 itself. The pages show them as they
   are.
6. **Python `Rect` has no `repr`** (introduced with the binding): `print(page.geometry.crop)` gives
   `<docling_pdf._native.Rect object at 0x...>`. Minor; the examples print the attributes.
7. Not bugs: a table does not take a slice (`words[0:5]` is a `TypeError`; the spec promises `t[i]` only); a
   release build with the local Rust toolchain warns that `rust-objcopy` cannot load `libLLVM.dylib` (the local
   toolchain, not the crate; debug builds were used).

## What could not be run

- Linux and Windows: the link lines and the Rust `build.rs` were run on macOS only. The Windows layout (the DLL
  and `pdf_resources` in `bin`) is stated from `CMakeLists.txt`, not run.
- The docling-parse 7.x snippets of the migration page (docling-parse is not installed); their names were checked
  against `git show 2c1d106:` (`README.md`, `docling_parse/pdf_parser.py`, `docling_parse/pdf_editor.py`,
  `app/pybind_parse.cpp`), nothing invented.
- `cmake --build` on a clean checkout without the `externals/` cache.
- The docs site build (Zensical): not run, the docs environment is the other writer's.

## Decisions for the owner

- Q: the default log level (finding 1): keep `error` and lower the engine's benign records, or default to
  `fatal` as 7.x did, or leave it.
- Q: add the example checker to the repo (for example `scripts/check_docs_examples.py`) so later doc changes are
  re-run the same way? Not added, as asked.
- The C++ and Rust quick-start renders write a PAM file (no image encoder in those bindings); the README may
  prefer to show only the render call and the size.

## Checked snippets for the README

All from `docs/getting_started/quickstart.md`, run as shown. The **short** variant is "Read the text of every
page"; the **long** variants are "Read the words of a page" and "Render a page". Pages arrive in the order they
finish (3, 1, 2 in these runs; the order can differ), while the CLI writes page order. The CLI snippets need the
not-final `cli` marker. There is no C snippet for the README (L313).

#### Read the text of every page: Python

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.all(doc)]):
        page = result.page
        print(f"--- page {page.number}")
        print(page.text())
```

#### Read the text of every page: C++

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::all(doc)})) {
        const dp::Page page = result.page();
        std::cout << "--- page " << page.number() << '\n' << page.text() << '\n';
    }
}
```

#### Read the text of every page: Rust

```rust
use docling_pdf::{PageRequest, Parser, ParserOptions, Source, TextMode};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    for result in parser.run(&[PageRequest::all(doc)])? {
        let page = result?.into_page()?;
        println!("--- page {}\n{}", page.number(), page.text(TextMode::Plain)?);
    }
    Ok(())
}
```

#### Read the text of every page: Command line

```console
$ docling-pdf text report.pdf | head -4
Whitesides' Group: Writing a Paper**
By George M. Whitesides*
1. What is a Scientific Paper?
A paper is an organized description of hypotheses, data and
```

Output of the programs (pasted from the run):

```text
--- page 3
6. Conclusions
In the outline, summarize the conclusions of the paper as a
...
--- page 1
Whitesides' Group: Writing a Paper**
By George M. Whitesides*
1. What is a Scientific Paper?
...
--- page 2
Next, take each of these sections, and organize it on yet
...
```

#### Read the words of a page: Python

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1])]):
        for word in result.page.cells(dp.CellKind.word_cells):
            print(f"{word.text:12} {word.x0:7.2f} {word.y0:7.2f} {word.x1:7.2f} {word.y1:7.2f}")
```

#### Read the words of a page: C++

```cpp
#include <docling_pdf.hpp>
#include <cstdio>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1})})) {
        const dp::CellTable words = result.page().cells(dp::CellKind::word_cells);
        const dp::TextColumn text = words.text();
        const dp::Column<double> x0 = words.x0(), y0 = words.y0(), x1 = words.x1(), y1 = words.y1();
        for (std::size_t i = 0; i < words.size(); ++i) {
            std::printf("%-12.*s %7.2f %7.2f %7.2f %7.2f\n", static_cast<int>(text[i].size()), text[i].data(),
                        x0[i], y0[i], x1[i], y1[i]);
        }
    }
}
```

#### Read the words of a page: Rust

```rust
use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    for result in parser.run(&[PageRequest::pages(doc, &[1])])? {
        let words = result?.into_page()?.cells(CellKind::WordCells)?;
        let (text, x0, y0, x1, y1) = (words.text()?, words.x0()?, words.y0()?, words.x1()?, words.y1()?);
        for i in 0..words.len() {
            let (a, b, c, d) = (x0.get(i).unwrap(), y0.get(i).unwrap(), x1.get(i).unwrap(), y1.get(i).unwrap());
            println!("{:12} {a:7.2} {b:7.2} {c:7.2} {d:7.2}", text.get(i)?);
        }
    }
    Ok(())
}
```

#### Read the words of a page: Command line

```console
$ docling-pdf table report.pdf --pages 1 --kind word_cells --fields text,x0,y0,x1,y1 | head -4
page_number	text	x0	y0	x1	y1
1	Whitesides'	49.6063	697.8629877999999	175.40953660000008	715.9202727999999
1	Group:	183.7183783600001	692.5080687999999	261.53905006000014	715.9202727999999
1	Writing	269.8478918200001	692.2590028	352.85162698	715.9202727999999
```

Output of the programs (pasted from the run):

```text
Whitesides'    49.61  697.86  175.41  715.92
Group:        183.72  692.51  261.54  715.92
Writing       269.85  692.26  352.85  715.92
a             361.25  697.99  373.71  710.22
Paper**       382.00  692.51  470.47  715.47
...
```

#### Render a page: Python

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]):
        image = result.page.render(2.0)
        image.to_pil().save("page-1.png")
        print(image.width, image.height)
```

#### Render a page: C++

```cpp
#include <docling_pdf.hpp>
#include <fstream>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1}, {.renderable = true})})) {
        const dp::Image image = result.page().render(2.0);
        const dp::Column<std::uint8_t> pixels = image.pixels();
        // A PAM file: a short header, then the RGBA rows.
        std::ofstream out("page-1.pam", std::ios::binary);
        out << "P7\nWIDTH " << image.width() << "\nHEIGHT " << image.height()
            << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
        out.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
        std::cout << image.width() << ' ' << image.height() << '\n';
    }
}
```

#### Render a page: Rust

```rust
use docling_pdf::{PageRequest, Parser, ParserOptions, Source};
use std::io::Write;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    for result in parser.run(&[PageRequest::pages(doc, &[1]).renderable(true)])? {
        let image = result?.into_page()?.render(2.0)?;
        // A PAM file: a short header, then the RGBA rows.
        let mut out = std::fs::File::create("page-1.pam")?;
        write!(out, "P7\nWIDTH {}\nHEIGHT {}\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
               image.width(), image.height())?;
        out.write_all(image.pixels())?;
        println!("{} {}", image.width(), image.height());
    }
    Ok(())
}
```

#### Render a page: Command line

```console
$ docling-pdf render report.pdf --pages 1 --scale 2 -o pages/
$ ls pages
report-1.png
```

Output of the programs (pasted from the run):

```text
1190 1588
```


## README

`README.md` is rewritten as the short front page, following `docs/plans/readme-requirements.md`: 247 lines.

**Snippets.** All run as written with the checker, output pasted from the run; program stderr is empty.

| Snippet | Result |
|---|---|
| Python, short (text of page 1) | ok |
| Python, details (words, render to `page-1.png`) | ok |
| C++, short | ok |
| C++, details (first word, its x0, render size) | ok |
| Rust, short | ok |
| Rust, details (first word, its x0, render size) | ok |
| CLI `docling-pdf text report.pdf --pages 1 \| head -3` | ok |
| CLI details (table, render, `ls pages`) | ok |

8/8 ok. `docs/usage/rust.md` rerun after the workaround edit: 6/6 ok.

**PyPI render.** `readme_renderer` renders the file without errors; 4 `<details>` and 4 `<summary>` survive,
comments are stripped, the two badge images remain. So the closed sections stay.

**Badges.**
- PyPI version and Python versions: dropped for now (only a placeholder on PyPI), kept inside a
  `not-final: packaging` comment for the release.
- uv and nanobind: dropped.
- Platforms (linux, macos, windows): kept; it matches `.github/workflows/wheels.yml` (manylinux x86_64/aarch64,
  macOS arm64, Windows amd64/arm64).
- License MIT: points at `docling-project/docling-parse` and its `LICENSE`.
- All links are full `github.com/docling-project/docling-parse/blob/main/...` URLs, with a `not-final: packaging`
  marker (repository name after the merge is open, L305; no docs site URL yet).

**Install.** The README shows only `pip install docling-pdf`, with a `not-final: packaging` marker that 0.1.0 is not
on PyPI yet, and links to the installation guide. Reason: the plan publishes 0.1.0 as `docling-pdf` on PyPI (L20,
L290), and the README holds no workaround hints. The line does not work today. What works today: `pip install .`
from a clean copy of `HEAD` into a fresh Python 3.13 venv built and installed `docling-pdf-0.1.0`; the README Python
snippet ran and `docling-pdf --version` printed `0.1.0 (ABI 0)`. That route is in the installation guide, marked as
a workaround.

**Workarounds marked** (each a `!!! warning "Workaround"` admonition with one sentence on why, plus a
`<!-- not-final: packaging | ... -->` marker next to it):
- `docs/getting_started/installation.md`: "0.1.0 is not on PyPI yet; install from a checkout".
- `docs/getting_started/installation.md`, Rust: the rpath through `RUSTFLAGS`.
- `docs/usage/rust.md`, Build and link: the `build.rs` that adds the rpath.

Looked at and not marked: the PAM files and `set_log_level(fatal)` in examples are plain usage; the Fedora font
advice (install the packages without `-vf-`) is a lasting limitation, not a workaround with a removal point.

**Other change.** `docs/editing/rendering.md:53` now links to `../getting_started/installation.md#system-fonts`
instead of the README.
