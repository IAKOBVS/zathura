/* SPDX-License-Identifier: Zlib */

#include <glib.h>

#include "plugin-api.h"

/*
 * Test-only document plugin. It registers text/plain so that plain text
 * fixtures are routed to it instead of a real document plugin. Its behaviour
 * is selected at run time through environment variables:
 *
 *   ZATHURA_TEST_STUB_DOCUMENT_OPEN=fail   document_open returns an error
 *   ZATHURA_TEST_STUB_DOCUMENT_PAGES=N    number of pages (default 2)
 *   ZATHURA_TEST_STUB_DOCUMENT_INDEX=1     document_index_generate returns a tree
 *   ZATHURA_TEST_STUB_DOCUMENT_INFORMATION=1  document_get_information returns a list
 *   ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENTS=1  document_attachments_get returns a list
 *   ZATHURA_TEST_STUB_DOCUMENT_PASSWORD=P  document_open only accepts password P
 *   ZATHURA_TEST_STUB_DOCUMENT_SAVE=1      document_save_as writes a fixture file
 *   ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENT_SAVE=1  document_attachment_save writes a fixture file
 *   ZATHURA_TEST_STUB_PAGE_FORMS=1         page_form_fields_get returns one field
 *   ZATHURA_TEST_STUB_PAGE_INIT=fail       page_init returns an error
 *   ZATHURA_TEST_STUB_PAGE_INIT=leak       page_init stores data, then fails
 *   ZATHURA_TEST_STUB_PAGE_LABEL=fail      page_get_label returns an error
 *   ZATHURA_TEST_STUB_PAGE_LINKS=1         page_links_get returns one link
 *   ZATHURA_TEST_STUB_PAGE_TEXT=1          page_get_text/page_search_text work
 *   ZATHURA_TEST_STUB_PAGE_IMAGES=1        page_images_get returns one image
 *   ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO=1   page_image_get_cairo returns a surface
 *   ZATHURA_TEST_STUB_PAGE_SELECTION=1     page_get_selection returns a list
 *   ZATHURA_TEST_STUB_PAGE_SIGNATURES=1    page_get_signatures returns a list
 *   ZATHURA_TEST_STUB_PAGE_RENDER=1        page_render_cairo draws a red square
 *   ZATHURA_TEST_STUB_PAGE_REENTER=width|label|hold  re-enter a page getter from page_init/page_get_label
 *   ZATHURA_TEST_STUB_PAGE_INIT_HOLD=prefix  page_init writes <prefix>.entered and waits for <prefix>.go
 *
 * Optional page/document functions that are not implemented return
 * ZATHURA_ERROR_NOT_IMPLEMENTED (or are NULL) so tests can exercise those
 * branches of the plugin API as well.
 */

static bool env_equals(const char* name, const char* value) {
  return g_strcmp0(g_getenv(name), value) == 0;
}

static bool env_enabled(const char* name) {
  const char* value = g_getenv(name);
  return value != NULL && value[0] != '\0' && g_strcmp0(value, "0") != 0;
}

