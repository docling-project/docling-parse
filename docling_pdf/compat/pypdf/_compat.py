"""pypdf-compatible argument and result adapters over the public `PdfEditor`.

A reader or writer holds a `docling_pdf.PdfEditor` (`_pdf_editor`, the name
the editor accepts a wrapped document by) and translates pypdf's zero-based
indices, arguments and results to it. PDF semantics live in the editor.
"""

from __future__ import annotations

import json
import math
import operator
import os
from collections.abc import Iterable, Iterator, Sequence
from contextlib import contextmanager
from dataclasses import dataclass
from io import FileIO
from typing import Any

from docling_pdf import (
    DestinationKind,
    DocumentInfo,
    EncryptionAlgorithm,
    InvalidArgumentError,
    InvalidEditError,
    PageLabelStyle,
    PageLayout,
    PdfEditor,
    PdfEditorPage,
    StaleHandleError,
    UnsupportedError,
)
from docling_pdf.compat.pypdf._page import (
    PdfEditablePage,
    PdfPage,
    PdfPages,
    compat_annotation,
)

# pypdf's sentinel for "not given".
_UNSET: Any = object()


@dataclass(frozen=True)
class _Fit:
    fit_type: str = "/Fit"
    fit_args: tuple[float | None, ...] = ()


_DEFAULT_FIT = _Fit()

_DESTINATION_KINDS = {
    DestinationKind.xyz.value: "/XYZ",
    DestinationKind.fit.value: "/Fit",
    DestinationKind.fit_h.value: "/FitH",
    DestinationKind.fit_v.value: "/FitV",
    DestinationKind.fit_r.value: "/FitR",
    DestinationKind.fit_b.value: "/FitB",
    DestinationKind.fit_bh.value: "/FitBH",
    DestinationKind.fit_bv.value: "/FitBV",
}

# The algorithm names of `encrypt`.
_ALGORITHMS = {
    "RC4-40": EncryptionAlgorithm.rc4_40,
    "RC4-128": EncryptionAlgorithm.rc4_128,
    "AES-128": EncryptionAlgorithm.aes_128,
    "AES-256-R5": EncryptionAlgorithm.aes_256_r5,
    "AES-256": EncryptionAlgorithm.aes_256,
}

# pypdf's /PageLayout names (the leading "/" optional) and /S page label
# styles (Q84).
_PAGE_LAYOUTS = {
    "/SinglePage": PageLayout.single_page,
    "/OneColumn": PageLayout.one_column,
    "/TwoColumnLeft": PageLayout.two_column_left,
    "/TwoColumnRight": PageLayout.two_column_right,
    "/TwoPageLeft": PageLayout.two_page_left,
    "/TwoPageRight": PageLayout.two_page_right,
}
_LABEL_STYLES = {
    "/D": PageLabelStyle.decimal,
    "/R": PageLabelStyle.roman_upper,
    "/r": PageLabelStyle.roman_lower,
    "/A": PageLabelStyle.alpha_upper,
    "/a": PageLabelStyle.alpha_lower,
}


def _named(values: dict[str, Any], what: str, name: str) -> Any:
    """A pypdf-style name as the editor's enum; an unknown one is refused by
    name."""
    if name not in values:
        raise InvalidArgumentError(f"unknown {what} {name!r}")
    return values[name]


# /P of an encryption dictionary: bit positions are 1-based (ISO 32000-1,
# table 22).
_PERMISSION_BITS = {
    "print": 3,
    "modify": 4,
    "extract": 5,
    "annotate": 6,
    "fill_forms": 9,
    "accessibility": 10,
    "assemble": 11,
    "print_high_quality": 12,
}


@contextmanager
def _value_errors() -> Iterator[None]:
    """A refused argument as the ValueError the shim has always raised here."""
    try:
        yield
    except InvalidArgumentError as exc:
        raise ValueError(str(exc)) from None


