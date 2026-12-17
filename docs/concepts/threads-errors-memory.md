# Threads, errors and memory

## Threads

A parser decodes pages on its own **worker threads**. Its options:

| Option | Default | Meaning |
|---|---|---|
| `threads` | 4 | the number of workers, at least 1 |
| `max_pending_results` | 32 | the most finished pages that wait for you to take them; a slow reader holds back the workers instead of filling memory |
| `release_native_memory_every_n_pages` | 0 (off) | return freed memory to the system after every n-th page; it trims the whole process's heap and helps mostly on long, heavy documents |

`max_pending_results` does not bound the pages being decoded (up to `threads` more), the pages you hold, or the
size of a page.

### Who may call what

- **A parser and its runs** are used by one thread at a time.
- **Cancelling** is the exception: `cancel` and `cancel_document` may be called from any thread, also while
  another thread waits for the next page.
- **Pages, tables, columns and images** are read-only once delivered. Any number of threads may read them at
  once, also one page: its text, its tables, its renders at any scale. Crops of one page at two scales take turns.
- **An editor** may be called from any number of threads; its calls run one at a time.
- `document_info` may be called from another thread during a run.

Python serialises the calls on one parser and releases the interpreter lock during native work, so other Python
threads run while a page decodes or renders. The C++ and Rust types encode these rules: in Rust, `Parser` and
`Run` are `Send` but not `Sync`, while pages, tables and images are `Send + Sync`.

### Cancelling

- **Cancel a run** to drop every page not yet delivered. The run then ends quietly: the iteration stops, with no
  error.
- **Cancel a document** to drop that document's pages; the run goes on with the others.
- Pages a worker has already started finish decoding and are then thrown away, so a new run after a cancel waits
  for them.
- Closing or dropping a run cancels it.

### Which calls take time

The first parser of the process loads the font tables. A load reads the file structure, not the pages. Waiting
for the next result blocks until a page is ready. The first read of a text column builds its index, and the first
text of a mode lays the text out; later reads are immediate. A render draws now, unless it is the eager image.
A few calls work on every call: the shape lines and the connected shape bounds walk the page's shapes (the
connected bounds take time that grows with the square of the number of shapes), the encoded images build their
bytes (some by a JPEG encode), and the document info reads the catalog, the outline, the destinations, the
attachments and the structure tree. A decoded image is decoded into a new pixel buffer on every call, and
releasing a run that is still going cancels it and waits for its workers. In the editor, opening, decoding a page
and writing take time too ([spec §1.4](../api/spec.md#14-threads-blocking-and-memory)).

## Errors

Every failure has a **category** (its status code), a message, and a page number when it names a page.

- In C a call returns the status code and fills an error object.
- In C++ and Python each category raises its own exception type (`PasswordError`, `DamagedError`, ...), all
  derived from one `Error`.
- In Rust every call returns a `Result`, whose `Error` has a `kind`.

The **messages are not stable**: they may change in any release. Tell errors apart by their category and page
number.

### Status codes

| Code | Category | When |
|---:|---|---|
| 0 | ok | success |
| 1 | password | the document is encrypted and the password is missing or wrong |
| 2 | damaged | the file cannot be repaired; a page or image that does not decode |
| 3 | unsupported | a feature the reader does not implement |
| 4 | io | a file is missing or unreadable; the resources folder is missing |
| 5 | unknown | a load or page failure with no finer category |
| 6 | over_limit | a page over a limit: shapes or images over `max_num_lines` or `max_num_bitmaps`, forms nested too deep |
| 10 | invalid_edit | an edit the editor refuses, for example on a read-only editor |
| 11 | stale_handle | an editor page view used after its editor's page list changed |
| 12 | write | writing the document failed |
| 20 | invalid_argument | a wrong, out-of-range or ill-timed argument |
| 21 | missing_content | content the request did not compute, such as a render of a page that is not renderable |
| 22 | closed | a call on a closed object (C++ and Python) |
| 24 | fatal | a run failed outside a page and is over |
| 25 | internal | anything else, including out of memory |

<!-- not-final: cli | the command line's exit status; recheck when the command line is declared stable (1.0) -->

The command line uses the same numbers as its exit status. The spec lists the names in each language
([§1.3](../api/spec.md#13-errors)).

### Page errors

A page that fails to decode is a **page error** in its result, with its category and its page number. The run
goes on with the other pages. Asking the failed result for its page raises (or returns) that error.

## Memory and ownership

Every object owns a share of what it uses and frees it when the last owner lets go:

- **What a run delivered stands on its own.** A page, its tables and columns, and its images stay valid after the
  run, the parser, the document and the source are closed or unloaded.
- **A view keeps its owner alive.** A column keeps its table, the pixels keep their image. So a column read in a
  loop survives an early exit from the loop.
- **Unloading** a document frees its parsed structure, once no run has its pages outstanding.
- A page's **eager image** is shared by the page and every image taken from it. A page's **crop slot** holds one
  page image until `release_render_cache`, a crop at another scale or the page's release.
- **Cancelling** frees the finished pages that were not delivered yet.

Per language:

| | Releasing | Closed objects |
|---|---|---|
| C | `dpdf_<type>_release`; `retain` adds an owner. Requests, render configs and errors have one owner. | a released handle must not be used |
| C++ | destructors; a copy adds an owner; `Parser`, `Run` and `PdfEditor` move only | `close()` and a moved-from object raise `ClosedError` |
| Python | when the last reference goes, or at once with `close()` or `with` | later calls raise `ClosedError` |
| Rust | `Drop`; `Clone` adds an owner; `Parser`, `Run` and `PdfEditor` are not `Clone` | cannot happen |

The spec has the full rules ([§1.2](../api/spec.md#12-ownership)).

## Logging

The library writes log records to stderr. The default level is **error**: failures are reported, routine messages
are not. The levels are info, warning, error and fatal; at **fatal** only fatal records are written.

A **log callback** receives the records instead of stderr. In C, C++ and Rust it is called on the thread that
logs, often a worker, one call at a time; it must not call the library. In Python the records are queued and
delivered on your thread when a docling-pdf call returns.

The log level, the log callback and the resources folder are **process-wide**: set them once, at start-up,
before the first parser. The library never changes the process locale; numbers are read the same under any
locale.
