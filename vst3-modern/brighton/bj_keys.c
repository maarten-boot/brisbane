/*
 * Brisbane P4.5 (Plan), S-V15 (Spec): momentary mouse keyboard in the plugin editors.
 *
 * Brighton keyboard keys are plain buttons: a press toggles them and a release
 * is ignored, so a clicked key latches. In a BRIGHTON_KEY_PANEL, libbrighton
 * also presses each new key the pointer is dragged onto (brightonPanelMgt.c),
 * and the "release" it sends to the previous key is ignored too. The porter's
 * editors switched a key off by pressing the first key again on mouse-up; any
 * other key crossed during a drag stayed on: the MoogMinimoog hanging notes.
 *
 * bjReleaseKeys() switches off every key that is on in every key panel, through
 * the normal PARAMCHANGE path, so the panel callback sends KEYOFF to the engine
 * and the key is redrawn up. keepActive keeps the key under the pointer (drag).
 * bjKeyPanelAt() tells the editor whether a press landed in a key panel.
 * Native Bristol is unchanged: only the plugin editors call these.
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <string.h>

#include "brighton.h"
#include "brightoninternals.h"

int
bjKeyPanelAt(void *win, int x, int y)
{
	brightonWindow *bwin = (brightonWindow *) win;
	int p;

	if (bwin == NULL || bwin->app == NULL)
	{
		return 0;
	}
	for (p = 0; p < bwin->app->nresources; p++)
	{
		brightonIResource *panel = &bwin->app->resources[p];

		if ((panel->flags & BRIGHTON_KEY_PANEL) && (panel->flags & BRIGHTON_WITHDRAWN) == 0 && x >= panel->sx
			&& y >= panel->sy && x < panel->sx + panel->sw && y < panel->sy + panel->sh)
		{
			return 1;
		}
	}
	return 0;
}

int
bjReleaseKeys(void *win, int keepActive)
{
	brightonWindow *bwin = (brightonWindow *) win;
	int p, i, n = 0;

	if (bwin == NULL || bwin->app == NULL)
	{
		return 0;
	}
	for (p = 0; p < bwin->app->nresources; p++)
	{
		brightonIResource *panel = &bwin->app->resources[p];

		if ((panel->flags & BRIGHTON_KEY_PANEL) == 0 || panel->devlocn == NULL)
		{
			continue;
		}
		for (i = 0; i < panel->ndevices; i++)
		{
			brightonILocations *loc = &panel->devlocn[i];
			brightonEvent event;

			if (loc->type != 2 || loc->dev == NULL || loc->dev->value == 0.0f)
			{
				continue;
			}
			if (keepActive && loc == bwin->activedev)
			{
				continue;
			}
			memset(&event, 0, sizeof(event));
			event.type = BRIGHTON_PARAMCHANGE;
			event.value = loc->from;
			brightonParamChange(bwin, p, i, &event);
			n++;
		}
	}
	return n;
}
