"""Check the public migration API against pypdf from the dev group."""

import ast
import inspect
import json
import re
from io import BytesIO
from pathlib import Path

import pypdf
import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor, TextMode
from docling_pdf.compat.pypdf import PdfReader, PdfWriter
from tests import editor_reads as er
from tests.pdf_builder import simple_page_pdf
from tests.test_unit_pdf_editor import (
    BLUE,
    BLUE_SQUARE,
    FORM,
    IMAGE,
    RED,
    RED_SQUARE,
    THREE,
    TWO,
    WHITE,
    color_at,
    rendered,
)

READER_API = """
    attachments close get_fields get_form_text_fields get_num_pages get_page
    get_page_number get_pages_showing_field is_encrypted metadata
    named_destinations open_destination outline page_labels page_layout
    page_mode pages pdf_header viewer_preferences xmp_metadata
""".split()
WRITER_API = (
    READER_API
    + """
    add_annotation add_attachment add_blank_page add_js add_metadata
    add_named_destination add_outline_item add_page add_uri append encrypt
    insert_blank_page insert_page merge remove_annotations remove_links
    remove_page set_need_appearances_writer set_page_label set_page_layout write
""".split()
)
PAGE_API = """
    annotations artbox bleedbox cropbox extract_text images mediabox
    page_number rotation trimbox user_unit
""".split()
EDITABLE_PAGE_API = (
    PAGE_API
    + """
    add_transformation merge_page merge_rotated_page merge_scaled_page
    merge_transformed_page merge_translated_page rotate scale scale_by
    scale_to transfer_rotation_to_content
""".split()
)


# The page classes, as the public reader and writer hand them out.
with PdfReader(THREE) as _reader, PdfWriter(THREE) as _writer:
    PdfPage = type(_reader.pages[0])
    PdfEditablePage = type(_writer.pages[0])


def writer_bytes(writer):
    stream = BytesIO()
    writer.write(stream)
    return stream.getvalue()


@pytest.mark.parametrize(
    ("ours", "reference", "names", "constructor"),
    [
        (PdfReader, pypdf.PdfReader, READER_API, True),
        (PdfWriter, pypdf.PdfWriter, WRITER_API, True),
        (PdfPage, pypdf.PageObject, PAGE_API, False),
        (PdfEditablePage, pypdf.PageObject, EDITABLE_PAGE_API, False),
    ],
)
def test_compatibility_method_signatures(ours, reference, names, constructor):
    assert set(names) == {
        name
        for name in dir(ours)
        if not name.startswith("_") and hasattr(reference, name)
    }
    if constructor:
        names = ["__init__", *names]
    for name in names:
        actual_member = getattr(ours, name)
        expected_member = getattr(reference, name)
        if isinstance(expected_member, property):
            assert isinstance(actual_member, property), name
            continue
        assert callable(actual_member) and callable(expected_member), name
        actual = inspect.signature(actual_member).parameters
        expected = dict(inspect.signature(expected_member).parameters)
        if ours is PdfReader and name == "__init__":
            # The native reader delegates cross-reference parsing to qpdf.
            del expected["xref_stream_maximum_entries"]
        assert list(actual) == list(expected), name
        for key, parameter in expected.items():
            other = actual[key]
            assert other.kind == parameter.kind, (name, key)
            if parameter.default is inspect.Parameter.empty:
                assert other.default is inspect.Parameter.empty, (name, key)
            elif parameter.default is None or isinstance(
                parameter.default, (str, int, float, bool, tuple)
            ):
                assert other.default == parameter.default, (name, key)
            elif hasattr(parameter.default, "fit_type"):
                assert other.default.fit_type == parameter.default.fit_type
                assert tuple(other.default.fit_args) == tuple(
                    parameter.default.fit_args
                )
            else:
                assert type(other.default) is type(parameter.default), (name, key)


