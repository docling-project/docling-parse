//! Every row of tests/conformance/slice.tsv, then docinfo.tsv (L91 D1), then editor.tsv (4e.4),
//! then editor4f.tsv (4f.5), through the Rust crate (docs/api/spec.md §10), as
//! tests/c/c_consumer.c runs them through C. One test: the rows share process state (log level,
//! log callback, asset folder) and run in file order. An editor row reads its document through a
//! `PdfEditor` (its pages by `page(n)`, its info by `info()`), as
//! tests/cpp/test_sdk_conformance.cpp does.
//!
//! Rows that do not apply to Rust: `log_level 9`, `page_text … bad` and `page_boundary=trim` (a
//! `LogLevel`, `TextMode` or `PageBoundary` cannot hold the value: the C error cannot be reached).
//! `format=2` runs as `PixelFormat::Unrecognized(2)` (Q94).
//! C++'s `closed` check (no row) does not apply either: ownership makes a closed handle
//! unrepresentable. A table kind of the other owner (a page's `outline`, the document's `char`)
//! cannot be asked for through the typed calls either; such a row must expect `invalid_argument`.
//! editor4f.tsv inputs that Rust's types refuse, a `t+` token that is not UTF-8 as a `&str` and an
//! algorithm outside `EncryptionAlgorithm`, are refused here as `invalid_argument` and counted
//! (`inexpressible`); the row must expect `invalid_argument`. A row with a value-set token that
//! names no member of its enum (an unknown name, or `#n`, a number outside the set) runs in the C
//! and C++ runners only (L247 (1)): here it is counted and its result not compared (`member`).

use docling_pdf::{
    page_count, set_log_callback, set_log_level, set_resources_dir, AnnotationTable,
    AttachmentTable, CellKind, CellTable, ColorModel, Column, ContentMask, DecodeOptions,
    DocumentId, DocumentInfo, Element, Error, ErrorKind, Image, ImageFormat, ImageTable, InfoTable,
    LinkTable, LogLevel, NamedDestinationTable, OpenDestinationTable, OutlineTable, Page,
    PageBoundary, PageRequest, Parser, ParserOptions, PixelFormat, Rect, RenderConfig, Run,
    ScriptTable, ShapeLineOptions, ShapeTable, Source, SpanColumn, TextColumn, TextMode,
    TimingTable, WidgetTable,
};
use docling_pdf::{AppendOptions, EditorOptions, OverlayOptions, PdfEditor, PdfEditorPage};
use docling_pdf::{
    Colorspace, ObjectStreams, PageBox, PageLabelStyle, PageLayout, PageMode, PageSizeName,
    StandardFont,
};
use docling_pdf::{
    EncryptionAlgorithm, FieldChanges, OutlineChanges, OutlineItem, PageSize, Password, Picture,
    PERMIT_ALL,
};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Once};

struct Row {
    line: String, // file:line
    file: String,
    verb: String,
    args: Vec<String>,
    opts: Vec<(String, String)>, // decode and render options: the name=value args
    exp: Vec<String>,
    exp_raw: String,
    tol: f64,
    editor: bool, // a row of editor.tsv or editor4f.tsv: the document is read through a PdfEditor
}

impl Row {
    fn argn(&self, i: usize) -> f64 {
        self.args[i].parse().unwrap_or(f64::NAN)
    }
    fn argi(&self, i: usize) -> i32 {
        self.argn(i) as i32
    }
    fn expn(&self, i: usize) -> f64 {
        self.exp[i].parse().unwrap_or(f64::NAN)
    }
    fn want(&self) -> &str {
        self.exp.first().map_or("", String::as_str)
    }
}

/// A row failure: a message, from a check or an unexpected error.
struct Fail(String);

impl From<Error> for Fail {
    fn from(e: Error) -> Fail {
        Fail(format!("{:?}: {}", e.kind, e.message))
    }
}

type Check = Result<(), Fail>;

macro_rules! ensure {
    ($cond:expr, $($msg:tt)*) => {
        if !$cond {
            return Err(Fail(format!($($msg)*)));
        }
    };
}

fn conformance_dir() -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR")).join("../../tests/conformance")
}

fn asset_dir() -> PathBuf {
    std::env::var_os("DOCLING_PDF_RESOURCES")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            Path::new(env!("CARGO_MANIFEST_DIR")).join("../../docling_pdf/pdf_resources")
        })
}

/// Every test that touches the library calls this first: tests share one process, and the
/// first parser or editor loads the assets, after which the folder is refused (4f.5 F3).
fn setup() {
    static ONCE: Once = Once::new();
    ONCE.call_once(|| {
        set_log_level(LogLevel::Fatal).unwrap(); // first (L53)
        set_resources_dir(asset_dir()).unwrap();
    });
}

fn split(field: &str) -> Vec<String> {
    if field == "-" {
        return Vec::new();
    }
    field
        .split([' ', ','])
        .filter(|s| !s.is_empty())
        .map(String::from)
        .collect()
}

fn rows() -> Vec<Row> {
    let mut rows = Vec::new();
    for name in ["slice.tsv", "docinfo.tsv", "editor.tsv", "editor4f.tsv"] {
        read_rows(name, &mut rows);
    }
    rows
}

fn read_rows(name: &str, rows: &mut Vec<Row>) {
    let text = std::fs::read_to_string(conformance_dir().join(name)).expect(name);
    for (i, line) in text.lines().enumerate() {
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let f: Vec<&str> = line.split('\t').collect();
        assert_eq!(
            f.len(),
            5,
            "{name}:{}: expected 5 tab-separated fields",
            i + 1
        );
        let (opts, args): (Vec<String>, Vec<String>) =
            split(f[2]).into_iter().partition(|a| a.contains('='));
        rows.push(Row {
            line: format!("{name}:{}", i + 1),
            file: f[0].into(),
            verb: f[1].into(),
            args,
            opts: opts
                .iter()
                .map(|o| {
                    let (name, value) = o.split_once('=').unwrap();
                    (name.into(), value.into())
                })
                .collect(),
            exp: split(f[3]),
            exp_raw: f[3].into(),
            tol: split(f[4]).first().map_or(0.0, |t| t.parse().unwrap()),
            editor: name.starts_with("editor"),
        });
    }
}

fn kind_name(kind: ErrorKind) -> &'static str {
    match kind {
        ErrorKind::Password => "password",
        ErrorKind::Damaged => "damaged",
        ErrorKind::Unsupported => "unsupported",
        ErrorKind::Io => "io",
        ErrorKind::Unknown => "unknown",
        ErrorKind::OverLimit => "over_limit",
        ErrorKind::InvalidEdit => "invalid_edit",
        ErrorKind::StaleHandle => "stale_handle",
        ErrorKind::Write => "write",
        ErrorKind::InvalidArgument => "invalid_argument",
        ErrorKind::MissingContent => "missing_content",
        ErrorKind::Fatal => "fatal",
        _ => "internal",
    }
}

/// "ok" or the error's category; every error has a message, and only a password error says
/// whether a password was supplied.
fn status<T>(r: &Result<T, Error>) -> String {
    match r {
        Ok(_) => "ok".into(),
        Err(e) => {
            assert!(!e.message.is_empty(), "an error without a message");
            assert_eq!(
                e.password_supplied.is_some(),
                e.kind == ErrorKind::Password,
                "{e:?}"
            );
            kind_name(e.kind).into()
        }
    }
}

fn expect_status<T>(row: &Row, r: &Result<T, Error>) -> Check {
    let got = status(r);
    ensure!(got == row.want(), "status {got}, expected {}", row.want());
    Ok(())
}

/// An expected status name rather than a value.
fn is_status_name(s: &str) -> bool {
    matches!(
        s,
        "ok" | "invalid_argument" | "missing_content" | "stale_handle" | "internal"
    )
}

fn near(got: f64, want: f64, tol: f64) -> Check {
    if (got - want).abs() <= tol || (got.is_nan() && want.is_nan()) {
        Ok(()) // an expected nan matches NaN, as in C++
    } else {
        Err(Fail(format!("{got}, expected {want} +- {tol}")))
    }
}

fn path_of(row: &Row) -> PathBuf {
    conformance_dir().join(&row.file)
}

fn table_kind(name: &str) -> CellKind {
    match name {
        "char" => CellKind::CharCells,
        "word" => CellKind::WordCells,
        "line" => CellKind::LineCells,
        other => panic!("not a cell table: {other}"),
    }
}

/// The render options (4c.1): name=value args that go to a `RenderConfig`, not to the request.
const RENDER_OPTIONS: [&str; 19] = [
    "canvas_width",
    "canvas_height",
    "crop",
    "format",
    "render_text",
    "render_shapes",
    "render_shadings",
    "render_non_rect_clip_masks",
    "render_soft_masks",
    "min_stroke_width",
    "resolve_fonts",
    "use_embedded_fonts",
    "font_similarity_cutoff",
    "fit_glyph_bbox_to_target",
    "draw_text_bbox",
    "draw_text_basepoint",
    "display_widgets",
    "color_widgets",
    "glyph_bbox_cache_capacity",
];

fn has_render_options(row: &Row) -> bool {
    row.opts
        .iter()
        .any(|(name, _)| RENDER_OPTIONS.contains(&name.as_str()))
}

/// The row's render options, scale `args[scale_arg]` unless it is `-`; `None` for a value the
/// Rust types cannot hold. `crop` and `color_widgets` take `a:b:c:d`.
fn render_config(row: &Row, scale_arg: usize) -> Option<RenderConfig> {
    let mut c = RenderConfig::default();
    if row.args.get(scale_arg).is_some_and(|s| s != "-") {
        c.scale = Some(row.argn(scale_arg));
    }
    for (name, value) in &row.opts {
        if !RENDER_OPTIONS.contains(&name.as_str()) {
            continue;
        }
        let v: Vec<f64> = value.split(':').map(|x| x.parse().unwrap()).collect();
        let on = v[0] != 0.0;
        match name.as_str() {
            "canvas_width" => c.canvas_width = v[0] as i32,
            "canvas_height" => c.canvas_height = v[0] as i32,
            "crop" => {
                c.crop = Some(Rect {
                    x0: v[0],
                    y0: v[1],
                    x1: v[2],
                    y1: v[3],
                })
            }
            "format" if value == "1" => c.format = PixelFormat::Rgba8,
            "format" => c.format = PixelFormat::Unrecognized(value.parse().ok()?), // Q94: reaches the C check
            "render_text" => c.render_text = on,
            "render_shapes" => c.render_shapes = on,
            "render_shadings" => c.render_shadings = on,
            "render_non_rect_clip_masks" => c.render_non_rect_clip_masks = on,
            "render_soft_masks" => c.render_soft_masks = on,
            "min_stroke_width" => c.min_stroke_width = v[0],
            "resolve_fonts" => c.resolve_fonts = on,
            "use_embedded_fonts" => c.use_embedded_fonts = on,
            "font_similarity_cutoff" => c.font_similarity_cutoff = v[0],
            "glyph_bbox_cache_capacity" => c.glyph_bbox_cache_capacity = v[0] as i64,
            "fit_glyph_bbox_to_target" => c.fit_glyph_bbox_to_target = on,
            "draw_text_bbox" => c.draw_text_bbox = on,
            "draw_text_basepoint" => c.draw_text_basepoint = on,
            "display_widgets" => c.display_widgets = on,
            "color_widgets" => c.color_widgets = [v[0] as i32, v[1] as i32, v[2] as i32],
            _ => unreachable!("a render option without a field"),
        }
    }
    Some(c)
}

/// The parser option of a run row (5c part 1): it goes to `Parser::new`, not to the request.
const RELEASE_OPTION: &str = "release_native_memory_every_n_pages";

/// The row's decode options over `renderable`; `None` for a value the Rust types cannot hold.
fn options(row: &Row, renderable: bool) -> Option<DecodeOptions> {
    let mut o = DecodeOptions {
        renderable,
        ..DecodeOptions::default()
    };
    for (name, value) in &row.opts {
        let on = value != "0";
        match name.as_str() {
            _ if RENDER_OPTIONS.contains(&name.as_str())
                || EDITOR_OPTIONS.contains(&name.as_str())
                || name == RELEASE_OPTION => {}
            "keep_image_bytes" => o.keep_image_bytes = on,
            "renderable" => o.renderable = on,
            "keep_shapes" => o.keep_shapes = on,
            "keep_bitmaps" => o.keep_bitmaps = on,
            "keep_clips" => o.keep_clips = on,
            "keep_char_cells" => o.keep_char_cells = on,
            "create_word_cells" => o.create_word_cells = on,
            "create_line_cells" => o.create_line_cells = on,
            "keep_glyphs" => o.keep_glyphs = on,
            "char_normalization" => o.char_normalization = on,
            "apply_actual_text" => o.apply_actual_text = on,
            "detect_occluded_text" => o.detect_occluded_text = on,
            "remove_duplicate_cells" => o.remove_duplicate_cells = on,
            "page_boundary" => {
                o.page_boundary = match value.as_str() {
                    "crop" => PageBoundary::Crop,
                    "media" => PageBoundary::Media,
                    _ => return None,
                }
            }
            "min_visible_clip_extent" => o.min_visible_clip_extent = value.parse().unwrap(),
            // a cap below 0 is unrepresentable in Option<u32>
            "max_num_lines" => o.max_num_lines = Some(value.parse().ok()?),
            "max_num_bitmaps" => o.max_num_bitmaps = Some(value.parse().ok()?),
            other => panic!("{}: unknown option {other}", row.line),
        }
    }
    Some(o)
}

