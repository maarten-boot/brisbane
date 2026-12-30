/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonRhodesBass.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and bristolMidiSendMsg() forwarding to the JUCE processor
 * instead of a socket to the Bristol engine. The Rhodes Bass panel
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
extern brightonApp rhodesBassApp;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonRhodesBass.c's rBassInit() expects to find. */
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
	/* OPERATIONAL is set by brightonRhodesBass.c rBassConfigure() itself;
	 * pre-setting it would make rBassConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 48; /* rBassConfigure sets 48 */
	bj_synth.velocity = 100;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.location = 0; /* rBassConfigure: programme 0 */
	bj_synth.resources = &rhodesBassApp;
	strcpy(bj_synth.name, "rhodesbass");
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

/* brightonRhodesBass.c calls configureGlobals() (defined in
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

/* Bristol ships no panel memories for Rhodes Bass: memory/rhodes/
 * contains only rhodes1000..1007.mem, the DX programme memories
 * the 8 programme buttons load (brightonRhodesBass.c
 * rBassProgramme: loadMemory "rhodes", location 1000+op, 148
 * floats, BRISTOL_NOCALLS|BRISTOL_FORCE because the .mem algo
 * name is "dx"). loadMemory() below serves those locations
 * from the decoded factory table (rhodes_programmes.h, shared
 * with the voice core). Panel memory slots start empty (FRE),
 * exactly as a fresh Bristol install; user saves persist in
 * host state and are never overwritten by seeding. */
#include "../voice/voices/rhodes_programmes.h"

static void
bjMemorySeed(guiSynth *synth)
{
	int i;
	(void) synth;
	for (i = 0; i < BJ_MEMORY_SLOTS; i++)
	{
		if (bj_mem_occupied[i])
		{
			return;
		}
	}
	/* No Bristol panel factory memories exist for Rhodes Bass.
	 * Slot 0 is seeded with the sounding startup panel
	 * (programme 1, Bass 0.5 = initial contcontroller[1];
	 * Volume is device 9, outside ACTIVE_DEVS=9, not stored)
	 * so Mem Up/Down seek terminates: the
	 * verbatim memCallback seek loops forever when no slot
	 * is occupied. Seeded only when no slot is occupied, so
	 * user memories are never overwritten. */
	{
		static const float startup[BJ_MEMORY_ACTIVE] = {1, 0, 0, 0, 0, 0, 0, 0, 0.5f};
		memcpy(bj_mem_slots[0], startup, sizeof(startup));
		bj_mem_occupied[0] = 1;
	}
	bj_mem_autoseeded = 1;
}

/* No factory panel slot; kept as a no-op for API
 * compatibility with the editor's post-sync call. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

/* No panel factory seeding; programme memories are served
 * directly by loadMemory locations 1000..1007. */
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

/* Sequencer seam: libbrighton references these; the Rhodes Bass has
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
	/* DX programme memories: rBassProgramme loads location
	 * 1000+op with 148 floats and BRISTOL_FORCE (algo "dx" in
	 * the .mem header vs "rhodes" requested). Serve the decoded
	 * factory programme verbatim; NOCALLS is always set here. */
	if (location >= 1000 && location < 1008 && active > BJ_MEMORY_ACTIVE)
	{
		if (flags & BRISTOL_STAT)
		{
			return 0;
		}
		memcpy(synth->mem.param, kRhodesProgrammes[location - 1000], 148 * sizeof(float));
		synth->lmem = synth->cmem;
		synth->cmem = location;
		return 0;
	}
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
	synth->flags |= MEM_LOADING;
	memset(&event, 0, sizeof(event));
	/* Panel mapping as brightonRoutines.c (bj_memory.c)
	 * loadMemory: find which panel hosts each memory index
	 * (Rhodes Bass: Opts 0..7, Mods Bass 8), skip display devices and
	 * out-of-range values. */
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
 * brightonRhodesBass.c arrives here as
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
 * routine. rBassCallback updates synth->mem.param before the
 * routine runs, so diffing devices 0..9 after every event
 * pump and
 * forwarding changes as controller 0x1002 / operator =
 * device index / value = raw*1000000 makes host parameters
 * track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */
#define BJ_POLL_DEVS 10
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


/* Host MIDI program change sets the location the panel
 * memory buttons load/save. */
void
bjSetMemoryLocation(int location)
{
	if (location >= 0 && location < BJ_MEMORY_SLOTS)
	{
		bj_synth.bank = 0;
		bj_synth.location = location;
	}
}

/* Generic Bristol memory panel: brightonRhodesBass.c declares
 * extern brightonLocations mem[] and extern memCallback; in
 * the Bristol binary these resolve from the generic 17-device
 * memory panel defined in brightonVox.c (MEM_COUNT 17, same as
 * Rhodes Bass). Copied verbatim below (platform layer), with its
 * mR/mC geometry defines. */
#define MEM_COUNT 17
#define FIRST_DEV 0
#define mR1       100
#define mR2       300
#define mR3       550
#define mR4       800

#define mC1 100
#define mC2 293
#define mC3 486
#define mC4 679
#define mC5 875

#define mC11 100
#define mC12 255
#define mC13 410
#define mC14 565
#define mC15 720
#define mC16 874

#define S4 80
#define S5 150

brightonLocations mem[MEM_COUNT] = {
	/* memories */
	{"", 2, mC1, mR3, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC2, mR3, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC3, mR3, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC4, mR3, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC5, mR3, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC1, mR4, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC2, mR4, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC3, mR4, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC4, mR4, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	{"", 2, mC5, mR4, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm", 0},
	/* mem U/D, midi U/D, Load + Save */
	{"", 2, mC11, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoffg.xpm", "bitmaps/buttons/pressong.xpm",
		BRIGHTON_CHECKBUTTON},
	{"", 2, mC12, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoffg.xpm", "bitmaps/buttons/pressong.xpm",
		BRIGHTON_CHECKBUTTON},
	{"", 2, mC13, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoffo.xpm", "bitmaps/buttons/pressono.xpm",
		BRIGHTON_CHECKBUTTON},
	{"", 2, mC14, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoff.xpm", "bitmaps/buttons/presson.xpm",
		BRIGHTON_CHECKBUTTON},
	{"", 2, mC15, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoffg.xpm", "bitmaps/buttons/pressong.xpm",
		BRIGHTON_CHECKBUTTON},
	{"", 2, mC16, mR2, S4, S5, 0, 1, 0, "bitmaps/buttons/pressoffg.xpm", "bitmaps/buttons/pressong.xpm",
		BRIGHTON_CHECKBUTTON},
	/* display */
	{"", 3, mC1, mR1, 875, 125, 0, 1, 0, 0, 0, 0},
};

/*
 * Should try and make this one as generic as possible, and try to use it as
 * a general memory routine. has Midi u/d, mem u/d, load/save and a display.
 */
int
memCallback(brightonWindow *win, int panel, int index, float value)
{
	guiSynth *synth = findSynth(global.synths, win);
	int i, memindex = 0;

	/*	printf("memCallback(%i, %i, %f) %i, %s\n", panel, index, value, */
	/*		synth->mem.active, synth->resources->name); */

	if (synth->flags & SUPPRESS)
	{
		return (0);
	}

	/*
	 * We need to convert the index into an offset into the mem structure.
	 * To do this we make a simple parse of the panels preceeding this panel.
	 */
	for (i = 0; i < panel; i++)
	{
		memindex += synth->resources->resources[i].ndevices;
	}

	/*	printf("memindex is %i\n", memindex); */

	/*
	 * The first ten buttons are exclusive highlighting, we use the first mem
	 * pointer to handle this.
	 */
	if (synth->dispatch[memindex].other2)
	{
		synth->dispatch[memindex].other2 = 0;
		return (0);
	}

	if (index < 10)
	{
		brightonEvent event;

		/*
		 * This is a numeric. We need to force exclusion.
		 */
		if (synth->dispatch[memindex].other1 != -1)
		{
			synth->dispatch[memindex].other2 = 1;

			if (synth->dispatch[memindex].other1 != index)
			{
				event.value = 0;
			}
			else
			{
				event.value = 1;
			}

			brightonParamChange(synth->win, panel, synth->dispatch[memindex].other1, &event);
		}
		synth->dispatch[memindex].other1 = index;

		if ((synth->location = synth->location * 10 + index) >= 1000)
		{
			synth->location = index;
		}

		if (loadMemory(synth, synth->resources->name, 0, synth->location, synth->mem.active, FIRST_DEV, BRISTOL_STAT)
			< 0)
		{
			displayPanelText(synth, "FREE", synth->location, panel, MEM_COUNT - 1);
		}
		else
		{
			displayPanelText(synth, "PROG", synth->location, panel, MEM_COUNT - 1);
		}
	}
	else
	{
		int newchan;

		/*
		 * This is a control button.
		 */
		switch (index)
		{
			case 10:
				/*
				 * Midi Down
				 */
				if ((newchan = synth->midichannel - 1) < 0)
				{
					synth->midichannel = 0;
					return (0);
				}

				bristolMidiSendMsg(global.controlfd, synth->sid, 127, 0, BRISTOL_MIDICHANNEL | newchan);

				synth->midichannel = newchan;

				displayPanelText(synth, "MIDI", synth->midichannel + 1, panel, MEM_COUNT - 1);
				break;
			case 11:
				/*
				 * Midi Up
				 */
				if ((newchan = synth->midichannel + 1) > 15)
				{
					synth->midichannel = 15;
					return (0);
				}

				bristolMidiSendMsg(global.controlfd, synth->sid, 127, 0, BRISTOL_MIDICHANNEL | newchan);

				synth->midichannel = newchan;

				displayPanelText(synth, "MIDI", synth->midichannel + 1, panel, MEM_COUNT - 1);
				break;
			case 12:
				/*
				 * Save
				 */
				saveMemory(synth, synth->resources->name, 0, synth->location, FIRST_DEV);
				displayPanelText(synth, "PROG", synth->location, panel, MEM_COUNT - 1);
				break;
			case 13:
			default:
				/*
				 * Load
				 */
				synth->flags |= MEM_LOADING;
				loadMemory(synth, synth->resources->name, 0, synth->location, synth->mem.active, FIRST_DEV, 0);
				synth->flags &= ~MEM_LOADING;
				displayPanelText(synth, "PROG", synth->location, panel, MEM_COUNT - 1);
				break;
			case 14:
				/*
				 * Mem Down - these are going to be seek routines - find the
				 * next programmed memory.
				 */
				if (--synth->location < 0)
				{
					synth->location = 999;
				}
				synth->flags |= MEM_LOADING;
				while (
					loadMemory(synth, synth->resources->name, 0, synth->location, synth->mem.active, FIRST_DEV, 0) < 0)
				{
					if (--synth->location < 0)
					{
						synth->location = 999;
					}
				}
				synth->flags &= ~MEM_LOADING;
				displayPanelText(synth, "PROG", synth->location, panel, MEM_COUNT - 1);
				break;
			case 15:
				/*
				 * Mem Up - seek routine, find next programmed memory.
				 */
				if (++synth->location >= 1000)
				{
					synth->location = 0;
				}
				synth->flags |= MEM_LOADING;
				while (
					loadMemory(synth, synth->resources->name, 0, synth->location, synth->mem.active, FIRST_DEV, 0) < 0)
				{
					if (++synth->location >= 1000)
					{
						synth->location = 0;
					}
				}
				synth->flags &= ~MEM_LOADING;
				displayPanelText(synth, "PROG", synth->location, panel, MEM_COUNT - 1);
				break;
		}
	}
	return (0);
}


/* Real Brighton keyboard/mod tables + keyCallback/modCallback,
 * included the same way brighton.c includes them. */
#include "brightonKeyboards.h"
#include "brightonVImages.h"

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
		/* the editor's event pump follows a Load click: forward the memory diff now */
		int r = loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0);
		bjPollMemParams();
		return r;
	}
}

/* Brisbane P4.7 presets (BjPresets.h): memory index -> panel device, Bristol's loadMemory walk
 * (bj_memory.c); 0 when the value sets no device. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	return bjMemoryTarget(&rhodesBassApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&rhodesBassApp, panel, device);
}