def test_compatibility_page_sequence():
    with PdfReader(THREE) as reader, PdfWriter(THREE) as writer:
        for document in (reader, writer):
            assert document.get_num_pages() == len(document.pages) == 3
            assert document.get_page_number(document.get_page(1)) == 1
            assert document.pages[-1].page_number == 2
            assert [page.page_number for page in document.pages[:2]] == [0, 1]
            assert document.pages[0].extract_text() == "alpha"
            assert document.pages[0].extract_text(extraction_mode="layout") == "alpha"


def test_editor_extraction_uses_enum_and_includes_edits():
    with PdfEditor(THREE) as editor:
        editor.draw_text(1, text="unsaved", x=50, y=90)
        for mode in TextMode:
            with editor.page(1) as page:
                assert "unsaved" in page.text(mode)
        with PdfReader(editor) as reader:
            assert "unsaved" in reader.pages[0].extract_text()
            assert "unsaved" in reader.pages[0].extract_text(extraction_mode="layout")


def test_editor_inspection_uses_one_based_targets():
    with PdfEditor(source=FORM) as editor:
        parent = editor.add_outline_item(title="Form", page_no=1)
        editor.add_outline_item(
            title="External", page_no=None, parent=parent, url="https://example.org"
        )
        editor.add_named_destination(title="First", page_no=1)
        editor.set_open_destination(page_no=1)
        editor.add_link(page_no=1, rect=(20, 10, 50, 20), target_page_no=1)
        assert er.outline(editor)[0]["page"] == 1
        assert er.outline(editor)[0]["children"][0]["page"] is None
        assert er.named_destinations(editor)["First"]["page"] == 1
        assert er.open_destination(editor)["page"] == 1
        assert er.fields(editor)["agree"]["pages"] == [1]
        assert [
            page.page_no for page in editor.get_pages_showing_field(name="agree")
        ] == [1]
        assert er.annotations(editor.get_page(1))[-1]["page"] == 1
        assert json.loads(editor.root_object)["/OpenAction"][1] == "/Fit"

        with PdfReader(editor.to_bytes()) as reader:
            assert reader.outline[0]["page"] == 0
            assert reader.named_destinations["First"]["page"] == 0
            assert reader.open_destination["page"] == 0
            assert reader.get_fields()["agree"]["pages"] == [0]
            assert reader.pages[0].annotations[-1]["page"] == 0
            # the shim keeps its dictionaries: no editor "index" (5c part 2)
            assert all("index" not in a for a in reader.pages[0].annotations)


@pytest.mark.parametrize("over, expected", [(True, BLUE), (False, RED)])
def test_public_writer_page_merge_positional_arguments(over, expected):
    args = (False,) if over else (False, False)
    with PdfReader(BLUE_SQUARE) as stamp, PdfWriter(RED_SQUARE) as writer:
        assert writer.pages[0].merge_page(stamp.pages[0], *args) is None
        assert color_at(rendered(writer_bytes(writer)), 125, 125) == expected
    writer = pypdf.PdfWriter(clone_from=BytesIO(RED_SQUARE))
    stamp = pypdf.PdfReader(BytesIO(BLUE_SQUARE))
    writer.pages[0].merge_page(stamp.pages[0], *args)
    assert color_at(rendered(writer_bytes(writer)), 125, 125) == expected


def test_writer_merge_expands_transformed_media_box():
    base = simple_page_pdf("")
    matrix = (0, 1, -1, 0, 100, 80)
    with PdfReader(BLUE_SQUARE) as stamp, PdfWriter(base) as writer:
        writer.pages[0].merge_transformed_page(stamp.pages[0], matrix, False, True)
        ours = writer.pages[0].mediabox
        output = writer_bytes(writer)

    reference = pypdf.PdfWriter(clone_from=BytesIO(base))
    stamp = pypdf.PdfReader(BytesIO(BLUE_SQUARE))
    reference.pages[0].merge_transformed_page(stamp.pages[0], matrix, False, True)
    assert ours == tuple(reference.pages[0].mediabox) == (-100, 0, 200, 280)
    assert rendered(output).size == rendered(writer_bytes(reference)).size == (300, 280)

    with PdfReader(BLUE_SQUARE) as stamp, PdfWriter(base) as writer:
        writer.pages[0].merge_translated_page(stamp.pages[0], 35, -5, True, True)
        assert writer.pages[0].mediabox == (0, -5, 235, 200)


