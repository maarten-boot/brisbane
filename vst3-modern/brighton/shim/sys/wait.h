/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* platform shim: empty sys/wait.h for MinGW */
/* Brisbane P3.2: one copy for all synths (was synths/<Folder>/shim/sys/wait.h, 40 copies). */
#pragma once
/* Brisbane 2026-12-15: on other platforms use the system header. */
#ifndef _WIN32
#include_next <sys/wait.h>
#endif
