from tests.regression_page_selection import REGRESSION_PAGE_SELECTION

HF_DATASET_REPO_ID = "docling-project/regression-dataset-for-docling-parse"
# the first revision in format 2 (L347); the old format stays at f6556eca and earlier
HF_DATASET_REVISION = "26e76467b805cfceed8d9301c250cb41030bcb11"

REGRESSION_DIR = "tests/data/regression"

# Which pages of each regression document are decoded and verified. Consecutive
# pages of one document mostly repeat each other's code paths, so the suite
# samples a handful per document instead of decoding every page of every
# document.
PARSER_PAGE_RESTRICTIONS = REGRESSION_PAGE_SELECTION
