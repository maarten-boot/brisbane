/*
 * Brisbane G29 (Plan), step 0: Brighton renders at the editor's size.
 *
 * Native, no JUCE, no host. Creates the synth's Brighton window through the
 * porter's backend (bjCreate), then for each scale resizes it (bjResize), times
 * the re-render and writes the framebuffer as <outdir>/render-<scale>.ppm. Then,
 * per scale, it presses a few rotary devices in the centre of Brighton's hit box (the press must select the device)
 * and drags them to the same relative
 * point (scaled offset): the value reached must be the same at every scale
 * (mouse coordinates follow the framebuffer size).
 *
 * usage: <synth>_render <bitmap root> <outdir> [scale...]   (default 1 1.5 2 3)
 *   env BRISBANE_AA as in BrightonBackend.c (antialias experiment); RENDER_V=1 prints click geometry.
 * exit: 0 pass, 1 setup error, 3 fail (resize refused, wrong size, click values differ).
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "brighton.h"
#include "brightoninternals.h"

typedef void (*BjMidiFn)(int controller, int oper, int value);
void bjSetMidiCallback(BjMidiFn fn);
void bjInitSynth(void);
void *bjCreate(const char *bitmapRoot);
void bjDestroy(void *win);
void bjPump(void *win);
void bjMouse(void *win, int type, int x, int y, int button);
int bjResize(void *win, int width, int height);
const uint32_t *bjFramebuffer(int *width, int *height);
brightonILocations *brightonDeviceLocator(brightonIResource *panel, int x, int y);
brightonIResource *brightonPanelLocator(brightonWindow *bwin, int x, int y);

static void
midi(int controller, int oper, int value)
{
	(void) controller;
	(void) oper;
	(void) value;
}

static double
now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static int
writePpm(const char *path)
{
	int w = 0, h = 0;
	const uint32_t *fb = bjFramebuffer(&w, &h);
	FILE *f = fopen(path, "wb");
	if (f == NULL || fb == NULL)
	{
		if (f)
		{
			fclose(f);
		}
		return -1;
	}
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (int i = 0; i < w * h; i++)
	{
		unsigned char px[3] = {(unsigned char) (fb[i] >> 16), (unsigned char) (fb[i] >> 8), (unsigned char) fb[i]};
		fwrite(px, 1, 3, f);
	}
	fclose(f);
	return 0;
}

#define MAXCLICK 6
static int clickPanel[MAXCLICK], clickDev[MAXCLICK], nclick;
static float value1[MAXCLICK];

static void
pickRotaries(brightonWindow *bwin)
{
	for (int p = 0; p < bwin->app->nresources && nclick < MAXCLICK; p++)
	{
		brightonIResource *r = &bwin->app->resources[p];
		if (r->devlocn == NULL || (r->flags & BRIGHTON_WITHDRAWN))
		{
			continue;
		}
		for (int i = 0; i < r->ndevices && nclick < MAXCLICK; i++)
		{
			brightonILocations *l = &r->devlocn[i];
			/* a rotary that a press in the middle of its hit box selects (not covered by another device) */
			if (l->type == 0 && l->dev != NULL && l->aw > 0 && l->ah > 0
				&& brightonDeviceLocator(r, l->ax + l->aw / 2, l->ay + l->ah / 2) == l)
			{
				clickPanel[nclick] = p;
				clickDev[nclick] = i;
				nclick++;
				i += 4; /* spread over the panel */
			}
		}
	}
}

/* every control's value (a resize must not change any: S-V22); returns the number that differ from snap */
#define MAXDEV 4096
static float snapValue[MAXDEV];
static int
devValues(brightonWindow *bwin, int store)
{
	int n = 0, diff = 0;
	for (int p = 0; p < bwin->app->nresources; p++)
	{
		brightonIResource *r = &bwin->app->resources[p];
		for (int i = 0; r->devlocn != NULL && i < r->ndevices && n < MAXDEV; i++, n++)
		{
			/* output-only devices (display, pic, vu, ledblock, led) are skipped: a flashing LED toggles its
			 * phase on every redraw */
			int t = r->devlocn[i].type;
			float v = r->devlocn[i].dev != NULL && t != 3 && t != 4 && t != 6 && t != 8 && t != 12
				? r->devlocn[i].dev->value
				: 0.0f;
			if (store)
			{
				snapValue[n] = v;
			}
			else if (v != snapValue[n] && !(v != v && snapValue[n] != snapValue[n]))
			{
				if (getenv("RENDER_V"))
				{
					fprintf(stderr, "render:   panel %d dev %d: %.4f -> %.4f\n", p, i, snapValue[n], v);
				}
				diff++;
			}
		}
	}
	return diff;
}

/* press on the device centre, drag right and a little up (Brighton rotaries follow the pointer's angle
 * around their centre), release; returns the value reached. Scale-invariant if the geometry scales. */
