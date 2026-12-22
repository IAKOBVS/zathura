/* Reproduction for M17: zathura_document_set_number_of_pages() has no
 * once-only rule, so a later increase makes zathura_document_get_page() index
 * past the page array allocated by zathura_document_open().
 *
 * The stub plugin in this directory reports one page. After the document is
 * open, the page count is raised to 8 and page 5 is requested: the bounds
 * check uses the new count, but the array still holds a single pointer, so
 * the read is out of bounds (valgrind reports it; the page pointer is
 * garbage).
 *
 * Build and run: see README.md (needs xvfb-run because zathura_create()
 * builds GTK widgets).
 */
#include <gtk/gtk.h>

#include "document.h"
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

  zathura_document_set_number_of_pages(document, 8);
  zathura_page_t* page = zathura_document_get_page(document, 5);

  g_print("page count: opened with 1, after set_number_of_pages(8): %u\n",
          zathura_document_get_number_of_pages(document));
  g_print("zathura_document_get_page(document, 5) = %s\n", page == NULL ? "NULL" : "non-NULL (out of bounds)");

  const bool bug = page != NULL;
  if (bug == false) {
    zathura_document_free(document);
  }
  zathura_free(zathura);
  return bug ? 1 : 0;
}
