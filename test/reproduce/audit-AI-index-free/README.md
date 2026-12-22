# audit-AI-index-free - index-tree test helpers leak elements and free object-owned fields

## Finding

Introduced by `f0f30c0c` ("Add incremental index search and page tracking
files [AI]", 2026-08-25), still present in the working tree.

- Code: `tests/test_utils.c:496-512`
  - `index_store_append()` appends the newly created
    `ZathuraIndexElementObject` but never drops the creation reference.
  - `free_index_tree()` calls `g_free(obj->title)` while the object still owns
    `title`, then `g_object_unref(obj)`.
- Owner: `zathura/index-element-object.c:13-23` (`finalize` does
  `g_clear_pointer(&self->title, g_free)` and `dispose` unrefs
  `self->children`).

```c
static void index_store_append(GListStore* store, const char* title, GListStore* children) {
  g_list_store_append(store, make_index_element(title, children));
  /* creation reference leaked */
}

static void free_index_tree(GListModel* model) {
  ...
      if (obj->children != NULL) {
        free_index_tree(G_LIST_MODEL(obj->children)); /* drops the model's ref */
      }
      g_free(obj->title);      /* object owns ->title */
      g_object_unref(obj);     /* ... and frees it again in finalize() */
  ...
  g_object_unref(model);
}
```

## Expected vs actual

Expected: tearing down the test index tree finalizes every element exactly
once and leaves no allocation behind.

Actual (confirmed with valgrind against the real `ZathuraIndexElementObject`):

- After `free_index_tree()` returns, all four elements are still alive: the
  leaked creation reference keeps them from being finalized (256 bytes
  definitely lost, 4 blocks).
- `->title` of every element was already freed by `free_index_tree()` while
  the element is still alive: the object holds a dangling pointer.
- Releasing the leaked reference finalizes the element and
  `g_clear_pointer(&self->title, g_free)` frees `title` a second time:
  `Invalid free()`.
- Children stores are freed by the recursive call while the parent still
  points at them, so finalize's `g_clear_object(&self->children)` is a
  use-after-free too (`zathura_index_element_object_dispose`,
  index-element-object.c:9).

The normal test run (`./build/tests/test_utils`) passes and hides the
double free only because the leaked reference prevents finalization; the leak
is still real, and fixing the leak without fixing the manual `g_free` turns it
into a crash.

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
mkdir -p $O
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"
cc $CFLAGS $Z/test/reproduce/audit-AI-index-free/repro.c -o $O/a2 $LIBS
ulimit -c 0
valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=definite $O/a2
```

## Observed output (condensed)

```
element still alive after free_index_tree (leaked reference)
releasing the leaked reference now -> finalize() frees title again
==...== Invalid free() / delete / delete[] / realloc()
==...==    at free
==...==    by zathura_index_element_object_finalize (index-element-object.c:15)
==...==    by g_object_unref
==...==  Address 0x... is 0 bytes inside a block of size 55 free'd
==...==    at free
==...==    by free_index_tree (repro.c:52)
==...== Invalid read of size ... (dispose -> g_clear_object(&self->children), index-element-object.c:9)
==...== 64 bytes in 1 blocks are definitely lost ...
==...==    by make_index_element (repro.c:31)          (x4)
```

The same leak is visible in the shipped test binary:

```sh
valgrind --leak-check=full ./build/tests/test_utils -p /index/search/order_and_relevance
# 256 bytes in 4 blocks are definitely lost (the four ZathuraIndexElementObject)
```

## Fix direction

In the test helpers only:

- `index_store_append`: `g_object_unref` the element after appending (or pass
  ownership with `g_list_store_append` + `g_object_unref`), so the store holds
  the only reference.
- `free_index_tree`: drop the manual `g_free(obj->title)`; let the object's
  finalize own its fields. For children, take the store out of the parent
  first (e.g. `g_clear_object(&obj->children)` before recursing) or recurse on
  a borrowed tree and let the parent's dispose unref it.
