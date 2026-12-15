APPROVE

No findings; no fixes required.

The assert is always true on that branch. Both versions are `8.0.0`, and `uv.lock` changes only the root version. The installed angular parser recognizes both breaking markers and computes `8.0.0` from the existing `v7.28.0` tag. README claims match the code, including all three font variables. The benchmark edit changes comment spacing only. Nothing else changed.

Not run: builds, installs, tests, mypy or semantic-release; verification was read-only and static. No files changed.