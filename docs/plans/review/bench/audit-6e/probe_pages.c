/* Probe: a page range and a page list through the public C ABI, rendered. */
#include <stdio.h>
#include "docling_pdf.h"

#define CK(x) do { if((x) != DPDF_OK) { printf("error: %s\n", err ? dpdf_error_message(err) : "?"); return 1; } } while(0)

static int run_one(dpdf_parser_t* p, dpdf_request_t* q, const char* label)
{
  dpdf_error_t* err = NULL; dpdf_run_t* run = NULL;
  CK(dpdf_run_create(p, (const dpdf_request_t* const*)&q, 1, &run, &err));
  printf("%s ->", label);
  for(;;) {
    int32_t state = 0, no = 0; uint64_t doc = 0; dpdf_page_t* page = NULL;
    CK(dpdf_run_next(run, &state, &doc, &no, &page, &err));
    if(state != DPDF_RUN_PAGE) { printf(" (state %d)\n", state); break; }
    dpdf_image_t* img = NULL; int32_t w = 0, h = 0, f = 0; int64_t s = 0;
    CK(dpdf_page_render(page, 1.0, &img, &err));
    dpdf_image_info(img, &w, &h, &s, &f);
    printf(" %d:%dx%d", no, w, h);
    dpdf_image_release(img); dpdf_page_release(page);
  }
  dpdf_run_release(run);
  return 0;
}

int main(int argc, char** argv)
{
  dpdf_error_t* err = NULL; dpdf_source_t* src = NULL; dpdf_parser_t* p = NULL;
  uint64_t doc = 0; int32_t n = 0;
  CK(dpdf_source_from_file(argv[1], NULL, &src, &err));
  CK(dpdf_parser_create(4, 32, &p, &err));
  CK(dpdf_parser_load(p, src, &doc, &err));
  CK(dpdf_parser_page_count(p, doc, &n, &err));
  printf("page_count %d\n", n);

  dpdf_request_t* q = NULL;
  CK(dpdf_request_create(doc, &q, &err));
  CK(dpdf_request_set_range(q, 3, 6, &err));
  CK(dpdf_request_set_renderable(q, true, &err));
  if(run_one(p, q, "range 3..6")) return 1;
  dpdf_request_release(q);

  const int32_t pages[] = {17, 2, 9, 2};
  CK(dpdf_request_create(doc, &q, &err));
  CK(dpdf_request_set_pages(q, pages, 4, &err));
  CK(dpdf_request_set_renderable(q, true, &err));
  if(run_one(p, q, "pages {17,2,9,2}")) return 1;
  dpdf_request_release(q);

  dpdf_parser_release(p); dpdf_source_release(src);
  return 0;
}