def _destination(row: Any) -> dict[str, Any]:
    """A `DocumentInfo` destination row as the shim has always returned it:
    zero-based "page" (or None), "kind" and "arguments" (None for a PDF
    null)."""
    return {
        "page": row.page - 1 if row.has_page else None,
        "kind": _DESTINATION_KINDS.get(row.kind),
        "arguments": [None if math.isnan(value) else value for value in row.arguments],
    }


def _outline_tree(table: Iterable[Any]) -> list[dict[str, Any]]:
    """The flat `DocumentInfo` outline (depth-first, with levels) as a tree:
    "title", "page" (zero-based or None), "url", "open", "id" (the item's
    object number) and "children"."""
    tree: list[dict[str, Any]] = []
    stack: list[tuple[int, list[dict[str, Any]]]] = [(-1, tree)]
    for item in table:
        node = {
            "title": item.title,
            "page": item.page - 1 if item.has_page else None,
            "url": item.url or None,
            "open": item.open,
            "id": item.object,
            "children": [],
        }
        while stack[-1][0] >= item.level:
            stack.pop()
        stack[-1][1].append(node)
        stack.append((item.level, node["children"]))
    return tree


def _encryption(info: DocumentInfo) -> dict[str, Any] | None:
    encryption = info.encryption
    if not encryption.encrypted:
        return None
    return {
        "revision": encryption.revision,
        "version": encryption.version,
        "permissions": encryption.permissions,
        "stream_method": encryption.stream_method.name,
        "string_method": encryption.string_method.name,
        "file_method": encryption.file_method.name,
    }


def _stale() -> StaleHandleError:
    return StaleHandleError("the page handle belongs to another document")


def _view_index(editor: PdfEditor, view: PdfEditorPage) -> int:
    """The zero-based index of `view` in `editor`; another document's view is stale."""
    try:
        return editor.get_page_no(page=view) - 1
    except InvalidArgumentError:
        # A view of another document, or of the one before open().
        raise _stale() from None


