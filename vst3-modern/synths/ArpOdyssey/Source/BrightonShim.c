/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonOdyssey.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and
 * bristolMidiSendMsg() forwarding to the JUCE processor instead of a
 * socket to the Bristol engine. Keyboard/mod-wheel callbacks and the
 * key tables come from the real brightonKeyboards.h, included below
 * exactly as brighton.c includes it.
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

extern brightonApp odysseyApp;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonOdyssey.c's odysseyInit() expects to find. */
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
	/* OPERATIONAL is set by brightonOdyssey.c odysseyConfigure() itself;
	 * pre-setting it would make odysseyConfigure return early and the
	 * keyboard panel would never be exposed. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "odyssey");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &odysseyApp;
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

/* brightonOdyssey.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonOdyssey.c
 * shows "FREE MEM", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from memory/odyssey/
 * odyssey<slot>.mem in Bristol 0.60.11 (72-byte header with count
 * 60, then 60 device floats in locations-table order; the panel
 * has DEVICE_COUNT/ACTIVE_DEVS = 61, so device 60 VCO2-Dual is
 * seeded as 1.0 = dual off, the Bristol engine default, since it
 * is absent from the files). Slots as brightonOdyssey.c addresses
 * them (bank*10+location): 1, 11-15, 21, 88 (8 files shipped;
 * odysseyConfigure loads slot 11 at startup). Device 54 is -6.0
 * and device 59 is 1.0 in every file, seeded as-is exactly as
 * Bristol dispatches them (54 nonzero = multitrig off, 59 = PPC
 * Sharp on). Slot 88 is a damaged all -1 memory in the Bristol
 * tree, seeded as-is. Seeded only when no slot is occupied, so
 * user memories from a DAW project are never overwritten. Empty
 * slot = FRE, as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{1,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.2678571f, 0.5535715f, 0.5f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.03571427f, 0.0f,
			0.7857143f, 0.0535714f, 0.375f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.4285714f, 0.2857143f, 0.0f, 0.2321429f,
			1.0f, 0.0f, 0.0f, 0.7321429f, 0.5357143f, 0.75f, 0.5892857f, 0.0f, 0.2678571f, 0.375f, 0.2857143f,
			0.8035715f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.01785713f, 0.5892857f, 0.375f,
			0.2142857f, 0.0f, 0.1428571f, 1.0f, -6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{11,
		{0.0714286f, 0.0f, 0.0714286f, 0.0f, 1.0f, 0.8214285f, 0.4928572f, 0.4928572f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 0.75f, 0.3571429f, 0.5f, 0.5607142f, 1.0f, 1.0f, 0.0f, 0.0f, 0.6785715f, 0.0f, 0.0f, 0.6428571f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.75f, 0.8571429f, 0.0f, 0.0f, 0.2142857f, 1.0f, 0.0714286f, 0.6964285f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.03571427f, 0.6535433f, 0.25f, 0.1259843f, 0.0714286f, 0.08928573f,
			1.0f, -6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{12,
		{0.0714286f, 0.0f, 0.0f, 0.03571427f, 1.0f, 0.7321429f, 0.4928572f, 0.5f, 1.0f, 0.0f, 1.0f, 1.0f, 0.08928573f,
			0.0f, 0.375f, 0.1428571f, 0.5f, 0.5607142f, 1.0f, 1.0f, 0.0f, 0.0f, 0.6785715f, 0.0f, 0.0f, 0.6428571f,
			1.0f, 0.0f, 0.0f, 0.0f, 0.8035715f, 0.625f, 0.0f, 0.0f, 0.4285714f, 1.0f, 0.2857143f, 0.125f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0714286f, 0.6535433f, 0.25f, 0.1259843f, 0.2142857f,
			0.08928573f, 1.0f, -6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{13,
		{0.1071429f, 0.0f, 0.2321429f, 0.1785714f, 1.0f, 0.7321429f, 0.4928572f, 0.5f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 0.6428571f, 0.3571429f, 0.5f, 0.5f, 1.0f, 1.0f, 0.0f, 0.0f, 0.6785715f, 0.0f, 0.0f, 0.6428571f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.875f, 1.0f, 0.0f, 0.0f, 0.5357143f, 1.0f, 0.2857143f, 0.3928571f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.1785714f, 0.625f, 0.08928573f, 0.1259843f, 0.2142857f, 0.08928573f,
			1.0f, -6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{14,
		{0.0f, 0.0f, 0.0629921f, 0.0f, 0.0f, 0.9107143f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0629921f, 0.0f, 1.0f,
			0.08928573f, 0.5f, 0.6142857f, 1.0f, 1.0f, 0.0f, 0.0f, 0.6785715f, 0.0f, 0.0f, 0.03149605f, 1.0f, 0.0f,
			0.0f, 1.0f, 0.625f, 0.8928571f, 0.125f, 0.0f, 0.9464286f, 0.9922481f, 0.03571427f, 0.9464286f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.8035715f, 0.1428571f, 0.1259843f, 0.0f, 0.6535433f, 1.0f,
			-6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{15,
		{0.0f, 0.0f, 0.0629921f, 0.0f, 0.7795275f, 0.511811f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0629921f, 0.0f,
			0.7795275f, 0.511811f, 0.5f, 0.6142857f, 1.0f, 1.0f, 1.0f, 0.0f, 0.6785715f, 0.0f, 0.0f, 0.03149605f, 1.0f,
			0.0f, 0.0f, 1.0f, 0.625f, 0.8928571f, 0.0f, 0.0f, 0.5357143f, 0.9922481f, 0.0f, 0.9293169f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.6535433f, 0.1428571f, 0.1259843f, 0.0f, 0.6535433f, 1.0f,
			-6.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{21,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.2678571f, 0.5535715f, 0.5178571f, 0.5714285f, 1.0f, 1.0f, 0.0f, 1.0f, 0.03571427f,
			0.0f, 0.7857143f, 0.0535714f, 0.5178571f, 0.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.4285714f, 0.2857143f, 0.0f,
			0.08928573f, 1.0f, 0.0f, 0.0f, 0.0f, 0.6607143f, 0.7678571f, 0.03571427f, 0.03571427f, 1.0f, 0.2142857f,
			0.125f, 0.9464286f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.01785713f, 0.1964286f, 0.375f,
			0.2142857f, 0.0535714f, 0.1428571f, 0.0f, -6.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}},
	{88,
		{-0.8363636f, -1.0f, -0.8181818f, -0.7818182f, -0.8181818f, -0.8181818f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,
			-1.0f, -1.0f, 0.6727273f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,
			-1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,
			-1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,
			-1.0f, 0.0f, 0.0f, 0.0f, 1.0f}},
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

/* Factory slot 11 (odyssey11.mem) is the default panel; the
 * editor's post-sync call must not overwrite it with host state.
 * Kept as a no-op for API compatibility. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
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

/* Sequencer seam: libbrighton references these; the Odyssey has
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

/* The engine seam: every panel/keyboard/mod change in brightonOdyssey.c
 * and brightonKeyboards.h arrives here as (controller, operator, value),
 * the same triple Bristol sends to its engine. Forward to JUCE. */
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

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	/* Mod wheel: brightonKeyboards.h sends (fd, chan, 0, 1, cc1value).
	 * Forward as controller 0x1001: the Pro-One panel dispatch also
	 * uses controller 1 (osc B group), so a distinct id avoids any
	 * ambiguity in the processor. */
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
	return loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0);
}

/* Brisbane P4.7 presets (BjPresets.h): memory index -> panel device, Bristol's loadMemory walk
 * (bj_memory.c); 0 when the value sets no device. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	return bjMemoryTarget(&odysseyApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&odysseyApp, panel, device);
}