fn one_thread() -> ParserOptions {
    ParserOptions {
        threads: 1,
        max_pending_results: 1,
        ..ParserOptions::default()
    }
}

/// Reads a run to its end: the sorted page numbers (L62: no order is promised). Every result
/// must name `doc` (when given) and be a page whose number matches.
fn drain(run: &mut Run, doc: Option<DocumentId>) -> Result<Vec<i32>, Fail> {
    let mut pages = Vec::new();
    for result in run {
        let result = result?;
        ensure!(
            doc.map_or(true, |d| result.document() == d),
            "a page of another document"
        );
        let page = result.page().map_err(|e| Fail(e.message.clone()))?;
        ensure!(page.number() == result.page_number(), "page number");
        pages.push(result.page_number());
    }
    pages.sort_unstable();
    Ok(pages)
}

fn expect_pages(row: &Row, pages: &[i32], from: usize) -> Check {
    let want: Vec<i32> = row.exp[from..].iter().map(|e| e.parse().unwrap()).collect();
    ensure!(
        pages == want.as_slice(),
        "pages {pages:?}, expected {want:?}"
    );
    Ok(())
}

/// Requests from the args, split at "/": all | range a b | pages a b ...
fn requests(row: &Row, doc: DocumentId) -> Vec<PageRequest> {
    let options = options(row, false).unwrap();
    row.args
        .split(|a| a == "/")
        .map(|sel| match sel.first().map(String::as_str) {
            Some("range") => {
                PageRequest::range(doc, sel[1].parse().unwrap(), sel[2].parse().unwrap())
            }
            Some("pages") => PageRequest::pages(
                doc,
                &sel[1..]
                    .iter()
                    .map(|p| p.parse().unwrap())
                    .collect::<Vec<_>>(),
            ),
            _ => PageRequest::all(doc),
        })
        .map(|request| request.options(options))
        .collect()
}

/// One document, parsed to the end of its run, by page number; with its DocumentInfo when the
/// row reads a "doc" table. An editor row: every page by `page(n)`, the info by `info()`, and the
/// editor kept (for `editor_lifetime`).
struct Doc {
    editor: Option<PdfEditor>,
    info: Option<DocumentInfo>,
    total: i64,
    order: Vec<i32>,
    pages: BTreeMap<i32, Page>,
}

fn open_doc(
    row: &Row,
    threads: i32,
    renderable: bool,
    eager: Option<RenderConfig>,
) -> Result<Doc, Fail> {
    let wants_info = row.args.first().map(String::as_str) == Some("doc");
    if row.editor {
        // `eager` is refused on the editor route (b3): no editor row asks for it
        let editor = open_editor(row, editor_source(row)?.as_ref())?;
        let options = options(row, renderable).unwrap();
        let total = editor.page_count()?;
        let mut d = Doc {
            info: wants_info.then(|| editor.info()).transpose()?,
            editor: None,
            total: i64::from(total),
            order: (1..=total).collect(),
            pages: BTreeMap::new(),
        };
        for n in 1..=total {
            d.pages.insert(n, editor.page(n, options)?);
        }
        d.editor = Some(editor);
        return Ok(d);
    }
    let release = row.opts.iter().find(|(name, _)| name == RELEASE_OPTION);
    let parser = Parser::new(ParserOptions {
        threads,
        max_pending_results: 4,
        release_native_memory_every_n_pages: release.map_or(0, |(_, v)| v.parse().unwrap()),
    })?;
    let doc = parser.load(&Source::from_file(path_of(row), None)?)?;
    let info = wants_info.then(|| parser.document_info(doc)).transpose()?;
    let options = DecodeOptions {
        eager,
        ..options(row, renderable).unwrap()
    };
    let mut run = parser.run(&[PageRequest::all(doc).options(options)])?;
    let total = run.total();
    let mut d = Doc {
        editor: None,
        info,
        total,
        order: Vec::new(),
        pages: BTreeMap::new(),
    };
    for result in &mut run {
        let result = result?;
        ensure!(result.document() == doc, "unexpected document");
        let page = result.into_page()?;
        d.order.push(page.number());
        d.pages.insert(page.number(), page);
    }
    Ok(d) // the run, parser and source go here; the pages stay valid
}

fn page<'a>(row: &Row, d: &'a Doc) -> Result<&'a Page, Fail> {
    d.pages
        .get(&row.argi(0))
        .ok_or_else(|| Fail("no such page".into()))
}

fn cells(row: &Row, d: &Doc) -> Result<CellTable, Fail> {
    Ok(page(row, d)?.cells(table_kind(&row.args[1]))?)
}

/// Any table of a page or of a DocumentInfo, by its TSV name.
enum Table {
    Cells(CellTable),
    Shapes(ShapeTable),
    Images(ImageTable),
    Widgets(WidgetTable),
    Links(LinkTable),
    Annotations(AnnotationTable),
    Timings(TimingTable),
    Outline(OutlineTable),
    Info(InfoTable),
    NamedDestinations(NamedDestinationTable),
    OpenDestination(OpenDestinationTable),
    Attachments(AttachmentTable),
    Scripts(ScriptTable),
}

macro_rules! each {
    ($table:expr, $t:ident => $e:expr) => {
        match $table {
            Table::Cells($t) => $e,
            Table::Shapes($t) => $e,
            Table::Images($t) => $e,
            Table::Widgets($t) => $e,
            Table::Links($t) => $e,
            Table::Annotations($t) => $e,
            Table::Timings($t) => $e,
            Table::Outline($t) => $e,
            Table::Info($t) => $e,
            Table::NamedDestinations($t) => $e,
            Table::OpenDestination($t) => $e,
            Table::Attachments($t) => $e,
            Table::Scripts($t) => $e,
        }
    };
}

impl Table {
    fn len(&self) -> usize {
        each!(self, t => t.len())
    }
    fn column<T: Element>(&self, field: &str) -> Result<Column<T>, Error> {
        each!(self, t => t.column(field))
    }
    fn text_column(&self, field: &str) -> Result<TextColumn, Error> {
        each!(self, t => t.text_column(field))
    }
    fn span_column(&self, field: &str) -> Result<SpanColumn, Error> {
        each!(self, t => t.span_column(field))
    }
}

const INFO_TABLES: [&str; 6] = [
    "outline",
    "info",
    "named_destinations",
    "open_destination",
    "attachments",
    "scripts",
];

/// A page's DocumentInfo table or the reverse: the typed calls cannot ask for it.
fn other_owner(row: &Row) -> bool {
    (row.args[0] == "doc") != INFO_TABLES.contains(&row.args[1].as_str())
}

/// The table `args[1]` of page `args[0]`, or of the DocumentInfo for "doc"; the error is the
/// table's own (a status row).
fn table_of(row: &Row, d: &Doc) -> Result<Result<Table, Error>, Fail> {
    ensure!(!other_owner(row), "a table of the other owner");
    if let Some(info) = &d.info {
        return Ok(match row.args[1].as_str() {
            "outline" => info.outline().map(Table::Outline),
            "info" => info.info().map(Table::Info),
            "named_destinations" => info.named_destinations().map(Table::NamedDestinations),
            "open_destination" => info.open_destination().map(Table::OpenDestination),
            "attachments" => info.attachments().map(Table::Attachments),
            _ => info.scripts().map(Table::Scripts),
        });
    }
    let page = page(row, d)?;
    Ok(match row.args[1].as_str() {
        "shapes" => page.shapes().map(Table::Shapes),
        "images" => page.images().map(Table::Images),
        "widgets" => page.widgets().map(Table::Widgets),
        "hyperlinks" => page.hyperlinks().map(Table::Links),
        "annotations" => page.annotations().map(Table::Annotations),
        "timings" => page.timings().map(Table::Timings),
        kind => page.cells(table_kind(kind)).map(Table::Cells),
    })
}

fn table(row: &Row, d: &Doc) -> Result<Table, Fail> {
    Ok(table_of(row, d)??)
}

/// A scalar field of one row of any table, as f64.
fn scalar<T: Element + Into<f64>>(row: &Row, d: &Doc) -> Result<f64, Fail> {
    let col = table(row, d)?.column::<T>(&row.args[3])?;
    Ok(col
        .get(row.argi(2) as usize)
        .ok_or(Fail("row".into()))?
        .into())
}

/// The boxes of a box table, flattened; its columns must be contiguous.
fn boxes(table: &docling_pdf::BoxTable) -> Result<Vec<f64>, Fail> {
    let cols = [table.x0()?, table.y0()?, table.x1()?, table.y1()?];
    ensure!(
        cols.iter().all(Column::is_contiguous),
        "box columns not contiguous"
    );
    Ok((0..table.len())
        .flat_map(|i| cols.iter().map(move |c| c.get(i).unwrap()))
        .collect())
}

/// `info <what> [arg]`: a DocumentInfo scalar (4d.1, 4d.2), read after its parser and source
/// are gone; `encryption <password | ->` opens an encrypted document.
fn info_row(row: &Row) -> Check {
    let password = match row.args.get(1).map(String::as_str) {
        Some(p) if row.args[0] == "encryption" && p != "-" => Some(p),
        _ => None,
    };
    let what = row.args[0].as_str();
    let info = if row.editor {
        // the editor's info (4e.4), read after the editor and its source are gone
        let source = token_file(&path_of(row), password.or(editor_option(row, "password")))?;
        let editor = open_editor(row, Some(&source))?;
        let info = editor.info()?;
        drop((editor, source));
        info
    } else {
        let source = token_file(&path_of(row), password)?;
        let parser = Parser::new(one_thread())?;
        let doc = parser.load(&source)?;
        if what == "unknown_doc" {
            return expect_status(row, &parser.document_info(DocumentId(doc.0 + 1)));
        }
        if what == "call" {
            // L97: a failing section fails the call
            return expect_status(row, &parser.document_info(doc));
        }
        parser.document_info(doc)? // the parser and source go here
    };
    if what == "page_label" && is_status_name(row.want()) {
        return expect_status(row, &info.page_label(row.argi(1)));
    }
    let got = match what {
        "language" => info.language(),
        "marked" => Some(u8::from(info.marked()).to_string()),
        "version" => Some(format!("{} {}", info.pdf_version(), info.extension_level())),
        "encryption" => {
            let e = info.encryption();
            Some(format!(
                "{} {} {} {} {} {} {}",
                u8::from(e.encrypted),
                e.revision,
                e.version,
                e.permissions,
                e.stream_method.code(),
                e.string_method.code(),
                e.file_method.code()
            ))
        }
        "page_label" => Some(info.page_label(row.argi(1))?),
        "page_layout" => info.page_layout(),
        "page_mode" => info.page_mode(),
        "viewer_preferences" => info.viewer_preferences(),
        "xmp_text" | "structure_tree" => {
            // 4f.1: the byte count, then the first 48 bytes of the text (as the C runner); 5b.1 the same
            let text = if what == "xmp_text" {
                info.xmp_text()
            } else {
                info.structure_tree()
            };
            let got = text.map_or(b"absent".to_vec(), |t| {
                let mut got = format!("{} ", t.len()).into_bytes();
                got.extend_from_slice(&t.as_bytes()[..t.len().min(48)]);
                got
            });
            ensure!(
                got == row.exp_raw.as_bytes(),
                "got {}",
                String::from_utf8_lossy(&got)
            );
            return Ok(());
        }
        "xmp" => info.xmp().map(|b| {
            let hex: String = b.iter().take(4).map(|x| format!("{x:02x}")).collect();
            if b.len() >= 4 {
                format!("{} {hex}", b.len())
            } else {
                b.len().to_string()
            }
        }),
        other => return Err(Fail(format!("unknown info {other}"))),
    }
    .unwrap_or_else(|| "absent".into());
    ensure!(got == row.exp_raw, "got {got}");
    Ok(())
}

