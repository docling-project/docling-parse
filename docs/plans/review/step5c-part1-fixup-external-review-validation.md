# Step 5c part 1 fix-up: validation of the external review (Codex)

Review: `review/step5c-part1-fixup-external-review-codex.md`, verdict REQUEST CHANGES, one finding (P2). The rest
approves the fix-up. This file checks only that finding.

## Finding 1 (P2): local scratch paths in the fix-up report

**Class: OVER-CAUTIOUS.** No fix is needed now.

### What the line contains

`review/step5c-part1-implementation-report.md:545` names the build dir and venv of the gate as
`/tmp/step5c1/build` and `/tmp/step5c1/venv-parity`. That is the shared `/tmp` root plus a folder named after the
step. It names no user, home folder, machine, VM, host, session, private repository or credential.

### What the rule says

- L201 (`LEDGER.md`) and the first hard rule of `HOST-PROMPT.md` forbid "temp or session folders", and in the same
  sentence list `/tmp` as an allowed placeholder ("Repo-relative paths or the placeholders `<repo>`, `<dev>`, `~`,
  `/tmp`, `<session>` ... are used instead").
- The local project rule file spells out what "temp or session folders" means: the macOS per-user temp and private
  system folders, and Claude session or scratchpad folders (`/tmp/claude-…`, project-slug folders, session UUIDs).
  A plain `/tmp/<step>/…` folder is not in that list, and `/tmp` is again given as a placeholder.
- The rule's purpose (the owner's words in L201) is to keep "local machine paths, names or credentials" out of git.
  A step-named `/tmp` folder discloses nothing of that kind.

So the reviewer read "temp folders" literally and missed that `/tmp` is itself the allowed form. The path is not the
kind L201 targets.

### How the history treats such paths

- `git grep` for `/tmp/<name>` in tracked files: 698 lines in 131 files at the tip, 668 of them already on the
  pushed `origin/docling-pdf` (for example 117 lines with `/tmp/step3b1`, 75 with `/tmp/audit-runtime`).
- `/tmp/step5c1` alone: 27 lines in the two step 5c part 1 review files; 26 come from six earlier commits
  (`60ef95e` to `0cc4e8d`) that the earlier reviews of part 1 accepted. Line 545 only repeats the same path.
- Session-style paths (`/tmp/claude-…`): 0 lines.

The finding is therefore not "introduced" by `6375243` in any meaningful sense: it follows the convention used
throughout the branch, including its public part.

### The asked fix

Replacing the paths and "sanitizing the affected commit" means a history rewrite. Those commits are still unpushed
(`origin` is 41 commits behind), so a rewrite is possible, but it would not be consistent: the same form stays in
26 other lines of part 1 and in 668 pushed lines, and pushed history can only move forward (HOST-PROMPT rule 2, no
force push). A rewrite of one line buys nothing.

If wanted anyway, the smallest fix is a new commit that replaces `/tmp/step5c1/` with `<session>/` on that line,
not a rewrite. I do not recommend it alone, since it treats one of 27 identical lines differently.

## Owner decision

Only one, and not blocking: whether L201 should also cover step-named `/tmp/<step>/…` folders. If yes, that is a
branch-wide sweep by new commits (about 700 lines), not a fix to this step; if no, L201 could say so in one clause
("`/tmp/<step>/…` is fine; `/tmp/claude-…` and other session folders are not") so reviewers stop flagging it.

## Result

The fix-up stands as approved by the rest of the review. Nothing to change in the step 5c part 1 commits.
