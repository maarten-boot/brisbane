/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonSID.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and bristolMidiSendMsg() forwarding to the JUCE processor
 * instead of a socket to the Bristol engine. The SID panel
 * keyboard uses the same seam. The key tables come from the real
 * brightonKeyboards.h, included below exactly as brighton.c
 * includes it (libbrighton references).
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "brighton.h"
#include "brightoninternals.h"
#include "brightonMini.h"
#include "brightonKeys.h"
#include "BrightonBridge.h"
#include "bj_memory.h"

guimain global;
extern brightonApp sidApp;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Brisbane G42 (S-V25): readable Classic panel. No shadows on the controls of
 * the two panels with labels (0 synth, 2 mods; the keyboard keeps its own).
 * Bristol's own tables stay as they are. */
static void
bjPlainPanel(void)
{
	static const int panels[] = {0, 2};
	int i, j;

	for (i = 0; i < 2; i++)
	{
		brightonResource *r = &sidApp.resources[panels[i]];

		for (j = 0; j < r->ndevices; j++)
		{
			r->devlocn[j].flags |= BRIGHTON_NOSHADOW;
		}
	}
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonSID.c's sidInit() expects to find. */
void
bjInitSynth(void)
{
	/* Another editor of this synth is open: the guiSynth is in use
	 * (bjCreate shares the window). bjFreeSynth() clears it. */
	if (bj_synth.mem.param != 0)
	{
		return;
	}
	memset(&global, 0, sizeof(global));
	memset(&bj_synth, 0, sizeof(bj_synth));
	global.synths = &bj_synth;
	global.libtest = 0;
	global.controlfd = 0;
	/* OPERATIONAL is set by brightonSID.c sidConfigure() itself;
	 * pre-setting it would make sidConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 24; /* sidConfigure sets 24 */
	bj_synth.velocity = 100;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.location = 0; /* sidConfigure: bank 1, location 1 */
	bj_synth.resources = &sidApp;
	bjPlainPanel();
	strcpy(bj_synth.name, "sidney");
}

void
bjSetSynthWindow(void *win)
{
	bj_synth.win = (brightonWindow *) win;
}

/* Brisbane P4.4: called by bjDestroy() after the window is gone: free
 * what the panel's init and the shim allocated for this guiSynth and the
 * second manual's (mem, seq1, seq2, dispatch; the second manual shares
 * some of them: each block is freed once) and clear the guiSynth, so the
 * next bjInitSynth() starts clean. */
void
bjFreeSynth(void)
{
	guiSynth *second = (guiSynth *) bj_synth.second;
	void *p[8];
	int n = 0, i, j;

	p[n++] = bj_synth.mem.param;
	p[n++] = bj_synth.seq1.param;
	p[n++] = bj_synth.seq2.param;
	p[n++] = bj_synth.dispatch;
	if (second != NULL)
	{
		p[n++] = second->mem.param;
		p[n++] = second->seq1.param;
		p[n++] = second->seq2.param;
		p[n++] = second->dispatch;
	}
	for (i = 0; i < n; i++)
	{
		for (j = 0; j < i; j++)
		{
			if (p[j] == p[i])
			{
				break;
			}
		}
		if (j == i)
		{
			brightonfree(p[i]);
		}
	}
	brightonfree(second);
	memset(&bj_synth, 0, sizeof(bj_synth));
}

guiSynth *
findSynth(guiSynth *synth, brightonWindow *win)
{
	if (synth == 0)
	{
		return 0;
	}
	if (synth->win == win)
	{
		return synth;
	}
	if (win == 0)
	{
		return synth;
	}
	return findSynth(synth->next, win);
}

int
destroySynth(brightonWindow *win)
{
	(void) win;
	return 0;
}

int
initConnection(guimain *g, guiSynth *synth)
{
	(void) g;
	(void) synth;
	return 0; /* sid 0: no socket, bristolMidiSendMsg is in-process */
}

/* brightonSID.c calls configureGlobals() (defined in
 * brighton.c in Bristol, sends NRP/RP option messages); no-op in
 * the plugin, host MIDI / panel cover these. */
int
configureGlobals(guiSynth *synth)
{
	(void) synth;
	return 0;
}

void
cleanout(brightonWindow *win)
{
	(void) win;
}
void
clearout(int result)
{
	(void) result;
}

/* Same implementation as brightonRoutines.c displayText(). */
int
displayText(guiSynth *synth, char *text, int value, int index)
{
	brightonEvent event;
	char display[32];

	if (synth == 0 || synth->win == 0)
	{
		return 0;
	}
	memset(&event, 0, sizeof(brightonEvent));
	sprintf(display, "%s: %i", text, value);
	event.type = BRIGHTON_MEM;
	event.m = (void *) &display[0];
	brightonParamChange(synth->win, synth->panel, index, &event);
	return 0;
}

/* Memory slots: same semantics as brightonRoutines.c loadMemory /
 * saveMemory, but backed by in-process slots instead of Bristol
 * memory files. The processor persists them in host state
 * (bjMemoryExport/Import). Empty slot returns -1 (FRE), exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Factory memories: memory/sidney/sidney<N>.mem as shipped
 * (9 locations, decoded in sid_programmes.h). Seeded into
 * the slots only when no slot is occupied, so user memories
 * persisted in host state are never overwritten. */
#include "../voice/voices/sid_programmes.h"

static void
bjMemorySeed(guiSynth *synth)
{
	int i, n;
	(void) synth;
	for (i = 0; i < BJ_MEMORY_SLOTS; i++)
	{
		if (bj_mem_occupied[i])
		{
			return;
		}
	}
	n = (int) (sizeof(kSidFactoryLocations) / sizeof(kSidFactoryLocations[0]));
	for (i = 0; i < n; i++)
	{
		int loc = kSidFactoryLocations[i];
		if (loc < 0 || loc >= BJ_MEMORY_SLOTS)
		{
			continue;
		}
		memcpy(bj_mem_slots[loc], kSidProgrammes[i], BJ_MEMORY_ACTIVE * sizeof(float));
		bj_mem_occupied[loc] = 1;
	}
	bj_mem_autoseeded = 1;
}

void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

void
bjMemorySeedFactory(void)
{
	bjMemorySeed(0);
}

void
bjMemoryExport(float *slots, unsigned char *occupied)
{
	if (slots)
	{
		memcpy(slots, bj_mem_slots, sizeof(bj_mem_slots));
	}
	if (occupied)
	{
		memcpy(occupied, bj_mem_occupied, sizeof(bj_mem_occupied));
	}
}

void
bjMemoryImport(const float *slots, const unsigned char *occupied)
{
	if (slots)
	{
		memcpy(bj_mem_slots, slots, sizeof(bj_mem_slots));
	}
	if (occupied)
	{
		memcpy(bj_mem_occupied, occupied, sizeof(bj_mem_occupied));
	}
	bj_mem_autoseeded = 0;
}

/* Same implementation as brightonRoutines.c displayPanel(). */
void
displayPanel(guiSynth *synth, char *text, int value, int panel, int index)
{
	brightonEvent event;
	char display[32];
	(void) value;
	if (synth == 0 || synth->win == 0)
	{
		return;
	}
	memset(&event, 0, sizeof(brightonEvent));
	sprintf(display, "%s", text);
	event.type = BRIGHTON_MEM;
	event.m = (void *) &display[0];
	brightonParamChange(synth->win, panel, index, &event);
}

/* Same implementation as brightonRoutines.c displayPanelText():
 * "PRG: 12" / "FRE: 12" on the alpha display device. */
int
displayPanelText(guiSynth *synth, char *text, int value, int panel, int index)
{
	brightonEvent event;
	char display[32];
	if (synth == 0 || synth->win == 0)
	{
		return 0;
	}
	memset(&event, 0, sizeof(brightonEvent));
	sprintf(display, "%s: %i", text, value);
	event.type = BRIGHTON_MEM;
	event.m = (void *) &display[0];
	brightonParamChange(synth->win, panel, index, &event);
	return 0;
}

/* Sequencer seam: libbrighton references these; the SID has
 * no sequencer, so they are inert stubs. */
int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	(void) seq;
	(void) algo;
	(void) location;
	(void) flags;
	return -1;
}

