#ifndef __KSU_COMPAT_BUILD_BUG_H
#define __KSU_COMPAT_BUILD_BUG_H
#include <linux/bug.h>
#ifndef static_assert
#define __ksu_static_assert(expr, msg, ...) _Static_assert(expr, msg)
#define static_assert(expr, ...) __ksu_static_assert(expr, ##__VA_ARGS__, #expr)
#endif
#endif
