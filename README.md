<!-- not-final: packaging | every repository link, image and badge below points at docling-project/docling-pdf on GitHub (renamed from docling-parse, L353); switch them to the docs site once its first deploy is checked (L379) -->
<p align="center">
  <a href="https://github.com/docling-project/docling-pdf">
    <img loading="lazy" alt="docling-pdf" src="https://github.com/docling-project/docling-pdf/raw/main/docs/assets/docling_pdf.png" width="30%"/>
  </a>
</p>

# docling-pdf

<!-- not-final: packaging | add the PyPI badges once 0.1.0 is on PyPI: [![PyPI version](https://img.shields.io/pypi/v/docling-pdf)](https://pypi.org/project/docling-pdf/) [![PyPI - Python Version](https://img.shields.io/pypi/pyversions/docling-pdf)](https://pypi.org/project/docling-pdf/) -->
[![arXiv](https://img.shields.io/badge/arXiv-2408.09869-b31b1b.svg)](https://arxiv.org/abs/2408.09869)
[![Platforms](https://img.shields.io/badge/platform-linux%20|%20macos%20|%20windows-blue)](https://github.com/docling-project/docling-pdf/blob/main/docs/getting_started/installation.md)
[![License MIT](https://img.shields.io/github/license/docling-project/docling-pdf)](https://github.com/docling-project/docling-pdf/blob/main/LICENSE)
[![LF AI & Data](https://img.shields.io/badge/LF%20AI%20%26%20Data-003778?logo=linuxfoundation&logoColor=fff&color=0094ff&labelColor=003778)](https://lfaidata.foundation/projects/)

docling-pdf is a standalone library and command-line tool for PDF files. It parses PDFs: the text, words, lines,
shapes and images of each page, each with its coordinates. It renders pages to images, and it edits PDFs. Its
biggest user is [Docling](https://github.com/docling-project/docling), the document conversion toolkit.

docling-pdf is the successor of docling-parse; the
[migration guide](https://github.com/docling-project/docling-pdf/blob/main/docs/migration/docling-parse.md)
shows how to move your code.

<p align="center">
  <img loading="lazy" alt="Part of a paper's first page as docling-pdf parses it: each text line, vector shape and image outlined, the rotated arXiv note at the margin included" src="https://github.com/docling-project/docling-pdf/raw/main/docs/assets/readme_page.png" width="100%"/>
</p>

## Features

- ⚡ **Very fast**: pages are parsed on worker threads, many documents at once.
- 🔤 **High-quality text extraction**: every character, word and line with its box, font, clip and visibility,
  rotated and right-to-left text included.
- 📐 **The rest of the page as well**: vector shapes, images, hyperlinks, annotations and form fields, each with
  its coordinates.
- 🖼️ **High-quality rendering**, of a whole page or a part of it, at any scale.
- ✏️ **Editing from Python**: assemble pages, draw text and images, fill forms, add bookmarks, links and
  annotations, encrypt; with a [pypdf-compatible](https://github.com/docling-project/docling-pdf/blob/main/docs/editing.md#migrate-from-pypdf)
  reader and writer for existing code.
- 🧵 **Thread-safe and multi-threaded**: pages, tables and images may be read and rendered from many threads at once.
- 🧩 **Usable today from Python, C, C++ and Rust**, and from the shell.
- ⚖️ **A permissive license**: MIT.

**Scope:** docling-pdf reads PDFs that contain text. It does no text recognition (OCR), so a scanned page gives no
text.

### What a page gives you

Text comes at three levels: characters, words and text lines. Each cell has its four corners in PDF points, so a
rotated word keeps its shape, and it carries its font, clip and whether it is visible.

<p align="center">
  <img loading="lazy" alt="The heading and first lines of an abstract, three times: each character outlined, each word outlined, each text line outlined" src="https://github.com/docling-project/docling-pdf/raw/main/docs/assets/readme_text_levels.png" width="100%"/>
</p>

The [concepts](https://github.com/docling-project/docling-pdf/blob/main/docs/concepts/index.md) explain the cell
kinds, coordinates, hidden and clipped text, and rendering.

## Install

### Python

<!-- not-final: packaging | 0.1.0 is not on PyPI yet: this line works once the first release is published; recheck then, with the platforms badge -->
```sh
pip install docling-pdf
```

`pip install "docling-pdf[pil]"` also installs Pillow, which `to_pil()` and the image import of `PdfEditor` need.

### C, C++ and Rust

<!-- not-final: packaging | the native install is shown as the source build; recheck at the 0.1.0 release whether the release archives (Q150) belong here, and again when the crates reach crates.io -->
docling-pdf is a native library at heart: its C and C++ interfaces need no Python at all. In a checkout of the
repository, CMake builds and installs it:

```sh
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF
cmake --build build-native --config Release --parallel
cmake --install build-native --config Release --prefix <prefix>
```

`find_package(DoclingPdf)` then gives `DoclingPdf::docling_pdf` (C) and `DoclingPdf::sdk` (C++). The Rust crates in
`rust/` link this library.

The [installation guide](https://github.com/docling-project/docling-pdf/blob/main/docs/getting_started/installation.md)
lists the platforms and the build's requirements, and covers the system libraries, Rust and the system fonts.

## Quick start

The examples open `report.pdf`, a three-page paper; coordinates are PDF points from the page's bottom-left corner.

### Python

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.all(doc)]):
        page = result.page
        print(f"--- page {page.number}")
        print(page.text())
```

Pages arrive in the order they finish, which can differ from the page order:
<!-- any-order -->
```text
--- page 3
6. Conclusions
...
--- page 1
Whitesides' Group: Writing a Paper**
...
--- page 2
Next, take each of these sections, and organize it on yet
...
```

<details>
<summary>The words of a page with their boxes, and a render</summary>

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]):
        page = result.page
        for word in page.cells(dp.CellKind.word_cells):
            print(f"{word.text:12} {word.x0:7.2f} {word.y0:7.2f} {word.x1:7.2f} {word.y1:7.2f}")
        page.render(2.0).to_pil().save("page-1.png")  # scale 2: 144 pixels per inch; needs docling-pdf[pil]
```

```text
Whitesides'    49.61  697.86  175.41  715.92
Group:        183.72  692.51  261.54  715.92
Writing       269.85  692.26  352.85  715.92
...
```

</details>

### C++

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

<details>
<summary>The words of a page, and a render</summary>

```cpp
#include <docling_pdf.hpp>
#include <iostream>

namespace dp = docling_pdf;

int main()
{
    dp::Parser parser;
    const dp::DocumentId doc = parser.load(dp::Source::from_file("report.pdf"));
    for (const dp::PageResult& result : parser.run({dp::PageRequest::pages(doc, {1}, {.renderable = true})})) {
        const dp::Page page = result.page();
        const dp::CellTable words = page.cells(dp::CellKind::word_cells);
        const dp::TextColumn text = words.text(); // keep the column: its rows borrow from it
        std::cout << text[0] << " at x0 = " << words.x0()[0] << '\n';
        const dp::Image image = page.render(2.0); // RGBA rows: image.pixels()
        std::cout << image.width() << " x " << image.height() << " pixels\n";
    }
}
```

</details>

### Rust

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

<details>
<summary>The words of a page, and a render</summary>

```rust
use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source};

fn main() -> docling_pdf::Result<()> {
    let parser = Parser::new(ParserOptions::default())?;
    let doc = parser.load(&Source::from_file("report.pdf", None)?)?;
    for result in parser.run(&[PageRequest::pages(doc, &[1]).renderable(true)])? {
        let page = result?.into_page()?;
        let words = page.cells(CellKind::WordCells)?;
        println!("{} at x0 = {}", words.text()?.get(0)?, words.x0()?.get(0).unwrap());
        let image = page.render(2.0)?; // RGBA rows: image.pixels()
        println!("{} x {} pixels", image.width(), image.height());
    }
    Ok(())
}
```

</details>

### Command line (experimental)

<!-- not-final: cli | the command line is experimental; recheck the commands and output when it is declared stable (1.0) -->
```console
$ docling-pdf text report.pdf --pages 1 | head -3
Whitesides' Group: Writing a Paper**
By George M. Whitesides*
1. What is a Scientific Paper?
```

<details>
<summary>Tables and renders</summary>

```console
$ docling-pdf table report.pdf --pages 1 --kind word_cells --fields text,x0,y0,x1,y1 | head -3
page_number	text	x0	y0	x1	y1
1	Whitesides'	49.6063	697.8629877999999	175.40953660000008	715.9202727999999
1	Group:	183.7183783600001	692.5080687999999	261.53905006000014	715.9202727999999
$ docling-pdf render report.pdf --scale 2 -o pages/
$ ls pages
report-1.png
report-2.png
report-3.png
```

</details>

## Documentation

The [documentation](https://github.com/docling-project/docling-pdf/blob/main/docs/index.md) has the quick start,
the concepts, a usage guide per language, the Python editing guide and the
[API specification](https://github.com/docling-project/docling-pdf/blob/main/docs/api/spec.md).

<!-- not-final: versioning | the 0.x note; recheck at each 0.x minor and at 1.0.0 -->
<!-- not-final: cli | "the command line is experimental"; recheck when it is declared stable (1.0) -->
**Stability:** docling-pdf is released as 0.x versions until 1.0. A patch release keeps the interface; a new minor
version may change it. The command line is experimental. See
[versions and stability](https://github.com/docling-project/docling-pdf/blob/main/docs/stability.md).

## Contributing

Please read [Contributing](https://github.com/docling-project/docling-pdf/blob/main/CONTRIBUTING.md).

## Citation

If you use docling-pdf in your projects, please consider citing the Docling technical report:

```bib
@techreport{Docling,
  author = {Docling Team},
  month = {8},
  title = {Docling Technical Report},
  url = {https://arxiv.org/abs/2408.09869},
  eprint = {2408.09869},
  doi = {10.48550/arXiv.2408.09869},
  version = {1.0.0},
  year = {2024}
}
```

## License

docling-pdf is under the [MIT license](https://github.com/docling-project/docling-pdf/blob/main/LICENSE); the
bundled libraries' licenses are [in the docs](https://github.com/docling-project/docling-pdf/blob/main/docs/licenses.md).

## LF AI & Data

Docling, and with it docling-pdf, is hosted as a project in the
[LF AI & Data Foundation](https://lfaidata.foundation/projects/).

### IBM ❤️ Open Source AI

The project was started by the AI for knowledge team at IBM Research Zurich.
