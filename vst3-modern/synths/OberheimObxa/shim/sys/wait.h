/* platform shim: empty sys/wait.h for MinGW */
#pragma once
/* Brisbane 2026-12-15: on other platforms use the system header. */
#ifndef _WIN32
#include_next <sys/wait.h>
#endif
