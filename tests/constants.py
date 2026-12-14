from tests.regression_page_selection import REGRESSION_PAGE_SELECTION

HF_DATASET_REPO_ID = "docling-project/regression-dataset-for-docling-parse"
HF_DATASET_REVISION = "f6556eca7f357ef6057b33732c75287867bb500b"

# the docling-pdf dataset (L138), built from the dataset above at its pin
DOCLING_PDF_DATASET_REPO_ID = "docling-project/regression-dataset-for-docling-pdf"
DOCLING_PDF_DATASET_REVISION = "3cd3b003a4e1e7d3385eaf5ee722e19fa068bfa7"

REGRESSION_DIR = "tests/data/regression"

# Which pages of each regression document are decoded and verified. Consecutive
# pages of one document mostly repeat each other's code paths, so the suite
# samples a handful per document instead of decoding every page of every
# document.
PARSER_PAGE_RESTRICTIONS = REGRESSION_PAGE_SELECTION
