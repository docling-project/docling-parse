# Maintainer procedure for regression updates

## Check out and rebuild the pull request

Confirm that the contributor has enabled maintainer edits and that you have
SSH access to GitHub. Start with a clean tracked working tree. Pass the fork
owner and branch, followed by the PR number.

```sh
PR_NUMBER=123
sh ./scripts/tools/checkout_pr.sh contributor:fix/example "$PR_NUMBER"
```

The script creates a local `pr-<number>-regression` branch, merges `origin/main`
with sign-off, and rebuilds the package with `uv`. Here `origin` is the upstream
code remote. The merge preserves the fork branch's published history. For
contributor submissions, see [Submitting pull requests](../CONTRIBUTING.md#scope).

## Regenerate and review ground truth

Ensure the local test data matches the current `HF_DATASET_REVISION` in
`tests/constants.py`. Record content hashes before running the update using
the [dataset review steps](../tests/README.md#working-with-dataset-changes).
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
Use `python scripts/tools/update_regression_dataset.py --dry-run` to preview
the parser copy. Its `--update-groundtruth` mode prompts before replacing
existing files. Copy reviewed renderer artifacts explicitly.

## Publish the dataset and update the pull request

Use a clean checkout of the [Hugging Face regression dataset](https://huggingface.co/datasets/docling-project/regression-dataset-for-docling-parse)
with Git LFS configured. Fast-forward its `main` to the latest published
revision before copying files. Stage the reviewed dataset files and check the
staged diff and `git lfs status`. From the dataset checkout, publish the
signed-off commit and a new tag. Use the same `PR_NUMBER` you passed to the
checkout script.

```bash
DATASET_TAG="pr-$PR_NUMBER-regression"
git commit -s -m "test: refresh ground truth for docling-parse #$PR_NUMBER"
git tag -a "$DATASET_TAG" -m "Regression ground truth for docling-parse #$PR_NUMBER"
git push origin main "refs/tags/$DATASET_TAG"
git rev-parse "$DATASET_TAG^{commit}"
```

In the code checkout, set `HF_DATASET_REVISION` to the printed commit SHA.
Run pytest without the update flag against the published revision before
committing. The test helper downloads the pinned revision when it changes.

```bash
uv run pytest
git diff --check
git diff -- tests/constants.py
git add tests/constants.py
git commit -s -m "test: update regression dataset revision"
sh ./scripts/tools/push_pr.sh contributor:fix/example
```

Stage any other reviewed code or documentation changes explicitly before
committing. Run the push script from your local PR branch with the same
`owner:branch` used for checkout. It pushes the current commit to the fork's
PR branch. Confirm that the fork branch points to the new commit and check
CI on the updated pull request.
