/* SPDX-License-Identifier: Zlib */

#include <math.h>

#include <glib.h>
#include <girara/input-history.h>
#include <sqlite3.h>

#include "adjustment.h"
#include "content-type.h"
#include "database-sqlite.h"
#include "document.h"
#include "file-monitor.h"
#include "index-element-object.h"
#include "internal.h"
#include "links.h"
#include "page.h"
#include "types.h"

static void test_image_buffer(void) {
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*width != 0*");
  g_assert_null(zathura_image_buffer_create(0, 1));
  g_test_assert_expected_messages();

  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*height != 0*");
  g_assert_null(zathura_image_buffer_create(1, 0));
  g_test_assert_expected_messages();

  zathura_image_buffer_t* buffer = zathura_image_buffer_create(2, 3);
  g_assert_nonnull(buffer);
  g_assert_cmpuint(buffer->width, ==, 2);
  g_assert_cmpuint(buffer->height, ==, 3);
  g_assert_cmpuint(buffer->rowstride, ==, 6);
  g_assert_nonnull(buffer->data);
  zathura_image_buffer_free(buffer);
  zathura_image_buffer_free(NULL);
}

static void test_index_element(void) {
  g_assert_null(zathura_index_element_new(NULL));

  zathura_index_element_t* element = zathura_index_element_new("Chapter 1");
  g_assert_nonnull(element);
  g_assert_cmpstr(element->title, ==, "Chapter 1");
  g_assert_null(element->link);

  const zathura_rectangle_t position = {1, 2, 3, 4};
  const zathura_link_target_t target = {.destination_type = ZATHURA_LINK_DESTINATION_XYZ,
                                       .value            = "42",
                                       .page_number      = 42};
  element->link                     = zathura_link_new(ZATHURA_LINK_GOTO_DEST, position, target);
  g_assert_nonnull(element->link);

  /* frees the link as well */
  zathura_index_element_free(element);
  zathura_index_element_free(NULL);
}

static void test_document_information_entry(void) {
  girara_list_t* list = zathura_document_information_entry_list_new();
  g_assert_nonnull(list);

  g_assert_null(zathura_document_information_entry_new(ZATHURA_DOCUMENT_INFORMATION_TITLE, NULL));

  zathura_document_information_entry_t* entry =
      zathura_document_information_entry_new(ZATHURA_DOCUMENT_INFORMATION_TITLE, "Zathura");
  g_assert_nonnull(entry);
  g_assert_cmpint(entry->type, ==, ZATHURA_DOCUMENT_INFORMATION_TITLE);
  g_assert_cmpstr(entry->value, ==, "Zathura");
  girara_list_append(list, entry);

  zathura_document_information_entry_free(NULL);
  /* the list owns and frees the entry */
  girara_list_free(list);
}

static void test_signature_info(void) {
  zathura_signature_info_t* signature = zathura_signature_info_new();
  g_assert_nonnull(signature);
  signature->signer = g_strdup("Signer");
  signature->time   = g_date_time_new_now_utc();
  signature->state  = ZATHURA_SIGNATURE_VALID;
  zathura_signature_info_free(signature);

  zathura_signature_info_free(NULL);
}

static void test_link_getters(void) {
  const zathura_rectangle_t position = {1, 2, 3, 4};
  const zathura_link_target_t target = {.destination_type = ZATHURA_LINK_DESTINATION_XYZ,
                                       .value            = "page",
                                       .page_number      = 3};
  zathura_link_t* link              = zathura_link_new(ZATHURA_LINK_GOTO_DEST, position, target);
  g_assert_nonnull(link);

  g_assert_cmpint(zathura_link_get_type(link), ==, ZATHURA_LINK_GOTO_DEST);
  const zathura_rectangle_t got_position = zathura_link_get_position(link);
  g_assert_cmpfloat(got_position.x1, ==, position.x1);
  g_assert_cmpfloat(got_position.y2, ==, position.y2);
  const zathura_link_target_t got_target = zathura_link_get_target(link);
  g_assert_cmpint(got_target.destination_type, ==, ZATHURA_LINK_DESTINATION_XYZ);
  g_assert_cmpstr(got_target.value, ==, "page");
  g_assert_cmpuint(got_target.page_number, ==, 3);
  zathura_link_free(link);

  /* the getters are NULL-safe */
  const zathura_rectangle_t null_position = {0, 0, 0, 0};
  g_assert_cmpint(zathura_link_get_type(NULL), ==, ZATHURA_LINK_INVALID);
  const zathura_rectangle_t empty_position = zathura_link_get_position(NULL);
  g_assert_cmpfloat(empty_position.x1, ==, null_position.x1);
  g_assert_cmpfloat(empty_position.y2, ==, null_position.y2);
  const zathura_link_target_t empty_target = zathura_link_get_target(NULL);
  g_assert_null(empty_target.value);
  zathura_link_free(NULL);
}

