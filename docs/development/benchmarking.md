# Benchmarking

The [performance benchmarks](../performance_benchmarks.md) compare docling-pdf with other widely used PDF packages
on parsing and rendering, with the method and the commands to reproduce them. The
[quality benchmarks](../quality_benchmarks.md) compare the text and the rendered pixels.

The tools behind them live under `scripts/benchmarking/`. Its
[README](https://github.com/docling-project/docling-parse/blob/main/scripts/benchmarking/README.md) describes each
entry point, its inputs and its outputs. The main ones:

- `run_performance_benchmarking.py`: measure: thread-scaling sweeps and the comparison across packages.
- `run_performance_eval.py`: plot: per-page distributions, thread scaling and correlations between packages.
- `run_performance_analysis.py`: drill down: replay the slowest pages with the native stage timings.
- `run_quality_benchmarking.py`: compare quality: the text and the rendered pixels of several PDF engines.

The publication workflow has one launcher. A full run can take hours:

```sh
bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

To publish a finished run, preview the change to the performance page first, then apply it after review:

```sh
uv run python scripts/tools/update_performance_docs.py --performance-run-dir RUN
uv run python scripts/tools/update_performance_docs.py --performance-run-dir RUN --apply
```

Results are organized by dataset and by machine. The publication step checks the size limits of the pages and
images before it writes any file.
