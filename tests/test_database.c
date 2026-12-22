/* SPDX-License-Identifier: Zlib */

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "database-sqlite.h"

static void test_sqlite_database_read_only(void) {
  if (geteuid() == 0) {
    g_test_skip("root can write to a read-only database file");
    return;
  }

  g_autofree char* dir = g_dir_make_tmp("zathura-sqlite-readonly-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_autofree char* path = g_build_filename(dir, "readonly.db", NULL);
  g_assert_true(g_file_set_contents(path, "", 0, NULL));
  g_assert_cmpint(chmod(path, 0444), ==, 0);

  /* schema creation fails: no database object must wrap the closed handle */
  g_assert_null(zathura_sqldatabase_new(path));

  g_assert_cmpint(chmod(path, 0644), ==, 0);
}

static void test_sqlite_database_open_failure(void) {
  g_autofree char* dir = g_dir_make_tmp("zathura-sqlite-openfail-XXXXXX", NULL);
  g_assert_nonnull(dir);

  /* a directory cannot be opened as a database, but sqlite still allocates a
   * handle that has to be closed (checked under valgrind) */
  g_assert_null(zathura_sqldatabase_new(dir));

  g_assert_cmpint(g_rmdir(dir), ==, 0);
}

int main(int argc, char* argv[]) {
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/database/sqlite/read_only", test_sqlite_database_read_only);
  g_test_add_func("/database/sqlite/open_failure", test_sqlite_database_open_failure);
  return g_test_run();
}
