**APPROVE WITH CHANGES**

The amendment preserves the owner’s main decisions and has a workable dependency order. The issues below concern the completeness of the coordinate contract and the evidence required at each exit.

1. **P2 — D13 does not settle the boundary used by document-level destinations.**

   **Evidence:** `docs/plans/standalone-multilanguage-bindings.md:104`; `docs/plans/LEDGER.md:44`; `include/docling_pdf.h:256`; `src/parse/qpdf/outline.h:329`; `src/parse/qpdf/outline.h:444`.

   L197 defines P relative to the selected `page_boundary`, which can be crop or media. The planned tests cover only the crop boundary. However, destination records come from `document_info(doc)`, which has no boundary argument or request context; their dimensions currently come from the crop box.

   For an unrotated page with crop origin `(50,60)` and media origin `(0,0)`, user point `(100,500)` is `(50,440)` in crop P and `(100,500)` in media P. Merely subtracting the crop origin passes the proposed test while leaving destinations inconsistent with media-boundary pages.

   **Fix:** State how outline, named and open destination records select their boundary, including their reported dimensions, and include that work in part 2 across all four languages. Test both boundaries on the same offset page. If the intended contract is a crop-only exception to L197, give that exception a Q-number.

2. **P2 — The parity exception lists do not carry forward approved differences.**

   **Evidence:** `docs/plans/standalone-multilanguage-bindings.md:69`; `docs/plans/standalone-multilanguage-bindings.md:91`; `docs/plans/standalone-multilanguage-bindings.md:113`; `docs/plans/standalone-multilanguage-bindings.md:129`; `docs/plans/review/audit-1-runtime-evidence.md:137`.

   The common exit permits only changes “listed for the part.” Part 2 omits part 1’s surviving changes; part 3 allows no page-output changes despite retaining part 2’s changed geometry and destinations. The lists also omit existing approved differences, including raw XMP, URI normalization and the rotation-field meaning confirmed by L195.

   Read literally, the later exits cannot pass. Read loosely, they leave the implementer to decide which unlisted differences are acceptable, contrary to L139/L143.

   **Fix:** Define the gate as the existing reviewed baseline differences **plus the cumulative approved changes through the current part**. Give each baseline difference its ledger source and mapping. Make part 3’s statement “no additional page-output changes.”

3. **P2 — The named parity run cannot verify two outputs this step changes.**

   **Evidence:** `docs/plans/standalone-multilanguage-bindings.md:69`; `docs/plans/review/bench/audit-runtime/parity.py:68`; `docs/plans/review/bench/audit-runtime/parity.py:429`; `docs/plans/review/bench/audit-runtime/parity.py:443`; `docs/plans/review/bench/audit-runtime/parity.py:455`.

   The script compares cell quadrilateral corners, but omits the axis-box columns. Its outline comparison checks title, level and target page, but omits destination coordinates; named and open destination coordinates are also absent.

   Consequently, rerunning it cannot substantiate the promised corpus parity after the axis-box and destination changes. The proposed fixture checks are useful, but do not establish that all remaining corpus values still match after mapping.

   **Fix:** Explicitly assign the necessary parity extensions to parts 1 and 2: check axis boxes against independently derived corner bounds, and compare destination positions through the documented old-to-new frame mapping. Add a small perturbation self-check for each new comparison. Preserve the existing comparisons.

4. **P2 — The memory-option test passes when the option does nothing.**

   **Evidence:** `docs/plans/standalone-multilanguage-bindings.md:86`; `docs/plans/standalone-multilanguage-bindings.md:89`; `src/capi/docling_pdf.cpp:180`; `src/engine/docling_threaded_base.h:887`; `docs/plans/review/audit-6a-render-geometry-options.md:339`.

   Rejecting negative values and producing identical pages for positive values proves validation and output stability. It does not prove that the value reaches the engine or triggers memory release. An implementation that validates the option and discards it passes both checks—the capability gap L184 (3) requires closing.

   The Linux measurement also needs a stated route: measuring the old `run_scaling` implementation would not verify the new public option.

   **Fix:** Retain the four-language checks and add one focused native probe proving release is invoked at the configured interval through the public API, including disabled behavior at 0. Specify that B57’s measurement exercises that public route. Do not require a particular RSS reduction.

5. **P3 — L198 still states the superseded commit branch without an L200 marker.**

   **Evidence:** `docs/plans/LEDGER.md:43`, final process sentence; compare `docs/plans/LEDGER.md:41`.

   L198 still says “serial commits on `main` (U7).” L200 explicitly requires process rules containing that instruction to be amended and marked. U7, the host’s operative branch rules and the amendment’s process line are correctly updated.

   **Fix:** Append an L200 supersession marker to that clause, naming `docling-pdf`. Preserve the historical decision text.

The remaining substantive mapping holds:

- L184–L190 are carried by the introductory amendments and parts 1–2, including the explicitly relocated Python-editor item from D5.
- L194’s crop cache, L195’s decoded images, timing rename and rotated axis boxes, and L197’s converters and frame documentation are assigned.
- L199 is carried exactly at plan line 105: one table, position identity, matching parser/editor rows, raw user-space `/Rect` on every row, and an additional parser page-frame rect. Q55 is closed.
- Both host readings are reasonable: `arguments` retain their documented raw-PDF meaning, while derived destination points move; choosing point/rect calls, matrices, or both remains within L197.
- Every numbered master phase 2–3 step is assigned. Error categories precede caps; the editor and frame work precede annotations; the memory option precedes the SDK benchmark port; the freeze list follows the completed API.
- The estimates are plausible planning estimates. Part 1 is tight given D5’s breadth; part 2 appropriately carries the largest allowance.
- The requested backlog entries remain recorded with sources. B32, B35, B59, B74 and B97 are marked for pre-v1 work; B88–B96 and B98 remain deferred.
- 5d incorporates the old release scope and master 4.1–4.9, retains D10 for the owner, places the single upstream port after other work, locks contributions before that port, archives afterward, and freezes ABI 1 last. Docling phase 5 remains outside scope.
- The external review gate, Q-number rule, two-subagent maximum and pre-push privacy scan remain present.

I read the requested ledger decisions, backlog and questions; the amendment and historical release section; master §§2–5; the coordinate survey and crop/frame evidence; and relevant supporting audit sections. I traced the named parity functions, destination reader, shared document-info builder, parser construction and memory-release path at HEAD `5de6754b83d6a949650ec77cc5b6adb7997fe400`. Read-only commands included `rg`, numbered excerpts, Git status/diff checks and Python AST inspection. The branch is `docling-pdf`; the working tree remained clean.

Not checked: builds, runtime parity, sanitizers or the full suite. No files were modified or created; this is a plan and source review.

