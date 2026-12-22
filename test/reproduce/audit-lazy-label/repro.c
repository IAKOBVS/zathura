/* Reproduction for the lazy-parsing leak in zathura_page_load().
 *
 * Loading a page whose plugin parses it (page_init succeeds) but fails in
 * page_get_label leaves the page's "loaded" flag at 0. zathura_page_free()
 * only calls the plugin's page_clear() when the flag is set, so the data
 * allocated by page_init is never freed.
 *
 * The helper stub plugin in this directory reports one page, succeeds in
 * page_init (allocating data) and fails in page_get_label. The counters show
 * page_init ran but page_clear did not.
 *
 * Build and run: see README.md (needs xvfb-run because zathura_create() builds
 * GTK widgets).
 */
#include <gio/gio.h>
#include <glib.h>
#include <gmodule.h>
#include <gtk/gtk.h>

#include "document.h"
#include "internal.h"
#include "page.h"
#include "plugin.h"
#include "zathura.h"

int main(int argc, char** argv) {
  g_assert_cmpint(argc, >, 2);
  gtk_init();
  /* argv[1]: directory containing libstub.so, argv[2]: text file to open */
  g_setenv("ZATHURA_PLUGINS_PATH", argv[1], TRUE);

  zathura_t* zathura = zathura_create();
  g_assert_nonnull(zathura);
  g_assert_true(zathura_plugin_manager_load(zathura->plugins.manager));

  zathura_error_t error        = ZATHURA_ERROR_OK;
  zathura_document_t* document = zathura_document_open(zathura, argv[2], NULL, NULL, &error);
  g_assert_nonnull(document);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_cmpuint(zathura_document_get_number_of_pages(document), ==, 1);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  zathura_error_t page_error = ZATHURA_ERROR_OK;
  const bool loaded         = zathura_page_load(page, &page_error);
  g_print("zathura_page_load -> %s (error %d), loaded=%s\n", loaded ? "true" : "false", page_error,
          zathura_page_is_loaded(page) ? "yes" : "no");

  /* frees the page; page_clear() is skipped because loaded == 0 */
  zathura_document_free(document);

  /* the plugin is still loaded by the plugin manager at this point */
  g_autofree char* so = g_build_filename(argv[1], "libstub.so", NULL);
  GModule* module     = g_module_open(so, G_MODULE_BIND_LAZY);
  g_assert_nonnull(module);
  int* init_calls  = NULL;
  int* clear_calls = NULL;
  g_assert_true(g_module_symbol(module, "stub_page_init_calls", (gpointer*)&init_calls));
  g_assert_true(g_module_symbol(module, "stub_page_clear_calls", (gpointer*)&clear_calls));
  const int final_init  = *init_calls;
  const int final_clear = *clear_calls;
  g_print("stub counters: page_init=%d page_clear=%d\n", final_init, final_clear);
  g_print("%s\n", final_clear == 0 ? "LEAK: page data allocated by page_init was never cleared" : "cleared");
  g_module_close(module);

  zathura_free(zathura);
  return final_init == 1 && final_clear == 0 ? 0 : 1;
}
