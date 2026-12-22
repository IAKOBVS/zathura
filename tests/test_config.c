/* SPDX-License-Identifier: Zlib */

#include <glib.h>
#include <glib/gstdio.h>
#include <unistd.h>

#include <girara-gtk/session.h>
#include <girara-gtk/settings.h>
#include <girara-gtk/shortcuts.h>
#include <girara-gtk/config.h>
#include <girara/macros.h>

#include "tests.h"

static bool test_shortcut_func(girara_session_t* GIRARA_UNUSED(session), girara_argument_t* GIRARA_UNUSED(argument),
                               girara_event_t* GIRARA_UNUSED(event), unsigned int GIRARA_UNUSED(t)) {
  return true;
}

static void test_config_parse_modifier_keys(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  /* Register a test shortcut function mapping */
  g_assert_true(girara_shortcut_mapping_add(session, "testfunc", test_shortcut_func));

  char* filename = NULL;
  int fd         = g_file_open_tmp(NULL, &filename, NULL);
  g_assert_cmpint(fd, !=, -1);
  g_assert_nonnull(filename);

  /* Test various modifier key combinations that previously failed */
  if (g_file_set_contents(filename,
                          "map <C-d> testfunc\n"  /* Control modifier */
                          "map <A-f> testfunc\n"  /* Alt modifier */
                          "map <S-j> testfunc\n"  /* Shift modifier */
                          "map <M-k> testfunc\n", /* Meta (Alt) modifier */
                          -1, NULL) == FALSE) {
    g_assert_not_reached();
  }
  g_assert_true(girara_config_parse(session, filename));

  close(fd);
  g_remove(filename);
  g_free(filename);
  girara_session_destroy(session);
}

static void test_config_parse(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  int default_val = 1;
  g_assert_true(girara_setting_add(session, "test1", "default-string", STRING, false, NULL, NULL, NULL));
  g_assert_true(girara_setting_add(session, "test2", &default_val, INT, false, NULL, NULL, NULL));

  char* filename = NULL;
  int fd         = g_file_open_tmp(NULL, &filename, NULL);
  g_assert_cmpint(fd, !=, -1);
  g_assert_nonnull(filename);
  if (g_file_set_contents(filename,
                          "set test1 config-string\n"
                          "set test2 2\n",
                          -1, NULL) == FALSE) {
    g_assert_not_reached();
  }
  g_assert_true(girara_config_parse(session, filename));

  char* ptr = NULL;
  g_assert_true(girara_setting_get(session, "test1", &ptr));
  g_assert_cmpstr(ptr, ==, "config-string");
  g_free(ptr);

  int real_val = 0;
  g_assert_true(girara_setting_get(session, "test2", &real_val));
  g_assert_cmpint(real_val, ==, 2);

  close(fd);
  g_remove(filename);
  g_free(filename);
  girara_session_destroy(session);
}

static void test_config_includes_and_errors(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);
  g_assert_true(girara_setting_add(session, "test1", "default-string", STRING, false, NULL, NULL, NULL));

  g_autofree char* dir = g_dir_make_tmp("zathura-config-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_autofree char* included = g_build_filename(dir, "included", NULL);
  g_autofree char* main_cfg = g_build_filename(dir, "zathurarc", NULL);
  g_autofree char* bad_cfg  = g_build_filename(dir, "bad", NULL);

  g_assert_true(g_file_set_contents(included, "set test1 from-include\n", -1, NULL));
  g_assert_true(g_file_set_contents(main_cfg,
                                    "# a comment\n"
                                    "\n"
                                    "   \n"
                                    "set test1 first\n"
                                    "include included\n"
                                    "include /nonexistent-config\n"
                                    "include\n"
                                    "unknown-handle value\n",
                                    -1, NULL));
  g_assert_true(girara_config_parse(session, main_cfg));
  char* ptr = NULL;
  g_assert_true(girara_setting_get(session, "test1", &ptr));
  g_assert_cmpstr(ptr, ==, "from-include");
  g_free(ptr);

  /* a self-include is refused */
  g_assert_true(g_file_set_contents(main_cfg, "include zathurarc\n", -1, NULL));
  g_assert_true(girara_config_parse(session, main_cfg));

  /* unparsable lines abort parsing */
  g_assert_true(g_file_set_contents(bad_cfg, "set \"unclosed\n", -1, NULL));
  g_assert_false(girara_config_parse(session, bad_cfg));

  /* missing files and directories fail */
  g_assert_false(girara_config_parse(session, "/nonexistent-file"));
  g_assert_false(girara_config_parse(session, dir));

  girara_session_destroy(session);
}

int main(int argc, char* argv[]) {
  setup_logger();

  gtk_init();
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/config/parse", test_config_parse);
  g_test_add_func("/config/parse_modifier_keys", test_config_parse_modifier_keys);
  g_test_add_func("/config/includes_and_errors", test_config_includes_and_errors);
  return g_test_run();
}
