"""Raw-filled genuine PdfTextCell instances (option e'): do they survive docling's validation/serialization paths?"""
import copy, pickle, sys
sys.argv = ["x"]
from bench_construct import raw
from probe_semantics import ClusterLike, geometry
from docling_core.types.doc.page import SegmentedPdfPage
c = raw(1)
print("Cluster(cells=[c]) keeps identity:", ClusterLike(cells=[c]).cells[0] is c)
sp = SegmentedPdfPage(dimension=geometry(), char_cells=[], word_cells=[], textline_cells=[c])
print("SegmentedPdfPage(...) keeps identity:", sp.textline_cells[0] is c)
print("model_dump_json ok:", len(sp.model_dump_json()) > 0)
print("roundtrip equal:", SegmentedPdfPage.model_validate_json(sp.model_dump_json()).textline_cells[0] == c)
print("deepcopy/pickle ok:", copy.deepcopy(c) == c, pickle.loads(pickle.dumps(c)) == c)
c.index = 7; c.to_top_left_origin(100.0); print("mutation ok:", c.index, c.rect.coord_origin)