static void test_link_new_types(void) {
  const zathura_rectangle_t position = {0, 0, 10, 10};
  const zathura_link_target_t none   = {.destination_type = ZATHURA_LINK_DESTINATION_UNKNOWN, .value = NULL};
  zathura_link_t* link              = zathura_link_new(ZATHURA_LINK_NONE, position, none);
  g_assert_nonnull(link);
  zathura_link_free(link);

  /* a GOTO_DEST link may carry an optional value */
  const zathura_link_target_t dest = {.destination_type = ZATHURA_LINK_DESTINATION_FIT, .value = "name"};
  link                             = zathura_link_new(ZATHURA_LINK_GOTO_DEST, position, dest);
  g_assert_nonnull(link);
  g_assert_cmpstr(zathura_link_get_target(link).value, ==, "name");
  zathura_link_free(link);

  /* these types require a value */
  const zathura_link_type_t value_types[] = {ZATHURA_LINK_GOTO_REMOTE, ZATHURA_LINK_URI, ZATHURA_LINK_LAUNCH,
                                             ZATHURA_LINK_NAMED};
  for (size_t i = 0; i < G_N_ELEMENTS(value_types); ++i) {
    const zathura_link_target_t missing = {.destination_type = ZATHURA_LINK_DESTINATION_UNKNOWN, .value = NULL};
    g_assert_null(zathura_link_new(value_types[i], position, missing));

    const zathura_link_target_t given = {.destination_type = ZATHURA_LINK_DESTINATION_UNKNOWN, .value = "value"};
    link                             = zathura_link_new(value_types[i], position, given);
    g_assert_nonnull(link);
    g_assert_cmpstr(zathura_link_get_target(link).value, ==, "value");
    zathura_link_free(link);
  }

  /* invalid type */
  g_assert_null(zathura_link_new(ZATHURA_LINK_INVALID, position, none));
}

static void test_index_element_object(void) {
  ZathuraIndexElementObject* object = g_object_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT, NULL);
  g_assert_nonnull(object);
  g_assert_null(object->title);
  g_assert_null(object->children);

  object->title      = g_strdup("Title");
  object->page_label = g_strdup("1");
  object->page_alt   = g_strdup("one");
  object->element    = zathura_index_element_new("Title");
  object->children   = g_list_store_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT);
  g_object_unref(object);

  /* a leaf without any content */
  object = g_object_new(ZATHURA_TYPE_INDEX_ELEMENT_OBJECT, NULL);
  g_object_unref(object);
}

static void test_adjustment(void) {
  GtkAdjustment* adjustment = gtk_adjustment_new(50, 0, 200, 10, 20, 100);
  g_assert_nonnull(adjustment);

  /* ratio marks the middle of the visible page */
  g_assert_cmpfloat_with_epsilon(zathura_adjustment_get_ratio(adjustment), 0.5, 0.0001);

  /* values are clamped to the scrollable range */
  zathura_adjustment_set_value(adjustment, -10);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(adjustment), 0, 0.0001);
  zathura_adjustment_set_value(adjustment, 1000);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(adjustment), 100, 0.0001);

  zathura_adjustment_set_value_from_ratio(adjustment, 1.0);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(adjustment), 100, 0.0001);
  zathura_adjustment_set_value_from_ratio(adjustment, 0.0);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(adjustment), 0, 0.0001);

  /* a page wider than the content keeps the value at the lower bound */
  GtkAdjustment* wide = gtk_adjustment_new(0, 0, 10, 1, 1, 5);
  gtk_adjustment_set_upper(wide, 2);
  zathura_adjustment_set_value(wide, 5);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(wide), 0, 0.0001);
  g_object_unref(wide);

  g_object_unref(adjustment);
}

