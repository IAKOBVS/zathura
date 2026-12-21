/* SPDX-License-Identifier: Zlib */
/* L5: increment_first_page_column leaks the parsed settings array (and the
 * documented value mismatch is checked over a table of inputs). */

#include <glib.h>
#include <stdio.h>

#include "utils.h"

int main(void) {
  struct {
    const char* list;
    unsigned int pages_per_row;
    int incr;
  } cases[] = {
      {"", 3, -2},
      {"1", 3, -2},
      {"2", 3, -2},
      {"3", 3, -2},
      {"1:2:3", 3, -2},
      {"1:1", 3, -2},
      {"1", 3, 1},
      {"1", 3, 3},
      {"1", 5, -2},
      {"", 1, -2},
  };

  for (size_t i = 0; i < G_N_ELEMENTS(cases); ++i) {
    char* out = increment_first_page_column(cases[i].list, cases[i].pages_per_row, cases[i].incr);
    printf("list=%-5s pages=%u incr=%+d -> %s\n", cases[i].list, cases[i].pages_per_row, cases[i].incr,
           out == NULL ? "(null)" : out);
    g_free(out);
  }

  return 0;
}
