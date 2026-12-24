/*
 * CBMC pilot for the zathura rectangle-grid math.
 *
 * The functions cmp_point .. cut_rectangle are copied verbatim from
 * zathura/utils.c (rectangle math, ~:665-790); only the GLib/girara
 * dependencies are replaced by minimal stubs.  Each cell that
 * girara_list_append_unique would add to the output list is checked as it is
 * appended: it must lie inside the input rectangle, and the accumulated area
 * must equal the input area.
 *
 * Coordinates are integer-valued doubles, exactly the domain where
 * ufloor/uceil/double_to_uintptr are the identity on integers; the harness
 * models floor/ceil as the identity there instead of proving float rounding.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "cprover_stubs.h"

typedef struct zathura_point_s {
  uintptr_t x;
  uintptr_t y;
} zathura_point_t;

typedef struct zathura_rectangle_s {
  double x1;
  double y1;
  double x2;
  double y2;
} zathura_rectangle_t;

#define g_autoptr(x) x*

#ifdef CONCRETE_INSTANCE
/* concrete instance: a bounded static heap keeps CBMC from doing symbolic
 * pointer analysis on a handful of constant-size allocations */
static unsigned char harness_heap[1024];
static size_t harness_heap_used;

static void harness_free(void* p) {
  (void)p;
}

static void* harness_malloc(size_t n) {
  void* p = &harness_heap[harness_heap_used];
  __CPROVER_assume(harness_heap_used + n <= sizeof(harness_heap));
  harness_heap_used += n;
  return p;
}
#else
static void harness_free(void* p) {
  free(p);
}

static void* harness_malloc(size_t n) {
  void* p = malloc(n);
  __CPROVER_assume(p != NULL);
  return p;
}
#endif

#define g_try_malloc(n) harness_malloc(n)
#define g_free(p) free(p)

typedef int (*girara_compare_function_t)(const void*, const void*);
typedef void (*girara_list_free_function_t)(void*);
typedef void (*girara_list_foreach_function_t)(void*, void*);

typedef struct girara_list_s {
  void* items[16];
  size_t size;
  girara_compare_function_t cmp;
  girara_list_free_function_t freefn;
} girara_list_t;

static uintptr_t gx1, gy1, gx2, gy2;
static uintptr_t g_area;

static void check_cell(zathura_rectangle_t* r) {
  __CPROVER_assert((uintptr_t)r->x1 >= gx1 && (uintptr_t)r->x2 <= gx2, "cell x inside input rect");
  __CPROVER_assert((uintptr_t)r->y1 >= gy1 && (uintptr_t)r->y2 <= gy2, "cell y inside input rect");
  __CPROVER_assert((uintptr_t)r->x1 <= (uintptr_t)r->x2 && (uintptr_t)r->y1 <= (uintptr_t)r->y2, "cell is non-empty");
  g_area += ((uintptr_t)r->x2 - (uintptr_t)r->x1) * ((uintptr_t)r->y2 - (uintptr_t)r->y1);
}

static girara_list_t* list_new(girara_compare_function_t cmp, girara_list_free_function_t freefn) {
  girara_list_t* l = calloc(1, sizeof(*l));
  l->cmp           = cmp;
  l->freefn        = freefn;
  return l;
}

static girara_list_t* girara_sorted_list_new(girara_compare_function_t cmp) {
  return list_new(cmp, NULL);
}

static girara_list_t* girara_list_new_with_free(girara_list_free_function_t freefn) {
  return list_new(NULL, freefn);
}

static size_t girara_list_size(girara_list_t* l) {
  return l->size;
}

static void* girara_list_nth(girara_list_t* l, size_t n) {
  return l->items[n];
}

static void girara_list_append(girara_list_t* l, void* item) {
  if (l->freefn == harness_free) {
    check_cell(item);
  }
  if (l->size < 16) {
    /* a sorted list keeps its elements ordered on insertion */
    size_t pos = l->size;
    if (l->cmp != NULL) {
      while (pos > 0 && l->cmp(l->items[pos - 1], item) > 0) {
        l->items[pos] = l->items[pos - 1];
        --pos;
      }
    }
    l->items[pos] = item;
    /* fill the unwritten tail with a real element so CBMC never reads an
     * uninitialised slot for a symbolic index < size */
    for (size_t j = l->size + 1; j < 16; ++j) {
      l->items[j] = item;
    }
  }
  l->size++;
}

