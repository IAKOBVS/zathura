/* SPDX-License-Identifier: Zlib */

#include <fcntl.h>
#include <math.h>
#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "adjustment.h"
#include "content-type.h"
#include "document.h"
#include "internal.h"
#include "page.h"
#include "plugin.h"
#include "types.h"
#include "zathura.h"

#include "tests.h"

static zathura_t* zathura_new_for_test(void) {
  zathura_t* zathura = g_try_malloc0(sizeof(zathura_t));
  g_assert_nonnull(zathura);

  zathura->plugins.manager      = zathura_plugin_manager_new();
  zathura->content_type_context = zathura_content_type_new();
  g_assert_nonnull(zathura->plugins.manager);
  g_assert_nonnull(zathura->content_type_context);
  g_assert_true(zathura_plugin_manager_load(zathura->plugins.manager));

  return zathura;
}

static void zathura_free_for_test(zathura_t* zathura) {
  if (zathura == NULL) {
    return;
  }

  zathura_plugin_manager_free(zathura->plugins.manager);
  zathura_content_type_free(zathura->content_type_context);
  g_free(zathura);
}

static char* make_plain_file(void) {
  g_autofree char* path = NULL;
  g_autoptr(GError) err = NULL;
  const gint fd         = g_file_open_tmp("zathura-stub-XXXXXX.txt", &path, &err);
  g_assert_no_error(err);
  g_assert_cmpint(fd, >=, 0);

  const char contents[] = "plain text fixture for the stub document plugin\n";
  const gssize written  = write(fd, contents, sizeof(contents) - 1);
  g_assert_cmpint(written, ==, (gssize)(sizeof(contents) - 1));
  close(fd);

  return g_steal_pointer(&path);
}

static zathura_document_t* open_stub_document(zathura_t* zathura, const char* path) {
  zathura_error_t error        = ZATHURA_ERROR_OK;
  zathura_document_t* document = zathura_document_open(zathura, path, NULL, NULL, &error);
  g_assert_nonnull(document);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  return document;
}

/* the stub only implements the mandatory functions, so every optional page
 * function must report NOT_IMPLEMENTED */
