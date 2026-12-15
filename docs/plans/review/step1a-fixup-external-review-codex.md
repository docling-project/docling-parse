APPROVE

No findings. All six fixes match the list as amended by L16/Q14; nothing else changed. `cmap.h` removes only comments and a blank line, with no compiled-code effect. The exact §14 1a grep gate prints nothing at HEAD. `38bf252` and the constants search confirm the README’s missing-tool statement and open restoration question. `git diff --check` passes.

Not checked: builds or tests, as requested. No files changed.