/// The verbs of the request/run contract (4a.2), on one parser with the row file loaded.
fn contract_row(row: &Row) -> Check {
    let source = Source::from_file(path_of(row), None)?;
    let parser = Parser::new(one_thread())?; // keeps a run running until the row consumes it
    let doc = match parser.load(&source) {
        // as tests/test_unit_damaged_pages.py: only the system-qpdf build sets the variable (L38)
        Err(e)
            if std::env::var("DOCLING_PDF_TEST_SYSTEM_QPDF").as_deref() == Ok("11")
                && e.message.contains("unable to find trailer dictionary") =>
        {
            println!(
                "{}: skipped, qpdf < 12 does not recover a file without a trailer",
                row.line
            );
            return Ok(());
        }
        doc => doc?,
    };
    let all = [PageRequest::all(doc)];
    match row.verb.as_str() {
        "select" => {
            let mut run = parser.run(&requests(row, doc))?;
            let total = run.total();
            expect_pages(row, &drain(&mut run, Some(doc))?, 0)?;
            ensure!(total == row.exp.len() as i64, "total {total}");
        }
        "select_error" | "overlap" => expect_status(row, &parser.run(&requests(row, doc)))?,
        "request_renderable" => {
            let (first, second) = (row.argi(0), row.argi(1));
            let run = parser.run(&[
                PageRequest::pages(doc, &[first]).renderable(true),
                PageRequest::pages(doc, &[second]),
            ])?;
            let mut seen = 0;
            for result in run {
                let result = result?;
                let which = if result.page_number() == first { 0 } else { 1 };
                let page = result.page().map_err(|e| Fail(e.message.clone()))?;
                ensure!(
                    page.is_renderable() == (which == 0),
                    "renderable is not the request's"
                );
                let got = status(&page.render(1.0));
                ensure!(
                    got == row.exp[which],
                    "render {got}, expected {}",
                    row.exp[which]
                );
                seen += 1;
            }
            ensure!(seen == 2, "{seen} results");
        }
        "second_run" => {
            let mut run = parser.run(&all)?;
            if row.args[0] == "running" {
                expect_status(row, &parser.run(&all))?;
            } else {
                drain(&mut run, Some(doc))?;
                let doc2 = parser.load(&source)?; // between runs
                let mut retry = parser.run(&[PageRequest::all(doc), PageRequest::all(doc2)])?;
                expect_pages(row, &drain(&mut retry, None)?, 0)?;
            }
        }
        "load_during_run" => {
            let _run = parser.run(&all)?;
            expect_status(row, &parser.load(&source))?;
        }
        "detached" => {
            // L62: a new run detaches the finished one; the old handle cannot touch the new run
            let mut old = parser.run(&all)?;
            let cancelled = row.args[0] == "next";
            if cancelled {
                old.cancel()?;
            }
            drain(&mut old, Some(doc))?;
            let mut run = parser.run(&all)?;
            match row.args[0].as_str() {
                "next" => ensure!(old.next().is_none(), "the old run's stored state"), // cancelled
                "cancel" => {
                    old.cancel()?;
                    old.cancel_document(doc)?;
                    old.canceller().cancel()?;
                }
                _ => drop(old), // cancels, then releases
            }
            expect_pages(row, &drain(&mut run, Some(doc))?, cancelled as usize)?;
        }
        "cancel_document" => {
            let doc2 = parser.load(&source)?;
            let mut run = parser.run(&[PageRequest::all(doc), PageRequest::all(doc2)])?;
            run.cancel_document(doc)?;
            run.canceller().cancel_document(doc)?; // repeated
            run.cancel_document(DocumentId(999))?; // unknown
            expect_pages(row, &drain(&mut run, Some(doc2))?, 0)?;
        }
        "cancel_run" => {
            // A4: a cancelled run ends quietly
            let mut run = parser.run(&all)?;
            run.cancel()?;
            run.canceller().cancel()?; // repeated
            ensure!(
                run.next().is_none() && run.next().is_none(),
                "a result after cancel"
            );
            run.cancel()?;
            ensure!(row.want() == "cancelled", "expected {}", row.want());
        }
        "unload" => {
            let mut run = parser.run(&all)?;
            if row.args[0] == "done" {
                drain(&mut run, Some(doc))?;
                expect_status(row, &parser.unload(doc))?;
                ensure!(
                    status(&parser.page_count(doc)) == "invalid_argument",
                    "the document is still loaded"
                );
            } else {
                expect_status(row, &parser.unload(doc))?;
                run.cancel()?;
                parser.unload(doc)?; // cancel, then unload
            }
        }
        "view_after_unload" => {
            let mut run = parser.run(&[PageRequest::pages(doc, &[row.argi(0)])])?;
            let taken = run
                .next()
                .ok_or_else(|| Fail("no page".into()))??
                .into_page()?;
            drain(&mut run, Some(doc))?;
            parser.unload(doc)?;
            let table = taken.cells(table_kind(&row.args[1]))?;
            near(
                table.column::<f64>(&row.args[2])?.get(0).unwrap(),
                row.expn(0),
                row.tol,
            )?;
            ensure!(table.text()?.get(0)? == row.exp[1], "text after unload");
        }
        "page_error" => {
            // the failing (last) page's request first; pages 1..n-1 must all arrive (L67 (3)); both
            // with the row's options, page 1 alone
            let n = row.argi(0);
            let (mut errors, mut healthy) = (0, Vec::new());
            let options = options(row, false).unwrap();
            let mut requests = vec![PageRequest::pages(doc, &[n]).options(options)];
            if n > 1 {
                requests.push(PageRequest::range(doc, 1, n - 1).options(options));
            }
            for result in parser.run(&requests)? {
                let result = result?;
                let Some(error) = result.error() else {
                    healthy.push(result.page_number());
                    continue;
                };
                errors += 1;
                ensure!(
                    result.page_number() == n && error.page_number == Some(n),
                    "page error page"
                );
                ensure!(
                    error.message.contains(&format!("page {n}")),
                    "message {}",
                    error.message
                );
                ensure!(kind_name(error.kind) == row.want(), "kind {:?}", error.kind);
                ensure!(result.page().is_err(), "page() of a failed page");
            }
            ensure!(errors == 1, "{errors} page errors");
            healthy.sort_unstable();
            ensure!(
                healthy == (1..n).collect::<Vec<_>>(),
                "healthy pages {healthy:?}"
            );
        }
        "info_after_unload" => {
            // document_info while a run is running (b2); its columns outlive the info, the unload,
            // the run, the parser and the source. Expected: row 0's title and page, the language.
            let mut run = parser.run(&all)?;
            let info = parser.document_info(doc)?;
            ensure!(
                info.language().as_deref() == Some(row.exp[2].as_str()),
                "language during the run"
            );
            let outline = info.outline()?;
            let (title, page) = (outline.title()?, outline.page()?);
            drop((info, outline));
            drain(&mut run, Some(doc))?;
            parser.unload(doc)?;
            ensure!(
                status(&parser.document_info(doc)) == "invalid_argument",
                "the document is still loaded"
            );
            drop((run, parser, source));
            ensure!(title.get(0)? == row.exp[0], "title after unload");
            near(
                f64::from(page.get(0).ok_or(Fail("row".into()))?),
                row.expn(1),
                0.0,
            )?;
        }
        other => return Err(Fail(format!("unknown verb {other}"))),
    }
    Ok(())
}

/// The editor options (4e.1): name=value args of editor.tsv for the editor, not the request.
/// edited=1: set_output_options after the open (edit mode); do=op:arg:… an edit after the open;
/// then=op:arg:… the `view` verb's edit after get_page.
const EDITOR_OPTIONS: [&str; 7] = [
    "strict",
    "read_only",
    "preserve_page_labels",
    "edited",
    "password",
    "do",
    "then",
];

fn editor_option<'a>(row: &'a Row, name: &str) -> Option<&'a str> {
    row.opts
        .iter()
        .find(|(n, _)| n == name)
        .map(|(_, v)| v.as_str())
}

fn editor_flag(row: &Row, name: &str, fallback: bool) -> bool {
    editor_option(row, name).map_or(fallback, |v| v != "0")
}

/// The row's source for its editor (its password, or `info encryption`'s); `None` for "-", an
/// empty document.
fn editor_source(row: &Row) -> Result<Option<Source>, Error> {
    if row.file == "-" {
        return Ok(None);
    }
    token_file(&path_of(row), editor_option(row, "password")).map(Some)
}

/// The row's editor on `source` (`None`: an empty document) with its editor options, then each
/// do= edit in order.
fn open_editor(row: &Row, source: Option<&Source>) -> Result<PdfEditor, Error> {
    let options = EditorOptions {
        strict: editor_flag(row, "strict", false),
        read_only: editor_flag(row, "read_only", false),
        preserve_page_labels: editor_flag(row, "preserve_page_labels", true),
    };
    let editor = match source {
        Some(source) => PdfEditor::open(source, options)?,
        None => PdfEditor::new(options)?,
    };
    if editor_flag(row, "edited", false) {
        editor.set_output_options(true, ObjectStreams::Preserve, false)?;
    }
    for (name, value) in &row.opts {
        if name == "do" {
            apply_edit(&editor, &tokens(value))?;
        }
    }
    Ok(editor)
}

fn tokens(value: &str) -> Vec<String> {
    value.split(':').map(String::from).collect()
}

/// Applies the edit tokens `e` (4e.2), as tests/c/c_consumer.c apply_edit (the ops and their
/// args); returns the number the edit returns (a page number, a count, remove_attachment 1 or
/// 0), else 0.
fn apply_edit(ed: &PdfEditor, e: &[String]) -> Result<i32, Error> {
    if OPS_4F.contains(&e[0].as_str()) && (e[0] != "set_xmp_metadata" || e[1].starts_with("x+")) {
        return apply_edit_4f(ed, e);
    }
    let a: Vec<f64> = e.iter().map(|t| t.parse().unwrap_or(f64::NAN)).collect();
    let n = |i: usize| a[i] as i32;
    let p = if e.len() > 1 { n(1) } else { 0 };
    let on = |i: usize| a[i] != 0.0;
    let source = |i: usize| Source::from_file(conformance_dir().join(&e[i]), None);
    let at = |i: usize| (e[i] != "-").then(|| n(i));
    // token i, None for "-" (Python's None); _ is a space
    let text = |i: usize| e.get(i).filter(|t| *t != "-").map(|t| t.replace('_', " "));
    // a source page view (4e.2c): "self", another editor (dropped at once: the view keeps it),
    // "!file" made stale by a blank page before page 1
    let view = |file: usize, page: usize| -> Result<PdfEditorPage, Error> {
        if e[file] == "self" {
            return ed.get_page(n(page));
        }
        let name = e[file].strip_prefix('!');
        let other = PdfEditor::open(
            &Source::from_file(conformance_dir().join(name.unwrap_or(&e[file])), None)?,
            EditorOptions::default(),
        )?;
        let v = other.get_page(n(page))?;
        if name.is_some() {
            other.insert_blank_page(1, 10.0, 10.0)?;
        }
        Ok(v)
    };
    let rect = |i: usize| Rect {
        x0: a[i],
        y0: a[i + 1],
        x1: a[i + 2],
        y1: a[i + 3],
    };
    match e[0].as_str() {
        "remove_page" => ed.remove_page(p, on(2), on(3))?,
        "move_page" => ed.move_page(p, n(2))?,
        "rotate_page" => ed.rotate_page(p, n(2))?,
        "set_page_rotation" => ed.set_page_rotation(p, n(2))?,
        "set_page_box" => ed.set_page_box(p, member(&e[2], &BOXES)?, rect(3))?,
        "scale_page" => ed.scale_page(p, a[2], a[3])?,
        "scale_page_to" => ed.scale_page_to(p, a[2], a[3])?,
        "transform_page" => ed.transform_page(p, [a[2], a[3], a[4], a[5], a[6], a[7]])?,
        "transfer_page_rotation_to_content" => ed.transfer_page_rotation_to_content(p)?,
        "duplicate_page" => return ed.duplicate_page(p, at(2))?.page_no(),
        "insert_blank_page" => {
            let before = match at(1) {
                Some(b) => b,
                None => ed.page_count()? + 1,
            };
            return ed.insert_blank_page(before, a[2], a[3])?.page_no();
        }
        "insert_page" => {
            let page = view(1, 2)?;
            let copy = match at(3) {
                Some(before) => ed.insert_page(&page, before)?,
                None => ed.add_page(&page)?,
            };
            return copy.page_no();
        }
        "draw_text" => ed.draw_text(
            p,
            &e[2].replace('_', " "),
            a[3],
            a[4],
            a[5],
            member(&e[6], &FONTS)?,
            [a[7], a[8], a[9]],
        )?,
        "append" => {
            let page_nos = (e.len() > 5).then(|| {
                if e[5] == "none" {
                    Vec::new()
                } else {
                    (5..e.len()).map(n).collect()
                }
            });
            let options = AppendOptions {
                page_nos,
                before_page_no: at(2),
                import_outline: on(3),
                outline_item: (e[4] != "-").then(|| e[4].clone()),
            };
            ed.append(&source(1)?, &options)?;
        }
        "overlay_page" => {
            let options = OverlayOptions {
                over: on(4),
                fit: on(5),
                crop: on(6),
                expand: on(7),
                ctm: (e.len() > 8).then(|| [a[8], a[9], a[10], a[11], a[12], a[13]]),
            };
            ed.overlay_page(p, &view(2, 3)?, &options)?;
        }
        "set_output_options" => {
            ed.set_output_options(on(1), member(&e[2], &OBJECT_STREAMS)?, on(3))?
        }
        "add_metadata" => {
            let pairs: Vec<(String, Option<String>)> = (1..e.len() - 1)
                .step_by(2)
                .map(|i| (text(i).unwrap(), text(i + 1)))
                .collect();
            let infos: Vec<(&str, Option<&str>)> = pairs
                .iter()
                .map(|(k, v)| (k.as_str(), v.as_deref()))
                .collect();
            ed.add_metadata(&infos)?;
        }
        "update_form_field_values" => {
            let pairs: Vec<(String, String)> = (2..e.len() - 1)
                .step_by(2)
                .map(|i| (text(i).unwrap(), text(i + 1).unwrap()))
                .collect();
            let fields: Vec<(&str, &str)> = pairs
                .iter()
                .map(|(k, v)| (k.as_str(), v.as_str()))
                .collect();
            return ed.update_form_field_values(&fields, on(1));
        }
        "set_xmp_metadata" => ed.set_xmp_metadata(text(1).as_deref().map(str::as_bytes))?,
        "set_page_layout" => ed.set_page_layout(members(text(1), &LAYOUTS)?)?,
        "set_page_mode" => ed.set_page_mode(members(text(1), &MODES)?)?,
        "set_open_destination" => ed.set_open_destination(at(1))?,
        "set_page_label" => {
            let style = members(text(3), &LABEL_STYLES)?;
            ed.set_page_label(p, n(2), style, text(4).as_deref(), at(5))?
        }
        "add_named_destination" => ed.add_named_destination(&text(1).unwrap(), n(2))?,
        "remove_outline_item" => ed.remove_outline_item(p)?,
        "move_outline_item" => ed.move_outline_item(p, at(2), at(3))?,
        "clear_outline" => ed.clear_outline()?,
        "set_need_appearances_writer" => ed.set_need_appearances_writer(on(1))?,
        "flatten_annotations" => ed.flatten_annotations()?,
        "remove_form_field" => ed.remove_form_field(&text(1).unwrap())?,
        "add_link" => ed.add_link(p, rect(2), n(6))?,
        "remove_annotations" => {
            let subtypes: Vec<String> = (1..e.len()).map(|i| text(i).unwrap()).collect();
            let subtypes: Vec<&str> = subtypes.iter().map(String::as_str).collect();
            return ed.remove_annotations(&subtypes);
        }
        "add_attachment" => {
            let data = text(2).unwrap_or_default();
            ed.add_attachment(
                &text(1).unwrap(),
                data.as_bytes(),
                text(3).as_deref(),
                text(4).as_deref(),
            )?
        }
        "remove_attachment" => return Ok(i32::from(ed.remove_attachment(&text(1).unwrap())?)),
        "add_js" => ed.add_js(&text(1).unwrap(), text(2).as_deref())?,
        "remove_javascript" => return ed.remove_javascript(),
        other => panic!("unknown edit {other}"),
    }
    Ok(0)
}

