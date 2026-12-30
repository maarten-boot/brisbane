/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonTrilogy.c + brightonStratus.c (compiled verbatim) talk
 * to the Bristol engine through the guiSynth/guimain app layer
 * that brighton.c + brightonRoutines.c provide in the standalone
 * GUI. This file provides that same layer for the plugin: one
 * guiSynth (stratusInit creates the second/ODC copy itself),
 * findSynth/displayText with brightonRoutines semantics, memory
 * load/save backed by in-process slots persisted through host
 * state, and bristolMidiSendMsg() forwarding to the JUCE
 * processor instead of a socket. initConnection hands out two
 * sids (synth + ODC) as Bristol does. The key tables come from
 * the real brightonKeyboards.h, included below exactly as
 * brighton.c includes it.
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
extern brightonApp trilogyApp;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;
static float bj_mem_snapshot[BJ_MEMORY_ACTIVE];
static int bj_mem_snapshot_valid = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonTrilogy.c/brightonStratus.c's stratusInit() expects to find. */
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
	/* OPERATIONAL is set by stratusConfigure() itself;
	 * pre-setting it would make it return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 24; /* stratusConfigure sets 24 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "trilogy");
	bj_synth.resources = &trilogyApp;
	/* voices = BRISTOL_VOICECOUNT makes stratusInit() set the
	 * synth section to 6 voices and the ODC to full count. */
	bj_synth.voices = BRISTOL_VOICECOUNT;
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
	/* No socket. stratusInit() connects twice, synth section
	 * first then ODC; hand out sids 5 and 10 so the chan
	 * argument of every dispatch identifies its section. */
	static int nextSid = 5;
	(void) g;
	(void) synth;
	if (nextSid == 5)
	{
		nextSid = 10;
		return 5;
	}
	nextSid = 5;
	return 10;
}

/* stratusConfigure() calls configureGlobals() (defined in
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
 * memory/trilogy/trilogy{11,15,16,17,18}.mem in Bristol
 * 0.60.11: 72-byte header (algo "trilogy", count 87, active
 * 70) then 70 device floats in memory order.
 * trilogy12/13/14.mem carry algo "stratus": Bristol's
 * loadMemory algo check rejects them for the trilogy panel
 * (resources name "trilogy"), so they are NOT seeded - those
 * slots read FRE exactly as in Bristol. Seeded only when no
 * slot is occupied, so user memories from a DAW project are
 * never overwritten. Empty slot = FRE (load returns -1). */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{1.0f, 0.09259259700775146f, 0.5185185074806213f, 1.0f, 0.7857142686843872f, 0.08853749930858612f,
			0.8765411376953125f, 0.0f, 0.2692365050315857f, 0.10733311623334885f, 1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 0.0f,
			12.0f, 0.42589253187179565f, 0.5f, 1.0f, 0.0f, 0.7736061215400696f, 0.0f, 0.0f, 0.825488269329071f,
			0.5843334794044495f, 0.046875f, 0.12444204837083817f, 0.8241103291511536f, 1.0f, 0.0f, 0.5258098244667053f,
			0.13486699759960175f, 0.1697262078523636f, 0.7857142686843872f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1950748860836029f, 0.5f, 0.30098456144332886f, 0.6332927346229553f,
			0.4347427189350128f, 0.29861921072006226f, 1.0f, 0.5f, 0.5f, 0.5f, 0.0f, 1.0f, 4.0f, 0.2142857164144516f,
			0.44937968254089355f, 0.05551392585039139f, 0.3146269917488098f, 0.348487913608551f, 0.3692510426044464f,
			0.0f, 0.2142857313156128f, 0.2378774881362915f, 0.05977994203567505f}},
	{15,
		{0.0833333358168602f, 0.3333333432674408f, 1.0f, 1.0f, 0.5f, 0.6641582250595093f, 0.7336840033531189f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.0f, 12.0f, 0.0f, 0.0f, 0.42589253187179565f, 0.5f, 1.0f, 0.0f,
			0.14602719247341156f, 0.1858011782169342f, 0.46822863817214966f, 0.5922368168830872f, 0.5843334794044495f,
			0.046875f, 0.12444204837083817f, 0.7314199209213257f, 0.0f, 1.0f, 0.5258098244667053f, 0.13486699759960175f,
			0.1697262078523636f, 0.005223942920565605f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.1950748860836029f, 0.5f, 0.30098456144332886f, 0.6332927346229553f, 0.4347427189350128f,
			0.29861921072006226f, 1.0f, 0.5f, 0.5f, 0.5f, 0.0f, 1.0f, 4.0f, 0.2142857164144516f, 0.44937968254089355f,
			0.05551392585039139f, 0.3146269917488098f, 0.348487913608551f, 0.3692510426044464f, 0.0f, 1.0f, 1.0f,
			0.05977994203567505f}},
	{16,
		{0.0833333358168602f, 0.3333333432674408f, 1.0f, 1.0f, 0.5f, 0.47534868121147156f, 0.5129702091217041f, 1.0f,
			0.0f, 0.22101935744285583f, 0.0f, 1.0f, 0.5f, 0.0f, 12.0f, 0.0f, 0.0f, 0.48293742537498474f, 0.0f, 1.0f,
			0.0f, 0.6568213105201721f, 0.0f, 0.5047233700752258f, 0.19298464059829712f, 1.0f, 0.2924557626247406f,
			0.12444204837083817f, 0.035524025559425354f, 1.0f, 1.0f, 0.8661783337593079f, 0.4213487505912781f,
			0.1858011782169342f, 0.3495684266090393f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.1950748860836029f, 0.5f, 0.30098456144332886f, 0.6332927346229553f, 0.4347427189350128f,
			0.29861921072006226f, 1.0f, 0.5f, 0.5f, 0.5f, 0.0f, 1.0f, 4.0f, 0.2142857164144516f, 0.44937968254089355f,
			0.05551392585039139f, 0.3146269917488098f, 0.348487913608551f, 0.3692510426044464f, 0.0f, 1.0f, 1.0f,
			0.05977994203567505f}},
	{17,
		{0.0833333358168602f, 0.3333333432674408f, 1.0f, 1.0f, 0.5628179907798767f, 0.31912338733673096f,
			0.7991631627082825f, 1.0f, 0.0f, 0.22101935744285583f, 0.0f, 1.0f, 0.5f, 1.0f, 12.0f, 0.0f, 12.0f, 0.5f,
			0.5f, 0.0f, 0.0f, 0.6568213105201721f, 1.0f, 0.0f, 0.19298464059829712f, 1.0f, 0.2924557626247406f,
			0.12444204837083817f, 0.9706048369407654f, 0.0f, 1.0f, 0.36070889234542847f, 0.0f, 0.0f,
			0.22563914954662323f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.1950748860836029f, 0.5f, 0.30098456144332886f, 0.6332927346229553f, 0.4347427189350128f,
			0.29861921072006226f, 1.0f, 0.5f, 0.5f, 0.5f, 0.0f, 1.0f, 4.0f, 0.2142857164144516f, 0.44937968254089355f,
			0.05551392585039139f, 0.3146269917488098f, 0.348487913608551f, 0.3692510426044464f, 0.0f, 1.0f, 1.0f,
			0.05977994203567505f}},
	{18,
		{0.0833333358168602f, 0.3333333432674408f, 1.0f, 1.0f, 0.5628179907798767f, 0.31912338733673096f,
			0.7991631627082825f, 1.0f, 0.0f, 0.22101935744285583f, 0.0f, 1.0f, 0.5f, 1.0f, 12.0f, 0.0f, 12.0f, 0.5f,
			0.5f, 0.0f, 0.0f, 0.687416672706604f, 1.0f, 0.0f, 0.19298464059829712f, 1.0f, 0.2924557626247406f,
			0.12444204837083817f, 0.9706048369407654f, 0.0f, 1.0f, 0.36070889234542847f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.16394443809986115f, 0.5869917273521423f,
			0.9784576296806335f, 0.6332927346229553f, 0.4347427189350128f, 0.29861921072006226f, 0.0f, 0.5f, 0.5f, 0.5f,
			0.0f, 1.0f, 4.0f, 0.2142857164144516f, 0.44937968254089355f, 0.05551392585039139f, 0.3146269917488098f,
			0.348487913608551f, 0.3692510426044464f, 0.0f, 1.0f, 1.0f, 0.05977994203567505f}},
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

