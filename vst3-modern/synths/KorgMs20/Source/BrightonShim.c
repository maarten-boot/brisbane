/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonMS20.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and
 * bristolMidiSendMsg() forwarding to the JUCE processor instead of a
 * socket to the Bristol engine. The MS-20 keyboard/mods panels and patch jacks use the same seam. The
 * key tables come from the real brightonKeyboards.h, included below
 * exactly as brighton.c includes it (libbrighton references).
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

extern brightonApp ms20App;
#include "bj_controls.h" /* bjAppIsSwitch */

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonMS20.c's ms20Init() expects to find. */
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
	/* OPERATIONAL is set by brightonMS20.c ms20Configure() itself;
	 * pre-setting it would make ms20Configure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36; /* ms20Configure sets 36 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "ms20");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &ms20App;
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

/* brightonMS20.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonMS20.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* No Bristol factory memories exist for the MS-20 (no
 * memory/ms20/ in 0.60.11, no engine): slots 0..4 are seeded
 * with finished presets (slot 0 = startup default, sounding;
 * ms20Configure loads slot 0). Seeded only when no slot is
 * occupied, so user memories from a DAW project are never
 * overwritten. Empty slot = FRE (load returns -1), as Bristol.
 * Stored output-device value = linked input operator, 0 =
 * unpatched (ms20IOSelect). */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{1.0f, 0.5f, 2.0f, 0.0f, 1.0f, 0.5f, 2.0f, 0.5f, 0.8f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.75f, 0.3f,
			0.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.4f, 0.7f, 0.3f, 0.5f, 0.0f, 1.0f, 0.5f, 0.5f, 0.8f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* finished preset 0: startup default (sounding) */
	{1,
		{1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.5f, 1.0f, 0.5f, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.5f,
			0.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.25f, 0.2f, 0.2f, 0.5f, 0.0f, 1.0f, 0.5f, 0.5f,
			0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* finished preset 1: bass */
	{2,
		{3.0f, 0.3f, 2.0f, 0.0f, 2.0f, 0.52f, 2.0f, 0.5f, 0.8f, 0.4f, 0.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.85f, 0.4f,
			0.0f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.4f, 0.7f, 0.3f, 0.5f, 0.0f, 1.0f, 0.5f, 0.5f, 0.8f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* finished preset 2: PWM lead, MG vibrato */
	{3,
		{1.0f, 0.5f, 2.0f, 0.0f, 1.0f, 0.5f, 2.0f, 0.5f, 0.8f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.7f,
			0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.4f, 0.8f, 0.3f, 0.5f, 0.0f, 1.0f, 0.5f, 0.5f, 0.8f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* finished preset 3: S&H -> LPF cutoff patch */
	{4,
		{1.0f, 0.5f, 2.0f, 0.0f, 1.0f, 0.5f, 2.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6f, 0.3f,
			0.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.4f, 0.7f, 0.3f, 0.8f, 0.0f, 1.0f, 0.5f, 0.5f, 0.8f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* finished preset 4: white noise -> EXT IN patch */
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

/* Factory slot 0 (finished preset) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the MS-20 has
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
	/* brightonMS20.c ms20Memory/ms20PanelSelect track the
	 * last button in dispatch[].other1 and check it against
	 * -1, but ms20Init never initialises it (malloc garbage,
	 * in practice 0 = device 0, so the first memory click
	 * would zero knob 0). Finished in the platform layer:
	 * initialise once, before any memory button can run
	 * (ms20Configure loads slot 0 at startup). */
	{
		static int bj_dispatch_init = 0;
		if (!bj_dispatch_init && synth->dispatch)
		{
			bj_dispatch_init = 1;
			synth->dispatch[80].other1 = -1; /* MEM_START */
			synth->dispatch[80].other2 = 0;
			synth->dispatch[94].other1 = -1; /* MEM_START+14 */
			synth->dispatch[94].other2 = 0;
			synth->dispatch[95].other1 = 0; /* MEM_START+15 */
			synth->dispatch[95].other2 = 0;
		}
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
	/* brightonMS20.c ms20Callback does not check MEM_LOADING,
	 * so dispatching every stored device as a click would
	 * select/connect jacks at random (unfinished Bristol).
	 * Finished here in the platform layer: knobs 0..39 are
	 * set as values; patch links are rebuilt by simulating
	 * the verbatim ms20IOSelect click sequence (clear every
	 * output, then output-click + input-click per stored
	 * link), which also redraws the cables and sends the
	 * 100/101 seam messages to the processor. */
	for (i = 0; i < 40 && i < count; i++)
	{
		event.type = BRIGHTON_FLOAT;
		event.value = synth->mem.param[i];
		brightonParamChange(synth->win, synth->panel, i, &event);
	}
	{
		float links[16];
		int o;
		for (o = 0; o < 16; o++)
		{
			links[o] = (40 + o < count) ? synth->mem.param[40 + o] : 0;
		}
		for (o = 0; o < 16; o++)
		{
			event.type = BRIGHTON_FLOAT;
			event.value = 0;
			brightonParamChange(synth->win, synth->panel, 40 + o, &event);
		}
		for (o = 0; o < 16; o++)
		{
			int in = (int) links[o];
			if (in < 1 || in > 17)
			{
				continue;
			}
			event.type = BRIGHTON_FLOAT;
			event.value = 1;
			brightonParamChange(synth->win, synth->panel, 40 + o, &event);
			/* Patch inputs are BRIGHTON_CHECKBUTTONs:
			 * brightonButton.c ignores PARAMCHANGE
			 * callbacks for them (only a mouse release
			 * inside the device calls back), so simulate
			 * that release directly on the device. This
			 * runs the verbatim ms20IOSelect connect
			 * path and redraws the cable. */
			{
				brightonDevice *dev = (brightonDevice *) synth->win->app->resources[synth->panel].devlocn[60 + in].dev;
				brightonEvent rel;
				memset(&rel, 0, sizeof(rel));
				rel.command = BRIGHTON_BUTTONRELEASE;
				rel.x = dev->x + dev->width / 2;
				rel.y = dev->y + dev->height / 2;
				dev->configure(dev, &rel);
			}
		}
		/* Restore stored values the click sequence rewrote
		 * (input button states), keeping mem.param exact
		 * for saveMemory. Output values already hold the
		 * linked input operator via ms20IOSelect. */
		for (i = 56; i < count; i++)
		{
			synth->mem.param[i] = bj_mem_slots[location][i];
		}
	}
	synth->flags &= ~MEM_LOADING;
	return 0;
}

/* Memory up/down scan: brightonMS20.c dispatch[96/97] carry
 * ms20Memory controllers 3/4, but devices 96/97 are alpha
 * displays, which never call back on mouse clicks in
 * libbrighton -- the scan is unreachable in Bristol
 * (unfinished). Finished in the platform layer: clicking
 * the upper display scans up, the lower scans down
 * (BrightonBackend.c bjMouse), running the same scan loop
 * as ms20Memory cases 3/4. */
void
bjMemoryScan(int dir)
{
	guiSynth *synth = &bj_synth;
	int tries;
	if (synth->win == 0 || synth->mem.param == 0)
	{
		return;
	}
	for (tries = 0; tries < BJ_MEMORY_SLOTS; tries++)
	{
		synth->location += (dir >= 0) ? 1 : -1;
		if (synth->location > 999)
		{
			synth->location = 0;
		}
		if (synth->location < 0)
		{
			synth->location = 999;
		}
		if (loadMemory(synth, "ms20", 0, synth->location, synth->mem.active, 0, 0) == 0)
		{
			break;
		}
	}
	displayText(synth, "PRG", synth->location, 97);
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

/* The engine seam: every panel/keyboard/mod change in
 * brightonMS20.c arrives here as
 * (controller, operator, value), the same triple Bristol sends
 * to its engine. Forward to JUCE. */
int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	(void) chan;
	/* brightonMS20.c knob dispatch controller/operator are
	 * uninitialized (malloc, never assigned -- no engine);
	 * forward only the known seam messages: 100/101 patch
	 * link/unlink (ms20IOSelect), 127 MIDI channel, keyboard
	 * KEYON/KEYOFF/PITCH. Knob values arrive via the
	 * 0x1002 mem.param diff above. */
	if (controller == 100 || controller == 101 || controller == 127 || controller == 0xd00 || controller == 0xe00
		|| controller == 0xf00)
	{
		if (bj_midi_fn)
		{
			bj_midi_fn(controller, oper, value);
		}
	}
	return 0;
}

/* Panel-memory diff forward: brightonMS20.c never assigns
 * controller/operator for the 36 knobs (no engine), so
 * mem.param is the only authoritative knob value. Diffing
 * devices 0..39 after every event pump and forwarding
 * changes as controller 0x1002 / operator = device index /
 * value = raw*16383/4 (raw range 0..3, waveform/scale)
 * makes host parameters track the panel exactly, including
 * memory loads. Patch outputs/inputs 40..78 are excluded:
 * mem.param[output] holds the linked input operator and
 * 1.0 transiently while a jack is selected; patch state
 * arrives through the 100/101 seam messages instead.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */
static float bj_mem_snapshot[98];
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
	for (i = 0; i < 40; i++)
	{
		float v;
		v = bj_synth.mem.param[i];
		if (v != bj_mem_snapshot[i])
		{
			bj_mem_snapshot[i] = v;
			if (bj_midi_fn)
			{
				int iv = (int) (v * 16383.0f / 4.0f);
				if (iv < 0)
				{
					iv = 0;
				}
				if (iv > 16383)
				{
					iv = 16383;
				}
				bj_midi_fn(0x1002, i, iv);
			}
		}
	}
}

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	/* Mod wheel (modCallback index 1) uses bristolMidiControl;
	 * forward as controller 0x1001 with the operator preserved
	 * for completeness (distinct id). */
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
	return bjMemoryTarget(&ms20App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&ms20App, panel, device);
}