/// A password token (4f.1): `t+HEX` (text given by its UTF-8 bytes) or `x+HEX` (bytes); `None`
/// for plain text.
struct Token {
    text: bool,
    bytes: Vec<u8>,
}

fn password_token(t: &str) -> Option<Token> {
    let text = t.starts_with("t+");
    if !text && !t.starts_with("x+") {
        return None;
    }
    let bytes = (2..t.len().saturating_sub(1))
        .step_by(2)
        .map(|i| u8::from_str_radix(&t[i..i + 2], 16).unwrap())
        .collect();
    Some(Token { text, bytes })
}

/// Row inputs that Rust's types refuse (a `&str` that is not UTF-8, an algorithm outside the
/// enum): such a row must expect `invalid_argument`, as C's (Python's `TypeError`, 4f.4).
static INEXPRESSIBLE: AtomicUsize = AtomicUsize::new(0);

fn inexpressible(what: &str) -> Error {
    INEXPRESSIBLE.fetch_add(1, Ordering::Relaxed);
    Error {
        kind: ErrorKind::InvalidArgument,
        message: format!("{what}: Rust's types cannot hold it"),
        page_number: None,
        password_supplied: None,
    }
}

fn utf8(bytes: &[u8]) -> Result<&str, Error> {
    std::str::from_utf8(bytes).map_err(|_| inexpressible("text that is not UTF-8"))
}

impl Token {
    fn password(&self) -> Result<Password<'_>, Error> {
        Ok(if self.text {
            Password::Text(utf8(&self.bytes)?)
        } else {
            Password::Bytes(&self.bytes)
        })
    }
}

/// A source of `path` with the password token, if any, as C++'s token_source: plain text as
/// `Password::Text`, a `t+`/`x+` token as its kind.
fn token_file(path: &Path, token: Option<&str>) -> Result<Source, Error> {
    match token.and_then(password_token) {
        Some(t) => Source::from_file(path, Some(t.password()?)),
        None => Source::from_file(path, token.map(Password::Text)),
    }
}

fn token_bytes(data: &[u8], token: Option<&str>) -> Result<Source, Error> {
    match token.and_then(password_token) {
        Some(t) => Source::from_bytes(data, Some(t.password()?)),
        None => Source::from_bytes(data, token.map(Password::Text)),
    }
}

/// A JSON token (4f.2), as c_consumer.c json_token: ; is a comma, ~ a colon, _ a space.
fn json_token(t: &str) -> String {
    t.replace(';', ",").replace('~', ":").replace('_', " ")
}

/// The encryption algorithm of an engine name; `None` for a name outside the enum.
fn algorithm_of(name: &str) -> Option<EncryptionAlgorithm> {
    Some(match name {
        "RC4-40" => EncryptionAlgorithm::Rc4_40,
        "RC4-128" => EncryptionAlgorithm::Rc4_128,
        "AES-128" => EncryptionAlgorithm::Aes128,
        "AES-256-R5" => EncryptionAlgorithm::Aes256R5,
        "AES-256" => EncryptionAlgorithm::Aes256,
        _ => return None,
    })
}

/// The editor's value sets (Q84): a row names a member by the engine's name, as c_consumer.c's
/// tables.
const BOXES: [(&str, PageBox); 5] = [
    ("media", PageBox::Media),
    ("crop", PageBox::Crop),
    ("bleed", PageBox::Bleed),
    ("trim", PageBox::Trim),
    ("art", PageBox::Art),
];
const LAYOUTS: [(&str, PageLayout); 6] = [
    ("/SinglePage", PageLayout::SinglePage),
    ("/OneColumn", PageLayout::OneColumn),
    ("/TwoColumnLeft", PageLayout::TwoColumnLeft),
    ("/TwoColumnRight", PageLayout::TwoColumnRight),
    ("/TwoPageLeft", PageLayout::TwoPageLeft),
    ("/TwoPageRight", PageLayout::TwoPageRight),
];
const MODES: [(&str, PageMode); 6] = [
    ("/UseNone", PageMode::UseNone),
    ("/UseOutlines", PageMode::UseOutlines),
    ("/UseThumbs", PageMode::UseThumbs),
    ("/FullScreen", PageMode::FullScreen),
    ("/UseOC", PageMode::UseOc),
    ("/UseAttachments", PageMode::UseAttachments),
];
const LABEL_STYLES: [(&str, PageLabelStyle); 5] = [
    ("/D", PageLabelStyle::Decimal),
    ("/R", PageLabelStyle::RomanUpper),
    ("/r", PageLabelStyle::RomanLower),
    ("/A", PageLabelStyle::AlphaUpper),
    ("/a", PageLabelStyle::AlphaLower),
];
const OBJECT_STREAMS: [(&str, ObjectStreams); 3] = [
    ("preserve", ObjectStreams::Preserve),
    ("generate", ObjectStreams::Generate),
    ("disable", ObjectStreams::Disable),
];
/// Any case.
const PAGE_SIZES: [(&str, PageSizeName); 5] = [
    ("a3", PageSizeName::A3),
    ("a4", PageSizeName::A4),
    ("a5", PageSizeName::A5),
    ("letter", PageSizeName::Letter),
    ("legal", PageSizeName::Legal),
];
const COLORSPACES: [(&str, Colorspace); 3] = [
    ("gray", Colorspace::Gray),
    ("rgb", Colorspace::Rgb),
    ("cmyk", Colorspace::Cmyk),
];
const FONTS: [(&str, StandardFont); 12] = [
    ("Helvetica", StandardFont::Helvetica),
    ("Helvetica-Bold", StandardFont::HelveticaBold),
    ("Helvetica-Oblique", StandardFont::HelveticaOblique),
    ("Helvetica-BoldOblique", StandardFont::HelveticaBoldOblique),
    ("Times-Roman", StandardFont::TimesRoman),
    ("Times-Bold", StandardFont::TimesBold),
    ("Times-Italic", StandardFont::TimesItalic),
    ("Times-BoldItalic", StandardFont::TimesBoldItalic),
    ("Courier", StandardFont::Courier),
    ("Courier-Bold", StandardFont::CourierBold),
    ("Courier-Oblique", StandardFont::CourierOblique),
    ("Courier-BoldOblique", StandardFont::CourierBoldOblique),
];

/// Set by `member` for a token that names no member: the row is C and C++ only (L247 (1)).
static OUTSIDE_ENUM: AtomicBool = AtomicBool::new(false);

/// A value-set token as its member; an unknown name or `#n` marks the row C and C++ only.
fn member<T: Copy>(token: &str, set: &[(&str, T)]) -> Result<T, Error> {
    set.iter()
        .find(|(name, _)| *name == token)
        .map(|&(_, value)| value)
        .ok_or_else(|| {
            OUTSIDE_ENUM.store(true, Ordering::Relaxed);
            Error {
                kind: ErrorKind::InvalidArgument,
                message: format!("value-set token {token}: outside the enum"),
                page_number: None,
                password_supplied: None,
            }
        })
}

/// `member` of an optional token (`None`: Python's None).
fn members<T: Copy>(token: Option<String>, set: &[(&str, T)]) -> Result<Option<T>, Error> {
    token.map(|t| member(&t, set)).transpose()
}

/// A token as C++'s number (from_chars): 0 when it is not a number.
fn number(t: &str) -> f64 {
    t.parse().unwrap_or(0.0)
}

/// A '/'-separated list; empty for `None`.
fn list(token: Option<&str>) -> Vec<String> {
    token.map_or_else(Vec::new, |t| t.split('/').map(String::from).collect())
}

fn color(token: &str) -> [f64; 3] {
    let c = list(Some(token));
    [number(&c[0]), number(&c[1]), number(&c[2])]
}

/// A picture token's owned samples, as c_consumer.c picture_token:
/// w/h/colorspace/fill/jpeg/invert/alpha/dpix/dpiy/rotate.
struct PictureData {
    f: Vec<String>,
    data: Vec<u8>,
    alpha: Option<Vec<u8>>,
}

fn picture_data(token: &str) -> PictureData {
    let f = list(Some(token));
    let (w, h) = (number(&f[0]) as i32, number(&f[1]) as i32);
    let components = match f[2].as_str() {
        "gray" => 1,
        "cmyk" => 4,
        _ => 3,
    };
    let pixels = w.max(0) as usize * h.max(0) as usize;
    let size = if f[4] == "1" { 16 } else { pixels * components };
    let data = vec![number(&f[3]) as u8; size];
    let alpha = (f[6] != "-").then(|| vec![number(&f[6]) as u8; pixels]);
    PictureData { f, data, alpha }
}

impl PictureData {
    fn picture(&self) -> Result<Picture<'_>, Error> {
        let f = &self.f;
        Ok(Picture {
            width: number(&f[0]) as i32,
            height: number(&f[1]) as i32,
            colorspace: member(&f[2], &COLORSPACES)?,
            data: &self.data,
            is_jpeg: f[4] == "1",
            invert: f[5] == "1",
            alpha: self.alpha.as_deref(),
            dpi: (f[7] != "-").then(|| [number(&f[7]), number(&f[8])]),
            rotate: number(&f[9]) as i32,
        })
    }
}

/// A page size token: `w/h` in points, else a name; `None` for "-".
fn page_size_of(token: Option<&String>) -> Result<Option<PageSize>, Error> {
    let Some(t) = token.filter(|t| *t != "-") else {
        return Ok(None);
    };
    let parts = list(Some(t));
    Ok(Some(if parts.len() == 2 {
        PageSize::Points(number(&parts[0]), number(&parts[1]))
    } else {
        PageSize::Name(member(&t.to_ascii_lowercase(), &PAGE_SIZES)?)
    }))
}

/// The edit ops of 4f (`apply_edit_4f`).
const OPS_4F: [&str; 16] = [
    "set_xmp_metadata_text",
    "encrypt",
    "remove_encryption",
    "add_annotation",
    "set_viewer_preferences",
    "add_outline_item",
    "update_outline_item",
    "add_text_field",
    "add_checkbox",
    "add_choice_field",
    "add_radio_group",
    "add_signature_field",
    "update_form_field",
    "add_table_of_contents",
    "add_images",
    "set_xmp_metadata", // x+HEX only
];

