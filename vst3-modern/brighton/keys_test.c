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
 * G27: synths without a key panel (the other editors) are tested too when the
 * synth has a Source/BjKeyRegion.h (the editor's keyboard area): their editors
 * re-press the first key on mouse-up (Brighton keys toggle). Keyboard panels =
 * panels whose devices are all keys (newkeys/ or keys/ bitmaps). Every key is clicked,
 * then the drag gestures run; after each, no note may be held and no key drawn
 * down. Without a keyboard panel the area's centre is clicked (Arp2600 and
 * EmsSynthiAks: one key button).
 *
 * usage: <synth>_keys <bitmap root>
 *   env OLD=1: the porter's editor logic (re-press the first key on mouse-up)
 *   instead of the P4.5 one (bjReleaseKeys), to show the hanging notes; for
 *   the re-press editors (G27): no re-press, to show that the test sees latching.
 *   env LIST=1: list the panels and exit.
 * exit: 0 pass, 1 setup error, 3 fail, 4 no key panel (test not applicable).
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "brighton.h"
#include "brightoninternals.h"

#if defined(__has_include)
#if __has_include("BjKeyRegion.h")
#include "BjKeyRegion.h" /* G27: the editor's keyboard area */
#define HAVE_KEY_REGION 1
#endif
#endif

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

/* per channel: the shims pass the channel as controller bits 16+ (Vox300 upper manual: chan + 1) */
#define NHELD (16 * 256)
static int held[NHELD];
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
	int h = ((controller >> 16) & 15) * 256 + value;
	if ((controller & 0xffff) == KEYON)
	{
		held[h]++;
		ons++;
	}
	else if ((controller & 0xffff) == KEYOFF)
	{
		if (held[h] > 0)
		{
			held[h]--;
		}
		offs++;
	}
}

