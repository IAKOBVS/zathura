# L5 - `increment_first_page_column`: unsigned modulo and leaked settings array

## Finding

From `projects/IMPROVEMENT-PLAN.md` ("settings leak and negative modulo"),
reproduced against the current working tree.

- Code: `zathura/utils.c:604-648` (`increment_first_page_column`)
  - `column += incr;` at `zathura/utils.c:626`
  - `column %= pages_per_row;` at `zathura/utils.c:627`
  - `return write_first_page_column_list(settings, size);` at `zathura/utils.c:647`
  - allocation: `parse_first_page_column_list` at `zathura/utils.c:563-580`

## Expected vs actual

`increment_first_page_column("", 3, -2)` (3 columns, move back 2 from column 1):

- expected `1:1:2` (effective column 2: 1 -> 3 -> 2, wrapped into [1,3])
- actual `1:1:3` (effective column 3)

Same for `"1"`: expected `1:1:2`, actual `1:1:3`.

Additionally the `settings` array is leaked on every call that parses a
non-empty list (and the `g_realloc_n` result too).

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"

cc $CFLAGS $Z/test/reproduce/L5-first-page-column/repro.c -o $O/l5 $LIBS
G_SLICE=always-malloc valgrind --leak-check=full --show-leak-kinds=definite \
  --errors-for-leak-kinds=definite $O/l5
```

## Observed output

```
list=      pages=3 incr=-2 -> 1:1:3
list=1     pages=3 incr=-2 -> 1:1:3
list=2     pages=3 incr=-2 -> 2:2:3
list=3     pages=3 incr=-2 -> 3:3:1
list=1:2:3 pages=3 incr=-2 -> 1:2:1
list=1:1   pages=3 incr=-2 -> 1:1:3
list=1     pages=3 incr=+1 -> 1:1:2
list=1     pages=3 incr=+3 -> 1:1:1
list=1     pages=5 incr=-2 -> 1:1:1:1:5
list=      pages=1 incr=-2 -> 
```

Valgrind (exit code 0 without `--error-exitcode`, 2 error contexts):

```
12 bytes in 1 blocks are definitely lost in loss record 6 of 238
   at malloc (vg_replace_malloc.c:446)
   by g_malloc (gmem.c:100)
   by parse_first_page_column_list (utils.c:571)
   by increment_first_page_column (utils.c:615)
   by main (repro.c:29)

104 bytes in 8 blocks are definitely lost in loss record 223 of 238
   at realloc (vg_replace_malloc.c:1801)
   by g_realloc (gmem.c:171)
   by increment_first_page_column (utils.c:637)
   by main (repro.c:29)

LEAK SUMMARY:
   definitely lost: 116 bytes in 9 blocks
```

## Root cause

1. Value bug: `column` is `int` but `pages_per_row` is `unsigned int`, so the
   compound assignment `column %= pages_per_row` converts `column` to
   `unsigned int` first. For `column = 1 + (-2) = -1` this performs
   `4294967295u % 3u == 0`, then the `column <= 0` branch adds 3, yielding 3
   instead of the mathematically expected 2. The comment
   `/* range [-pages_per_row+1, pages_per_row-1] */` is only true for signed
   arithmetic.
2. Leak: `settings` (from `parse_first_page_column_list`) is never freed; the
   function returns `write_first_page_column_list(settings, size)` without a
   `g_free(settings)`, and the `g_realloc_n` result has the same fate.

## Reproducibility

Always (deterministic, no document or UI needed).

## Suggested fix direction (no code)

- Normalise with signed arithmetic, e.g.
  `column = (column - 1) % (int)pages_per_row; if (column < 0) column += pages_per_row; column += 1;`
  or compute in `int64_t`.
- Release `settings` on every return path (`g_autofree`/`g_autoptr` or an
  explicit `g_free` after building the string).
