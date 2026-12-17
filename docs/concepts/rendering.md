# Rendering

docling-pdf renders pages to images: 8-bit RGBA, straight alpha, rows from top to bottom as the page is
displayed. It is the only pixel format.

## Renderable pages

A page can be rendered only when its request was **renderable**. A renderable page keeps what drawing needs, the
embedded fonts and the image samples, which a parse-only page skips. Rendering a page that is not renderable is
the error `MISSING_CONTENT`. A renderable request also needs the shapes, the image placements and at least one
of the cell tables, since a render draws them all.

## Scale and canvas size

The **scale** is in multiples of 72 pixels per inch: scale 1 gives one pixel per point, scale 2 gives 144 pixels
per inch. Instead of a scale, a **canvas size** in pixels may be given: a width, a height, or both; a side given
as 0 follows from the other and the page's shape. Without either, the page renders at scale 1.

A **render configuration** holds the scale or the canvas size and the other options: switches for text, shapes,
shadings, non-rectangular clips and soft masks, the thinnest stroke, the font look-up, a few debugging overlays,
and a crop ([spec §7](../api/spec.md#7-page)).

## Rendering now or on the worker

A page can be rendered in two ways, which give the same pixels:

- **later**, by calling `render` on the page, on your thread, at any scale and as often as needed;
- **eagerly**, by giving the request a render configuration (`eager`). Each worker renders its page right after
  decoding it, so the image is ready when the page arrives. A later `render` with the same canvas size and
  options returns that image at once, without drawing again.

Eager rendering moves the work onto the worker threads, which is faster when every page is rendered once at a
known scale. Rendering later suits renders that depend on what the page holds. The page keeps its eager image
until the page is released.

## Crops

There are two ways to render part of a page:

- a render configuration with a **crop** box renders the whole page and keeps that region;
- the page's **crop** call (`crop(rect, scale)`) renders the region at a scale. At the eager scale it cuts the
  region from the eager image. At another scale it renders the page once into a slot the page keeps, and later
  crops at that scale reuse it; a crop at a new scale replaces the slot. `release_render_cache` frees it.

The crop box is in the page's coordinates: points, origin at the bottom-left of the page
([coordinates](documents-and-pages.md#coordinates)). Two threads may crop the same page; crops at two scales then
render in turn.

## Images in a page

The images table lists each placement of an image on the page: its box, the part a clip leaves visible and the
image's size in samples. Two calls give the image itself:

- the **decoded image** of a placement: its samples decoded into RGBA pixels at their own resolution, in the same
  colours a render uses. It needs a renderable request or `keep_image_bytes`.
- the **encoded image**: the image as encoded bytes, with their format (JPEG, JPEG 2000, JBIG2, CCITT or raw
  samples) and colour model. It needs `keep_image_bytes`. These are not always the bytes the PDF stores. JPEG 2000,
  JBIG2 and CCITT images keep their codec bytes, after any extra compression the PDF wraps around them is removed;
  so does a JPEG image unless its colours need correcting: then it is encoded again. An image whose samples are
  compressed with Flate (zlib) only is encoded as JPEG, which loses some detail. Other
  images give their samples, uncompressed. Some of these bytes are not usable as files on their own: JBIG2 bytes
  come without their shared data and CCITT bytes without their parameters. The decoded image
  gives pixels for these too; it refuses only images of 16 bits per component and Lab colour images
  ([spec §9](../api/spec.md#9-image)).

## Fonts

A PDF may name a font without embedding it. The renderer then draws the text with a font installed on the
machine, chosen by name. So the same page can look different on two machines, and on a machine without fonts,
such as a small container, text may render as empty boxes. Installing the usual font packages, and pinning the
fallback fonts with the `DOCLING_PDF_*_FALLBACK_FONT` variables, is described in
[system fonts](../getting_started/installation.md#system-fonts).

The render options `resolve_fonts` (look fonts up among the installed ones) and `use_embedded_fonts` (draw with
the font a PDF embeds) change this choice.
