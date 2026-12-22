/* SPDX-License-Identifier: Zlib */

#include <girara-gtk/completion.h>
#include <girara-gtk/internal.h>
#include <girara-gtk/session.h>
#include <girara-gtk/settings.h>

#include "tests.h"

static void test_settings_basic(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  g_assert_true(girara_setting_add(session, "test", NULL, STRING, false, NULL, NULL, NULL));
  char* ptr = NULL;
  g_assert_true(girara_setting_get(session, "test", &ptr));
  g_assert_null(ptr);

  g_assert_true(girara_setting_set(session, "test", "value"));
  g_assert_true(girara_setting_get(session, "test", &ptr));
  g_assert_cmpstr(ptr, ==, "value");
  g_free(ptr);

  ptr = NULL;
  g_assert_false(girara_setting_get(session, "does-not-exist", &ptr));
  g_assert_null(ptr);

  g_assert_true(girara_setting_add(session, "test2", "value", STRING, false, NULL, NULL, NULL));
  g_assert_true(girara_setting_get(session, "test2", &ptr));
  g_assert_cmpstr(ptr, ==, "value");
  g_free(ptr);

  ptr = NULL;
  g_assert_false(girara_setting_add(session, "test3", NULL, INT, false, NULL, NULL, NULL));
  g_assert_false(girara_setting_get(session, "test3", &ptr));
  g_assert_null(ptr);

  float val = 0.0, rval = 0.0;
  g_assert_true(girara_setting_add(session, "test4", &val, FLOAT, false, NULL, NULL, NULL));
  g_assert_true(girara_setting_get(session, "test4", &rval));
  g_assert_cmpfloat(val, ==, rval);

  girara_session_destroy(session);
}

static int callback_called = 0;

static void setting_callback(girara_session_t* session, const char* name, girara_setting_type_t type, const void* value,
                             void* data) {
  g_assert_cmpuint(callback_called, ==, 0);
  g_assert_nonnull(session);
  g_assert_cmpstr(name, ==, "test");
  g_assert_cmpuint(type, ==, STRING);
  g_assert_cmpstr(value, ==, "value");
  g_assert_cmpstr(data, ==, "data");
  callback_called++;
}

static void test_settings_callback(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  g_assert_true(girara_setting_add(session, "test", "oldvalue", STRING, false, NULL, setting_callback, "data"));
  g_assert_true(girara_setting_set(session, "test", "value"));
  g_assert_cmpuint(callback_called, ==, 1);

  girara_session_destroy(session);
}

static void test_settings_types(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  /* every supported type round-trips */
  bool bool_value         = true;
  float float_value       = 1.5f;
  int int_value           = -3;
  unsigned int uint_value = 7;
  g_assert_true(girara_setting_add(session, "bool", &bool_value, BOOLEAN, false, "bool", NULL, NULL));
  g_assert_true(girara_setting_add(session, "float", &float_value, FLOAT, false, "float", NULL, NULL));
  g_assert_true(girara_setting_add(session, "int", &int_value, INT, false, "int", NULL, NULL));
  g_assert_true(girara_setting_add(session, "uint", &uint_value, UINT, false, "uint", NULL, NULL));
  g_assert_true(girara_setting_add(session, "string", NULL, STRING, false, "string", NULL, NULL));

  bool got_bool         = false;
  float got_float       = 0;
  int got_int           = 0;
  unsigned int got_uint = 0;
  g_assert_true(girara_setting_get(session, "bool", &got_bool));
  g_assert_true(got_bool);
  g_assert_true(girara_setting_get(session, "float", &got_float));
  g_assert_cmpfloat(got_float, ==, 1.5f);
  g_assert_true(girara_setting_get(session, "int", &got_int));
  g_assert_cmpint(got_int, ==, -3);
  g_assert_true(girara_setting_get(session, "uint", &got_uint));
  g_assert_cmpuint(got_uint, ==, 7);

  /* setting new values */
  bool_value  = false;
  float_value = 2.5f;
  int_value   = 4;
  uint_value  = 8;
  g_assert_true(girara_setting_set(session, "bool", &bool_value));
  g_assert_true(girara_setting_set(session, "float", &float_value));
  g_assert_true(girara_setting_set(session, "int", &int_value));
  g_assert_true(girara_setting_set(session, "uint", &uint_value));
  g_assert_true(girara_setting_set(session, "string", "text"));
  g_assert_true(girara_setting_get(session, "bool", &got_bool));
  g_assert_false(got_bool);
  g_assert_true(girara_setting_get(session, "float", &got_float));
  g_assert_cmpfloat(got_float, ==, 2.5f);
  g_assert_true(girara_setting_get(session, "int", &got_int));
  g_assert_cmpint(got_int, ==, 4);
  g_assert_true(girara_setting_get(session, "uint", &got_uint));
  g_assert_cmpuint(got_uint, ==, 8);

  /* setting a NULL string resets it */
  g_assert_true(girara_setting_set(session, "string", NULL));
  char* got_string = NULL;
  g_assert_true(girara_setting_get(session, "string", &got_string));
  g_assert_null(got_string);

  /* adding the same setting again fails */
  g_assert_false(girara_setting_add(session, "bool", &bool_value, BOOLEAN, false, NULL, NULL, NULL));

  /* non-string settings need a value */
  g_assert_false(girara_setting_add(session, "novalue", NULL, INT, false, NULL, NULL, NULL));

  /* the type must be known */
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*type != UNKNOWN*");
  g_assert_false(girara_setting_add(session, "unknown", NULL, UNKNOWN, false, NULL, NULL, NULL));
  g_test_assert_expected_messages();

  /* setting lookup */
  girara_setting_t* setting = girara_setting_find(session, "uint");
  g_assert_nonnull(setting);
  g_assert_null(girara_setting_find(session, "does-not-exist"));
  g_assert_cmpstr(girara_setting_get_name(setting), ==, "uint");
  g_assert_cmpuint(girara_setting_get_type(setting), ==, UINT);

  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*setting*");
  g_assert_null(girara_setting_get_name(NULL));
  g_test_assert_expected_messages();
  g_test_expect_message("zathura", G_LOG_LEVEL_CRITICAL, "*setting*");
  g_assert_cmpuint(girara_setting_get_type(NULL), ==, UNKNOWN);
  g_test_assert_expected_messages();

  /* freeing NULL is allowed */
  girara_setting_free(NULL);

  girara_session_destroy(session);
}

static void test_completion_set(void) {
  setup_logger();

  girara_session_t* session = girara_session_create();
  g_assert_nonnull(session);

  int value = 1;
  g_assert_true(girara_setting_add(session, "visible-setting", &value, INT, false, "desc", NULL, NULL));
  g_assert_true(girara_setting_add(session, "init-only-setting", &value, INT, true, "desc", NULL, NULL));

  g_assert_null(girara_cc_set(session, NULL));

  g_autoptr(girara_completion_t) completion = girara_cc_set(session, "vis");
  g_assert_nonnull(completion);

  /* init-only settings are not completed */
  g_assert_null(girara_cc_set(session, "init-only"));

  /* no match */
  g_assert_null(girara_cc_set(session, "no-such-setting"));

  girara_session_destroy(session);
}

int main(int argc, char* argv[]) {
  setup_logger();

  gtk_init();
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/settings/basic", test_settings_basic);
  g_test_add_func("/settings/callback", test_settings_callback);
  g_test_add_func("/settings/types", test_settings_types);
  g_test_add_func("/settings/completion", test_completion_set);
  return g_test_run();
}
