/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBackend.c — JUCE platform backend for Brighton.
 *
 * This replaces libbrightonX11 (bDisplay.c, bWindow.c, bRender.c,
 * bColor.c, bEvent.c, bRoutines.c) with the same B* function interface
 * libbrighton calls. No Brighton device/panel/rendering logic lives here:
 * libbrighton renders palette-indexed bitmaps exactly as it does under
 * X11, and BDrawArea() below is the equivalent of the X11 BDrawImage()
 * pixel loop (including its pure-blue = transparent rule), writing into
 * an ARGB framebuffer the JUCE editor paints. BNextEvent() returns
 * mouse events injected by the editor, translated to the same
 * type/command pairs libbrightonX11/bEvent.c produces from XEvents.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "brightoninternals.h"
#include "brightonX11.h"
#include "BrightonBridge.h"

/* ------------------------------------------------------------------ */
/* Framebuffer + event queue (single Brighton window, see bridge doc)  */
/* ------------------------------------------------------------------ */

/* Brisbane G29: the framebuffer follows the Brighton window size (bjResize), so Brighton renders at the
 * editor's pixel size instead of the editor upscaling a BJ_WIDTH x BJ_HEIGHT image. */
static uint32_t *bj_fb = 0;
static int bj_fbw = 0, bj_fbh = 0;
static int bj_dirty = 1;

static int
bjFbAlloc(int w, int h)
{
	uint32_t *fb;
	if (w < 1 || h < 1)
	{
		return -1;
	}
	if (bj_fb && w == bj_fbw && h == bj_fbh)
	{
		return 0;
	}
	fb = (uint32_t *) calloc((size_t) w * (size_t) h, sizeof(uint32_t));
	if (fb == NULL)
	{
		return -1;
	}
	free(bj_fb);
	bj_fb = fb;
	bj_fbw = w;
	bj_fbh = h;
	bj_dirty = 1;
	return 0;
}

const uint32_t *
bjFramebuffer(int *width, int *height)
{
	if (bj_fb == NULL)
	{
		bjFbAlloc(BJ_WIDTH, BJ_HEIGHT);
	}
	if (width)
	{
		*width = bj_fbw;
	}
	if (height)
	{
		*height = bj_fbh;
	}
	return bj_fb;
}
int
bjFramebufferDirty(void)
{
	return bj_dirty;
}
void
bjFramebufferClearDirty(void)
{
	bj_dirty = 0;
}

#define BJ_QUEUE_SIZE 256
static brightonEvent bj_queue[BJ_QUEUE_SIZE];
static int bj_qhead = 0, bj_qtail = 0;

static void
bjQueueEvent(int type, int command, int x, int y, int w, int h, int key)
{
	int next = (bj_qtail + 1) % BJ_QUEUE_SIZE;
	brightonEvent *e;
	if (next == bj_qhead)
	{
		return; /* full: drop (motion floods) */
	}
	e = &bj_queue[bj_qtail];
	memset(e, 0, sizeof(*e));
	e->type = type;
	e->command = command;
	e->wid = 1; /* matches bwin->win set in BOpenWindow */
	e->x = x;
	e->y = y;
	e->w = w;
	e->h = h;
	e->key = key;
	bj_qtail = next;
}

/* X11 event type numbers, as libbrightonX11/bEvent.c reports them and
 * brightonInitDefHandlers() indexes callbacks by them. */
#define BJ_X_KEYPRESS      2
#define BJ_X_KEYRELEASE    3
#define BJ_X_BUTTONPRESS   4
#define BJ_X_BUTTONRELEASE 5
#define BJ_X_MOTION        6
#define BJ_X_EXPOSE        12
#define BJ_X_CONFIGURE     22

void
bjMouse(void *win, int type, int x, int y, int button)
{
	(void) win;
	/* Programmer displays (devices 96/97, x 301..394,
	 * y 38..64 in window pixels): alpha displays never
	 * call back on clicks, so Bristol's memory up/down
	 * dispatch (controllers 3/4) is unreachable. Finished
	 * here: upper display press scans up, lower down.
	 * G29: the rectangle is in native pixels; x/y are in the
	 * current framebuffer's. */
	int nx = bj_fbw > 0 ? x * BJ_WIDTH / bj_fbw : x;
	int ny = bj_fbh > 0 ? y * BJ_HEIGHT / bj_fbh : y;
	if (type == 0 && nx >= 301 && nx <= 394 && ny >= 38 && ny <= 64)
	{
		bjMemoryScan(ny <= 51 ? 1 : -1);
		bjPollMemParams();
		return;
	}
	if (type == 0)
	{
		bjQueueEvent(BJ_X_BUTTONPRESS, BRIGHTON_BUTTONPRESS, x, y, 0, 0, button);
	}
	else if (type == 1)
	{
		bjQueueEvent(BJ_X_BUTTONRELEASE, BRIGHTON_BUTTONRELEASE, x, y, 0, 0, button);
	}
	else
	{
		bjQueueEvent(BJ_X_MOTION, BRIGHTON_MOTION, x, y, 0, 0, 0);
	}
	bjPump(win);
}

