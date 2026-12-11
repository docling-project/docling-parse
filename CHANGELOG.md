## [v7.29.1](https://github.com/docling-project/docling-parse/releases/tag/v7.29.1) - 2026-12-11

### Fix

* Drop shapes entirely outside page bounds ([#519](https://github.com/docling-project/docling-parse/issues/519)) ([`60a43e4`](https://github.com/docling-project/docling-parse/commit/60a43e41570d60278d0e4c673c9d282cc2195c18))
* Open RC4 and AES-128 PDFs with a non-ASCII password ([#521](https://github.com/docling-project/docling-parse/issues/521)) ([`03e97a3`](https://github.com/docling-project/docling-parse/commit/03e97a34ef988f8e23e686f5c97ccdc4f6bcb3ee))
* **text:** Join right-to-left runs of mixed Persian and Latin digits ([#518](https://github.com/docling-project/docling-parse/issues/518)) ([`06c9034`](https://github.com/docling-project/docling-parse/commit/06c9034d15bb62c649bd4880fa5cdb0369d7a2e2))
* **text:** Keep the zero-width non-joiner in Persian words ([#516](https://github.com/docling-project/docling-parse/issues/516)) ([`a7fab1c`](https://github.com/docling-project/docling-parse/commit/a7fab1cef68748daa402d973f9c56ade44a68a9e))

## [v7.29.0](https://github.com/docling-project/docling-parse/releases/tag/v7.29.0) - 2026-12-08

### Feature

* **text:** Decide per-glyph visibility (rendering mode, clipping, transparency, occlusion) and export visibility ([#501](https://github.com/docling-project/docling-parse/issues/501)) ([`074afd4`](https://github.com/docling-project/docling-parse/commit/074afd4ec5e5c0896bfdcce0e8a43bfc1f26e216))
* Add complex shading and update quality benchmarks ([#493](https://github.com/docling-project/docling-parse/issues/493)) ([`6f7de18`](https://github.com/docling-project/docling-parse/commit/6f7de18cbbac8ab25f5a083c3aa215b309400d18))

### Fix

* **fonts:** Keep the /ToUnicode mapping after an unclosed `<<` ([#512](https://github.com/docling-project/docling-parse/issues/512)) ([`466f034`](https://github.com/docling-project/docling-parse/commit/466f034958ec4c2995216db89d796ec6748777aa))
* Join right-to-left line runs that Word paints out of order ([#503](https://github.com/docling-project/docling-parse/issues/503)) ([`0bd5dcb`](https://github.com/docling-project/docling-parse/commit/0bd5dcb10d6af1b4353782fe5bfe009b9108c90e))
* Read /Rotate, /CropBox and /Resources that a page inherits from the page tree ([#510](https://github.com/docling-project/docling-parse/issues/510)) ([`63a79a3`](https://github.com/docling-project/docling-parse/commit/63a79a3a59af7250be4d546468137248b95fbdd2))
* **text:** Read glyphs repainted before a line continues once ([#499](https://github.com/docling-project/docling-parse/issues/499)) ([`89f3c4b`](https://github.com/docling-project/docling-parse/commit/89f3c4b175e13ad9f3fd3ad329836e64d8a22a20))
* Drop off-page cells and images in one pass ([#507](https://github.com/docling-project/docling-parse/issues/507)) ([`9b1683f`](https://github.com/docling-project/docling-parse/commit/9b1683f99b4987b842dfe2a0e416d93e363710fb))
* Keep a letter and its combining mark together in /ActualText spans ([#502](https://github.com/docling-project/docling-parse/issues/502)) ([`b3044fa`](https://github.com/docling-project/docling-parse/commit/b3044fa5a83c3fff72a3663529334d208c6df6ba))
* **fonts:** Ignore a /ToUnicode that is not a stream ([#505](https://github.com/docling-project/docling-parse/issues/505)) ([`a462eeb`](https://github.com/docling-project/docling-parse/commit/a462eeb886560dda3050ad31597b043ad6993b86))
* Keep Persian and Arabic-Indic numbers in order in right-to-left text ([#494](https://github.com/docling-project/docling-parse/issues/494)) ([`ecdda46`](https://github.com/docling-project/docling-parse/commit/ecdda46b6f15033f57c80ddfc69ddbb2b3286804))

## [v7.28.0](https://github.com/docling-project/docling-parse/releases/tag/v7.28.0) - 2026-11-24

### Feature

* Add native PDF editing and pypdf migration APIs ([#467](https://github.com/docling-project/docling-parse/issues/467)) ([`f906bc4`](https://github.com/docling-project/docling-parse/commit/f906bc42f8e7c722564e25dd0928940caa4729e4))

### Fix

* Missing first letters and duplicate text ([#490](https://github.com/docling-project/docling-parse/issues/490)) ([`5fe7b72`](https://github.com/docling-project/docling-parse/commit/5fe7b72fe49a229747e594663779f8337c09f195))
* Keep short CJK runs set with one character spacing whole ([#488](https://github.com/docling-project/docling-parse/issues/488)) ([`7f1f767`](https://github.com/docling-project/docling-parse/commit/7f1f76741cdf03f8be22daf9067c523bcb6ee21b))

## [v7.27.1](https://github.com/docling-project/docling-parse/releases/tag/v7.27.1) - 2026-11-22

### Fix

* **fonts:** Keep every codespace range of a ToUnicode CMap ([#485](https://github.com/docling-project/docling-parse/issues/485)) ([`b39611c`](https://github.com/docling-project/docling-parse/commit/b39611c1d813b99652c0f07f6cc52c78762e9b07))
* Decode /RunLengthDecode images ([#486](https://github.com/docling-project/docling-parse/issues/486)) ([`78a47a0`](https://github.com/docling-project/docling-parse/commit/78a47a05d8a5024a74ebbc2a08dc9c4e22b2b981))
* **render:** Stop the soft-mask fallback from recursing past 8192 px ([#481](https://github.com/docling-project/docling-parse/issues/481)) ([`fab61f4`](https://github.com/docling-project/docling-parse/commit/fab61f43a343aedf2591f0c7f73dd3433616de21))

## [v7.27.0](https://github.com/docling-project/docling-parse/releases/tag/v7.27.0) - 2026-11-19

### Feature

* Add interruption for threaded parse and render ([#474](https://github.com/docling-project/docling-parse/issues/474)) ([`a738a81`](https://github.com/docling-project/docling-parse/commit/a738a810b970b12cf01deb9ebe6bc42994aa07f5))

### Fix

* Resolve tagged PDF roles across namespaces ([#476](https://github.com/docling-project/docling-parse/issues/476)) ([`cdac067`](https://github.com/docling-project/docling-parse/commit/cdac067ed762b92a7e21eaf724ee534844c1b8b9))
* Draw tricky TrueType fonts through FreeType with their hinting program ([#478](https://github.com/docling-project/docling-parse/issues/478)) ([`2f48210`](https://github.com/docling-project/docling-parse/commit/2f4821076771a4899576e6a9b6306041934b68eb))
* Resolve ClassMap attributes in tagged PDF structure trees ([#472](https://github.com/docling-project/docling-parse/issues/472)) ([`98ea75c`](https://github.com/docling-project/docling-parse/commit/98ea75c26a556ce3f6d0daa0c99b32d365961832))
* Avoid numeric AFM bounds for composite fonts ([#469](https://github.com/docling-project/docling-parse/issues/469)) ([`0f5ef62`](https://github.com/docling-project/docling-parse/commit/0f5ef62ff9f29b68520701527a00f4589a54d9dc))
* Load bundled PDF resources from non-ASCII Windows paths ([#468](https://github.com/docling-project/docling-parse/issues/468)) ([`b16da41`](https://github.com/docling-project/docling-parse/commit/b16da415ae8fc78ee0fcd08d0d29d9a362bc3c42))
* Keep render buffers out of thread_local storage on Windows ([#462](https://github.com/docling-project/docling-parse/issues/462)) ([`88f1c38`](https://github.com/docling-project/docling-parse/commit/88f1c3886edea018499f3385619909b96ad06837))
* Look up standard-font metrics by the declared encoding's glyph name ([#461](https://github.com/docling-project/docling-parse/issues/461)) ([`3be81ff`](https://github.com/docling-project/docling-parse/commit/3be81ff817a9d8133f1be2cdb7aec3df658d96e0))

## [v7.26.0](https://github.com/docling-project/docling-parse/releases/tag/v7.26.0) - 2026-11-13

### Feature

* Improving memory footprint of docling ([#459](https://github.com/docling-project/docling-parse/issues/459)) ([`2f687d8`](https://github.com/docling-project/docling-parse/commit/2f687d82b946dfff9c8b2bd93de0ddae1ad5315b))
* **cells:** Keep text clipped to a table cell in its cell ([#443](https://github.com/docling-project/docling-parse/issues/443)) ([`286f2d0`](https://github.com/docling-project/docling-parse/commit/286f2d0b70f1f618a143794498184ceba76580ef))

### Fix

* Follow a declared base encoding where a font-specific font has its glyph ([#370](https://github.com/docling-project/docling-parse/issues/370)) ([`7cf06e6`](https://github.com/docling-project/docling-parse/commit/7cf06e6bc01daffa4b80e92a92ca428b32d8ebbc))
* Remove overprinted cells that are not adjacent in the content stream ([#367](https://github.com/docling-project/docling-parse/issues/367)) ([`511c57a`](https://github.com/docling-project/docling-parse/commit/511c57a87e4cc72a25d6ac613a095839288ba34e))
* Honour declared MacRomanEncoding for FontSpecific Latin text fonts ([#453](https://github.com/docling-project/docling-parse/issues/453)) ([`56341b1`](https://github.com/docling-project/docling-parse/commit/56341b17c22fb6b579171bc0dfd443ea485944f6))
* Tokenize the content streams of a page as one stream ([#451](https://github.com/docling-project/docling-parse/issues/451)) ([`fb80c34`](https://github.com/docling-project/docling-parse/commit/fb80c341bd0104b02c7f21283de6e2d4f20ea3be))
* Dash pattern replacement ([#452](https://github.com/docling-project/docling-parse/issues/452)) ([`9b09a05`](https://github.com/docling-project/docling-parse/commit/9b09a057722edb56ad55bd9a6767a3ae4960eebd))
* **jbig2:** Restore pdfium's Group 4 decoder for MMR-coded regions ([#444](https://github.com/docling-project/docling-parse/issues/444)) ([`4c941bc`](https://github.com/docling-project/docling-parse/commit/4c941bc9df4a6fdb179b993408a97e85bdfd9c93))
* Report the page's own trim, bleed and art boxes in the page geometry ([#446](https://github.com/docling-project/docling-parse/issues/446)) ([`054b1b9`](https://github.com/docling-project/docling-parse/commit/054b1b95d9f5dd62a3e330642c5f4774bdd5c9aa))

## [v7.25.0](https://github.com/docling-project/docling-parse/releases/tag/v7.25.0) - 2026-11-09

### Feature

* Working on parallel efficiency ([#435](https://github.com/docling-project/docling-parse/issues/435)) ([`c2b39af`](https://github.com/docling-project/docling-parse/commit/c2b39afa59d95caabec4707f63fca2838c516ae1))
* Consolidate Blend2D rendering prs according to #428 ([#433](https://github.com/docling-project/docling-parse/issues/433)) ([`ec1dfed`](https://github.com/docling-project/docling-parse/commit/ec1dfed0ba7b58b4436ee912cfaae00f295bc866))
* Read the tagged-PDF structure tree and link text cells to marked content ([#337](https://github.com/docling-project/docling-parse/issues/337)) ([`7a920a5`](https://github.com/docling-project/docling-parse/commit/7a920a5ad5347aa8ed72c5dd2dff1f2d9e3cb20e))

### Fix

* Add better error messaging ([#442](https://github.com/docling-project/docling-parse/issues/442)) ([`1b7a5fe`](https://github.com/docling-project/docling-parse/commit/1b7a5fe5e411480edefe669b5a805e8f97c2192e))
* **render:** Stroke clipping, tiling patterns and soft masks, consolidated per #428 ([#439](https://github.com/docling-project/docling-parse/issues/439)) ([`f4b12cf`](https://github.com/docling-project/docling-parse/commit/f4b12cf2d114397dd1601027c3b0b586d7f3a594))
* **text:** Word and cell segmentation fixes, consolidated per #428 ([#437](https://github.com/docling-project/docling-parse/issues/437)) ([`01cd139`](https://github.com/docling-project/docling-parse/commit/01cd1393fb0e3dd414a60de215fc106fe837bb61))
* Transcode PDF names that are not UTF-8 before they reach Python ([#438](https://github.com/docling-project/docling-parse/issues/438)) ([`fa338f7`](https://github.com/docling-project/docling-parse/commit/fa338f7fb3129081d4f46a5af07b6cf1e2c24276))
* **fonts:** Font and ToUnicode decoding fixes, consolidated per #428 ([#431](https://github.com/docling-project/docling-parse/issues/431)) ([`8aa5cac`](https://github.com/docling-project/docling-parse/commit/8aa5cacc860fd802bdc02b43252a69f66808880e))
* Keep the /AcroForm JSON export out of the document behind a signature ([#410](https://github.com/docling-project/docling-parse/issues/410)) ([`eb19698`](https://github.com/docling-project/docling-parse/commit/eb19698df62b682dcea9b762af805f7e641167e7))

### Documentation

* Add pull request submission guidelines ([#430](https://github.com/docling-project/docling-parse/issues/430)) ([`6dbd6a8`](https://github.com/docling-project/docling-parse/commit/6dbd6a83d93b720637fd80629961f14ee6bb3df9))

## [v7.24.2](https://github.com/docling-project/docling-parse/releases/tag/v7.24.2) - 2026-10-29

### Fix

* Bind take_load_error for the threaded renderer ([#432](https://github.com/docling-project/docling-parse/issues/432)) ([`4ebbb8a`](https://github.com/docling-project/docling-parse/commit/4ebbb8afa3516e2aec1f3d37bf67568fb3deb9ed))
* **render:** Draw images in /CalGray and /CalRGB colour spaces ([#411](https://github.com/docling-project/docling-parse/issues/411)) ([`4df810b`](https://github.com/docling-project/docling-parse/commit/4df810b4878603dbe64ae8ad2b7c13cb47299480))

## [v7.24.1](https://github.com/docling-project/docling-parse/releases/tag/v7.24.1) - 2026-10-28

### Fix

* **render:** Decode reduced bitmaps again for a finer re-render ([#429](https://github.com/docling-project/docling-parse/issues/429)) ([`436ff5a`](https://github.com/docling-project/docling-parse/commit/436ff5ac0d09f9a994251fb41bc1ff04ceb2f6f4))

## [v7.24.0](https://github.com/docling-project/docling-parse/releases/tag/v7.24.0) - 2026-10-27

### Feature

* Report why a document failed to load, so a password is told from a damaged file ([#414](https://github.com/docling-project/docling-parse/issues/414)) ([`3317576`](https://github.com/docling-project/docling-parse/commit/33175762f5324d987e4d8bb01f191900c96a5cc2))

### Fix

* Resolve /CIDToGIDMap streams for CIDFontType2 glyph lookup ([#426](https://github.com/docling-project/docling-parse/issues/426)) ([`8099e94`](https://github.com/docling-project/docling-parse/commit/8099e94fe9a872fe2ceb63618ecbda5beb91e9da))
* Decode image XObject samples only when a page draws them ([#425](https://github.com/docling-project/docling-parse/issues/425)) ([`341aea5`](https://github.com/docling-project/docling-parse/commit/341aea52ce999d266bd62d5bde625502e7c13ea7))

## [v7.23.1](https://github.com/docling-project/docling-parse/releases/tag/v7.23.1) - 2026-10-26

### Fix

* Transcode non-UTF-8 widget names instead of losing the page ([#392](https://github.com/docling-project/docling-parse/issues/392)) ([`15c3f6a`](https://github.com/docling-project/docling-parse/commit/15c3f6a9609b00271cf7551a1ea216b2f91d1e01))
* Fail a page whose content the truncated file no longer contains ([#415](https://github.com/docling-project/docling-parse/issues/415)) ([`7b7b273`](https://github.com/docling-project/docling-parse/commit/7b7b273339722541a6576631e95996a295df052c))
* Keep the page when a damaged content stream breaks one operator ([#418](https://github.com/docling-project/docling-parse/issues/418)) ([`1357898`](https://github.com/docling-project/docling-parse/commit/1357898b1d749f975841c055a5dd194cc3f56b00))
* Fall back from noncharacter ToUnicode mappings ([#395](https://github.com/docling-project/docling-parse/issues/395)) ([`3c91d2b`](https://github.com/docling-project/docling-parse/commit/3c91d2b372c9554e38aba6c14fda2b60ba0deee5))
* Treat a space glyph mapped to a control character as a space ([#408](https://github.com/docling-project/docling-parse/issues/408)) ([`6d41900`](https://github.com/docling-project/docling-parse/commit/6d419002e6d2b4fab40a40f5e0048a9f1a74e4f3))
* Ignore implausible vertical metrics in a font descriptor ([#412](https://github.com/docling-project/docling-parse/issues/412)) ([`2a9a6f8`](https://github.com/docling-project/docling-parse/commit/2a9a6f8b3a1f0d286da57e83911204bc3073f044))
* **render:** Paint Type3 glyphs whose CharProc draws an image ([#422](https://github.com/docling-project/docling-parse/issues/422)) ([`dc69024`](https://github.com/docling-project/docling-parse/commit/dc690243ef79104c835facc0d776f15d5b31eec9))
* Update pinned third-party libraries with known CVEs ([#423](https://github.com/docling-project/docling-parse/issues/423)) ([`bbfae48`](https://github.com/docling-project/docling-parse/commit/bbfae4839e31396ba06c1ebbd46362a4447269b1))

### Documentation

* Adding performance numbers ([#353](https://github.com/docling-project/docling-parse/issues/353)) ([`f8512ab`](https://github.com/docling-project/docling-parse/commit/f8512ab517428eea2c1e70d9b8db141bdbfa9ab8))

## [v7.23.0](https://github.com/docling-project/docling-parse/releases/tag/v7.23.0) - 2026-10-22

### Feature

* Support for py3.15 ([#421](https://github.com/docling-project/docling-parse/issues/421)) ([`101de10`](https://github.com/docling-project/docling-parse/commit/101de108f935af64d046a819445a1d2157766371))

## [v7.22.4](https://github.com/docling-project/docling-parse/releases/tag/v7.22.4) - 2026-10-21

### Fix

* Allow Pillow 13 ([#420](https://github.com/docling-project/docling-parse/issues/420)) ([`fbe3190`](https://github.com/docling-project/docling-parse/commit/fbe31904e81093c4f4a4f2ea3f5d1f8d36b0962c))

## [v7.22.3](https://github.com/docling-project/docling-parse/releases/tag/v7.22.3) - 2026-10-13

### Fix

* Unit stroke curves ([#407](https://github.com/docling-project/docling-parse/issues/407)) ([`30ae51f`](https://github.com/docling-project/docling-parse/commit/30ae51feb4ee4b4cc69c9e9aaee78eb74d4206fd))
* **render:** Decode JBIG2 /Mask stencils ([#360](https://github.com/docling-project/docling-parse/issues/360)) ([`e0e678c`](https://github.com/docling-project/docling-parse/commit/e0e678ce182a8a9b1b143e50251b51048ad767e4))

## [v7.22.2](https://github.com/docling-project/docling-parse/releases/tag/v7.22.2) - 2026-10-05

### Fix

* Ignore malformed ToUnicode bfranges instead of reserving ~4G map entries ([#381](https://github.com/docling-project/docling-parse/issues/381)) ([`6d7ccf2`](https://github.com/docling-project/docling-parse/commit/6d7ccf26d09a38a86a08a8fadaf46987766b53e0))
* Take the pattern name by value in do_pattern_fill ([#382](https://github.com/docling-project/docling-parse/issues/382)) ([`92ee655`](https://github.com/docling-project/docling-parse/commit/92ee6553b102a7984998abbe4ddea646b45db6c8))
* Read font directory env vars wide on Windows ([#364](https://github.com/docling-project/docling-parse/issues/364)) ([`0c0eff2`](https://github.com/docling-project/docling-parse/commit/0c0eff2def1b7a594bcb536e7b0dc546524ae5d9))
* Translate widget and hyperlink rects to the page boundary ([#376](https://github.com/docling-project/docling-parse/issues/376)) ([`6b5b6fd`](https://github.com/docling-project/docling-parse/commit/6b5b6fd0c70fbcde43bc35d0dad004047fdee7a2))

## [v7.22.1](https://github.com/docling-project/docling-parse/releases/tag/v7.22.1) - 2026-09-28

### Fix

* Updated the page_item_sanitators/cells.h and its associated ground-truth ([#361](https://github.com/docling-project/docling-parse/issues/361)) ([`96960c3`](https://github.com/docling-project/docling-parse/commit/96960c3f13af88dd89037fd6fb681fdb5281a497))
* **sanitizer:** Fold curly double quotes to `"`, not `'` ([#349](https://github.com/docling-project/docling-parse/issues/349)) ([`ea4a14d`](https://github.com/docling-project/docling-parse/commit/ea4a14d3ed1bab7fb3521b3e8f4db38f83a32eaf))

## [v7.22.0](https://github.com/docling-project/docling-parse/releases/tag/v7.22.0) - 2026-09-26

### Feature

* Expose complete AcroForm widget state ([#334](https://github.com/docling-project/docling-parse/issues/334)) ([`824063d`](https://github.com/docling-project/docling-parse/commit/824063d392142ffa5d0097dfc13faf963a9be113))

### Fix

* Fall back from null cmap mappings ([#352](https://github.com/docling-project/docling-parse/issues/352)) ([`78bfce0`](https://github.com/docling-project/docling-parse/commit/78bfce0b4a6ef6f463e97b0fb7705aeb03b5af36))

## Unreleased

### Feature

* Expose AcroForm widget field flags and appearance state, and use fully qualified field names

### Breaking

* Return fully qualified AcroForm widget field names instead of partial names

## [v7.21.0](https://github.com/docling-project/docling-parse/releases/tag/v7.21.0) - 2026-09-22

### Feature

* Bbox of brackets, summations, missing font-mappings etc ([#351](https://github.com/docling-project/docling-parse/issues/351)) ([`e64d838`](https://github.com/docling-project/docling-parse/commit/e64d8388ac5529d0ada4d25bf70bbc69a64a8858))

### Fix

* Fall back to real metrics when a visible glyph declares zero width ([#328](https://github.com/docling-project/docling-parse/issues/328)) ([`669616c`](https://github.com/docling-project/docling-parse/commit/669616c89d118847e25d15a0d05fefa38393ccbc))

## [v7.20.0](https://github.com/docling-project/docling-parse/releases/tag/v7.20.0) - 2026-09-15

### Feature

* Add-page-range-to-load ([#350](https://github.com/docling-project/docling-parse/issues/350)) ([`52b5d87`](https://github.com/docling-project/docling-parse/commit/52b5d87af1edba340597c3fb6aba22032cefb761))

### Fix

* Answer shape geometry queries in the frame of the text cells ([#344](https://github.com/docling-project/docling-parse/issues/344)) ([`162201f`](https://github.com/docling-project/docling-parse/commit/162201fbd61ee3a62029932b257f80d6804f5917))

## [v7.19.1](https://github.com/docling-project/docling-parse/releases/tag/v7.19.1) - 2026-09-11

### Fix

* Stray PostScript resource directives no longer poison the next colour operator ([#347](https://github.com/docling-project/docling-parse/issues/347)) ([`38bf252`](https://github.com/docling-project/docling-parse/commit/38bf25248fd1948c6d9d4dac67540cd463d2000d))

## [v7.19.0](https://github.com/docling-project/docling-parse/releases/tag/v7.19.0) - 2026-09-10

### Feature

* Adding static page-count methods ([#346](https://github.com/docling-project/docling-parse/issues/346)) ([`b36d823`](https://github.com/docling-project/docling-parse/commit/b36d8238cc7bb0bf0249d09b8b1999857c489fe7))

## [v7.18.0](https://github.com/docling-project/docling-parse/releases/tag/v7.18.0) - 2026-09-08

### Feature

* Resolve-bookmarks-using-page-aware-PDF-outlines ([#341](https://github.com/docling-project/docling-parse/issues/341)) ([`e6b04ca`](https://github.com/docling-project/docling-parse/commit/e6b04cab04f3d29ffd86ceb75b0d2a5548f96c97))

## [v7.17.0](https://github.com/docling-project/docling-parse/releases/tag/v7.17.0) - 2026-09-02

### Feature

* Optimization of the parse/render with up to 3.84× speedup ([#333](https://github.com/docling-project/docling-parse/issues/333)) ([`0d9cac5`](https://github.com/docling-project/docling-parse/commit/0d9cac5807ee69683eead658273cfb1fdca8dc3b))

## [v7.16.0](https://github.com/docling-project/docling-parse/releases/tag/v7.16.0) - 2026-08-25

### Feature

* Regression-test overhaul, and the parser/renderer fixes it uncovered ([#325](https://github.com/docling-project/docling-parse/issues/325)) ([`0ff4bea`](https://github.com/docling-project/docling-parse/commit/0ff4beafb45e800f9bd7d1399c281416d2a16ab6))

### Fix

* Open input PDFs with UTF-8 path semantics on Windows ([#326](https://github.com/docling-project/docling-parse/issues/326)) ([`a006162`](https://github.com/docling-project/docling-parse/commit/a0061628a57b8a8089f596744cbe74e6b709fd3f))

## [v7.15.0](https://github.com/docling-project/docling-parse/releases/tag/v7.15.0) - 2026-08-20

### Feature

* **render:** Clip masks, shading patterns and Coons meshes; CCITT, CMYK-JPEG, tiling-pattern and CJK text fixes ([#323](https://github.com/docling-project/docling-parse/issues/323)) ([`850c3c3`](https://github.com/docling-project/docling-parse/commit/850c3c3c6e01591e9c6b19b32f2923258122d6ba))

## [v7.14.0](https://github.com/docling-project/docling-parse/releases/tag/v7.14.0) - 2026-08-18

### Feature

* **render:** Clip paths, masks, CMYK/Indexed images, font fallback, Symbol brackets ([#321](https://github.com/docling-project/docling-parse/issues/321)) ([`366c913`](https://github.com/docling-project/docling-parse/commit/366c9138019ad1ed2f844ace75fc15839af2c1a0))

### Fix

* Emit glyph marker instead of fabricated encoding text for symbolic-font cmap misses ([#299](https://github.com/docling-project/docling-parse/issues/299)) ([`13e2ee3`](https://github.com/docling-project/docling-parse/commit/13e2ee331eab71bd39d171a5680e88b8a1680e25))
* Emit glyph marker for glyph-index names instead of leaking them as text ([#302](https://github.com/docling-project/docling-parse/issues/302)) ([`54ad7cc`](https://github.com/docling-project/docling-parse/commit/54ad7ccac66198ed9ecc5d8be866852f440931f6))

## [v7.13.0](https://github.com/docling-project/docling-parse/releases/tag/v7.13.0) - 2026-08-14

### Feature

* **render:** Add tiling patterns, clipping, Type3 glyphs and CID text ([#320](https://github.com/docling-project/docling-parse/issues/320)) ([`b425c64`](https://github.com/docling-project/docling-parse/commit/b425c64b0967203fc7508330bacb3e5200109f3c))

### Fix

* Re-sync test data when the pinned dataset revision changes ([#314](https://github.com/docling-project/docling-parse/issues/314)) ([`a06c455`](https://github.com/docling-project/docling-parse/commit/a06c455621287cf3869493a39067df5b7139c7cb))

## [v7.12.1](https://github.com/docling-project/docling-parse/releases/tag/v7.12.1) - 2026-08-12

### Fix

* Make Blend2D font fallback portable across distros ([#315](https://github.com/docling-project/docling-parse/issues/315)) ([`fbb6d9b`](https://github.com/docling-project/docling-parse/commit/fbb6d9b03115ee9f1be32a2e8bde6f59bc1a2b9b))

## [v7.12.0](https://github.com/docling-project/docling-parse/releases/tag/v7.12.0) - 2026-08-11

### Feature

* Improving performance and robustness ([#310](https://github.com/docling-project/docling-parse/issues/310)) ([`e955929`](https://github.com/docling-project/docling-parse/commit/e9559297947fe7aa3b05cc609d600009f1947b39))

### Fix

* Avoid 1M cells reserve to reduce memory footprint ([#311](https://github.com/docling-project/docling-parse/issues/311)) ([`e892b85`](https://github.com/docling-project/docling-parse/commit/e892b850e719f2883ae05f7258cd885779119e2c))
* Enable MinGW/GCC build on Windows ([#312](https://github.com/docling-project/docling-parse/issues/312)) ([`83e50c5`](https://github.com/docling-project/docling-parse/commit/83e50c5460fc72f7656740ac6ba43129bf855b39))

## [v7.11.0](https://github.com/docling-project/docling-parse/releases/tag/v7.11.0) - 2026-08-07

### Feature

* Improve PDF rendering fidelity across color, image, transparency, and writing-mode cases ([#307](https://github.com/docling-project/docling-parse/issues/307)) ([`bc55397`](https://github.com/docling-project/docling-parse/commit/bc55397a19bcf22df50d0a45e0aa147c8b44521f))
* Render PDF shadings (sh), parse the full ExtGState, and add rendering quality benchmarks ([#306](https://github.com/docling-project/docling-parse/issues/306)) ([`ee2e265`](https://github.com/docling-project/docling-parse/commit/ee2e265c38e1632eaee3319355e766cca5cdceda))

## [v7.10.0](https://github.com/docling-project/docling-parse/releases/tag/v7.10.0) - 2026-08-05

### Feature

* Added the rendering-regression with pypdfium ([#305](https://github.com/docling-project/docling-parse/issues/305)) ([`2229782`](https://github.com/docling-project/docling-parse/commit/22297826037cff8582edf31d49174063b273f60c))

## [v7.9.0](https://github.com/docling-project/docling-parse/releases/tag/v7.9.0) - 2026-08-04

### Feature

* Honor /ActualText replacement text of marked-content spans ([#300](https://github.com/docling-project/docling-parse/issues/300)) ([`b1ddc71`](https://github.com/docling-project/docling-parse/commit/b1ddc716177a6f8367cb606938e4ddb3eff2b931))

### Fix

* Resolve core-14 font aliases to their standard metrics (2) ([#298](https://github.com/docling-project/docling-parse/issues/298)) ([`25b9841`](https://github.com/docling-project/docling-parse/commit/25b984159c8f6b89c2dafa8b75a4910476fcf389))

### Performance

* Comparison with competing packages ([#304](https://github.com/docling-project/docling-parse/issues/304)) ([`481965d`](https://github.com/docling-project/docling-parse/commit/481965d4624218eadbf416fcc8468527c691ac83))

## [v7.8.1](https://github.com/docling-project/docling-parse/releases/tag/v7.8.1) - 2026-07-20

### Fix

* Report document load failures instead of deferring them as -1 page count ([#301](https://github.com/docling-project/docling-parse/issues/301)) ([`77eab80`](https://github.com/docling-project/docling-parse/commit/77eab80a6b37df2231299fc59867abc3158bce97))
* Resolve core-14 font aliases to their standard metrics ([#294](https://github.com/docling-project/docling-parse/issues/294)) ([`109ce27`](https://github.com/docling-project/docling-parse/commit/109ce278db1def7b835b484453e5a34761314d3e))

## [v7.8.0](https://github.com/docling-project/docling-parse/releases/tag/v7.8.0) - 2026-07-10

### Feature

* Adding new top-level methods for page content geometry queries ([#297](https://github.com/docling-project/docling-parse/issues/297)) ([`ef41562`](https://github.com/docling-project/docling-parse/commit/ef415624593d546806423e72fb2b812d811d8161))

## [v7.7.1](https://github.com/docling-project/docling-parse/releases/tag/v7.7.1) - 2026-07-10

### Fix

* Fixing the word extraction with spaces as blockers ([#296](https://github.com/docling-project/docling-parse/issues/296)) ([`66e4c33`](https://github.com/docling-project/docling-parse/commit/66e4c339578679fb13410d91261ad5160af5220a))
* Arabic pdf-rendering ([#295](https://github.com/docling-project/docling-parse/issues/295)) ([`ff00fcf`](https://github.com/docling-project/docling-parse/commit/ff00fcfe7e59a5a81c24fb01332a023c75cc8f0f))

## [v7.7.0](https://github.com/docling-project/docling-parse/releases/tag/v7.7.0) - 2026-07-08

### Feature

* Build wheel for windows arm64 ([#288](https://github.com/docling-project/docling-parse/issues/288)) ([`9acdc48`](https://github.com/docling-project/docling-parse/commit/9acdc4838e7976c329d5dda150eef1c656011e04))

## [v7.6.0](https://github.com/docling-project/docling-parse/releases/tag/v7.6.0) - 2026-07-06

### Feature

* Working on refactoring the parse for shapes ([#293](https://github.com/docling-project/docling-parse/issues/293)) ([`cbe73a8`](https://github.com/docling-project/docling-parse/commit/cbe73a8cc4fae6da7c9bf23914d9571c1c5cf011))

## [v7.5.0](https://github.com/docling-project/docling-parse/releases/tag/v7.5.0) - 2026-07-03

### Feature

* Attack embedded fonts ([#291](https://github.com/docling-project/docling-parse/issues/291)) ([`f41aec4`](https://github.com/docling-project/docling-parse/commit/f41aec48e3b42b6d9a4de4afbc110a6f29664925))
* Improve font resolver ([#290](https://github.com/docling-project/docling-parse/issues/290)) ([`a7f201f`](https://github.com/docling-project/docling-parse/commit/a7f201fdc2b1c6a629c406f38d9b1b67547db1eb))

## [v7.4.0](https://github.com/docling-project/docling-parse/releases/tag/v7.4.0) - 2026-07-01

### Feature

* Reduce total number of results cached ([#287](https://github.com/docling-project/docling-parse/issues/287)) ([`55d8476`](https://github.com/docling-project/docling-parse/commit/55d8476ed224929bbb6269ee5f9cff7ffda0fd19))

## [v7.3.0](https://github.com/docling-project/docling-parse/releases/tag/v7.3.0) - 2026-07-01

### Feature

* Caching objects ([#285](https://github.com/docling-project/docling-parse/issues/285)) ([`2bc547e`](https://github.com/docling-project/docling-parse/commit/2bc547ecdecb1e24ebd9c10b22c2c8aca9e0d8a5))

## [v7.2.0](https://github.com/docling-project/docling-parse/releases/tag/v7.2.0) - 2026-06-29

### Feature

* Upgrade bitmap rendering with clipping ([#284](https://github.com/docling-project/docling-parse/issues/284)) ([`b55da56`](https://github.com/docling-project/docling-parse/commit/b55da563b9eda2da30c9dead373d54656fb5f01f))

## [v7.1.0](https://github.com/docling-project/docling-parse/releases/tag/v7.1.0) - 2026-06-26

### Feature

* Refactoring the parsing of XObjects ([#281](https://github.com/docling-project/docling-parse/issues/281)) ([`163f741`](https://github.com/docling-project/docling-parse/commit/163f7419bd6a98d7667cefe7e9c356b38135f9e8))

### Documentation

* Updates for docling-parse v7 usage ([#280](https://github.com/docling-project/docling-parse/issues/280)) ([`a81339e`](https://github.com/docling-project/docling-parse/commit/a81339efade7a904aac0bb64c0f871d9fbf03e1e))

## [v7.0.0](https://github.com/docling-project/docling-parse/releases/tag/v7.0.0) - 2026-06-22

### Feature

* Improve pages/sec and scalability, new decode configuration shape ([#278](https://github.com/docling-project/docling-parse/issues/278)) ([`1d8f70c`](https://github.com/docling-project/docling-parse/commit/1d8f70cfad208d2a5bd96333ad13eaa157cf6339))

### Breaking

* improve pages/sec and scalability, new decode configuration shape ([#278](https://github.com/docling-project/docling-parse/issues/278)) ([`1d8f70c`](https://github.com/docling-project/docling-parse/commit/1d8f70cfad208d2a5bd96333ad13eaa157cf6339))

## [v6.2.0](https://github.com/docling-project/docling-parse/releases/tag/v6.2.0) - 2026-05-28

### Feature

* Add materialize_bitmap_bytes flag to skip bitmap byte extraction ([#277](https://github.com/docling-project/docling-parse/issues/277)) ([`918d7b9`](https://github.com/docling-project/docling-parse/commit/918d7b90911403fd2e9fec3eb5550ebaf4590e89))

## [v6.1.0](https://github.com/docling-project/docling-parse/releases/tag/v6.1.0) - 2026-05-26

### Feature

* Release unused python memory ([#274](https://github.com/docling-project/docling-parse/issues/274)) ([`537461a`](https://github.com/docling-project/docling-parse/commit/537461a5da1f32db649cc29cf7569ee04f7379cb))

### Performance

* Update perf scripts ([#271](https://github.com/docling-project/docling-parse/issues/271)) ([`f53ab21`](https://github.com/docling-project/docling-parse/commit/f53ab215586570df4cafb892a5845b8bd1297eca))

## [v6.0.0](https://github.com/docling-project/docling-parse/releases/tag/v6.0.0) - 2026-05-11

### Feature

* Public threaded PDF parser and rendering API ([#265](https://github.com/docling-project/docling-parse/issues/265)) ([`b066b26`](https://github.com/docling-project/docling-parse/commit/b066b2621511520087fe8ffc202cb5e015ec7508))

### Fix

* Upgrade packages for vulnerabilities ([#270](https://github.com/docling-project/docling-parse/issues/270)) ([`1515795`](https://github.com/docling-project/docling-parse/commit/15157952d3d033e4802f250cbca74615dcf767d8))
* Upgraded pillow, requests, pygments, cryptography ([#269](https://github.com/docling-project/docling-parse/issues/269)) ([`a41ef14`](https://github.com/docling-project/docling-parse/commit/a41ef14bb2cfc998301d62e9b388403178fe53fb))

### Breaking

* Public threaded PDF parser and rendering API ([#265](https://github.com/docling-project/docling-parse/issues/265)) ([`b066b26`](https://github.com/docling-project/docling-parse/commit/b066b2621511520087fe8ffc202cb5e015ec7508))

## [v5.11.0](https://github.com/docling-project/docling-parse/releases/tag/v5.11.0) - 2026-05-08

### Feature

* Rendering of math and latex symbols ([#264](https://github.com/docling-project/docling-parse/issues/264)) ([`ac0a361`](https://github.com/docling-project/docling-parse/commit/ac0a361a4ffcb45cb04fc26fb77726f02a7eea5a))

### Fix

* Locale-independent float parsing (fixes docling#1455) ([#243](https://github.com/docling-project/docling-parse/issues/243)) ([`e56632d`](https://github.com/docling-project/docling-parse/commit/e56632d962d456cc7968cc9848b8528b32727e02))

### Documentation

* **security:** Document security processes ([#268](https://github.com/docling-project/docling-parse/issues/268)) ([`f1316fa`](https://github.com/docling-project/docling-parse/commit/f1316fa14bbfe27070f870f64585169df7b6fd6f))

## [v5.10.1](https://github.com/docling-project/docling-parse/releases/tag/v5.10.1) - 2026-04-24

### Fix

* Memory management for docling upstream ([#263](https://github.com/docling-project/docling-parse/issues/263)) ([`db84017`](https://github.com/docling-project/docling-parse/commit/db84017ca7fc15ee272860b9e461a1a593711cf4))

## [v5.10.0](https://github.com/docling-project/docling-parse/releases/tag/v5.10.0) - 2026-04-22

### Feature

* Add jpeg2000 pixel data ([#259](https://github.com/docling-project/docling-parse/issues/259)) ([`8546560`](https://github.com/docling-project/docling-parse/commit/85465604745ea515cbb0d9ef39ef94c42f3899fd))
* Add jbig2 decoder ([#252](https://github.com/docling-project/docling-parse/issues/252)) ([`7be5d62`](https://github.com/docling-project/docling-parse/commit/7be5d6233688a609ff0d58dcd9870598a6b535b3))

### Fix

* Refactored the black to ruff ([#258](https://github.com/docling-project/docling-parse/issues/258)) ([`b5804c1`](https://github.com/docling-project/docling-parse/commit/b5804c16541a6d7f8eac2f575f4ca7c23d3219ae))

## [v5.9.0](https://github.com/docling-project/docling-parse/releases/tag/v5.9.0) - 2026-04-15

### Feature

* Adding the cpp analysis script and enhancing the extraction of bitmap types (fix for rotated images). ([#250](https://github.com/docling-project/docling-parse/issues/250)) ([`70fa300`](https://github.com/docling-project/docling-parse/commit/70fa30054ebafa1f0de160c8495701dc485eefca))

## [v5.8.0](https://github.com/docling-project/docling-parse/releases/tag/v5.8.0) - 2026-04-08

### Feature

* Improve extraction from fillable fields ([#247](https://github.com/docling-project/docling-parse/issues/247)) ([`c3c1e85`](https://github.com/docling-project/docling-parse/commit/c3c1e85da3f90f69e03784e611864a67fc804d7e))

### Fix

* Boolean conversion ([#248](https://github.com/docling-project/docling-parse/issues/248)) ([`9ea4099`](https://github.com/docling-project/docling-parse/commit/9ea4099e825215642af72d67d470aed5b8698145))

## [v5.7.0](https://github.com/docling-project/docling-parse/releases/tag/v5.7.0) - 2026-04-01

### Feature

* Extend the renderer ([#245](https://github.com/docling-project/docling-parse/issues/245)) ([`e7ef57f`](https://github.com/docling-project/docling-parse/commit/e7ef57fbf60ceefffe6b93b3eac9986870ea134b))

## [v5.6.2](https://github.com/docling-project/docling-parse/releases/tag/v5.6.2) - 2026-03-29

### Fix

* Prevent infinite loop in TOC extraction with circular PDF refererences ([#246](https://github.com/docling-project/docling-parse/issues/246)) ([`092d1b8`](https://github.com/docling-project/docling-parse/commit/092d1b8aa289db8d0ab18db529578a4cbd5e6dc8))

## [v5.6.1](https://github.com/docling-project/docling-parse/releases/tag/v5.6.1) - 2026-03-24

### Fix

* Bo10k document failures ([#244](https://github.com/docling-project/docling-parse/issues/244)) ([`1f650dd`](https://github.com/docling-project/docling-parse/commit/1f650dd412ee90dd1b43c2d6a27349dd791d0f68))

## [v5.6.0](https://github.com/docling-project/docling-parse/releases/tag/v5.6.0) - 2026-03-20

### Feature

* Adding rudimentary renderer ([#206](https://github.com/docling-project/docling-parse/issues/206)) ([`70be865`](https://github.com/docling-project/docling-parse/commit/70be865db8baa2a993daa68282238240a1819564))
* Make everything by default thread-safe ([#235](https://github.com/docling-project/docling-parse/issues/235)) ([`e64d753`](https://github.com/docling-project/docling-parse/commit/e64d753c5164a464a7f71e875b05ed31a1401291))

### Performance

* Optimize stream decoding with regexp fast path ([#242](https://github.com/docling-project/docling-parse/issues/242)) ([`e54775c`](https://github.com/docling-project/docling-parse/commit/e54775c80edf12546c7086b9045716ac8e34f2d8))

## [v5.5.0](https://github.com/docling-project/docling-parse/releases/tag/v5.5.0) - 2026-03-04

### Feature

* Add parallelization for parsing ([#216](https://github.com/docling-project/docling-parse/issues/216)) ([`ae66f6d`](https://github.com/docling-project/docling-parse/commit/ae66f6ddf0c78c439bc731587abed08929e6a4f2))

## [v5.4.2](https://github.com/docling-project/docling-parse/releases/tag/v5.4.2) - 2026-03-03

### Fix

* Ligatures and unicode chars in Differences ([#234](https://github.com/docling-project/docling-parse/issues/234)) ([`856c0fe`](https://github.com/docling-project/docling-parse/commit/856c0fedb988bd90b0f8204b57ec16d8657742eb))

## [v5.4.1](https://github.com/docling-project/docling-parse/releases/tag/v5.4.1) - 2026-03-03

### Fix

* Map  characters into the proper chars ([#233](https://github.com/docling-project/docling-parse/issues/233)) ([`0316060`](https://github.com/docling-project/docling-parse/commit/0316060f2c9ec9f38e3f0e1e37ac37c001c9828d))
* Robustify the page number count ([#232](https://github.com/docling-project/docling-parse/issues/232)) ([`a4fecd1`](https://github.com/docling-project/docling-parse/commit/a4fecd1e0643bb51ee785c6ea5f104f3d4034a96))

## [v5.4.0](https://github.com/docling-project/docling-parse/releases/tag/v5.4.0) - 2026-02-24

### Feature

* Add config option to remove glyph output ([#231](https://github.com/docling-project/docling-parse/issues/231)) ([`9657023`](https://github.com/docling-project/docling-parse/commit/96570232f653b3588d88878b45d167f70d9ed654))

### Fix

* Updated the debug log ([#229](https://github.com/docling-project/docling-parse/issues/229)) ([`36eb392`](https://github.com/docling-project/docling-parse/commit/36eb3928fd57be02819a36fcadd8ce4d705511a5))

## [v5.3.4](https://github.com/docling-project/docling-parse/releases/tag/v5.3.4) - 2026-02-23

### Fix

* Robustify parse of broken pdfs ([#228](https://github.com/docling-project/docling-parse/issues/228)) ([`e0264dd`](https://github.com/docling-project/docling-parse/commit/e0264dd22ddc204096290628ddbe85975aa79cc4))
* Use only development groups and not extras ([#225](https://github.com/docling-project/docling-parse/issues/225)) ([`3eb7241`](https://github.com/docling-project/docling-parse/commit/3eb724169686c3fc0c7dcb24936ff06913a7966a))

## [v5.3.3](https://github.com/docling-project/docling-parse/releases/tag/v5.3.3) - 2026-02-20

### Fix

* Replace fixed-size utf8::append buffers with std::back_inserter to prevent segfaults ([#224](https://github.com/docling-project/docling-parse/issues/224)) ([`237cef6`](https://github.com/docling-project/docling-parse/commit/237cef698a748049ea1c8eb534692085814880be))
* Bridge PointerHolder<T> to std::shared_ptr<T> for qpdf 10.x + ([#221](https://github.com/docling-project/docling-parse/issues/221)) ([`b0817db`](https://github.com/docling-project/docling-parse/commit/b0817dbac14dee836ba274823c66337c2047b413))

## [v5.3.2](https://github.com/docling-project/docling-parse/releases/tag/v5.3.2) - 2026-02-17

### Fix

* Rotated pages (missing commits) ([#219](https://github.com/docling-project/docling-parse/issues/219)) ([`6d98479`](https://github.com/docling-project/docling-parse/commit/6d984796a9e4c168019404581dbb963a0ce4c2b0))

## [v5.3.1](https://github.com/docling-project/docling-parse/releases/tag/v5.3.1) - 2026-02-17

### Fix

* Deal with image containing rotated pages ([#217](https://github.com/docling-project/docling-parse/issues/217)) ([`0b592f6`](https://github.com/docling-project/docling-parse/commit/0b592f6d09fc20b0347d452b6a82d064d1a6e7dc))

## [v5.3.0](https://github.com/docling-project/docling-parse/releases/tag/v5.3.0) - 2026-02-16

### Feature

* Refactor pdf resources to pdf page item ([#215](https://github.com/docling-project/docling-parse/issues/215)) ([`e7812a1`](https://github.com/docling-project/docling-parse/commit/e7812a122ae07a08318c74daac78214e36407954))
* Refactored the code and removed a lot of extra json parameters ([#213](https://github.com/docling-project/docling-parse/issues/213)) ([`67d2922`](https://github.com/docling-project/docling-parse/commit/67d2922913b4579506c6525642170c5196e2791a))
* Removing the json from the pdf-parser ([#210](https://github.com/docling-project/docling-parse/issues/210)) ([`3272dd8`](https://github.com/docling-project/docling-parse/commit/3272dd8d0b5f94f509555cf37a7517af570699a4))
* Renaming lines to shapes and enriching with graphics (color, filling and stroking) ([#209](https://github.com/docling-project/docling-parse/issues/209)) ([`ea5f1d8`](https://github.com/docling-project/docling-parse/commit/ea5f1d8d7ba6d6b845fd5394c9dcf8eaba015657))
* Add decoding config to decode_page ([#208](https://github.com/docling-project/docling-parse/issues/208)) ([`f01ce84`](https://github.com/docling-project/docling-parse/commit/f01ce848aa102a2a9440d3f2ddf34c228a002183))
* Add-image-extraction ([#207](https://github.com/docling-project/docling-parse/issues/207)) ([`25672da`](https://github.com/docling-project/docling-parse/commit/25672da1e8a5bfb3994bf8fa5fc3a888ea3ec1ae))

### Fix

* Recursively traverse parent chain for inherited MediaBox ([#204](https://github.com/docling-project/docling-parse/issues/204)) ([`bb0b4ef`](https://github.com/docling-project/docling-parse/commit/bb0b4ef0b147bdaf1eabce1213bef4389308c4a9))

### Performance

* Improve recursive form xobject ([#212](https://github.com/docling-project/docling-parse/issues/212)) ([`2fd79a0`](https://github.com/docling-project/docling-parse/commit/2fd79a05c583cd20c43442078991c023b519e80d))
* Default cmap speedup ([#203](https://github.com/docling-project/docling-parse/issues/203)) ([`82a0aaa`](https://github.com/docling-project/docling-parse/commit/82a0aaa791c6512a4a06ec2169dbf4c970c87993))

## [v5.2.0](https://github.com/docling-project/docling-parse/releases/tag/v5.2.0) - 2026-01-30

### Feature

* Add typed serialization ([#201](https://github.com/docling-project/docling-parse/issues/201)) ([`23c7fb8`](https://github.com/docling-project/docling-parse/commit/23c7fb8e8f5841c186f1bd222f2cc3a8121370f9))

### Performance

* Move map to unordered_map ([#202](https://github.com/docling-project/docling-parse/issues/202)) ([`f86ff92`](https://github.com/docling-project/docling-parse/commit/f86ff926c8823b078026eb80165439de4b0414c0))

## [v5.1.0](https://github.com/docling-project/docling-parse/releases/tag/v5.1.0) - 2026-01-26

### Feature

* Remove python3.9 ([#200](https://github.com/docling-project/docling-parse/issues/200)) ([`d162c32`](https://github.com/docling-project/docling-parse/commit/d162c32bbdfb80cf8f769a3ade274cd62cc98ef7))

## [v5.0.0](https://github.com/docling-project/docling-parse/releases/tag/v5.0.0) - 2026-01-20

### Feature

* Remove deprecated v1 api ([#189](https://github.com/docling-project/docling-parse/issues/189)) ([`adcb9b0`](https://github.com/docling-project/docling-parse/commit/adcb9b00e516bb0edcdf52444c4dbf7e69d4bae1))

### Breaking

* Remove deprecated v1 api ([#189](https://github.com/docling-project/docling-parse/issues/189)) ([`adcb9b0`](https://github.com/docling-project/docling-parse/commit/adcb9b00e516bb0edcdf52444c4dbf7e69d4bae1))

## [v4.7.3](https://github.com/docling-project/docling-parse/releases/tag/v4.7.3) - 2026-01-13

### Fix

* Updated the font-parsing ([#193](https://github.com/docling-project/docling-parse/issues/193)) ([`ec6149e`](https://github.com/docling-project/docling-parse/commit/ec6149ecd724fb8ae14de18f8dd92ba1ca970928))
* Mixed v1 and v2 in the compiled library ([#183](https://github.com/docling-project/docling-parse/issues/183)) ([`dd3daee`](https://github.com/docling-project/docling-parse/commit/dd3daee33450fd430a1c88bbdd5f4464c3b1847c))
* Avoid setting global root logger ([#182](https://github.com/docling-project/docling-parse/issues/182)) ([`96e5f21`](https://github.com/docling-project/docling-parse/commit/96e5f2163926af75e6eee4150c65f9f6e285c100))

## [v4.7.2](https://github.com/docling-project/docling-parse/releases/tag/v4.7.2) - 2025-12-02

### Fix

* "could not find the page-dimensions" error solved restoring the parent mediabox ([#181](https://github.com/docling-project/docling-parse/issues/181)) ([`1d3f78e`](https://github.com/docling-project/docling-parse/commit/1d3f78e514d6d85f7d0a13ae269f1781c04e49c5))

## [v4.7.1](https://github.com/docling-project/docling-parse/releases/tag/v4.7.1) - 2025-11-05

### Fix

* 360 rotated pages ([#177](https://github.com/docling-project/docling-parse/issues/177)) ([`327dc4b`](https://github.com/docling-project/docling-parse/commit/327dc4ba13f69e2722a7300bdf0f05f933960ef6))

## [v4.7.0](https://github.com/docling-project/docling-parse/releases/tag/v4.7.0) - 2025-10-20

### Feature

* Support reading password protected PDF ([#169](https://github.com/docling-project/docling-parse/issues/169)) ([`0c64402`](https://github.com/docling-project/docling-parse/commit/0c64402ddb98c49154f912ff514d721b4df672a4))

## [v4.6.0](https://github.com/docling-project/docling-parse/releases/tag/v4.6.0) - 2025-10-17

### Feature

* Support for py3.14 ([#174](https://github.com/docling-project/docling-parse/issues/174)) ([`5caf1ff`](https://github.com/docling-project/docling-parse/commit/5caf1ffa70f73788fa16f37e865eb56d23a96384))

## [v4.5.1](https://github.com/docling-project/docling-parse/releases/tag/v4.5.1) - 2025-10-16

### Fix

* Support pdf with only trim-bbox ([#173](https://github.com/docling-project/docling-parse/issues/173)) ([`76ab6b5`](https://github.com/docling-project/docling-parse/commit/76ab6b5d363f6c757b5270287a6585fe4f8394a0))

## [v4.5.0](https://github.com/docling-project/docling-parse/releases/tag/v4.5.0) - 2025-09-17

### Feature

* Add perf tools ([#165](https://github.com/docling-project/docling-parse/issues/165)) ([`f8d53ee`](https://github.com/docling-project/docling-parse/commit/f8d53ee481689abd5f3abf843b4aba7944e74a83))

## [v4.4.0](https://github.com/docling-project/docling-parse/releases/tag/v4.4.0) - 2025-09-04

### Feature

* Reset to the old parameters in sanitation ([#163](https://github.com/docling-project/docling-parse/issues/163)) ([`0402b3f`](https://github.com/docling-project/docling-parse/commit/0402b3f0a3e05fbb298261f49494c530997b6ec4))

## [v4.3.0](https://github.com/docling-project/docling-parse/releases/tag/v4.3.0) - 2025-09-03

### Feature

* Accelerate docling parse ([#161](https://github.com/docling-project/docling-parse/issues/161)) ([`1466548`](https://github.com/docling-project/docling-parse/commit/14665484763613586a4c18a38c84afbbaad9521c))

## [v4.2.3](https://github.com/docling-project/docling-parse/releases/tag/v4.2.3) - 2025-08-22

### Fix

* Media box ([#157](https://github.com/docling-project/docling-parse/issues/157)) ([`5ded3b8`](https://github.com/docling-project/docling-parse/commit/5ded3b8f7f12936ab390f8296814e2cdddc2da43))

## [v4.2.2](https://github.com/docling-project/docling-parse/releases/tag/v4.2.2) - 2025-08-19

### Fix

* Filter out *-linux_x86_64.whl ([#153](https://github.com/docling-project/docling-parse/issues/153)) ([`a000923`](https://github.com/docling-project/docling-parse/commit/a0009237b8c809c13e93d67a9e91ac6b4490f65b))

## [v4.2.1](https://github.com/docling-project/docling-parse/releases/tag/v4.2.1) - 2025-08-19

### Fix

* Wheels.yml ([#152](https://github.com/docling-project/docling-parse/issues/152)) ([`499813b`](https://github.com/docling-project/docling-parse/commit/499813bcefc4b9a0f0cb90d7856a6d84ad9b62eb))

## [v4.2.0](https://github.com/docling-project/docling-parse/releases/tag/v4.2.0) - 2025-08-19

### Feature

* Add page unloading ([#150](https://github.com/docling-project/docling-parse/issues/150)) ([`fe3482f`](https://github.com/docling-project/docling-parse/commit/fe3482f7d7a08fd1940840a64776dd14d0fb7eef))

## [v4.1.0](https://github.com/docling-project/docling-parse/releases/tag/v4.1.0) - 2025-06-24

### Feature

* Fixed char ordering in text lines ([#138](https://github.com/docling-project/docling-parse/issues/138)) ([`8872e73`](https://github.com/docling-project/docling-parse/commit/8872e736bf97ecede88a3999a9530b87956586fb))

### Fix

* Glyph issue with encodings ([#129](https://github.com/docling-project/docling-parse/issues/129)) ([`6397287`](https://github.com/docling-project/docling-parse/commit/63972876e81531634dcab913bead26ddced6135b))

## [v4.0.5](https://github.com/docling-project/docling-parse/releases/tag/v4.0.5) - 2025-06-13

### Fix

* GLYPH issue with encodings ([#128](https://github.com/docling-project/docling-parse/issues/128)) ([`4393fe8`](https://github.com/docling-project/docling-parse/commit/4393fe8d843b6cbb7ac2aa881ff3687ca8c3a4d5))
* Set flags for SegmentedPage correctly ([#127](https://github.com/docling-project/docling-parse/issues/127)) ([`0197102`](https://github.com/docling-project/docling-parse/commit/01971026d93bb09f1ea038e3506aaf80c217fca1))

## [v4.0.4](https://github.com/docling-project/docling-parse/releases/tag/v4.0.4) - 2025-06-10

### Fix

* Fix cropbox if it is larger than mediabox ([#126](https://github.com/docling-project/docling-parse/issues/126)) ([`a157d5a`](https://github.com/docling-project/docling-parse/commit/a157d5a6bbfd338c74022f0bfe842ff67feb82f5))

## [v4.0.3](https://github.com/docling-project/docling-parse/releases/tag/v4.0.3) - 2025-06-05

### Fix

* Filenames with unicode chars on Windows ([#124](https://github.com/docling-project/docling-parse/issues/124)) ([`ec6556b`](https://github.com/docling-project/docling-parse/commit/ec6556b988d696e09227a9f8c5bf7a65bc843cae))

## [v4.0.2](https://github.com/docling-project/docling-parse/releases/tag/v4.0.2) - 2025-06-04

### Fix

* Setup hashlib for fips compliance ([#123](https://github.com/docling-project/docling-parse/issues/123)) ([`c9c452b`](https://github.com/docling-project/docling-parse/commit/c9c452b6ee39efc1ca9104a2c2721c47f3f8a5e6))

## [v4.0.1](https://github.com/docling-project/docling-parse/releases/tag/v4.0.1) - 2025-04-09

### Fix

* Use FontMatrix to scale Type3 font metrics ([#113](https://github.com/docling-project/docling-parse/issues/113)) ([`38ddbb5`](https://github.com/docling-project/docling-parse/commit/38ddbb5256bfa64dfe60e7f65a3dfd9fbcdf2d8c))

## [v4.0.0](https://github.com/docling-project/docling-parse/releases/tag/v4.0.0) - 2025-03-14

### Feature

* Update API, naming, and tests. Move data model to docling-core ([#107](https://github.com/docling-project/docling-parse/issues/107)) ([`ca7d584`](https://github.com/docling-project/docling-parse/commit/ca7d584fa310271f37887027cd6d29867472d8ef))

### Fix

* Update mergify config for major releases ([#109](https://github.com/docling-project/docling-parse/issues/109)) ([`e6225c9`](https://github.com/docling-project/docling-parse/commit/e6225c93ce08f4410bca184b043788ce9a042913))

### Breaking

* Update API, naming, and tests. Move data model to docling-core ([#107](https://github.com/docling-project/docling-parse/issues/107)) ([`ca7d584`](https://github.com/docling-project/docling-parse/commit/ca7d584fa310271f37887027cd6d29867472d8ef))

## [v3.4.0](https://github.com/docling-project/docling-parse/releases/tag/v3.4.0) - 2025-02-18

### Feature

* Establish char_cells, word_cells and line_cells, other fixes ([#101](https://github.com/docling-project/docling-parse/issues/101)) ([`c2f9741`](https://github.com/docling-project/docling-parse/commit/c2f9741a5b2882aacb5e77f81f4ded47a78b5b38))

## [v3.3.1](https://github.com/docling-project/docling-parse/releases/tag/v3.3.1) - 2025-02-13

### Fix

* Update Pillow constraints ([#102](https://github.com/docling-project/docling-parse/issues/102)) ([`d9b6961`](https://github.com/docling-project/docling-parse/commit/d9b69612fff101d22e38d5f3b8bbd18db47bf253))

### Documentation

* Updated import for `pdf_parser_v2` in README ([#100](https://github.com/docling-project/docling-parse/issues/100)) ([`01238dd`](https://github.com/docling-project/docling-parse/commit/01238ddc32a6388583ff95a7403d51870d10b599))
* Fixed broken link in README.md ([#97](https://github.com/docling-project/docling-parse/issues/97)) ([`8ec116e`](https://github.com/docling-project/docling-parse/commit/8ec116ef853e427254c166aa85371caea0db4ceb))

## [v3.3.0](https://github.com/docling-project/docling-parse/releases/tag/v3.3.0) - 2025-02-06

### Feature

* Add support for RtL ([#94](https://github.com/docling-project/docling-parse/issues/94)) ([`25b1e64`](https://github.com/docling-project/docling-parse/commit/25b1e64846390bf2af7afc4d95bf3a634742aeb1))

### Fix

* Update vizualisation script ([#95](https://github.com/docling-project/docling-parse/issues/95)) ([`b634c11`](https://github.com/docling-project/docling-parse/commit/b634c11571a06a843aefde8cd1b8772ae74c8e6f))

## [v3.2.0](https://github.com/docling-project/docling-parse/releases/tag/v3.2.0) - 2025-02-02

### Feature

* Added the pure chars and fixed the duplicate text ([#91](https://github.com/docling-project/docling-parse/issues/91)) ([`9718762`](https://github.com/docling-project/docling-parse/commit/97187622095793eb8a780f1e74680c6867b39a6e))

### Fix

* Added the fix for rotated pages ([#90](https://github.com/docling-project/docling-parse/issues/90)) ([`d663eec`](https://github.com/docling-project/docling-parse/commit/d663eec5fdc06ab7159b97f7d7b45f3a3ba72975))

### Documentation

* Fix unit of measure of processing speed ([#89](https://github.com/docling-project/docling-parse/issues/89)) ([`760b932`](https://github.com/docling-project/docling-parse/commit/760b932b6770d928380ee83cdd9d14b901f695f8))

## [v3.1.2](https://github.com/docling-project/docling-parse/releases/tag/v3.1.2) - 2025-01-27

### Fix

* Added more updates to better font-parsing ([#87](https://github.com/docling-project/docling-parse/issues/87)) ([`de18986`](https://github.com/docling-project/docling-parse/commit/de18986f03f1e56ebb750ccdc2b955eeeebbde3b))

## [v3.1.1](https://github.com/docling-project/docling-parse/releases/tag/v3.1.1) - 2025-01-21

### Fix

* Move autoflake to dev dependencies ([#86](https://github.com/docling-project/docling-parse/issues/86)) ([`eed5080`](https://github.com/docling-project/docling-parse/commit/eed50805ebb00a9fdf48bb99caf5f38d4d9959f7))

## [v3.1.0](https://github.com/docling-project/docling-parse/releases/tag/v3.1.0) - 2025-01-17

### Feature

* Update for complex fonts, rendering, and experimental high-level API ([#82](https://github.com/docling-project/docling-parse/issues/82)) ([`525ed8e`](https://github.com/docling-project/docling-parse/commit/525ed8e38003c846f5ad9c9089bfa845db0d8117))

## [v3.0.0](https://github.com/docling-project/docling-parse/releases/tag/v3.0.0) - 2024-12-09

### Feature

* Massive quality improvements to v2 parser and new sanitize_cells API ([#73](https://github.com/docling-project/docling-parse/issues/73)) ([`1fccb29`](https://github.com/docling-project/docling-parse/commit/1fccb29d3f827450c2d259b3b9e433321a3f8751))

### Breaking

* Massive quality improvements to v2 parser and new sanitize_cells API ([#73](https://github.com/docling-project/docling-parse/issues/73)) ([`1fccb29`](https://github.com/docling-project/docling-parse/commit/1fccb29d3f827450c2d259b3b9e433321a3f8751))

## [v2.1.2](https://github.com/docling-project/docling-parse/releases/tag/v2.1.2) - 2024-11-22

### Fix

* Added the PDF documentation ([#64](https://github.com/docling-project/docling-parse/issues/64)) ([`2033f95`](https://github.com/docling-project/docling-parse/commit/2033f95f3d8ad0df4a506d7543af0808c439124d))

## [v2.1.1](https://github.com/docling-project/docling-parse/releases/tag/v2.1.1) - 2024-11-21

### Fix

* Compatibility with qpdf v10 ([#62](https://github.com/docling-project/docling-parse/issues/62)) ([`7f87b26`](https://github.com/docling-project/docling-parse/commit/7f87b2630e6957eb1339e3b222d51969573e4bdc))

## [v2.1.0](https://github.com/docling-project/docling-parse/releases/tag/v2.1.0) - 2024-11-20

### Feature

* Add the export of annotations and ToC ([#58](https://github.com/docling-project/docling-parse/issues/58)) ([`22cf280`](https://github.com/docling-project/docling-parse/commit/22cf280b1f2d7651b9684aba6a575edce9b35c00))

## [v2.0.5](https://github.com/docling-project/docling-parse/releases/tag/v2.0.5) - 2024-11-20

### Fix

* Enable python3.9 wheels ([#60](https://github.com/docling-project/docling-parse/issues/60)) ([`8e36f66`](https://github.com/docling-project/docling-parse/commit/8e36f66b069e264875877ee3655601f8f1ff1b77))

## [v2.0.4](https://github.com/docling-project/docling-parse/releases/tag/v2.0.4) - 2024-11-13

### Fix

* Removing asserts that break parse-v2 ([#55](https://github.com/docling-project/docling-parse/issues/55)) ([`bb978c2`](https://github.com/docling-project/docling-parse/commit/bb978c2918f3711aa838006a4b45f5701a561ef5))

## [v2.0.3](https://github.com/docling-project/docling-parse/releases/tag/v2.0.3) - 2024-11-05

### Fix

* Replace all the FATAL with ERROR messages in the v2 parser ([#53](https://github.com/docling-project/docling-parse/issues/53)) ([`cd15d00`](https://github.com/docling-project/docling-parse/commit/cd15d00ddb6c67fada0056ec068caffc003d5edc))

## [v2.0.2](https://github.com/docling-project/docling-parse/releases/tag/v2.0.2) - 2024-10-30

### Fix

* Improve qpdf optimization options ([#52](https://github.com/docling-project/docling-parse/issues/52)) ([`82284d4`](https://github.com/docling-project/docling-parse/commit/82284d42c5136490a4285cd19d4d5ff90044fbe5))

## [v2.0.1](https://github.com/docling-project/docling-parse/releases/tag/v2.0.1) - 2024-10-25

### Fix

* Robustify parser v2 ([#49](https://github.com/docling-project/docling-parse/issues/49)) ([`1815e7d`](https://github.com/docling-project/docling-parse/commit/1815e7d9400bd2551e99efb475fd59a7bf81069a))

## [v2.0.0](https://github.com/docling-project/docling-parse/releases/tag/v2.0.0) - 2024-10-23

### Feature

* Upgrade to v2.0.0 ([#48](https://github.com/docling-project/docling-parse/issues/48)) ([`6fdd748`](https://github.com/docling-project/docling-parse/commit/6fdd74870dceff64e52279dc6fe1ff338346def3))
* Fixed the v2 parser to only return the pages that are requested ([#47](https://github.com/docling-project/docling-parse/issues/47)) ([`48451ad`](https://github.com/docling-project/docling-parse/commit/48451ad0957ed5a4333642870cf9ca406bc95c2f))

### Breaking

* Upgrade to v2.0.0 ([#48](https://github.com/docling-project/docling-parse/issues/48)) ([`6fdd748`](https://github.com/docling-project/docling-parse/commit/6fdd74870dceff64e52279dc6fe1ff338346def3))

## [v1.6.2](https://github.com/docling-project/docling-parse/releases/tag/v1.6.2) - 2024-10-18

### Fix

* Cmake-cxxopts by using similar approach as glm ([#44](https://github.com/docling-project/docling-parse/issues/44)) ([`6427726`](https://github.com/docling-project/docling-parse/commit/64277266860407baac018fbe4397abfa2108a41b))

## [v1.6.1](https://github.com/docling-project/docling-parse/releases/tag/v1.6.1) - 2024-10-18

### Fix

* Fatal errors on pdfs ([#41](https://github.com/docling-project/docling-parse/issues/41)) ([`54252e6`](https://github.com/docling-project/docling-parse/commit/54252e6c2ef6a60dba6683fd32dd78d53fce5f76))

## [v1.6.0](https://github.com/docling-project/docling-parse/releases/tag/v1.6.0) - 2024-10-11

### Feature

* Add an experimental v2 parser to improve performance ([#29](https://github.com/docling-project/docling-parse/issues/29)) ([`e5856f0`](https://github.com/docling-project/docling-parse/commit/e5856f009a141e08a2e2f45e60aab5a69bfc28d9))

## [v1.5.1](https://github.com/docling-project/docling-parse/releases/tag/v1.5.1) - 2024-10-10

### Fix

* Allow more compatible pywin32 versions ([#40](https://github.com/docling-project/docling-parse/issues/40)) ([`68b848c`](https://github.com/docling-project/docling-parse/commit/68b848ccd60776f350b507a13c563a5cc33070a8))

## [v1.5.0](https://github.com/docling-project/docling-parse/releases/tag/v1.5.0) - 2024-10-10

### Feature

* Python 3.13 support ([#39](https://github.com/docling-project/docling-parse/issues/39)) ([`71a043e`](https://github.com/docling-project/docling-parse/commit/71a043eb97e437c7e99970fab122bbd59fdee4b0))

## [v1.4.1](https://github.com/docling-project/docling-parse/releases/tag/v1.4.1) - 2024-10-02

### Fix

* Windows build properly linking to system libraries ([#36](https://github.com/docling-project/docling-parse/issues/36)) ([`e26ed05`](https://github.com/docling-project/docling-parse/commit/e26ed056c22400552918c3a97dfb13614c9a03f5))

## [v1.4.0](https://github.com/docling-project/docling-parse/releases/tag/v1.4.0) - 2024-10-02

### Feature

* Build using system deps ([#33](https://github.com/docling-project/docling-parse/issues/33)) ([`e1c8e49`](https://github.com/docling-project/docling-parse/commit/e1c8e4980faab35bfdf6d1a78d8749745c560889))

### Fix

* Python version in wheels ([#31](https://github.com/docling-project/docling-parse/issues/31)) ([`8d903ba`](https://github.com/docling-project/docling-parse/commit/8d903baf61a7706066374c23265e115a9513c3ba))

## [v1.3.1](https://github.com/docling-project/docling-parse/releases/tag/v1.3.1) - 2024-09-30

### Fix

* Sdist and wheels content ([#28](https://github.com/docling-project/docling-parse/issues/28)) ([`f3febc5`](https://github.com/docling-project/docling-parse/commit/f3febc53a2a6565b16847113633f92d1a2dab48a))

## [v1.3.0](https://github.com/docling-project/docling-parse/releases/tag/v1.3.0) - 2024-09-20

### Feature

* Add windows support ([#22](https://github.com/docling-project/docling-parse/issues/22)) ([`05e6aa3`](https://github.com/docling-project/docling-parse/commit/05e6aa30d6de76694cf7f04be2633b2f5e129ef2))

## [v1.2.1](https://github.com/docling-project/docling-parse/releases/tag/v1.2.1) - 2024-09-18

### Fix

* Clean code ([#20](https://github.com/docling-project/docling-parse/issues/20)) ([`992df42`](https://github.com/docling-project/docling-parse/commit/992df4235ca624b47ce63be71592fa895c732e07))

## [v1.2.0](https://github.com/docling-project/docling-parse/releases/tag/v1.2.0) - 2024-09-09

### Feature

* Build linux arm64 architecture ([#17](https://github.com/docling-project/docling-parse/issues/17)) ([`3f51a2c`](https://github.com/docling-project/docling-parse/commit/3f51a2c571259491a79899db02cfe2de26a5c17f))

## [v1.1.3](https://github.com/docling-project/docling-parse/releases/tag/v1.1.3) - 2024-08-30

### Fix

* Resolve more assert errors ([#16](https://github.com/docling-project/docling-parse/issues/16)) ([`c3a6b03`](https://github.com/docling-project/docling-parse/commit/c3a6b038571909a41b3abd237215b756c3eacc62))

## [v1.1.2](https://github.com/docling-project/docling-parse/releases/tag/v1.1.2) - 2024-08-29

### Fix

* Out-of-range vector error ([#15](https://github.com/docling-project/docling-parse/issues/15)) ([`4ed034c`](https://github.com/docling-project/docling-parse/commit/4ed034cc0fb3988a9216e3574b9f34c155dae452))

## [v1.1.1](https://github.com/docling-project/docling-parse/releases/tag/v1.1.1) - 2024-08-23

### Fix

* Replace assert with exceptions ([#12](https://github.com/docling-project/docling-parse/issues/12)) ([`6565f32`](https://github.com/docling-project/docling-parse/commit/6565f32bdeb17d9796a94ccf3c8f8c4e0e73bf49))

## [v1.1.0](https://github.com/docling-project/docling-parse/releases/tag/v1.1.0) - 2024-08-22

### Feature

* Deal with qpdf errors on a page by page basis ([#11](https://github.com/docling-project/docling-parse/issues/11)) ([`400fcb3`](https://github.com/docling-project/docling-parse/commit/400fcb30b1813206bb98a17d85537af1471837a2))

## [v1.0.0](https://github.com/docling-project/docling-parse/releases/tag/v1.0.0) - 2024-08-22

### Feature

* Adding load/unload from key ([#9](https://github.com/docling-project/docling-parse/issues/9)) ([`dd122d0`](https://github.com/docling-project/docling-parse/commit/dd122d0c938e0054d22540949c9ee5b839c34c54))

### Breaking

* adding load/unload from key ([#9](https://github.com/docling-project/docling-parse/issues/9)) ([`dd122d0`](https://github.com/docling-project/docling-parse/commit/dd122d0c938e0054d22540949c9ee5b839c34c54))

## [v0.3.1](https://github.com/docling-project/docling-parse/releases/tag/v0.3.1) - 2024-08-22

### Fix

* Resolve segfaults ([#8](https://github.com/docling-project/docling-parse/issues/8)) ([`8ab088d`](https://github.com/docling-project/docling-parse/commit/8ab088daf07c2c1d959aab79d0845e2181667b0e))

## [v0.3.0](https://github.com/docling-project/docling-parse/releases/tag/v0.3.0) - 2024-08-21

### Feature

* Read page by page ([#7](https://github.com/docling-project/docling-parse/issues/7)) ([`92e02ec`](https://github.com/docling-project/docling-parse/commit/92e02ec4c1bdfc3e5cb899de8ea0e3384848560d))

## [v0.2.0](https://github.com/docling-project/docling-parse/releases/tag/v0.2.0) - 2024-08-13

### Feature

* Add reading from BytesIO ([#6](https://github.com/docling-project/docling-parse/issues/6)) ([`195777b`](https://github.com/docling-project/docling-parse/commit/195777b656969d5021b7d8d55d2d208b61dfcb0f))

## [v0.1.0](https://github.com/docling-project/docling-parse/releases/tag/v0.1.0) - 2024-08-07

### Feature

* First release to pypi ([#4](https://github.com/docling-project/docling-parse/issues/4)) ([`f762774`](https://github.com/docling-project/docling-parse/commit/f762774a8db2bd198b9c017a36a25fdd98ac1b41))

## [v0.0.1](https://github.com/docling-project/docling-parse/releases/tag/v0.0.1) - 2024-08-07

### Fix

* Unit-tests ([#3](https://github.com/docling-project/docling-parse/issues/3)) ([`fa7bef7`](https://github.com/docling-project/docling-parse/commit/fa7bef7f35209d7f3d3d4a3eef37f704f94c9cac))
* Add and fix cli ([#1](https://github.com/docling-project/docling-parse/issues/1)) ([`ccb7675`](https://github.com/docling-project/docling-parse/commit/ccb7675e248f9aba088a4b0c846caf7363be14bc))
