// Micro-benchmark: per-object views vs. zero-copy columns over native-owned page storage.
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string_view.h>
#include <nanobind/stl/shared_ptr.h>
#include <memory>
#include <string>
#include <vector>
namespace nb = nanobind;

struct Cell { double r[8]; double x0, y0, x1, y1; uint32_t text_off, text_len; int32_t rendering_mode; uint8_t ltr; };

struct PageStore {
  std::vector<Cell> cells;
  std::string blob;
  explicit PageStore(size_t n) {
    cells.resize(n);
    for (size_t i = 0; i < n; ++i) {
      Cell &c = cells[i];
      for (int k = 0; k < 8; ++k) c.r[k] = i + k * 0.5;
      c.x0 = i; c.y0 = i + 1; c.x1 = i + 2; c.y1 = i + 3;
      std::string t = "w" + std::to_string(i);
      c.text_off = (uint32_t) blob.size(); c.text_len = (uint32_t) t.size(); blob += t;
      c.rendering_mode = 0; c.ltr = 1;
    }
  }
};

// A view: shares ownership of the page storage, so it stays valid after the page object dies.
struct CellView { std::shared_ptr<const PageStore> p; size_t i; const Cell &c() const { return p->cells[i]; } };

NB_MODULE(ext, m) {
  nb::class_<CellView>(m, "CellView")
    .def_prop_ro("r_x0", [](const CellView &v) { return v.c().r[0]; })
    .def_prop_ro("r_y0", [](const CellView &v) { return v.c().r[1]; })
    .def_prop_ro("r_x1", [](const CellView &v) { return v.c().r[2]; })
    .def_prop_ro("r_y1", [](const CellView &v) { return v.c().r[3]; })
    .def_prop_ro("r_x2", [](const CellView &v) { return v.c().r[4]; })
    .def_prop_ro("r_y2", [](const CellView &v) { return v.c().r[5]; })
    .def_prop_ro("r_x3", [](const CellView &v) { return v.c().r[6]; })
    .def_prop_ro("r_y3", [](const CellView &v) { return v.c().r[7]; })
    .def_prop_ro("text", [](const CellView &v) { return std::string_view(v.p->blob.data() + v.c().text_off, v.c().text_len); })
    .def_prop_ro("rendering_mode", [](const CellView &v) { return v.c().rendering_mode; });

  nb::class_<PageStore>(m, "Page")
    .def(nb::init<size_t>())
    .def("__len__", [](const PageStore &p) { return p.cells.size(); })
    .def("cell", [](nb::handle self, size_t i) {
        // shared_ptr aliasing from the Python-owned instance: keep the Python object alive
        PageStore *p = nb::inst_ptr<PageStore>(self);
        self.inc_ref();
        std::shared_ptr<const PageStore> sp(p, [h = self.ptr()](const PageStore *) { nb::gil_scoped_acquire g; Py_DECREF(h); });
        return CellView{sp, i};
      })
    .def("column", [](PageStore &p, int k) {
        // zero-copy strided view of one double field, owner = self (reference_internal)
        size_t n = p.cells.size();
        int64_t stride = sizeof(Cell) / sizeof(double);
        size_t shape[1] = {n}; int64_t strides[1] = {stride};
        return nb::ndarray<nb::numpy, const double, nb::ndim<1>>(&p.cells[0].r[k], 1, shape, nb::handle(), strides);
      }, nb::rv_policy::reference_internal)
    .def("texts", [](const PageStore &p) {
        nb::list_builder b(p.cells.size());
        for (auto &c : p.cells) b.put(nb::str(p.blob.data() + c.text_off, c.text_len));
        return b.commit();
      });
}
