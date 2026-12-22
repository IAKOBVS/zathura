/* Reproduces the int truncation/overflow in search_page_index().
 *
 * The function takes an unsigned int page count but narrows it to int:
 *   const int n    = (int)num_pages;
 *   const int page = (int)(start % num_pages) + step * (int)(i % num_pages);
 *   return (unsigned int)(((page % n) + n) % n);
 * For num_pages > INT_MAX the narrowing is implementation-defined, the
 * multiplication can overflow (UB) and the final modulo with a negative
 * divisor returns a value that is no longer a valid page index.
 *
 * Build (same flags as the other test/reproduce cases):
 *   Z=/home/james/.local/src/iakobvs-workspace/zathura; B=$Z/build
 *   cc -O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
 *      -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
 *      $Z/test/reproduce/audit-AI-search-page-index/repro.c -o /tmp/opencode/a1 \
 *      -Wl,--start-group $B/libzathura.a -lm \
 *      $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 \
 *        libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz \
 *      -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group
 *   /tmp/opencode/a1
 */
#include <glib.h>
#include <limits.h>

#include "utils.h"

/* the documented contract: i-th page visited when walking num_pages pages
 * from start in direction step, wrapping around. Computed with 64-bit
 * intermediates so that every unsigned int page count is representable. */
static unsigned int reference(unsigned int num_pages, unsigned int start, int step, unsigned int i) {
  if (num_pages == 0) {
    return 0;
  }
  const gint64 n = (gint64)num_pages;
  const gint64 p = (gint64)(start % num_pages) + (gint64)step * (gint64)(i % num_pages);
  return (unsigned int)(((p % n) + n) % n);
}

int main(void) {
  struct {
    unsigned int num_pages;
    unsigned int start;
    int step;
    unsigned int i;
  } cases[] = {
      {10, 3, 1, 2},
      {UINT_MAX, 0, 1, 1},
      {UINT_MAX, 0, -1, 1},
      {2147483649u, 0, 1, 1},
      {3000000000u, 0, 1, 1},
      {3000000000u, 2999999999u, -1, 1},
  };

  unsigned int failures = 0;
  for (size_t c = 0; c < G_N_ELEMENTS(cases); ++c) {
    const unsigned int got = search_page_index(cases[c].num_pages, cases[c].start, cases[c].step, cases[c].i);
    const unsigned int want = reference(cases[c].num_pages, cases[c].start, cases[c].step, cases[c].i);
    const bool in_range = got < cases[c].num_pages;
    const bool ok = got == want;
    if (!ok) {
      failures++;
    }
    g_print("num_pages=%-10u start=%-10u step=%2d i=%-2u -> got=%-10u want=%-10u%s%s\n", cases[c].num_pages,
            cases[c].start, cases[c].step, cases[c].i, got, want, ok ? "" : "  MISMATCH",
            in_range ? "" : "  OUT-OF-RANGE");
  }

  g_print("%u/%" G_GSIZE_FORMAT " cases wrong\n", failures, G_N_ELEMENTS(cases));
  return failures == 0 ? 0 : 1;
}