int
saveSequence(guiSynth *synth, char *algo, int location, int flags)
{
	(void) synth;
	(void) algo;
	(void) location;
	(void) flags;
	return 0;
}

int
fillSequencer(guiSynth *synth, arpeggiatorMemory *mem, int flags)
{
	(void) synth;
	(void) mem;
	(void) flags;
	return 0;
}


int
loadMemory(guiSynth *synth, char *name, char *unused, int location, int active, int firstDev, int flags)
{
	brightonEvent event;
	int i, count;
	(void) name;
	(void) unused;
	(void) firstDev;
	if (synth == 0 || synth->win == 0 || synth->mem.param == 0)
	{
		return -1;
	}
	if (active == 0)
	{
		active = synth->mem.active;
	}
	bjMemorySeed(synth);
	synth->lmem = synth->cmem;
	synth->cmem = location;
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEMORY_SLOTS)
	{
		return -1;
	}
	if (!bj_mem_occupied[location])
	{
		return -1;
	}
	if (flags & BRISTOL_STAT)
	{
		return 0;
	}
	count = active < BJ_MEMORY_ACTIVE ? active : BJ_MEMORY_ACTIVE;
	memcpy(synth->mem.param, bj_mem_slots[location], count * sizeof(float));
	bjMemoryNoteLoad(location); /* G45: the preset box follows the panel */
	if (flags & BRISTOL_NOCALLS)
	{
		return 0;
	}
	/* Brisbane P4.7 (completed vs Bristol, user 2026-12-21): in Poly-1
	 * (memory 70) brightonSID.c sidVoiceShim gangs the voice controls
	 * 0..15 / 20..35 / 40..55 while they load, but a ganged write only
	 * lands where the device value changes, so Bristol's result depended
	 * on the panel before the load. Gang the memory first (voice 1 to
	 * voices 2 and 3, what the walk intends): every load gives the same
	 * result. The preset list (brisbanePresetExtra) does the same. */
	if (count > 70 && synth->mem.param[70] != 0)
	{
		for (i = 0; i < 16; i++)
		{
			synth->mem.param[20 + i] = synth->mem.param[40 + i] = synth->mem.param[i];
		}
	}
	synth->flags |= MEM_LOADING;
	memset(&event, 0, sizeof(event));
	/* Panel mapping as brightonRoutines.c (bj_memory.c)
	 * loadMemory: find which panel hosts each memory index
	 * (SID: main panel 135 devices, then keyboard/mods),
	 * skip display devices and out-of-range values. */
	for (i = 0; i < count; i++)
	{
		event.type = BRIGHTON_FLOAT;
		event.value = synth->mem.param[i];
		bjMemoryParamChange(synth->win, synth->resources, synth->panel, i, &event);
	}
	synth->flags &= ~MEM_LOADING;
	return 0;
}

