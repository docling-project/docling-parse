**APPROVE WITH CHANGES**

The fix-up implements all five validated review changes. One introduced wording issue remains in the master report.

1. **P2 — Step 3.10 extends the crop-only rule to page geometry.**  
   **Evidence:** `docs/plans/review/audit-0-master-report.md:142`; compare `docs/plans/LEDGER.md:41` (L202), `docs/plans/LEDGER.md:46` (L197), and `docs/plans/standalone-multilanguage-bindings.md:111`.  
   **Classification:** Introduced by the fix-up.

   The combined subject “`geometry` boxes and the outline, named and open destination points” is followed by “move to P, always on the crop box.” As written, this makes geometry crop-relative even when the request selects the media box. L202 restricts only document-level destination points; page geometry still follows the request’s boundary under L197.

   For an unrotated page with media origin `(0,0)` and crop box `(50,60,550,700)`, decoding with the media box must leave `geometry.crop` at `(50,60,550,700)`. Applying this row’s crop-only instruction would instead produce `(0,0,500,640)`.

   **Fix:** Replace that clause with: “`geometry` boxes move to the request’s page frame P; outline, named and open destination points move to crop-box P, always (L202).”

The five original findings are otherwise resolved:

- **Finding 1:** The plan names the crop box in destination docstrings and specifies the offset-page test with both crop and media decoding (`standalone-multilanguage-bindings.md:111`).
- **Finding 2:** The exit exceptions are cumulative and list audit-1 classes 1, 2, 4 and 5 with sources; part 3 permits “no further page-output changes” (`standalone-multilanguage-bindings.md:70`, `:137`).
- **Finding 3:** Part 1 adds the axis-box check; part 2 adds destination comparisons; existing comparisons stay. No deliberate-breakage run is added (`standalone-multilanguage-bindings.md:77`, `:91`, `:111`).
- **Finding 4:** The public-API release-count test detects a discarded option, and B57 uses the public option (`standalone-multilanguage-bindings.md:93`, `:96`).
- **Finding 5:** L198 has precisely the requested L200 marker; its remaining text is unchanged (`LEDGER.md:45`).

L202, the L197 refinement, Q56’s answered status, master §2 D13, §3 and phase 1 faithfully carry the owner’s answer. No new API is proposed. The fallback comparison against `from_user_space()` of raw destination arguments on a crop-decoded page follows the validation’s option (a) and L202.

For audit-1 class 4, L3 is an appropriate ownership reference, although it does not specifically record the image-size exception. I found no more specific ledger source; the direct evidence remains `audit-1-runtime-evidence.md:156`. This is docling-core’s guard, not an engine change.

Only the four scoped files changed. Existing decision rows changed solely by the required L197 refinement and L198 marker; L202 was added. Plan §1 onward—including §14—and both revision files are unchanged. No unrelated content movement or private data was found in the diff.

I ran read-only Git log/diff/status checks, `git diff --check`, `rg`, numbered document reads, and in-memory Python text comparisons and privacy-pattern scans. The working tree remained clean.

Not checked: builds, tests or runtime behavior, as requested. No files were created, modified or deleted; the remaining risk is the conflicting frame instruction in master step 3.10.