# Step 5c part 3: Q82 reference records (rendering mode and text direction)

The owner's answer to Q82 (L231 (4)): the stored parse references carry each cell's rendering mode and text
direction, and the regression comparator checks both. This file lists what changed, for the owner to see before the
commit (L139). Nothing is committed yet.

## Changes in git (uncommitted)

| File | Change |
|---|---|
| `tests/groundtruth_page.py` | reference format 2: the cell tables gain `rendering_mode` (copied as is) and `left_to_right` (from the old `text_direction`: `"left_to_right"` true, `"right_to_left"` false; any other value refuses the file); `record_from_page` writes both from the parser; `verify_cells` compares both exactly, the failure naming the cell and both values; format-1 records are refused by the existing format check |
| `tests/test_unit_groundtruth_page.py` | the converter carries both columns (a right-to-left cell with mode −1 in the sample page), refuses an unknown direction, the comparator fails on a changed mode or direction in char and word cells, a format-1 record is refused |
| `scripts/tools/build_docling_pdf_dataset.py`, `tests/data_utils.py`, `tests/README.md` | "format 1" becomes "format 2" in the docs and comments |

`left_to_right` is the public API's name for the column (spec §8), as the record names every column; this is the
shape change the scoping row documents (`step5c-part3-scoping.md` §2). The old files hold only the two values
(2,721,901 left-to-right and 95,480 right-to-left cells in the 1,021 files); rendering modes −1, 0, 1, 2, 3.

## The local dataset (`<dataset>` = `.references/docling-pdf-dataset/`, not in git)

Rebuilt with `scripts/tools/build_docling_pdf_dataset.py` (format 2) into a new folder, then put in place of the old
one; the old folder is kept whole as the backup under `/tmp/step5c3/refs-backup/`. Checked file by file against the
old folder:

- **1,021 converted records rewritten** (all of them; none refused): each equals its old record plus the two cell
  columns (same row counts, every other value unchanged, format 1 → 2).
- `fillable_form.pdf` p. 1 keeps the widget boxes of its L213 (3) refresh (the old local file differed from the
  converter there; the refresh is carried over unchanged, as before).
- The 7,090 copied files (PDFs, textline exports, render references) are byte-identical; the same 8,111 files exist.
- `manifest.json` is rewritten by the build (new hashes of the 1,021 records; `built_by.dirty` is true because the
  change above is not committed yet; a rebuild after the commit would clear it).

## Regression result

On a build of HEAD (`644f303`) plus the change above (tests run from a copy of the tree; the in-tree package was not
touched): `test_unit_groundtruth_page.py`, `test_regression_parse.py::test_reference_documents_from_filenames` and
`test_regression_threaded_render.py`: **96 passed, 0 failed**.

A separate scan over the same pages compared every cell (not only the first failure per page): 1,021 pages,
2,817,381 cells, **0 differences** in rendering mode or text direction, 0 cell-count mismatches.

## Fidelity differences (7.28.0's old file against docling-pdf's output)

**None.**

## Negative control (one-off, not committed)

In `2206.01062.pdf` p. 1's record, char cell 0's `rendering_mode` was changed from −1 to 0 and word cell 3's
`left_to_right` from true to false. `test_reference_documents_from_filenames` then failed with exactly two rows,
`char: true_cell.rendering_mode == pred_cell.rendering_mode => 0 == -1 at cell 0` and
`word: true_cell.left_to_right == pred_cell.left_to_right => False == True at cell 3`. The file was restored from its
copy; its hash matches the manifest again.

## The 1,021 rewritten records

Each is `groundtruth/parser/<doc>.page_no_<n>.page.json.gz` in `<dataset>`; 466 documents, listed as
`<doc>: <pages>`.