/* Factory slot 11 (trilogy11.mem) is the default panel; the
 * editor's post-sync call must not overwrite it with host state.
 * Kept as a no-op for API compatibility. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

/* Seed factory slots if no slot is occupied yet, so host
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

/* Sequencer seam: libbrighton references these; the Trilogy has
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
	/* Forward loaded values to the host explicitly: queued
	 * expose events can re-dispatch stale device values into
	 * mem.param before bjPollMemParams runs, which would lose
	 * the load (and the editor would then sync old host params
	 * back over the panel). */
	for (i = 0; i < count; i++)
	{
		bj_mem_snapshot[i] = synth->mem.param[i];
		if (bj_midi_fn)
		{
			bj_midi_fn(0x1002, i, (int) (synth->mem.param[i] * 1000000.0f));
		}
	}
	bj_mem_snapshot_valid = 1;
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

/* The engine seam: every panel/keyboard/mod change in
 * brightonTrilogy.c/brightonStratus.c arrives here as
 * (controller, operator, value), the same triple Bristol sends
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

/* Joystick Y: stratusModCallback sends CC1 via
 * bristolMidiSendControlMsg; forward as controller 0x1003,
 * operator = CC number, value = 0..127. */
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
 * raw device value (switches, sliders), easier to take raw
 * than to invert the dispatch scaling of every routine
 * (stratusWaveform/trilogyWaveform/etc. send derived values).
 * stratusCallback/stratusModCallback update synth->mem.param before the routine
 * runs, so diffing devices 0..69 after every event pump and
 * forwarding changes as controller 0x1002 / operator =
 * device index / value = raw*1000000 makes host parameters
 * track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */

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
 * controller 0x1001 for completeness (panel dispatch uses
 * controller 0..5/98/99/126). */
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


/* Host MIDI program change sets the memory location the
 * panel double-click save writes to. */
void
bjSetMemoryLocation(int location)
{
	if (location >= 0 && location < BJ_MEMORY_SLOTS)
	{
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
	return bjMemoryTarget(&trilogyApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&trilogyApp, panel, device);
}
