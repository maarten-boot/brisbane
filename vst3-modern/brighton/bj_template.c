/*
 * Brisbane P4.4 part B (Plan), S-V10 (Spec): keep a panel's static template
 * pristine across plugin editor reopens.
 *
 * Bristol creates its window once per process, so libbrighton and the panels
 * change the static brightonApp template in place while they build it:
 * brightonInterface() sets BRIGHTON_WINDOW in app->flags, panels set device
 * flags (BRIGHTON_NO_TOGGLE, BRIGHTON_WITHDRAWN, ...). A plugin editor builds
 * a new window on every open, so the backend saves the template before the
 * first window and restores it before each later one. Saved: the app struct
 * (its resources[] are inline) and each panel's devlocn[] contents (pointers,
 * not strings). A devlocn a panel puts in itself (DX7 operators, brightonmalloc)
 * is not saved: the restore frees it and puts back the template's pointer
 * (NULL or a static array), which the panel checks before it allocates again.
 *
 * libbrighton's own per-process render state is reset too: brightonRotate()
 * "wobbles" each pot cap by a global roll angle that every draw advances.
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stdlib.h>
#include <string.h>

#include "brighton.h"

extern void brightonfree(void *);

/* one per plugin module (each module links its own copy, hidden) */
static struct
{
	brightonApp *app;
	brightonApp saved;
	brightonLocations *devlocn[RESOURCE_COUNT];
} bj_tpl;

void
bjTemplateSave(brightonApp *app)
{
	int i;

	if (bj_tpl.app != NULL || app->nresources < 0 || app->nresources > RESOURCE_COUNT)
	{
		return;
	}
	bj_tpl.app = app;
	bj_tpl.saved = *app;
	for (i = 0; i < app->nresources; i++)
	{
		brightonResource *r = &app->resources[i];

		if (r->devlocn != NULL && r->ndevices > 0)
		{
			bj_tpl.devlocn[i] = malloc(r->ndevices * sizeof(brightonLocations));
			if (bj_tpl.devlocn[i] != NULL)
			{
				memcpy(bj_tpl.devlocn[i], r->devlocn, r->ndevices * sizeof(brightonLocations));
			}
		}
	}
}

/* is p one of the template's own (static) devlocn arrays? */
static int
bjTemplateOwns(const brightonLocations *p)
{
	int i;

	for (i = 0; i < bj_tpl.saved.nresources; i++)
	{
		if (bj_tpl.saved.resources[i].devlocn == p)
		{
			return 1;
		}
	}
	return 0;
}

/* brightonRender.c */
extern double roll, rinc;

void
bjTemplateRestore(brightonApp *app)
{
	int i;

	roll = 0;
	rinc = 0.04;
	if (bj_tpl.app != app)
	{
		return;
	}
	for (i = 0; i < bj_tpl.saved.nresources; i++)
	{
		brightonLocations *cur = app->resources[i].devlocn;

		if (cur != bj_tpl.saved.resources[i].devlocn && !bjTemplateOwns(cur))
		{
			brightonfree(cur);
		}
	}
	*app = bj_tpl.saved;
	for (i = 0; i < app->nresources; i++)
	{
		brightonResource *r = &app->resources[i];

		if (bj_tpl.devlocn[i] != NULL)
		{
			memcpy(r->devlocn, bj_tpl.devlocn[i], r->ndevices * sizeof(brightonLocations));
		}
	}
}
