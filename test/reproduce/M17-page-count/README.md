# M17-page-count - the page count is mutable after the page array is allocated

## Finding

`zathura_document_set_number_of_pages()` (public plugin API) stores any value.
`zathura_document_open()` allocates `document->pages` once from the count the
plugin reported; a later increase makes `zathura_document_get_page()` pass its
`index < number_of_pages` check and index past that array. A later decrease
leaks the pages beyond the new count (the free loop stops at the count).

## Reproduction

`stub.c` is a `text/plain` plugin that reports one page. `repro.c` opens a
document with it, calls `zathura_document_set_number_of_pages(document, 8)`
and then `zathura_document_get_page(document, 5)`.

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro/m17
mkdir -p $O
printf 'hello stub\n' > $O/test.txt

cc -O0 -g -fPIC -shared -std=gnu11 -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
  -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
  $Z/test/reproduce/M17-page-count/stub.c -o $O/libstub.so \
  $(pkg-config --libs glib-2.0 gobject-2.0)

cc -O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
  -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
  $Z/test/reproduce/M17-page-count/repro.c -o $O/repro -Wl,--export-dynamic \
  -Wl,--start-group $B/libzathura.a -lm \
  $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 \
    libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz \
  -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group

ulimit -c 0
xvfb-run -a valgrind --quiet --leak-check=no $O/repro $O $O/test.txt
```

## Observed output (before the fix)

```
==...== Invalid read of size 8
==...==    at ...: zathura_document_get_page (document.c:274)
==...==    by ...: main (repro.c:38)
==...==  Address ... is 24 bytes after a block of size 16 in arena "client"

page count: opened with 1, after set_number_of_pages(8): 8
zathura_document_get_page(document, 5) = non-NULL (out of bounds)
```

(The NVIDIA EGL driver also reports unrelated Valgrind errors under Xvfb;
filter for the `zathura_document_get_page` frame.)

## After the fix

```
(process:...): zathura-CRITICAL **: zathura_document_get_page: assertion 'index < document->number_of_pages' failed
page count: opened with 1, after set_number_of_pages(8): 1
zathura_document_get_page(document, 5) = NULL
```

No invalid read; the repro exits 0.
