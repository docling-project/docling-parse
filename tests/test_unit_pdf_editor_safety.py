"""Regressions for page identity, atomic edits and retained PDF references."""

import os
import subprocess
import sys
import textwrap
from io import BytesIO
from typing import Any

import pypdf
import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor, _pdf_images
from docling_pdf.compat.pypdf import PdfReader, PdfWriter
from tests import editor_reads as er
from tests.pdf_builder import build_pdf, content_stream, stream_object
from tests.test_unit_pdf_editor import (
    BLUE,
    FORM,
    THREE,
    TWO,
    WHITE,
    color_at,
    image_bytes,
)

NOTE = {"/Subtype": "/Text", "/Rect": [10, 10, 30, 30]}


@pytest.mark.parametrize(
    "operation",
    [
        lambda writer, page: writer.remove_page(page),
        lambda writer, page: writer.add_annotation(page, NOTE),
        lambda writer, page: writer.add_outline_item("Bookmark", page),
    ],
    ids=["remove-page", "add-annotation", "add-outline-item"],
)
def test_writer_rejects_stale_and_foreign_page_handles(operation):
    with PdfWriter(THREE) as writer, PdfWriter(TWO) as other:
        stale = writer.pages[0]
        writer.insert_blank_page(90, 100, 0)

        for handle in (stale, other.pages[0]):
            with pytest.raises(dp.StaleHandleError):
                operation(writer, handle)

        assert [page.mediabox.width for page in writer.pages] == [90, 200, 210, 220]
        assert not writer.outline
        assert all(not page.annotations for page in writer.pages)
        for read in (lambda: stale.index, lambda: stale.page_number):
            with pytest.raises(dp.StaleHandleError):
                read()


def test_writer_append_checks_handle_owner_and_generation():
    with PdfWriter(THREE) as source, PdfWriter(TWO) as other, PdfWriter() as writer:
        stale = source.pages[2]
        source.remove_page(0)
        for handle in (stale, other.pages[0]):
            with pytest.raises(dp.StaleHandleError):
                writer.append(source, pages=[handle])
        assert not writer.pages

        writer.append(source, pages=[source.pages[1], 0])
        assert [page.extract_text() for page in writer.pages] == ["gamma", "beta"]


def test_writer_rechecks_the_source_after_reading_the_selection():
    with PdfWriter(THREE) as source, PdfWriter() as writer:

        def pages():
            yield source.pages[0]
            source.remove_page(0)

        with pytest.raises(dp.StaleHandleError):
            writer.append(source, pages=pages())
        assert not writer.pages


def test_editor_page_number_fails_after_reopen():
    with PdfEditor(source=THREE) as editor:
        handle = editor.get_page(page_no=1)
        editor.open(TWO)
        assert editor.page_count() == 2
        # The handle stays a view of the previous document, as after close().
        with pytest.raises(dp.InvalidArgumentError, match="another document"):
            editor.get_page_no(page=handle)
        assert handle.page_no == 1


def test_failed_form_batch_does_not_set_an_earlier_field_or_modify_source():
    with PdfEditor(source=FORM) as editor:
        fields = er.fields(editor)
        page = editor.get_page(page_no=1)
        with pytest.raises(dp.Error, match="zz_typo"):
            editor.update_form_field_values(fields={"agree": True, "zz_typo": "bad"})
        assert not editor.is_modified
        assert er.fields(editor) == fields
        assert page.page_no == 1

        original = bytes(editor.to_bytes())
        with pytest.raises(dp.Error, match="zz_typo"):
            editor.update_form_field_values(fields={"agree": True, "zz_typo": "bad"})
        assert bytes(editor.to_bytes()) == original
        assert er.fields(editor) == fields


def test_failed_outline_update_preserves_title_and_destination():
    with PdfEditor(source=THREE) as editor:
        item = editor.add_outline_item(title="Original", page_no=1)
        page = editor.get_page(page_no=1)
        original = bytes(editor.to_bytes())
        outline = er.outline(editor)

        with pytest.raises(TypeError, match="top"):
            editor.update_outline_item(
                item_id=item, title="Changed", page_no=2, top="bad"
            )

        assert er.outline(editor) == outline
        assert bytes(editor.to_bytes()) == original
        assert page.page_no == 1