def test_writer_merge_clips_to_transformed_crop_box():
    base = simple_page_pdf("")
    with PdfEditor(source=simple_page_pdf("0 0 1 rg 0 0 200 200 re f")) as stamp:
        stamp.set_page_box(page_no=1, box=dp.PageBox.crop, bounds=(60, 60, 150, 150))
        stamp.set_page_box(page_no=1, box=dp.PageBox.trim, bounds=(100, 100, 125, 125))
        source = bytes(stamp.to_bytes())

    for reader_class, writer_class in (
        (PdfReader, PdfWriter),
        (pypdf.PdfReader, pypdf.PdfWriter),
    ):
        stamp = reader_class(BytesIO(source))
        writer = writer_class(clone_from=BytesIO(base))
        writer.pages[0].merge_translated_page(stamp.pages[0], 35, -5)
        image = rendered(writer_bytes(writer))
        assert color_at(image, 105, 70) == BLUE
        assert color_at(image, 80, 65) == WHITE
        assert color_at(image, 192, 80) == WHITE


def test_migration_options_fail_explicitly():
    with PdfReader(THREE) as reader, PdfWriter(TWO) as writer:
        with pytest.raises(dp.UnsupportedError, match="extraction_mode"):
            reader.pages[0].extract_text(visitor_text=lambda *_: None)
        with pytest.raises(dp.UnsupportedError, match="extraction_mode"):
            reader.pages[0].extract_text(layout_mode_space_vertically=False)
        with pytest.raises(dp.UnsupportedError, match="expanding"):
            writer.pages[0].add_transformation((1, 0, 0, 1, 0, 0), expand=True)
        with pytest.raises(dp.UnsupportedError, match="excluding"):
            writer.insert_page(reader.pages[0], excluded_keys=("/Annots",))
        assert writer.get_num_pages() == 2


@pytest.mark.parametrize(
    "kwargs",
    [
        {"incremental": True},
        {"full": True},
        {"keep_initial_header": True},
        {"incremental_clone_object_count_limit": 10},
    ],
)
def test_unsupported_writer_constructor_options(kwargs):
    with pytest.raises(dp.UnsupportedError):
        PdfWriter(**kwargs)


@pytest.mark.parametrize(
    "reader_class, writer_class",
    [(PdfReader, PdfWriter), (pypdf.PdfReader, pypdf.PdfWriter)],
)
def test_public_writer_copies_and_edits_pages(reader_class, writer_class):
    reader = reader_class(BytesIO(THREE))
    writer = writer_class()
    added = writer.add_page(reader.pages[0])
    assert added.rotate(90) is added
    assert writer.insert_page(reader.pages[2], 0).mediabox.width == 220
    assert writer.pages[1].rotation == 90
    writer.remove_page(0)
    output = pypdf.PdfReader(BytesIO(writer_bytes(writer)))
    assert len(output.pages) == 1
    assert output.pages[0].rotation == 90
    assert output.pages[0].extract_text() == "alpha"


def test_append_refuses_views_of_another_document():
    """A view of another editor, or of the document before open(), is stale,
    as in 7.28.0, not the page with its number in the source (L225 (A2))."""
    with PdfEditor(THREE) as source, PdfEditor(TWO) as other:
        for pages in ([other.get_page(2)], [source.get_page(2), other.get_page(1)]):
            with PdfWriter() as writer:
                with pytest.raises(dp.StaleHandleError):
                    writer.append(source, pages=pages)
                assert len(writer.pages) == 0
        before = source.get_page(2)
        source.open(TWO)
        with PdfWriter() as writer:
            with pytest.raises(dp.StaleHandleError):
                writer.append(source, pages=[before])
            assert len(writer.pages) == 0
            writer.append(source, pages=[source.get_page(2)])
            assert [page.extract_text() for page in writer.pages] == ["epsilon"]