static void test_optional_page_functions(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);
  g_assert_cmpuint(zathura_document_get_number_of_pages(document), ==, 2);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  zathura_error_t error = ZATHURA_ERROR_OK;
  const char* label     = zathura_page_get_label(page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_cmpstr(label, ==, "stub-1");
  g_assert_true(zathura_page_is_loaded(page));
  g_assert_cmpfloat(zathura_page_get_width(page), ==, 100.0);
  g_assert_cmpfloat(zathura_page_get_height(page), ==, 200.0);

  const zathura_rectangle_t rectangle = {0, 0, 10, 10};

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_search_text(page, "stub", &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_links_get(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_form_fields_get(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_images_get(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error                 = ZATHURA_ERROR_OK;
  zathura_image_t image = {0};
  g_assert_null(zathura_page_image_get_cairo(page, &image, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_get_text(page, rectangle, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_get_selection(page, rectangle, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_get_signatures(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_NOT_IMPLEMENTED);

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* page_init succeeds but page_get_label fails: the page must not be marked as
 * loaded and a later attempt must be able to load it */
static void test_page_label_failure(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 1);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_LABEL", "fail", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_get_label(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_UNKNOWN);
  g_assert_false(zathura_page_is_loaded(page));

  /* page_init succeeded, so the failed label lookup must release the plugin
   * data instead of keeping it on a page that is not loaded */
  g_assert_null(zathura_page_get_data(page));
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_LABEL");

  error = ZATHURA_ERROR_OK;
  g_assert_cmpstr(zathura_page_get_label(page, &error), ==, "stub-2");
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_true(zathura_page_is_loaded(page));

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* optional page data functions can return plugin-owned lists; the lists and
 * their elements are freed through the free functions installed by the stub */
static void test_page_data_functions(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_LINKS", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_TEXT", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_IMAGES", "1", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  girara_list_t* links  = zathura_page_links_get(page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(links);
  g_assert_cmpuint(girara_list_size(links), ==, 1);
  zathura_link_t* link = girara_list_nth(links, 0);
  g_assert_nonnull(link);
  g_assert_cmpint(zathura_link_get_type(link), ==, ZATHURA_LINK_GOTO_DEST);
  g_assert_cmpfloat(zathura_link_get_position(link).x1, ==, 1);
  g_assert_cmpfloat(zathura_link_get_position(link).y2, ==, 4);
  /* frees the link through the free function installed by the stub */
  girara_list_free(links);

  error                               = ZATHURA_ERROR_OK;
  const zathura_rectangle_t rectangle = {0, 0, 10, 20};
  char* text                          = zathura_page_get_text(page, rectangle, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_cmpstr(text, ==, "stub text 10x20");
  g_free(text);

  error                  = ZATHURA_ERROR_OK;
  girara_list_t* results = zathura_page_search_text(page, "stub", &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(results);
  g_assert_cmpuint(girara_list_size(results), ==, 1);
  const zathura_rectangle_t* match = girara_list_nth(results, 0);
  g_assert_nonnull(match);
  g_assert_cmpfloat(match->x1, ==, 10);
  g_assert_cmpfloat(match->y2, ==, 40);
  girara_list_free(results);

  error                 = ZATHURA_ERROR_OK;
  girara_list_t* images = zathura_page_images_get(page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(images);
  g_assert_cmpuint(girara_list_size(images), ==, 1);
  const zathura_image_t* image = girara_list_nth(images, 0);
  g_assert_nonnull(image);
  g_assert_cmpfloat(image->position.x1, ==, 5);
  g_assert_cmpfloat(image->position.y2, ==, 8);
  girara_list_free(images);

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_LINKS");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_TEXT");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_IMAGES");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a failing page_init must return an error and leave the page unloaded so a
 * later attempt can retry */
static void test_page_init_failure(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_INIT", "fail", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_LINKS", "1", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_get_label(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_UNKNOWN);
  g_assert_false(zathura_page_is_loaded(page));

  /* the load failure is propagated before the page function is called */
  error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_page_links_get(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_UNKNOWN);

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_INIT");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_LINKS");

  error = ZATHURA_ERROR_OK;
  g_assert_cmpstr(zathura_page_get_label(page, &error), ==, "stub-1");
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_true(zathura_page_is_loaded(page));

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a failed page_init may already have stored plugin data; it must be released
 * before returning so a retry does not leak it */
static void test_page_init_failure_releases_data(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_INIT", "leak", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  g_assert_false(zathura_page_load(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_UNKNOWN);
  g_assert_false(zathura_page_is_loaded(page));
  g_assert_null(zathura_page_get_data(page));

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_INIT");

  error = ZATHURA_ERROR_OK;
  g_assert_true(zathura_page_load(page, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_true(zathura_page_is_loaded(page));

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* getters that hand the plugin page data through must lazy-load the page */
static void test_page_getters_load_lazy_page(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* forms_page = zathura_document_get_page(document, 0);
  zathura_page_t* image_page = zathura_document_get_page(document, 1);
  g_assert_nonnull(forms_page);
  g_assert_nonnull(image_page);
  g_assert_false(zathura_page_is_loaded(forms_page));
  g_assert_false(zathura_page_is_loaded(image_page));

  g_setenv("ZATHURA_TEST_STUB_PAGE_FORMS", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO", "1", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  girara_list_t* fields = zathura_page_form_fields_get(forms_page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(fields);
  girara_list_free(fields);
  g_assert_true(zathura_page_is_loaded(forms_page));

  zathura_image_t image    = {0};
  error                    = ZATHURA_ERROR_OK;
  cairo_surface_t* surface = zathura_page_image_get_cairo(image_page, &image, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(surface);
  cairo_surface_destroy(surface);
  g_assert_true(zathura_page_is_loaded(image_page));

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_FORMS");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a page that failed to load reports a zero size: the scale computation must
 * not divide by zero and return NaN */
static void test_page_calc_zero_size(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_INIT", "fail", TRUE);
  zathura_document_set_rotation(document, 90);

  unsigned int page_height = 0;
  unsigned int page_width  = 0;
  const double scale       = page_calc_height_width(document, page, &page_height, &page_width, true);
  g_assert_true(isfinite(scale));
  g_assert_cmpuint(page_height, ==, 0);
  g_assert_cmpuint(page_width, ==, 0);

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_INIT");
  zathura_document_set_rotation(document, 0);
  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* optional page data that is not a plain list: a cairo surface for an image,
 * a selection rectangle list, and a signature list */
static void test_page_surface_functions(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_SELECTION", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_SIGNATURES", "1", TRUE);

  zathura_error_t error    = ZATHURA_ERROR_OK;
  zathura_image_t image    = {0};
  cairo_surface_t* surface = zathura_page_image_get_cairo(page, &image, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(surface);
  g_assert_cmpint(cairo_surface_status(surface), ==, CAIRO_STATUS_SUCCESS);
  g_assert_cmpint(cairo_image_surface_get_width(surface), ==, 2);
  g_assert_cmpint(cairo_image_surface_get_height(surface), ==, 2);
  cairo_surface_destroy(surface);

  error                               = ZATHURA_ERROR_OK;
  const zathura_rectangle_t rectangle = {0, 0, 5, 5};
  girara_list_t* selection            = zathura_page_get_selection(page, rectangle, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(selection);
  g_assert_cmpuint(girara_list_size(selection), ==, 1);
  const zathura_rectangle_t* selected = girara_list_nth(selection, 0);
  g_assert_nonnull(selected);
  g_assert_cmpfloat(selected->x1, ==, 1);
  g_assert_cmpfloat(selected->y2, ==, 4);
  girara_list_free(selection);

  error                     = ZATHURA_ERROR_OK;
  girara_list_t* signatures = zathura_page_get_signatures(page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(signatures);
  g_assert_cmpuint(girara_list_size(signatures), ==, 1);
  zathura_signature_info_t* signature = girara_list_nth(signatures, 0);
  g_assert_nonnull(signature);
  g_assert_cmpstr(signature->signer, ==, "Stub signer");
  g_assert_cmpint(signature->state, ==, ZATHURA_SIGNATURE_VALID);
  girara_list_free(signatures);

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_SELECTION");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_SIGNATURES");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* the render variant draws a 4x4 red square, observable by replaying the
 * recording surface it was rendered to */
static void test_page_render_recording(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_RENDER", "1", TRUE);

  const cairo_rectangle_t extents = {0, 0, 4, 4};
  cairo_surface_t* recording      = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &extents);
  g_assert_cmpint(cairo_surface_status(recording), ==, CAIRO_STATUS_SUCCESS);
  cairo_t* cairo = cairo_create(recording);
  g_assert_cmpint(zathura_page_render(page, cairo, false), ==, ZATHURA_ERROR_OK);
  cairo_destroy(cairo);
  g_assert_true(zathura_page_is_loaded(page));

  double x = 0, y = 0, width = 0, height = 0;
  cairo_recording_surface_ink_extents(recording, &x, &y, &width, &height);
  g_assert_cmpfloat(x, ==, 0);
  g_assert_cmpfloat(y, ==, 0);
  g_assert_cmpfloat(width, ==, 4);
  g_assert_cmpfloat(height, ==, 4);

  cairo_surface_t* replay = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 6, 6);
  cairo_t* replay_cairo   = cairo_create(replay);
  cairo_set_source_surface(replay_cairo, recording, 0, 0);
  cairo_paint(replay_cairo);
  cairo_destroy(replay_cairo);
  cairo_surface_flush(replay);

  const uint32_t* pixels = (const uint32_t*)cairo_image_surface_get_data(replay);
  const int stride       = cairo_image_surface_get_stride(replay) / (int)sizeof(uint32_t);
  g_assert_cmphex(pixels[1 * stride + 1], ==, 0xffff0000);
  g_assert_cmphex(pixels[5 * stride + 5], ==, 0x00000000);

  cairo_surface_destroy(replay);
  cairo_surface_destroy(recording);

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_RENDER");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

static char* make_temp_path(const char* template) {
  g_autofree char* path = NULL;
  g_autoptr(GError) err = NULL;
  const gint fd         = g_file_open_tmp(template, &path, &err);
  g_assert_no_error(err);
  g_assert_cmpint(fd, >=, 0);
  close(fd);
  return g_steal_pointer(&path);
}

/* plugin-provided form fields and export functions: lists are freed through
 * their free functions and exports write the expected bytes */
static void test_plugin_data_and_export(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_setenv("ZATHURA_TEST_STUB_PAGE_FORMS", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_SAVE", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENT_SAVE", "1", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  girara_list_t* fields = zathura_page_form_fields_get(page, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(fields);
  g_assert_cmpuint(girara_list_size(fields), ==, 1);
  zathura_form_t* field = girara_list_nth(fields, 0);
  g_assert_nonnull(field);
  g_assert_cmpint(field->type, ==, ZATHURA_FORM_TEXTFIELD);
  g_assert_cmpfloat(field->position.x1, ==, 1);
  g_assert_cmpfloat(field->position.y2, ==, 4);
  girara_list_free(fields);

  g_autofree char* save_path = make_temp_path("zathura-save-XXXXXX");
  g_assert_cmpint(zathura_document_save_as(document, save_path), ==, ZATHURA_ERROR_OK);
  g_autofree char* saved = NULL;
  g_assert_true(g_file_get_contents(save_path, &saved, NULL, NULL));
  g_assert_cmpstr(saved, ==, "stub saved document\n");

  g_autofree char* attachment_path = make_temp_path("zathura-attachment-XXXXXX");
  g_assert_cmpint(zathura_document_attachment_save(document, "stub-attachment.txt", attachment_path), ==,
                  ZATHURA_ERROR_OK);
  g_autofree char* attachment = NULL;
  g_assert_true(g_file_get_contents(attachment_path, &attachment, NULL, NULL));
  g_assert_cmpstr(attachment, ==, "stub attachment: stub-attachment.txt\n");

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_FORMS");
  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_SAVE");
  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENT_SAVE");

  g_assert_cmpint(zathura_document_save_as(document, save_path), ==, ZATHURA_ERROR_NOT_IMPLEMENTED);
  g_assert_cmpint(zathura_document_attachment_save(document, "stub-attachment.txt", attachment_path), ==,
                  ZATHURA_ERROR_NOT_IMPLEMENTED);

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(save_path);
  g_unlink(attachment_path);
  g_unlink(path);
}

/* an open with the wrong password fails with INVALID_PASSWORD; retrying with
 * the accepted password succeeds */
static void test_document_password_retry(void) {
  zathura_t* zathura    = zathura_new_for_test();
  g_autofree char* path = make_plain_file();

  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_PASSWORD", "secret", TRUE);

  zathura_error_t error  = ZATHURA_ERROR_OK;
  g_autofree char* wrong = g_strdup("wrong");
  g_assert_null(zathura_document_open(zathura, path, NULL, wrong, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_INVALID_PASSWORD);

  error                        = ZATHURA_ERROR_OK;
  char* password               = g_strdup("secret");
  zathura_document_t* document = zathura_document_open(zathura, path, NULL, password, &error);
  g_assert_nonnull(document);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  /* the document keeps its own copy: free the caller's string and reuse it */
  g_free(password);
  for (unsigned int i = 0; i < 32; i++) {
    g_autofree char* churn = g_strdup("XXXXXX");
    g_assert_cmpstr(churn, ==, "XXXXXX");
  }
  g_assert_cmpstr(zathura_document_get_password(document), ==, "secret");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);

  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_PASSWORD");
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* the password is owned by the document: NULL stays NULL and the caller's heap
 * string may be freed right after open */
static void test_document_password_owned(void) {
  zathura_t* zathura    = zathura_new_for_test();
  g_autofree char* path = make_plain_file();

  zathura_error_t error        = ZATHURA_ERROR_OK;
  zathura_document_t* document = zathura_document_open(zathura, path, NULL, NULL, &error);
  g_assert_nonnull(document);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_null(zathura_document_get_password(document));
  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);

  char* password = g_strdup("owned");
  error          = ZATHURA_ERROR_OK;
  document       = zathura_document_open(zathura, path, NULL, password, &error);
  g_assert_nonnull(document);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_free(password);
  g_assert_cmpstr(zathura_document_get_password(document), ==, "owned");
  /* ASan proves the document owns (and frees) its copy exactly once */
  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

static gpointer load_width_thread(gpointer data) {
  zathura_page_t* page = data;
  return GINT_TO_POINTER((int)zathura_page_get_width(page));
}

/* two threads loading the same page: one parses it, the other waits for the
 * document lock and then sees the loaded page */
static void test_page_concurrent_load(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  zathura_page_t* page = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  GThread* first  = g_thread_new("load-a", load_width_thread, page);
  GThread* second = g_thread_new("load-b", load_width_thread, page);
  g_assert_cmpint(GPOINTER_TO_INT(g_thread_join(first)), ==, 100);
  g_assert_cmpint(GPOINTER_TO_INT(g_thread_join(second)), ==, 100);
  g_assert_true(zathura_page_is_loaded(page));

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a page API called from the plugin while it is loading that same page must
 * not re-enter the plugin nor deadlock on the document lock */
static void test_page_reentrant_load(void) {
  if (!g_test_subprocess()) {
    g_test_trap_subprocess(NULL, 15 * G_USEC_PER_SEC, 0);
    g_test_trap_assert_passed();
    return;
  }

  alarm(5);
  const char* const modes[] = {"width", "label"};
  for (unsigned int i = 0; i < G_N_ELEMENTS(modes); i++) {
    zathura_t* zathura    = zathura_new_for_test();
    g_autofree char* path = make_plain_file();

    g_setenv("ZATHURA_TEST_STUB_PAGE_REENTER", modes[i], TRUE);
    zathura_document_t* document = open_stub_document(zathura, path);
    zathura_page_t* page         = zathura_document_get_page(document, 0);
    g_assert_nonnull(page);
    g_assert_cmpfloat(zathura_page_get_width(page), ==, 100.0);
    g_assert_cmpfloat(zathura_page_get_height(page), ==, 200.0);
    g_assert_true(zathura_page_is_loaded(page));
    g_unsetenv("ZATHURA_TEST_STUB_PAGE_REENTER");

    g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
    zathura_free_for_test(zathura);
    g_unlink(path);
  }
  alarm(0);
}

/* while a page is being parsed, is_loaded must report false (it means
 * "parsed"), yet a getter re-entered from the parsing thread must still work */
static void test_page_loading_state(void) {
  if (!g_test_subprocess()) {
    g_test_trap_subprocess(NULL, 15 * G_USEC_PER_SEC, 0);
    g_test_trap_assert_passed();
    return;
  }

  alarm(10);
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);
  zathura_page_t* page         = zathura_document_get_page(document, 0);
  g_assert_nonnull(page);

  g_autofree char* base    = g_strconcat(path, ".hold", NULL);
  g_autofree char* entered = g_strconcat(base, ".entered", NULL);
  g_autofree char* go      = g_strconcat(base, ".go", NULL);
  g_setenv("ZATHURA_TEST_STUB_PAGE_REENTER", "hold", TRUE);
  g_setenv("ZATHURA_TEST_STUB_PAGE_INIT_HOLD", base, TRUE);

  GThread* loader = g_thread_new("load-hold", load_width_thread, page);

  bool saw_entered = false;
  for (unsigned int i = 0; i < 10000 && !saw_entered; i++) {
    saw_entered = g_file_test(entered, G_FILE_TEST_EXISTS);
    if (!saw_entered) {
      g_usleep(1000);
    }
  }
  g_assert_true(saw_entered);
  /* the page is mid-parse (state 1), not parsed: is_loaded is false */
  g_assert_false(zathura_page_is_loaded(page));

  g_assert_true(g_file_set_contents(go, "1", -1, NULL));
  g_assert_cmpint(GPOINTER_TO_INT(g_thread_join(loader)), ==, 100);
  g_assert_true(zathura_page_is_loaded(page));

  g_unsetenv("ZATHURA_TEST_STUB_PAGE_REENTER");
  g_unsetenv("ZATHURA_TEST_STUB_PAGE_INIT_HOLD");
  g_unlink(entered);
  g_unlink(go);
  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
  alarm(0);
}

/* document-level optional data: the index tree, information entries, and
 * attachments are returned and released through their documented owners */
static void test_document_data_functions(void) {
  zathura_t* zathura           = zathura_new_for_test();
  g_autofree char* path        = make_plain_file();
  zathura_document_t* document = open_stub_document(zathura, path);

  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_INDEX", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_INFORMATION", "1", TRUE);
  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENTS", "1", TRUE);

  zathura_error_t error    = ZATHURA_ERROR_OK;
  girara_tree_node_t* tree = zathura_document_index_generate(document, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(tree);
  girara_list_t* children = girara_node_get_children(tree);
  g_assert_cmpuint(girara_list_size(children), ==, 1);
  girara_tree_node_t* node         = girara_list_nth(children, 0);
  zathura_index_element_t* element = girara_node_get_data(node);
  g_assert_nonnull(element);
  g_assert_cmpstr(element->title, ==, "Stub chapter");
  g_assert_cmpint(zathura_link_get_type(element->link), ==, ZATHURA_LINK_GOTO_DEST);
  /* the tree does not own the element; the index widget takes it over */
  girara_node_free(tree);
  zathura_index_element_free(element);

  error                      = ZATHURA_ERROR_OK;
  girara_list_t* information = zathura_document_get_information(document, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(information);
  g_assert_cmpuint(girara_list_size(information), ==, 1);
  zathura_document_information_entry_t* entry = girara_list_nth(information, 0);
  g_assert_nonnull(entry);
  g_assert_cmpint(entry->type, ==, ZATHURA_DOCUMENT_INFORMATION_TITLE);
  g_assert_cmpstr(entry->value, ==, "Stub Document");
  /* the free function is installed by zathura_document_get_information */
  girara_list_free(information);

  error                      = ZATHURA_ERROR_OK;
  girara_list_t* attachments = zathura_document_attachments_get(document, &error);
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OK);
  g_assert_nonnull(attachments);
  g_assert_cmpuint(girara_list_size(attachments), ==, 1);
  g_assert_cmpstr(girara_list_nth(attachments, 0), ==, "stub-attachment.txt");
  girara_list_free(attachments);

  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_INDEX");
  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_INFORMATION");
  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENTS");

  g_assert_cmpint(zathura_document_free(document), ==, ZATHURA_ERROR_OK);
  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a document without pages fails in zathura_document_open; the empty page array
 * is currently reported as an out-of-memory error */
static void test_document_zero_pages(void) {
  zathura_t* zathura    = zathura_new_for_test();
  g_autofree char* path = make_plain_file();

  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_PAGES", "0", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_document_open(zathura, path, NULL, NULL, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_OUT_OF_MEMORY);

  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_PAGES");

  zathura_free_for_test(zathura);
  g_unlink(path);
}

/* a failing document_open must propagate through zathura_document_open */
static void test_document_open_failure(void) {
  zathura_t* zathura    = zathura_new_for_test();
  g_autofree char* path = make_plain_file();

  g_setenv("ZATHURA_TEST_STUB_DOCUMENT_OPEN", "fail", TRUE);

  zathura_error_t error = ZATHURA_ERROR_OK;
  g_assert_null(zathura_document_open(zathura, path, NULL, NULL, &error));
  g_assert_cmpint(error, ==, ZATHURA_ERROR_UNKNOWN);

  g_unsetenv("ZATHURA_TEST_STUB_DOCUMENT_OPEN");

  zathura_free_for_test(zathura);
  g_unlink(path);
}

int main(int argc, char* argv[]) {
  g_test_init(&argc, &argv, NULL);
  setup_logger();

  const char* plugin_dir = g_getenv("ZATHURA_TEST_STUB_PLUGIN_DIR");
  if (plugin_dir == NULL) {
    g_error("ZATHURA_TEST_STUB_PLUGIN_DIR is not set");
  }
  g_setenv("ZATHURA_PLUGINS_PATH", plugin_dir, TRUE);

  g_test_add_func("/plugin-boundary/optional-page-functions", test_optional_page_functions);
  g_test_add_func("/plugin-boundary/page-label-failure", test_page_label_failure);
  g_test_add_func("/plugin-boundary/page-data-functions", test_page_data_functions);
  g_test_add_func("/plugin-boundary/page-init-failure", test_page_init_failure);
  g_test_add_func("/plugin-boundary/page-init-failure-releases-data", test_page_init_failure_releases_data);
  g_test_add_func("/plugin-boundary/page-getters-load-lazy-page", test_page_getters_load_lazy_page);
  g_test_add_func("/plugin-boundary/page-calc-zero-size", test_page_calc_zero_size);
  g_test_add_func("/plugin-boundary/page-concurrent-load", test_page_concurrent_load);
  g_test_add_func("/plugin-boundary/page-reentrant-load", test_page_reentrant_load);
  g_test_add_func("/plugin-boundary/page-loading-state", test_page_loading_state);
  g_test_add_func("/plugin-boundary/page-surface-functions", test_page_surface_functions);
  g_test_add_func("/plugin-boundary/page-render-recording", test_page_render_recording);
  g_test_add_func("/plugin-boundary/plugin-data-and-export", test_plugin_data_and_export);
  g_test_add_func("/plugin-boundary/document-password-retry", test_document_password_retry);
  g_test_add_func("/plugin-boundary/document-password-owned", test_document_password_owned);
  g_test_add_func("/plugin-boundary/document-data-functions", test_document_data_functions);
  g_test_add_func("/plugin-boundary/document-zero-pages", test_document_zero_pages);
  g_test_add_func("/plugin-boundary/document-open-failure", test_document_open_failure);

  return g_test_run();
}
