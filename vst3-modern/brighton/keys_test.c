/*
 * Brisbane P4.5 (Plan), T-V27 (Tests), S-V15 (Spec): momentary mouse keyboard test.
 *
 * Native, no JUCE, no host. Creates the synth's Brighton window through the
 * porter's backend (bjCreate), finds the BRIGHTON_KEY_PANEL panel(s) and plays
 * the panel keyboard with injected mouse events, doing what the plugin editor
 * does around them (PluginEditor.cpp mouseDown/mouseDrag/mouseUp). Every
 * KEYON/KEYOFF the panel sends to the engine is counted. After each gesture no
 * note may be held; during a drag at most one.
 *
 * usage: <synth>_keys <bitmap root>
 *   env OLD=1: the porter's editor logic (re-press the first key on mouse-up)
 *   instead of the P4.5 one (bjReleaseKeys), to show the hanging notes.
 * exit: 0 pass, 1 setup error, 3 fail, 4 no key panel (test not applicable).
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "brighton.h"
#include "brightoninternals.h"

typedef void (*BjMidiFn)(int controller, int oper, int value);
void bjSetMidiCallback(BjMidiFn fn);
void bjInitSynth(void);
void *bjCreate(const char *bitmapRoot);
void bjDestroy(void *win);
void bjPump(void *win);
void bjMouse(void *win, int type, int x, int y, int button);
int bjKeyPanelAt(void *win, int x, int y);
int bjReleaseKeys(void *win, int keepActive);

#define KEYON  0xd00 /* BRISTOL_EVENT_KEYON */
#define KEYOFF 0xe00

static int held[256];
static int ons, offs;
static int oldMode;

static void
midi(int controller, int oper, int value)
{
	(void) oper;
	if (value < 0 || value > 255)
	{
		return;
	}
	if (controller == KEYON)
	{
		held[value]++;
		ons++;
	}
	else if (controller == KEYOFF)
	{
		if (held[value] > 0)
		{
			held[value]--;
		}
		offs++;
	}
}

static int
nheld(void)
{
	int n = 0;
	for (int i = 0; i < 256; i++)
	{
		n += held[i] > 0;
	}
	return n;
}

/* the editor's handlers, without JUCE */
static int pressWasKeyboard;
static int firstX, firstY;

static void
down(void *win, int x, int y)
{
	pressWasKeyboard = bjKeyPanelAt(win, x, y) != 0;
	firstX = x;
	firstY = y;
	bjMouse(win, 0, x, y, 1);
}

static int
drag(void *win, int x, int y)
{
	bjMouse(win, 2, x, y, 1);
	if (pressWasKeyboard && !oldMode)
	{
		bjReleaseKeys(win, 1);
	}
	return nheld();
}

static void
up(void *win, int x, int y)
{
	bjMouse(win, 1, x, y, 1);
	if (pressWasKeyboard)
	{
		if (oldMode)
		{
			bjMouse(win, 0, firstX, firstY, 1);
			bjMouse(win, 1, firstX, firstY, 1);
		}
		else
		{
			bjReleaseKeys(win, 0);
		}
	}
	pressWasKeyboard = 0;
}

/* window coordinates of the middle of device i in panel p */
static void
keyAt(brightonWindow *bwin, int p, int i, int *x, int *y)
{
	brightonIResource *panel = &bwin->app->resources[p];
	brightonILocations *l = &panel->devlocn[i];

	*x = panel->sx + (int) ((l->x + l->width / 2) * panel->sw / 1000);
	*y = panel->sy + (int) ((l->y + l->height / 2) * panel->sh / 1000);
}

static int fails;

static void
check(void *win, const char *what, int maxDuring, int during)
{
	int n = nheld();
	int bad = n != 0 || during > maxDuring;
	fprintf(stderr, "keys: %-34s on %3d off %3d held after %d, max during %d  %s\n", what, ons, offs, n, during,
		bad ? "FAIL" : "ok");
	fails += bad;
	/* start the next gesture clean, whatever happened */
	bjReleaseKeys(win, 0);
	memset(held, 0, sizeof(held));
	ons = offs = 0;
}