@pytest.mark.parametrize("writer_class", [PdfWriter, pypdf.PdfWriter])
def test_positional_pypdf_workflow(writer_class):
    writer = writer_class()
    writer.append(BytesIO(THREE), "Part", (0, 2))
    writer.merge(1, BytesIO(TWO), None, [1])
    writer.insert_blank_page(80, 90, 1)
    writer.add_blank_page()
    assert [float(page.mediabox.width) for page in writer.pages] == [
        200,
        80,
        210,
        210,
        210,
    ]
    stream = BytesIO()
    opened, output = writer.write(stream)
    assert opened is False
    assert output is stream and not output.closed
    assert len(pypdf.PdfReader(BytesIO(stream.getvalue())).pages) == 5


def test_writer_write_path_result(tmp_path):
    writer = PdfWriter(THREE)
    path = tmp_path / "out.pdf"
    opened, stream = writer.write(path)
    assert opened is True
    assert stream.closed is True
    assert str(stream.name) == str(path)
    assert len(PdfReader(path).pages) == 3


@pytest.mark.parametrize(
    ("algorithm", "revision"),
    [("RC4-40", 2), ("RC4-128", 3), ("AES-128", 4), ("AES-256-R5", 5), ("AES-256", 6)],
)
def test_compatibility_encryption_algorithms(algorithm, revision):
    writer = PdfWriter(THREE)
    writer.encrypt("secret", algorithm=algorithm)
    data = writer_bytes(writer)
    reader = pypdf.PdfReader(BytesIO(data), password="secret")
    assert reader.trailer["/Encrypt"]["/R"] == revision
    assert len(reader.pages) == 3


def test_encryption_defaults_differ_at_the_api_boundary():
    writer = PdfWriter(THREE)
    writer.encrypt("secret")
    with PdfReader(writer_bytes(writer), password="secret") as reader:
        assert reader.encryption["revision"] == 3
    with PdfEditor(source=THREE) as editor:
        editor.encrypt(user_password="secret")
        with PdfReader(editor.to_bytes(), password="secret") as reader:
            assert reader.encryption["revision"] == 6


def test_strict_reader_rejects_repaired_input():
    damaged = re.sub(rb"startxref\n[0-9]+", b"startxref\n0", THREE)
    assert len(PdfReader(damaged).pages) == 3
    with pytest.raises(dp.DamagedError):
        PdfReader(damaged, strict=True)


def test_get_pages_showing_field_accepts_returned_field_dictionary():
    with PdfReader(FORM) as reader:
        field = reader.get_fields()["agree"]
        assert reader.get_pages_showing_field(field)[0].index == 0


@pytest.mark.parametrize("clean", [False, True])
def test_remove_page_clean_controls_stray_references(clean):
    source = pypdf.PdfWriter(clone_from=BytesIO(THREE))
    source.root_object[pypdf.generic.NameObject("/CustomPage")] = source.pages[
        1
    ].indirect_reference
    data = BytesIO()
    source.write(data)
    writer = PdfWriter(data)
    writer.remove_page(1, clean=clean)
    reader = pypdf.PdfReader(BytesIO(writer_bytes(writer)))
    target = (
        reader.trailer["/Root"]
        .get("/CustomPage", pypdf.generic.NullObject())
        .get_object()
    )
    if clean:
        assert isinstance(target, pypdf.generic.NullObject)
    else:
        assert target["/Type"] == "/Page"


DESTINATIONS = Path(__file__).parent / "conformance" / "destinations.pdf"


