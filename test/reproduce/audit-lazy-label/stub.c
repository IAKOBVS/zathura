/* Stub document plugin for the audit-lazy-label reproduction.
 *
 * It reports one page, parses it successfully in page_init (allocating data),
 * then fails in page_get_label - the exact sequence that leaves
 * zathura_page_load()'s "loaded" flag at 0. The counters let repro.c check
 * whether page_clear() ran when the document was freed.
 *
 * Build: see README.md.
 */
#include <glib.h>

#include "plugin-api.h"

int stub_page_init_calls  = 0;
int stub_page_clear_calls = 0;

static zathura_error_t stub_document_open(zathura_document_t* document) {
  zathura_document_set_number_of_pages(document, 1);
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_document_free(zathura_document_t* document, void* data) {
  (void)document;
  g_free(data);
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_init(zathura_page_t* page) {
  stub_page_init_calls++;
  zathura_page_set_width(page, 100.0);
  zathura_page_set_height(page, 100.0);
  /* owned by the page until page_clear() */
  zathura_page_set_data(page, g_strdup("allocated by stub page_init"));
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_clear(zathura_page_t* page, void* data) {
  stub_page_clear_calls++;
  g_free(data);
  zathura_page_set_data(page, NULL);
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_render_cairo(zathura_page_t* page, void* data, cairo_t* cairo, bool printing) {
  (void)page;
  (void)data;
  (void)cairo;
  (void)printing;
  return ZATHURA_ERROR_OK;
}

static zathura_error_t stub_page_get_label(zathura_page_t* page, void* data, char** label) {
  (void)page;
  (void)data;
  (void)label;
  return ZATHURA_ERROR_UNKNOWN;
}

static const zathura_plugin_functions_t stub_functions = {
    .document_open     = stub_document_open,
    .document_free     = stub_document_free,
    .page_init         = stub_page_init,
    .page_clear        = stub_page_clear,
    .page_render_cairo = stub_page_render_cairo,
    .page_get_label    = stub_page_get_label,
};

ZATHURA_PLUGIN_REGISTER_WITH_FUNCTIONS("stub", "1.0", stub_functions, ZATHURA_PLUGIN_MIMETYPES({"text/plain"}))