int
saveMemory(guiSynth *synth, char *name, char *unused, int location, int firstDev)
{
	int count;
	(void) name;
	(void) unused;
	(void) firstDev;
	if (synth == 0 || synth->mem.param == 0 || location < 0)
	{
		return -1;
	}
	bjMemorySeed(synth);
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEMORY_SLOTS)
	{
		return -1;
	}
	count = synth->mem.active;
	if (count <= 0 || count > BJ_MEMORY_ACTIVE)
	{
		count = BJ_MEMORY_ACTIVE;
	}
	memcpy(bj_mem_slots[location], synth->mem.param, count * sizeof(float));
	bj_mem_occupied[location] = 1;
	return 0;
}

/* The engine seam: every panel/keyboard change in
 * brightonSID.c arrives here as
 * (operator, controller, value), the same triple Bristol sends
 * to its engine. Forward to JUCE. */
int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	(void) chan;
	if (bj_midi_fn)
	{
		bj_midi_fn(controller, oper, value);
	}
	return 0;
}

/* Modwheel seam: libbrighton mod-wheel devices send CCs via
 * bristolMidiSendControlMsg. Forward as controller 0x1003,
 * operator = CC number. */
int
bristolMidiSendControlMsg(int fd, int chan, int controller, int value)
{
	(void) fd;
	(void) chan;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1003, controller, value);
	}
	return 0;
}

