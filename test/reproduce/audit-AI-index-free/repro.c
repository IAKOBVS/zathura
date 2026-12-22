/* Reproduces the broken ownership in tests/test_utils.c's index-tree helpers.
 *
 * tests/test_utils.c (introduced by f0f30c0c "Add incremental index search and
 * page tracking files [AI]") has:
 *
 *   static void index_store_append(GListStore* store, const char* title, GListStore* children) {
 *     g_list_store_append(store, make_index_element(title, children));
 *     // the creation reference is never dropped
 *   }
 *
 *   static void free_index_tree(GListModel* model) {
 *     ...
 *     g_free(obj->title);        // ZathuraIndexElementObject owns ->title
 *     g_object_unref(obj);       // ... and frees it again in finalize()
 *     ...
 *   }
 *
 * Because index_store_append leaks the creation reference, the objects are
 * never finalized today (valgrind: 256 bytes definitely lost) and free_index_tree
 * frees their ->title behind their back. Releasing the leaked reference (or
 * fixing the leak) turns that into a double free / use-after-free.
 *
 * Build: see README.md. Run under valgrind to see the invalid free.
 */
#include <gio/gio.h>

#include "index-element-object.h"

/* --- copied verbatim from tests/test_utils.c ---------------------------- */
static ZathuraIndexElementObject* make_index_element(const char* title, GListStore* children) {
  ZathuraIndexElementObject* item = g_object_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT, NULL);
  item->title                     = g_markup_escape_text(title, -1);
  if (children != NULL) {
    item->children = g_object_ref(children);
    g_object_unref(children);
  }
  return item;
}

static void index_store_append(GListStore* store, const char* title, GListStore* children) {
  g_list_store_append(store, make_index_element(title, children));
}

static void free_index_tree(GListModel* model) {
  const guint n = g_list_model_get_n_items(model);
  for (guint i = 0; i < n; ++i) {
    ZathuraIndexElementObject* obj = g_list_model_get_item(model, i);
    if (obj != NULL) {
      if (obj->children != NULL) {
        free_index_tree(G_LIST_MODEL(obj->children));
      }
      g_free(obj->title);
      g_object_unref(obj);
    }
  }
  g_object_unref(model);
}
/* ----------------------------------------------------------------------- */

int main(void) {
  GListStore* sub = g_list_store_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT);
  index_store_append(sub, "Nested THEORY here", NULL);
  GListStore* root = g_list_store_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT);
  index_store_append(root, "Theory intro", sub);
  index_store_append(root, "Other", NULL);
  index_store_append(root, "Appendix", NULL);

  /* watch the first element: the weak pointer is nulled when it is finalized */
  ZathuraIndexElementObject* watched = g_list_model_get_item(G_LIST_MODEL(root), 0);
  g_object_add_weak_pointer(G_OBJECT(watched), (gpointer*)&watched);
  g_object_unref(watched);

  free_index_tree(G_LIST_MODEL(root));

  if (watched == NULL) {
    g_print("element finalized after free_index_tree\n");
    return 0;
  }

  g_print("element still alive after free_index_tree (leaked reference)\n");
  g_print("releasing the leaked reference now -> finalize() frees title again\n");
  g_object_unref(watched);
  watched = NULL;
  g_print("survived (unexpected)\n");
  return 1;
}
