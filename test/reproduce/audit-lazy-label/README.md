# audit-lazy-label - page parsed by `page_init` leaks when `page_get_label` fails

## Finding

Introduced by `7f5f6634` ("implement lazy parsing", 2026-08-13, valoq) and
still present in the working tree. This is the same defect as plan finding
**M4**; it is listed here because the commit is now inside the audited range.

- Code: `zathura/page.c:53-103` (`zathura_page_load`);
  `zathura/page.c:119-131` (`zathura_page_free`).
- `page_init()` succeeds and allocates `page->data`, then `page_get_label()`
  fails: `zathura_page_load` returns without setting `loaded` and without
  releasing the data.
- `zathura_page_free()` only calls `page_clear(page, page->data)` when the
  atomic `loaded` flag is 1, so the plugin data is never freed.

```c
  zathura_error_t ret = functions->page_init(page);   /* allocates page->data */
  ...
  ret = functions->page_get_label(page, page->data, &page->label);
  if (ret != ZATHURA_ERROR_OK) {
    ...
    zathura_document_unlock(page->document);
    return false;                                    /* loaded stays 0, data leaks */
  }
  g_atomic_int_set(&page->loaded, 1);
```

## Expected vs actual

Expected: after a failed load, either the page data is cleared immediately or
`zathura_page_free` still calls `page_clear` (the plugin has data to release
whenever `page_init` succeeded).

Actual: `page_init` is called once, `page_clear` is never called, and the
allocation made by `page_init` is leaked when the document is closed
(valgrind: 28 bytes definitely lost at `zathura_page_load`, page.c:75).

## Exact commands

The stub plugin and the repro are built in `/tmp/opencode` (nothing is written
into the repo besides these sources). `xvfb-run` is needed because
`zathura_create()` constructs GTK widgets.

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro/lazy-label
mkdir -p $O
printf 'hello stub\n' > $O/test.txt

# stub document plugin (text/plain)
cc -O0 -g -fPIC -shared -std=gnu11 -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
  -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
  $Z/test/reproduce/audit-lazy-label/stub.c -o $O/libstub.so \
  $(pkg-config --libs glib-2.0 gobject-2.0)

# repro (links the static libzathura and exports its symbols for the plugin)
cc -O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
  -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
  $Z/test/reproduce/audit-lazy-label/repro.c -o $O/repro -Wl,--export-dynamic \
  -Wl,--start-group $B/libzathura.a -lm \
  $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 \
    libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz \
  -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group

ulimit -c 0
xvfb-run -a $O/repro $O $O/test.txt
```

Leak evidence (optional, slow):

```sh
ulimit -c 0
xvfb-run -a valgrind --leak-check=full --show-leak-kinds=definite $O/repro $O $O/test.txt
```

## Observed output

```
zathura_page_load -> false (error 1), loaded=no
stub counters: page_init=1 page_clear=0
LEAK: page data allocated by page_init was never cleared
```

Valgrind:

```
==...== 28 bytes in 1 blocks are definitely lost in loss record 2,035 of 7,626
==...==    at malloc
==...==    by g_malloc
==...==    by g_strdup
==...==    by 0x40138E4: zathura_page_load (page.c:75)
```

(28 bytes = `"allocated by stub page_init"` + NUL.)

## Fix direction

In `zathura_page_load`, when `page_get_label` (or any later optional step)
fails after a successful `page_init`, either call `functions->page_clear(page,
page->data)` and reset `page->data`, or set `loaded = 1` before returning so
`zathura_page_free` clears it. The former avoids leaving a half-initialized
page that a later `zathura_page_load` would `page_init` a second time.
