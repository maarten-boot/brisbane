/*
 *  Brisbane / Bristol: realtime scheduling helper.
 *
 *  Copyright (c) 2026 Brisbane contributors (modernisation of Bristol 0.60.11
 *  by Nick Copeland).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 3 of the License, or
 *  (at your option) any later version.
 */
#ifndef BRISTOL_RT_H
#define BRISTOL_RT_H

/* Result of bristolRealtimeSelf() */
#define BRISTOL_RT_NONE    0 /* priority 0 requested: left as is */
#define BRISTOL_RT_FIFO    1 /* SCHED_FIFO set directly */
#define BRISTOL_RT_RTKIT   2 /* SCHED_RR granted by rtkit */
#define BRISTOL_RT_REFUSED -1 /* runs with normal scheduling */

/*
 * Make the calling thread realtime with the given priority (1..99).
 * Tries SCHED_FIFO directly, then (when built with D-Bus) rtkit, which caps
 * the priority at its own maximum. Logs exactly one line naming the thread
 * and the outcome. Never fails hard: the thread keeps running either way.
 */
extern int bristolRealtimeSelf(int priority, const char *name);

#endif /* BRISTOL_RT_H */