/* Panel-memory diff forward: mem.param is the authoritative
 * raw device value (programme buttons, knobs, rocker), easier
 * to take raw than to invert the dispatch scaling of every
 * routine. sidCallback updates synth->mem.param before the
 * routine runs, so diffing devices 0..117 after every event
 * pump and
 * forwarding changes as controller 0x1002 / operator =
 * device index / value = raw*1000000 makes host parameters
 * track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */
#define BJ_POLL_DEVS 118
static float bj_mem_snapshot[BJ_POLL_DEVS];
static int bj_mem_snapshot_valid = 0;

void
bjPollMemParams(void)
{
	int i;
	if (bj_synth.mem.param == 0)
	{
		return;
	}
	if (!bj_mem_snapshot_valid)
	{
		memcpy(bj_mem_snapshot, bj_synth.mem.param, sizeof(bj_mem_snapshot));
		bj_mem_snapshot_valid = 1;
		return;
	}
	for (i = 0; i < BJ_POLL_DEVS; i++)
	{
		float v = bj_synth.mem.param[i];
		if (v != bj_mem_snapshot[i])
		{
			bj_mem_snapshot[i] = v;
			if (bj_midi_fn)
			{
				bj_midi_fn(0x1002, i, (int) (v * 1000000.0f));
			}
		}
	}
}

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	/* bristolMidiControl is only
 * referenced by libbrighton mod-wheel devices. Forward as
 * controller 0x1001 for completeness. */
	(void) fd;
	(void) chan;
	(void) controller;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, oper, value);
	}
	return 0;
}

/* brightonControllers.c functions libbrighton references: ASCII-keyboard
 * playing and MIDI-CC learn registration. Not used by the mouse panel;
 * no-op in the plugin (host MIDI covers both). */
int
brightonKeyInput(brightonWindow *win, int key, int on)
{
	(void) win;
	(void) key;
	(void) on;
	return 0;
}
int
brightonShiftKeyInput(brightonWindow *win, int key, int on, int flags)
{
	(void) win;
	(void) key;
	(void) on;
	(void) flags;
	return 0;
}
int
brightonControlKeyInput(brightonWindow *win, int key, int on)
{
	(void) win;
	(void) key;
	(void) on;
	return 0;
}
int
brightonControlShiftKeyInput(brightonWindow *win, int key, int on, int flags)
{
	(void) win;
	(void) key;
	(void) on;
	(void) flags;
	return 0;
}
void
brightonRegisterController(brightonDevice *dev)
{
	(void) dev;
}

#ifdef _WIN32
/* brightonXpmRead.c forks gzip for .xpm.gz files; the plugin ships
 * plain .xpm, so these are never called. Stubs for the linker. */
int
fork(void)
{
	return -1;
}
int
waitpid(int pid, int *status, int options)
{
	(void) pid;
	(void) status;
	(void) options;
	return -1;
}
#endif

/* NRP/RP option messages: no-ops in the plugin (host MIDI / panel
 * cover glide, gain, channel, etc.). */
int
bristolMidiSendNRP(int fd, int chan, int controller, int value)
{
	(void) fd;
	(void) chan;
	(void) controller;
	(void) value;
	return 0;
}
int
bristolMidiSendRP(int fd, int chan, int controller, int value)
{
	(void) fd;
	(void) chan;
	(void) controller;
	(void) value;
	return 0;
}
int
bristolMidiOption(int fd, int controller, int value)
{
	(void) fd;
	(void) controller;
	(void) value;
	return 0;
}


/* Host MIDI program change sets the bank/location the panel
 * memory buttons load/save (SID: bank*10 + digit 1..8). */
void
bjSetMemoryLocation(int location)
{
	if (location >= 0 && location < BJ_MEMORY_SLOTS)
	{
		bj_synth.bank = location / 10;
		bj_synth.location = location % 10;
	}
}

