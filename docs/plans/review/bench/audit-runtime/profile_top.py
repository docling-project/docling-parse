"""Print the top functions of a cProfile dump (perf_client.py --profile), by own time and by cumulative time."""

import pstats
import sys

st = pstats.Stats(sys.argv[1])
n = int(sys.argv[2]) if len(sys.argv) > 2 else 25
print(f"total profiled time: {st.total_tt:.2f} s")
st.sort_stats("tottime").print_stats(n)
st.sort_stats("cumulative").print_stats(n)
