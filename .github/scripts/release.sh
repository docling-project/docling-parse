#!/bin/bash

set -e  # trigger failure on error - do not remove!
set -x  # display command on output

if [ -z "${TARGET_VERSION}" ]; then
    >&2 echo "No TARGET_VERSION specified"
    exit 1
fi
CHGLOG_FILE="${CHGLOG_FILE:-CHANGELOG.md}"

# update package version
uvx --from=toml-cli toml set --toml-path=pyproject.toml project.version "${TARGET_VERSION}"
uvx --from=toml-cli toml set --toml-path=rust/Cargo.toml workspace.package.version "${TARGET_VERSION}"
uvx --from=toml-cli toml set --toml-path=rust/docling-pdf/Cargo.toml dependencies.docling-pdf-sys.version "${TARGET_VERSION}"
sed -i -E "s/^(project\(docling_pdf VERSION )[0-9.]+/\1${TARGET_VERSION}/" CMakeLists.txt
UV_FROZEN=0 uv lock --upgrade-package docling
cargo update --workspace --offline --manifest-path rust/Cargo.toml

# collect release notes
REL_NOTES=$(mktemp)
uv run --no-sync semantic-release changelog --unreleased >> "${REL_NOTES}"

# update changelog
TMP_CHGLOG=$(mktemp)
TARGET_TAG_NAME="dpdf-v${TARGET_VERSION}"
RELEASE_URL="$(gh repo view --json url -q ".url")/releases/tag/${TARGET_TAG_NAME}"
printf "## [${TARGET_TAG_NAME}](${RELEASE_URL}) - $(date -Idate)\n\n" >> "${TMP_CHGLOG}"
cat "${REL_NOTES}" >> "${TMP_CHGLOG}"
if [ -f "${CHGLOG_FILE}" ]; then
    printf "\n" | cat - "${CHGLOG_FILE}" >> "${TMP_CHGLOG}"
fi
mv "${TMP_CHGLOG}" "${CHGLOG_FILE}"

# push changes
git config --global user.name 'github-actions[bot]'
git config --global user.email 'github-actions[bot]@users.noreply.github.com'
./.github/scripts/check_versions.sh
git add pyproject.toml uv.lock CMakeLists.txt rust/Cargo.toml rust/docling-pdf/Cargo.toml rust/Cargo.lock "${CHGLOG_FILE}"
COMMIT_MSG="chore: bump version to ${TARGET_VERSION} [skip ci]"
git commit -m "${COMMIT_MSG}"
git push origin main

# create GitHub release (incl. Git tag) on the version commit, not on whatever main is by now
gh release create "${TARGET_TAG_NAME}" --target "$(git rev-parse HEAD)" -F "${REL_NOTES}"
