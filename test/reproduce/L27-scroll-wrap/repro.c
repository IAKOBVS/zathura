/* SPDX-License-Identifier: Zlib */
/* L27: the scroll-wrap PREVIOUS arithmetic from sc_navigate() is evaluated in
 * unsigned int (t is unsigned), so it does not "go negative" - it silently
 * computes the wrong page once t > new_page + number_of_pages. */

#include <stdio.h>

/* Types copied verbatim from sc_navigate (zathura/shortcuts.c:667-693). */
static int previous_wrapped(int number_of_pages, int new_page, unsigned int t) {
  return (new_page + number_of_pages - t) % number_of_pages;
}

static int previous_expected(int number_of_pages, int new_page, unsigned int t) {
  int delta = (int)(t % (unsigned int)number_of_pages);
  return ((new_page - delta) % number_of_pages + number_of_pages) % number_of_pages;
}

int main(void) {
  struct {
    int pages;
    int page;
    unsigned int t;
  } cases[] = {
      {10, 5, 3},  {10, 5, 10}, {10, 0, 12}, {10, 9, 12}, {10, 0, 15},
      {10, 3, 25}, {10, 9, 10}, {3, 0, 5},   {3, 1, 7},
  };

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    const int got      = previous_wrapped(cases[i].pages, cases[i].page, cases[i].t);
    const int expected = previous_expected(cases[i].pages, cases[i].page, cases[i].t);
    printf("pages=%2d page=%d t=%2u -> sc_navigate: %d (page_set(%u))  expected: %d%s\n", cases[i].pages,
           cases[i].page, cases[i].t, got, (unsigned int)got, expected, got == expected ? "" : "  MISMATCH");
  }

  return 0;
}
