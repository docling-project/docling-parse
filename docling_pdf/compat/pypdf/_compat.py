"""pypdf-compatible argument and result adapters over the public `PdfEditor`.

A reader or writer holds a `docling_pdf.PdfEditor` (`_pdf_editor`, the name
the editor accepts a wrapped document by) and translates pypdf's zero-based
indices, arguments and results to it. PDF semantics live in the editor.
"""

from __future__ import annotations

import operator
import os
from collections.abc import Iterable, Sequence
from dataclasses import dataclass
from io import FileIO
from typing import Any

from docling_pdf.compat.pypdf._editor import PdfEditor, PdfEditorPage
from docling_pdf.compat.pypdf._errors import (
    PdfEditError,
    PdfEditErrorCategory,
    PdfStaleHandleError,
    PdfUnsupportedError,
)
from docling_pdf.compat.pypdf._page import (
    PdfEditablePage,
    PdfPage,
    PdfPages,
    zero_based_target,
)

# pypdf's sentinel for "not given".
_UNSET: Any = object()


@dataclass(frozen=True)
class _Fit:
    fit_type: str = "/Fit"
    fit_args: tuple[float | None, ...] = ()


_DEFAULT_FIT = _Fit()


def _zero_based_outline(items: list[dict[str, Any]]) -> list[dict[str, Any]]:
    return [
        {
            **zero_based_target(item),
            "children": _zero_based_outline(item["children"]),
        }
        for item in items
    ]