```text
0060e2bf-aba6-417a-94a6-f6776664ad7d-2.pdf: 1
024805ca-0473-491f-8e49-6444ecac3d4b-5.pdf: 1
06789070-26e8-44e2-9d53-8d1e307b721f-1.pdf: 1
069af5ebf89bc7b3_0030.pdf: 1
07f5395c8b3e7d1c_0001.pdf: 1
082b97f3d239a9c5_0006.pdf: 1
0b9f86cde166b9ab_0018.pdf: 1
0f44ed99-bfff-42c4-b599-0c6b18bdec9e-6.pdf: 1
0fe25c45-c793-4c4f-a315-b5e385c01a8c-45.pdf: 1
10003567098752154021-14.pdf: 5, 6, 7, 15, 18
10017889119412695965-12.pdf: 2, 4, 5, 9, 11
10040284511886890357_002.pdf: 1, 2, 3
1019810004787-2.pdf: 2, 3, 4, 5, 6
1019870008820-3.pdf: 1, 2, 3, 4, 5
1019890003654-9.pdf: 1, 2, 8, 13, 14
1019970077588-3.pdf: 1, 2, 3, 4
101ed98d7479df07_0040.pdf: 1
1020000062573-15.pdf: 5, 13, 18, 28, 31
1020000079773-1.pdf: 1, 3, 4, 5, 6
1020000086635-2.pdf: 1, 3, 4, 5, 6
1020010076157-4.pdf: 1, 2, 3, 4, 6
1020017012728-14.pdf: 15, 18, 45, 118, 120
1020187007810-230.pdf: 26, 189, 200, 228, 294
1020197014757-30.pdf: 10, 15, 20, 22, 26
1020207000442-2.pdf: 3, 9, 11, 18, 20
1020210132431-3.pdf: 1, 4, 12, 20, 25
1020237028350-8.pdf: 5, 12, 23, 30, 44
10218535633142850955-4.pdf: 1, 2, 3, 4
10358507436534803868_011.pdf: 1, 6, 7, 9, 10
10400964487025769287.pdf: 1
10446922681186632184_002.pdf: 8, 10, 14, 15, 16
10458169359009391401-5.pdf: 3, 4, 5, 6, 7
10572911635253446040-13.pdf: 6, 8, 10, 11, 16
10588776208842536523_006.pdf: 2, 3, 5, 7, 8
10749817875312063576_009.pdf: 1, 5, 6, 9, 10
10811942519352952184_001.pdf: 1
10869285887791127292_005.pdf: 1, 3, 5, 9, 10
10976580690960943929_004.pdf: 1, 4, 7, 9, 12
10989047281457174669_003.pdf: 1, 2, 3, 4
11024633002361155703-1.pdf: 1, 2
11033738705194660817-2.pdf: 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18
1105900747325640799_001.pdf: 1, 2
11077159831207327532_003.pdf: 1, 2, 3, 4
11096950916667132630-5.pdf: 2, 3, 5, 6, 9
1111108925592240862_007.pdf: 1, 2, 4, 5, 6
11123127743382227067_005.pdf: 8, 10, 12, 17, 29
11144559710214433432-4.pdf: 3, 5, 7, 8, 12
11169157880668894066-1.pdf: 1
11263481073659404309_008.pdf: 5, 7, 15, 16, 19
11268045627910569931_002.pdf: 1, 2, 3
11273518440839632455_002.pdf: 1, 2, 3, 4
11283533772102764946-1.pdf: 1
11313558286482086687-4.pdf: 1, 2, 3, 4, 5
11315887125936234472_013.pdf: 3, 6, 10, 13, 14
1135949864700736255-1.pdf: 1
11366311269920446841_001.pdf: 1, 2, 3
11502661831409318491_002.pdf: 1, 2, 3, 5, 6
11516920924344231708_004.pdf: 3, 4, 6, 7, 8
11564548392525182445_007.pdf: 1, 2, 3, 4, 8
11586287754644715199-16.pdf: 6, 11, 13, 28, 30
11597969043996393028-1.pdf: 1, 2
11794545469969901016-2.pdf: 1, 2
11816493302388412838-4.pdf: 1, 2, 6, 7, 8
11831013430589524848.pdf: 1
11867823218465466809_003.pdf: 1, 2, 8, 14, 15
11926187848345237766-2.pdf: 1, 2
11939885835628903831_004.pdf: 1, 3, 5, 6, 12
12014666386554038795_001.pdf: 1, 2
12025925399039829714_014.pdf: 10, 13, 17, 18, 24
12066842041297507170_028.pdf: 16, 17, 27, 30, 33
12076365341177918911_001.pdf: 1, 2, 3, 4
12089643962602557549_003.pdf: 1, 14, 15, 18, 19
12134468270109370579_001.pdf: 1, 2, 3, 4
12174249557673095074-1.pdf: 1
12345475637115547305-1.pdf: 1, 2
12570600750892297628-1.pdf: 1
1265837786161076401-1.pdf: 1
12832850465402532282-1.pdf: 1
1322063424305812499-5.pdf: 3, 4, 5, 6, 7
13221668306304799394-4.pdf: 1, 3, 4, 7, 8
13570074629782512488-1.pdf: 1, 2, 3, 4, 5
13589502575748841767-27.pdf: 10, 11, 17, 41, 58
13728511855768238546-20.pdf: 10, 14, 16, 35, 36
13785621751355796362-1.pdf: 1
13828292398120620566-1.pdf: 1
13854406246114470561-1.pdf: 1
1407778270224909650-1.pdf: 1, 2, 3, 4, 6
14267954770681214922-1.pdf: 1
14289803404128846560-14.pdf: 2, 3, 5, 10, 12
14327672304519301096-2.pdf: 1, 2, 3, 5, 6
14445963425523837694-2.pdf: 1, 2
14453006507210496387-6.pdf: 2, 4, 6, 8, 16
14467296706768646502-2.pdf: 1, 2
14511988296714996114-29.pdf: 3, 4, 6, 10, 24
14570626672493314948-53.pdf: 34, 35, 37, 38, 39
14737534659376146419-1.pdf: 1, 2
14770497121209673752.pdf: 1
1477615772991119461-1.pdf: 1
14911938403731335361-1.pdf: 1, 2
15044306777075682274-3.pdf: 1, 2, 3
1530ae26884967ac_0004.pdf: 1
153a16136ed8f5ac_0011.pdf: 1
15424333971388669153-2.pdf: 1, 2, 3, 4
15523818099946337472-5.pdf: 1, 2, 3, 4, 5
15643741724817381873-1.pdf: 1
1572550215485749095-5.pdf: 1, 4, 5, 9, 11
15894750575093406522-1.pdf: 1
15910972127254098494-3.pdf: 2, 5, 6, 7, 8
16134591854657313890-2.pdf: 1, 2
16293520921922171261-1.pdf: 1, 2, 3
16338905573487211761-1.pdf: 1
16470238655385139760-1.pdf: 1, 2
16680759319942965852-8.pdf: 1, 4, 5, 7, 8
16687286043211380927-1.pdf: 1, 4, 7, 15, 17
17068186561688296387-1.pdf: 1
170ca49deb7e7247_0006.pdf: 1
170ca49deb7e7247_0025.pdf: 1
17266902177615578387-1.pdf: 1
17748028314546730327-1.pdf: 1
17791c05056ff856_0022.pdf: 1
17898535961965146676-4.pdf: 1, 2, 3, 4
17965561827784246883-2.pdf: 1, 2
18034489430365205121-1.pdf: 1
18392306937729366053-2.pdf: 1, 2, 3
18964da9aca4905a_0004.pdf: 1
1916238570238716546-1.pdf: 1
19246029784032167-4.pdf: 2, 3, 4, 5, 6
1b214b4c-4693-4778-adc0-58cd473d75c0-2.pdf: 1
20160218_cw0897_circular.pdf: 8, 9, 10
2020020019307-7.pdf: 1, 3, 5, 7, 8
2020140002430-8.pdf: 1, 4, 7, 9, 11
2078538159791987080-2.pdf: 1, 2, 3
2169986063794688277-3.pdf: 1, 2, 3
2172368735391572097-1.pdf: 1
2203.01017v2.pdf: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
2206.01062.pdf: 1, 2, 3, 4, 5, 6, 7, 8, 9
2213713933117287130-1.pdf: 1, 2
222271419343144742-5.pdf: 5, 9, 10, 12, 14
2305.03393v1-pg9.pdf: 1
2305.03393v1.pdf: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14
24b07a0d-65a9-4724-b3fd-f04eeb9ff458.pdf: 14, 16
2508.13113v2.pdf: 2, 9, 17
2603.16056.pdf: 1
270fc4c23ca056b4_0025.pdf: 1
27c7f0bb8e6caef0_0002.pdf: 1
280810612834226418-1.pdf: 1
2881248815239273277-1.pdf: 1
2896275494602578850-1.pdf: 1, 2, 3, 4
2909388424187075310-1.pdf: 1
29775183270c8f63_0012.pdf: 1
298064347821956345-83.pdf: 7, 14, 44, 61, 68
2c869f08-1058-427d-8be3-82f743d570af-54.pdf: 1
2e007283-8929-4437-9e0f-e3cea6a95ebb-13.pdf: 1
3040977140767198439-1.pdf: 1
31ZH7600.pdf: 7
335fea0ba454ba15_0004.pdf: 1
3584964174907633090-1.pdf: 1, 2
35e7191b-47ad-44a5-8120-2d87acc55d7f-10.pdf: 1
3763025099401294496-2.pdf: 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
3848385316711437784-4.pdf: 1, 2, 3, 4
3934995182849940852-6.pdf: 1, 2, 3, 5, 6
3960996440028888999-8.pdf: 3, 4, 6, 7, 11
3af8995b53546b34_0010.pdf: 1
3b2181f5-2213-44d1-8ae8-a7c4cdedbe2d-51.pdf: 1
3e667454b146c1cc_0001.pdf: 1
4141655019788503532-1.pdf: 1
4160141760688927471-1.pdf: 1
4335c9e5acb83235_0001.pdf: 1
4402863604551657979-1.pdf: 1
4491685360949992212-2.pdf: 1, 2
4561257296328379730-2.pdf: 2, 4, 5, 7, 8
4576237375423671461-2.pdf: 1, 2
4619937324604018903-1.pdf: 1
4693256379987732355-3.pdf: 1, 2, 3, 4
469df39ee9cec612_0024.pdf: 1
4727071689eb6411_0001.pdf: 1
4796728975040539044-1.pdf: 1
4865216256588543301.pdf: 1, 5, 6, 7, 8
490193be45e28959_0004.pdf: 1
4be3818b6714377b_0003.pdf: 1
4c9bb33c9466bc71_0001.pdf: 1
4d0b77de7cfa5295_0005.pdf: 1
4e5aa9238544d683_0009.pdf: 1
5081873815222802242-2.pdf: 1, 2
5236588965309071374-1.pdf: 1, 2
5462902444445925132-4.pdf: 1, 2, 3, 4, 5
5626934442963300514-10.pdf: 2, 7, 11, 13, 16
580-17-PIB_Unfall-Provinzial-IPID_Stand-12.2016.pdf: 1, 2
5a2e3eec-f6a1-487a-9929-35f9f1661679-1.pdf: 1
5a4c33d93ccc9060_0007.pdf: 1
5a969738-e810-4a51-b3e9-7c209768032d-1.pdf: 1
5a9b9ea66ffb20e7_0001.pdf: 1
5acca2be-da10-42e8-880b-c0c53169d529-1.pdf: 1
5ace00fb-1c98-4d6c-b960-314d96a69c54-7.pdf: 1
5ace34db-75e9-4dc5-aba3-fbd5b2ca9636-3.pdf: 1
5acead62-b48c-43c5-8fa7-949ae8e762c8-1.pdf: 1
5acf2267-cc71-43ea-932b-0501909aa7c9-1.pdf: 1
5acf2d29-e617-4833-a048-2bed2253a338-58.pdf: 1
5acf5201-bc10-4065-b93d-e3d31cbf15f1-1.pdf: 1
5ad06a71-3db4-4b84-9e8f-adfb576db1f6-2.pdf: 1
5ad16b0d-0f4d-4e15-8aa3-139e7d3f785e-9.pdf: 1
5ad1ef75-e340-4efc-9bd1-f62773d9a059-14.pdf: 1
5ad216b6-9b57-4ee4-b671-5a59433d2f73-1.pdf: 1
5ad2c9f6-6ebf-472e-8807-8f9933e1abeb-4.pdf: 1
5ad31f09-134b-4381-a6fa-bba186594978-1.pdf: 1
5ad40176-414c-4c70-9aff-7799d565ba43-3.pdf: 1
5ad61408-179e-407a-83d4-571ec3f1359c-4.pdf: 1
5ad6c090-f0bc-4fca-b936-6fbb8013e3cf-4.pdf: 1
5ad6da9f-35dc-46d7-b587-2f9a964060d3-1.pdf: 1
5ad79b73-d81b-4076-83b2-b00096e59e02-6.pdf: 1
5ad803af-c3c7-4204-b0d1-874169d6f137-2.pdf: 1
5ad81531-b5d3-4691-a356-6991c6cec05c-1.pdf: 1
5b8d5b62-2bac-46d6-9014-9ed8bd22cfab-3.pdf: 1
5d17819264eac373_0016.pdf: 1
5d969923927df690_0006.pdf: 1
60d7bccfcfdf7ae6_0004.pdf: 1
632f0cff-ad48-449f-9c71-733930b3304a-12.pdf: 1
6439951649404873078-1.pdf: 1
6442bc6d-74bb-4310-981e-66dc381ccc2e-3.pdf: 1
6480366468566741514.pdf: 1, 2
6515533261975788184-1.pdf: 1
65e32285b042b013_0027.pdf: 1
67099c5a-1a40-4443-ab66-c9b1fed3264e-15.pdf: 1
6789603da459eee1_0017.pdf: 1
6850098094595672697-1.pdf: 1
6909c04bc2f0fd31_0003.pdf: 1
6995086415954748070-7.pdf: 1, 2, 7, 8, 9
69b210c6-9816-4edf-8493-0e9bfb43c90b-2.pdf: 1
6f79560424109fd9_0003.pdf: 1
704b848b1776e177_0001.pdf: 1
7143857365833452481-1.pdf: 1
71fcd26c-8105-4690-8958-cf10be9b9787-2.pdf: 1
7345174473351516034-1.pdf: 1
7413869934284023443-1.pdf: 1, 2
7474312693447806103-1.pdf: 1
762975394748001135-1.pdf: 1
7632728903621134854-1.pdf: 3, 5, 6, 7, 11
77f9f425f5fc32be_0003.pdf: 1
7816024906253388048-2.pdf: 1, 2
7829021aca2be7b4_0002.pdf: 1
7933217462246965845-6.pdf: 3, 4, 6, 7, 9
7949049574853423109-3.pdf: 1, 2, 3, 4
79db8838970047b5_0002.pdf: 1
7d17f06dc82377db_0004.pdf: 1
7f8a12ae-b37c-47d7-96ed-ac42e0a664a8-3.pdf: 1
8313873609013042575-4.pdf: 1, 2, 3, 4, 5
8624879949050867564-1.pdf: 1
8780050732516639302-1.pdf: 1, 5, 6, 7, 8
8793130488931799579-2.pdf: 1, 2, 3
8cc278589fe3f30c_0028.pdf: 1
8e4f27ceb074831c_0023.pdf: 1
8e83c3f10f9f6093_0001.pdf: 1
9131328429581376868-2.pdf: 1, 2
9180310055394461959-1.pdf: 1
9190696f-d8d5-475b-9d82-70be2ea555af-2.pdf: 1
921558209587984065-1.pdf: 1
921843749409059316-11.pdf: 3, 5, 8, 10, 11
926659986622553168-1.pdf: 1, 2
9402bf128c06d7b1_0001.pdf: 1
94546b71-46c8-4223-917a-91c3c46610c6-12.pdf: 1
94e3fe046fa21a9c_0001.pdf: 1
9528c2089295e005_0001.pdf: 1
9574724313327355313-1.pdf: 1
9590626299437503566-1.pdf: 1
9835735744180501405-1.pdf: 1, 2
985a9a85d020ac41_0003.pdf: 1
990991fd6d708c06_0037.pdf: 1
994ed640a9c152e5_0001.pdf: 1
9973055084232339792-3.pdf: 1, 2, 3, 4
99b7c55253747f9b_0002.pdf: 1
9acb62b4-4449-48d0-8127-f2be26349a6a-6.pdf: 1
9c891e76-440e-4b70-8686-ba81006ca9df-39.pdf: 1
9dd3fac3-9591-4404-a549-9ec28e80e342-3.pdf: 1
9df200b18be072f7_0003.pdf: 1
9f61fc9b930e66e6_0002.pdf: 1
APT002_issue_calibrated_gray_colorspace.pdf: 1
CN102017000717986CN00001077030360BPDFZH20200630CN00Q-1.pdf: 1, 3, 4, 7, 10
CN112019000093292CN00001135187520BPDFZH20230728CN00H-1.pdf: 1, 3, 4, 6, 7
IterMethBook_2ndEd.pdf: 1
NAB-22-29.pdf: 29
PDF32000_2008.pdf: 1, 2, 745, 748, 752
PLAW-117publ169.pdf: 1, 2, 3
WOCN22110969_20220808_WO2024031287A1_20240215-15.pdf: 11, 16, 17, 27, 35
WOJP25000663_20250110_WO2025203994A1_20251002-21.pdf: 21, 23, 28, 29, 31
WOJP25011522_20250324_WO2025205647A1_20251002-16.pdf: 5, 8, 16, 23, 35
WOKR25099365_20250214_WO2025174185A1_20250821-29.pdf: 2, 18, 53, 63, 81
WOUS25017352_20250226_WO2025184182A1_20250904-40.pdf: 2, 13, 37, 61, 73
a0372c1a-1592-4ee8-a199-60dcc9845d6a-26.pdf: 1
a1741b69-f690-4514-a583-474beaa05840-31.pdf: 1
a5a2e4e8-bf96-43c5-a518-324b99a05d68-186.pdf: 1
acroform_sample.pdf: 1
adc5ad5dbd8fef11_0015.pdf: 1
amt_handbook_sample.pdf: 1
annots_01.pdf: 1
annots_02.pdf: 1
asmeconf-accessible-PDF-UA-2.pdf: 1
b33ee337-1bc8-4e74-bb4d-2efb78996075-64.pdf: 1
b3f8917b0485daed_0007.pdf: 1
b5a2a4f812b9d285_0002.pdf: 1
b6855cce7fbfd31b_0004.pdf: 1
b766d7d18edf92b1_0002.pdf: 1
b7b2ec091feb5e36_0004.pdf: 1
b8c7fa72-357e-44dc-9174-bf36cd296e68-1.pdf: 1
b8eeb6ccc899ff43_0005.pdf: 1
b9a8492e20c62472_0001.pdf: 1
ba55e6a2-1a86-460d-bf2c-e01a6771657b-2.pdf: 1
baf6f228d11953b9_0052.pdf: 1
bb286f3945cca859_0004.pdf: 1
bc28af92f730f7a4_0001.pdf: 1
bitmap-halftone-10bpp-mmr.pdf: 1
bitmap-mmr.pdf: 1
bitmap-symbol-symhuff-texthuff.pdf: 1
bitmap_decoding_01.pdf: 1
boe-a-2022-7191-p1.pdf: 1
broken_media_box_v01.pdf: 1
bug_880920.pdf: 1
c0d183d3f51e558f_0014.pdf: 1
c2db7484a02dc614_0009.pdf: 1
c8702e75db7ff148_0001.pdf: 1
c879c7ccf5b9de33_0007.pdf: 1
c9612bab-d235-4788-8194-6cc78b4d7456-1.pdf: 1
c9f1771acf9f7e29_0001.pdf: 1
ccitt_complex_image_scan.pdf: 1
ccitt_with_invisiable_text.pdf: 1
code_and_formula.pdf: 1, 2
complex_invisible_fonts_01.pdf: 1
complex_invisible_fonts_02.pdf: 1
complex_invisible_fonts_04.pdf: 1
complex_invisible_fonts_05.pdf: 1
complex_jbig2_overlays.pdf: 1
core14-alias-no-widths-extended.pdf: 1
cropbox_versus_mediabox_01.pdf: 1
cropbox_versus_mediabox_02.pdf: 1, 2, 3
d01effade60c7832_0001.pdf: 1
d1772bd40a118271_0001.pdf: 1
da04f7ddb6f59004_0025.pdf: 1
dd2cc16445584ea7_0017.pdf: 1
ddf7d91a5a010970_0020.pdf: 1
dec179e2-d4e7-4419-bcc1-989720da6e0f-1.pdf: 1
dedae7460217c370_0016.pdf: 1
deep-mediabox-inheritance.pdf: 2
device_cymk_01.pdf: 1
device_gray_01.pdf: 1
device_n_black.pdf: 1
df49758bb5df51b4_0002.pdf: 1
dln-v1.pdf: 1
dln_07c6750858e79ee71c34fdf510d03fbbf61493ce0c837672dd86c5b2c6c9462c.pdf: 1
dln_096631dd18d20bbff1c89dddcbf7f2fd3d11f3aa2800aa3a5c695215dc19989d.pdf: 1
dln_0edc01d376c3301925f39f2c68b9c83b78aa39677b6810b436ce2302d5db8a88.pdf: 1
dln_104f22abf9f481aa323444ac8b404fca3d52df55c9397c294bc43075f2c078a8.pdf: 1
dln_116ab5b0f99390658c24887efe0b34060dad4eb8809fa90c2794e933d6ba54a9.pdf: 1
dln_123cd9c15dca0dbc8147101bae1c2d1829ac8b15fcfc5dc319ce3a49f3cbf7d9.pdf: 1
dln_1730803b2ced312e09bec6cf8f8138db7ae38a733596991951d13cb9360238ad.pdf: 1
dln_1f3567ab5e1bd6150bbbc9c591e05df3f4b34331ce8ca7bac69e2b038812b64d.pdf: 1
dln_23cb379bc6159a37e5488b65bb08ad295ce3ff21d9ddf682064330594ad59db3.pdf: 1
dln_24f6a9fb5a1343ac9cd2ccb2ba409fb06bedca068c01d0b9bb9879e29288806f.pdf: 1
dln_28a0c178f4bc66e8a945a7d570f5c04738e15f7917d48d6da98ebd5a6d99f11e.pdf: 1
dln_2994c0a210780ede54659f05995a2c20ae693657a8cd9bff4729903720fb5eaa.pdf: 1
dln_31fb483790783f7a5aebf2efeb2a5e81e2c6db2e30e40f02caa134f2c8869b53.pdf: 1
dln_3bef6ccbd48fe7990c9c5f2ae1f2af165c8233b895f478c75f05d6c6cf5f16fa.pdf: 1
dln_42265ee965a8c85f8bd71718cc452a820cff4d0b19ef010af7c03aba5551e9ef.pdf: 1
dln_47762d664db441febee1ce16f850bfdea407f896f50026cb341d4c4332cc64b0.pdf: 1
dln_50e877ffe930ec0bdd5ddbad2fd9caf41d00d308a0a7aa3aed2a59edbff3c64d.pdf: 1
dln_51b441c0038311652fc5a461aa2ccabf0558992b447dfa2ae91df4d801460ffe.pdf: 1
dln_5db56eedc88aada588e42fcd8795b61cef1b384b57f66e86a11803530534b02c.pdf: 1
dln_7145620b626e28e17deb09b5b4a38cb8434cb232ca0dee48449fba35065d7637.pdf: 1
dln_835d4dd76390a0ccb3d5b257f3ce021d3a03e2b1249d68558821930fb8bdf069.pdf: 1
dln_94fc1166595d391ee1cf7d160726b387557ff72ba99bc1b17dd1cb808a5490ed.pdf: 1
dln_95a44d0ee13e7480c6428b75731a84fb38155f8e870ac1f62112bc8a9bc8f9b9.pdf: 1
dln_a3dc2ba59f7cab5729d622c66f826c9b671ab392f89422f4e3d630740d62baa1.pdf: 1
dln_bf963befd079febf2803a959166b7c61251d9fcc0a8fdaf779bd0101532c3cde.pdf: 1
dln_c11b3a16eda2ad3f184a7ff00446832fa3c3a0f347d14821fe4fc55b925de52d.pdf: 1
dln_cb04c8894d68324ef2d411eea7807f8df8cfb53ae9f5c0b1a45556270fef650e.pdf: 1
dln_cfb45c751397e1d2aae56e6c17ef7b4f0317086bfc80bdd0e487d95bf083093c.pdf: 1
dln_d015b15a84ca0176396d123ad3145f6780bbc67027391a5e61dea6de79c9bca1.pdf: 1
dln_d125e23af5add755072795fca6e91d10c6120abdcb3c2c9181e7f3a3bbf402f6.pdf: 1
dln_dcea5d0eb77fbcac9289cc49d9388348fa023cd75cc737f3cc93c1dd60271f4d.pdf: 1
dln_e0d69adf23f6a28a053e21f66ca72c00890be4317708c0c05e8fd8c36dcd5bb8.pdf: 1
dln_e6440698be04bc45aa418cf0b4ab7b284d9bd397d9ed0c0edfaf1a5a07d73539.pdf: 1
dln_e79b4ce5502c8ab0d501fe6ad538b95c1c526d785fdb03f4c527e859424d4ca0.pdf: 1
dln_eaf6a7559ac3fa67d94710c7cbae341b54e57b899b6816de88966cc0cde5ed26.pdf: 1
dln_feaa52c83a30d39002105c95a2b8648d52b5cc5a84e13bebebb9ca5d25bc001d.pdf: 1
duplicate_bold_text_01.pdf: 1
e06bfb395b1826cb_0003.pdf: 1
e51ab3d7-eef6-45ec-8786-7ad2bdd4aaa7-17.pdf: 1
e66452d30c8e6462_0005.pdf: 1
e6d1f997f2a9eb3b_0004.pdf: 1
e6f72c8639b5513c_0012.pdf: 1
e7a3a534-9609-4dc9-9446-2d3a13c0b2ff-5.pdf: 1
ea2f9365fc886480_0004.pdf: 1
eac6df0b2a6f9cf0_0002.pdf: 1
ead2c552b489aac1_0004.pdf: 1
eb3f575f-9e5f-4558-a82c-68d19d6a37df-8.pdf: 1
eb508b16-d4b7-497b-b665-9cb04320e820-1.pdf: 1
ec62f8dc0265e965_0018.pdf: 1
eccb6c51-2413-4a89-98f6-f29b68db742d-72.pdf: 1
ef2d2702-732e-42fd-94a8-f105b703ddd9-6.pdf: 1
elsevier-00.pdf: 1, 4, 9
elsevier-angolan-coast.pdf: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19
f07ada90-61b5-41aa-b7bc-dc0f4b09cbb0-22.pdf: 1
f41b4838d5d45f01_0004.pdf: 1
f4874422049305d0_0002.pdf: 1
f7708bdc-df67-4ad4-8bbc-4efddb1f788c-1.pdf: 1
f986595088fd608f_0012.pdf: 1
fec9fa2e6da832e7_0010.pdf: 1
ff608f7bb175bb97_0010.pdf: 1
fillable_form.pdf: 1
font_01.pdf: 1
font_02.pdf: 1
font_03.pdf: 1
font_04.pdf: 1
font_05.pdf: 1
font_06.pdf: 1
font_07.pdf: 1
font_08.pdf: 1
font_09.pdf: 1
font_10.pdf: 1
font_11.pdf: 1, 2
form_fields.pdf: 1, 2, 3, 4, 5
ga-drivers-manual-2023-2024.pdf: 10
indexed_device_n.pdf: 1
indexed_iccbased.pdf: 1
inflate_jpeg.pdf: 1
jbig2_test_01.pdf: 1
jpeg_2000_01.pdf: 1
jpeg_retry_logic.pdf: 1
ligatures_01.pdf: 1, 2, 3, 4
macroman_encoding_bug_demo.pdf: 1
math_latex_formulas.pdf: 1, 2, 3, 4, 5
multi_page.pdf: 1, 2, 3, 4, 5
newspaper-00.pdf: 1
normal_4pages.pdf: 1, 2, 3, 4
ocr_test_rotated_000.pdf: 1
ocr_test_rotated_090.pdf: 1
ocr_test_rotated_180.pdf: 1
ocr_test_rotated_270.pdf: 1
picture_classification.pdf: 1, 2
redp5110_sampled.pdf: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18
right_to_left.pdf: 1
right_to_left_01.pdf: 1
right_to_left_02.pdf: 1
right_to_left_03.pdf: 1
right_to_left_04.pdf: 1
rotated_image.pdf: 1
rotated_page_01.pdf: 1
rotated_page_02.pdf: 1
rotated_text_01.pdf: 1
rotated_text_02.pdf: 1
rotated_text_03.pdf: 1
rotated_text_04.pdf: 1
rotated_text_05.pdf: 1
rotated_text_06.pdf: 1
rotated_text_07.pdf: 1
skipped_1page.pdf: 1, 2, 3
skipped_2pages.pdf: 1, 2, 3, 4
stream_parameter_misinterpretation_01.pdf: 1
stream_parameter_misinterpretation_02.pdf: 1
table_misidentified_as_form.pdf: 1
table_mislabeled_as_picture.pdf: 1
table_of_contents_01.pdf: 1, 2, 3, 4
tagpdf.pdf: 7
test-parent-mediabox.pdf: 1
text_as_lines_01.pdf: 1, 2, 3
text_as_lines_02.pdf: 1
tr254.pdf: 1, 2, 3
type3_fonts.pdf: 1
```