void
bjPump(void *win)
{
	(void) win;
	brightonEventMgr();
	/* Forward panel-memory changes that never reach the
	 * bristolMidiSendMsg seam (transpose/glide/joint-release/
	 * Osc3-LFO/autotune devices; see BrightonShim.c). */
	bjPollMemParams();
}

/* ------------------------------------------------------------------ */
/* Display / window (libbrightonX11 bDisplay.c + bWindow.c equivalents) */
/* ------------------------------------------------------------------ */

typedef struct BjDisplay
{
	int width, height, depth;
} BjDisplay;

int xcolorcount = 0;

void *
brightonX11malloc(size_t size)
{
	return brightonmalloc(size);
}
int
brightonX11free(void *mem)
{
	brightonfree(mem);
	return 0;
}

bdisplay *
BOpenDisplay(brightonDisplay *display, char *displayname)
{
	BjDisplay *bd = (BjDisplay *) brightonmalloc(sizeof(BjDisplay));
	(void) displayname;
	bd->width = 1920;
	bd->height = 1080;
	bd->depth = 24;
	display->width = bd->width;
	display->height = bd->height;
	display->depth = bd->depth;
	return (bdisplay *) bd;
}

int
BCloseDisplay(bdisplay *display)
{
	brightonfree(display);
	return 0;
}

int
BOpenWindow(brightonDisplay *display, brightonWindow *bwin, char *programme)
{
	(void) display;
	(void) programme;
	/* libbrightonX11 CLI path uses 0xdeadbeef; any nonzero id works as
	 * long as events carry the same wid. */
	bwin->win = 1;
	return bwin->win;
}

int
BCloseWindow(brightonDisplay *display, brightonWindow *bwin)
{
	(void) display;
	(void) bwin;
	return 0;
}

void
BRaiseWindow(brightonDisplay *display, brightonWindow *bwin)
{
	(void) display;
	(void) bwin;
}

void
BLowerWindow(brightonDisplay *display, brightonWindow *bwin)
{
	(void) display;
	(void) bwin;
}

int
BGetGeometry(brightonDisplay *display, brightonWindow *bwin)
{
	(void) display;
	bwin->width = 1024;
	bwin->height = 768;
	bwin->depth = 24;
	return 0;
}

int
BResizeWindow(brightonDisplay *display, brightonWindow *bwin, int width, int height)
{
	/* G29: libbrighton resizes itself only for bad sizes (brightonWorldChanged's KDE fix); keep the
	 * framebuffer in step. */
	(void) display;
	(void) bwin;
	return bjFbAlloc(width, height);
}

int
BFlush(brightonDisplay *display)
{
	(void) display;
	bj_dirty = 1;
	return 0;
}