class _PdfReaderCompat:
    _compat_page_class: type[PdfPage] = PdfPage
    _pdf_editor: PdfEditor

    def _compat_open(
        self,
        *,
        stream: Any,
        strict: bool = False,
        password: str | bytes | None = None,
        root_object_recovery_limit: int | None = 10000,
        **options: Any,
    ) -> None:
        if root_object_recovery_limit != 10000:
            raise UnsupportedError(
                "qpdf does not expose pypdf's root-object recovery limit"
            )
        # Another reader, writer or editor is opened as it is now, its own
        # password ignored.
        stream = getattr(stream, "_pdf_editor", stream)
        if isinstance(stream, PdfEditor):
            password = None
        with _value_errors():
            self._pdf_editor = PdfEditor(
                stream, password=password, strict=strict, **options
            )

    def _compat_page(self, index: int) -> PdfPage:
        """The page at a valid zero-based position."""
        return self._compat_page_class(self, self._pdf_editor.get_page(index + 1))

    def _compat_remove_page(self, index: int) -> None:
        raise TypeError(f"{type(self).__name__} is read-only")

    def _compat_existing(self, index: int) -> int:
        """An existing page: 0..len-1, negative counted from the end."""
        count = self._pdf_editor.page_count()
        resolved = index + count if index < 0 else index
        if not 0 <= resolved < count:
            raise IndexError(f"page index {index} out of range for {count} pages")
        return resolved

    def _compat_index(self, page: Any) -> int:
        """The zero-based position of an index or of a current page of this
        document."""
        if isinstance(page, (PdfPage, PdfEditorPage)):
            if not isinstance(page, PdfPage) or page._compat_owner is not self:
                raise _stale()
            return page.index
        return self._compat_existing(page)

    def _compat_info(self) -> DocumentInfo:
        return self._pdf_editor.info()

    def close(self) -> None:
        """Release the document. The object can not be used afterwards."""
        self._pdf_editor.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    @property
    def pdf_header(self) -> str:
        """The first line of the file, for example "%PDF-1.7"."""
        return f"%PDF-{self.pdf_version}"

    @property
    def pdf_version(self) -> str:
        """The PDF version the file declares, for example "1.7"."""
        with self._compat_info() as info:
            return info.pdf_version

    @property
    def is_encrypted(self) -> bool:
        return self.encryption is not None

    @property
    def encryption(self) -> dict[str, Any] | None:
        """The encryption parameters, or None for an unencrypted document.

        `permissions` is the raw /P flag word. The flags are reported, not
        enforced.
        """
        with self._compat_info() as info:
            return _encryption(info)

    @property
    def metadata(self) -> dict[str, str]:
        """The document information dictionary (/Info): Title, Author, ..."""
        with self._compat_info() as info:
            return {entry.key: entry.value for entry in info.info()}

    @property
    def xmp_metadata(self) -> str | None:
        """The XMP metadata packet, or None when the document has none."""
        with self._compat_info() as info:
            return info.xmp_text

    @property
    def permissions(self) -> dict[str, bool] | None:
        """What the user password allows, by name, or None for an unencrypted
        document. The flags are reported, not enforced."""
        encryption = self.encryption
        if encryption is None:
            return None
        flags = encryption["permissions"]
        return {
            name: bool(flags & (1 << (bit - 1)))
            for name, bit in _PERMISSION_BITS.items()
        }

    @property
    def page_layout(self) -> str | None:
        """How pages are laid out when the document opens ("/OneColumn",
        "/TwoPageLeft", ...), or None when the document does not say."""
        with self._compat_info() as info:
            return info.page_layout

    @property
    def page_mode(self) -> str | None:
        """What a viewer shows beside the pages ("/UseOutlines",
        "/FullScreen", ...), or None when the document does not say."""
        with self._compat_info() as info:
            return info.page_mode

    @property
    def viewer_preferences(self) -> dict[str, Any] | None:
        """The viewer preferences dictionary, keyed by PDF name."""
        with self._compat_info() as info:
            text = info.viewer_preferences
        return None if text is None else json.loads(text)

    @property
    def page_labels(self) -> list[str]:
        """The label of every page as a viewer shows it ("i", "ii", "1",
        "A-1", ...); "1", "2", ... when the document defines none."""
        count = self._pdf_editor.page_count()
        with self._compat_info() as info:
            return [info.page_label(page) for page in range(1, count + 1)]

    @property
    def attachment_info(self) -> list[dict[str, Any]]:
        """The embedded files: "name", "filename", "description", "size",
        "mime_type", "creation_date" and "modification_date" of each."""
        with self._compat_info() as info:
            return [
                {
                    "name": item.name,
                    "filename": item.filename,
                    "description": item.description,
                    "size": item.file_size,
                    "mime_type": item.mime_type,
                    "creation_date": item.creation_date,
                    "modification_date": item.modification_date,
                }
                for item in info.attachments()
            ]

    @property
    def attachments(self) -> dict[str, list[bytes]]:
        """The embedded files by name; each value is a list with the file's
        content, the shape pypdf uses."""
        return {
            item["name"]: [self.get_attachment(item["name"])]
            for item in self.attachment_info
        }

    @property
    def javascript(self) -> dict[str, str]:
        """The document-level scripts by name. They are data: docling-pdf
        never runs them."""
        with self._compat_info() as info:
            return {item.name: item.script for item in info.scripts()}

    @property
    def outline(self) -> list[dict[str, Any]]:
        """The document outline (bookmarks) as a tree: each item has "title",
        "page" (zero-based index, or None), "children" and "id"."""
        with self._compat_info() as info:
            return _outline_tree(info.outline())

    @property
    def named_destinations(self) -> dict[str, dict[str, Any]]:
        """Named destinations: name to "page", "kind" and "arguments"."""
        with self._compat_info() as info:
            return {row.name: _destination(row) for row in info.named_destinations()}

    @property
    def open_destination(self) -> dict[str, Any] | None:
        """Where the document opens: "page", "kind" and "arguments", or None
        when it has no open destination."""
        with self._compat_info() as info:
            return next(map(_destination, info.open_destination()), None)

    @property
    def pages(self) -> PdfPages:
        """A zero-based sequence of pages."""
        return PdfPages(self)

    def get_num_pages(self) -> int:
        return len(self.pages)

    def get_page(self, page_number: int) -> PdfPage:
        return self.pages[page_number]

    def get_page_number(self, page: PdfPage) -> int:
        if getattr(page, "_compat_owner", None) is not self:
            raise ValueError("the page belongs to another document")
        return page.index

    def get_pages_showing_field(self, field: Any) -> list[PdfPage]:
        if isinstance(field, str):
            name = field
        else:
            name = field.get("name", field.get("/T", ""))
        try:
            views = self._pdf_editor.get_pages_showing_field(name=str(name))
        except InvalidArgumentError:
            raise KeyError(str(name)) from None
        return [self._compat_page_class(self, view) for view in views]

    @property
    def has_form(self) -> bool:
        return self._pdf_editor.has_form()

    @property
    def has_xfa(self) -> bool:
        return self._pdf_editor.has_xfa()

    def _compat_fields(self) -> dict[str, dict[str, Any]]:
        """The editor's fields by fully qualified name, "pages" zero-based."""
        return {
            name: {**field, "pages": [page - 1 for page in field["pages"]]}
            for name, field in json.loads(self._pdf_editor.get_fields()).items()
        }

    def get_fields(
        self,
        tree=None,
        retval=None,
        fileobj=None,
        stack=_UNSET,
        *,
        _visited=None,
        _depth=0,
        _traversal_state=None,
    ):
        if (
            tree is not None
            or stack is not _UNSET
            or _visited is not None
            or _depth
            or _traversal_state is not None
        ):
            raise UnsupportedError(
                "subtree traversal requires the PDF object editing API"
            )
        fields = self._compat_fields()
        if retval is not None:
            retval.update(fields)
            fields = retval
        if fileobj is not None:
            for name, field in fields.items():
                fileobj.write(f"{name}: {field['value']}\n")
        return fields

    def get_form_text_fields(self, full_qualified_name: bool = False) -> dict[str, Any]:
        fields = {
            name: field["value"]
            for name, field in self._compat_fields().items()
            if field["kind"] == "text"
        }
        if full_qualified_name:
            return fields
        result: dict[str, Any] = {}
        for name, value in fields.items():
            partial = name.rsplit(".", 1)[-1]
            key, suffix = partial, 2
            while key in result:
                key = f"{partial}.{suffix}"
                suffix += 1
            result[key] = value
        return result

    def get_attachment(self, name: str) -> bytes:
        return self._pdf_editor.get_attachment(name=name)


