# Releasing

<!-- not-final: versioning | how the version is chosen and where it is written (L290, L312); recheck at each 0.x minor and at 1.0.0 -->

This page describes how a release is made today. The Rust crates are not published yet; their release will add to
it.

Releases are made from `main` by GitHub Actions:

1. **Run CD** (`.github/workflows/cd.yml`) is started by hand. It runs the checks, then asks
   python-semantic-release for the next version from the commit messages since the last tag: a `feat` commit
   raises the minor version, a `fix` or `perf` commit the patch version. If there is a new version, the release
   script (`.github/scripts/release.sh`) sets it in `pyproject.toml`, writes the release notes into
   `CHANGELOG.md`, commits and pushes to `main`, and creates the GitHub release with its tag `dpdf-v<version>`.
2. **Build and publish package** (`.github/workflows/release.yml`) runs when the GitHub release is published. It
   builds the source package and the wheels for every platform (`.github/workflows/wheels.yml`), signs them, adds
   them to the GitHub release and publishes them to PyPI. It also adds the release archives (the native install
   with the command, one per platform), the offline source release `docling-pdf-<version>.tar.xz` and their
   `SHA256SUMS`. Pull requests build and check all of them but publish nothing.

Before a release whose C header changed, compare its ABI with the record of 0.1 (`docs/api/abi/README.md`, "How
to compare a later build with it"): `abidiff` over the two dumps, and `diff` over the export lists. Within 0.1.x
both must report no change; for a new 0.x minor, list the changes in the release notes and add the new minor's
record beside the old one.

The version comes from the tags only (`version_source = "tag_only"` in `pyproject.toml`). docling-pdf releases
are tagged `dpdf-v<version>` (`tag_format`); the older docling-parse tags (`v0.1.0` to `v7.x`) stay. CD deletes
every other tag in its own clone before it asks python-semantic-release, because version 7 reads every
version-like tag. During 0.x a breaking change raises the minor version, not the major (`major_on_zero = false`);
1.0.0 is made on purpose.

The first release, 0.1.0, was tagged by hand (`dpdf-v0.1.0`, then `gh release create dpdf-v0.1.0`). CD refuses to
run without a `dpdf-v` tag; the release tool counts on from the last one. The release script tags its own version
commit (`--target`), and only `dpdf-v` tags publish.

CD also refuses to run when `project.version` in `pyproject.toml` differs from the last tag: a run pushed its version
commit but did not create its release. Create that release by hand on that commit:
`gh release create dpdf-v<version> --target <version commit>`.

PyPI takes the packages by trusted publishing: the publisher on PyPI names the repository `docling-project/docling-pdf`,
the workflow `wheels.yml` and the environment `pypi`. PyPI matches the workflow that holds the publish job, which is
`wheels.yml`, not `release.yml`, which calls it. The `pypi` environment accepts only `dpdf-v*` tags.

If a job of the release run fails, fix the cause and rerun only the failed jobs:
`gh run rerun <run id> --failed`. The rerun takes the packages the run already built, and its uploads to the GitHub
release replace the files of the same name.

The version is written in `pyproject.toml`, `uv.lock`, `CMakeLists.txt` and the Rust manifests (`rust/Cargo.toml`,
`rust/docling-pdf/Cargo.toml`, `rust/Cargo.lock`). The release script writes all of them and runs
`.github/scripts/check_versions.sh`, which fails if any differs, before it commits.
