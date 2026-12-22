# audit-AI-search-page-index - `search_page_index` truncates the page count to `int`

## Finding

Introduced by `a430904c` ("Add limited search with accumulating n/N navigation
[AI]", 2026-08-23), still present in the working tree.

- Code: `zathura/utils.c:832-844` (`search_page_index`)
- Header contract: `zathura/utils.h:207-218` ("Index of the page to search",
  `num_pages` is an `unsigned int`)
- Callers: `zathura/commands.c:441` (`search_scan_pages`),
  `zathura/commands.c:560` (`search_continue`),
  `zathura/utils.c:859,884,902,912` (`search_select_target`, which uses the
  result to index the `pages` array)

```c
unsigned int search_page_index(unsigned int num_pages, unsigned int start, int step, unsigned int i) {
  if (num_pages == 0) {
    return 0;
  }
  const int n    = (int)num_pages;
  const int page = (int)(start % num_pages) + step * (int)(i % num_pages);
  return (unsigned int)(((page % n) + n) % n);
}
```

## Expected vs actual

For every `num_pages` the result must be a valid page index in
`[0, num_pages)` and equal `(start + step*i) mod num_pages`:

| num_pages | start | step | i | expected | actual | |
|---|---|---|---|---|---|---|
| 10 | 3 | 1 | 2 | 5 | 5 | ok |
| 4294967295 | 0 | 1 | 1 | 1 | 0 | wrong |
| 4294967295 | 0 | -1 | 1 | 4294967294 | 0 | wrong |
| 2147483649 | 0 | 1 | 1 | 1 | 2147483650 | out of range |
| 3000000000 | 0 | 1 | 1 | 1 | 3000000001 | out of range |
| 3000000000 | 2999999999 | -1 | 1 | 2999999998 | 4294967294 | out of range |

For `num_pages > INT_MAX`, `(int)num_pages` is implementation-defined (negative
on the usual two's-complement targets), `step * (int)(i % num_pages)` can
overflow `int` (UB), and the modulo with a negative divisor produces negative
intermediates, so the returned value can even be `>= num_pages`.
`search_select_target` validates `current_page < num_pages` but then trusts
`search_page_index` for the page it indexes `pages[page]` with.

Reachability is low today: a real document would need more than `INT_MAX`
pages, and `search_document` allocates `num_pages * sizeof(state)` first, so
the out-of-range index is mostly absorbed by `zathura_document_get_page()`
returning `NULL`. It is still an unchecked narrowing at a public plugin-API
boundary (`zathura_document_set_number_of_pages` takes an `unsigned int`).

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
mkdir -p $O
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"
cc $CFLAGS $Z/test/reproduce/audit-AI-search-page-index/repro.c -o $O/a1 $LIBS
$O/a1
```

## Observed output

```
num_pages=10         start=3          step= 1 i=2  -> got=5          want=5
num_pages=4294967295 start=0          step= 1 i=1  -> got=0          want=1           MISMATCH
num_pages=4294967295 start=0          step=-1 i=1  -> got=0          want=4294967294  MISMATCH
num_pages=2147483649 start=0          step= 1 i=1  -> got=2147483650 want=1           MISMATCH  OUT-OF-RANGE
num_pages=3000000000 start=0          step= 1 i=1  -> got=3000000001 want=1           MISMATCH  OUT-OF-RANGE
num_pages=3000000000 start=2999999999 step=-1 i=1  -> got=4294967294 want=2999999998  MISMATCH  OUT-OF-RANGE
5/6 cases wrong
```

(The reference in `repro.c` evaluates the same documented modular arithmetic
with `gint64` intermediates.)

## Fix direction

Compute with an unsigned 64-bit intermediate instead of narrowing to `int`:

```c
const guint64 n = num_pages;
const guint64 p = (start % num_pages) + (step > 0 ? (guint64)i : n - (guint64)i) % n;
return (unsigned int)(p % n);
```

or normalize `step*i` with a signed 64-bit value before the double modulo.
Either way the return value must be `< num_pages`.