/// The 4f edit ops (as tests/cpp/test_sdk_conformance.cpp apply_edit): "-" not given (or past the
/// end), "none" Python's None.
fn apply_edit_4f(ed: &PdfEditor, e: &[String]) -> Result<i32, Error> {
    let given = |i: usize| i < e.len() && e[i] != "-";
    let num = |i: usize| e.get(i).map_or(0.0, |t| number(t));
    let flag = |i: usize| num(i) != 0.0;
    let none = |i: usize| e[i] == "none";
    let p = num(1) as i32;
    let text = |i: usize| e.get(i).filter(|t| *t != "-").map(|t| t.replace('_', " "));
    let rect = |i: usize| Rect {
        x0: num(i),
        y0: num(i + 1),
        x1: num(i + 2),
        y1: num(i + 3),
    };
    let views = |pages: Vec<PdfEditorPage>| pages.first().map_or(Ok(0), |v| v.page_no());
    match e[0].as_str() {
        "set_xmp_metadata" => {
            ed.set_xmp_metadata(Some(&password_token(&e[1]).unwrap().bytes))?;
            Ok(0)
        }
        "set_xmp_metadata_text" => {
            match password_token(&e[1]) {
                Some(t) => ed.set_xmp_metadata_text(utf8(&t.bytes)?)?, // a token's bytes as text
                None => ed.set_xmp_metadata_text(&text(1).unwrap())?,
            }
            Ok(0)
        }
        "encrypt" => {
            let token = |i: usize| password_token(&e[i]);
            let (user, owner) = (token(2), token(3));
            let (user_text, owner_text) = (text(2).unwrap_or_default(), text(3));
            let user = match &user {
                Some(t) => t.password()?,
                None => Password::Text(&user_text),
            };
            let owner = match (&owner, &owner_text) {
                (Some(t), _) => Some(t.password()?),
                (None, Some(o)) => Some(Password::Text(o)),
                (None, None) => None,
            };
            let algorithm = algorithm_of(&e[1]).ok_or_else(|| inexpressible("an algorithm"))?;
            let permissions = if given(4) { num(4) as u32 } else { PERMIT_ALL };
            ed.encrypt(user, owner, algorithm, permissions)?;
            Ok(0)
        }
        "remove_encryption" => ed.remove_encryption().map(|()| 0),
        "add_annotation" => ed.add_annotation(p, &json_token(&e[2])).map(|_| 0),
        "set_viewer_preferences" => {
            let json = given(1).then(|| json_token(&e[1]));
            ed.set_viewer_preferences(json.as_deref()).map(|()| 0)
        }
        "add_outline_item" => {
            let item = OutlineItem {
                title: text(1).unwrap_or_default(),
                page_no: given(2).then(|| num(2) as i32),
                url: given(3).then(|| text(3).unwrap()),
                left: given(4).then(|| num(4)),
                top: given(5).then(|| num(5)),
                zoom: given(6).then(|| num(6)),
                color: given(7).then(|| color(&e[7])),
                bold: given(8) && flag(8),
                italic: given(9) && flag(9),
                is_open: !given(10) || flag(10),
            };
            ed.add_outline_item(&item, given(11).then(|| num(11) as i32))
        }
        "update_outline_item" => {
            let maybe = |i: usize| given(i).then(|| (!none(i)).then(|| num(i)));
            let changes = OutlineChanges {
                title: given(2).then(|| text(2).unwrap()),
                page_no: given(3).then(|| (!none(3)).then(|| num(3) as i32)),
                url: given(4).then(|| (!none(4)).then(|| text(4).unwrap())),
                left: maybe(5),
                top: maybe(6),
                zoom: maybe(7),
                color: given(8).then(|| (!none(8)).then(|| color(&e[8]))),
                bold: given(9).then(|| flag(9)),
                italic: given(10).then(|| flag(10)),
                is_open: given(11).then(|| flag(11)),
            };
            ed.update_outline_item(p, &changes).map(|()| 0)
        }
        "add_text_field" => ed
            .add_text_field(
                p,
                &text(2).unwrap(),
                rect(3),
                text(7).as_deref(),
                flag(8),
                if given(9) { num(9) } else { 12.0 },
                flag(10),
                flag(11),
                text(12).as_deref(),
            )
            .map(|()| 0),
        "add_checkbox" => ed
            .add_checkbox(
                p,
                &text(2).unwrap(),
                rect(3),
                flag(7),
                flag(8),
                flag(9),
                text(10).as_deref(),
            )
            .map(|()| 0),
        "add_choice_field" => {
            let options = list(text(7).as_deref());
            let options: Vec<&str> = options.iter().map(String::as_str).collect();
            ed.add_choice_field(
                p,
                &text(2).unwrap(),
                rect(3),
                &options,
                text(8).as_deref(),
                flag(9),
                if given(10) { num(10) } else { 12.0 },
                flag(11),
                flag(12),
                text(13).as_deref(),
            )
            .map(|()| 0)
        }
        "add_radio_group" => {
            let states = list(text(3).as_deref());
            let numbers = list(text(4).as_deref());
            let at = |k: usize| numbers.get(k).map_or(0.0, |n| number(n));
            let buttons: Vec<(&str, Rect)> = states
                .iter()
                .enumerate()
                .map(|(i, s)| {
                    let r = Rect {
                        x0: at(4 * i),
                        y0: at(4 * i + 1),
                        x1: at(4 * i + 2),
                        y1: at(4 * i + 3),
                    };
                    (s.as_str(), r)
                })
                .collect();
            ed.add_radio_group(
                p,
                &text(2).unwrap(),
                &buttons,
                text(5).as_deref(),
                flag(6),
                flag(7),
                text(8).as_deref(),
            )
            .map(|()| 0)
        }
        "add_signature_field" => ed
            .add_signature_field(p, &text(2).unwrap(), rect(3), flag(7), text(8).as_deref())
            .map(|()| 0),
        "update_form_field" => {
            let r = list(text(3).as_deref());
            let changes = FieldChanges {
                new_name: given(2).then(|| text(2).unwrap()),
                rect: given(3).then(|| Rect {
                    x0: number(&r[0]),
                    y0: number(&r[1]),
                    x1: number(&r[2]),
                    y1: number(&r[3]),
                }),
                read_only: given(4).then(|| flag(4)),
                required: given(5).then(|| flag(5)),
                tooltip: given(6).then(|| (!none(6)).then(|| text(6).unwrap())),
                options: given(7).then(|| list(text(7).as_deref())),
            };
            ed.update_form_field(&text(1).unwrap(), &changes)
                .map(|()| 0)
        }
        "add_table_of_contents" => views(ed.add_table_of_contents(
            if given(1) { p } else { 1 },
            &text(2).unwrap_or_else(|| "Contents".into()),
            match text(3) {
                Some(font) => member(&font, &FONTS)?,
                None => StandardFont::Helvetica,
            },
            if given(4) { num(4) } else { 11.0 },
            given(5).then(|| num(5) as i32),
            page_size_of(e.get(6))?,
        )?),
        "add_images" => {
            let data: Vec<PictureData> = e.iter().skip(5).map(|t| picture_data(t)).collect();
            let pictures = data
                .iter()
                .map(PictureData::picture)
                .collect::<Result<Vec<Picture>, Error>>()?;
            views(ed.add_images(
                &pictures,
                given(1).then_some(p),
                page_size_of(e.get(2))?,
                if given(3) { num(3) } else { 0.0 },
                given(4).then(|| num(4)),
            )?)
        }
        other => unreachable!("{other}"),
    }
}

/// The verbs of editor.tsv that need the editor itself (tests/c/c_consumer.c editor_row); `None`
/// for any other verb.
fn editor_row(row: &Row) -> Option<Check> {
    let check = match row.verb.as_str() {
        "editor_open" => editor_open_row(row),
        "editor_empty" => editor_empty_row(row),
        "editor_page" => (|| {
            let editor = open_editor(row, editor_source(row)?.as_ref())?;
            let mut options = options(row, false).unwrap();
            if row.args.get(1).map(String::as_str) == Some("eager") {
                options.eager = Some(RenderConfig {
                    scale: Some(1.0),
                    ..RenderConfig::default()
                });
            }
            expect_status(row, &editor.page(row.argi(0), options))
        })(),
        "edit" => edit_row(row),
        "read" => read_row(row),
        "view" => view_row(row),
        "is_modified" => (|| {
            let editor = open_editor(row, editor_source(row)?.as_ref())?;
            near(f64::from(u8::from(editor.is_modified())), row.expn(0), 0.0)
        })(),
        "output" => output_row(row),
        "raw" => raw_row(row),
        "editor_lifetime" => editor_lifetime_row(row),
        "annotate" => annotate_row(row),
        "reopen" => reopen_row(row),
        "write_path" => write_path_row(row),
        "digest" => digest_row(row),
        _ => return None,
    };
    Some(check)
}

fn editor_open_row(row: &Row) -> Check {
    let result = editor_source(row).and_then(|s| open_editor(row, s.as_ref()));
    expect_status(row, &result)?;
    if let Err(e) = &result {
        if e.kind == ErrorKind::Password {
            let supplied = editor_option(row, "password").is_some();
            ensure!(e.password_supplied == Some(supplied), "password_supplied");
        }
    }
    Ok(())
}

/// page count, is_modified, the page count of to_bytes; strict and read_only are refused
fn editor_empty_row(row: &Row) -> Check {
    let editor = PdfEditor::new(EditorOptions {
        preserve_page_labels: editor_flag(row, "preserve_page_labels", true),
        ..EditorOptions::default()
    })?;
    let written = editor.to_bytes()?;
    near(f64::from(editor.page_count()?), row.expn(0), 0.0)?;
    near(f64::from(u8::from(editor.is_modified())), row.expn(1), 0.0)?;
    let reread = page_count(&Source::from_bytes(&written, None)?)?;
    near(f64::from(reread), row.expn(2), 0.0)?;
    for refused in [
        EditorOptions {
            strict: true,
            ..EditorOptions::default()
        },
        EditorOptions {
            read_only: true,
            ..EditorOptions::default()
        },
    ] {
        ensure!(
            status(&PdfEditor::new(refused)) == "invalid_argument",
            "an empty document with {refused:?}"
        );
    }
    Ok(())
}

/// the status, is_modified, then `unchanged` (scoping §3.6 (a): the written bytes and the page
/// count equal a second editor's without the edit) or the returned number
fn edit_row(row: &Row) -> Check {
    let source = editor_source(row)?;
    let editor = open_editor(row, source.as_ref())?;
    let result = apply_edit(&editor, &row.args);
    expect_status(row, &result)?;
    near(f64::from(u8::from(editor.is_modified())), row.expn(1), 0.0)?;
    match row.exp.get(2).map(String::as_str) {
        Some("unchanged") => {
            let fresh = open_editor(row, source.as_ref())?;
            // without /ID, which differs once a second passes between the writes (4f.5 F1)
            ensure!(
                without_id(&editor.to_bytes()?) == without_id(&fresh.to_bytes()?)
                    && editor.page_count()? == fresh.page_count()?,
                "a refused edit changed the document"
            );
        }
        Some(_) => near(f64::from(result?), row.expn(2), 0.0)?,
        None => {}
    }
    Ok(())
}

/// a substring of the text, 0 or 1, the page numbers, or a status
fn read_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    let what = row.args[0].as_str();
    let flag = |b: Result<bool, Error>| b.map(|b| u8::from(b).to_string());
    let got = match what {
        "get_fields" => editor.get_fields(),
        "get_attachment" => editor
            .get_attachment(&row.args[1])
            .map(|d| String::from_utf8_lossy(&d).into_owned()),
        "get_pages_showing_field" => {
            editor
                .get_pages_showing_field(&row.args[1])
                .and_then(|pages| {
                    drop(editor); // the views keep it
                    let numbers = pages
                        .iter()
                        .map(|p| p.page_no().map(|n| n.to_string()))
                        .collect::<Result<Vec<_>, Error>>()?;
                    Ok(numbers.join(" "))
                })
        }
        "has_form" => flag(editor.has_form()),
        "has_xfa" => flag(editor.has_xfa()),
        _ => flag(editor.has_form_on_page(row.argi(1))),
    };
    if is_status_name(row.want()) {
        return expect_status(row, &got);
    }
    let got = got?;
    let whole = what.starts_with("has_") || what == "get_pages_showing_field";
    ensure!(
        if whole {
            got == row.exp_raw
        } else {
            got.contains(&row.exp_raw)
        },
        "{got}"
    );
    Ok(())
}

/// get_page(p), then the then= edit, then (except for get_page_no) the editor goes and the view
/// is read
fn view_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    let what = row.args[1].as_str();
    let view = match editor.get_page(row.argi(0)) {
        Ok(view) => view,
        Err(e) => return expect_status(row, &Err::<(), _>(e)), // get_page itself refused
    };
    if let Some(then) = editor_option(row, "then") {
        apply_edit(&editor, &tokens(then))?;
    }
    let editor = matches!(what, "get_page_no" | "get_page_no_other").then_some(editor); // else dropped: the view retains it
    let rect = |r: Rect| vec![r.x0, r.y0, r.x1, r.y1];
    let got: Result<Vec<f64>, Error> = match what {
        "get_page_no" => editor
            .unwrap()
            .get_page_no(&view)
            .map(|n| vec![f64::from(n)]),
        "get_page_no_other" => {
            let other = open_editor(row, editor_source(row)?.as_ref())?;
            other.get_page_no(&view).map(|n| vec![f64::from(n)])
        }
        "page_no" => view.page_no().map(|n| vec![f64::from(n)]),
        "rotation" => view.rotation().map(|n| vec![f64::from(n)]),
        "user_unit" => view.user_unit().map(|u| vec![u]),
        "annotations" => {
            let json = view.annotations();
            if is_status_name(row.want()) {
                return expect_status(row, &json);
            }
            let json = json?;
            ensure!(json.contains(&row.exp_raw), "{json}");
            return Ok(());
        }
        _ => match row.args[2].as_str() {
            "media" => view.mediabox().map(rect),
            "crop" => view.cropbox().map(rect),
            "bleed" => view.bleedbox().map(rect),
            "trim" => view.trimbox().map(rect),
            "art" => view.artbox().map(rect),
            _ => {
                // does not apply: the typed calls cannot ask for another box (C's invalid_argument)
                ensure!(row.want() == "invalid_argument", "expected {}", row.want());
                return Ok(());
            }
        },
    };
    if is_status_name(row.want()) {
        return expect_status(row, &got);
    }
    let got = got?;
    ensure!(got.len() == row.exp.len(), "{got:?}");
    for (i, x) in got.iter().enumerate() {
        near(*x, row.expn(i), row.tol)?;
    }
    Ok(())
}

