from tests.regression_page_selection import REGRESSION_PAGE_SELECTION

HF_DATASET_REPO_ID = "docling-project/regression-dataset-for-docling-parse"
HF_DATASET_REVISION = "7f1cfbf1e6a91d6cbc5683e74b4d2004cbda10d0"

REGRESSION_DIR = "tests/data/regression"

# Which pages of each regression document are decoded and verified. Consecutive
# pages of one document mostly repeat each other's code paths, so the suite
# samples a handful per document instead of decoding every page of every
# document.
PARSER_PAGE_RESTRICTIONS = REGRESSION_PAGE_SELECTION
