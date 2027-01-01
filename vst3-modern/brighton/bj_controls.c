/*
 * Brisbane G43 (Plan), S-V26 (Spec): the controls of every Brighton panel as shapes; see shim/bj_controls.h.
 *
 * bjDrawnType() decides per device, from its type, flags and Bristol bitmap name, whether the editor
 * draws it; libbrighton's display routines then leave its bitmap out (brightonRotary.c, brightonScale.c,
 * brightonButton.c, brightonHButton.c, brightonModWheel.c) and brightonRenderShadow() draws no shadows.
 * bjFlatControls() walks the live panels for the editor. Native Bristol does not use this file.
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <math.h>
#include <string.h>

#include "brighton.h"
#include "brightoninternals.h"
#include "bj_controls.h"

int bjFlat = 1;

/* the file part of a bitmap path: "bitmaps/buttons/presson.xpm" -> "presson.xpm" */
static const char *
bjBase(const brightonBitmap *b)
{
	const char *s;

	if (b == NULL || b->name == NULL)
	{
		return NULL;
	}
	s = strrchr(b->name, '/');
	return s != NULL ? s + 1 : b->name;
}

static int
bjIn(const brightonBitmap *b, const char *dir)
{
	return b != NULL && b->name != NULL && strstr(b->name, dir) != NULL;
}

static int
bjStarts(const char *s, const char *prefix)
{
	return s != NULL && strncmp(s, prefix, strlen(prefix)) == 0;
}

/* user 2026-12-28: only the known button families become shapes; patch jacks, digits, pictures stay bitmaps */
static int
bjPlainButton(const brightonBitmap *b)
{
	static const char *const families[] = {"press", "touch", "klunk", "rocker", "sidb", "green.", "blue.",
		/* user 2026-12-29: the Jupiter buttons too (also Juno, Polysix, Poly-800) */
		"jb", "sw1.", "sw2."};
	const char *s = bjBase(b);
	unsigned int i;

	if (s == NULL || !bjIn(b, "buttons/"))
	{
		return 0;
	}
	for (i = 0; i < sizeof(families) / sizeof(families[0]); i++)
	{
		if (bjStarts(s, families[i]))
		{
			return 1;
		}
	}
	return 0;
}

int
bjDrawnType(const brightonDevice *dev)
{
	const brightonIResource *panel;
	unsigned int flags;

	if (!bjFlat || dev == NULL || dev->bwin == NULL || dev->bwin->app == NULL)
	{
		return -1;
	}
	panel = &dev->bwin->app->resources[dev->panel];
	if (panel->devlocn == NULL)
	{
		return -1;
	}
	flags = panel->devlocn[dev->index].flags;
	switch (dev->device)
	{
		case BRIGHTON_ROTARY:
			return bjIn(dev->image, "knobs/") ? BJ_CTL_KNOB : -1;
		case BRIGHTON_SCALE:
			/* drawbars (HSCALE) keep their bitmaps */
			/* SID (G42 onto G43): its fader caps are buttons/polywhiteV (Poly-800 uses that bitmap on buttons only) */
			return (flags & BRIGHTON_HSCALE) == 0
					&& (bjIn(dev->image, "knobs/") || bjIn(dev->image, "buttons/polywhiteV"))
				? BJ_CTL_FADER
				: -1;
		case BRIGHTON_LEVER:
			/* user 2026-12-29: levers too (CS-80) */
			return bjIn(dev->image, "knobs/") ? BJ_CTL_LEVER : -1;
		case BRIGHTON_MODWHEEL:
			return BJ_CTL_WHEEL;
		case BRIGHTON_BUTTON:
		case BRIGHTON_HBUTTON:
			if (flags & BRIGHTON_FIVEWAY)
			{
				return -1; /* Synthi AKS pins: Bristol's bitmaps (user 2026-12-29) */
			}
			if (flags & BRIGHTON_THREEWAY)
			{
				/* brightonButton.c: only BRIGHTON_BUTTON knows three positions (user 2026-12-29) */
				return dev->device == BRIGHTON_BUTTON ? BJ_CTL_SWITCH3 : -1;
			}
			if (bjIn(dev->image, "newkeys/"))
			{
				const char *s = bjBase(dev->image);

				return bjStarts(s, "White") ? BJ_CTL_WHITE_KEY : bjStarts(s, "Black") ? BJ_CTL_BLACK_KEY : -1;
			}
			return bjPlainButton(dev->image) && (dev->image2 == NULL || bjPlainButton(dev->image2)) ? BJ_CTL_BUTTON
																									: -1;
		default:
			return -1;
	}
}

