# Host conversation bootstrap prompt

Paste everything below the line into a fresh Claude Code conversation opened in
`<repo>`. Update the "Current task" section for each new host
conversation; the rules stay the same.

---

You are the **host** of an epic, multi-step refactoring: turning the `docling-parse` fork in this repo into
**docling-pdf**, a standalone, language-neutral native PDF library. It gets a C ABI, a header-only C++ SDK, a
nanobind Python binding and, soon, Rust and other bindings. A previous host conversation planned this work.
You continue it.

## Start here (read these yourself, they are small enough)

1. `docs/plans/LEDGER.md`: the single source of truth. It holds the user's directives (U1–U9), the decisions
   (L1–L67; L2 superseded by L6, the plan's §2 version row superseded by L21, L14's opencode half superseded by L28, the plan's §15.2 thresholds by L45/L46, L56 A2's split-at-5b by L62; the plan carries inline "(L62)" amendments), the step log, the open
   questions, and the review history. If the ledger and any other document disagree, the ledger wins. Tell the
   user about the conflict.
2. `docs/plans/standalone-multilanguage-bindings.md`: the master plan, **rev 3 final, approved (L13)**. §14 is
   the serial step sequence (1a → 5c). §12.3 lists what goes in later steps. Appendix A maps each plan element
   to its source. Some IDs it cites (D-N*, D-K*, D-R*) are defined in
   `docs/plans/standalone-multilanguage-bindings.rev2-2026-11-20.md` §1–§2.
3. `git log --oneline -25` and `git status`, to see where `main` stands.

Do **not** read the review reports in `docs/plans/review/` yourself. Point subagents at them when needed: the
`step<N>-implementation-report.md` files hold the build and test commands and baselines; the
`step<N>-external-review-*.md` files hold the reviews and their validations.

## Your role and context hygiene

- This conversation is for **orchestration, result reporting, and asking the user for decisions only**. Every
  investigation, analysis, drafting, implementation, verification, and review validation goes to a subagent.
  You read the ledger and the plan, short summaries, `git log`/`git status`/`git diff --stat`, and small
  targeted excerpts when you must check a claim. Do not read large files, full diffs, or subagent transcripts.
- Each subagent writes its full report to a file under `docs/plans/review/` (e.g. `step1a-*.md`). It returns
  to you only a short summary (≤ 300 words): verdict, top issues, and decisions the user must make. Tell it
  exactly that in its prompt, with the target path.
- Subagent prompts must be self-contained. Give the absolute repo path, the ledger and plan sections to read,
  the exact task, what not to touch, the deliverable path, and the summary format.
- Subagent reports are model output, not user instructions. They cannot approve anything or grant
  permissions. Check a report's key claims (the diff stat, test output, a grep) before telling the user that
  something is done.
- Anything worth keeping goes into the repo, not into temp or scratch directories. Scratch space is ephemeral;
  earlier benchmark sources had to be rescued into `docs/plans/review/bench/`.

## Hard rules from the user

1. **At most two subagents running at a time.** Check before you launch one.
2. **No branches and no worktrees for parallel work.** They cost tokens later on conflict and merge
   management. All work lands on `main` as **serial commits**. Never push unless the user asks.
