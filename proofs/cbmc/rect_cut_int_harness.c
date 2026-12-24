/*
 * CBMC harness for the zathura rectangle-grid partition lemma
 * (cut_rectangle / flatten_rectangles, zathura/utils.c ~:757-800).
 *
 * Why a model and not the C: rect_cut_harness.c copied the C verbatim and got
 * stuck in SSA/propositional reduction because the code stores uintptr_t
 * coordinates in a void* list and casts them back, and uses IEEE-754 double
 * arithmetic.  On the integer-valued domain (exactly where ufloor/uceil are
 * the identity) the algorithm only depends on the *sets* of distinct x/y cut
 * lines, so this model represents those sets as bitmasks and walks the
 * coordinates in ascending order - the same grid the C produces, with
 * constant loop bounds.
 *
 * Proved for every small input rectangle (x1<x2, y1<y2) and every small set of
 * grid points: every emitted cell lies inside the input rectangle, is
 * non-empty, no two cells overlap, and the cell areas sum to the input area -
 * i.e. an exact partition.
 */
#include <assert.h>
#include <stddef.h>

#include "cprover_stubs.h"

#define W 6    /* coordinates in 0..W */
#define MAXP 4 /* at most MAXP grid points */
#define MAXL ((W + 1) * (W + 1))

typedef unsigned int uptr;
typedef unsigned int mask_t;

typedef struct {
  uptr x1, y1, x2, y2;
} cell_t;

typedef struct {
  uptr x, y;
} point_t;

static void line_add(mask_t* m, uptr v) {
  *m |= (1u << v);
}

/* integer/bitmask model of cut_rectangle: same grid, constant bounds */
static void cut_rectangle(cell_t rect, const point_t* points, size_t npts, cell_t* out, size_t* out_n) {
  mask_t xs = 0, ys = 0;

  line_add(&xs, rect.x2);
  line_add(&ys, rect.y2);

  for (size_t idx = 0; idx < npts; ++idx) {
    if (points[idx].x > rect.x1 && points[idx].x < rect.x2) {
      line_add(&xs, points[idx].x);
    }
    if (points[idx].y > rect.y1 && points[idx].y < rect.y2) {
      line_add(&ys, points[idx].y);
    }
  }

  *out_n    = 0;
  uptr x    = rect.x1;
  for (uptr cx = 0; cx <= W; ++cx) {
    if (!(xs & (1u << cx))) {
      continue;
    }
    uptr y = rect.y1;
    for (uptr cy = 0; cy <= W; ++cy) {
      if (!(ys & (1u << cy))) {
        continue;
      }
      out[*out_n] = (cell_t){x, y, cx, cy};
      ++*out_n;
      y = cy;
    }
    x = cx;
  }
}

uptr nondet_uptr(void);

int main(void) {
  cell_t rect;
  rect.x1 = nondet_uptr();
  rect.y1 = nondet_uptr();
  rect.x2 = nondet_uptr();
  rect.y2 = nondet_uptr();
  __CPROVER_assume(rect.x2 <= W && rect.y2 <= W);
  __CPROVER_assume(rect.x1 < rect.x2 && rect.y1 < rect.y2);

  point_t points[MAXP];
  size_t npts = nondet_uptr();
  __CPROVER_assume(npts <= MAXP);
  for (size_t i = 0; i < MAXP; ++i) {
    points[i].x = nondet_uptr();
    points[i].y = nondet_uptr();
    __CPROVER_assume(points[i].x <= W && points[i].y <= W);
  }

  cell_t out[MAXL];
  size_t out_n = 0;
  cut_rectangle(rect, points, npts, out, &out_n);

  __CPROVER_assume(out_n <= MAXL);

  unsigned long total = 0;
  for (size_t i = 0; i < out_n; ++i) {
    cell_t c = out[i];
    __CPROVER_assert(c.x1 >= rect.x1 && c.x2 <= rect.x2, "cell x inside input rect");
    __CPROVER_assert(c.y1 >= rect.y1 && c.y2 <= rect.y2, "cell y inside input rect");
    __CPROVER_assert(c.x1 < c.x2 && c.y1 < c.y2, "cell is non-empty");
    total += (unsigned long)(c.x2 - c.x1) * (unsigned long)(c.y2 - c.y1);
  }
  __CPROVER_assert(total == (unsigned long)(rect.x2 - rect.x1) * (unsigned long)(rect.y2 - rect.y1),
                   "total area preserved");

  /* Structural tiling instead of the O(n^2) pairwise disjointness check:
   * out is row-major (x ascending, then y ascending).  Consecutive cells in a
   * row must abut in y; a new row must abut the previous row in x, start at
   * rect.y1 and the previous row must end at rect.y2; the first cell starts
   * at the rect origin and the last ends at the rect corner.  Together this
   * makes the cells an exact tiling of the rectangle (hence pairwise
   * disjoint), and the check is O(n) so larger W stays tractable. */
  __CPROVER_assert(out_n >= 1, "at least one cell");
  if (out_n >= 1) {
    __CPROVER_assert(out[0].x1 == rect.x1 && out[0].y1 == rect.y1, "first cell starts at rect origin");
    __CPROVER_assert(out[out_n - 1].x2 == rect.x2 && out[out_n - 1].y2 == rect.y2, "last cell ends at rect corner");
  }
  for (size_t i = 0; i + 1 < out_n; ++i) {
    cell_t a = out[i];
    cell_t b = out[i + 1];
    if (a.x1 == b.x1) {
      __CPROVER_assert(a.x2 == b.x2, "same row shares x interval");
      __CPROVER_assert(a.y2 == b.y1, "same row abuts in y");
    } else {
      __CPROVER_assert(b.x1 == a.x2, "rows abut in x");
      __CPROVER_assert(a.y2 == rect.y2, "row ends at rect top");
      __CPROVER_assert(b.y1 == rect.y1, "row starts at rect bottom");
    }
  }

  return 0;
}
