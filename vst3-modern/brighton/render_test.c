/*
 * Brisbane G29 (Plan), step 0: Brighton renders at the editor's size.
 *
 * Native, no JUCE, no host. Creates the synth's Brighton window through the
 * porter's backend (bjCreate), then for each scale resizes it (bjResize), times
 * the re-render and writes the framebuffer as <outdir>/render-<scale>.ppm. Then,
 * per scale, it drags a few rotary devices from their centre to the same relative
 * point (scaled offset): the value reached must be the same at every scale
 * (mouse coordinates follow the framebuffer size).
 *
 * usage: <synth>_render <bitmap root> <outdir> [scale...]   (default 1 1.5 2 3)
 *   env BRISBANE_AA as in BrightonBackend.c (antialias experiment).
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
			if (l->type == 0 && l->dev != NULL && l->width > 0 && l->height > 0)
			{
				clickPanel[nclick] = p;
				clickDev[nclick] = i;
				nclick++;
				i += 4; /* spread over the panel */
			}
		}
	}
}

/* press on the device centre, drag right and a little up (Brighton rotaries follow the pointer's angle
 * around their centre), release; returns the value reached. Scale-invariant if the geometry scales. */
static float
clickValue(brightonWindow *bwin, int k, double scale)
{
	brightonIResource *r = &bwin->app->resources[clickPanel[k]];
	brightonILocations *l = &r->devlocn[clickDev[k]];
	int x = r->sx + (int) ((l->x + l->width / 2) * r->sw / 1000);
	int y = r->sy + (int) ((l->y + l->height / 2) * r->sh / 1000);
	int dx = (int) lround(20 * scale), dy = (int) lround(8 * scale);
	bjMouse(bwin, 0, x, y, 1);
	for (int s = 1; s <= 4; s++)
	{
		bjMouse(bwin, 2, x + dx * s / 4, y - dy * s / 4, 1);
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
		fprintf(stderr, "render: scale %.2f: %dx%d (brighton %dx%d) %.0f ms  %s\n", s, fw, fh, bwin->width,
			bwin->height, ms, sizeOk ? "ok" : "FAIL");
		fails += !sizeOk;
	}
	/* pass 2: the same gesture at every scale must reach the same value */
	for (int si = 0; si < nscales; si++)
	{
		double s = scales[si];
		bjResize(bwin, (int) lround(w0 * s), (int) lround(h0 * s));
		for (int k = 0; k < nclick; k++)
		{
			float v = clickValue(bwin, k, s);
			if (si == 0)
			{
				value1[k] = v;
			}
			int ok = fabsf(v - value1[k]) <= 0.03f;
			fprintf(stderr, "render: scale %.2f click panel %d dev %2d: value %.4f  %s\n", s, clickPanel[k],
				clickDev[k], v, ok ? "ok" : "FAIL");
			fails += !ok;
		}
	}
	bjDestroy(bwin);
	fprintf(stderr, "render: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 3 : 0;
}
