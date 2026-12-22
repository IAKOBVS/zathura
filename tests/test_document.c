/* SPDX-License-Identifier: Zlib */

#include <glib.h>
#include <girara/datastructures.h>

#include "database-sqlite.h"
#include "dbus-interface.h"
#include "document.h"
#include "jumplist.h"
#include "zathura.h"

static void test_open(void) {
  g_assert_null(zathura_document_open(NULL, NULL, NULL, NULL, NULL));
  g_assert_null(zathura_document_open(NULL, "fl", NULL, NULL, NULL));
  g_assert_null(zathura_document_open(NULL, "fl", "ur", NULL, NULL));
  g_assert_null(zathura_document_open(NULL, "fl", NULL, "pw", NULL));
}

static void save_jumplist(ZathuraDatabase* db, const char* file, unsigned int pages) {
  girara_list_t* jumplist = girara_list_new_with_free(g_free);
  for (unsigned int i = 0; i < pages; ++i) {
    zathura_jump_t* jump = g_new0(zathura_jump_t, 1);
    jump->page           = i;
    girara_list_append(jumplist, jump);
  }
  g_assert_true(zathura_db_save_jumplist(db, file, jumplist));
  girara_list_free(jumplist);
}

static void test_jumplist_reload(void) {
  g_autofree char* dir = g_dir_make_tmp("zathura-jumplist-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_autofree char* db_path = g_build_filename(dir, "test.db", NULL);

  ZathuraDatabase* db = zathura_sqldatabase_new(db_path);
  g_assert_nonnull(db);

  zathura_t zathura = {0};
  zathura.database  = db;
  zathura_jumplist_init(&zathura, 10);

  const char* file = "/tmp/file.pdf";
  save_jumplist(db, file, 2);
  g_assert_true(zathura_jumplist_load(&zathura, file));
  g_assert_nonnull(zathura.jumplist.cur);
  g_assert_cmpuint(zathura.jumplist.size, ==, 2);

  /* reloading replaces the list: the old current iterator must not dangle
   * into the freed list (and must not leak when a new one is installed) */
  g_assert_true(zathura_jumplist_load(&zathura, file));
  g_assert_cmpuint(zathura.jumplist.size, ==, 2);

  /* an empty reload leaves no current jump at all */
  save_jumplist(db, file, 0);
  g_assert_true(zathura_jumplist_load(&zathura, file));
  g_assert_cmpuint(zathura.jumplist.size, ==, 0);
  if (zathura.jumplist.cur != NULL) {
    g_assert_false(zathura_jumplist_has_next(&zathura));
  }
  g_assert_null(zathura.jumplist.cur);

  zathura_jumplist_free(&zathura);
  g_object_unref(db);
}

static void test_dbus_edit_without_dbus(void) {
  zathura_t zathura = {0};
  /* no D-Bus object: must be a no-op instead of dereferencing NULL */
  zathura_dbus_edit(&zathura, 0, 0, 0);
}

int main(int argc, char* argv[]) {
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/document/open", test_open);
  g_test_add_func("/document/jumplist_reload", test_jumplist_reload);
  g_test_add_func("/document/dbus_edit_without_dbus", test_dbus_edit_without_dbus);
  return g_test_run();
}
