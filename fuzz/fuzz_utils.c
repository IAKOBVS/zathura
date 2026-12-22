/* SPDX-License-Identifier: Zlib */
/*
 * libFuzzer harness for the pure helpers in zathura/utils.c.
 *
 * Targets: zathura_text_match, parse_search_limit/search_limit_stops,
 * search_page_index, search_select_target, find/increment_first_page_column
 * and flatten_rectangles. The input is a byte stream; the first byte selects
 * the target, the remaining bytes parameterise it. Semantic properties are
 * asserted (range, period, index bounds) so the fuzzer reports real bugs.
 *
 * Build/run: see fuzz/README.md (not part of the meson build).
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "utils.h"

static uint8_t byte_at(const uint8_t* data, size_t size, size_t pos) {
  return pos < size ? data[pos] : 0;
}

/* Build a double from four bytes: one of a few interesting shapes. */
static double double_at(const uint8_t* data, size_t size, size_t* pos) {
  const int8_t whole = (int8_t)byte_at(data, size, (*pos)++);
  const uint8_t frac = byte_at(data, size, (*pos)++);
  const uint8_t kind = byte_at(data, size, (*pos)++);
  double value       = (double)whole + (double)frac / 255.0;
  switch (kind % 8) {
  case 0:
    return NAN;
  case 1:
    return INFINITY;
  case 2:
    return -INFINITY;
  case 3:
    return 1e300; /* far beyond uintptr_t */
  case 4:
    return -1e300;
  default:
    return value;
  }
}

static void fuzz_text_match(const uint8_t* data, size_t size) {
  const uint8_t* rest    = data + 1;
  const size_t rest_size = size - 1;
  const uint8_t* sep     = memchr(rest, 0, rest_size);
  const size_t split     = sep != NULL ? (size_t)(sep - rest) : rest_size;
  char* text             = g_strndup((const char*)rest, split);
  char* query            = sep != NULL ? g_strndup((const char*)sep + 1, rest_size - split - 1) : g_strdup("");
  (void)zathura_text_match(text, query);
  (void)zathura_text_match(text, NULL);
  (void)zathura_text_match(NULL, query);
  g_free(text);
  g_free(query);
}

static void fuzz_search_page_index(const uint8_t* data, size_t size) {
  const unsigned int num_pages = 1 + byte_at(data, size, 1) % 8;
  const unsigned int start     = byte_at(data, size, 2) % num_pages;
  const int step               = (byte_at(data, size, 3) & 1) ? 1 : -1;
  const unsigned int i         = byte_at(data, size, 4);

  const unsigned int page = search_page_index(num_pages, start, step, i);
  if (page >= num_pages) {
    abort(); /* out of range */
  }
  /* one full turn returns to the same page */
  if (search_page_index(num_pages, start, step, i + num_pages) != page) {
    abort();
  }
  /* i == 0 is always the start page */
  if (search_page_index(num_pages, start, step, 0) != start) {
    abort();
  }
  /* zero-page documents are pinned to 0 */
  if (search_page_index(0, start, step, i) != 0) {
    abort();
  }
}

static void fuzz_search_limit(const uint8_t* data, size_t size) {
  const zathura_search_limit_t limit = (zathura_search_limit_t)(byte_at(data, size, 1) % 3);
  const bool is_current             = byte_at(data, size, 2) & 1;
  const bool has_results            = byte_at(data, size, 3) & 1;
  (void)search_limit_stops(limit, is_current, has_results);

  zathura_search_limit_t parsed = ZATHURA_SEARCH_LIMIT_ALL;
  (void)parse_search_limit("all", &parsed);
  (void)parse_search_limit("first", &parsed);
  (void)parse_search_limit("page", &parsed);
  (void)parse_search_limit(NULL, &parsed);
  (void)parse_search_limit("bogus", NULL);
}

