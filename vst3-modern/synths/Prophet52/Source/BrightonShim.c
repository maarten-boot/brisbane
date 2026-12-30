/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonProphet52.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp prophet52App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonProphet52.c's prophet52Init() expects to find. */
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
	/* OPERATIONAL is set by brightonProphet52.c prophet52Configure() itself;
	 * pre-setting it would make prophetConfigure return early and the
	 * keyboard panel would never be exposed. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "prophet52");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &prophet52App;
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

/* brightonProphet52.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonProphet52.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from
 * memory/prophet52/prophet52<slot>.mem in Bristol 0.60.11
 * (72-byte header, then device floats in locations-table order;
 * ACTIVE_DEVS = 51, devices 47-50 are the Chorus knobs).
 * Bristol ships 64 files in that folder, but only 10 carry the
 * "prophet52" algo string in their header (slots 11, 12, 13, 14,
 * 55, 881, 882, 884, 885, 886). The other 54 are Prophet-5
 * memories (algo "prophet", 47 active devices) copied into the
 * folder; Bristol's own loadMemory (brightonRoutines.c) rejects
 * them on the algo-string check and the panel shows FRE, exactly
 * as an empty slot. They are therefore NOT seeded here either:
 * seeding them would invent chorus values Bristol never loads.
 * Slot 14 carries only 49 floats (active=49 in its header);
 * Bristol's short read would leave Chorus-Phase/Gain at whatever
 * the panel already had, so they are seeded 0.0 here.
 * prophet52Configure loads slot 11 at startup. Seeded only when
 * no slot is occupied, so user memories from a DAW project are
 * never overwritten. Empty slot = FRE, as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.2204724f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.9930176f, 0.0f, 1.0f, 1.0f, 0.6629847f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.7705916f, 0.0f, 0.0f, 0.9448819f, 1.0f, 1.0f, 0.0f, 0.8141988f, 0.0f, 0.1021866f, 0.0006103516f, 1.0f,
			0.4893128f, 0.1073331f, 0.5f, 0.9543813f, 0.05511811f, 0.5399321f, 0.05511811f, 0.5590551f}},
	{12,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.2204724f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.9930176f, 0.0f, 1.0f, 1.0f, 0.6629847f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.7705916f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.8141988f, 0.0f, 0.1021866f, 0.0006103516f, 0.3070866f,
			0.1031999f, 0.1732284f, 0.5f, 0.9922481f, 0.05511811f, 0.5855601f, 0.05511811f, 0.6062992f}},
	{13,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.2204724f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.9930176f, 0.0f, 1.0f, 1.0f, 0.6629847f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.7705916f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.919007f, 0.0f, 0.3212383f, 0.0006103516f, 0.3070866f,
			0.1031999f, 0.1338583f, 0.5f, 0.7969236f, 0.03937008f, 0.7376537f, 0.03937008f, 0.7637795f}},
	{14,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.6629847f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.7705916f, 0.0f, 0.2728094f, 0.05781221f, 0.02003427f, 1.0f, 0.07870035f, 0.2954285f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.8400087f, 0.1073331f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{55,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.2204724f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.9930176f, 0.0f, 1.0f, 1.0f, 0.6629847f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.7705916f, 0.0f, 0.0f, 0.953125f, 0.2263939f, 1.0f, 0.0f, 0.919007f, 0.1126813f, 0.3212383f, 0.0006103516f,
			0.3070866f, 0.2540597f, 0.1338583f, 0.5f, 0.2142857f, 0.03937008f, 0.1139444f, 0.1073331f, 0.3345238f}},
	{881,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.5786512f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.8801425f, 0.1073331f, 0.5f, 1.0f, 0.1098246f, 0.1783812f, 0.8700478f,
			0.6549653f}},
	{882,
		{1.0f, 0.7395732f, 1.0f, 1.0f, 0.0f, 0.1371284f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			4.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 0.0f, 1.0f, 0.1299522f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 1.0f, 0.0f, 0.3975376f, 0.5786512f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 1.0f, 0.1490284f, 0.03552403f, 0.1207115f,
			0.6549653f}},
	{884,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.1182335f, 0.1299522f, 0.0f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f, 0.1490284f, 0.03552403f,
			0.1207115f, 0.6549653f}},
	{885,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.1182335f, 0.1299522f, 0.8184281f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f, 0.1490284f, 0.2142857f,
			0.06151704f, 0.6549653f}},
	{886,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.1247068f, 0.0f, 1.0f, 0.0f, 0.01092792f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.0f, 0.0659184f, 0.8575234f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f, 0.1490284f, 0.2142857f,
			0.06151704f, 0.6549653f}},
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

/* Factory slot 11 (prophet5211.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the Prophet-52 has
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

/* The engine seam: every panel/keyboard/mod change in brightonProphet52.c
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
	return bjMemoryTarget(&prophet52App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&prophet52App, panel, device);
}
