/* SPDX-License-Identifier: Zlib */

#ifndef ZATHURA_MACROS_H
#define ZATHURA_MACROS_H

#include <glib.h>
#include <girara/macros.h>

#define UNUSED(x) GIRARA_UNUSED(x)
#define DEPRECATED(x) GIRARA_DEPRECATED(x)
#define ZATHURA_PLUGIN_API GIRARA_VISIBLE

/**
 * Debug assertion, disabled by default and enabled for debug/test builds.
 *
 * The condition is evaluated exactly once when ENABLE_ASSERTS is defined. On
 * failure it logs the source location and the failed expression, then aborts.
 * Otherwise the condition is not evaluated at all, so it must not have side
 * effects.
 */
#if defined(ENABLE_ASSERTS)
#define ZATHURA_ASSERT(cond)                                                                                           \
  G_STMT_START {                                                                                                       \
    if (!(cond)) {                                                                                                     \
      g_error("%s:%d: assertion `%s' failed", __FILE__, __LINE__, #cond);                                              \
    }                                                                                                                  \
  }                                                                                                                    \
  G_STMT_END
#else
#define ZATHURA_ASSERT(cond) ((void)0)
#endif

#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif

#ifndef MAX
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif

#endif