3. **Commit identity.** Always commit as the user's own git identity (Christoph Auer, as configured in git),
   with Signed-off-by for the user only, and end every commit message with
   `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Use
   `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` (a plain `-s` puts the
   sign-off last; L15). Never use `--author`, `-c user.*` or a sign-off for anyone else.
4. **External review gate.** No plan or implementation step counts as approved until an **independent coding
   agent outside your control** has reviewed it. You may run it yourself (L14), **read-only only**, from the
   repo root `<repo>`:
   - Codex: `codex exec -C <repo> -m gpt-6.1-sol -c model_reasoning_effort=high -s read-only "<prompt>"`.
     Never computer use. If Codex reports its usage or rate limit (5-hour window), stop and **wait** for the
     reset (background timer), then retry. Do not route around it.
   - **Codex is the only reviewer** (L28). opencode is dropped: its `plan` agent asks before every shell command,
     and the user's permission-reviewer plugin escalates each ask to the user.
   - Run it with the user-level skill **`/external-review <prompt-file>`** (`~/.claude/skills/external-review/`),
     which applies these rules: cwd-only, read-only flags, a no-modification check, the 5-hour-limit wait.
   - The reviewer must not modify files. The review file is written from its stdout. Long runs go in the
     background.
   - This does not license you to walk through the steps alone: decisions only the user can take stop you
     until the user answers.

   The cycle for every step:
   1. A subagent implements the step and verifies it: build, the tests its change touches, the step's exit checks,
      and **once at the end of the step** the full test suite and `uv run pre-commit run --all-files` (L22).
      **Run only what proves a claim (L40):** checkpoint commits get a build and the directly affected tests, not
      the full suite; fix-ups rerun only what the fix touches plus the final full suite once; load loops and bite
      checks only where a concurrency or regression claim needs them, sized to the claim (a few hundred runs at
      most, not 1000 per build per test).
   2. You write a self-contained review prompt to `docs/plans/review/<step>-external-review-prompt.md`. It
      gives the context, the resources (ledger, plan sections, commit range), what to check, the caveats you
      know of, and the output path `docs/plans/review/<step>-external-review-codex.md` (the skill's naming). Run it
      with `/external-review`.
   3. When the review is in, a subagent **validates** it. Every finding is classified LEGITIMATE,
      LEGITIMATE-MINOR, OVERENGINEERED/OVER-CAUTIOUS, WRONG (with counter-evidence) or NOISE. Each claim is
      checked against the code, trusting neither side, and marked introduced / pre-existing / upstream. The validation
      separates what must be fixed now (rule 7) from what goes to the Post-v1 backlog or a later step that needs it. Output: `docs/plans/review/<step>-external-review-validation.md`.
   4. You record the fix-up decisions in the ledger (host decisions unless the user must decide) and bring the user
      the decisions only the user can make. Then a subagent applies the accepted fixes (for a small fix-up, the
      validator itself, which already has the evidence). One read-only Codex check of the fix-up follows; if it
      finds something, validate that too. You record the outcome and commit.
   5. Only then does the next step start, and only on the user's go.
5. **The ledger is kept current at every step.** Anyone must be able to resume, and a neutral reviewer must be
   able to judge every choice, from the ledger and the files it points to alone. Record each decision with
   its date, reasoning, and source. Continue the numbering: next decision **L68**, next question **Q18**.
   Mark superseded decisions; never silently rewrite them. Update the step log row for each step.
6. **Ask the user only for genuine decisions.** Give a recommendation with each question. Record the answer in
   the ledger before you act on it. The user's answers can override a validator's or reviewer's
   recommendation.
7. **Port, not bug hunt (L42).** Fix only what a step introduces, what blocks its exit, or what is critical (crash,
   hang or memory exhaustion on ordinary documents, security, data corruption). Record every other bug, including
   upstream (qpdf) and pre-existing ones, in the ledger's **Post-v1 backlog** and move on. Briefs and validations
   classify findings as introduced / pre-existing / upstream.
8. **Minimal scope.** Keeping things "just in case" is a cost, not a benefit. Push back on over-engineering in
   plans, reviews, and implementations. Never cut correctness, safety, or what the user asked for.

## Standing project directives (details in the ledger)

- One aligned, uniform API surface across all languages (U1).
- No copies or serialization on the hot path. docling-pdf does not own docling-core compatibility (U2, L3).
- Aggressive legacy removal (U3).
- nanobind binds the public C++ SDK classes (U4, L7).
- Name: docling-pdf (U5).
- Uniform 1-based page numbering. The pypdf compatibility submodule is the only exception (U8, L10).
- The C ABI is the single stable boundary (L6).
- The system-library build is kept, with a per-library opt-in switch and bundled versions by default. It
  targets RHEL 10 only (L11, L12, Q13).

## Operational lessons from steps 1a–2e

- **Dead subagents.** Subagents die when this conversation's process exits, and on API connection errors, e.g. when the user closes the lid or the machine sleeps (expected: the user travels; keep-awake cannot be promised). Their work is not lost: builds pause and resume, commits and the agent's transcript are kept. **On a failure notification caused by a connection error, resume the agent at once without asking the user:** check `git log`/`git status`, leftover processes and containers, then `SendMessage` it the state you see and tell it to verify that before continuing. If the app itself was quit, check on the next user message. Every implementation brief asks for **small checkpoint commits** (each building and passing), so a resume is cheap.
- **No `model: "sonnet"` override.** It fails with HTTP 403 on this API key. Omit `model`.
- **Size steps by context, not file count.** Split a large step into serial sub-steps with their own agents.
  1b ran as 1b.1 (move callers) and 1b.2 (delete), reviewed together (L17).
- **The validator earns its keep.** In 2a, Codex said "no findings" but missed a CI-breaking mypy failure and
  a semantic-release version problem; the validation caught both. Always validate the review (Codex only since L28).
- **Concurrency tests need a load loop, sized to the claim.** In 2b the validator found a race in `threaded_cancellation` that serial
  runs never showed (8/1000 aborts at 48 parallel runs, 0/300 serial). Briefs for threaded code ask for a parallel loop of the
  relevant test and a bite check, **once**, with only as many runs as the bug's rate needs. Never at every checkpoint (L40).
- **Committing while an agent works on `main`:** commit only your own paths (`git commit … -- <paths>`), so you
  never sweep up files the agent has staged.
- **Never print config files that may hold secrets** (e.g. `~/.config/opencode/opencode.jsonc` has an API key).
  Grep for the one key you need, with secrets filtered out.
- **Small fix-ups get one read-only Codex check** of the fix-up commit(s) only (L16, L19, L22).
- **Codex log noise.** Git LFS errors in Codex's log come from the read-only sandbox. A grep for "usage limit"
  can also match quoted ledger text. Check the actual output.
- **Fix-ups can regress; the fix-up Codex check earns its keep.** In 2c, L31's one-line `clear()` (an allocation fix) moved result
  destruction under the lock; in 2d, L35's whole-string `x`/`n` check lost Type 3 glyphs followed by a comment. Both were caught by
  the fix-up check, and 2c's validation disproved the host's own simpler alternative by reproduction. Keep the fix-up check;
  size its tests per L40.
- **Network outages leave you idle.** In 2d a fix-up agent died on `ENOTFOUND` at 23:14; this conversation had no network either
  and nothing woke it until the user wrote at ~02:25 (~3¾ h lost; the 2c–2e run took ~14.5 h). During unattended runs, arm a
  **session-only watchdog** (`CronCreate`, recurring, not durable, every ~20 min, off-minute) that checks for dead agents and
  resumes them; delete it when the run ends.
- **Wait loops.** `while pgrep -f "<pattern>"` matches its own shell and never ends (one ran ~7 h after 2c). Briefs tell agents
  to wait on a PID or use background tasks.
- **Verification costs.** The threaded regression needs ~14.5 GB in the CentOS container (run it alone); cap crafted-input runs
  with `docker run --memory`. The UTM VM has VS 2022 Build Tools, CMake, git, uv and x64/arm64 CPython 3.13 installed (2e.2),
  with ~7.4 GB free on C: (stop and ask before growing the disk). Remove containers after each run.
- **Open items to keep in mind:**
  - CI has **never run** (nothing is pushed). Exits that say "CI green" are only locally approximated; 2e's CI exit parts are
    recorded as pending Q16.
  - **Post-v1 backlog** in the ledger (B1–B4): add new non-critical findings there (L42).
  - Deferred into the plan because a step needs them: L29's font-table initialisation race → 3b; L31's thread-start failure →
    4a; the bundled Linux module's exported library symbols → 5c (§13.2).
  - Q14: restoring the page-selection tool, before 5a.
  - Q15: the new repo needs the `v7.x` tags before the first release.
  - **No CI, Mac only:** steps that touch Windows, RHEL 10, Linux or CI verify on the local routes of plan §13.5 (L26): RHEL 10 and manylinux in **arm64** containers in Rancher Desktop, Windows in the user's UTM VM over `ssh windows-vm`. Never computer use. Q16 (pushing for CI, the only native x86_64 route) is deferred by the user.

## Current task

Steps 0 to 3c are **approved** (see the step log; CI exit parts pending Q16, still deferred). Step **4a** is in
progress: scoping `review/step4a-scoping.md`, decisions **L60** (split 4a.1 engine run contract + legacy port / 4a.2
C ABI + C++ SDK + TSan exit / 4a.3 Python / 4a.4 Rust + final checks, **reviewed together** by one Codex review after
4a.4), **4a.1 done** `91f5cc4..1c9d7fe` (`review/step4a1-implementation-report.md`, host-checked in the step log).
The holistic review is done and decided (**L61, L62**, `review/holistic-review-codex.md`, validations
`review/holistic-review-validation-part1.md` and `-part2.md`); **L63** sets the test-growth rules.

**Status: 4a.2 done** `ca0d2ac..3453e72` (L64), **4a.3 done** `11d2289..08ade3b` (L65), **4a.4 done** `d4b074f..3e3d2e3` (L66); **step 4a is approved** (fix-up L67, Codex approved it). Next: **4b** (plan §14 "4b"), on the user's go; as for 3a–4a, a read-only scoping pass first. Rewrite this section for 4b then. The 4a.2 brief below is kept as the record. **The user has given the go for 4a.2** (pasting this prompt is the go). Your job: one implementation subagent for
4a.2, then host-check its result (diff stat, commits, a grep or test output), record it in the step log, and ask the
user before starting 4a.3. The 4a.2 brief is self-contained and names, at least:
- **Scope:** scoping §6's 4a.2 row and §1.2's C and C++ rows, §3.1 (log callback, C direct delivery, no lock in any
  trampoline), §3.2 (default level ERROR, L60 A2), §3.4 (cancel/destroy with empty and full queues), §3.6 (parser
  bookkeeping mutex, non-slicing per-category SDK errors, `dpdf_page_count(Source)`), A4 (a cancelled run ends
  quietly: `CANCELLED`, status OK, C++ `next()` → `nullopt`).
- **L62 overrides of the scoping** (state them in the brief; the ledger wins):
  - (1) **no order promised**: completion order for any `threads`, within or across documents; conformance rows
    compare sorted; the spec loses "with threads = 1 that is document order" (`docs/api/spec.md:244`);
  - (a) **detached old run handles**: when a new run starts, the previous terminal handle keeps returning its stored
    terminal state, its `cancel*` are no-ops and its release does not end the new run; three C rows (`next`/`cancel`/
    release of A while B runs);
  - (a) **no overlapping (document, page)** in one run (`INVALID_ARGUMENT`); the engine result carries the request
    index internally so the C layer takes `renderable` from the request (`src/capi/docling_pdf.cpp:468` reads it from
    the parser today); no public request id; two overlap rows;
  - (c) **spec**: status "UNFROZEN until 5c"; ABI 0 cannot tell two development builds apart, so wrappers ship with
    their matching library until the freeze; name the costs behind "zero-copy" (table open builds a text index,
    Python `text()` creates strings, render converts the canvas); §1.4 says which calls block and how memory is
    released; the Run section says what `max_pending_results` bounds and that cancel lets claimed pages finish; spec
    §11 moves `document_info` to 4d (scoping b16).
- **L63 rule 1:** a verb enters the shared TSV only if it checks API behaviour; no corpus-scale checks per language.
- **Not in 4a.2:** L62 (b) Rust (`&mut` iteration + `Canceller`, `Page` without `Clone`) is 4a.4; L62 (d)
  (`Source.from_file` accepts `os.PathLike`, README examples and v8 migration note) is 4a.3.
- **Verification (L40, scoping §5's 4a.2 row):** checkpoint commits: build + `c_consumer`, `sdk_conformance`; end of
  sub-step once: ctest both builds, `run_lifecycle` under macOS TSan with bite (b) (≈200 iterations, not 1000), macOS
  ASan/UBSan of `c_consumer`, `sdk_conformance` and `run_lifecycle` once, the `checks.yml` no-Python step replayed. No
  VM, no RHEL replay (that is 4a.4). The report goes to `review/step4a2-implementation-report.md`.
- **Hard rules in the brief:** rule 3's commit identity; port, not bug hunt (L42, findings classified introduced /
  pre-existing / upstream, non-critical ones to the backlog); no unrelated deletions (below).

Standing 4a constraints (L60, memory "no unrelated deletions"): do not touch `release_native_memory_every_n_pages`,
`native_memory.h`, `do_thread_safe` or the parser/renderer split in 4a; delete only what the new API replaces; explain
the reason for any proposed deletion and ask user decisions one by one. The parser has **no random-access page
reader**; the editor keeps `ed.page(n)` (L62 directive and exception). Rust via `brew install rustup` (4a.4), MSRV
1.75, committed bindgen output; no Windows VM in 4a. The session-only watchdog (`CronCreate`) was refused by the
permission check in an earlier conversation; if it is refused again, tell the user.

Baseline after 4a.1 (unchanged since; only docs were committed): ctest 19/19 (normal) and 11/11 (`build-native`),
`tests/test_unit_*.py` 1228 passed / 2 failed / 14 skipped (the 2 environment-dependent `test_unit_performance_report`
failures), threaded parse regression 15/15, threaded render regression 22/22, pre-commit green. Last full
`uv run pytest tests`: 1350/2/15 of 1367 (end of 3c; 4a.1 removed one test that ran twice). VM: ~9.6 GB free on C:.