static zathura_error_t stub_document_open(zathura_document_t* document) {
  if (env_equals("ZATHURA_TEST_STUB_DOCUMENT_OPEN", "fail")) {
    return ZATHURA_ERROR_UNKNOWN;
  }

  const char* required_password = g_getenv("ZATHURA_TEST_STUB_DOCUMENT_PASSWORD");
  if (required_password != NULL && g_strcmp0(zathura_document_get_password(document), required_password) != 0) {
    return ZATHURA_ERROR_INVALID_PASSWORD;
  }

  unsigned int pages    = 2;
  const char* pages_env = g_getenv("ZATHURA_TEST_STUB_DOCUMENT_PAGES");
  if (pages_env != NULL) {
    pages = (unsigned int)g_ascii_strtoull(pages_env, NULL, 10);
  }

  zathura_document_set_number_of_pages(document, pages);
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_document_free(zathura_document_t* UNUSED(document), void* UNUSED(data)) {
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_document_save_as(zathura_document_t* UNUSED(document), void* UNUSED(data),
                                             const char* path) {
  if (!env_enabled("ZATHURA_TEST_STUB_DOCUMENT_SAVE")) {
    return ZATHURA_ERROR_NOT_IMPLEMENTED;
  }

  if (path == NULL || !g_file_set_contents(path, "stub saved document\n", -1, NULL)) {
    return ZATHURA_ERROR_UNKNOWN;
  }

  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_document_attachment_save(zathura_document_t* UNUSED(document), void* UNUSED(data),
                                                     const char* attachment, const char* file) {
  if (!env_enabled("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENT_SAVE")) {
    return ZATHURA_ERROR_NOT_IMPLEMENTED;
  }

  if (attachment == NULL || file == NULL) {
    return ZATHURA_ERROR_INVALID_ARGUMENTS;
  }

  g_autofree char* contents = g_strdup_printf("stub attachment: %s\n", attachment);
  if (!g_file_set_contents(file, contents, -1, NULL)) {
    return ZATHURA_ERROR_UNKNOWN;
  }

  return ZATHURA_ERROR_OK;
}

static girara_tree_node_t* stub_document_index_generate(zathura_document_t* UNUSED(document), void* UNUSED(data),
                                                        zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_DOCUMENT_INDEX")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_tree_node_t* root         = girara_node_new(NULL);
  zathura_index_element_t* element = zathura_index_element_new("Stub chapter");
  if (root == NULL || element == NULL) {
    girara_node_free(root);
    zathura_index_element_free(element);
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  const zathura_rectangle_t position = {0, 0, 0, 0};
  const zathura_link_target_t target = {
      .destination_type = ZATHURA_LINK_DESTINATION_XYZ,
      .value            = "1",
      .page_number      = 1,
  };
  element->link = zathura_link_new(ZATHURA_LINK_GOTO_DEST, position, target);
  girara_node_append_data(root, element);
  return root;
}

static girara_list_t* stub_document_get_information(zathura_document_t* UNUSED(document), void* UNUSED(data),
                                                    zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_DOCUMENT_INFORMATION")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* information = zathura_document_information_entry_list_new();
  if (information == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  girara_list_append(information,
                     zathura_document_information_entry_new(ZATHURA_DOCUMENT_INFORMATION_TITLE, "Stub Document"));
  return information;
}

static girara_list_t* stub_document_attachments_get(zathura_document_t* UNUSED(document), void* UNUSED(data),
                                                    zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_DOCUMENT_ATTACHMENTS")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* attachments = girara_list_new_with_free(g_free);
  if (attachments == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  girara_list_append(attachments, g_strdup("stub-attachment.txt"));
  return attachments;
}

static zathura_error_t stub_page_init(zathura_page_t* page) {
  if (env_equals("ZATHURA_TEST_STUB_PAGE_INIT", "fail")) {
    return ZATHURA_ERROR_UNKNOWN;
  }

  if (env_equals("ZATHURA_TEST_STUB_PAGE_INIT", "leak")) {
    /* store plugin data and then fail, so the caller must release it */
    zathura_page_set_data(page, GUINT_TO_POINTER(0xbeef));
    return ZATHURA_ERROR_UNKNOWN;
  }

  zathura_page_set_data(page, GUINT_TO_POINTER(zathura_page_get_index(page) + 1));
  zathura_page_set_width(page, 100.0);
  zathura_page_set_height(page, 200.0);
  if (env_equals("ZATHURA_TEST_STUB_PAGE_REENTER", "width")) {
    zathura_page_get_width(page);
    zathura_page_get_label(page, NULL);
  }
  if (env_equals("ZATHURA_TEST_STUB_PAGE_REENTER", "hold")) {
    /* the page is still being parsed here: the getter must not deadlock */
    zathura_page_get_width(page);
  }

  /* let the test observe the in-flight parse and release it */
  const char* hold = g_getenv("ZATHURA_TEST_STUB_PAGE_INIT_HOLD");
  if (hold != NULL) {
    g_autofree char* entered = g_strconcat(hold, ".entered", NULL);
    g_autofree char* go      = g_strconcat(hold, ".go", NULL);
    if (g_file_set_contents(entered, "1", -1, NULL)) {
      for (unsigned int i = 0; i < 10000; i++) {
        if (g_file_test(go, G_FILE_TEST_EXISTS)) {
          break;
        }
        g_usleep(1000);
      }
    }
  }
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_clear(zathura_page_t* UNUSED(page), void* UNUSED(data)) {
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_get_label(zathura_page_t* page, void* UNUSED(data), char** label) {
  if (env_equals("ZATHURA_TEST_STUB_PAGE_LABEL", "fail")) {
    return ZATHURA_ERROR_UNKNOWN;
  }

  if (env_equals("ZATHURA_TEST_STUB_PAGE_REENTER", "label")) {
    zathura_page_get_height(page);
  }

  if (label != NULL) {
    *label = g_strdup_printf("stub-%u", zathura_page_get_index(page) + 1);
  }

  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_render_cairo(zathura_page_t* UNUSED(page), void* UNUSED(data), cairo_t* cairo,
                                              bool UNUSED(printing)) {
  if (env_enabled("ZATHURA_TEST_STUB_PAGE_RENDER")) {
    cairo_set_source_rgb(cairo, 1.0, 0.0, 0.0);
    cairo_rectangle(cairo, 0, 0, 4, 4);
    cairo_fill(cairo);
  }

  return ZATHURA_ERROR_OK;
}

static void stub_link_free(void* link) {
  zathura_link_free(link);
}

static girara_list_t* stub_page_links_get(zathura_page_t* UNUSED(page), void* UNUSED(data), zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_LINKS")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* links = girara_list_new_with_free(stub_link_free);
  if (links == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  const zathura_rectangle_t position = {1, 2, 3, 4};
  const zathura_link_target_t target = {
      .destination_type = ZATHURA_LINK_DESTINATION_XYZ,
      .value            = "1",
      .page_number      = 1,
  };
  zathura_link_t* link = zathura_link_new(ZATHURA_LINK_GOTO_DEST, position, target);
  if (link == NULL) {
    girara_list_free(links);
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  girara_list_append(links, link);
  return links;
}

static char* stub_page_get_text(zathura_page_t* UNUSED(page), void* UNUSED(data), zathura_rectangle_t rectangle,
                                zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_TEXT")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  return g_strdup_printf("stub text %.0fx%.0f", rectangle.x2 - rectangle.x1, rectangle.y2 - rectangle.y1);
}

static girara_list_t* stub_page_search_text(zathura_page_t* UNUSED(page), void* UNUSED(data), const char* UNUSED(text),
                                            zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_TEXT")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* results = girara_list_new_with_free(g_free);
  if (results == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  zathura_rectangle_t* match = g_new0(zathura_rectangle_t, 1);
  *match                     = (zathura_rectangle_t){10, 20, 30, 40};
  girara_list_append(results, match);
  return results;
}

static void stub_image_free(void* image) {
  g_free(image);
}

static girara_list_t* stub_page_images_get(zathura_page_t* UNUSED(page), void* UNUSED(data), zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_IMAGES")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* images = girara_list_new_with_free(stub_image_free);
  if (images == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  zathura_image_t* image = g_new0(zathura_image_t, 1);
  image->position        = (zathura_rectangle_t){5, 6, 7, 8};
  girara_list_append(images, image);
  return images;
}

static girara_list_t* stub_page_form_fields_get(zathura_page_t* UNUSED(page), void* UNUSED(data),
                                                zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_FORMS")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* fields = girara_list_new_with_free(g_free);
  if (fields == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  zathura_form_t* field = g_new0(zathura_form_t, 1);
  field->position       = (zathura_rectangle_t){1, 2, 3, 4};
  field->type           = ZATHURA_FORM_TEXTFIELD;
  girara_list_append(fields, field);
  return fields;
}

static cairo_surface_t* stub_page_image_get_cairo(zathura_page_t* UNUSED(page), void* UNUSED(data),
                                                  zathura_image_t* UNUSED(image), zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_IMAGE_CAIRO")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 2, 2);
  if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(surface);
    if (error != NULL) {
      *error = ZATHURA_ERROR_UNKNOWN;
    }
    return NULL;
  }

  return surface;
}

static girara_list_t* stub_page_get_selection(zathura_page_t* UNUSED(page), void* UNUSED(data),
                                              zathura_rectangle_t UNUSED(rectangle), zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_SELECTION")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* selection = girara_list_new_with_free(g_free);
  if (selection == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  zathura_rectangle_t* rect = g_new0(zathura_rectangle_t, 1);
  *rect                     = (zathura_rectangle_t){1, 2, 3, 4};
  girara_list_append(selection, rect);
  return selection;
}

static void stub_signature_info_free(void* signature) {
  zathura_signature_info_free(signature);
}

static girara_list_t* stub_page_get_signatures(zathura_page_t* UNUSED(page), void* UNUSED(data),
                                               zathura_error_t* error) {
  if (!env_enabled("ZATHURA_TEST_STUB_PAGE_SIGNATURES")) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_NOT_IMPLEMENTED;
    }
    return NULL;
  }

  girara_list_t* signatures = girara_list_new_with_free(stub_signature_info_free);
  if (signatures == NULL) {
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  zathura_signature_info_t* signature = zathura_signature_info_new();
  if (signature == NULL) {
    girara_list_free(signatures);
    if (error != NULL) {
      *error = ZATHURA_ERROR_OUT_OF_MEMORY;
    }
    return NULL;
  }

  signature->signer = g_strdup("Stub signer");
  signature->time   = g_date_time_new_now_utc();
  signature->state  = ZATHURA_SIGNATURE_VALID;
  girara_list_append(signatures, signature);
  return signatures;
}

ZATHURA_PLUGIN_REGISTER_WITH_FUNCTIONS("zathura-test-stub", "1.0",
                                       ZATHURA_PLUGIN_FUNCTIONS({
                                           .document_open            = stub_document_open,
                                           .document_free            = stub_document_free,
                                           .document_index_generate  = stub_document_index_generate,
                                           .document_get_information = stub_document_get_information,
                                           .document_attachments_get = stub_document_attachments_get,
                                           .document_save_as         = stub_document_save_as,
                                           .document_attachment_save = stub_document_attachment_save,
                                           .page_init                = stub_page_init,
                                           .page_clear               = stub_page_clear,
                                           .page_render_cairo        = stub_page_render_cairo,
                                           .page_get_label           = stub_page_get_label,
                                           .page_links_get           = stub_page_links_get,
                                           .page_search_text         = stub_page_search_text,
                                           .page_get_text            = stub_page_get_text,
                                           .page_images_get          = stub_page_images_get,
                                           .page_image_get_cairo     = stub_page_image_get_cairo,
                                           .page_get_selection       = stub_page_get_selection,
                                           .page_get_signatures      = stub_page_get_signatures,
                                           .page_form_fields_get     = stub_page_form_fields_get,
                                       }),
                                       ZATHURA_PLUGIN_MIMETYPES({"text/plain"}))