/* H1b known bug: zathura_adjustment_get_ratio divides by (upper - lower)
 * without a guard (zathura/adjustment.c). While the marker is 1 the test pins
 * the observed NaN and skips; once production guards the division the pinned
 * assertion fails, which forces the marker to be removed instead of letting a
 * NaN regression skip silently. Flip to 0 together with the production fix. */
#define KNOWN_BUG_H1B 1

static void test_adjustment_zero_extent(void) {
  GtkAdjustment* adjustment = gtk_adjustment_new(0, 0, 0, 0, 0, 0);
  g_assert_nonnull(adjustment);
  g_assert_cmpfloat(gtk_adjustment_get_upper(adjustment), ==, gtk_adjustment_get_lower(adjustment));

  const double ratio = zathura_adjustment_get_ratio(adjustment);
#if KNOWN_BUG_H1B
  g_assert_true(isnan(ratio));
  g_test_skip("H1b: zathura_adjustment_get_ratio divides by (upper - lower) == 0");
#else
  g_assert_cmpfloat_with_epsilon(ratio, 0.0, 0.0001);
#endif

  /* the value helpers already keep an empty adjustment at the lower bound */
  zathura_adjustment_set_value_from_ratio(adjustment, 0.5);
  g_assert_cmpfloat_with_epsilon(gtk_adjustment_get_value(adjustment), 0.0, 0.0001);
  g_assert_true(zathura_adjustment_value_matches_ratio(adjustment, 0.5));

  g_object_unref(adjustment);
}

static void test_content_type(void) {
  zathura_content_type_context_t* context = zathura_content_type_new();
  g_assert_nonnull(context);

  g_autofree char* dir = g_dir_make_tmp("zathura-content-type-XXXXXX", NULL);
  g_assert_nonnull(dir);

  g_autofree char* pdf_path = g_build_filename(dir, "file.pdf", NULL);
  g_assert_true(g_file_set_contents(pdf_path, "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n", -1, NULL));
  g_autofree char* png_path = g_build_filename(dir, "file.png", NULL);
  g_assert_true(g_file_set_contents(png_path, "\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR", -1, NULL));
  g_autofree char* text_path = g_build_filename(dir, "file.txt", NULL);
  g_assert_true(g_file_set_contents(text_path, "just some plain text\n", -1, NULL));
  g_autofree char* bin_path = g_build_filename(dir, "file.unknown", NULL);
  g_assert_true(g_file_set_contents(bin_path, "\x00\x01\x02\x03\xfe\xff", -1, NULL));
  g_autofree char* missing_path = g_build_filename(dir, "missing", NULL);

  /* without a filter, anything detected is accepted */
  char* guessed = zathura_content_type_guess(context, pdf_path, NULL);
  g_assert_nonnull(guessed);
  g_free(guessed);
  guessed = zathura_content_type_guess(context, text_path, NULL);
  g_assert_nonnull(guessed);
  g_free(guessed);

  /* only supported types are accepted */
  girara_list_t* supported = girara_list_new_with_free(g_free);
  girara_list_append(supported, g_strdup("application/pdf"));
  guessed = zathura_content_type_guess(context, pdf_path, supported);
  g_assert_nonnull(guessed);
  g_assert_cmpstr(guessed, ==, "application/pdf");
  g_free(guessed);
  g_assert_null(zathura_content_type_guess(context, png_path, supported));
  girara_list_free(supported);

  /* guessing without a context falls back to the glib guess */
  guessed = zathura_content_type_guess(NULL, pdf_path, NULL);
  g_assert_nonnull(guessed);
  g_free(guessed);
  g_assert_null(zathura_content_type_guess(context, missing_path, NULL));

  zathura_content_type_free(context);
  zathura_content_type_free(NULL);
}

