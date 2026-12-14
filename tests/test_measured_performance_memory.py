"""The benchmark's memory reader measured on real child processes, moved out of
test_unit_performance_memory.py because they assert RSS readings (L349).

CI does not run them (it picks tests/test_unit_*.py); run them with `uv run pytest tests/test_measured_*.py`.
"""

import os
import subprocess
import sys
from pathlib import Path
from textwrap import dedent

import pytest

from tests.test_unit_performance_memory import _MEMORY, _REPORT, _SCRIPTS, _SUPPORTED


@pytest.mark.skipif(not _SUPPORTED, reason="OS RSS collection supports macOS/Linux")
def test_peak_belongs_to_each_fresh_child(tmp_path: Path):
    # Linux can retain pre-exec RSS inherited from the spawning process. Keep
    # pytest's imports out of the measured children's startup high-water mark.
    # Both children still share one monitor so a cumulative RUSAGE_CHILDREN
    # measurement would incorrectly retain the large child's peak for the small.
    monitor = dedent("""\
        import os
        import sys
        from pathlib import Path

        sys.path.insert(0, sys.argv[1])
        from _performance_memory import run_measured

        output = Path(sys.argv[2])
        command = [sys.executable, "-c", "import sys; b=bytearray(int(sys.argv[1]))"]
        for name, size in (("large", 64 * 2**20), ("small", 1024)):
            run_measured([*command, str(size)], output / (name + ".json"), mode="peak")
        print(os.getpid())
        """)
    monitor_pid = int(
        subprocess.check_output(
            [sys.executable, "-c", monitor, str(_SCRIPTS), str(tmp_path)], text=True
        )
    )
    large = _MEMORY.read_memory(tmp_path / "large.json")
    small = _MEMORY.read_memory(tmp_path / "small.json")
    assert len({large["pid"], small["pid"], monitor_pid, os.getpid()}) == 4
    command = [sys.executable, "-c", "import sys; b=bytearray(int(sys.argv[1]))"]
    assert large["peak_rss_bytes"] > small["peak_rss_bytes"] + 32 * 2**20
    assert _MEMORY.read_memory(tmp_path / "small.json") == small
    with pytest.raises(ValueError, match="exists"):
        _MEMORY.run_measured(command, tmp_path / "small.json", mode="peak")


@pytest.mark.skipif(not _SUPPORTED, reason="OS RSS collection supports macOS/Linux")
def test_profile_is_external_and_preserves_os_peak(tmp_path: Path):
    path = tmp_path / "profile.json"
    result = _MEMORY.run_measured(
        [
            sys.executable,
            "-c",
            "import time; b=bytearray(16*1024*1024); time.sleep(.2)",
        ],
        path,
        mode="profile",
        interval_ms=10,
    )
    assert result["pid"] != os.getpid()
    assert result["sample_count"] >= 2
    assert result["peak_rss_bytes"] > 16 * 2**20
    validated = _MEMORY.read_memory(path, {"mode": "profile", "interval_ms": 10})
    timeline = path.parent / validated["timeline"]
    rows = _REPORT.timeline_rows(timeline, validated)
    assert len(rows) == result["sample_count"]
    assert max(rss for _, rss in rows) == result["sampled_max_rss_bytes"]
    with pytest.raises(ValueError, match="settings differ"):
        _MEMORY.read_memory(path, {"mode": "profile", "interval_ms": 50})
    timeline.write_text(timeline.read_text() + "0,0,0\n")
    with pytest.raises(ValueError, match="changed"):
        _MEMORY.read_memory(path)


@pytest.mark.skipif(not _SUPPORTED, reason="OS RSS collection supports macOS/Linux")
def test_failed_child_keeps_diagnostic_peak_but_is_not_valid(tmp_path: Path):
    path = tmp_path / "failed.json"
    result = _MEMORY.run_measured(
        [sys.executable, "-c", "raise SystemExit(7)"], path, mode="peak"
    )
    assert result["returncode"] == 7
    assert result["complete"] is False
    assert result["peak_rss_bytes"] > 0
    with pytest.raises(ValueError, match="incomplete"):
        _MEMORY.read_memory(path)
