from tests.regression_page_selection import REGRESSION_PAGE_SELECTION

HF_DATASET_REPO_ID = "docling-project/regression-dataset-for-docling-parse"
HF_DATASET_REVISION = "d62dc6a4b613ec9e524895f77b557c236d50ab7e"

REGRESSION_DIR = "tests/data/regression"

# Which pages of each regression document are decoded and verified. Consecutive
# pages of one document mostly repeat each other's code paths, so the suite
# samples a handful per document instead of decoding every page of every
# document.
PARSER_PAGE_RESTRICTIONS = REGRESSION_PAGE_SELECTION