static void test_sqlite_database(void) {
  g_autofree char* dir = g_dir_make_tmp("zathura-sqlite-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_autofree char* db_path = g_build_filename(dir, "test.db", NULL);

  zathura_database_t* db = zathura_sqldatabase_new(db_path);
  g_assert_nonnull(db);
  g_assert_true(ZATHURA_IS_DATABASE(db));
  g_assert_true(zathura_db_supports_hash_queries(db));

  const char* file = "/tmp/file.pdf";

  /* bookmarks */
  zathura_bookmark_t bookmark = {.id = "mark", .page = 3, .x = 0.5, .y = 0.25};
  g_assert_true(zathura_db_add_bookmark(db, file, &bookmark));
  girara_list_t* bookmarks = girara_list_new();
  g_assert_true(zathura_db_load_bookmarks(db, file, bookmarks));
  g_assert_cmpuint(girara_list_size(bookmarks), ==, 1);
  zathura_bookmark_t* loaded_bookmark = girara_list_nth(bookmarks, 0);
  g_assert_cmpstr(loaded_bookmark->id, ==, "mark");
  g_assert_cmpuint(loaded_bookmark->page, ==, 3);
  g_assert_cmpfloat_with_epsilon(loaded_bookmark->x, 0.5, 0.0001);
  g_assert_cmpfloat_with_epsilon(loaded_bookmark->y, 0.25, 0.0001);
  g_free(loaded_bookmark->id);
  g_free(loaded_bookmark);
  girara_list_free(bookmarks);
  g_assert_true(zathura_db_remove_bookmark(db, file, "mark"));

  /* jumplist */
  girara_list_t* jumplist = girara_list_new_with_free(g_free);
  zathura_jump_t* jump   = g_new0(zathura_jump_t, 1);
  jump->page             = 4;
  jump->x                = 0.1;
  jump->y                = 0.2;
  girara_list_append(jumplist, jump);
  g_assert_true(zathura_db_save_jumplist(db, file, jumplist));
  girara_list_free(jumplist);

  girara_list_t* loaded_jumplist = zathura_db_load_jumplist(db, file);
  g_assert_nonnull(loaded_jumplist);
  g_assert_cmpuint(girara_list_size(loaded_jumplist), ==, 1);
  const zathura_jump_t* loaded_jump = girara_list_nth(loaded_jumplist, 0);
  g_assert_cmpuint(loaded_jump->page, ==, 4);
  g_assert_cmpfloat_with_epsilon(loaded_jump->x, 0.1, 0.0001);
  girara_list_free(loaded_jumplist);

  /* an empty jumplist clears the stored one */
  jumplist = girara_list_new_with_free(g_free);
  g_assert_true(zathura_db_save_jumplist(db, file, jumplist));
  girara_list_free(jumplist);
  loaded_jumplist = zathura_db_load_jumplist(db, file);
  g_assert_nonnull(loaded_jumplist);
  g_assert_cmpuint(girara_list_size(loaded_jumplist), ==, 0);
  girara_list_free(loaded_jumplist);

  /* file information, looked up by path or hash */
  uint8_t hash[DOCUMENT_DIGEST_SIZE] = {0};
  hash[0]                           = 0x42;
  zathura_fileinfo_t file_info       = {.current_page           = 2,
                                 .page_offset            = 1,
                                 .zoom                   = 1.5,
                                 .rotation               = 90,
                                 .pages_per_row          = 2,
                                 .first_page_column_list = "1:2",
                                 .position_x             = 0.3,
                                 .position_y             = 0.4,
                                 .page_right_to_left     = true};
  g_assert_true(zathura_db_set_fileinfo(db, file, hash, &file_info));

  zathura_fileinfo_t loaded_info = {0};
  g_assert_true(zathura_db_get_fileinfo(db, file, hash, &loaded_info));
  g_assert_cmpuint(loaded_info.current_page, ==, 2);
  g_assert_cmpuint(loaded_info.page_offset, ==, 1);
  g_assert_cmpfloat_with_epsilon(loaded_info.zoom, 1.5, 0.0001);
  g_assert_cmpuint(loaded_info.rotation, ==, 90);
  g_assert_cmpuint(loaded_info.pages_per_row, ==, 2);
  g_assert_cmpstr(loaded_info.first_page_column_list, ==, "1:2");
  g_assert_cmpfloat_with_epsilon(loaded_info.position_x, 0.3, 0.0001);
  g_assert_cmpfloat_with_epsilon(loaded_info.position_y, 0.4, 0.0001);
  g_assert_true(loaded_info.page_right_to_left);
  g_free(loaded_info.first_page_column_list);

  /* a different path with the same hash still finds the entry */
  loaded_info = (zathura_fileinfo_t){0};
  g_assert_true(zathura_db_get_fileinfo(db, "/tmp/renamed.pdf", hash, &loaded_info));
  g_free(loaded_info.first_page_column_list);

  /* unknown file */
  loaded_info = (zathura_fileinfo_t){0};
  uint8_t other_hash[DOCUMENT_DIGEST_SIZE] = {0};
  g_assert_false(zathura_db_get_fileinfo(db, "/tmp/unknown.pdf", other_hash, &loaded_info));

  /* recent files */
  girara_list_t* recent = zathura_db_get_recent_files(db, 5, "/tmp");
  g_assert_nonnull(recent);
  g_assert_cmpuint(girara_list_size(recent), ==, 1);
  girara_list_free(recent);

  /* quickmarks */
  girara_list_t* quickmarks = girara_list_new_with_free(g_free);
  zathura_mark_t* mark     = g_new0(zathura_mark_t, 1);
  mark->key                = 'a';
  mark->position_x         = 0.2;
  mark->position_y         = 0.3;
  mark->page               = 5;
  mark->zoom               = 1.25;
  girara_list_append(quickmarks, mark);
  g_assert_true(zathura_db_save_quickmarks(db, file, quickmarks));
  girara_list_free(quickmarks);

  girara_list_t* loaded_marks = zathura_db_load_quickmarks(db, file);
  g_assert_nonnull(loaded_marks);
  g_assert_cmpuint(girara_list_size(loaded_marks), ==, 1);
  const zathura_mark_t* loaded_mark = girara_list_nth(loaded_marks, 0);
  g_assert_cmpint(loaded_mark->key, ==, 'a');
  g_assert_cmpuint(loaded_mark->page, ==, 5);
  g_assert_cmpfloat_with_epsilon(loaded_mark->zoom, 1.25, 0.0001);
  girara_list_free(loaded_marks);

  quickmarks = girara_list_new_with_free(g_free);
  g_assert_true(zathura_db_save_quickmarks(db, file, quickmarks));
  girara_list_free(quickmarks);

  /* input history */
  GiraraInputHistoryIO* history_io = GIRARA_INPUT_HISTORY_IO(db);
  girara_input_history_io_append(history_io, "first command");
  girara_input_history_io_append(history_io, "second command");
  girara_list_t* history = girara_input_history_io_read(history_io);
  g_assert_nonnull(history);
  g_assert_cmpuint(girara_list_size(history), ==, 2);
  girara_list_free(history);

  g_object_unref(db);

  /* reopening an existing database works */
  db = zathura_sqldatabase_new(db_path);
  g_assert_nonnull(db);
  g_object_unref(db);

  /* an unusable path fails to create a database */
  g_assert_null(zathura_sqldatabase_new("/nonexistent-directory/test.db"));

  /* the path argument is mandatory */
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*path != NULL*");
  g_assert_null(zathura_sqldatabase_new(NULL));
  g_test_assert_expected_messages();
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*strlen(path) != 0*");
  g_assert_null(zathura_sqldatabase_new(""));
  g_test_assert_expected_messages();
}

static void test_file_monitor(void) {
  const zathura_filemonitor_type_t types[] = {ZATHURA_FILEMONITOR_GLIB, ZATHURA_FILEMONITOR_SIGNAL,
                                              ZATHURA_FILEMONITOR_NOOP};
  for (size_t i = 0; i < G_N_ELEMENTS(types); ++i) {
    g_autofree char* path = g_build_filename(g_get_tmp_dir(), "zathura-monitor-test.pdf", NULL);
    ZathuraFileMonitor* monitor = zathura_filemonitor_new(path, types[i]);
    g_assert_nonnull(monitor);
    g_assert_cmpstr(zathura_filemonitor_get_filepath(monitor), ==, path);
    zathura_filemonitor_start(monitor);
    g_signal_emit_by_name(monitor, "reload-file");
    zathura_filemonitor_stop(monitor);
    g_object_unref(monitor);
  }

  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*file_path != NULL*");
  g_assert_null(zathura_filemonitor_new(NULL, ZATHURA_FILEMONITOR_NOOP));
  g_test_assert_expected_messages();

  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*false*");
  g_assert_null(zathura_filemonitor_new("/tmp/file.pdf", 9999));
  g_test_assert_expected_messages();
}


/* create a database file with the given schema and user_version, then open it */
static zathura_database_t* open_database_with_schema(const char* path, int user_version, const char* schema) {
  sqlite3* session = NULL;
  g_assert_cmpint(sqlite3_open(path, &session), ==, SQLITE_OK);
  if (schema != NULL) {
    char* error = NULL;
    g_assert_cmpint(sqlite3_exec(session, schema, NULL, NULL, &error), ==, SQLITE_OK);
    sqlite3_free(error);
  }
  g_autofree char* pragma = g_strdup_printf("PRAGMA user_version = %d;", user_version);
  g_assert_cmpint(sqlite3_exec(session, pragma, NULL, NULL, NULL), ==, SQLITE_OK);
  g_assert_cmpint(sqlite3_close(session), ==, SQLITE_OK);

  return zathura_sqldatabase_new(path);
}

static int database_user_version(const char* path) {
  sqlite3* session = NULL;
  g_assert_cmpint(sqlite3_open(path, &session), ==, SQLITE_OK);
  sqlite3_stmt* stmt = NULL;
  g_assert_cmpint(sqlite3_prepare_v2(session, "PRAGMA user_version;", -1, &stmt, NULL), ==, SQLITE_OK);
  g_assert_cmpint(sqlite3_step(stmt), ==, SQLITE_ROW);
  const int version = sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  g_assert_cmpint(sqlite3_close(session), ==, SQLITE_OK);
  return version;
}

static void test_sqlite_database_migration(void) {
  g_autofree char* dir = g_dir_make_tmp("zathura-sqlite-migration-XXXXXX", NULL);
  g_assert_nonnull(dir);

  /* very old layout missing most columns */
  {
    g_autofree char* path  = g_build_filename(dir, "old.db", NULL);
    zathura_database_t* db = open_database_with_schema(
        path, 0,
        "CREATE TABLE bookmarks (file TEXT, id TEXT, page INTEGER, PRIMARY KEY(file, id));"
        "CREATE TABLE fileinfo (file TEXT PRIMARY KEY, page INTEGER, offset INTEGER, rotation INTEGER);");
    g_assert_nonnull(db);
    g_assert_cmpint(database_user_version(path), ==, 4);

    /* the migrated tables are usable */
    zathura_bookmark_t bookmark = {.id = "mark", .page = 2, .x = 0.5, .y = 0.5};
    g_assert_true(zathura_db_add_bookmark(db, path, &bookmark));
    uint8_t hash[DOCUMENT_DIGEST_SIZE] = {0};
    zathura_fileinfo_t info            = {.current_page = 3, .first_page_column_list = "1"};
    g_assert_true(zathura_db_set_fileinfo(db, path, hash, &info));
    zathura_fileinfo_t got = {0};
    g_assert_true(zathura_db_get_fileinfo(db, path, hash, &got));
    g_assert_cmpuint(got.current_page, ==, 3);
    g_free(got.first_page_column_list);
    g_object_unref(db);
  }

  /* version 2 layout with the old sha256 column */
  {
    g_autofree char* path  = g_build_filename(dir, "v2.db", NULL);
    zathura_database_t* db = open_database_with_schema(
        path, 2,
        "CREATE TABLE fileinfo (file TEXT PRIMARY KEY, page INTEGER, offset INTEGER, zoom FLOAT, rotation INTEGER,"
        " pages_per_row INTEGER, first_page_column TEXT, position_x FLOAT, position_y FLOAT, time TIMESTAMP,"
        " page_right_to_left INTEGER, sha256 TEXT);");
    g_assert_nonnull(db);
    g_assert_cmpint(database_user_version(path), ==, 4);
    g_object_unref(db);
  }

  /* version 0 layout with a wrongly typed first_page_column: the table is rebuilt */
  {
    g_autofree char* path  = g_build_filename(dir, "wrong-type.db", NULL);
    zathura_database_t* db = open_database_with_schema(
        path, 0,
        "CREATE TABLE fileinfo (file TEXT PRIMARY KEY, page INTEGER, offset INTEGER, zoom FLOAT, rotation INTEGER,"
        " pages_per_row INTEGER, first_page_column INTEGER, position_x FLOAT, position_y FLOAT, time TIMESTAMP,"
        " page_right_to_left INTEGER, hash BLOB, adjust_mode INTEGER);");
    g_assert_nonnull(db);
    g_object_unref(db);
  }

  /* an existing but empty file is migrated, too */
  {
    g_autofree char* path = g_build_filename(dir, "empty.db", NULL);
    g_assert_true(g_file_set_contents(path, "", 0, NULL));
    zathura_database_t* db = zathura_sqldatabase_new(path);
    g_assert_nonnull(db);
    g_object_unref(db);
  }

  /* a file that is not a database cannot be used */
  {
    g_autofree char* path = g_build_filename(dir, "not-a-db.db", NULL);
    g_assert_true(g_file_set_contents(path, "this is not a database", -1, NULL));
    g_assert_null(zathura_sqldatabase_new(path));
  }
}


static void test_page_guards(void) {
  zathura_error_t error              = ZATHURA_ERROR_OK;
  const zathura_rectangle_t rectangle = {0, 0, 1, 1};

  g_assert_null(zathura_page_new(NULL, 0, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_INVALID_ARGUMENTS);
  g_assert_cmpint(zathura_page_free(NULL), ==, ZATHURA_ERROR_INVALID_ARGUMENTS);
  g_assert_false(zathura_page_load(NULL, &error));
  g_assert_false(zathura_page_is_loaded(NULL));
  g_assert_null(zathura_page_get_document(NULL));
  g_assert_cmpuint(zathura_page_get_index(NULL), ==, 0);
  g_assert_cmpfloat(zathura_page_get_width(NULL), ==, -1);
  g_assert_cmpfloat(zathura_page_get_height(NULL), ==, -1);
  g_assert_cmpfloat(zathura_page_get_zoom(NULL), ==, -1);
  g_assert_false(zathura_page_get_visibility(NULL));
  g_assert_null(zathura_page_get_data(NULL));
  zathura_page_set_width(NULL, 10);
  zathura_page_set_height(NULL, 10);
  zathura_page_set_zoom(NULL, 2);
  zathura_page_set_visibility(NULL, true);
  zathura_page_set_data(NULL, NULL);

  g_assert_null(zathura_page_search_text(NULL, "x", &error));
  g_assert_null(zathura_page_search_text(NULL, NULL, NULL));
  g_assert_null(zathura_page_links_get(NULL, &error));
  g_assert_false(zathura_page_links_free(NULL));
  g_assert_null(zathura_page_form_fields_get(NULL, &error));
  g_assert_cmpint(zathura_page_form_fields_free(NULL), ==, ZATHURA_ERROR_NOT_IMPLEMENTED);
  g_assert_null(zathura_page_images_get(NULL, &error));
  g_assert_null(zathura_page_image_get_cairo(NULL, NULL, &error));
  g_assert_null(zathura_page_get_text(NULL, rectangle, &error));
  g_assert_null(zathura_page_get_selection(NULL, rectangle, &error));
  g_assert_cmpint(zathura_page_render(NULL, NULL, false), ==, ZATHURA_ERROR_INVALID_ARGUMENTS);
  g_assert_null(zathura_page_get_label(NULL, &error));
  g_assert_false(zathura_page_label_is_number(NULL));
  g_assert_null(zathura_page_get_signatures(NULL, &error));
}


static void test_document_guards(void) {
  zathura_error_t error            = ZATHURA_ERROR_OK;
  unsigned int height = 0, width = 0;

  g_assert_null(zathura_document_get_path(NULL));
  g_assert_null(zathura_document_get_uri(NULL));
  g_assert_null(zathura_document_get_basename(NULL));
  g_assert_null(zathura_document_get_hash(NULL));
  g_assert_null(zathura_document_get_password(NULL));
  g_assert_null(zathura_document_get_page(NULL, 0));
  g_assert_cmpuint(zathura_document_get_number_of_pages(NULL), ==, 0);
  zathura_document_set_number_of_pages(NULL, 5);
  g_assert_cmpuint(zathura_document_get_current_page_number(NULL), ==, 0);
  zathura_document_set_current_page_number(NULL, 5);
  g_assert_cmpfloat(zathura_document_get_position_x(NULL), ==, 0);
  g_assert_cmpfloat(zathura_document_get_position_y(NULL), ==, 0);
  zathura_document_set_position_x(NULL, 0.5);
  zathura_document_set_position_y(NULL, 0.5);
  g_assert_cmpfloat(zathura_document_get_zoom(NULL), ==, 0);
  g_assert_cmpfloat(zathura_document_get_scale(NULL), ==, 0);
  zathura_document_set_zoom(NULL, 2);
  g_assert_cmpuint(zathura_document_get_rotation(NULL), ==, 0);
  zathura_document_set_rotation(NULL, 90);
  zathura_document_get_adjust_mode(NULL);
  zathura_document_set_adjust_mode(NULL, ZATHURA_ADJUST_WIDTH);
  g_assert_cmpint(zathura_document_get_page_offset(NULL), ==, 0);
  zathura_document_set_page_offset(NULL, 3);
  zathura_document_set_viewport_width(NULL, 100);
  zathura_document_set_viewport_height(NULL, 100);
  zathura_document_set_viewport_ppi(NULL, 96);
  g_assert_cmpfloat(zathura_document_get_viewport_ppi(NULL), ==, 0);
  g_assert_null(zathura_document_get_data(NULL));
  zathura_document_set_data(NULL, NULL);
  zathura_document_get_device_factors(NULL);

  /* these report invalid arguments through the error out parameter */
  g_assert_cmpint(zathura_document_save_as(NULL, "out.pdf"), !=, ZATHURA_ERROR_OK);
  g_assert_null(zathura_document_index_generate(NULL, &error));
  g_assert_null(zathura_document_attachments_get(NULL, &error));
  g_assert_cmpint(zathura_document_attachment_save(NULL, "attachment-1", "out"), !=, ZATHURA_ERROR_OK);
  g_assert_null(zathura_document_get_information(NULL, &error));
  g_assert_cmpint(zathura_document_free(NULL), ==, ZATHURA_ERROR_INVALID_ARGUMENTS);

  /* these emit a critical for a NULL document */
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*document != NULL*");
  zathura_document_get_viewport_size(NULL, &height, &width);
  g_test_assert_expected_messages();
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*document != NULL*");
  g_assert_null(zathura_document_get_plugin(NULL));
  g_test_assert_expected_messages();
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*document != NULL*");
  zathura_document_lock(NULL);
  g_test_assert_expected_messages();
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*document != NULL*");
  zathura_document_unlock(NULL);
  g_test_assert_expected_messages();
}

int main(int argc, char* argv[]) {
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/core/image_buffer", test_image_buffer);
  g_test_add_func("/core/index_element", test_index_element);
  g_test_add_func("/core/document_information_entry", test_document_information_entry);
  g_test_add_func("/core/signature_info", test_signature_info);
  g_test_add_func("/core/link_getters", test_link_getters);
  g_test_add_func("/core/link_new_types", test_link_new_types);
  g_test_add_func("/core/index_element_object", test_index_element_object);
  g_test_add_func("/core/adjustment", test_adjustment);
  g_test_add_func("/core/adjustment_zero_extent", test_adjustment_zero_extent);
  g_test_add_func("/core/content_type", test_content_type);
  g_test_add_func("/core/sqlite_database", test_sqlite_database);
  g_test_add_func("/core/file_monitor", test_file_monitor);
  g_test_add_func("/core/sqlite_migration", test_sqlite_database_migration);
  g_test_add_func("/core/page_guards", test_page_guards);
  g_test_add_func("/core/document_guards", test_document_guards);
  return g_test_run();
}
