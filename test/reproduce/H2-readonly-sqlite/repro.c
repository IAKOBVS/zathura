/* SPDX-License-Identifier: Zlib */
/* H2: schema creation fails on a read-only database file, sqlite_db_init()
 * still stores the closed handle, and the next query uses it. */

#include <glib.h>
#include <stdio.h>

#include "database-sqlite.h"

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "/tmp/opencode/zathura-repro/readonly.db";

  zathura_database_t* db = zathura_sqldatabase_new(path);
  printf("zathura_sqldatabase_new() = %p\n", (void*)db);
  if (db == NULL) {
    return 1;
  }

  girara_list_t* bookmarks = girara_list_new();
  const bool loaded       = zathura_db_load_bookmarks(db, "repro.pdf", bookmarks);
  printf("zathura_db_load_bookmarks() = %s, %u entries\n", loaded ? "true" : "false", girara_list_size(bookmarks));

  girara_list_free(bookmarks);
  g_object_unref(db);
  return 0;
}
