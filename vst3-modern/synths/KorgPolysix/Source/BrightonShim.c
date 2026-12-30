/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonPoly6.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp poly6App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonPoly6.c's poly6Init() expects to find. */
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
	/* OPERATIONAL is set by brightonPoly6.c poly6Configure() itself;
	 * pre-setting it would make polyConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36; /* poly6Configure sets 36 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "poly");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &poly6App;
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

/* brightonPoly6.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonPoly6.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memory, decoded verbatim from memory/poly/
 * poly*.mem in Bristol 0.60.11 (72-byte header with algo "poly",
 * then device floats in locations-table order; ACTIVE_DEVS = 33).
 * brightonPoly6.c loadMemory asks for algo "poly", so every
 * poly*.mem file passes Bristol's algo check and is seeded at its
 * filename slot: 0, 11-14, 21-28, 88 (14 presets). poly0.mem has
 * only 32 floats (all zero; padded with 0) and poly88.mem has 56
 * floats from a wider panel layout (first 33 read, as Bristol's
 * loadMemory reads ACTIVE_DEVS floats); both seeded as-is,
 * documented in README.txt. poly6Configure loads slot 11 at
 * startup (bank 10, location 1; initmem 11). Seeded only when no
 * slot is occupied, so user memories from a DAW project are never
 * overwritten. Empty slot = FRE (load returns -1), as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* poly0.mem algo "poly" 32 floats */
	{11,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 2.0f, 0.957055986f, 0.347578466f, 0.0f, 0.0f, 0.749809742f,
			0.0607413948f, 0.1842466f, 1.0f, 0.475890011f, 0.433214247f, 0.626366913f, 0.145074889f, 0.0f, 0.0f, 1.0f,
			0.0f, 0.0607413948f, 0.129952222f, 0.196850389f, 0.0f, 0.590551198f, 0.334523767f, 0.196850389f, 0.0f,
			0.818428099f, 1.0f, 0.0647583008f, 0.0f}}, /* poly11.mem algo "poly" 33 floats */
	{12,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 1.0f, 0.872934699f, 0.347578466f, 0.0f, 0.0f, 0.749809742f,
			0.0607413948f, 0.0217706468f, 0.0f, 0.000380523648f, 0.737285316f, 0.367830038f, 0.227255926f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.0607413948f, 0.129952222f, 0.196850389f, 0.0f, 0.590551198f, 0.334523767f, 0.196850389f, 0.0f,
			0.818428099f, 2.0f, 0.0647583008f, 0.0f}}, /* poly12.mem algo "poly" 33 floats */
	{13,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 1.0f, 0.872934699f, 0.347578466f, 0.0f, 0.0f, 0.749809742f,
			0.0607413948f, 0.0217706468f, 0.0f, 0.000380523648f, 0.888797462f, 0.367830038f, 0.103199936f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.0607413948f, 0.129952222f, 0.0163364299f, 0.000610351562f, 0.590551198f, 0.334523767f,
			0.196850389f, 0.0f, 0.818428099f, 2.0f, 0.0647583008f, 0.0f}}, /* poly13.mem algo "poly" 33 floats */
	{14,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 2.0f, 0.668667018f, 0.668667018f, 0.0f, 0.0f, 0.25884521f,
			0.598297656f, 0.214285716f, 1.0f, 0.140639395f, 0.317368865f, 0.870047808f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.03125f, 0.174511716f, 0.14902842f, 0.00722266827f, 0.0f, 0.590551198f, 0.334523767f, 0.0714285746f, 0.0f,
			0.727190614f, 1.0f, 0.230775967f, 0.0f}}, /* poly14.mem algo "poly" 33 floats */
	{21,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 3.0f, 0.847428679f, 0.833115637f, 0.0f, 0.0f, 0.206711292f, 0.0f,
			0.69266665f, 0.0f, 0.553013504f, 0.507903337f, 0.488646567f, 0.404979318f, 0.0f, 0.0f, 1.0f, 0.967507243f,
			1.0f, 1.0f, 0.0f, 0.250190258f, 1.0f, 0.957658231f, 0.330061048f, 0.0f, 0.818428099f, 2.0f, 0.0229996238f,
			0.0f}}, /* poly21.mem algo "poly" 33 floats */
	{22,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 3.0f, 0.353273422f, 0.334523767f, 1.0f, 0.0f, 0.512970209f,
			0.0372762941f, 0.0f, 1.0f, 0.331779927f, 0.472234398f, 0.484223038f, 0.494134575f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.967507243f, 0.99778223f, 0.0f, 0.0f, 0.135634467f, 1.0f, 0.0f, 0.0f, 0.831651747f, 1.0f, 0.0f,
			0.0f}}, /* poly22.mem algo "poly" 33 floats */
	{23,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 3.0f, 0.957055986f, 0.357142866f, 1.0f, 0.0f, 0.475568086f,
			0.0607413948f, 0.135634467f, 1.0f, 0.13611567f, 0.479872406f, 0.884011924f, 0.430789173f, 0.0f, 0.0f, 1.0f,
			0.571048021f, 0.0607413948f, 0.748412728f, 0.321238309f, 0.186520115f, 0.925264657f, 0.817485631f,
			0.525809824f, 0.0f, 0.818428099f, 1.0f, 0.0647583008f, 0.0f}}, /* poly23.mem algo "poly" 33 floats */
	{24,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 0.0f, 0.74115479f, 0.310337901f, 1.0f, 0.0f, 0.668667018f,
			0.0607413948f, 0.275523961f, 2.0f, 0.357142866f, 0.160547584f, 0.486035854f, 0.445705622f, 0.0f, 1.0f, 0.0f,
			0.0106868474f, 0.938135862f, 0.967507243f, 0.0f, 0.0f, 0.964475989f, 0.991798103f, 0.0396572053f, 0.0f,
			0.818428099f, 1.0f, 0.0647583008f, 0.0f}}, /* poly24.mem algo "poly" 33 floats */
	{25,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 3.0f, 0.957055986f, 0.173032969f, 1.0f, 0.0f, 0.862987578f,
			0.0607413948f, 0.0f, 1.0f, 0.13611567f, 0.803843141f, 0.884011924f, 0.176543936f, 0.0f, 0.0f, 1.0f,
			0.0166937802f, 0.85676235f, 0.0193982851f, 0.0160406716f, 0.0f, 0.925264657f, 0.817485631f, 0.0f, 0.0f,
			0.818428099f, 1.0f, 0.362653017f, 0.0f}}, /* poly25.mem algo "poly" 33 floats */
	{26,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 1.0f, 0.654965341f, 0.310337901f, 1.0f, 0.0f, 0.257620364f, 0.0f,
			0.917725146f, 0.0f, 0.0f, 0.794369221f, 1.0f, 0.384224653f, 0.0f, 0.0f, 1.0f, 0.0106868474f, 0.191666618f,
			0.0f, 1.0f, 0.0f, 0.964475989f, 1.0f, 0.0268690679f, 0.0f, 0.818428099f, 1.0f, 0.155762061f,
			0.0f}}, /* poly26.mem algo "poly" 33 floats */
	{27,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 3.0f, 0.847428679f, 0.833115637f, 0.0f, 0.0f, 0.206711292f, 0.0f,
			0.69266665f, 0.0f, 0.553013504f, 0.507903337f, 0.488646567f, 0.404979318f, 0.0f, 0.0f, 1.0f, 0.967507243f,
			1.0f, 1.0f, 0.0f, 0.250190258f, 1.0f, 0.957658231f, 0.330061048f, 0.0f, 0.818428099f, 2.0f, 0.0229996238f,
			0.298619211f}}, /* poly27.mem algo "poly" 33 floats */
	{28,
		{0.992248118f, 0.5f, 0.503937006f, 2.0f, 0.0f, 0.353273422f, 0.334523767f, 1.0f, 0.0f, 0.423928618f,
			0.0372762941f, 0.00123984658f, 0.0f, 0.0879188254f, 0.0972384214f, 0.490043312f, 0.255538464f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.255538464f, 0.0f, 0.0f, 0.0f, 0.315890104f, 0.0f, 0.0f, 0.0f, 0.831651747f, 1.0f,
			0.152571321f, 0.0f}}, /* poly28.mem algo "poly" 33 floats */
	{88,
		{2.0f, 1.0f, 1.0f, 0.488989741f, 3.0f, 1.0f, 1.0f, 0.481871128f, 1.0f, 1.0f, 1.0f, 0.5f, 2.0f, 0.0f, 1.0f, 0.0f,
			0.490913004f, 0.0f, 0.0f, 0.0f, 0.11985752f, 0.0f, 0.0f, 0.0178427473f, 0.169726208f, 0.0f, 0.0f,
			0.97165215f, 1.0f, 0.0f, 2.0f, 0.958610535f, 0.0f}}, /* poly88.mem algo "poly" 56 floats */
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

