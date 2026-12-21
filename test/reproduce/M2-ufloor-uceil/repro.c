/* SPDX-License-Identifier: Zlib */
/* M2: negative rectangle coordinates reach ufloor()/uceil(), which return
 * uintptr_t (implicit double -> unsigned conversion is undefined). */

#include <glib.h>
#include <girara/datastructures.h>
#include <stdio.h>

#include "utils.h"

int main(void) {
  girara_list_t* rectangles = girara_list_new_with_free(g_free);

  zathura_rectangle_t* rect = g_malloc(sizeof(*rect));
  *rect                    = (zathura_rectangle_t){-10.5, -20.25, 30.0, 40.75};
  girara_list_append(rectangles, rect);

  girara_list_t* flattened = flatten_rectangles(rectangles);
  printf("flattened rectangles: %zu\n", girara_list_size(flattened));

  girara_list_free(flattened);
  girara_list_free(rectangles);
  return 0;
}