int
main(int argc, char **argv)
{
	const char *root = argc > 1 ? argv[1] : getenv("BRIGHTON");
	oldMode = getenv("OLD") != NULL && atoi(getenv("OLD")) != 0;

	if (root == NULL)
	{
		fprintf(stderr, "usage: %s <bitmap root>\n", argv[0]);
		return 2;
	}
	bjSetMidiCallback(midi);
	bjInitSynth();
	brightonWindow *bwin = bjCreate(root);
	if (bwin == NULL)
	{
		fprintf(stderr, "keys: bjCreate failed\n");
		return 1;
	}
	for (int i = 0; i < 20; i++)
	{
		bjPump(bwin);
	}
	memset(held, 0, sizeof(held));
	ons = offs = 0;

	int kp = -1;
	for (int p = 0; p < bwin->app->nresources && kp < 0; p++)
	{
		if (bwin->app->resources[p].flags & BRIGHTON_KEY_PANEL)
		{
			kp = p;
		}
	}
	if (kp < 0)
	{
		fprintf(stderr, "keys: no BRIGHTON_KEY_PANEL: not applicable\n");
		bjDestroy(bwin);
		return 4;
	}
	int nkeys = bwin->app->resources[kp].ndevices;
	int x0, y0, x1, y1, x;
	fprintf(stderr, "keys: panel %d, %d keys, %s editor logic\n", kp, nkeys, oldMode ? "OLD (porter)" : "P4.5");

	/* 1. click one key */
	keyAt(bwin, kp, 5, &x0, &y0);
	down(bwin, x0, y0);
	int during = nheld();
	up(bwin, x0, y0);
	check(bwin, "click", 1, during);

	/* 2. the same key twice */
	for (int r = 0; r < 2; r++)
	{
		down(bwin, x0, y0);
		up(bwin, x0, y0);
	}
	check(bwin, "click same key twice", 1, 0);

	/* 3. drag over the keys, along the lower (white key) edge, release on the last */
	keyAt(bwin, kp, 0, &x0, &y0);
	keyAt(bwin, kp, nkeys - 1, &x1, &y1);
	int yl = bwin->app->resources[kp].sy + bwin->app->resources[kp].sh * 95 / 100;
	int maxd = 0;
	down(bwin, x0, yl);
	for (x = x0; x <= x1; x += 2)
	{
		int d = drag(bwin, x, yl);
		maxd = d > maxd ? d : maxd;
	}
	up(bwin, x1, yl);
	check(bwin, "drag over all keys", 1, maxd);

	/* 4. drag off the keyboard (up into the panel above), release there */
	keyAt(bwin, kp, 2, &x0, &y0);
	maxd = 0;
	down(bwin, x0, yl);
	for (x = x0; x <= x0 + 60; x += 3)
	{
		int d = drag(bwin, x, yl);
		maxd = d > maxd ? d : maxd;
	}
	drag(bwin, x0 + 60, bwin->app->resources[kp].sy - 20);
	up(bwin, x0 + 60, bwin->app->resources[kp].sy - 20);
	check(bwin, "drag, release off the keyboard", 1, maxd);

	/* 5. drag back and forth over two keys */
	keyAt(bwin, kp, 3, &x0, &y0);
	keyAt(bwin, kp, 9, &x1, &y1);
	maxd = 0;
	down(bwin, x0, yl);
	for (int r = 0; r < 4; r++)
	{
		int d = drag(bwin, r % 2 ? x0 : x1, yl);
		maxd = d > maxd ? d : maxd;
	}
	up(bwin, x0, yl);
	check(bwin, "drag back and forth", 1, maxd);

	bjDestroy(bwin);
	fprintf(stderr, "keys: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 3 : 0;
}