def test_writer_checks_bookmark_sibling_before_linking_new_bookmark():
    with PdfWriter(THREE) as writer:
        parent = writer.add_outline_item("Parent", 0)
        child = writer.add_outline_item("Child", 1, parent)
        original = writer.outline
        with pytest.raises(dp.InvalidEditError, match="same parent"):
            writer.add_outline_item("Unlinked", 1, before=child)
        assert writer.outline == original
        writer.add_outline_item("First", 1, before=parent)
        assert [item["title"] for item in writer.outline] == ["First", "Parent"]


def test_rejected_scale_leaves_boxes_and_content_unchanged():
    with PdfEditor(source=THREE) as editor:
        page = editor.get_page(page_no=1)
        box = er.box(page.mediabox)
        with pytest.raises(dp.Error, match="invertible"):
            editor.scale_page(page_no=1, sx=5e-7, sy=5e-7)
        assert not editor.is_modified
        assert er.box(page.mediabox) == box

        original = bytes(editor.to_bytes())
        with pytest.raises(dp.Error, match="invertible"):
            editor.scale_page(page_no=1, sx=5e-7, sy=5e-7)
        assert er.box(page.mediabox) == box and page.page_no == 1
        assert er.text(editor, 1) == "alpha"
        assert bytes(editor.to_bytes()) == original


@pytest.mark.parametrize("invalid", ["font", "label"])
def test_rejected_contents_page_leaves_page_tree_and_handles_unchanged(invalid):
    with PdfEditor(source=THREE) as editor:
        editor.add_outline_item(title="Original", page_no=1)
        font: Any = dp.StandardFont.helvetica
        if invalid == "font":
            font = "Invalid font"
        else:
            editor.set_page_label(
                first_page_no=1,
                last_page_no=3,
                style=dp.PageLabelStyle.decimal,
                prefix="李",
            )
        page = editor.get_page(page_no=1)
        original = bytes(editor.to_bytes())
        outline = er.outline(editor)

        with pytest.raises((dp.Error, TypeError)):  # a font outside the enum: TypeError
            editor.add_table_of_contents(font=font, page_size=dp.PageSizeName.a4)

        assert editor.page_count() == 3
        assert er.outline(editor) == outline
        assert bytes(editor.to_bytes()) == original
        assert er.size(page.mediabox)[0] == 200


@pytest.mark.parametrize("invalid", ["decoder", "samples"])
def test_rejected_second_image_frame_leaves_no_page(monkeypatch, invalid):
    first = next(_pdf_images.pictures(image_bytes("RGB", (10, 10), (0, 0, 0), "PNG")))

    def pictures(_):
        yield first
        if invalid == "decoder":
            raise OSError("second frame cannot be decoded")
        yield first._replace(data=b"x")

    monkeypatch.setattr(_pdf_images, "pictures", pictures)
    with PdfEditor(source=THREE) as editor:
        page = editor.get_page(page_no=1)
        original = bytes(editor.to_bytes())
        with pytest.raises(OSError if invalid == "decoder" else dp.Error):
            editor.add_image(image=b"two frames", before_page_no=1)
        assert bytes(editor.to_bytes()) == original
        assert er.size(page.mediabox)[0] == 200 and editor.page_count() == 3


