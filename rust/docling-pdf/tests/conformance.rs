//! Every row of tests/conformance/slice.tsv through the Rust crate (docs/api/spec.md §10), as
//! tests/c/c_consumer.c runs them through C. One test: the rows share process state (log level,
//! log callback, asset folder) and run in file order.
//!
//! Rows that do not apply to Rust: `log_level 9`, `page_text … bad` and `page_boundary=trim` (a
//! `LogLevel`, `TextMode` or `PageBoundary` cannot hold the value: the C error cannot be reached).
//! C++'s `closed` check (no row) does not apply either: ownership makes a closed handle
//! unrepresentable.

use docling_pdf::{
    page_count, set_log_callback, set_log_level, set_resources_dir, CellKind, CellTable, Column,
    ContentMask, DecodeOptions, DocumentId, Element, Error, ErrorKind, ImageTable, LinkTable,
    LogLevel, Page, PageBoundary, PageRequest, Parser, ParserOptions, Rect, Run, ShapeLineOptions,
    ShapeTable, Source, SpanColumn, TextColumn, TextMode, TimingTable, WidgetTable,
};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

struct Row {
    line: usize,
    file: String,
    verb: String,
    args: Vec<String>,
    opts: Vec<(String, String)>, // decode options: the name=value args
    exp: Vec<String>,
    exp_raw: String,
    tol: f64,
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
    let text = std::fs::read_to_string(conformance_dir().join("slice.tsv")).expect("slice.tsv");
    let mut rows = Vec::new();
    for (i, line) in text.lines().enumerate() {
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let f: Vec<&str> = line.split('\t').collect();
        assert_eq!(
            f.len(),
            5,
            "slice.tsv:{}: expected 5 tab-separated fields",
            i + 1
        );
        let (opts, args): (Vec<String>, Vec<String>) =
            split(f[2]).into_iter().partition(|a| a.contains('='));
        rows.push(Row {
            line: i + 1,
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
        });
    }
    rows
}

fn kind_name(kind: ErrorKind) -> &'static str {
    match kind {
        ErrorKind::Password => "password",
        ErrorKind::Damaged => "damaged",
        ErrorKind::Unsupported => "unsupported",
        ErrorKind::Io => "io",
        ErrorKind::Unknown => "unknown",
        ErrorKind::InvalidEdit => "invalid_edit",
        ErrorKind::StaleHandle => "stale_handle",
        ErrorKind::Write => "write",
        ErrorKind::InvalidArgument => "invalid_argument",
        ErrorKind::MissingContent => "missing_content",
        ErrorKind::Closed => "closed",
        ErrorKind::Cancelled => "cancelled",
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
    matches!(s, "ok" | "invalid_argument" | "missing_content")
}