def test_integer_destination_page_is_a_zero_based_index():
    # L114: a bare integer in a destination's page slot is a page index, so
    # compat reports that page 0-based (pypdf would read an object number);
    # the fixture's rows are in tests/conformance/editor4f.tsv
    with PdfReader(DESTINATIONS) as reader:
        assert [(item["title"], item["page"]) for item in reader.outline] == [
            ("Index", 1),
            ("Action", 2),
            ("Negative", None),
        ]
        assert reader.named_destinations["n0"]["page"] == 0
        assert reader.named_destinations["past"]["page"] is None
        assert reader.open_destination["page"] == 2
        links = reader.pages[0].annotations
        assert [link.get("page") for link in links] == [1, 2, None]
    with PdfWriter() as writer:
        writer.append(DESTINATIONS, pages=[2, 1])
        assert [(item["title"], item["page"]) for item in writer.outline] == [
            ("Index", 1),
            ("Action", 0),
        ]


def test_compat_uses_only_the_public_api():
    # Plan §14 "4f" exit: the compat module is built on public docling_pdf
    # names only, and reaches into no editor object's private attributes.
    import docling_pdf

    public = {
        "docling_pdf": {name for name in dir(docling_pdf) if not name.startswith("_")},
    }
    shim = {
        f"docling_pdf.compat.pypdf.{name}"
        for name in ("_compat", "_page", "_reader", "_writer")
    }
    hooks = {"_pdf_editor", "_pdf_editor_page"}  # what the editor accepts compat by
    with docling_pdf.PdfEditor(THREE) as editor:
        private = {
            name
            for target in (editor, editor.get_page(page_no=1))
            for name in dir(target)
            if name.startswith("_") and not name.startswith("__")
        }
    assert not hooks & private

    # The v7 layer the shim no longer uses; its tests move in the next commit.
    base = {"_editor", "_document", "_errors", "_output"}
    files = sorted(
        path
        for path in (Path(docling_pdf.__file__).parent / "compat").rglob("*.py")
        if path.stem not in base
    )
    assert len(files) == 6
    for path in files:
        text = path.read_text(encoding="utf-8")
        assert "_native" not in text and "pdf_parsers" not in text, path
        for node in ast.walk(ast.parse(text)):
            if isinstance(node, ast.Import):
                names = [alias.name for alias in node.names]
                assert not any(n.startswith("docling_pdf") for n in names), path
            elif isinstance(node, ast.ImportFrom) and node.module.startswith(
                "docling_pdf"
            ):
                if node.module.startswith("docling_pdf.compat"):
                    assert node.module in shim | {"docling_pdf.compat.pypdf"}, (
                        path,
                        node.module,
                    )
                    continue
                assert node.module in public, (path, node.module)
                for alias in node.names:
                    assert alias.name in public[node.module], (path, alias.name)
            names = []
            if isinstance(node, ast.Attribute):
                names = [node.attr]
            elif isinstance(node, ast.Constant) and isinstance(node.value, str):
                names = re.findall(r"^_[a-z]\w*$", node.value)
            for name in names:
                if name.startswith("_") and not name.startswith("__"):
                    # compat's own attributes, none of them an editor's
                    assert name.startswith("_compat_") or name in hooks, (path, name)
                    assert name not in private, (path, name)


CONFORMANCE = Path(__file__).parent / "conformance"


@pytest.mark.parametrize(
    "name, password",
    [("password_aes256.pdf", "ﬁx"), ("password_rc4.pdf", "é")],
)
def test_compat_reader_password_forms(name, password):
    # Part 1 candidate 5: the shim's password goes through Source's one
    # preparation (pypdf-written AES-256 "fix" with a ligature, RC4-128 "é").
    path = CONFORMANCE / name
    data = path.read_bytes()
    with dp.PdfEditor(data, password=password) as editor:
        expected = editor.page_count()
    for stream in (path, str(path), data, BytesIO(data)):
        with PdfReader(stream, password=password) as reader:
            assert reader.is_encrypted and len(reader.pages) == expected
            with PdfWriter(clone_from=reader) as writer:
                assert len(writer.pages) == expected
    with pytest.raises(dp.PasswordError) as caught:
        PdfReader(data, password="wrong")
    assert caught.value.password_supplied
    with pytest.raises(dp.PasswordError):
        PdfReader(data)


