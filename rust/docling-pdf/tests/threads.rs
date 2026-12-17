//! The thread markers of L62 (b) and spec §1.4, beside the conformance rows: a run is consumed on
//! one thread (one worker, so it mostly waits in `next`) and cancelled from others through its
//! `Canceller`; pages move to another thread; tables and columns are read from several, and one
//! page is rendered and its images built from several at once (4c); one DocumentInfo is read
//! from several (4d); one PdfEditor is edited and read from several (4e). The negative markers
//! (`Run` and `Parser` are not `Sync`, `PdfEditor` is not `Clone`) are `compile_fail` doctests in
//! `src/lib.rs`.

use docling_pdf::{
    set_log_level, set_resources_dir, Canceller, CellKind, CellTable, Column, DecodeOptions,
    EncodedImage, Image, LogLevel, Page, PageRequest, PageResult, Parser, ParserOptions, Rect,
    RenderConfig, Run, ShapeTable, Source, SpanColumn, TextColumn,
};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Once;
use std::thread;

fn fixture(name: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../tests/conformance")
        .join(name)
}

fn setup() {
    static ONCE: Once = Once::new();
    ONCE.call_once(|| {
        set_log_level(LogLevel::Fatal).unwrap();
        let assets = std::env::var_os("DOCLING_PDF_RESOURCES")
            .map(PathBuf::from)
            .unwrap_or_else(|| {
                Path::new(env!("CARGO_MANIFEST_DIR")).join("../../docling_pdf/pdf_resources")
            });
        set_resources_dir(assets).unwrap();
    });
}

#[test]
fn markers() {
    fn send<T: Send>() {}
    fn send_sync<T: Send + Sync>() {}
    fn clone_send_sync<T: Clone + Send + Sync>() {}
    send::<Parser>();
    send::<Run>();
    send::<PageResult>();
    clone_send_sync::<Canceller>();
    clone_send_sync::<Source>();
    clone_send_sync::<CellTable>();
    clone_send_sync::<ShapeTable>();
    clone_send_sync::<docling_pdf::ImageTable>();
    clone_send_sync::<docling_pdf::WidgetTable>();
    clone_send_sync::<docling_pdf::LinkTable>();
    clone_send_sync::<docling_pdf::TimingTable>();
    clone_send_sync::<docling_pdf::BoxTable>();
    clone_send_sync::<Column<f64>>();
    clone_send_sync::<TextColumn>();
    clone_send_sync::<SpanColumn>();
    clone_send_sync::<Image>();
    clone_send_sync::<Page>();
    clone_send_sync::<EncodedImage>();
    clone_send_sync::<RenderConfig>();
    clone_send_sync::<docling_pdf::DocumentInfo>();
    clone_send_sync::<docling_pdf::OutlineTable>();
    clone_send_sync::<docling_pdf::InfoTable>();
    clone_send_sync::<docling_pdf::NamedDestinationTable>();
    clone_send_sync::<docling_pdf::OpenDestinationTable>();
    clone_send_sync::<docling_pdf::AttachmentTable>();
    clone_send_sync::<docling_pdf::ScriptTable>();
    clone_send_sync::<Column<i64>>();
    clone_send_sync::<docling_pdf::Encryption>();
    send_sync::<docling_pdf::Error>();
    send_sync::<docling_pdf::PdfEditor>();
    clone_send_sync::<docling_pdf::PdfEditorPage>();
}

#[test]
fn run_consumed_on_one_thread_cancelled_from_others() {
    setup();
    let parser = Parser::new(ParserOptions {
        threads: 1,
        max_pending_results: 1,
        ..ParserOptions::default()
    })
    .unwrap();
    let source = Source::from_file(fixture("pages.pdf"), None).unwrap();
    let requests: Vec<_> = (0..1000)
        .map(|_| PageRequest::all(parser.load(&source).unwrap()))
        .collect();
    let mut run = parser.run(&requests).unwrap();
    let total = run.total();
    let canceller = run.canceller();
    let seen = AtomicUsize::new(0);
    thread::scope(|s| {
        let seen = &seen;
        let consumer = s.spawn(move || {
            for result in &mut run {
                assert!(result.unwrap().error().is_none());
                seen.fetch_add(1, Ordering::SeqCst);
            }
            run // a cancelled run ends quietly (A4), and stays ended
        });
        while seen.load(Ordering::SeqCst) == 0 {
            thread::yield_now();
        }
        let canceller = &canceller; // shared by reference: Sync
        let cancellers: Vec<_> = (0..2)
            .map(|_| s.spawn(move || canceller.cancel().unwrap()))
            .collect();
        cancellers.into_iter().for_each(|c| c.join().unwrap());
        let mut run = consumer.join().unwrap();
        assert!(run.next().is_none());
    });
    let seen = seen.into_inner() as i64;
    assert!(
        seen >= 1 && seen < total,
        "{seen} of {total} pages: the cancel came too late"
    );
    canceller.cancel().unwrap(); // a no-op on a finished run
    parser.load(&source).unwrap(); // the parser takes loads again
}