def nested_form_pdf() -> bytes:
    """One shared field, one field on page one, and a shared custom appearance."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /AcroForm 9 0 R >>",
            "<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 /MediaBox [0 0 200 300] >>",
            "<< /Type /Page /Parent 2 0 R /Annots [5 0 R 10 0 R] >>",
            "<< /Type /Page /Parent 2 0 R /Annots [6 0 R] >>",
            "<< /Type /Annot /Subtype /Widget /Parent 7 0 R /P 3 0 R "
            "/Rect [20 30 110 50] /AP << /N 11 0 R >> >>",
            "<< /Type /Annot /Subtype /Widget /Parent 7 0 R /P 4 0 R "
            "/Rect [20 30 110 50] /AP << /N 11 0 R >> >>",
            "<< /FT /Tx /T (shared) /V (survivor) /Kids [5 0 R 6 0 R] /Parent 8 0 R >>",
            "<< /T (group) /Kids [7 0 R 10 0 R] >>",
            "<< /Fields [8 0 R] /CO [10 0 R] >>",
            "<< /Type /Annot /Subtype /Widget /FT /Tx /T (exclusive) /V (deleted-value) "
            "/Parent 8 0 R /P 3 0 R /Rect [30 130 120 150] /AP << /N 11 0 R >> >>",
            stream_object(
                "/Type /XObject /Subtype /Form /BBox [0 0 90 20]",
                b"0 0 1 rg 0 0 90 20 re f",
            ),
        ]
    )


def pdf_reader(editor):
    return pypdf.PdfReader(BytesIO(editor.to_bytes()))


def test_page_removal_prunes_nested_widgets_and_preserves_the_shared_field():
    with PdfEditor(source=nested_form_pdf()) as editor:
        assert er.fields(editor)["group.shared"]["pages"] == [1, 2]
        editor.remove_page(page_no=1)
        fields = er.fields(editor)
        assert list(fields) == ["group.shared"]
        assert fields["group.shared"]["pages"] == [1]
        assert fields["group.shared"]["value"] == "survivor"

        saved = pdf_reader(editor)
        form = saved.trailer["/Root"]["/AcroForm"]
        assert not form["/CO"]
        group = form["/Fields"][0].get_object()
        assert len(group["/Kids"]) == 1
        widget = saved.pages[0]["/Annots"][0].get_object()
        assert widget.raw_get("/Parent") == group["/Kids"][0]
        assert widget.raw_get("/P") == saved.pages[0].indirect_reference
        assert b"deleted-value" not in bytes(editor.to_bytes())


def test_removing_nested_widget_annotations_prunes_the_fields():
    with PdfEditor(source=nested_form_pdf()) as editor:
        assert editor.remove_annotations(subtypes="/Widget") == 3
        assert er.fields(editor) == {}
        saved = pdf_reader(editor)
        assert all("/Annots" not in page for page in saved.pages)
        assert not saved.trailer["/Root"]["/AcroForm"]["/Fields"]


def test_field_page_lookup_tracks_the_live_page_list():
    with PdfEditor(source=nested_form_pdf()) as editor:
        assert [
            p.page_no for p in editor.get_pages_showing_field(name="group.shared")
        ] == [1, 2]
        editor.insert_blank_page(before_page_no=1, width=100, height=100)
        assert not editor.has_form_on_page(page_no=1)
        assert [
            p.page_no for p in editor.get_pages_showing_field(name="group.shared")
        ] == [2, 3]
        editor.remove_annotations(subtypes="/Widget")
        with pytest.raises(dp.InvalidArgumentError, match=r"group\.shared"):
            editor.get_pages_showing_field(name="group.shared")


def test_empty_append_does_not_open_a_source_or_start_an_edit(tmp_path):
    absent = tmp_path / "does-not-exist.pdf"
    with PdfEditor(source=THREE) as editor, PdfWriter(THREE) as writer:
        editor.append(source=absent, page_nos=[])
        writer.append(absent, pages=[])
        assert not editor.is_modified
        assert editor.page_count() == writer.get_num_pages() == 3


def test_imported_streams_survive_source_removal_and_cache_eviction(tmp_path):
    path = tmp_path / "café-東京-𐐀.pdf"
    path.write_bytes(THREE)
    with PdfEditor() as result:
        result.append(source=path, page_nos=[2])
        path.unlink()
        for _ in range(10):
            with PdfEditor(THREE) as source:
                result.append(source=source, page_nos=[1])
        with PdfReader(result.to_bytes()) as saved:
            assert [p.extract_text() for p in saved.pages] == [
                "beta",
                *(["alpha"] * 10),
            ]


def test_parser_opens_a_unicode_path(tmp_path):
    from tests.pdf_builder import loaded_page_count

    path = tmp_path / "café-東京-𐐀.pdf"
    path.write_bytes(THREE)
    assert loaded_page_count(path) == 3


def _run_logging_program(program: str, path) -> subprocess.CompletedProcess:
    return subprocess.run(
        [sys.executable, "-c", textwrap.dedent(program), str(path)],
        check=True,
        capture_output=True,
        text=True,
        timeout=8,
    )


def test_editor_construction_and_import_keep_the_log_callback(tmp_path):
    path = tmp_path / "source.pdf"
    path.write_bytes(THREE)
    # the callback is installed before the editor exists, so nothing after the
    # editor work reconfigures the logger
    result = _run_logging_program(
        """
        import sys
        import docling_pdf as dp
        from docling_pdf import PdfEditor

        dp.set_log_level(dp.LogLevel.info)
        levels = []
        dp.set_log_callback(lambda level, message: levels.append(level))
        with PdfEditor() as editor:
            editor.append(source=sys.argv[1], page_nos=[1])
        levels.clear()
        dp.Parser(threads=1).load(dp.Source.from_file(sys.argv[1]))
        print(sorted({level.name for level in levels}))
        dp.set_log_callback(None)
        """,
        path,
    )
    # the parser's load still reports at the INFO level set before the editor
    assert "'info'" in result.stdout, result.stdout


def test_editor_construction_and_import_keep_stderr_logging(tmp_path):
    path = tmp_path / "source.pdf"
    path.write_bytes(THREE)
    result = _run_logging_program(
        """
        import sys
        import docling_pdf as dp
        from docling_pdf import PdfEditor

        dp.set_log_level(dp.LogLevel.info)
        with PdfEditor() as editor:
            editor.append(source=sys.argv[1], page_nos=[1])
        print("-- load --", file=sys.stderr, flush=True)
        dp.Parser(threads=1).load(dp.Source.from_file(sys.argv[1]))
        """,
        path,
    )
    after_editor = result.stderr.split("-- load --\n", 1)[1]
    # the default stderr sink still writes the load's INFO-severity records
    assert " INFO|" in after_editor, result.stderr


@pytest.mark.skipif(not hasattr(os, "mkfifo"), reason="Requires a POSIX FIFO")
@pytest.mark.parametrize("getter", ["is_modified", "page_count"])
def test_blocked_editor_open_releases_the_gil(tmp_path, getter):
    """An open blocked on its source holds no lock a getter waits for and
    lets other threads run."""
    fifo = tmp_path / "input.pdf"
    os.mkfifo(fifo)
    program = textwrap.dedent(
        """
        import os
        import sys
        from threading import Event, Thread
        from time import sleep

        import docling_pdf as dp
        from docling_pdf import PdfEditor

        editor = PdfEditor()
        loading, querying, queried, heartbeat = Event(), Event(), Event(), Event()
        refused = Event()

        def load():
            loading.set()
            try:
                editor.open(source=sys.argv[1])
            except dp.Error:
                refused.set()

        def query():
            querying.set()
            value = getattr(editor, sys.argv[2])
            if callable(value):
                value()
            queried.set()

        loader = Thread(target=load, daemon=True)
        loader.start()
        assert loading.wait(2)
        sleep(0.1)  # open blocks reading the FIFO
        reader = Thread(target=query, daemon=True)
        reader.start()
        assert querying.wait(2)
        Thread(target=heartbeat.set).start()
        assert heartbeat.wait(2) and queried.wait(2) and loader.is_alive()
        os.close(os.open(sys.argv[1], os.O_WRONLY))
        loader.join(2)
        reader.join(2)
        assert queried.is_set()
        assert refused.is_set()  # the empty FIFO is refused as a load error
        """
    )
    subprocess.run(
        [sys.executable, "-c", program, str(fifo), getter], check=True, timeout=8
    )


def test_editor_open_survives_a_concurrent_source_close():
    """open() loads from its own copy of the Source: a close on another
    thread during the load neither frees what the load reads nor turns a
    wrong password into ClosedError (L225 (A1))."""
    program = textwrap.dedent(
        """
        import copy
        import random
        import sys
        from threading import Timer

        import docling_pdf as dp

        data = open(sys.argv[1], "rb").read()
        editor = dp.PdfEditor()

        def race(keep):
            # A non-ASCII wrong password: the prepared alternatives are tried.
            source = dp.Source.from_bytes(data, "wrong\u00e9")
            kept = copy.copy(source) if keep else None
            timer = Timer(random.random() * 0.0005, source.close)
            timer.start()
            try:
                editor.open(source)
            except dp.PasswordError:
                return True
            except dp.ClosedError:
                return False
            finally:
                timer.join()
                if kept is not None:
                    kept.close()
            raise AssertionError("a wrong password opened the document")

        for _ in range(300):
            race(keep=False)  # the wrapper holds the only reference
        # A second wrapper keeps the source alive: once the load has started,
        # its close cannot affect it.
        assert sum(race(keep=True) for _ in range(100)) > 0
        """
    )
    path = os.path.join(os.path.dirname(__file__), "conformance", "password_aes256.pdf")
    subprocess.run([sys.executable, "-c", program, path], check=True, timeout=120)


@pytest.mark.parametrize("clean", [False, True])
def test_writer_clean_controls_widget_cleanup(clean):
    with PdfWriter(nested_form_pdf()) as writer:
        writer.remove_page(0, clean=clean)
        fields = set(writer.get_fields())
        if clean:
            assert fields == {"group.shared"}
        else:
            assert fields == {"group.shared", "group.exclusive"}


def tagged_pdf_with_page_children() -> bytes:
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /StructTreeRoot 8 0 R /MarkInfo << /Marked true >> >>",
            "<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 /MediaBox [0 0 200 300] "
            "/Resources << /Font << /F1 7 0 R >> >> >>",
            "<< /Type /Page /Parent 2 0 R /StructParents 0 /Contents 5 0 R >>",
            "<< /Type /Page /Parent 2 0 R /StructParents 1 /Contents 6 0 R >>",
            content_stream(
                "/P <</MCID 0>> BDC BT /F1 12 Tf 20 20 Td (removed) Tj ET EMC"
            ),
            content_stream(
                "/P <</MCID 0>> BDC BT /F1 12 Tf 20 20 Td (survives) Tj ET EMC"
            ),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
            "<< /Type /StructTreeRoot /K 9 0 R /ParentTree 12 0 R /IDTree 13 0 R /ParentTreeNextKey 2 >>",
            "<< /Type /StructElem /S /Document /P 8 0 R /Pg 3 0 R /K [10 0 R 11 0 R] >>",
            "<< /Type /StructElem /S /P /P 9 0 R /ID (deleted) /K 0 >>",
            "<< /Type /StructElem /S /P /P 9 0 R /ID (kept) /Pg 4 0 R "
            "/K << /Type /MCR /Pg 4 0 R /MCID 0 >> >>",
            "<< /Nums [0 [10 0 R] 1 [11 0 R]] >>",
            "<< /Names [(deleted) 10 0 R (kept) 11 0 R] >>",
        ]
    )


def test_page_removal_prunes_tagged_tree_and_preserves_sibling_references():
    with PdfEditor(source=tagged_pdf_with_page_children()) as editor:
        editor.remove_page(page_no=1)
        saved = pdf_reader(editor)
        assert len(saved.pages) == 1
        assert saved.pages[0].extract_text() == "survives"

        tree = saved.trailer["/Root"]["/StructTreeRoot"]
        document = tree["/K"]
        assert "/Pg" not in document
        (remaining,) = document["/K"]
        node = remaining.get_object()
        assert node.raw_get("/Pg") == saved.pages[0].indirect_reference
        assert node["/K"].raw_get("/Pg") == saved.pages[0].indirect_reference
        assert tree["/ParentTree"]["/Nums"] == [1, [remaining]]
        assert tree["/IDTree"]["/Names"] == ["kept", remaining]
        page_objects = [
            saved.get_object(number) for number in saved.xref.get(0, {}) if number != 0
        ]
        assert (
            sum(
                isinstance(obj, dict) and obj.get("/Type") == "/Page"
                for obj in page_objects
            )
            == 1
        )


@pytest.mark.parametrize(
    "operation, expected",
    [
        ("translate", [30, 45, 120, 65]),
        ("scale", [40, 15, 220, 25]),
        ("rotation", [30, 90, 50, 180]),
    ],
)
def test_transform_preserves_fields_shared_between_pages(operation, expected):
    with PdfEditor(source=nested_form_pdf()) as editor:
        if operation == "translate":
            editor.transform_page(page_no=1, ctm=(1, 0, 0, 1, 10, 15))
        elif operation == "scale":
            editor.scale_page(page_no=1, sx=2, sy=0.5)
        else:
            editor.rotate_page(page_no=1, angle=90)
            editor.transfer_page_rotation_to_content(page_no=1)

        assert er.fields(editor)["group.shared"]["pages"] == [1, 2]
        saved = pdf_reader(editor)
        first, second = (page["/Annots"][0].get_object() for page in saved.pages)
        assert first.raw_get("/Parent") == second.raw_get("/Parent")
        assert first["/Rect"] == expected
        assert second["/Rect"] == [20, 30, 110, 50]
        assert "/Matrix" in first["/AP"]["/N"]
        assert "/Matrix" not in second["/AP"]["/N"]


def test_widget_rectangle_edit_preserves_custom_appearance():
    pdfium = pytest.importorskip("pypdfium2")
    with PdfEditor(source=nested_form_pdf()) as editor:
        original = pdf_reader(editor).pages[0]["/Annots"][1].get_object()["/AP"]["/N"]
        editor.update_form_field(name="group.exclusive", rect=(35, 125, 125, 145))
        widget = pdf_reader(editor).pages[0]["/Annots"][1].get_object()
        assert widget["/Rect"] == [35, 125, 125, 145]
        assert widget["/AP"]["/N"].get_data() == original.get_data()
        assert widget["/AP"]["/N"]["/BBox"] == original["/BBox"]
        with pdfium.PdfDocument(bytes(editor.to_bytes())) as document:
            document.init_forms()
            image = document[0].render(scale=1).to_pil().convert("RGB")
        assert color_at(image, 40, 128) == BLUE
        assert color_at(image, 40, 148) == WHITE


def test_annotation_transform_moves_quadpoints_with_rectangle():
    with PdfEditor(source=THREE) as editor:
        editor.add_annotation(
            page_no=1,
            annotation={
                "/Subtype": "/Highlight",
                "/Rect": [10, 30, 90, 50],
                "/QuadPoints": [10, 50, 90, 50, 10, 30, 90, 30],
            },
        )
        editor.transform_page(page_no=1, ctm=(1, 0, 0, 1, 20, 40))
        (highlight,) = pdf_reader(editor).pages[0]["/Annots"]
        assert highlight.get_object()["/Rect"] == [30, 70, 110, 90]
        assert highlight.get_object()["/QuadPoints"] == [
            30,
            90,
            110,
            90,
            30,
            70,
            110,
            70,
        ]


def test_nonfinite_dimensions_and_rectangles_are_rejected():
    with PdfEditor(source=FORM) as editor:
        infinity = float("inf")
        with pytest.raises(dp.Error, match="finite"):
            er.add_blank_page(editor, infinity, 100)
        with pytest.raises(dp.Error, match="finite"):
            editor.set_page_box(
                page_no=1, box=dp.PageBox.crop, bounds=(0, 0, infinity, 100)
            )
        with pytest.raises(dp.Error, match="rectangle"):
            editor.add_text_field(page_no=1, name="bad", rect=(0, 0, 90, infinity))
        with pytest.raises(dp.InvalidArgumentError, match="finite"):
            editor.add_image(image=b"", page_size=(100, infinity))
        assert editor.page_count() == 1
        assert set(er.fields(editor)) == {"agree", "name"}
