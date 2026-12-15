# Text

A PDF draws text as glyphs at positions; it has no words or lines. docling-pdf builds the char cells from the
glyphs, then the word and line cells from the chars, and cleans the text on the way. This page says what the
clean-up does and which request options change it.

docling-pdf reads text that the PDF contains. It does no text recognition (OCR): a scanned page gives no text.

The examples use small test files: `content.pdf` has a word drawn twice, text under a clip and an en dash;
`visibility.pdf` has text that is shown, text drawn invisibly and text covered by a white box.

## Plain and layout text

A page gives its text in two modes:

- **plain**: the text of the line cells, one per line, joined by newlines;
- **layout**: the word cells laid out on a character grid, which keeps columns, indentation and blank lines.

Plain text needs the line cells and layout text the word cells; with those switched off the text is missing.

## Text clean-up

Some folds always apply to each glyph's text before words and lines are built: the ligatures `ﬀ ﬁ ﬂ ﬃ ﬄ`
become their letters, the typographic spaces become a space, the zero-width characters are removed, the hyphen
variants become `-`, and the curly quotes become `'` and `"`. The spec has the full list
([§6.1, text folds](../api/spec.md#61-requests)).

Four request options change the rest:

| Option | Default | Effect |
|---|---|---|
| `char_normalization` | on | also fold the typographic dashes (U+2012 to U+2015) and the minus sign to `-` |
| `apply_actual_text` | on | use the `/ActualText` a tagged PDF gives for the text drawn under it |
| `keep_glyphs` | off | a glyph without a Unicode mapping reads `GLYPH<...>` instead of `�` |
| `remove_duplicate_cells` | on | drop text drawn twice over itself ([below](#duplicate-removal)) |

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("content.pdf"))
    for options in [{}, {"char_normalization": False}, {"apply_actual_text": False}, {"keep_glyphs": True}]:
        for result in parser.run([dp.PageRequest.pages(doc, [1, 3], **options)]):
            words = result.page.cells(dp.CellKind.word_cells).text()
            print(options, result.page_number, words)
```

<!-- any-order -->
```text
{} 3 ['Twice', 'Replaced', '�']
{} 1 ['Range', '1-2', 'Clipped', 'Tagged', 'Footer', 'Value']
{'char_normalization': False} 1 ['Range', '1–2', 'Clipped', 'Tagged', 'Footer', 'Value']
{'char_normalization': False} 3 ['Twice', 'Replaced', '�']
{'apply_actual_text': False} 3 ['Twice', 'Actual', '�']
{'apply_actual_text': False} 1 ['Range', '1-2', 'Clipped', 'Tagged', 'Footer', 'Value']
{'keep_glyphs': True} 3 ['Twice', 'Replaced', 'GLYPH<name:g123>']
{'keep_glyphs': True} 1 ['Range', '1-2', 'Clipped', 'Tagged', 'Footer', 'Value']
```

Page 1 draws `Range 1–2` with an en dash; page 3 draws `Actual` under the actual text `Replaced`, and a glyph
whose font maps it to no character.

## Duplicate removal

Some producers draw the same text twice, for a bold effect or by accident. With `remove_duplicate_cells` on (the
default), docling-pdf drops the copies before it builds words and lines:

- exact overprints anywhere on the page, and nearby copies on the same line, among the chars. The distance
  allowed grows with the glyph width, so repeated letters in very small text survive;
- then words and lines at nearly the same place: the text and font must match, the clips must be compatible,
  and the matching corners must be closer than 0.5 points and 10% of the smaller box side. A partial text match
  or boxes that only overlap do not count. This pass also catches shifted copies with other lines between
  them, which the char pass leaves.

This changes only the cells; the page still renders every drawing pass. Turn it off with
`remove_duplicate_cells=False` to keep every copy, at every cell level:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("content.pdf"))
    for remove in (True, False):
        for result in parser.run([dp.PageRequest.pages(doc, [3], remove_duplicate_cells=remove)]):
            print(remove, result.page.cells(dp.CellKind.word_cells).text())
```

```text
True ['Twice', 'Replaced', '�']
False ['Twice', 'Twice', 'Replaced', '�']
```

## Clipped text

Some producers fit long text into a table cell by clipping it to the cell's box: the page shows the part that
fits, while the text layer keeps the whole string. Every char, word and line cell carries the box of the clip it
was painted under (`has_clip_bbox`, `clip_x0`, `clip_y0`, `clip_x1`, `clip_y1`), so you can tell which cell a
hidden tail belongs to and cut it if you need to. Two glyphs under different clips, of which one is cut by its
clip, never join into one word or line.

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("content.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1])]):
        for word in result.page.cells(dp.CellKind.word_cells):
            if word.has_clip_bbox:
                print(word.text, "box", round(word.x0, 1), round(word.x1, 1),
                      "clip", round(word.clip_x0, 1), round(word.clip_x1, 1))
```

```text
Clipped box 72.0 112.7 clip 72.0 102.0
```

The page shows about the first 30 points of `Clipped`. Clip paths are tracked even when shapes are not kept;
`keep_clips=False` turns that off.

## Hidden text

Every char, word and line cell says whether its glyphs leave ink on the page: `visibility` is `painted`, or the
reason it is not:

| Visibility | The text |
|---|---|
| `painted` | is filled or stroked |
| `invisible` | uses text rendering mode 3 (neither filled nor stroked), as the text layer of a scanned page does |
| `clip_only` | uses mode 7: it only adds to the clip |
| `clipped_out` | is entirely outside the clip in force |
| `transparent` | is painted with alpha 0 |
| `occluded` | is covered entirely by a later opaque fill or image |

Hidden text is the cells whose visibility is not `painted`. Words and lines never mix painted text with text that
paints nothing.

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("visibility.pdf"))
    for result in parser.run([dp.PageRequest.all(doc)]):
        for word in result.page.cells(dp.CellKind.word_cells):
            print(word.text, word.visibility.name)
```

```text
Shown painted
Hidden invisible
Covered occluded
```

Occlusion is found for an axis-aligned rectangle fill or an image without a mask, fully opaque, in a clip that is
known exactly; it needs the clip, so `keep_shapes` or `keep_clips`. `detect_occluded_text=False` turns it off,
and such text then reads `painted`. When a page is asked whether text touches a box (`intersects`), only painted
text counts.

The visibility values may grow in a later release: code that reads them should treat an unknown value as hidden
text.