#[test]
fn pages_tables_and_columns_cross_threads() {
    setup();
    let parser = Parser::new(ParserOptions {
        threads: 2,
        max_pending_results: 2,
        ..ParserOptions::default()
    })
    .unwrap();
    let doc = parser
        .load(&Source::from_file(fixture("slice.pdf"), None).unwrap())
        .unwrap();
    let pages: Vec<Page> = parser
        .run(&[PageRequest::all(doc)])
        .unwrap()
        .map(|r| r.unwrap().into_page().unwrap())
        .collect();
    drop(parser);
    let page = pages.into_iter().find(|p| p.number() == 1).unwrap();
    let words = thread::spawn(move || page.cells(CellKind::WordCells).unwrap())
        .join()
        .unwrap(); // Page: Send
    let x0 = words.r_x0().unwrap();
    thread::scope(|s| {
        for _ in 0..4 {
            s.spawn(|| {
                assert_eq!(words.text().unwrap().get(1).unwrap(), "world");
                assert!((x0.get(0).unwrap() - 72.0).abs() < 0.01);
            });
        }
    });
}

#[test]
fn one_page_from_several_threads() {
    setup();
    let parser = Parser::new(ParserOptions::default()).unwrap();
    let doc = parser
        .load(&Source::from_file(fixture("images.pdf"), None).unwrap())
        .unwrap();
    let options = DecodeOptions {
        renderable: true,
        keep_image_bytes: true,
        ..DecodeOptions::default()
    };
    let eager = RenderConfig {
        scale: Some(1.0),
        ..RenderConfig::default()
    };
    let pages: Vec<Page> = parser
        .run(&[PageRequest::all(doc).options(options).eager(eager)])
        .unwrap()
        .map(|r| r.unwrap().into_page().unwrap())
        .collect();
    drop(parser);
    let crop = RenderConfig {
        scale: Some(2.0),
        crop: Some(Rect {
            x0: 10.0,
            y0: 10.0,
            x1: 150.0,
            y1: 120.0,
        }),
        ..RenderConfig::default()
    };
    // the eager image, a render that decodes again (scale 2), a crop and the encoded images
    let work = move |page: &Page| -> Vec<Vec<u8>> {
        let mut out = vec![
            page.render(1.0).unwrap().pixels().to_vec(),
            page.render(2.0).unwrap().pixels().to_vec(),
            page.render_with(&crop).unwrap().pixels().to_vec(),
        ];
        let images = page.encoded_images().unwrap();
        out.extend(images.iter().map(|i| i.bytes().to_vec()));
        out
    };
    for page in &pages {
        let serial = work(page);
        let clone = page.clone(); // the same page, retained, on another thread
        let moved = thread::spawn(move || work(&clone));
        thread::scope(|s| {
            let threads: Vec<_> = (0..4).map(|_| s.spawn(|| work(page))).collect();
            for t in threads {
                assert!(t.join().unwrap() == serial, "page {}", page.number());
            }
        });
        assert!(moved.join().unwrap() == serial);
    }
}

#[test]
fn one_document_info_from_several_threads() {
    setup();
    let parser = Parser::new(ParserOptions::default()).unwrap();
    let doc = parser
        .load(&Source::from_file(fixture("docinfo.pdf"), None).unwrap())
        .unwrap();
    let info = parser.document_info(doc).unwrap();
    drop(parser); // the snapshot is detached
    let work = |info: &docling_pdf::DocumentInfo| {
        let titles = info.outline().unwrap().title().unwrap();
        let titles: Vec<String> = titles.iter().map(|t| t.unwrap().to_owned()).collect();
        let names = info.named_destinations().unwrap().name().unwrap();
        let names: Vec<String> = names.iter().map(|t| t.unwrap().to_owned()).collect();
        (
            titles,
            names,
            info.page_label(2).unwrap(),
            info.xmp().map(<[u8]>::to_vec),
        )
    };
    let serial = work(&info);
    assert_eq!(serial.0.len(), 8);
    let clone = info.clone(); // the same info, retained, on another thread
    let moved = thread::spawn(move || work(&clone));
    thread::scope(|s| {
        let threads: Vec<_> = (0..4).map(|_| s.spawn(|| work(&info))).collect();
        for t in threads {
            assert!(t.join().unwrap() == serial);
        }
    });
    assert!(moved.join().unwrap() == serial);
}

#[test]
fn one_editor_from_several_threads() {
    // the C editor serialises every call (4e.1's TSan case); this exercises `Sync` in safe Rust
    setup();
    let source = Source::from_file(fixture("pages.pdf"), None).unwrap();
    let editor = docling_pdf::PdfEditor::open(&source, Default::default()).unwrap();
    thread::scope(|s| {
        for page_no in 1..=4 {
            let editor = &editor;
            s.spawn(move || {
                editor.rotate_page(page_no, 90).unwrap();
                let words = editor.page(page_no, DecodeOptions::default()).unwrap();
                let text = words.cells(CellKind::WordCells).unwrap().text().unwrap();
                assert_eq!(text.get(0).unwrap(), format!("P{page_no}"));
                assert_eq!(editor.get_page(page_no).unwrap().rotation().unwrap(), 90);
            });
        }
    });
    let view = editor.get_page(5).unwrap();
    let moved = thread::spawn(move || (editor.page_count().unwrap(), editor.is_modified())); // dropped there
    assert_eq!(moved.join().unwrap(), (5, true));
    let rotation = thread::spawn(move || view.rotation().unwrap()); // the view keeps the editor
    assert_eq!(rotation.join().unwrap(), 0);
}