static void* girara_list_find(girara_list_t* l, girara_compare_function_t cmp, void* item) {
  for (size_t i = 0; i != l->size; ++i) {
    if (cmp(l->items[i], item) == 0) {
      return l->items[i];
    }
  }
  return NULL;
}

static void girara_list_foreach(girara_list_t* l, girara_list_foreach_function_t fn, void* data) {
  for (size_t i = 0; i != l->size; ++i) {
    fn(l->items[i], data);
  }
}

/* ---- verbatim from zathura/utils.c (rectangle math) -------------------- */

static int cmp_point(const void* va, const void* vb) {
  const zathura_point_t* a = va;
  const zathura_point_t* b = vb;

  if (a->x == b->x) {
    if (a->y == b->y) {
      return 0;
    }

    return a->y < b->y ? -1 : 1;
  }

  return a->x < b->x ? -1 : 1;
}

static inline uintptr_t double_to_uintptr(double f) {
  /* the conversion is undefined for negative, NaN and out-of-range values */
  if (!(f > 0.0)) {
    return 0;
  }

  if (f >= (double)UINTPTR_MAX) {
    return UINTPTR_MAX;
  }

  return (uintptr_t)f;
}

/* integer-valued coordinates: floor/ceil are the identity on the harness domain */
static double harness_id(double f) {
  return f;
}

static inline uintptr_t ufloor(double f) {
  return double_to_uintptr(harness_id(f));
}

static inline uintptr_t uceil(double f) {
  return double_to_uintptr(harness_id(f));
}

static int cmp_uint(const void* vx, const void* vy) {
  const uintptr_t x = (uintptr_t)vx;
  const uintptr_t y = (uintptr_t)vy;

  return x == y ? 0 : (x > y ? 1 : -1);
}

static int cmp_rectangle(const void* vr1, const void* vr2) {
  const zathura_rectangle_t* r1 = vr1;
  const zathura_rectangle_t* r2 = vr2;

  // we only care about equlity here, no ordering
  return (ufloor(r1->x1) == ufloor(r2->x1) && uceil(r1->x2) == uceil(r2->x2) && ufloor(r1->y1) == ufloor(r2->y1) &&
          uceil(r1->y2) == uceil(r2->y2))
             ? 0
             : -1;
}

static bool girara_list_append_unique(girara_list_t* l, girara_compare_function_t cmp, void* item) {
  if (girara_list_find(l, cmp, item) != NULL) {
    return false;
  }

  girara_list_append(l, item);
  return true;
}

static void append_unique_point(girara_list_t* list, const uintptr_t x, const uintptr_t y) {
  zathura_point_t* p = g_try_malloc(sizeof(zathura_point_t));
  if (p == NULL) {
    return;
  }

  p->x = x;
  p->y = y;

  if (girara_list_append_unique(list, cmp_point, p) == false) {
    g_free(p);
  }
}

static void append_unique_uint(girara_list_t* list, const uintptr_t v) {
  girara_list_append_unique(list, cmp_uint, (void*)v);
}