/* the average colour of a bitmap's opaque pixels within a centred box (fraction of its size); 0 = none */
static unsigned int
bjAverage(const brightonWindow *bwin, const brightonBitmap *b, float part)
{
	static struct
	{
		const brightonBitmap *b;
		unsigned int colour;
	} cache[128];
	static int next;
	const brightonPalette *palette = bwin->display != NULL ? bwin->display->palette : NULL;
	double r = 0, g = 0, bl = 0;
	int n = 0, x, y, i, x0, x1, y0, y1;
	unsigned int c;

	if (b == NULL || b->pixels == NULL || palette == NULL || b->width <= 0 || b->height <= 0)
	{
		return 0;
	}
	for (i = 0; i < 128; i++)
	{
		if (cache[i].b == b)
		{
			return cache[i].colour;
		}
	}
	x0 = (int) (b->width * (1.0f - part) / 2);
	x1 = b->width - x0;
	y0 = (int) (b->height * (1.0f - part) / 2);
	y1 = b->height - y0;
	for (y = y0; y < y1; y++)
	{
		for (x = x0; x < x1; x++)
		{
			const int p = x + y * b->width;

			if (!isblue(p, palette, b->pixels))
			{
				r += palette[b->pixels[p]].red;
				g += palette[b->pixels[p]].green;
				bl += palette[b->pixels[p]].blue;
				n++;
			}
		}
	}
	c = n == 0 ? 0
			   : 0xff000000u | ((unsigned int) (r / n / 257) << 16) | ((unsigned int) (g / n / 257) << 8)
			| (unsigned int) (bl / n / 257);
	cache[next].b = b;
	cache[next].colour = c;
	next = (next + 1) % 128;
	return c;
}

/* the pointer's angle, radians clockwise from up, as displayrotary() turns Bristol's knob */
static float
bjKnobAngle(const brightonDevice *dev, unsigned int flags)
{
	const float v = dev->value < 0 ? 0 : dev->value > 1 ? 1 : dev->value;

	return (flags & BRIGHTON_STEPPED) ? (2 * v - 1) * (float) M_PI / 3 : (2 * v - 1) * 7 * (float) M_PI / 8;
}

