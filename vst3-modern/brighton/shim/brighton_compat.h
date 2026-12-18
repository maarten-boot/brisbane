/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* Brisbane P3.2: one copy for all synths (was synths/<Folder>/shim/brighton_compat.h, 40 copies). */
/* brighton_compat.h — platform shim (forced include) for compiling the
 * verbatim Bristol 0.60.11 Brighton C sources with MinGW-w64 / Linux gcc.
 * Only POSIX-isms that MinGW lacks; no Brighton logic. */
#ifndef BRIGHTON_COMPAT_H
#define BRIGHTON_COMPAT_H
#include <string.h>
#include <stdlib.h>
/* Brisbane G15: xpmread() opens <name>_lc.xpm first for an all-lowercase
 * bitmap name (the lowercase twin of a case-only pair, see BitmapManifest.h). */
#define BRISBANE_LC_TWINS 1
#ifdef _WIN32
#ifndef bzero
#define bzero(p, n) memset((p), 0, (n))
#endif
#ifndef rindex
#define rindex(s, c) strrchr((s), (c))
#endif
#ifndef index
#define index(s, c) strchr((s), (c))
#endif
#ifndef bcopy
#define bcopy(src, dst, n) memmove((dst), (src), (n))
#endif
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned int u_int;
typedef unsigned long u_long;
#include <stdint.h>
typedef uint64_t u_int64_t;
typedef uint32_t u_int32_t;
typedef uint16_t u_int16_t;
typedef uint8_t u_int8_t;
int fork(void);
int waitpid(int pid, int *status, int options);
#endif
#endif
