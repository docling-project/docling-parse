import json
import os
from pathlib import Path

import pytest

from tests.constants import HF_DATASET_REVISION


def pytest_addoption(parser) -> None:
    parser.addoption(
        "--update-groundtruth",
        action="store_true",
        default=False,
        help="Rewrite parser and renderer groundtruth fixtures.",
    )
    parser.addoption(
        "--render-visualizations",
        choices=("above-tolerance", "all", "none"),
        default="above-tolerance",
        help=(
            "Which three-panel renderer comparison images to write to "
            "tests/data/visualizations (above-tolerance)."
        ),
    )


def pytest_configure(config) -> None:
    config.addinivalue_line(
        "markers",
        "groundtruth: tests that compare or update checked-in groundtruth fixtures",
    )
    config.addinivalue_line(
        "markers",
        "pypdfium: tests that report pixel differences against pypdfium2;"
        " a docling-pdf render error fails them",
    )


@pytest.fixture
def update_groundtruth(request) -> bool:
    return request.config.getoption("--update-groundtruth")


@pytest.fixture
def render_visualizations(request) -> str:
    return request.config.getoption("--render-visualizations")


CONFORMANCE = Path(__file__).parent / "conformance"


def _selected_files(config) -> list[str]:
    return [
        Path(arg.split("::")[0]).name for arg in config.args if not arg.startswith("-")
    ]


def _check_conformance_fixtures(config) -> None:
    """Stop with the fetch command unless tests/conformance/ holds the pinned listing's files.

    Only a selection naming `test_regression_*` files exclusively is known not
    to read the folder. The fixtures live in the regression dataset; the unit
    tests run without huggingface_hub, so this names the fetch instead of doing it.
    """
    files = _selected_files(config)
    if files and all(name.startswith("test_regression_") for name in files):
        return
    fetch = "run: cmake -P cmake/conformance_fixtures.cmake"
    revision = CONFORMANCE / ".hf_revision"
    listing = CONFORMANCE / ".listing.json"
    if (
        not listing.is_file()
        or not revision.is_file()
        or revision.read_text() != HF_DATASET_REVISION
    ):
        pytest.exit(f"tests/conformance/ is not at HF_DATASET_REVISION; {fetch}", 4)
    # presence only: a maintainer tests edited rows before publishing them
    for entry in json.loads(listing.read_text()):
        path = CONFORMANCE / Path(entry["path"]).name
        if not path.is_file():
            pytest.exit(f"tests/conformance/{path.name} is missing; {fetch}", 4)


def _selection_needs_corpus(config) -> bool:
    """Whether the selected tests can reach the regression corpus.

    Only a selection naming `test_unit_*` files exclusively is known not to:
    those build the document they are about. Everything else -- a bare
    `pytest`, a directory, a `-k` expression -- is assumed to need the corpus,
    so the cheap case has to prove itself and a mistake here costs a download
    rather than a confusing failure.
    """
    files = _selected_files(config)
    if not files:
        return True

    return not all(name.startswith("test_unit_") for name in files)


def pytest_sessionstart(session) -> None:
    _check_conformance_fixtures(session.config)
    if not _selection_needs_corpus(session.config):
        return

    force = os.getenv("DOCLING_PDF_TEST_DATA_FORCE_DOWNLOAD", "").lower() in {
        "1",
        "true",
        "yes",
    }
    # here, not at the top: the unit tests run without huggingface_hub (the wheel test step, Q161)
    from tests.data_utils import ensure_test_data_downloaded

    ensure_test_data_downloaded(force=force)