static int
bjAdd(const brightonWindow *bwin, const brightonIResource *panel, const brightonDevice *dev, int type, BjFlatControl *c)
{
	const float W = (float) bwin->width, H = (float) bwin->height;
	const unsigned int flags = panel->devlocn[dev->index].flags;

	c->type = type;
	c->x = (dev->x + panel->sx) / W;
	c->y = (dev->y + panel->sy) / H;
	c->w = dev->width / W;
	c->h = dev->height / H;
	c->horizontal = 0;
	c->image = dev->image != NULL && dev->image->name != NULL ? dev->image->name : "";
	c->colour = 0;
	c->body = 0;
	switch (type)
	{
		case BJ_CTL_KNOB:
			c->value = bjKnobAngle(dev, flags);
			c->colour = bjAverage(bwin, dev->image, 0.4f);
			break;
		case BJ_CTL_FADER:
		case BJ_CTL_LEVER:
			/* brightonScale.c, brightonLever.c: VERTICAL names the cap, which then moves left-right; value 0 is top or left */
			c->horizontal = (flags & BRIGHTON_VERTICAL) != 0;
			c->value = c->horizontal ? dev->value : 1.0f - dev->value;
			c->colour = bjAverage(bwin, dev->image, 0.6f);
			break;
		case BJ_CTL_WHEEL:
			c->value = 1.0f - dev->value;
			break;
		case BJ_CTL_SWITCH3:
			/* brightonButton.c: value 2 shows image (sw5, bat at the top/left of the long side), 1 image2 (middle),
			 * 0 imagec (bottom/right); VERTICAL turns the bitmap, which keeps top -> left */
			c->horizontal = dev->width > dev->height;
			c->value = dev->value > 1.5f ? 0.0f : dev->value > 0.5f ? 0.5f : 1.0f;
			break;
		case BJ_CTL_WHITE_KEY:
			/* Bristol's hit area leaves out the part between the black keys: the whole panel height */
			c->y = (float) panel->sy / H;
			c->h = (float) panel->sh / H;
			c->value = dev->value != 0;
			break;
		default:
			c->value = dev->value != 0;
			c->colour = bjAverage(bwin, dev->image2 != NULL ? dev->image2 : dev->image, 0.5f);
			if (dev->image2 != NULL && dev->image2->name != NULL)
			{
				c->image = dev->image2->name;
			}
			if (bjStarts(bjBase(dev->image), "jb"))
			{
				c->body = bjAverage(bwin, dev->image, 0.9f);
				c->colour = 0xffff2a1au; /* the lit bitmap's average is mostly body: its red LED */
			}
			else if (bjStarts(bjBase(dev->image), "press"))
			{
				/* presson.xpm: a red LED in a dark frame, its average a dark red (J8 VCO buttons looked dead) */
				c->colour = 0xfff01818u;
			}
			else if (bjStarts(bjBase(dev->image), "sidb"))
			{
				/* SID (G42): the lit bitmaps are pale photos; their lamps red, green for sidbongreen */
				c->colour = strstr(c->image, "green") != NULL ? 0xff10c020u : 0xfff01818u;
			}
			break;
	}
	return 1;
}

int
bjFlatControls(void *win, BjFlatControl *out, int max)
{
	const brightonWindow *bwin = (const brightonWindow *) win;
	int p, j, pass, n = 0;

	if (bwin == NULL || bwin->app == NULL || bwin->width == 0 || bwin->height == 0 || !bjFlat)
	{
		return 0;
	}
	/* black keys after the white ones, which are drawn at full height */
	for (pass = 0; pass < 2; pass++)
	{
		for (p = 0; p < bwin->app->nresources; p++)
		{
			const brightonIResource *panel = &bwin->app->resources[p];

			if ((panel->flags & BRIGHTON_WITHDRAWN) || panel->devlocn == NULL)
			{
				continue;
			}
			for (j = 0; j < panel->ndevices && n < max; j++)
			{
				const brightonDevice *dev = panel->devlocn[j].dev;
				int type;

				if (dev == NULL || (panel->devlocn[j].flags & BRIGHTON_WITHDRAWN) || (type = bjDrawnType(dev)) < 0
					|| (type == BJ_CTL_BLACK_KEY) != (pass == 1))
				{
					continue;
				}
				n += bjAdd(bwin, panel, dev, type, &out[n]);
			}
		}
	}
	return n;
}

int
bjAppIsSwitch(const void *app, int panel, int device)
{
	const brightonApp *a = (const brightonApp *) app;
	const brightonLocations *l;

	if (a == NULL || panel < 0 || panel >= a->nresources || device < 0 || device >= a->resources[panel].ndevices
		|| a->resources[panel].devlocn == NULL)
	{
		return 0;
	}
	l = &a->resources[panel].devlocn[device];
	if (l->device != BRIGHTON_BUTTON && l->device != BRIGHTON_HBUTTON)
	{
		return 0;
	}
	if (l->flags & (BRIGHTON_THREEWAY | BRIGHTON_FIVEWAY | BRIGHTON_WITHDRAWN))
	{
		return 0;
	}
	if (l->image != NULL && strstr(l->image, "keys/") != NULL)
	{
		return 0;
	}
	return l->from == 0.0f && l->to == 1.0f;
}
