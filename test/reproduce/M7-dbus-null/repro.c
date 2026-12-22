/* Reproduces the NULL D-Bus object dereference in zathura_dbus_get_name().
 *
 * sc_exec() calls zathura_dbus_get_name() unconditionally, but zathura->dbus
 * is only created when the "dbus-service" setting is enabled (zathura.c) and
 * is cleared again when the window is disposed. With zathura->dbus == NULL,
 * zathura_dbus_get_name() derives the instance private data from the NULL
 * pointer and dereferences it.
 *
 * Build (same flags as the other test/reproduce cases):
 *   Z=/home/james/.local/src/iakobvs-workspace/zathura; B=$Z/build
 *   cc -O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 \
 *      -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3) \
 *      $Z/test/reproduce/M7-dbus-null/repro.c -o /tmp/opencode/m7 \
 *      -Wl,--start-group $B/libzathura.a -lm \
 *      $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 \
 *        libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz \
 *      -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group
 *   /tmp/opencode/m7
 */
#include <glib.h>

#include "dbus-interface.h"
#include "zathura.h"

int main(void) {
  zathura_t zathura = {0};
  zathura.dbus      = NULL;

  g_print("calling zathura_dbus_get_name() with zathura->dbus == NULL\n");
  const char* name = zathura_dbus_get_name(&zathura);
  g_print("returned %s\n", name != NULL ? name : "(null)");
  return 0;
}