fn near(got: f64, want: f64, tol: f64) -> Check {
    if (got - want).abs() <= tol {
        Ok(()) // false for NaN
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

/// The row's decode options over `renderable`; `None` for a value the Rust types cannot hold.
fn options(row: &Row, renderable: bool) -> Option<DecodeOptions> {
    let mut o = DecodeOptions {
        renderable,
        ..DecodeOptions::default()
    };
    for (name, value) in &row.opts {
        let on = value != "0";
        match name.as_str() {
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
            "remove_duplicate_cells" => o.remove_duplicate_cells = on,
            "page_boundary" => {
                o.page_boundary = match value.as_str() {
                    "crop" => PageBoundary::Crop,
                    "media" => PageBoundary::Media,
                    _ => return None,
                }
            }
            "min_visible_clip_extent" => o.min_visible_clip_extent = value.parse().unwrap(),
            other => panic!("line {}: unknown option {other}", row.line),
        }
    }
    Some(o)
}

fn one_thread() -> ParserOptions {
    ParserOptions {
        threads: 1,
        max_pending_results: 1,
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

/// One document, parsed to the end of its run, by page number.
struct Doc {
    total: i64,
    order: Vec<i32>,
    pages: BTreeMap<i32, Page>,
}

fn open_doc(row: &Row, threads: i32, renderable: bool) -> Result<Doc, Fail> {
    let parser = Parser::new(ParserOptions {
        threads,
        max_pending_results: 4,
    })?;
    let doc = parser.load(&Source::from_file(path_of(row), None)?)?;
    let options = options(row, renderable).unwrap();
    let mut run = parser.run(&[PageRequest::all(doc).options(options)])?;
    let total = run.total();
    let mut d = Doc {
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

/// Any table of a page, by its TSV name.
enum Table {
    Cells(CellTable),
    Shapes(ShapeTable),
    Images(ImageTable),
    Widgets(WidgetTable),
    Links(LinkTable),
    Timings(TimingTable),
}

macro_rules! each {
    ($table:expr, $t:ident => $e:expr) => {
        match $table {
            Table::Cells($t) => $e,
            Table::Shapes($t) => $e,
            Table::Images($t) => $e,
            Table::Widgets($t) => $e,
            Table::Links($t) => $e,
            Table::Timings($t) => $e,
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

/// The table `args[1]` of page `args[0]`; the error is the table's own (a status row).
fn table_of(row: &Row, d: &Doc) -> Result<Result<Table, Error>, Fail> {
    let page = page(row, d)?;
    Ok(match row.args[1].as_str() {
        "shapes" => page.shapes().map(Table::Shapes),
        "images" => page.images().map(Table::Images),
        "widgets" => page.widgets().map(Table::Widgets),
        "hyperlinks" => page.hyperlinks().map(Table::Links),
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
                "line {}: skipped, qpdf < 12 does not recover a file without a trailer",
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
            // the failing (last) page's request first; pages 1..n-1 must all arrive (L67 (3))
            let n = row.argi(0);
            let (mut errors, mut healthy) = (0, Vec::new());
            let requests = [
                PageRequest::pages(doc, &[n]),
                PageRequest::range(doc, 1, n - 1),
            ];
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
        other => return Err(Fail(format!("unknown verb {other}"))),
    }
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
];

fn run_row(row: &Row) -> Check {
    let v = row.verb.as_str();
    let unrepresentable = options(row, false).is_none()
        || (v == "page_text" && !matches!(row.args[1].as_str(), "plain" | "layout"));
    if unrepresentable {
        // does not apply: the Rust type cannot hold the value, so the C error cannot be reached
        ensure!(row.want() == "invalid_argument", "expected {}", row.want());
        return Ok(());
    }
    if CONTRACT_VERBS.contains(&v) {
        return contract_row(row);
    }
    match v {
        "abi_version" => {
            ensure!(
                docling_pdf::abi_version() == row.want().parse::<u32>().unwrap(),
                "abi version"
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
            };
            return expect_status(row, &Parser::new(options));
        }
        "load_error" => {
            let source = Source::from_file(path_of(row), row.args.first().map(String::as_str))?;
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
            let source = Source::from_file(path_of(row), row.args.first().map(String::as_str))?;
            let result = page_count(&source);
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

    // the verbs below read a fully parsed document
    let threads = if v == "run_order" { row.argi(0) } else { 2 };
    let d = open_doc(row, threads, v != "render_unrenderable")?;
    match v {
        "run_total" => near(d.total as f64, row.expn(0), 0.0)?,
        "run_order" => {
            let mut order = d.order.clone();
            order.sort_unstable(); // no order is promised (L62)
            expect_pages(row, &order, 0)?;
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
        "f64" => near(scalar::<f64>(row, &d)?, row.expn(0), row.tol)?,
        "i32" => near(scalar::<i32>(row, &d)?, row.expn(0), 0.0)?,
        "u8" => near(scalar::<u8>(row, &d)?, row.expn(0), 0.0)?,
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
            let image = page(row, &d)?.render(row.argn(1))?;
            let (w, h, stride) = (image.width(), image.height(), image.stride());
            let px = image.pixels();
            ensure!(px.len() as i64 == stride * i64::from(h), "image layout");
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
        "render_unrenderable" => {
            let page = page(row, &d)?;
            ensure!(!page.is_renderable(), "is_renderable");
            expect_status(row, &page.render(row.argn(1)))?;
        }
        "view_after_release" => {
            // the columns stay valid after their table, page, run, parser and source are gone
            let table = cells(row, &d)?;
            let (col, text) = (table.column::<f64>(&row.args[2])?, table.text()?);
            drop(table);
            drop(d);
            near(col.get(0).ok_or(Fail("row".into()))?, row.expn(0), row.tol)?;
            ensure!(text.get(0)? == row.exp[1], "text after release");
        }
        other => return Err(Fail(format!("unknown verb {other}"))),
    }
    Ok(())
}

/// 4c.1's render config rows and 4c.2's encoded image rows (spec §10); the crate binds them in 4c.4.
fn is_render_config_row(row: &Row) -> bool {
    const RENDER_OPTIONS: [&str; 18] = [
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
    ];
    matches!(
        row.verb.as_str(),
        "eager" | "render_after_eager" | "encoded"
    ) || row.opts.iter().any(|(name, _)| name == "keep_image_bytes")
        || row
            .opts
            .iter()
            .any(|(name, _)| RENDER_OPTIONS.contains(&name.as_str()))
}

#[test]
fn conformance_rows() {
    set_log_level(LogLevel::Fatal).unwrap(); // first (L53)
    set_resources_dir(asset_dir()).unwrap();
    let rows = rows();
    let mut failures = Vec::new();
    let mut skipped = 0;
    for row in &rows {
        if is_render_config_row(row) {
            skipped += 1;
            continue;
        }
        if let Err(Fail(why)) = run_row(row) {
            failures.push(format!(
                "line {} ({} {}): {why}",
                row.line, row.file, row.verb
            ));
        }
    }
    println!(
        "{} rows, {skipped} skipped, {} failures",
        rows.len(),
        failures.len()
    );
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}