class _PdfWriterCompat(_PdfReaderCompat):
    _compat_page_class = PdfEditablePage

    def _compat_init_writer(
        self,
        *,
        fileobj: Any,
        clone_from: Any,
        incremental: bool,
        full: bool,
        strict: bool,
        keep_initial_header: bool,
        incremental_clone_object_count_limit: int | None,
        incremental_clone_object_id_limit: int | None,
    ) -> bool:
        if incremental or full:
            raise UnsupportedError(
                "incremental output requires the incremental serializer"
            )
        if (
            keep_initial_header
            or incremental_clone_object_count_limit != 500_000
            or incremental_clone_object_id_limit != 1_000_000
        ):
            raise UnsupportedError(
                "header preservation and custom incremental clone limits are unsupported"
            )
        source = clone_from
        if source is None and fileobj is not None and fileobj != "":
            if isinstance(fileobj, (str, os.PathLike)):
                if os.path.isfile(fileobj) and os.path.getsize(fileobj):
                    source = fileobj
            elif (
                hasattr(fileobj, "read")
                and getattr(fileobj, "seekable", lambda: True)()
            ):
                position = fileobj.tell()
                if fileobj.seek(0, 2):
                    source = fileobj
                fileobj.seek(position)
            elif not hasattr(fileobj, "write"):
                source = fileobj
        # As pypdf: page edits leave /PageLabels alone.
        if source is None:
            self._pdf_editor = PdfEditor(preserve_page_labels=False)
        else:
            self._compat_open(stream=source, strict=strict, preserve_page_labels=False)
        return source is not None

    def _compat_remove_page(self, index: int) -> None:
        self._pdf_editor.remove_page(
            self._compat_existing(index) + 1, detach_references=False
        )

    def _compat_position(self, index: int) -> int:
        """An insertion position: 0..len, negative counted from the end."""
        count = self._pdf_editor.page_count()
        position = index + count if index < 0 else index
        if not 0 <= position <= count:
            raise IndexError(f"position {index} out of range for {count} pages")
        return position

    def _compat_sibling_index(self, parent: int | None, before: int) -> int:
        """The position of bookmark `before` among the children of `parent`."""

        def children(items: list[dict[str, Any]]) -> list[dict[str, Any]] | None:
            for node in items:
                if node["id"] == parent:
                    return node["children"]
                found = children(node["children"])
                if found is not None:
                    return found
            return None

        tree = self.outline
        siblings = tree if not parent else children(tree) or []
        for index, node in enumerate(siblings):
            if node["id"] == before:
                return index
        raise InvalidEditError("before must be a bookmark with the same parent")

    def _compat_append(
        self,
        *,
        fileobj: Any,
        outline_item: Any = None,
        pages: Any = None,
        import_outline: bool = True,
        excluded_fields: Any = None,
        position: int | None = None,
    ) -> None:
        if outline_item is not None and not isinstance(outline_item, str):
            if pages is not None:
                raise TypeError("page selection supplied twice")
            pages, outline_item = outline_item, None
        if excluded_fields:
            raise UnsupportedError(
                "excluding imported page keys requires the PDF object editing API"
            )
        at = -1 if position is None else self._compat_position(position)
        if isinstance(pages, (list, range)) and not pages:
            return
        if isinstance(fileobj, (_PdfReaderCompat, PdfEditor)):
            source, opened = fileobj, None
        else:
            # Opened once: counted here, copied from below.
            source = opened = PdfEditor(fileobj, read_only=True)
        try:
            editor = (
                source._pdf_editor if isinstance(source, _PdfReaderCompat) else source
            )
            count = editor.page_count()
            views: list[PdfEditorPage] = []
            if pages is None:
                selected = list(range(count))
            elif isinstance(pages, slice):
                selected = list(range(*pages.indices(count)))
            elif isinstance(pages, tuple):
                selected = list(range(*pages))
            elif hasattr(pages, "indices"):
                selected = list(range(*pages.indices(count)))
            else:
                selected = []
                for page in pages:
                    if isinstance(page, (PdfPage, PdfEditorPage)):
                        if isinstance(page, PdfPage):
                            view, owner = page._compat_view, page._compat_owner
                        else:
                            view, owner = page, editor
                        if owner is not source:
                            raise _stale()
                        views.append(view)
                        index = _view_index(editor, view)
                    else:
                        index = operator.index(page)
                    selected.append(index)
            # The selection was read page by page: each handle must still name
            # the page it named then, in the source that was read (b20).
            for view in views:
                _view_index(editor, view)
            selected = [p + count if p < 0 else p for p in selected]
            if any(p < 0 or p >= count for p in selected):
                raise IndexError("source page index out of range")
            self._pdf_editor.append(
                editor,
                [p + 1 for p in selected],
                before_page_no=None if at < 0 else at + 1,
                import_outline=import_outline,
                outline_item=outline_item,
            )
        finally:
            if opened is not None:
                opened.close()

    def _compat_insert_page(
        self, *, page: Any, index: int | None, excluded_keys: Iterable[str]
    ) -> PdfEditablePage:
        if tuple(excluded_keys):
            raise UnsupportedError(
                "excluding page keys requires the PDF object editing API"
            )
        source = getattr(page, "_compat_view", page)
        if index is None:
            view = self._pdf_editor.add_page(page=source)
        else:
            view = self._pdf_editor.insert_page(
                page=source, before_page_no=self._compat_position(index) + 1
            )
        return PdfEditablePage(self, view)

    def _compat_blank_page(
        self, *, width: float | None, height: float | None, index: int | None
    ) -> PdfEditablePage:
        if width is None or height is None:
            count = self.get_num_pages()
            if not count:
                raise ValueError("width and height are required for the first page")
            position = count - 1 if index is None else min(index, count - 1)
            media = self.pages[position].mediabox
            width = media.width if width is None else width
            height = media.height if height is None else height
        count = self._pdf_editor.page_count()
        before = count + 1 if index is None else self._compat_position(index) + 1
        view = self._pdf_editor.insert_blank_page(
            before, width=float(width), height=float(height)
        )
        return PdfEditablePage(self, view)

    def append(
        self,
        fileobj: Any,
        outline_item: Any = None,
        pages: Any = None,
        import_outline: bool = True,
        excluded_fields: Any = None,
    ) -> None:
        return self._compat_append(
            fileobj=fileobj,
            outline_item=outline_item,
            pages=pages,
            import_outline=import_outline,
            excluded_fields=excluded_fields,
        )

    def merge(
        self,
        position: int | None,
        fileobj: Any,
        outline_item: str | None = None,
        pages: Any = None,
        import_outline: bool = True,
        excluded_fields: Any = (),
    ) -> None:
        return self._compat_append(
            position=position,
            fileobj=fileobj,
            outline_item=outline_item,
            pages=pages,
            import_outline=import_outline,
            excluded_fields=excluded_fields,
        )

    def add_page(self, page: Any, excluded_keys: Iterable[str] = ()) -> PdfEditablePage:
        return self._compat_insert_page(
            page=page, index=None, excluded_keys=excluded_keys
        )

    def insert_page(
        self, page: Any, index: int = 0, excluded_keys: Iterable[str] = ()
    ) -> PdfEditablePage:
        return self._compat_insert_page(
            page=page, index=index, excluded_keys=excluded_keys
        )

    def add_blank_page(
        self, width: float | None = None, height: float | None = None
    ) -> PdfEditablePage:
        return self._compat_blank_page(width=width, height=height, index=None)

    def insert_blank_page(
        self, width: float | None = None, height: float | None = None, index: int = 0
    ) -> PdfEditablePage:
        return self._compat_blank_page(width=width, height=height, index=index)

    def remove_page(self, page: Any, clean: bool = False) -> None:
        self._pdf_editor.remove_page(
            self._compat_index(page) + 1, clean=clean, detach_references=clean
        )

    def add_metadata(self, infos: dict[str, str | None]) -> None:
        self._pdf_editor.add_metadata(infos=dict(infos))

    def set_page_layout(self, layout: str | None) -> None:
        self._pdf_editor.set_page_layout(
            layout=_named(_PAGE_LAYOUTS, "page layout", "/" + layout.removeprefix("/"))
            if layout
            else None
        )

    def set_page_label(
        self,
        page_index_from: int,
        page_index_to: int,
        style: Any = None,
        prefix: str | None = None,
        start: int | None = 0,
    ) -> None:
        self._pdf_editor.set_page_label(
            self._compat_existing(page_index_from) + 1,
            self._compat_existing(page_index_to) + 1,
            style=_named(_LABEL_STYLES, "page label style", style) if style else None,
            prefix=prefix or None,
            start=start or 1,
        )

    def add_named_destination(
        self, title: str, page_number: int, fit: Any = None
    ) -> Any:
        if fit is not None and getattr(fit, "fit_type", "/Fit") != "/Fit":
            raise UnsupportedError("this destination fit mode is not supported")
        self._pdf_editor.add_named_destination(
            title=title, page_no=self._compat_existing(page_number) + 1
        )

    def add_outline_item(
        self,
        title: str,
        page_number: Any,
        parent: Any = None,
        before: Any = None,
        color: Any = None,
        bold: bool = False,
        italic: bool = False,
        fit: Any = _DEFAULT_FIT,
        is_open: bool = True,
    ) -> Any:
        position: dict[str, Any] = {}
        if fit is not None:
            kind = getattr(fit, "fit_type", "/Fit")
            if kind == "/XYZ":
                position.update(zip(("left", "top", "zoom"), fit.fit_args))
            elif kind != "/Fit":
                raise UnsupportedError("this outline fit mode is not supported")
        index = None if page_number is None else self._compat_index(page_number)
        if index is None and any(value is not None for value in position.values()):
            raise ValueError("left, top and zoom need a page_number")
        if not any(value is not None for value in position.values()):
            position = {}
        sibling = None if before is None else self._compat_sibling_index(parent, before)
        try:
            item = self._pdf_editor.add_outline_item(
                title=title,
                page_no=None if index is None else index + 1,
                parent=parent or None,
                color=color,
                bold=bool(bold),
                italic=bool(italic),
                is_open=bool(is_open),
                **position,
            )
        except TypeError as exc:
            # A value of the wrong type is an invalid edit, as the outline
            # spec has always refused it.
            raise InvalidEditError(str(exc)) from None
        if sibling is not None:
            self._pdf_editor.move_outline_item(
                item_id=item, parent=parent or None, index=sibling
            )
        return item

    def set_need_appearances_writer(self, state: bool = True) -> None:
        self._pdf_editor.set_need_appearances_writer(state=bool(state))

    def add_annotation(
        self, page_number: int | PdfPage, annotation: dict[str, Any]
    ) -> dict[str, Any]:
        with _value_errors():
            text = self._pdf_editor.add_annotation(
                self._compat_index(page_number) + 1, annotation=dict(annotation)
            )
        return compat_annotation(json.loads(text))

    def add_uri(
        self,
        page_number: int,
        uri: str,
        rect: Sequence[float],
        border: Sequence[float] | None = None,
    ) -> None:
        self.add_annotation(
            page_number,
            {
                "/Subtype": "/Link",
                "/Rect": [float(value) for value in rect],
                "/Border": list(border) if border is not None else [0, 0, 0],
                "/A": {"/Type": "/Action", "/S": "/URI", "/URI": uri},
            },
        )

    def remove_annotations(self, subtypes: Any) -> None:
        if isinstance(subtypes, str):
            subtypes = [subtypes]
        selected = {s if s.startswith("/") else "/" + s for s in subtypes or ()}
        self._pdf_editor.remove_annotations(subtypes=sorted(selected) or None)

    def remove_links(self) -> None:
        self.remove_annotations("/Link")

    def add_attachment(self, filename: str, data: str | bytes) -> Any:
        content = data.encode("utf-8") if isinstance(data, str) else bytes(data)
        self._pdf_editor.add_attachment(filename=filename, data=content)

    def add_js(self, javascript: str) -> None:
        self._pdf_editor.add_js(javascript=javascript)

    def encrypt(
        self,
        user_password: str | bytes,
        owner_password: str | bytes | None = None,
        use_128bit: bool = True,
        permissions_flag: int = 4294967292,
        *,
        algorithm: str | None = None,
    ) -> None:
        name = algorithm or ("RC4-128" if use_128bit else "RC4-40")
        if name not in _ALGORITHMS:
            raise InvalidEditError(
                f"unknown encryption algorithm {name!r}; expected one of "
                + ", ".join(_ALGORITHMS)
            )
        # pypdf's flag word, cut to the /P bits the editor sets; high-quality
        # printing only with printing.
        flags = int(permissions_flag)
        granted = {
            name: bool(flags & (1 << (bit - 1)))
            for name, bit in _PERMISSION_BITS.items()
        }
        granted["print_high_quality"] &= granted["print"]
        with _value_errors():
            self._pdf_editor.encrypt(
                user_password=user_password,
                owner_password=owner_password,
                algorithm=_ALGORITHMS[name],
                permissions=sum(
                    1 << (bit - 1)
                    for key, bit in _PERMISSION_BITS.items()
                    if granted[key]
                ),
            )

    def write(self, stream: Any) -> tuple[bool, Any]:
        if stream == "":
            raise ValueError("output path is empty")
        self._pdf_editor.write(stream)
        if isinstance(stream, (str, os.PathLike)):
            # A closed file object named after the target, as pypdf returns.
            result = FileIO(os.devnull, "wb")
            result.name = os.fspath(stream)
            result.close()
            return True, result
        if hasattr(stream, "flush"):
            stream.flush()
        return False, stream