/// pages, has_password, file | rewritten; source() shares the bytes (the input's, or to_bytes's)
fn output_row(row: &Row) -> Check {
    let input = editor_source(row)?;
    let editor = open_editor(row, input.as_ref())?;
    let file = std::fs::read(path_of(row)).unwrap_or_default();
    let origin = |b: &[u8]| {
        if b == file.as_slice() {
            "file"
        } else {
            "rewritten"
        }
    };
    let got = if row.args[0] == "to_bytes" {
        let written = editor.to_bytes()?;
        // 4f.1: encrypted bytes need the output password, which the editor's source() has
        let (n, needs_password) = match page_count(&Source::from_bytes(&written, None)?) {
            Err(e) if e.kind == ErrorKind::Password => (page_count(&editor.source()?)?, 1),
            n => (n?, 0),
        };
        format!("{n} {needs_password} {}", origin(&written))
    } else {
        let out = editor.source()?;
        let bytes = out.bytes();
        // does the output need a password? (the source's password is not public)
        let needs_password = status(&page_count(&Source::from_bytes(bytes, None)?)) == "password";
        let written;
        let shared = if editor.is_modified() {
            written = editor.to_bytes()?;
            &written[..]
        } else {
            input.as_ref().unwrap().bytes()
        };
        ensure!(
            shared.as_ptr() == bytes.as_ptr() && shared.len() == bytes.len(),
            "source() copies the bytes"
        );
        format!(
            "{} {} {}",
            page_count(&out)?,
            u8::from(needs_password),
            origin(bytes)
        )
    };
    ensure!(got == row.exp_raw, "{got}");
    Ok(())
}

/// `annotate p json`: add_annotation's created annotation, a substring, or a status (4f.2)
fn annotate_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    let got = editor.add_annotation(row.argi(0), &json_token(&row.args[1]));
    if is_status_name(row.want()) {
        return expect_status(row, &got);
    }
    let got = got?;
    ensure!(got.contains(&row.exp_raw), "{got}");
    Ok(())
}

/// `reopen open|append token`: to_bytes() as a new source with the password token ("-": none),
/// opened by an editor (ok, pages, /R, /P) or appended to an empty editor (ok, pages) (4f.1)
fn reopen_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    let written = editor.to_bytes()?;
    let token = (row.args[1] != "-").then_some(row.args[1].as_str());
    let got = (|| -> Result<String, Error> {
        let again = token_bytes(&written, token)?;
        if row.args[0] == "parse" {
            // 5c: the page count and a parser load
            let pages = page_count(&again)?;
            Parser::new(one_thread())?.load(&again)?;
            Ok(format!("ok {pages}"))
        } else if row.args[0] == "open" {
            let other = PdfEditor::open(&again, EditorOptions::default())?;
            let e = other.info()?.encryption();
            Ok(format!(
                "ok {} {} {}",
                other.page_count()?,
                e.revision,
                e.permissions
            ))
        } else {
            let other = PdfEditor::new(EditorOptions::default())?;
            other.append(&again, &AppendOptions::default())?;
            Ok(format!("ok {}", other.page_count()?))
        }
    })()
    .unwrap_or_else(|e| status(&Err::<(), _>(e)));
    ensure!(got == row.exp_raw, "{got}");
    Ok(())
}

