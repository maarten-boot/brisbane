/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonHammond.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and bristolMidiSendMsg() forwarding to the JUCE processor
 * instead of a socket to the Bristol engine. There is no
 * panel keyboard (keypanel = -1). The key tables come from the real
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
extern brightonApp hammondApp;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonHammond.c's hammondInit() expects to find. */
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
	/* OPERATIONAL is set by brightonHammond.c hammondConfigure() itself;
	 * pre-setting it would make hammondConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 0;
	bj_synth.velocity = 100;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.location = 1; /* startup slot 1: Bristol ships no
	 * hammond0.mem and slot 0 loads FRE/silent, so the
	 * organ starts on hammond1.mem and sounds (platform
	 * startup choice, as Bristol -load 1) */
	bj_synth.resources = &hammondApp;
	strcpy(bj_synth.name, "hammond");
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

/* brightonHammond.c calls configureGlobals() (defined in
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

/* Bristol factory memories, decoded verbatim from
 * memory/hammond/hammond1.mem and hammond2.mem in Bristol
 * 0.60.11: 72-byte header (algo "hammond", name "no name",
 * count 67, active 51) then 51 device floats in memory
 * order. Bristol ships no hammond0.mem: slot 0 is FRE
 * (load returns -1), exactly as Bristol, and startup
 * location is 1 so the organ sounds. Seeded only when no
 * slot is occupied, so user memories from a DAW project
 * are never overwritten. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{1,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.16644924879074097f, 0.0006103515625f, 0.9828658103942871f, 0.6143726110458374f,
			0.8748332858085632f, 0.598297655582428f, 0.5634384155273438f, 0.6361234784126282f, 0.9156011939048767f,
			0.7296821475028992f, 0.8896356225013733f, 0.9684203863143921f, 0.48422303795814514f, 0.09553854912519455f,
			0.006539424881339073f, 0.0f, 0.0f, 0.0f, 7.0f, 0.5f, 0.28953221440315247f, 0.532713770866394f,
			0.7756195664405823f, 7.0f, 4.0f, 3.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 7.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0791095495223999f}},
	{2,
		{1.0f, 0.0f, 0.0f, 0.0f, 0.12995222210884094f, 0.0006103515625f, 0.9828658103942871f, 0.7857142686843872f,
			0.26937785744667053f, 0.8668570518493652f, 0.5634384155273438f, 0.9686327576637268f, 0.8985323309898376f,
			0.7296821475028992f, 0.8896356225013733f, 0.9684203863143921f, 0.48422303795814514f, 0.09553854912519455f,
			0.006539424881339073f, 0.0f, 1.0f, 1.0f, 3.0f, 0.5f, 0.28953221440315247f, 0.532713770866394f,
			0.7756195664405823f, 7.0f, 4.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 7.0f, 1.0f, 1.0f, 2.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.36579781770706177f}},
};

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
	for (i = 0; i < (int) (sizeof(bj_factory) / sizeof(bj_factory[0])); i++)
	{
		memcpy(bj_mem_slots[bj_factory[i].slot], bj_factory[i].param, BJ_MEMORY_ACTIVE * sizeof(float));
		bj_mem_occupied[bj_factory[i].slot] = 1;
	}
	bj_mem_autoseeded = 1;
}

/* Factory slot 1 (hammond1.mem) is the default panel; the
 * editor's post-sync call must not overwrite it with host state.
 * Kept as a no-op for API compatibility. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

/* Seed factory slots 1..2 if no slot is occupied yet, so host
 * program-change recall works before the editor is opened. */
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

/* Sequencer seam: libbrighton references these; the Hammond has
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
	synth->flags |= MEM_LOADING;
	memset(&event, 0, sizeof(event));
	/* Panel mapping as brightonRoutines.c (bj_memory.c)
	 * loadMemory: find which panel hosts each memory index
	 * (Hammond: Options 0..26, Harmonics 27..35,
	 * Modulations 36..49, Volume 50), skip display devices and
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
 * brightonHammond.c arrives here as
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
 * operator = CC number. (Hammond panel has no mod wheel.) */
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
 * raw device value (drawbar levels 0..7, rockers, rotaries),
 * easier to take raw than to invert the dispatch scaling of
 * every routine (doSlider sends cont*8+value).
 * hammondCallback updates synth->mem.param before the routine
 * runs, so diffing devices 0..50 after every event pump and
 * forwarding changes as controller 0x1002 / operator =
 * device index / value = raw*1000000 makes host parameters
 * track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */
static float bj_mem_snapshot[BJ_MEMORY_ACTIVE];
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
	for (i = 0; i < BJ_MEMORY_ACTIVE; i++)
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
 * memory buttons load/save (factory slots 1..2). */
void
bjSetMemoryLocation(int location)
{
	if (location >= 0 && location < BJ_MEMORY_SLOTS)
	{
		bj_synth.bank = 0;
		bj_synth.location = location;
	}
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
	return bjMemoryTarget(&hammondApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&hammondApp, panel, device);
}
