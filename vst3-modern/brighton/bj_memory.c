/*
 * Brisbane P4.7 (Plan), S-V19 (Spec): which panel device a memory value goes to.
 *
 * Bristol's loadMemory() (brighton/brightonRoutines.c) hands memory value i to
 * a panel device: with one panel, device i of synth->panel; with more panels it
 * walks them in order, subtracting each panel's device count from i, and on the
 * panel that holds i it skips text devices (type 3) and values outside the
 * device's from..to range (when from < to).
 *
 * One deviation: on a skip Bristol's loop goes on to the next panel with the
 * same, unreduced index, so the value can land on an unrelated device there
 * (a key of the keyboard panel, the next DX7 operator). Here a skip sets no
 * device.
 *
 * The porter's shims sent every value to synth->panel device i, so the Classic
 * panel's Load set the wrong devices on multi-panel synths. The shims' loadMemory
 * and the Simple view's preset list (bjMemoryDeviceOf, BjPresets.h) use this
 * walk, so both load a memory the Bristol way.
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stddef.h>

#include "brighton.h"
#include "brightoninternals.h"

/*
 * Returns 1 and sets *panel, *device when memory index `index` with value
 * `value` goes to a device; 0 when Bristol would not set any device.
 */
int
bjMemoryTarget(const brightonApp *app, int defaultPanel, int index, float value, int *panel, int *device)
{
	int p;

	if (index < 0)
	{
		return (0);
	}
	if ((app == NULL) || (app->nresources <= 1))
	{
		*panel = defaultPanel;
		*device = index;
		return (1);
	}

	for (p = 0; p < app->nresources; p++)
	{
		const brightonResource *r = &app->resources[p];

		if ((index - r->ndevices) < 0)
		{
			if (r->devlocn[index].device == 3)
			{
				return (0);
			}
			if ((r->devlocn[index].from < r->devlocn[index].to)
				&& ((r->devlocn[index].from > value) || (r->devlocn[index].to < value)))
			{
				return (0);
			}
			*panel = p;
			*device = index;
			return (1);
		}
		index -= r->ndevices;
	}
	return (0);
}

/* The same, for the panel open in `win` (loadMemory in the shims). */
int
bjMemoryParamChange(void *win, const brightonApp *app, int defaultPanel, int index, brightonEvent *event)
{
	int panel, device;

	if (!bjMemoryTarget(app, defaultPanel, index, event->value, &panel, &device))
	{
		return (0);
	}
	brightonParamChange((brightonWindow *) win, panel, device, event);
	return (1);
}

/*
 * G45 (S-V19): the slot of the last memory a panel loaded, for the editor's preset box to follow the panel's own
 * Load. The shims' loadMemory calls bjMemoryNoteLoad; bjMemoryLastLoad returns the slot (-1: none yet) and, in
 * *count, how many loads there were (so a reload of the same slot is seen too).
 */
static int bj_mem_last = -1, bj_mem_loads = 0;

void
bjMemoryNoteLoad(int slot)
{
	bj_mem_last = slot;
	bj_mem_loads++;
}

int
bjMemoryLastLoad(int *count)
{
	if (count != NULL)
	{
		*count = bj_mem_loads;
	}
	return bj_mem_last;
}
