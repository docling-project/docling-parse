# Requirements for the README and the documentation

Agreed with the owner on 2026-12-11 (L313, L314). They replace the README parts of L209 (2), L21 and L290 (c)
and refine L291 (4). Any later README or docs change keeps to them.

## The README

**It is a front page, not the documentation.** About 150 to 250 lines. Everything deeper lives in the docs and is
linked.

**What it says, in this order:**

1. **What docling-pdf is.** A standalone library and command-line tool to parse PDFs (text, words, lines, shapes,
   images with their coordinates), render pages to images and edit PDFs. It may name Docling as its biggest user,
   but it does not read as a Docling part.
2. **That it is the successor of docling-parse.** One sentence, with a link to the migration guide in the docs.
   This is the only mention of the past.
3. **Its key features**, as a short list: very fast; high-quality text extraction and rendering; thread-safe and
   multi-threaded; a permissive license; usable today from Python, C, C++ and Rust. A comparison with the other
   popular PDF libraries (pymupdf, pypdfium2, ...) is in the docs as a table stub, not yet filled.
4. **Its scope in one line:** it reads PDFs that contain text; it does no text recognition (OCR), so a scanned
   page gives no text.
5. **Install**, Python first, and only what actually ships.
6. **The plainest, most idiomatic snippets**, in this order: Python, C++, Rust, the command line (marked
   experimental). Longer variants go in collapsed sections (closed by default). No C snippet in the README; C is in
   the docs.
7. **A link to the docs**, and one short stability note: 0.x versions, the command line is experimental.
8. **At the end:** contributing, the citation, the license, LF AI & Data (L21).

**What it must not say:**

- Nothing about what docling-pdf no longer is or has: no migration notes (the v6 → v7 and v7 → v8 sections go),
  no removed names, no "v8", no "new API" (it implies an old one), no "fork".
- No claim that is not true at the time: badges, platforms, Python versions and install routes must match what is
  built and shipped. Badges are fine when they are correct; badges that only show the build tools (uv, nanobind)
  go.
- Nothing copied that does not apply (for example Docling's "model licenses" line).

**Words:** "render pages to images" once, then "render". Plain language, short sentences, no tool acronyms.

**Examples:** every example in the README and the docs is run as written, and any output shown is pasted from the
real run (the lesson of L297).

**The README is also the PyPI page** (`pyproject.toml` `readme`): links and images use full addresses, and the
collapsed sections must show on PyPI.

## The documentation

Built with the same tool as Docling (Zensical, from `mkdocs.yml`, a `docs` dependency group). Not exhaustive yet:
reference pages may be stubs, but every part below exists.

- **Start page:** what docling-pdf is and a map of the docs.
- **Getting started:** installation (pip and the platforms with wheels, the native build and install with CMake,
  the system-library build, the Rust crates, the system fonts) and a quick start in each language.
- **Concepts, the same for every language:** documents, pages, requests and results; 1-based pages; coordinates and
  page boxes; the cell kinds; threads and cancelling; errors and status codes; memory and ownership; clipped text,
  hidden text and duplicate removal; rendering and fonts.
- **Usage, per language:** Python (the parser, and the existing editing guide with its pypdf section), C, C++,
  Rust; the command line (the guide that was in the README, marked experimental).
- **Migration from docling-parse:** Python only. The old-to-new map that was in the README goes here.
- **Reference:** the API specification (`docs/api/spec.md`) and one stub page per language and for the command
  line.
- **Versions and stability:** what 0.x promises, the experimental command line, what changes at 1.0.
- **Comparison:** a table stub against the other popular PDF libraries, not filled yet.
- **Benchmarks and quality:** the existing pages.
- **Licenses:** docling-pdf's and the bundled libraries'.
- **FAQ and troubleshooting:** for example missing fonts, scanned PDFs.
- **Developer guide:** setting up a developer machine per OS, the build options, the tests (Python, C++, Rust,
  conformance), pre-commit, the benchmark tools, the ABI rules, how a release is made.

The internal plans and reviews stay in `docs/plans/`, a folder apart from the user docs, and are not part of the
docs site.

## Marking what is not final

Some parts will change before 1.0: the command line, packaging and distribution, versioning. Every passage about
them in the README or the docs carries a marker that the rendered page does not show, so a later agent finds and
updates it:

```markdown
<!-- not-final: <topic> | <what to recheck, and when> -->
```

`<topic>` is `cli`, `packaging` or `versioning`. `grep -rn "not-final:" README.md docs` lists them all. Remove a
marker only when its topic is final.

## Follow-ups, not part of this round

- Evidence for every claim: each speed and quality claim linked to the benchmark pages with machine and date;
  the comparison table filled and checked.