/* Real Brighton keyboard/mod tables + keyCallback/modCallback,
 * included the same way brighton.c includes them. */
#include "brightonKeyboards.h"
#include "brightonVImages.h"

/* Brisbane G42: controls for the editor to draw; places from Bristol's tables. Panels 0 synth, 2 mods, 1 keys
 * (white keys first, then black). A white key is drawn at full height (Bristol's hit areas leave out the part
 * between the black keys). */
int
bjControls(BjControl *out, int max)
{
	static const int panels[] = {0, 2, 1, 1};
	brightonWindow *win = bj_synth.win;
	int i, j, n = 0;

	if (win == 0 || win->app == 0)
	{
		return 0;
	}
	for (i = 0; i < 4; i++)
	{
		const brightonResource *r = &sidApp.resources[panels[i]];
		const brightonIResource *live = &win->app->resources[panels[i]];

		for (j = 0; j < r->ndevices && n < max; j++)
		{
			const brightonLocations *l = &r->devlocn[j];
			const brightonDevice *dev;
			BjControl *c = &out[n];
			int black = l->image != 0 && strstr(l->image, "Black") != 0;

			if ((l->device < 0 || (l->device > 2 && l->device != BRIGHTON_MODWHEEL))
				|| (l->flags & BRIGHTON_WITHDRAWN) != 0 || live->devlocn == 0 || (dev = live->devlocn[j].dev) == 0
				|| (i == 2 && black) || (i == 3 && !black))
			{
				continue;
			}
			c->type = i >= 2 ? 3 + black : l->device == BRIGHTON_MODWHEEL ? 5 : l->device;
			c->x = (r->x + l->x * r->width / 1000.0f) * BJ_WIDTH / 1000.0f;
			c->y = (r->y + (c->type == 3 ? 0 : l->y) * r->height / 1000.0f) * BJ_HEIGHT / 1000.0f;
			c->w = l->width * r->width / 1000.0f * BJ_WIDTH / 1000.0f;
			c->h = (c->type == 3 ? 1000 : l->height) * r->height / 1000.0f * BJ_HEIGHT / 1000.0f;
			c->value = (c->type == 1 || c->type == 5) ? 1.0f - dev->value
				: c->type == 0                        ? dev->value
													  : (dev->value != 0);
			c->image = c->type == 2 ? l->image2 : l->image;
			n++;
		}
	}
	return n;
}

/* Brisbane G42: the memory display's text, for the editor to draw in a real font */
const char *
bjDisplayText(void)
{
	brightonWindow *win = bj_synth.win;

	if (win == 0 || win->app == 0 || win->app->resources[0].devlocn == 0
		|| win->app->resources[0].devlocn[sidApp.resources[0].ndevices - 1].dev == 0)
	{
		return "";
	}
	return ((brightonDevice *) win->app->resources[0].devlocn[sidApp.resources[0].ndevices - 1].dev)->text;
}

/* P4.7 presets (Brisbane, BjPresets.h) */
void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed(&bj_synth);
}

int
bjMemoryLoadViaPanel(int slot)
{
	if (bj_synth.win == 0 || bj_synth.mem.param == 0)
	{
		return -1;
	}
	{
		/* the panel's own load (brightonSID.c loadMemoryKeyShim: loadMemory + loadMemoryShim, as its Load button
		 * and MIDI program change do); the editor's event pump follows a Load click: forward the memory diff now */
		int r, i;
		/* T-V46: forward every value after this load, not only those that differ from the last snapshot (the
		 * preset list sets host parameters without the panel: a stale snapshot would hide panel values) */
		for (i = 0; i < BJ_POLL_DEVS; i++)
		{
			bj_mem_snapshot[i] = -1.0e30f;
		}
		r = bj_synth.loadMemory != 0
			? bj_synth.loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0)
			: loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0);
		bjPollMemParams();
		return r;
	}
}

/* Brisbane P4.7 presets (BjPresets.h): memory index -> panel device, Bristol's loadMemory walk
 * (bj_memory.c); 0 when the value sets no device. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	return bjMemoryTarget(&sidApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&sidApp, panel, device);
}