def test_page_numbers_cross_one_translation():
    # One 0/1 translation, at compat's boundary: after an insert, compat's
    # pages[i] and the editor's page i + 1 are the same page.
    with dp.PdfEditor(THREE) as editor:
        editor.insert_blank_page(1, width=90, height=100)
        with PdfReader(editor) as reader:
            assert [p.mediabox.width for p in reader.pages] == [
                editor.get_page(n).mediabox.x1 for n in (1, 2, 3, 4)
            ]
            assert reader.pages[1].extract_text() == editor.page(2).text() == "alpha"
    with PdfWriter(THREE) as writer:
        writer.insert_blank_page(90, 100, 0)
        page = writer.pages[1]
        assert page.index == 1 and page._pdf_editor_page.page_no == 2
        assert page.extract_text() == "alpha"
        writer.pages[3].rotate(90)
        assert [p.rotation for p in writer.pages] == [0, 0, 0, 90]


# The D2 list (scoping §3.1.3, L187): one test per "works today" row that had
# none, each call through compat.pypdf.


def test_compat_document_reads():
    with PdfEditor(THREE) as editor:
        editor.add_metadata(infos={"Title": "T", "Author": "A"})
        editor.set_xmp_metadata(packet="<x:xmpmeta xmlns:x='adobe:ns:meta/'/>")
        editor.set_page_layout(layout=dp.PageLayout.two_column_left)
        editor.set_page_mode(mode=dp.PageMode.use_outlines)
        editor.set_viewer_preferences(preferences={"/HideToolbar": True})
        editor.set_page_label(1, 3, style=dp.PageLabelStyle.roman_lower)
        editor.add_attachment(filename="a.txt", data=b"hello", description="d")
        editor.add_js(javascript="app.alert(1)", name="hi")
        editor.encrypt(user_password="pw", allow_modify=False)
        source = editor.source()
    with PdfReader(source) as reader:
        assert reader.metadata == {"Author": "A", "Title": "T"}
        assert reader.xmp_metadata == "<x:xmpmeta xmlns:x='adobe:ns:meta/'/>"
        assert reader.is_encrypted
        assert reader.encryption["revision"] == 6
        assert reader.encryption["permissions"] == -12
        assert reader.permissions == dict.fromkeys(reader.permissions, True) | {
            "modify": False
        }
        assert reader.pdf_header == "%PDF-1.7"
        assert reader.page_labels == ["i", "ii", "iii"]
        assert reader.page_layout == "/TwoColumnLeft"
        assert reader.page_mode == "/UseOutlines"
        assert reader.viewer_preferences == {"/HideToolbar": True}
        assert reader.attachments == {"a.txt": [b"hello"]}
        (info,) = reader.attachment_info
        assert (info["name"], info["description"], info["size"]) == ("a.txt", "d", 5)
        assert reader.get_attachment("a.txt") == b"hello"
        assert reader.javascript == {"hi": "app.alert(1)"}


def test_compat_page_reads():
    with PdfReader(IMAGE) as reader:
        page = reader.pages[0]
        box = page.mediabox
        assert tuple(box) == (0.0, 0.0, 200.0, 300.0)
        assert (box.width, box.height) == (200.0, 300.0)
        assert (box.left, box.bottom, box.right, box.top) == tuple(box)
        for other in (page.cropbox, page.bleedbox, page.trimbox, page.artbox):
            assert other == box
        assert (page.rotation, page.user_unit) == (0, 1.0)
        (image,) = page.images
        assert image.name == "/Im1"
        assert len(image.data) == 12
        assert image.to_pil().size == (2, 2)
        assert page.annotations == []


