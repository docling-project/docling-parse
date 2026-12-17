# Maintainer procedure for regression updates

This page is for maintainers who update the regression references of a
contributed pull request. Contributors do not publish references themselves:
see "Ground truth" in
[CONTRIBUTING.md](https://github.com/docling-project/docling-pdf/blob/main/CONTRIBUTING.md#ground-truth).

## Check out and rebuild the pull request

Confirm that the contributor has enabled maintainer edits and that you have
SSH access to GitHub. Start with a clean tracked working tree. Pass the fork
owner and branch, followed by the PR number.

```sh
PR_NUMBER=123
sh ./scripts/tools/checkout_pr.sh contributor:fix/example "$PR_NUMBER"
```

The scripts assume the fork is named `docling-pdf`. For a fork with another
name, for example one made before the repository was renamed, pass
`contributor/docling-parse:fix/example`.

The script creates a local `pr-<number>-regression` branch, merges `origin/main`
with sign-off, and rebuilds the package with `uv`, including the native library.
Here `origin` is the upstream code remote. The merge preserves the fork branch's
published history. For contributor submissions, see
[Submitting pull requests](https://github.com/docling-project/docling-pdf/blob/main/CONTRIBUTING.md#scope).

## Regenerate and review ground truth

Ensure the local test data matches the current `HF_DATASET_REVISION` in
`tests/constants.py`. Record content hashes before running the update using
the [dataset review steps](https://github.com/docling-project/docling-pdf/blob/main/tests/README.md#working-with-dataset-changes).
Run the affected ground-truth targets sequentially.

```bash
uv run pytest tests/test_regression_parse.py::test_reference_documents_from_filenames --update-groundtruth -q
# For renderer changes, also run the renderer ground-truth target.
uv run pytest tests/test_regression_threaded_render.py::test_rendered_pages_match_groundtruth --update-groundtruth -q
```

Compare the before and after hashes and inspect the changed pages. Read gzip
artifacts after decompression. For text fixes, compare words and lines against
the affected PDF and the evidence in the PR. Investigate changes outside
the expected scope and copy only verified artifacts into the dataset checkout.

`python scripts/tools/update_regression_dataset.py` previews the copy of the
PDFs and of the parser and renderer references of the selected pages into the
dataset checkout `.references/regression-dataset-for-docling-parse`; it changes
nothing. With `--update-groundtruth` it clones that checkout on `main` if it is
missing, copies new files and prompts before replacing existing ones. It never
deletes, commits or pushes.

## Publish the dataset and update the pull request

Use the dataset checkout `.references/regression-dataset-for-docling-parse` of
the [Hugging Face regression dataset](https://huggingface.co/datasets/docling-project/regression-dataset-for-docling-parse)
with Git LFS configured. Fast-forward its `main` to the latest published
revision before copying files. Stage the reviewed dataset files and check the
staged diff and `git lfs status`. From the dataset checkout, publish the
signed-off commit and a new tag. Use the same `PR_NUMBER` you passed to the
checkout script.

```bash
DATASET_TAG="pr-$PR_NUMBER-regression"
git commit -s -m "test: refresh ground truth for docling-pdf #$PR_NUMBER"
git tag -a "$DATASET_TAG" -m "Regression ground truth for docling-pdf #$PR_NUMBER"
git push origin main "refs/tags/$DATASET_TAG"
git rev-parse "$DATASET_TAG^{commit}"
```

In the code checkout, set `HF_DATASET_REVISION` to the printed commit SHA.
Fetch the conformance fixtures at the new pin, then run pytest without the
update flag against the published revision before committing. The test helper
downloads the pinned revision when it changes.

```bash
cmake -P cmake/conformance_fixtures.cmake
uv run pytest
git diff --check
git diff -- tests/constants.py
git add tests/constants.py
git commit -s -m "test: update regression dataset revision"
sh ./scripts/tools/push_pr.sh contributor:fix/example
```

Stage any other reviewed code or documentation changes explicitly before
committing. Run the push script from your local PR branch with the same
`owner:branch` (or `owner/repository:branch`) used for checkout. It pushes the
current commit to the fork's PR branch. Confirm that the fork branch points to
the new commit and check CI on the updated pull request.

## Change a conformance fixture

The conformance fixtures are not in this repository: the PDFs written by
`tests/conformance/make_fixtures.py` and the row tables (`slice.tsv`,
`docinfo.tsv`, `editor.tsv`, `editor4f.tsv` and their `*_output.tsv`) live in
the `conformance/` folder of the dataset. `cmake -P cmake/conformance_fixtures.cmake`
fetches them into `tests/conformance/` at `HF_DATASET_REVISION`. Every change of
a row needs a new dataset revision, so does an API change with new rows. A
version bump does not: the `version` row compares with the build's own version.

1. Edit the rows in `tests/conformance/`, or change the generator and run it:
   `uv run python tests/conformance/make_fixtures.py`. `password_aes256.pdf` and
   `password_raw.pdf` come out different on every run (random AES-256 salts);
   publish them only when their generator changes.
2. Run the conformance tests on the changed files: the unit tests, `ctest` and
   `cargo test` (see [Testing](testing.md)). While the pin stays, the fetcher
   keeps your changed files and warns about each one.
3. Preview the copy into the dataset checkout:
   `python scripts/tools/update_regression_dataset.py --conformance`. With
   `--update-groundtruth` added, it copies new files and shows each changed file
   (a text diff for the tables, sizes and SHA-256 otherwise) before it asks to
   replace it. It never deletes, commits or pushes. Answer `n` for the two
   password files unless their generator changed.
4. Publish the dataset commit and its tag as in
   [Publish the dataset and update the pull request](#publish-the-dataset-and-update-the-pull-request).
   The dataset's `.gitattributes` keeps `conformance/**` in Git LFS; the fetcher
   needs the SHA-256 that LFS records for every file.
5. Set `HF_DATASET_REVISION` in `tests/constants.py` to the new commit, run
   `cmake -P cmake/conformance_fixtures.cmake` and the tests again, and commit
   the pin in the same pull request as the code change.

In the code pull request, a fixture change shows only as the pin change.
Reviewers read the dataset commit's diff.