static void fuzz_search_select_target(const uint8_t* data, size_t size) {
  const unsigned int num_pages = 1 + byte_at(data, size, 1) % 8;
  const unsigned int current   = byte_at(data, size, 2) % num_pages;
  const int diff               = (byte_at(data, size, 3) & 1) ? 1 : -1;
  const bool new_search        = byte_at(data, size, 4) & 1;

  zathura_page_search_state_t pages[8];
  size_t pos = 5;
  for (unsigned int p = 0; p < num_pages; ++p) {
    const int len       = (int)(byte_at(data, size, pos++) % 6);
    const int cur       = len == 0 ? -1 : (int)(byte_at(data, size, pos++) % (unsigned int)(len + 1)) - 1;
    const bool visited  = byte_at(data, size, pos++) & 1;
    pages[p]            = (zathura_page_search_state_t){len, cur, visited};
  }

  unsigned int out_page = UINT32_MAX;
  int out_idx           = -1;
  if (search_select_target(pages, num_pages, current, diff, new_search, &out_page, &out_idx)) {
    if (out_page >= num_pages) {
      abort(); /* selected page out of range */
    }
    if (out_idx < 0 || out_idx >= pages[out_page].num_results) {
      abort(); /* selected match out of range */
    }
  }
  /* invalid arguments must be rejected, not crash */
  if (search_select_target(NULL, num_pages, current, diff, new_search, &out_page, &out_idx)) {
    abort();
  }
  if (search_select_target(pages, 0, current, diff, new_search, &out_page, &out_idx)) {
    abort();
  }
}

static void fuzz_first_page_column(const uint8_t* data, size_t size) {
  size_t pos                    = 1;
  const unsigned int pages_per_row = 1 + byte_at(data, size, pos++) % 16;

  char list[40];
  size_t len = 0;
  while (len + 1 < sizeof(list) && pos < size) {
    const uint8_t b = data[pos++];
    if (b == ':' || (b >= '0' && b <= '9')) {
      list[len++] = (char)b;
    } else {
      list[len++] = (b % 11 == 10) ? ':' : (char)('0' + b % 10);
    }
  }
  list[len] = '\0';

  const unsigned int column = find_first_page_column(list, pages_per_row);
  if (column < 1 || column > pages_per_row) {
    abort(); /* column outside [1, pages_per_row] */
  }
  char* incremented = increment_first_page_column(list, pages_per_row, (int)(byte_at(data, size, pos) % 7) - 3);
  g_free(incremented);
  incremented = increment_first_page_column(NULL, pages_per_row, 1);
  g_free(incremented);
}

static void fuzz_flatten_rectangles(const uint8_t* data, size_t size) {
  const unsigned int num_rects = 1 + byte_at(data, size, 1) % 8;
  girara_list_t* rectangles    = girara_list_new_with_free(g_free);
  size_t pos                   = 2;
  for (unsigned int i = 0; i < num_rects; ++i) {
    zathura_rectangle_t* rect = g_new0(zathura_rectangle_t, 1);
    *rect                    = (zathura_rectangle_t){
        double_at(data, size, &pos), double_at(data, size, &pos), double_at(data, size, &pos),
        double_at(data, size, &pos)};
    girara_list_append(rectangles, rect);
  }

  girara_list_t* flat = flatten_rectangles(rectangles);
  if (flat == NULL) {
    abort();
  }
  g_clear_pointer(&flat, girara_list_free);
  g_clear_pointer(&rectangles, girara_list_free);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size == 0) {
    return 0;
  }

  switch (data[0] % 6) {
  case 0:
    fuzz_text_match(data, size);
    break;
  case 1:
    fuzz_search_page_index(data, size);
    break;
  case 2:
    fuzz_search_limit(data, size);
    break;
  case 3:
    fuzz_search_select_target(data, size);
    break;
  case 4:
    fuzz_first_page_column(data, size);
    break;
  case 5:
    fuzz_flatten_rectangles(data, size);
    break;
  }
  return 0;
}

#ifdef FUZZ_STANDALONE
/* Minimal driver for coverage runs: execute every input file once. */
int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    gchar* contents = NULL;
    gsize length    = 0;
    if (!g_file_get_contents(argv[i], &contents, &length, NULL)) {
      continue;
    }
    LLVMFuzzerTestOneInput((const uint8_t*)contents, length);
    g_free(contents);
  }
  return 0;
}
#endif