/// `write_path target token` (4f.3): write_to_path to a target in a new folder (new, replace:
/// over a file; dir, missing, empty: refused), then the file read back with the password token
/// (ok, pages), or the status; no temporary file is left in the folder
fn write_path_row(row: &Row) -> Check {
    let dir = std::env::temp_dir().join(format!("dpdf-write-row-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let file = dir.join("out.pdf");
    let target = match row.args[0].as_str() {
        "dir" => dir.clone(),
        "missing" => dir.join("no-such-dir").join("out.pdf"),
        "empty" => PathBuf::new(),
        _ => file.clone(),
    };
    if row.args[0] == "replace" {
        std::fs::write(&file, "original").unwrap();
    }
    let token = (row.args[1] != "-").then_some(row.args[1].as_str());
    let got = (|| -> Result<String, Error> {
        let editor = open_editor(row, editor_source(row)?.as_ref())?;
        editor.write_to_path(&target)?;
        Ok(format!("ok {}", page_count(&token_file(&target, token)?)?))
    })()
    .unwrap_or_else(|e| status(&Err::<(), _>(e)));
    let left: Vec<_> = std::fs::read_dir(&dir)
        .unwrap()
        .map(|f| f.unwrap().file_name())
        .filter(|name| name != "out.pdf")
        .collect();
    std::fs::remove_dir_all(&dir).unwrap();
    ensure!(left.is_empty(), "left in the folder: {left:?}");
    ensure!(got == row.exp_raw, "{got}");
    Ok(())
}

/// The written bytes without the trailer's /ID array, which qpdf seeds with the current second,
/// so two writes of one document differ in it once a second boundary passes between them.
fn without_id(data: &[u8]) -> Vec<u8> {
    let Some(id) = data.windows(5).rposition(|w| w == b"/ID [") else {
        return data.to_vec();
    };
    let end = data[id..]
        .iter()
        .position(|&b| b == b']')
        .map_or(data.len(), |j| id + j + 1);
    [&data[..id], &data[end..]].concat()
}

/// `digest`: the page count and FNV-1a 64 of to_bytes without the trailer's /ID array, written
/// uncompressed (zlib builds deflate differently, W2) (4f.2)
fn digest_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    editor.set_output_options(false, ObjectStreams::Disable, false)?;
    let written = editor.to_bytes()?;
    let h = without_id(&written)
        .iter()
        .fold(0xcbf2_9ce4_8422_2325_u64, |h, &b| {
            (h ^ u64::from(b)).wrapping_mul(0x0000_0100_0000_01b3)
        });
    let pages = page_count(&Source::from_bytes(&written, None)?)?;
    let got = format!("{pages} {h:016x}");
    ensure!(got == row.exp_raw, "{got}");
    Ok(())
}

/// raw objects as JSON text: a substring, or the status
fn raw_row(row: &Row) -> Check {
    let editor = open_editor(row, editor_source(row)?.as_ref())?;
    let depth = row.argi(row.args.len() - 1);
    let json = match row.args[0].as_str() {
        "get_object" => editor.get_object(row.argi(1), depth),
        "trailer" => editor.trailer(depth),
        _ => editor.root_object(depth),
    };
    if is_status_name(row.want()) {
        return expect_status(row, &json);
    }
    let json = json?;
    ensure!(json.contains(&row.exp_raw), "{json}");
    Ok(())
}

/// the page, its table, a render, info() and source() outlive the editor and everything else (b5)
fn editor_lifetime_row(row: &Row) -> Check {
    let d = open_doc(row, 1, true, None)?;
    let page = page(row, &d)?.clone();
    let table = cells(row, &d)?;
    let (col, text) = (table.column::<f64>(&row.args[2])?, table.text()?);
    let pixels = page.render(1.0)?.pixels().to_vec();
    let editor = d.editor.as_ref().unwrap();
    let (info, source) = (editor.info()?, editor.source()?);
    let (version, bytes) = (info.pdf_version(), source.bytes().to_vec());
    drop((d, table)); // the editor, its source and the other pages
    near(col.get(0).ok_or(Fail("row".into()))?, row.expn(0), row.tol)?;
    ensure!(text.get(0)? == row.exp[1], "text after release");
    ensure!(page.render(1.0)?.pixels() == pixels, "render after release");
    ensure!(info.pdf_version() == version, "info after release");
    ensure!(source.bytes() == bytes, "source bytes after release");
    Ok(())
}

const CONTRACT_VERBS: &[&str] = &[
    "select",
    "select_error",
    "overlap",
    "request_renderable",
    "second_run",
    "load_during_run",
    "detached",
    "cancel_document",
    "cancel_run",
    "unload",
    "view_after_unload",
    "page_error",
    "info_after_unload",
];

fn run_row(row: &Row) -> Check {
    let v = row.verb.as_str();
    let unrepresentable = options(row, false).is_none()
        || render_config(row, 1).is_none()
        || (v == "page_text" && !matches!(row.args[1].as_str(), "plain" | "layout"));
    if unrepresentable {
        // does not apply: the Rust type cannot hold the value, so the C error cannot be reached
        ensure!(row.want() == "invalid_argument", "expected {}", row.want());
        return Ok(());
    }
    if row.editor {
        if let Some(check) = editor_row(row) {
            return check;
        }
    }
    if CONTRACT_VERBS.contains(&v) {
        return contract_row(row);
    }
    match v {
        "info" => return info_row(row),
        "abi_version" => {
            ensure!(
                docling_pdf::abi_version() == row.want().parse::<u32>().unwrap(),
                "abi version"
            );
            return Ok(());
        }
        "version" => {
            ensure!(
                docling_pdf::version() == row.want(),
                "version {}",
                docling_pdf::version()
            );
            return Ok(());
        }
        "log_level" => {
            // does not apply: a LogLevel cannot hold an unknown level
            ensure!(row.want() == "invalid_argument", "expected {}", row.want());
            return Ok(());
        }
        "resources_dir" => {
            let target = if row.args[0] == "late" {
                Parser::new(one_thread())?; // after a parser, even the right folder is refused
                asset_dir()
            } else {
                conformance_dir().join(&row.args[0])
            };
            return expect_status(row, &set_resources_dir(target));
        }
        "parser_create" => {
            let options = ParserOptions {
                threads: row.argi(0),
                max_pending_results: row.argi(1),
                release_native_memory_every_n_pages: row.argi(2),
            };
            return expect_status(row, &Parser::new(options));
        }
        "load_error" => {
            let source = token_file(&path_of(row), row.args.first().map(String::as_str))?;
            let result = Parser::new(one_thread())?.load(&source);
            expect_status(row, &result)?;
            if let Err(e) = &result {
                if e.kind == ErrorKind::Password {
                    ensure!(
                        e.password_supplied == Some(!row.args.is_empty()),
                        "password_supplied"
                    );
                }
            }
            return Ok(());
        }
        "page_count_source" => {
            let result = token_file(&path_of(row), row.args.first().map(String::as_str))
                .and_then(|source| page_count(&source));
            if row.want().parse::<i32>().is_ok() {
                near(f64::from(result?), row.expn(0), 0.0)?;
            } else {
                expect_status(row, &result)?;
                if let Err(e) = &result {
                    if e.kind == ErrorKind::Password {
                        ensure!(
                            e.password_supplied == Some(!row.args.is_empty()),
                            "password_supplied"
                        );
                    }
                }
            }
            return Ok(());
        }
        "log_callback" => {
            // at level ERROR a failed page count delivers ERROR records and nothing below
            let counts: Arc<[AtomicUsize; 4]> = Arc::default();
            let seen = Arc::clone(&counts);
            let source = Source::from_file(path_of(row), None)?;
            set_log_level(LogLevel::Error)?;
            set_log_callback(Some(Box::new(move |level, _message| {
                seen[level as usize].fetch_add(1, Ordering::Relaxed);
            })))?;
            let result = page_count(&source);
            let [info, warning, error, _] = &*counts;
            let delivered = (
                info.load(Ordering::Relaxed),
                warning.load(Ordering::Relaxed),
                error.load(Ordering::Relaxed),
            );
            set_log_callback(None)?;
            set_log_level(LogLevel::Fatal)?;
            ensure!(
                status(&result) == "damaged",
                "page count {}",
                status(&result)
            );
            ensure!(
                delivered.2 >= 1 && delivered.0 + delivered.1 == 0,
                "records {delivered:?}"
            );
            error.store(0, Ordering::Relaxed);
            let _ = page_count(&source);
            ensure!(
                error.load(Ordering::Relaxed) == 0,
                "a record after the callback was unset"
            );
            ensure!(row.want() == "error", "expected {}", row.want());
            return Ok(());
        }
        "page_count" => {
            let parser = Parser::new(one_thread())?;
            let n = parser.page_count(parser.load(&Source::from_file(path_of(row), None)?)?)?;
            return near(f64::from(n), row.expn(0), 0.0);
        }
        "source_bytes" => {
            let mut data = std::fs::read(path_of(row)).map_err(|e| Fail(e.to_string()))?;
            let source = Source::from_bytes(&data, None)?;
            data.fill(0); // from_bytes copied it
            let parser = Parser::new(one_thread())?;
            let n = parser.page_count(parser.load(&source)?)?;
            return near(f64::from(n), row.expn(0), 0.0);
        }
        _ => {}
    }

    if v == "eager" || v == "render_after_eager" {
        return render_row(row);
    }
    if v == "timing_sum" {
        return timing_sum_row(row);
    }

    // the verbs below read a fully parsed document; view_after_release's is rendered eagerly
    let threads = if v == "run_order" { row.argi(0) } else { 2 };
    let eager = if v == "view_after_release" {
        Some(1.0)
    } else if v == "crop" && row.args[1] != "-" {
        Some(row.argn(1)) // crop's eager render
    } else {
        None
    }
    .map(|scale| RenderConfig {
        scale: Some(scale),
        ..RenderConfig::default()
    });
    let d = open_doc(row, threads, v != "render_unrenderable", eager)?;
    match v {
        "run_total" => near(d.total as f64, row.expn(0), 0.0)?,
        "run_order" => {
            let mut order = d.order.clone();
            order.sort_unstable(); // no order is promised (L62)
            expect_pages(row, &order, 0)?;
        }
        "rows" if is_status_name(row.want()) && other_owner(row) => {
            // does not apply: not expressible through the typed calls
            ensure!(row.want() == "invalid_argument", "expected {}", row.want());
        }
        "rows" if is_status_name(row.want()) => expect_status(row, &table_of(row, &d)?)?,
        "rows" => near(table(row, &d)?.len() as f64, row.expn(0), 0.0)?,
        "text" => {
            // field `text` unless args[3] names one; row `*` is any row; `-` expects ""
            let field = row.args.get(3).map_or("text", String::as_str);
            let text = table(row, &d)?.text_column(field)?;
            let want = if row.exp_raw == "-" { "" } else { &row.exp_raw };
            let found = if row.args[2] == "*" {
                text.iter().any(|t| t.as_deref() == Ok(want))
            } else {
                text.get(row.argi(2) as usize)? == want
            };
            ensure!(found, "text");
        }
        "geometry" => {
            let g = page(row, &d)?.geometry();
            let rect = |r: Rect| vec![r.x0, r.y0, r.x1, r.y1];
            let got = match row.args[1].as_str() {
                "media" => rect(g.media),
                "crop" => rect(g.crop),
                "bleed" => rect(g.bleed),
                "trim" => rect(g.trim),
                "art" => rect(g.art),
                "size" => vec![g.width, g.height],
                "rotation" => vec![f64::from(g.rotation)],
                _ => vec![g.user_unit],
            };
            ensure!(got.len() == row.exp.len(), "geometry {got:?}");
            for (i, x) in got.iter().enumerate() {
                near(*x, row.expn(i), row.tol)?;
            }
        }
        "user_space" => {
            // page rect|point from|to|round values (5c part 2); round is from(to(v))
            let p = page(row, &d)?;
            let how = row.args[2].as_str();
            let got = if row.args[1] == "point" {
                let mut pt = (row.argn(3), row.argn(4));
                if how != "from" {
                    pt = p.to_user_space_point(pt.0, pt.1)?;
                }
                if how != "to" {
                    pt = p.from_user_space_point(pt.0, pt.1)?;
                }
                vec![pt.0, pt.1]
            } else {
                let mut r = Rect {
                    x0: row.argn(3),
                    y0: row.argn(4),
                    x1: row.argn(5),
                    y1: row.argn(6),
                };
                if how != "from" {
                    r = p.to_user_space(r)?;
                }
                if how != "to" {
                    r = p.from_user_space(r)?;
                }
                vec![r.x0, r.y0, r.x1, r.y1]
            };
            ensure!(got.len() == row.exp.len(), "user_space {got:?}");
            for (i, x) in got.iter().enumerate() {
                near(*x, row.expn(i), row.tol)?;
            }
        }
        "annotations" => {
            // page -> index:subtype per row (5c part 2, L195 (4), L199); the editor view's rows are
            // the same by index with the same raw rect; the page-frame rect is from_user_space of
            // the raw rect (NaN with a NaN in it); each widget and link row's `annotation` names a
            // row of that subtype with its box
            let p = page(row, &d)?;
            let t = p.annotations()?;
            let own = match &d.editor {
                Some(_) => None,
                None => Some(open_editor(
                    row,
                    Some(&Source::from_file(path_of(row), None)?),
                )?),
            };
            let editor = d.editor.as_ref().or(own.as_ref()).unwrap();
            let v = editor.get_page(row.argi(0))?.annotation_table()?;
            ensure!(
                v.column::<f64>("x0").is_err(),
                "the view's table has a page-frame box"
            );
            ensure!(v.len() == t.len(), "the view's row count");
            let (index, subtype, vindex, vsubtype) =
                (t.index()?, t.subtype()?, v.index()?, v.subtype()?);
            let raw = [t.rect_x0()?, t.rect_y0()?, t.rect_x1()?, t.rect_y1()?];
            let vraw = [v.rect_x0()?, v.rect_y0()?, v.rect_x1()?, v.rect_y1()?];
            let frame = [t.x0()?, t.y0()?, t.x1()?, t.y1()?];
            let mut got = Vec::new();
            for i in 0..t.len() {
                got.push(format!("{}:{}", index.get(i).unwrap(), subtype.get(i)?));
                ensure!(
                    vindex.get(i) == index.get(i) && vsubtype.get(i)? == subtype.get(i)?,
                    "the view's row differs"
                );
                let r: Vec<f64> = raw.iter().map(|c| c.get(i).unwrap()).collect();
                for (b, x) in r.iter().enumerate() {
                    near(vraw[b].get(i).unwrap(), *x, 0.0)?;
                }
                let want = if r.iter().any(|x| x.is_nan()) {
                    vec![f64::NAN; 4]
                } else {
                    let w = p.from_user_space(Rect {
                        x0: r[0],
                        y0: r[1],
                        x1: r[2],
                        y1: r[3],
                    })?;
                    vec![w.x0, w.y0, w.x1, w.y1]
                };
                for (b, x) in want.iter().enumerate() {
                    near(frame[b].get(i).unwrap(), *x, 0.0)?;
                }
            }
            let w = p.widgets()?;
            let l = p.hyperlinks()?;
            let parts = [
                (
                    "/Widget",
                    w.annotation()?,
                    [w.x0()?, w.y0()?, w.x1()?, w.y1()?],
                ),
                (
                    "/Link",
                    l.annotation()?,
                    [l.x0()?, l.y0()?, l.x1()?, l.y1()?],
                ),
            ];
            for (kind, at, part) in &parts {
                for (k, a) in at.iter().enumerate() {
                    if a < 0 {
                        continue; // the page's /Annot key, not its /Annots
                    }
                    let j = (0..t.len())
                        .find(|&j| index.get(j) == Some(a))
                        .ok_or(Fail("a subset row names no annotation row".into()))?;
                    ensure!(
                        subtype.get(j)? == *kind,
                        "a subset row names a row of another subtype"
                    );
                    for b in 0..4 {
                        near(part[b].get(k).unwrap(), frame[b].get(j).unwrap(), 0.0)?;
                    }
                }
            }
            let want = if row.exp_raw == "-" {
                ""
            } else {
                row.exp_raw.as_str()
            };
            ensure!(got.join(" ") == want, "annotations {}", got.join(" "));
        }
        "f64" => near(scalar::<f64>(row, &d)?, row.expn(0), row.tol)?,
        "i32" => near(scalar::<i32>(row, &d)?, row.expn(0), 0.0)?,
        "u8" => near(scalar::<u8>(row, &d)?, row.expn(0), 0.0)?,
        "i64" => {
            let col = table(row, &d)?.column::<i64>(&row.args[3])?;
            let got = col.get(row.argi(2) as usize).ok_or(Fail("row".into()))?;
            near(got as f64, row.expn(0), 0.0)?;
        }
        "column" => {
            // every row of a multi-row, non-unit-stride column through its stride
            let col = cells(row, &d)?.column::<f64>(&row.args[2])?;
            ensure!(
                col.len() == row.exp.len() && col.len() >= 2,
                "{} rows",
                col.len()
            );
            ensure!(
                !col.is_contiguous() && col.as_slice().is_none(),
                "a strided column as a slice"
            );
            for (i, x) in col.iter().enumerate() {
                near(x, row.expn(i), row.tol)?;
            }
        }
        "axis_box" => {
            // every row's box is ordered; a cell's box is the bounds of its four corners (5c part 1, B74)
            let t = table(row, &d)?;
            let cell = ["char", "word", "line"].contains(&row.args[1].as_str());
            let col =
                |f: &str| -> Result<Vec<f64>, Fail> { Ok(t.column::<f64>(f)?.iter().collect()) };
            let (x0, y0, x1, y1) = (col("x0")?, col("y0")?, col("x1")?, col("y1")?);
            for i in 0..x0.len() {
                ensure!(x0[i] <= x1[i] && y0[i] <= y1[i], "row {i}: an inverted box");
                if cell {
                    let xs = [
                        col("r_x0")?[i],
                        col("r_x1")?[i],
                        col("r_x2")?[i],
                        col("r_x3")?[i],
                    ];
                    let ys = [
                        col("r_y0")?[i],
                        col("r_y1")?[i],
                        col("r_y2")?[i],
                        col("r_y3")?[i],
                    ];
                    let (lo, hi) = (
                        |v: [f64; 4]| v.iter().copied().fold(f64::INFINITY, f64::min),
                        |v: [f64; 4]| v.iter().copied().fold(f64::NEG_INFINITY, f64::max),
                    );
                    ensure!(
                        [x0[i], y0[i], x1[i], y1[i]] == [lo(xs), lo(ys), hi(xs), hi(ys)],
                        "row {i}: the box is not the bounds of the corners"
                    );
                }
            }
            near(x0.len() as f64, row.expn(0), 0.0)?;
        }
        "points" => {
            let col = table(row, &d)?.span_column(&row.args[3])?;
            let points = col.get(row.argi(2) as usize).ok_or(Fail("row".into()))?;
            ensure!(points.len() == row.exp.len(), "{} points", points.len());
            for (i, p) in points.iter().enumerate() {
                near(*p, row.expn(i), row.tol)?;
            }
        }
        "bad_field" => expect_status(row, &table(row, &d)?.column::<f64>(&row.args[2]))?,
        "intersects" => {
            let mask = match row.args[1].as_str() {
                "chars" => ContentMask::CHARS,
                "shapes" => ContentMask::SHAPES,
                _ => ContentMask::BITMAPS,
            };
            let rect = Rect {
                x0: row.argn(2),
                y0: row.argn(3),
                x1: row.argn(4),
                y1: row.argn(5),
            };
            let hit = page(row, &d)?.intersects(rect, mask);
            if is_status_name(row.want()) {
                expect_status(row, &hit)?;
            } else {
                near(f64::from(u8::from(hit?)), row.expn(0), 0.0)?;
            }
        }
        "page_text" => {
            // open_doc released the run, parser and source: the text is the page's (closure item 3)
            let mode = if row.args[1] == "plain" {
                TextMode::Plain
            } else {
                TextMode::Layout
            };
            let text = page(row, &d)?.text(mode);
            if is_status_name(row.want()) {
                expect_status(row, &text)?;
            } else {
                let want = row.exp_raw.replace("\\n", "\n");
                ensure!(text? == want, "page text");
            }
        }
        "shape_lines" | "connected_bounds" => {
            let page = page(row, &d)?;
            let result = if v == "shape_lines" {
                page.shape_lines(ShapeLineOptions {
                    horizontal: row.argn(1) != 0.0,
                    vertical: row.argn(2) != 0.0,
                    tolerance: row.argn(3),
                })
            } else {
                page.connected_shape_bounds(row.argn(1))
            };
            if is_status_name(row.want()) {
                expect_status(row, &result)?;
            } else {
                let got = boxes(&result?)?;
                ensure!(got.len() == row.exp.len(), "{} box values", got.len());
                for (i, x) in got.iter().enumerate() {
                    near(*x, row.expn(i), row.tol)?;
                }
            }
        }
        "render" | "pixel" => {
            // with render options through a RenderConfig (4c.1), else render(scale)
            let page = page(row, &d)?;
            let image = if has_render_options(row) {
                page.render_with(&render_config(row, 1).unwrap())
            } else {
                page.render(row.argn(1))
            };
            if is_status_name(row.want()) {
                return expect_status(row, &image);
            }
            let image = image?;
            let (w, h, stride) = (image.width(), image.height(), image.stride());
            let px = image.pixels();
            ensure!(
                image.format() == PixelFormat::Rgba8 && px.len() as i64 == stride * i64::from(h),
                "image layout"
            );
            if v == "render" {
                near(f64::from(w), row.expn(0), 0.0)?;
                near(f64::from(h), row.expn(1), 0.0)?;
                near(stride as f64, row.expn(2), 0.0)?;
            } else {
                let (x, y) = (row.argi(2), row.argi(3));
                ensure!(x >= 0 && y >= 0 && x < w && y < h, "pixel out of range");
                let at = (i64::from(y) * stride + i64::from(x) * 4) as usize;
                for c in 0..4 {
                    near(f64::from(px[at + c]), row.expn(c), row.tol)?;
                }
            }
        }
        "decoded_image" => {
            // page index (5c part 2, L195 (5)) -> width height and the FNV-1a 64 of the pixels
            // ("-": not compared)
            let image = page(row, &d)?.decoded_image(row.argi(1) as usize);
            if is_status_name(row.want()) || row.want() == "unsupported" {
                return expect_status(row, &image);
            }
            let image = image?;
            let h = image
                .pixels()
                .iter()
                .fold(0xcbf2_9ce4_8422_2325_u64, |h, &b| {
                    (h ^ u64::from(b)).wrapping_mul(0x100_0000_01b3)
                });
            near(f64::from(image.width()), row.expn(0), 0.0)?;
            near(f64::from(image.height()), row.expn(1), 0.0)?;
            ensure!(image.stride() == i64::from(image.width()) * 4, "stride");
            let hex = format!("{h:016x}");
            ensure!(row.exp[2] == "-" || row.exp[2] == hex, "got {hex}");
        }
        "crop" => {
            // page eager|- scale x0 y0 x1 y1 (5c part 2, L194): crop(rect, scale) twice, each
            // byte-equal to render_with(scale, crop=rect) -> width height stride
            let page = page(row, &d)?;
            let (scale, rect) = (
                row.argn(2),
                Rect {
                    x0: row.argn(3),
                    y0: row.argn(4),
                    x1: row.argn(5),
                    y1: row.argn(6),
                },
            );
            let a = page.crop(rect, scale);
            if is_status_name(row.want()) {
                return expect_status(row, &a);
            }
            let (a, b) = (a?, page.crop(rect, scale)?);
            let c = page.render_with(&RenderConfig {
                scale: Some(scale),
                crop: Some(rect),
                ..RenderConfig::default()
            })?;
            ensure!(
                a.pixels() == c.pixels() && b.pixels() == c.pixels(),
                "crop differs from render_with(crop=)"
            );
            near(f64::from(a.width()), row.expn(0), 0.0)?;
            near(f64::from(a.height()), row.expn(1), 0.0)?;
            near(a.stride() as f64, row.expn(2), 0.0)?;
        }
        "render_unrenderable" => {
            let page = page(row, &d)?;
            ensure!(!page.is_renderable(), "is_renderable");
            expect_status(row, &page.render(row.argn(1)))?;
        }
        "encoded_name" => {
            // 4f.1: page, IMAGES row -> the resource name
            let name = page(row, &d)?.encoded_image(row.argi(1) as usize)?.name();
            ensure!(name == row.exp_raw, "got {name}");
        }
        "encoded" if is_status_name(row.want()) => {
            let page = page(row, &d)?;
            let r = page
                .encoded_images()
                .and_then(|_| page.encoded_image(row.argi(1) as usize));
            expect_status(row, &r)?;
        }
        "encoded" => {
            // the C runner says what the expected tokens are (4c.2)
            let page = page(row, &d)?;
            let i = row.argi(1) as usize;
            let (all, image, rows) = (
                page.encoded_images()?,
                page.encoded_image(i)?,
                page.images()?,
            );
            ensure!(all.len() == rows.len(), "count is not the IMAGES row count");
            let format = match image.format() {
                ImageFormat::Jpeg => "jpeg",
                ImageFormat::Jpx => "jpx",
                ImageFormat::Jbig2 => "jbig2",
                ImageFormat::Ccitt => "ccitt",
                ImageFormat::Raw => "raw",
                _ => "newer",
            };
            let model = match image.color_model() {
                ColorModel::Gray => "gray",
                ColorModel::Rgb => "rgb",
                ColorModel::Cmyk => "cmyk",
                ColorModel::Bilevel => "bilevel",
                ColorModel::Other => "other",
                _ => "newer",
            };
            ensure!(
                format == row.exp[0] && model == row.exp[1],
                "format or colour model {format} {model}"
            );
            near(f64::from(image.width()), row.expn(2), 0.0)?;
            near(f64::from(image.height()), row.expn(3), 0.0)?;
            near(f64::from(image.bits_per_component()), row.expn(4), 0.0)?;
            let bytes = image.bytes();
            near(bytes.len() as f64, row.expn(5), row.tol)?;
            let hex: String = bytes.iter().take(4).map(|b| format!("{b:02x}")).collect();
            ensure!(hex == row.exp[6], "first bytes {hex}");
            let at = |c: Result<Column<f64>, Error>| c.ok().and_then(|c| c.get(i));
            let bbox = image.bbox();
            ensure!(
                [bbox.x0, bbox.y0, bbox.x1, bbox.y1].map(Some)
                    == [at(rows.x0()), at(rows.y0()), at(rows.x1()), at(rows.y1())],
                "box is not the IMAGES row's"
            );
            ensure!(all[i].bytes() == bytes, "encoded_images() differs");
        }
        "view_after_release" => {
            // the columns, the eager image, a crop of it and (with keep_image_bytes) an encoded
            // image's bytes stay valid after their table, page, run, parser and source are gone
            let page = page(row, &d)?;
            let table = cells(row, &d)?;
            let (col, text) = (table.column::<f64>(&row.args[2])?, table.text()?);
            let image = page.render(1.0)?;
            ensure!(
                page.render(1.0)?.pixels().as_ptr() == image.pixels().as_ptr(),
                "not the eager image"
            );
            let crop = page.render_with(&RenderConfig {
                scale: Some(1.0),
                crop: Some(Rect {
                    x0: 0.0,
                    y0: 0.0,
                    x1: 100.0,
                    y1: 100.0,
                }),
                ..RenderConfig::default()
            })?;
            let keep = options(row, true).unwrap().keep_image_bytes;
            let encoded = if keep {
                Some(page.encoded_image(0)?)
            } else {
                None
            };
            let copies = (
                image.pixels().to_vec(),
                crop.pixels().to_vec(),
                encoded.as_ref().map(|e| e.bytes().to_vec()),
            );
            drop(table);
            drop(d);
            near(col.get(0).ok_or(Fail("row".into()))?, row.expn(0), row.tol)?;
            ensure!(text.get(0)? == row.exp[1], "text after release");
            drop((col, text)); // they co-own the page content: the images must not need it
            ensure!(image.pixels() == copies.0, "pixels after release");
            ensure!(crop.pixels() == copies.1, "crop after release");
            ensure!(
                encoded.as_ref().map(|e| e.bytes().to_vec()) == copies.2,
                "encoded bytes after release"
            );
        }
        other => return Err(Fail(format!("unknown verb {other}"))),
    }
    Ok(())
}

fn same_pixels(a: &Image, b: &Image) -> bool {
    (a.width(), a.height(), a.stride()) == (b.width(), b.height(), b.stride())
        && a.pixels() == b.pixels()
}

fn has_timing(page: &Page, step: &str) -> Result<bool, Fail> {
    let steps = page.timings()?.step()?;
    let found = steps.iter().any(|s| s.as_deref() == Ok(step));
    Ok(found)
}

/// `timing_sum` (5c part 3, L231; the C runner's timing_sum_row says what it checks).
fn timing_sum_row(row: &Row) -> Check {
    let eager = (row.args[1] != "-").then(|| RenderConfig {
        scale: Some(row.argn(1)),
        ..RenderConfig::default()
    });
    let d = open_doc(row, 1, true, eager)?;
    let t = page(row, &d)?.timings()?;
    let (steps, seconds) = (t.step()?, t.seconds()?);
    let top = [
        "make_page_decoder",
        "decode_page",
        "create_word_cells",
        "create_line_cells",
        "render_page",
    ];
    let (mut total, mut sum, mut has_mpd) = (-1.0, 0.0, false);
    for (step, value) in steps.iter().zip(seconds.iter()) {
        let step = step?;
        ensure!(value >= 0.0, "a negative timing: {step} {value}");
        if step == "page_total" {
            total = value;
        }
        if top.contains(&step) {
            sum += value;
        }
        has_mpd |= step == "make_page_decoder";
    }
    ensure!(
        total >= 0.0 && has_mpd,
        "page_total or make_page_decoder missing"
    );
    ensure!(
        total + 1e-9 >= sum,
        "page_total {total} below the top-level sum {sum}"
    );
    Ok(())
}

/// `eager` and `render_after_eager` (spec §10; the C runner's render_row says what they check).
fn render_row(row: &Row) -> Check {
    let config = render_config(row, 1).unwrap();
    if row.verb == "eager" && is_status_name(row.want()) {
        // refused when the run is created
        let parser = Parser::new(one_thread())?;
        let doc = parser.load(&Source::from_file(path_of(row), None)?)?;
        let request = PageRequest::all(doc)
            .options(options(row, true).unwrap())
            .eager(config);
        return expect_status(row, &parser.run(&[request]).map(drop));
    }
    if row.verb == "eager" {
        let other = RenderConfig {
            min_stroke_width: 7.0,
            ..config
        };
        let (a, b) = (
            open_doc(row, 2, true, Some(config))?,
            open_doc(row, 2, true, None)?,
        );
        let (pa, pb) = (page(row, &a)?, page(row, &b)?);
        let g = pa.geometry();
        let cropped = RenderConfig {
            crop: Some(Rect {
                x0: g.width / 4.0,
                y0: g.height / 4.0,
                x1: 3.0 * g.width / 4.0,
                y1: 3.0 * g.height / 4.0,
            }),
            ..config
        };
        let (first, second, plain) = (
            pa.render_with(&config)?,
            pa.render_with(&config)?,
            pb.render_with(&config)?,
        );
        near(f64::from(first.width()), row.expn(0), 0.0)?;
        near(f64::from(first.height()), row.expn(1), 0.0)?;
        near(first.stride() as f64, row.expn(2), 0.0)?;
        ensure!(
            first.pixels().as_ptr() == second.pixels().as_ptr(),
            "render_with(cfg) is not the eager image"
        );
        ensure!(
            same_pixels(&first, &plain),
            "the eager image differs from a render without eager render"
        );
        ensure!(
            pa.render_with(&other)?.pixels().as_ptr() != first.pixels().as_ptr(),
            "another option returned the eager image"
        );
        ensure!(
            same_pixels(&pa.render_with(&cropped)?, &pb.render_with(&cropped)?),
            "a crop of the eager image differs"
        );
        ensure!(
            has_timing(pa, "render_page")? && !has_timing(pb, "render_page")?,
            "render_page timing"
        );
        return Ok(());
    }
    // a scale, or WxH: the canvas form (L242)
    let config = |i: usize| match row.args[i].split_once('x') {
        Some((w, h)) => RenderConfig {
            canvas_width: w.parse().unwrap_or(0),
            canvas_height: h.parse().unwrap_or(0),
            ..RenderConfig::default()
        },
        None => RenderConfig {
            scale: Some(row.argn(i)),
            ..RenderConfig::default()
        },
    };
    let (coarse, fine) = (config(1), config(2));
    let (a, b, c) = (
        open_doc(row, 2, true, Some(coarse))?,
        open_doc(row, 2, true, Some(fine))?,
        open_doc(row, 2, true, None)?,
    );
    let ib = page(row, &b)?.render_with(&fine)?;
    let token = |same| if same { "equal" } else { "unequal" };
    ensure!(
        token(same_pixels(&page(row, &a)?.render_with(&fine)?, &ib)) == row.exp[0],
        "eager at another scale, then rendered, against eager at that scale"
    );
    ensure!(
        token(same_pixels(&page(row, &c)?.render_with(&fine)?, &ib)) == row.exp[1],
        "a render without eager render against eager at that scale"
    );
    Ok(())
}

#[test]
fn conformance_rows() {
    setup();
    let rows = rows();
    let (mut failures, mut c_only) = (Vec::new(), 0);
    for row in &rows {
        let result = run_row(row);
        if OUTSIDE_ENUM.swap(false, Ordering::Relaxed) {
            c_only += 1; // a value-set token outside its enum: C and C++ only
        } else if let Err(Fail(why)) = result {
            failures.push(format!("{} ({} {}): {why}", row.line, row.file, row.verb));
        }
    }
    println!(
        "{} rows, {} failures; {} inputs Rust's types refuse; {} rows C and C++ only",
        rows.len(),
        failures.len(),
        INEXPRESSIBLE.load(Ordering::Relaxed),
        c_only
    );
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}

/// `write_to_path` takes UTF-8 paths only (the C call does): a path that is not UTF-8 is
/// `InvalidArgument` before anything is written (4f.3), as `Source::from_file`'s.
#[cfg(unix)]
#[test]
fn write_to_path_refuses_a_path_that_is_not_utf8() {
    use std::os::unix::ffi::OsStrExt;
    setup();
    let dir = std::env::temp_dir().join(format!("dpdf-not-utf8-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let target = dir.join(std::ffi::OsStr::from_bytes(b"out-\xff.pdf"));
    let editor = PdfEditor::new(EditorOptions::default()).unwrap();
    let result = editor.write_to_path(&target);
    let written = std::fs::read_dir(&dir).unwrap().count();
    std::fs::remove_dir_all(&dir).unwrap();
    assert_eq!(result.map_err(|e| e.kind), Err(ErrorKind::InvalidArgument));
    assert_eq!(written, 0, "nothing is written");
}