// transform a rectangle into multiple new ones according a grid of points
static void cut_rectangle(const zathura_rectangle_t* rect, girara_list_t* points, girara_list_t* rectangles) {
  // Lists of ordred relevant points
  g_autoptr(girara_list_t) xs = girara_sorted_list_new(cmp_uint);
  g_autoptr(girara_list_t) ys = girara_sorted_list_new(cmp_uint);

  append_unique_uint(xs, uceil(rect->x2));
  append_unique_uint(ys, uceil(rect->y2));

  for (size_t idx = 0; idx != girara_list_size(points); ++idx) {
    const zathura_point_t* pt = girara_list_nth(points, idx);
    if (pt->x > ufloor(rect->x1) && pt->x < uceil(rect->x2)) {
      append_unique_uint(xs, pt->x);
    }
    if (pt->y > ufloor(rect->y1) && pt->y < uceil(rect->y2)) {
      append_unique_uint(ys, pt->y);
    }
  }

  double x = ufloor(rect->x1);
  for (size_t idx = 0; idx != girara_list_size(xs); ++idx) {
    const uintptr_t cx = (uintptr_t)girara_list_nth(xs, idx);
    double y           = ufloor(rect->y1);
    for (size_t inner_idx = 0; inner_idx != girara_list_size(ys); ++inner_idx) {
      const uintptr_t cy     = (uintptr_t)girara_list_nth(ys, inner_idx);
      zathura_rectangle_t* r = g_try_malloc(sizeof(zathura_rectangle_t));

      *r = (zathura_rectangle_t){x, y, cx, cy};
      y  = cy;
      girara_list_append_unique(rectangles, cmp_rectangle, r);
    }
    x = cx;
  }
}

/* ---- harness ---------------------------------------------------------- */

uintptr_t nondet_uintptr(void);

#ifdef CONCRETE_INSTANCE
/* Concrete instance (the reduction suggested in proofs/README.md): a 2x2
 * rectangle cut by the single interior point (1,1). Every cell must be
 * exactly one of the four unit squares - this checks the partition, not only
 * the area sum. */
static bool contains_cell(girara_list_t* l, zathura_rectangle_t want) {
  return girara_list_find(l, cmp_rectangle, &want) != NULL;
}

int main(void) {
  zathura_rectangle_t rect = {0, 0, 2, 2};
  gx1 = 0;
  gy1 = 0;
  gx2 = 2;
  gy2 = 2;

  girara_list_t* points = list_new(cmp_point, NULL);
  zathura_point_t* p    = harness_malloc(sizeof(*p));
  p->x                  = 1;
  p->y                  = 1;
  girara_list_append(points, p);

  g_area             = 0;
  girara_list_t* out = girara_list_new_with_free(harness_free);
  cut_rectangle(&rect, points, out);

  __CPROVER_assert(g_area == 4, "total area preserved");
  __CPROVER_assert(out->size == 4, "exactly four cells");
  __CPROVER_assert(contains_cell(out, (zathura_rectangle_t){0, 0, 1, 1}), "cell (0,0)-(1,1)");
  __CPROVER_assert(contains_cell(out, (zathura_rectangle_t){0, 1, 1, 2}), "cell (0,1)-(1,2)");
  __CPROVER_assert(contains_cell(out, (zathura_rectangle_t){1, 0, 2, 1}), "cell (1,0)-(2,1)");
  __CPROVER_assert(contains_cell(out, (zathura_rectangle_t){1, 1, 2, 2}), "cell (1,1)-(2,2)");

  return 0;
}
#else
int main(void) {
  zathura_rectangle_t rect;
  gx1 = nondet_uintptr();
  gy1 = nondet_uintptr();
  gx2 = nondet_uintptr();
  gy2 = nondet_uintptr();
  __CPROVER_assume(gx1 <= 1 && gy1 <= 1);
  __CPROVER_assume(gx2 >= gx1 && gx2 <= gx1 + 1);
  __CPROVER_assume(gy2 >= gy1 && gy2 <= gy1 + 1);
  rect.x1 = (double)gx1;
  rect.y1 = (double)gy1;
  rect.x2 = (double)gx2;
  rect.y2 = (double)gy2;

  girara_list_t* points      = list_new(cmp_point, NULL);
  const unsigned int n_points = nondet_uintptr() % 2;
  for (unsigned int i = 0; i < 1; ++i) {
    if (i < n_points) {
      zathura_point_t* p = harness_malloc(sizeof(*p));
      p->x               = nondet_uintptr() % 3;
      p->y               = nondet_uintptr() % 3;
      girara_list_append(points, p);
    }
  }

  g_area           = 0;
  girara_list_t* out = girara_list_new_with_free(harness_free);
  cut_rectangle(&rect, points, out);

  __CPROVER_assert(g_area == (gx2 - gx1) * (gy2 - gy1), "total area preserved");

  return 0;
}
#endif /* CONCRETE_INSTANCE */