static int
nheld(void)
{
	int n = 0;
	for (int i = 0; i < NHELD; i++)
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

#ifdef HAVE_KEY_REGION
/* G27: editors that re-press the first key on mouse-up (PluginEditor.cpp) */
#define MAXKP 8
static int kps[MAXKP], nkp;
/* 0: the key sent no note when clicked (HammondB3 preset keys: they latch, as in Bristol) */
static unsigned char noteKey[MAXKP][128];

static int
isKeyboardPanel(brightonIResource *r)
{
	if (r->ndevices < 12 || r->devlocn == NULL || (r->flags & BRIGHTON_WITHDRAWN))
	{
		return 0;
	}
	for (int i = 0; i < r->ndevices; i++)
	{
		brightonILocations *l = &r->devlocn[i];
		if (l->type != 2 || l->image == NULL || l->image->name == NULL || strstr(l->image->name, "keys/") == NULL)
		{
			return 0;
		}
	}
	return 1;
}

/* keys drawn down on the keyboard panels; release != 0: switch them off */
static int
keysDown(brightonWindow *bwin, int release)
{
	int n = 0;
	for (int k = 0; k < nkp; k++)
	{
		brightonIResource *r = &bwin->app->resources[kps[k]];
		for (int i = 0; i < r->ndevices; i++)
		{
			brightonILocations *l = &r->devlocn[i];
			if (l->dev == NULL || l->dev->value == 0.0f || (i < 128 && !noteKey[k][i]))
			{
				continue;
			}
			n++;
			if (release)
			{
				brightonEvent ev;
				memset(&ev, 0, sizeof(ev));
				ev.type = BRIGHTON_PARAMCHANGE;
				ev.value = l->from;
				brightonParamChange(bwin, kps[k], i, &ev);
			}
		}
	}
	return n;
}

static void
rdown(void *win, int x, int y)
{
	pressWasKeyboard = bjKeyboardArea(x, y) != 0;
	firstX = x;
	firstY = y;
	bjMouse(win, 0, x, y, 1);
}

static int
rdrag(void *win, int x, int y)
{
	bjMouse(win, 2, x, y, 1);
	return nheld();
}

static void
rup(void *win, int x, int y)
{
	bjMouse(win, 1, x, y, 1);
	if (pressWasKeyboard && !oldMode)
	{
		bjMouse(win, 0, firstX, firstY, 1);
		bjMouse(win, 1, firstX, firstY, 1);
	}
	pressWasKeyboard = 0;
}

/* quiet: print only a failure */
static int
rcheck(brightonWindow *bwin, const char *what, int minDuring, int maxDuring, int during, int quiet)
{
	int n = nheld(), d = keysDown(bwin, 0);
	int bad = n != 0 || d != 0 || during > maxDuring || during < minDuring;
	if (bad || !quiet)
	{
		fprintf(stderr, "keys: %-40s on %3d off %3d held after %d, keys down %d, max during %d  %s\n", what, ons, offs,
			n, d, during, bad ? "FAIL" : "ok");
	}
	fails += bad;
	keysDown(bwin, 1);
	memset(held, 0, sizeof(held));
	ons = offs = 0;
	return bad;
}

/* key i of panel p: middle, 85 % down (white keys: below the black ones) */
static void
keyPoint(brightonWindow *bwin, int p, int i, int *x, int *y)
{
	brightonIResource *panel = &bwin->app->resources[p];
	brightonILocations *l = &panel->devlocn[i];

	*x = panel->sx + (int) ((l->x + l->width / 2) * panel->sw / 1000);
	*y = panel->sy + (int) ((l->y + l->height * 0.85f) * panel->sh / 1000);
}

static int
repressTest(brightonWindow *bwin)
{
	char what[64];
	int x, y, x0, y0, x1, y1;

	nkp = 0;
	for (int p = 0; p < bwin->app->nresources && nkp < MAXKP; p++)
	{
		if (isKeyboardPanel(&bwin->app->resources[p]))
		{
			kps[nkp++] = p;
		}
	}
	if (nkp == 0)
	{
		/* one key button inside the area (Arp2600, EmsSynthiAks): click the area's centre */
		int ax0 = 1 << 30, ay0 = 1 << 30, ax1 = -1, ay1 = -1;
		for (y = 0; y < 2000; y++)
		{
			for (x = 0; x < 2000; x++)
			{
				if (bjKeyboardArea(x, y))
				{
					ax0 = x < ax0 ? x : ax0;
					ay0 = y < ay0 ? y : ay0;
					ax1 = x > ax1 ? x : ax1;
					ay1 = y > ay1 ? y : ay1;
				}
			}
		}
		if (ax1 < 0)
		{
			fprintf(stderr, "keys: no keyboard panel, empty keyboard area: not applicable\n");
			return 4;
		}
		fprintf(stderr, "keys: no keyboard panel; key area %d,%d..%d,%d, re-press editor logic%s\n", ax0, ay0, ax1, ay1,
			oldMode ? " OFF (OLD)" : "");
		x = (ax0 + ax1) / 2;
		y = (ay0 + ay1) / 2;
		for (int r = 0; r < 2; r++)
		{
			rdown(bwin, x, y);
			int during = nheld();
			int on = ons;
			rup(bwin, x, y);
			/* held notes only: the button is no keyboard panel key */
			int n = nheld();
			fprintf(stderr, "keys: click key area #%d: on %d off %d, held during %d after %d  %s\n", r + 1, on, offs,
				during, n, n ? "FAIL" : "ok");
			fails += n != 0;
			memset(held, 0, sizeof(held));
			ons = offs = 0;
		}
		return -1;
	}
	for (int k = 0; k < nkp; k++)
	{
		brightonIResource *r = &bwin->app->resources[kps[k]];
		int p = kps[k], silent = 0, bad = 0, outside = 0, fk = -1, lk = -1, yl = r->sy;
		memset(noteKey[k], 1, sizeof(noteKey[k]));
		fprintf(stderr, "keys: keyboard panel %d at %d,%d %dx%d, %d keys, re-press editor logic%s\n", p, r->sx, r->sy,
			r->sw, r->sh, r->ndevices, oldMode ? " OFF (OLD)" : "");

		/* 1. click every key */
		for (int i = 0; i < r->ndevices; i++)
		{
			keyPoint(bwin, p, i, &x0, &y0);
			outside += bjKeyboardArea(x0, y0) == 0;
			rdown(bwin, x0, y0);
			int during = nheld();
			int note = ons > 0;
			silent += !note;
			rup(bwin, x0, y0);
			if (i < 128)
			{
				noteKey[k][i] = (unsigned char) note;
			}
			snprintf(what, sizeof(what), "click key %d (%d,%d)%s", i, x0, y0, bjKeyboardArea(x0, y0) ? "" : " OUTSIDE");
			bad += rcheck(bwin, what, 0, 1, during, 1);
			if (note)
			{
				fk = fk < 0 ? i : fk;
				lk = i;
				yl = y0 > yl ? y0 : yl; /* white keys' lower part */
			}
		}
		fprintf(stderr, "keys: %-40s %d keys, %d outside the area, %d without note, %d failed  %s\n", "click every key",
			r->ndevices, outside, silent, bad, bad || fk < 0 ? "FAIL" : "ok");
		if (fk < 0)
		{
			fails++;
			continue;
		}
		/* drags run along the white keys' lower part: start on white note keys (full height) */
		float hmax = 0;
		for (int i = 0; i < r->ndevices; i++)
		{
			hmax = r->devlocn[i].height > hmax ? r->devlocn[i].height : hmax;
		}
		int white[128], nw = 0;
		for (int i = fk; i <= lk && nw < 128; i++)
		{
			if (i < 128 && noteKey[k][i] && r->devlocn[i].height >= hmax * 0.9f)
			{
				white[nw++] = i;
			}
		}
		if (nw == 0)
		{
			white[nw++] = fk;
		}
		int ka = white[nw > 3 ? 3 : nw - 1], kb = white[nw > 1 ? 1 : 0], kc = white[nw > 5 ? 5 : nw - 1];
		fk = white[0];
		lk = white[nw - 1];

		/* 2. the same key twice */
		keyPoint(bwin, p, ka, &x0, &y0);
		int maxd = 0;
		for (int n = 0; n < 2; n++)
		{
			rdown(bwin, x0, y0);
			int d = nheld();
			maxd = d > maxd ? d : maxd;
			rup(bwin, x0, y0);
		}
		rcheck(bwin, "click same key twice", 1, 1, maxd, 0);

		/* 3. drag over all keys along the white keys' lower edge, release on the last */
		keyPoint(bwin, p, fk, &x0, &y0);
		keyPoint(bwin, p, lk, &x1, &y1);
		maxd = 0;
		rdown(bwin, x0, yl);
		maxd = nheld();
		for (x = x0; x <= x1; x += 2)
		{
			int d = rdrag(bwin, x, yl);
			maxd = d > maxd ? d : maxd;
		}
		rup(bwin, x1, yl);
		rcheck(bwin, "drag over all keys", 1, 1, maxd, 0);

		/* 4. drag off the keyboard (up into the panel above), release there */
		keyPoint(bwin, p, kb, &x0, &y0);
		rdown(bwin, x0, yl);
		maxd = nheld();
		for (x = x0; x <= x0 + 60; x += 3)
		{
			int d = rdrag(bwin, x, yl);
			maxd = d > maxd ? d : maxd;
		}
		rdrag(bwin, x0 + 60, r->sy - 20);
		rup(bwin, x0 + 60, r->sy - 20);
		rcheck(bwin, "drag, release off the keyboard", 1, 1, maxd, 0);

		/* 5. drag back and forth over two keys */
		keyPoint(bwin, p, kb, &x0, &y0);
		keyPoint(bwin, p, kc, &x1, &y1);
		rdown(bwin, x0, yl);
		maxd = nheld();
		for (int n = 0; n < 4; n++)
		{
			int d = rdrag(bwin, n % 2 ? x0 : x1, yl);
			maxd = d > maxd ? d : maxd;
		}
		rup(bwin, x0, yl);
		rcheck(bwin, "drag back and forth", 1, 1, maxd, 0);
	}
	return -1;
}
#endif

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

	if (getenv("LIST") != NULL)
	{
		for (int p = 0; p < bwin->app->nresources; p++)
		{
			brightonIResource *r = &bwin->app->resources[p];
			int n2 = 0, nk = 0;
			const char *img = "-";
			for (int i = 0; i < r->ndevices; i++)
			{
				brightonILocations *l = &r->devlocn[i];
				n2 += l->type == 2;
				if (l->image != NULL && l->image->name != NULL)
				{
					nk += strstr(l->image->name, "keys") != NULL;
					if (i == 0)
					{
						img = l->image->name;
					}
				}
			}
			fprintf(stderr, "list: panel %d flags %08x at %d,%d %dx%d devices %d type2 %d keyimg %d first %s\n", p,
				r->flags, r->sx, r->sy, r->sw, r->sh, r->ndevices, n2, nk, img);
		}
		bjDestroy(bwin);
		return 0;
	}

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
#ifdef HAVE_KEY_REGION
		int rc = repressTest(bwin);
		bjDestroy(bwin);
		if (rc >= 0)
		{
			return rc;
		}
		fprintf(stderr, "keys: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
		return fails ? 3 : 0;
#else
		fprintf(stderr, "keys: no BRIGHTON_KEY_PANEL: not applicable\n");
		bjDestroy(bwin);
		return 4;
#endif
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
