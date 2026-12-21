/* Brisbane P4.7: Bristol's loadMemory panel walk (../bj_memory.c). Part of Brisbane (GPLv3); see ../../../CREDITS. */
#ifndef BJ_MEMORY_H
#define BJ_MEMORY_H

#include "brighton.h"

int bjMemoryTarget(const brightonApp *app, int defaultPanel, int index, float value, int *panel, int *device);
int bjMemoryParamChange(void *win, const brightonApp *app, int defaultPanel, int index, brightonEvent *event);

#endif