static float
clickValue(brightonWindow *bwin, int k, double scale, int *hit)
{
	brightonIResource *r = &bwin->app->resources[clickPanel[k]];
	brightonILocations *l = &r->devlocn[clickDev[k]];
	/* the centre of Brighton's hit box for the device (brightonDeviceLocator: panel-relative ax/ay/aw/ah) */
	int x = r->sx + l->ax + l->aw / 2;
	int y = r->sy + l->ay + l->ah / 2;
	int dx = (int) lround(20 * scale), dy = (int) lround(8 * scale);
	if (getenv("RENDER_V"))
	{
		fprintf(stderr, "render:   dev %d: click %d,%d dev x %d y %d w %d h %d panel sx %d sy %d sw %d sh %d\n",
			clickDev[k], x, y, l->dev->x, l->dev->y, l->dev->width, l->dev->height, r->sx, r->sy, r->sw, r->sh);
	}
	bjMouse(bwin, 0, x, y, 1);
	*hit = bwin->activedev == l;
	if (getenv("RENDER_V"))
	{
		brightonIResource *pr = brightonPanelLocator(bwin, x, y);
		fprintf(stderr,
			"render:   after press %.4f active %p locn %p; panel at point %ld (want %d), device %p, hit box %d,%d %dx%d\n",
			l->dev->value, (void *) bwin->activedev, (void *) l, pr ? (long) (pr - bwin->app->resources) : -1L,
			clickPanel[k], pr ? (void *) brightonDeviceLocator(pr, x - pr->sx, y - pr->sy) : NULL, l->ax, l->ay, l->aw,
			l->ah);
	}
	for (int s = 1; s <= 4; s++)
	{
		bjMouse(bwin, 2, x + dx * s / 4, y - dy * s / 4, 1);
		if (getenv("RENDER_V"))
		{
			fprintf(stderr, "render:   motion %d,%d -> %.4f\n", x + dx * s / 4, y - dy * s / 4, l->dev->value);
		}
	}
	bjMouse(bwin, 1, x + dx, y - dy, 1);
	return l->dev->value;
}

int
main(int argc, char **argv)
{
	static const double defScales[] = {1.0, 1.5, 2.0, 3.0};
	double scales[16];
	int nscales = 0, fails = 0, w0 = 0, h0 = 0;
	char path[4096];
	brightonWindow *bwin;

	if (argc < 3)
	{
		fprintf(stderr, "usage: %s <bitmap root> <outdir> [scale...]\n", argv[0]);
		return 1;
	}
	for (int i = 3; i < argc && nscales < 16; i++)
	{
		scales[nscales++] = atof(argv[i]);
	}
	if (nscales == 0)
	{
		memcpy(scales, defScales, sizeof(defScales));
		nscales = 4;
	}
	bjSetMidiCallback(midi);
	bjInitSynth();
	double t = now();
	if ((bwin = (brightonWindow *) bjCreate(argv[1])) == NULL)
	{
		fprintf(stderr, "render: bjCreate failed\n");
		return 1;
	}
	bjFramebuffer(&w0, &h0);
	fprintf(stderr, "render: native %dx%d, create %.0f ms, aa %s\n", w0, h0, (now() - t) * 1000,
		getenv("BRISBANE_AA") ? getenv("BRISBANE_AA") : "-");
	pickRotaries(bwin);
	devValues(bwin, 1);

	/* pass 1: renders (before any click changes the panel) */
	for (int si = 0; si < nscales; si++)
	{
		double s = scales[si];
		int w = (int) lround(w0 * s), h = (int) lround(h0 * s), fw = 0, fh = 0;
		t = now();
		if (bjResize(bwin, w, h) != 0)
		{
			fprintf(stderr, "render: scale %.2f: bjResize refused  FAIL\n", s);
			fails++;
			continue;
		}
		double ms = (now() - t) * 1000;
		bjFramebuffer(&fw, &fh);
		int sizeOk = fw == w && fh == h && bwin->width == w && bwin->height == h;
		snprintf(path, sizeof(path), "%s/render-%.2f.ppm", argv[2], s);
		writePpm(path);
		int changed = devValues(bwin, 0);
		fprintf(stderr, "render: scale %.2f: %dx%d (brighton %dx%d) %.0f ms, values changed %d  %s\n", s, fw, fh,
			bwin->width, bwin->height, ms, changed, sizeOk && changed == 0 ? "ok" : "FAIL");
		fails += !sizeOk || changed != 0;
	}
	/* pass 2: the same gesture at every scale must reach the same value */
	for (int si = 0; si < nscales; si++)
	{
		double s = scales[si];
		bjResize(bwin, (int) lround(w0 * s), (int) lround(h0 * s));
		for (int k = 0; k < nclick; k++)
		{
			int hit = 0;
			float v = clickValue(bwin, k, s, &hit);
			if (si == 0)
			{
				value1[k] = v;
			}
			int ok = hit && fabsf(v - value1[k]) <= 0.03f;
			fprintf(stderr, "render: scale %.2f click panel %d dev %2d: value %.4f%s  %s\n", s, clickPanel[k],
				clickDev[k], v, hit ? "" : " (press missed the device)", ok ? "ok" : "FAIL");
			fails += !ok;
		}
	}
	bjDestroy(bwin);
	fprintf(stderr, "render: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 3 : 0;
}