def test_compat_writer_document_edits():
    with PdfWriter(THREE) as writer:
        writer.add_metadata({"/Title": "W"})
        writer.set_page_layout("/SinglePage")
        writer.set_page_label(0, 1, "/R", "P-")
        writer.add_named_destination("dest", 2)
        top = writer.add_outline_item("Top", 0)
        writer.add_outline_item("Child", 1, parent=top)
        data = writer_bytes(writer)
    with PdfReader(data) as reader:
        assert reader.metadata["Title"] == "W"
        assert reader.page_layout == "/SinglePage"
        assert reader.page_labels == ["P-I", "P-II", "3"]
        assert reader.named_destinations == {
            "dest": {"page": 2, "kind": "/Fit", "arguments": []}
        }
        [item] = reader.outline
        assert (item["title"], item["page"]) == ("Top", 0)
        assert [(c["title"], c["page"]) for c in item["children"]] == [("Child", 1)]
    independent = pypdf.PdfReader(BytesIO(data))
    assert independent.metadata["/Title"] == "W"
    assert independent.page_labels == ["P-I", "P-II", "3"]

    with PdfWriter(FORM) as writer:
        writer.set_need_appearances_writer(True)
        form = pypdf.PdfReader(BytesIO(writer_bytes(writer))).trailer["/Root"]
        assert bool(form["/AcroForm"]["/NeedAppearances"])


def test_compat_writer_maps_pypdf_names_to_the_editor_enums():
    # Q84: the editor takes typed value sets; pypdf's names are mapped here, an
    # unknown one refused by name (L247 (2))
    with PdfWriter(THREE) as writer:
        writer.set_page_layout("TwoPageLeft")  # the "/" optional, as before
        writer.set_page_label(0, 0, "/a")
        writer.pages[1].cropbox = (10, 10, 100, 100)
        with pytest.raises(dp.InvalidArgumentError, match="'/Sideways'"):
            writer.set_page_layout("/Sideways")
        with pytest.raises(dp.InvalidArgumentError, match="'/X'"):
            writer.set_page_label(0, 0, "/X")
        data = writer_bytes(writer)
    with PdfReader(data) as reader:
        assert reader.page_layout == "/TwoPageLeft"
        assert reader.page_labels[0] == "a"
        assert reader.pages[1].cropbox == (10, 10, 100, 100)


def test_compat_writer_annotations():
    from pypdf.annotations import FreeText, Link

    def subtypes(document):
        return [[a["/Subtype"] for a in page.annotations] for page in document.pages]

    with PdfWriter(THREE) as writer:
        writer.add_annotation(
            0, {"/Subtype": "/Text", "/Rect": [1, 1, 9, 9], "/Contents": "n"}
        )
        writer.add_annotation(0, Link(rect=(10, 10, 20, 20), target_page_index=2))
        writer.add_annotation(1, FreeText(text="free", rect=(10, 10, 90, 40)))
        writer.add_uri(1, "https://example.org", (30, 30, 40, 40))
        writer.add_attachment("b.txt", "text")
        writer.add_js("app.alert(2)")
        with PdfReader(writer_bytes(writer)) as reader:
            assert subtypes(reader) == [["/Text", "/Link"], ["/FreeText", "/Link"], []]
            assert reader.pages[1].annotations[1]["/A"]["/URI"] == (
                "https://example.org"
            )
            assert reader.attachments == {"b.txt": [b"text"]}
            assert list(reader.javascript.values()) == ["app.alert(2)"]
        writer.remove_links()
        assert subtypes(writer) == [["/Text"], ["/FreeText"], []]
        writer.remove_annotations("/FreeText")
        assert subtypes(writer) == [["/Text"], [], []]
        writer.remove_annotations(None)
        assert subtypes(writer) == [[], [], []]