/* Factory slot 11 (poly11.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the Polysix has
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

/* The engine seam: every panel/keyboard/mod change in brightonPoly6.c
 * and brightonKeyboards.h arrives here as (controller, operator, value),
 * the same triple Bristol sends to its engine. Forward to JUCE. */
int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	(void) chan;
	/* Dual-purpose panel devices whose own value never reaches
	 * the engine seam: MasterVolume (0) and Amp-Gain (29) only
	 * send their product (6,4) via poly6Gain; Amp-Env/Gate (28)
	 * only sends the resulting ADSR shape (6,0..3); the amp env
	 * knobs (24..27) only send (6,0..3) when Gate is off, so a
	 * memory load with Gate on would never report them. Forward
	 * the panel memory values (already updated by poly6Callback
	 * before the routine runs) as controller 0x1002, operator =
	 * device index, value 0..16383, so host parameters track the
	 * panel exactly. AmpGate is forwarded before (6,0) so the
	 * processor can tell gate shape from env knob values.
	 * Platform-layer seam only; panel code is verbatim. */
	if (bj_midi_fn && bj_synth.mem.param && controller == 6 && oper == 0)
	{
		bj_midi_fn(0x1002, 28, bj_synth.mem.param[28] ? 16383 : 0);
	}
	if (bj_midi_fn)
	{
		bj_midi_fn(controller, oper, value);
	}
	if (bj_midi_fn && bj_synth.mem.param && controller == 6 && (oper == 4 || oper == 0))
	{
		int i;
		bj_midi_fn(0x1002, 0, (int) (bj_synth.mem.param[0] * 16383.0f));
		bj_midi_fn(0x1002, 29, (int) (bj_synth.mem.param[29] * 16383.0f));
		for (i = 24; i <= 27; i++)
		{
			bj_midi_fn(0x1002, i, (int) (bj_synth.mem.param[i] * 16383.0f));
		}
	}
	return 0;
}

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	/* Mods wheels: poly6ModCallback sends the mod wheel as
	 * bristolMidiControl (fd, chan, 0, 1, mod); the pitch wheel
	 * goes through bristolMidiSendMsg as BRISTOL_EVENT_PITCH
	 * (0xf00), already scaled by the BendDepth knob,
	 * value 0..127. Forward as controller 0x1001 with the operator
	 * preserved: the panel dispatch also uses controller 0/1/2
	 * (osc/sub/LFO groups), so a distinct id avoids ambiguity. */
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
		/* as brightonPoly6.c's Load button (poly6Memory case 17): loadMemory,
		 * then fixModes: mono if memory 18 is set, else poly (the mode
		 * buttons stay silent while loading), then poly6Hold (memory 17) */
		int r = loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0);
		if (r == 0)
		{
			bristolMidiSendMsg(0, bj_synth.sid, 126, bj_synth.mem.param[18] != 0 ? 7 : 8, 1);
			bristolMidiSendMsg(
				0, bj_synth.sid, 127, 0, 0x0c00 /* BRISTOL_HOLD */ | (bj_synth.mem.param[17] != 0 ? 1 : 0));
		}
		return r;
	}
}

/* Brisbane P4.7 presets (BjPresets.h): memory index -> panel device, Bristol's loadMemory walk
 * (bj_memory.c); 0 when the value sets no device. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	return bjMemoryTarget(&poly6App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&poly6App, panel, device);
}