int
BAutoRepeat(brightonDisplay *display, int onoff)
{
	(void) display;
	(void) onoff;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Colours (libbrightonX11 bColor.c equivalents). Palette entries hold  */
/* 16-bit RGB; the "pixel" is the packed ARGB we paint with.           */
/* ------------------------------------------------------------------ */

brightonPalette *
BInitColorMap(brightonDisplay *display)
{
	return display->palette;
}

int
BAllocColor(brightonDisplay *display, brightonPalette *color, unsigned short r, unsigned short g, unsigned short b)
{
	(void) display;
	color->red = r;
	color->green = g;
	color->blue = b;
	color->pixel
		= (long) (0xff000000u | ((unsigned) (r >> 8) << 16) | ((unsigned) (g >> 8) << 8) | (unsigned) (b >> 8));
	xcolorcount++;
	return 0;
}

int
BAllocGC(brightonDisplay *display, brightonPalette *color, unsigned short r, unsigned short g, unsigned short b)
{
	return BAllocColor(display, color, r, g, b);
}

int
BAllocColorByName(brightonDisplay *display, brightonPalette *color, char *name)
{
	/* XPM "Blue" is Brighton's transparency colour (see
	 * brightonGetGCByName); other names are not used by the shipped
	 * Brighton bitmaps. Map Blue to pure blue so BDrawArea skips it,
	 * anything else to black. */
	if (name && strcmp(name, "Blue") == 0)
	{
		return BAllocColor(display, color, 0, 0, 65535);
	}
	return BAllocColor(display, color, 0, 0, 0);
}

int
BFreeColor(brightonDisplay *display, brightonPalette *color)
{
	(void) display;
	(void) color;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Drawing (libbrightonX11 bRender.c equivalents)                      */
/* ------------------------------------------------------------------ */

int
BDrawArea(brightonDisplay *display, brightonBitmap *bitmap, int sx, int sy, int sw, int sh, int destx, int desty)
{
	brightonPalette *palette = display->palette;
	int *pixels = bitmap->pixels;
	int x, y;

	for (y = 0; y < sh; y++)
	{
		int by = sy + y;
		int dy = desty + y;
		if (by < 0 || by >= bitmap->height)
		{
			continue;
		}
		if (dy < 0 || dy >= bj_fbh)
		{
			continue;
		}
		for (x = 0; x < sw; x++)
		{
			int bx = sx + x;
			int dx = destx + x;
			int pindex;
			brightonPalette *pal;
			if (bx < 0 || bx >= bitmap->width)
			{
				continue;
			}
			if (dx < 0 || dx >= bj_fbw)
			{
				continue;
			}
			pindex = pixels[by * bitmap->width + bx];
			if (pindex < 0)
			{
				continue;
			}
			pal = &palette[pindex];
			/* Do not render blue (transparency), as in bRender.c */
			if (pal->red == 0 && pal->green == 0 && pal->blue == 65535)
			{
				continue;
			}
			if (pal->pixel < 0)
			{
				BAllocColor(display, pal, pal->red, pal->green, pal->blue);
			}
			bj_fb[dy * bj_fbw + dx] = (uint32_t) pal->pixel;
		}
	}
	bj_dirty = 1;
	return 0;
}

int
BCopyArea(brightonDisplay *display, int x, int y, int w, int h, int dx, int dy)
{
	/* The X11 backend copies its off-screen pixmap to the window; our
	 * BDrawArea already wrote the framebuffer, and same-position
	 * copies (the only kind libbrighton issues) are no-ops. Implement
	 * the general copy anyway for correctness. */
	int row;
	(void) display;
	if (bj_fb == NULL || (x == dx && y == dy))
	{
		return 0;
	}
	for (row = 0; row < h; row++)
	{
		int sy = y + row, ty = dy + row;
		if (sy < 0 || sy >= bj_fbh || ty < 0 || ty >= bj_fbh)
		{
			continue;
		}
		if (x < 0 || dx < 0 || x + w > bj_fbw || dx + w > bj_fbw)
		{
			continue;
		}
		memmove(&bj_fb[ty * bj_fbw + dx], &bj_fb[sy * bj_fbw + x], (size_t) w * sizeof(uint32_t));
	}
	bj_dirty = 1;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Events (libbrightonX11 bEvent.c equivalents)                        */
/* ------------------------------------------------------------------ */

int
BNextEvent(brightonDisplay *display, brightonEvent *event)
{
	(void) display;
	if (bj_qhead == bj_qtail)
	{
		return 0;
	}
	*event = bj_queue[bj_qhead];
	bj_qhead = (bj_qhead + 1) % BJ_QUEUE_SIZE;
	return 1;
}

int
BSendEvent(brightonDisplay *display, brightonWindow *bwin, brightonEvent *event)
{
	/* X11 version synthesises a KeyPress to wake the event loop; ours
	 * is pumped by the editor, so just queue an expose. */
	(void) display;
	(void) bwin;
	(void) event;
	bjQueueEvent(BJ_X_EXPOSE, BRIGHTON_EXPOSE, 0, 0, bj_fbw, bj_fbh, 0);
	return 0;
}

/* ------------------------------------------------------------------ */
/* Bridge entry points                                                 */
/* ------------------------------------------------------------------ */

extern brightonApp ms20App;
/* Brisbane P4.4: ../../../brighton/bj_template.c */
void bjTemplateSave(brightonApp *app);
void bjTemplateRestore(brightonApp *app);
static brightonWindow *bj_window = 0;

/* Brisbane G29 (step 0, experiment): Brighton's antialiasing of stretched images, as Bristol's
 * -aliastype/-antialias: BRISBANE_AA="<type>[:<percent>]", type 0..5 (1 texture, 3 all, 5 pre),
 * percent as -antialias (default 30). Unset: none, as before. */
static void
bjAntialias(int *aa, float *aad)
{
	const char *e = getenv("BRISBANE_AA");
	const char *c;
	int pct = 30;
	*aa = 0;
	*aad = 0.0f;
	if (e == NULL || *e == '\0')
	{
		return;
	}
	*aa = atoi(e);
	if (*aa < 0 || *aa > 5)
	{
		*aa = 0;
	}
	if ((c = strchr(e, ':')) != NULL)
	{
		pct = atoi(c + 1);
	}
	if (pct < 1)
	{
		pct = 1;
	}
	if (pct > 99)
	{
		pct = 99;
	}
	*aad = *aa ? 1.0f - (float) pct / 100.0f : 0.0f;
}
/* Brisbane P4.4: editors of this synth in the process share the one
 * Brighton window; it is torn down when the last one closes. */
static int bj_refs = 0;

void *
bjCreate(const char *bitmapRoot)
{
	brightonWindow *win;
	int aa;
	float aad;
	if (bj_window)
	{
		bj_refs++;
		return bj_window; /* another editor has it open */
	}
	/* Brisbane P4.4 (G24): libbrighton keeps its own copy; no setenv,
	 * which on Windows may free the string a cached getenv() returned. */
	brightonSetHome(bitmapRoot);
	if (bjFbAlloc(BJ_WIDTH, BJ_HEIGHT) != 0)
	{
		return NULL;
	}
	memset(bj_fb, 0, (size_t) bj_fbw * (size_t) bj_fbh * sizeof(uint32_t));
	bj_qhead = bj_qtail = 0;
	/* quality, library, aa, aad, gs, x, y — same call shape as
	 * brighton.c main(); quality 4, no antialias scaling. */
	/* Brisbane P4.4: start from the pristine panel template */
	bjTemplateSave(&ms20App);
	bjTemplateRestore(&ms20App);
	bjAntialias(&aa, &aad);
	win = brightonInterface(&ms20App, 4, 0, aa, aad, 0, 0, 0);
	if (win == NULL)
	{
		return NULL;
	}
	/* brighton.c main() sets this before configure; without it
	 * brightonGetDCTimer(0) makes double-click memory operations
	 * impossible (Jupiter lesson). Set before configure pump. */
	win->dcTimeout = 500000;
	bjSetSynthWindow(win);
	/* brightonCreateWindow forces 10x10 and waits for the window
	 * manager's ConfigureNotify; the editor is the window manager. */
	bjQueueEvent(BJ_X_CONFIGURE, BRIGHTON_CONFIGURE, 0, 0, BJ_WIDTH, BJ_HEIGHT, 0);
	bjQueueEvent(BJ_X_EXPOSE, BRIGHTON_EXPOSE, 0, 0, BJ_WIDTH, BJ_HEIGHT, 0);
	bjPump(win);
	bj_window = win;
	bj_refs = 1;
	return win;
}

/* Brisbane G29: render the panel at width x height pixels. libbrighton re-renders every panel and
 * device at the new size (brightonConfigureNotify -> brightonWorldChanged), as on an X11 resize.
 * Mouse coordinates are in these pixels afterwards. Returns 0 on success. */
int
bjResize(void *win, int width, int height)
{
	if (win == NULL || win != bj_window || width < 50 || height < 30)
	{
		return -1;
	}
	if (width == bj_fbw && height == bj_fbh)
	{
		return 0;
	}
	if (bjFbAlloc(width, height) != 0)
	{
		return -1;
	}
	bjQueueEvent(BJ_X_CONFIGURE, BRIGHTON_CONFIGURE, 0, 0, width, height, 0);
	bjQueueEvent(BJ_X_EXPOSE, BRIGHTON_EXPOSE, 0, 0, width, height, 0);
	/* brightonEventLoop returns after each configure event; the re-render can queue more (expose, another
	 * configure): drain, so that the next mouse event is not left behind them */
	for (int i = 0; i < 16 && bj_qhead != bj_qtail; i++)
	{
		bjPump(win);
	}
	return 0;
}

void
bjDestroy(void *win)
{
	/* Brisbane P4.4: real teardown when the last editor closes. The
	 * porter kept the window because brightonRemoveInterface() crashed;
	 * that was a use-after-free in libbrighton, fixed in P4.4 (ASan). */
	if (win == NULL || win != bj_window || --bj_refs > 0)
	{
		return;
	}
	brightonRemoveInterface((brightonWindow *) win);
	bj_window = 0;
	bj_refs = 0;
	bjFreeSynth();
	bj_qhead = bj_qtail = 0;
	free(bj_fb);
	bj_fb = 0;
	bj_fbw = bj_fbh = 0;
}

void
bjSetDevice(void *win, int deviceIndex, float value)
{
	brightonEvent event;
	memset(&event, 0, sizeof(event));
	event.type = BRIGHTON_PARAMCHANGE;
	event.value = value;
	brightonParamChange((brightonWindow *) win, 0, deviceIndex, &event);
	bjPump(win);
}

void
bjSetDevicePanel(void *win, int panel, int deviceIndex, float value)
{
	brightonEvent event;
	memset(&event, 0, sizeof(event));
	event.type = BRIGHTON_PARAMCHANGE;
	event.value = value;
	brightonParamChange((brightonWindow *) win, panel, deviceIndex, &event);
	bjPump(win);
}