def _delegated(name: str) -> property:
    """A read-only property that returns the editor's property of that name."""
    return property(
        lambda self: getattr(self._pdf_editor, name),
        doc=getattr(PdfEditor, name).__doc__,
    )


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
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "qpdf does not expose pypdf's root-object recovery limit",
            )
        self._pdf_editor = PdfEditor(
            source=stream, password=password, strict=strict, **options
        )

    def _compat_page(self, index: int) -> PdfPage:
        """The page at a valid zero-based position."""
        return self._compat_page_class(
            self, self._pdf_editor.get_page(page_no=index + 1)
        )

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
                raise PdfStaleHandleError(
                    PdfEditErrorCategory.STALE_HANDLE,
                    "the page handle belongs to another document",
                )
            return page.index
        return self._compat_existing(page)

    def close(self) -> None:
        """Release the document. The object can not be used afterwards."""
        self._pdf_editor.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    pdf_header = _delegated("pdf_header")
    pdf_version = _delegated("pdf_version")
    is_encrypted = _delegated("is_encrypted")
    encryption = _delegated("encryption")
    metadata = _delegated("metadata")
    xmp_metadata = _delegated("xmp_metadata")
    permissions = _delegated("permissions")
    page_layout = _delegated("page_layout")
    page_mode = _delegated("page_mode")
    viewer_preferences = _delegated("viewer_preferences")
    page_labels = _delegated("page_labels")
    attachment_info = _delegated("attachment_info")
    attachments = _delegated("attachments")
    javascript = _delegated("javascript")

    @property
    def outline(self) -> list[dict[str, Any]]:
        """The document outline (bookmarks) as a tree: each item has "title",
        "page" (zero-based index, or None), "children" and "id"."""
        return _zero_based_outline(self._pdf_editor.outline)

    @property
    def named_destinations(self) -> dict[str, dict[str, Any]]:
        """Named destinations: name to "page", "kind" and "arguments"."""
        return {
            name: zero_based_target(target)
            for name, target in self._pdf_editor.named_destinations.items()
        }

    @property
    def open_destination(self) -> dict[str, Any] | None:
        """Where the document opens: "page", "kind" and "arguments", or None
        when it has no open destination."""
        target = self._pdf_editor.open_destination
        return None if target is None else zero_based_target(target)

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
        return [
            self._compat_page_class(self, view)
            for view in self._pdf_editor.get_pages_showing_field(name=str(name))
        ]

    @property
    def has_form(self) -> bool:
        return self._pdf_editor.has_form()

    @property
    def has_xfa(self) -> bool:
        return self._pdf_editor.has_xfa()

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
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "subtree traversal requires the PDF object editing API",
            )
        # The editor's fields with zero-based "pages" and without its "bboxes".
        fields = {
            name: {
                **{key: value for key, value in field.items() if key != "bboxes"},
                "pages": [page - 1 for page in field["pages"]],
            }
            for name, field in self._pdf_editor.get_fields().items()
        }
        if retval is not None:
            retval.update(fields)
            fields = retval
        if fileobj is not None:
            for name, field in fields.items():
                fileobj.write(f"{name}: {field['value']}\n")
        return fields

    def get_form_text_fields(self, full_qualified_name: bool = False) -> dict[str, Any]:
        fields = self._pdf_editor.get_form_text_fields()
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
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "incremental output requires the incremental serializer",
            )
        if (
            keep_initial_header
            or incremental_clone_object_count_limit != 500_000
            or incremental_clone_object_id_limit != 1_000_000
        ):
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "header preservation and custom incremental clone limits are unsupported",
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
            page_no=self._compat_existing(index) + 1, detach_references=False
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

        tree = self._pdf_editor.outline
        siblings = tree if not parent else children(tree) or []
        for index, node in enumerate(siblings):
            if node["id"] == before:
                return index
        raise PdfEditError(
            PdfEditErrorCategory.INVALID_EDIT,
            "before must be a bookmark with the same parent",
        )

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
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "excluding imported page keys requires the PDF object editing API",
            )
        at = -1 if position is None else self._compat_position(position)
        if isinstance(pages, (list, range)) and not pages:
            return
        if isinstance(fileobj, (_PdfReaderCompat, PdfEditor)):
            source, opened = fileobj, None
        else:
            # Opened once: counted here, copied from below.
            source = opened = PdfEditor(source=fileobj, read_only=True)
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
                            view, owner = page._pdf_editor_page, page._compat_owner
                        else:
                            view, owner = page, editor
                        if owner is not source:
                            raise PdfStaleHandleError(
                                PdfEditErrorCategory.STALE_HANDLE,
                                "the page handle belongs to another document",
                            )
                        try:
                            index = editor.get_page_no(page=view) - 1
                        except ValueError:
                            raise PdfStaleHandleError(
                                PdfEditErrorCategory.STALE_HANDLE,
                                "the page handle belongs to another document",
                            ) from None
                        views.append(view)
                    else:
                        index = operator.index(page)
                    selected.append(index)
            # The selection was read page by page: each handle must still name
            # the page it named then, in the source that was read (b20).
            for view in views:
                _ = view.page_no
            selected = [p + count if p < 0 else p for p in selected]
            if any(p < 0 or p >= count for p in selected):
                raise IndexError("source page index out of range")
            self._pdf_editor.append(
                source=source,
                page_nos=[p + 1 for p in selected],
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
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "excluding page keys requires the PDF object editing API",
            )
        if index is None:
            view = self._pdf_editor.add_page(page=page)
        else:
            view = self._pdf_editor.insert_page(
                page=page, before_page_no=self._compat_position(index) + 1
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
            box = self.pages[position].mediabox
            width = box.width if width is None else width
            height = box.height if height is None else height
        if index is None:
            view = self._pdf_editor.add_blank_page(width=width, height=height)
        else:
            view = self._pdf_editor.insert_blank_page(
                before_page_no=self._compat_position(index) + 1,
                width=width,
                height=height,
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
            page_no=self._compat_index(page) + 1,
            clean=clean,
            detach_references=clean,
        )

    def add_metadata(self, infos: dict[str, str | None]) -> None:
        return self._pdf_editor.add_metadata(infos=infos)

    def set_page_layout(self, layout: str | None) -> None:
        return self._pdf_editor.set_page_layout(layout=layout)

    def set_page_label(
        self,
        page_index_from: int,
        page_index_to: int,
        style: Any = None,
        prefix: str | None = None,
        start: int | None = 0,
    ) -> None:
        self._pdf_editor.set_page_label(
            first_page_no=self._compat_existing(page_index_from) + 1,
            last_page_no=self._compat_existing(page_index_to) + 1,
            style=style,
            prefix=prefix,
            start=start or 1,
        )

    def add_named_destination(
        self, title: str, page_number: int, fit: Any = None
    ) -> Any:
        if fit is not None and getattr(fit, "fit_type", "/Fit") != "/Fit":
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "this destination fit mode is not supported",
            )
        return self._pdf_editor.add_named_destination(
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
        options: dict[str, Any] = {}
        if fit is not None:
            kind = getattr(fit, "fit_type", "/Fit")
            if kind == "/XYZ":
                options.update(zip(("left", "top", "zoom"), fit.fit_args))
            elif kind != "/Fit":
                raise PdfUnsupportedError(
                    PdfEditErrorCategory.UNSUPPORTED,
                    "this outline fit mode is not supported",
                )
        index = None if page_number is None else self._compat_index(page_number)
        position = (
            None if before is None else self._compat_sibling_index(parent, before)
        )
        item = self._pdf_editor.add_outline_item(
            title=title,
            page_no=None if index is None else index + 1,
            parent=parent,
            color=color,
            bold=bold,
            italic=italic,
            is_open=is_open,
            **options,
        )
        if position is not None:
            self._pdf_editor.move_outline_item(
                item_id=item, parent=parent, index=position
            )
        return item

    def set_need_appearances_writer(self, state: bool = True) -> None:
        return self._pdf_editor.set_need_appearances_writer(state=state)

    def add_annotation(
        self, page_number: int | PdfPage, annotation: dict[str, Any]
    ) -> dict[str, Any]:
        return zero_based_target(
            self._pdf_editor.add_annotation(
                page_no=self._compat_index(page_number) + 1, annotation=annotation
            )
        )

    def add_uri(
        self,
        page_number: int,
        uri: str,
        rect: Sequence[float],
        border: Sequence[float] | None = None,
    ) -> None:
        return self._pdf_editor.add_uri(
            page_no=self._compat_index(page_number) + 1,
            uri=uri,
            rect=rect,
            border=border,
        )

    def remove_annotations(self, subtypes: Any) -> None:
        self._pdf_editor.remove_annotations(subtypes=subtypes)

    def remove_links(self) -> None:
        self._pdf_editor.remove_links()

    def add_attachment(self, filename: str, data: str | bytes) -> Any:
        return self._pdf_editor.add_attachment(filename=filename, data=data)

    def add_js(self, javascript: str) -> None:
        return self._pdf_editor.add_js(javascript=javascript)

    def encrypt(
        self,
        user_password: str | bytes,
        owner_password: str | bytes | None = None,
        use_128bit: bool = True,
        permissions_flag: int = 4294967292,
        *,
        algorithm: str | None = None,
    ) -> None:
        flags = int(permissions_flag)
        self._pdf_editor.encrypt(
            user_password=user_password,
            owner_password=owner_password,
            algorithm=algorithm or ("RC4-128" if use_128bit else "RC4-40"),
            allow_print=(True if flags & 2048 else "low") if flags & 4 else False,
            allow_modify=bool(flags & 8),
            allow_extract=bool(flags & 16),
            allow_annotate=bool(flags & 32),
            allow_fill_forms=bool(flags & 256),
            allow_accessibility=bool(flags & 512),
            allow_assemble=bool(flags & 1024),
        )

    def write(self, stream: Any) -> tuple[bool, Any]:
        if stream == "":
            raise ValueError("output path is empty")
        self._pdf_editor.write(target=stream)
        if isinstance(stream, (str, os.PathLike)):
            # A closed file object named after the target, as pypdf returns.
            result = FileIO(os.devnull, "wb")
            result.name = os.fspath(stream)
            result.close()
            return True, result
        if hasattr(stream, "flush"):
            stream.flush()
        return False, stream
