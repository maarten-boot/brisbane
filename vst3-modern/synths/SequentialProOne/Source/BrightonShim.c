/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonProOne.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp pro1App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonProOne.c's pro1Init() expects to find. */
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
	/* OPERATIONAL is set by brightonProOne.c pro1Configure() itself;
	 * pre-setting it would make pro1Configure return early and the
	 * keyboard panel would never be exposed. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "pro1");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &pro1App;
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

/* brightonProOne.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonProOne.c
 * shows "FREE MEM", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from memory/pro1/
 * pro1<slot>.mem in Bristol 0.60.11 (72-byte header, then 52
 * device floats in locations-table order; ACTIVE_DEVS = 52).
 * Slots are bank*10+location as brightonProOne.c addresses them:
 * 11-18 and 21-27 (15 files shipped; pro1Configure loads slot 11
 * at startup). Button values are 1.01 in the files (device to =
 * 1.01), kept as-is. Seeded only when no slot is occupied (fresh
 * instance / empty host state), so user memories from a DAW
 * project are never overwritten. Empty slot = FRE, as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{0.8302738f, 1.01f, 0.0f, 0.0f, 0.9120812f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 2.0f, 0.5f, 1.0f, 1.01f, 1.01f,
			0.2051987f, 0.0f, 0.5f, 2.0f, 1.01f, 0.0f, 1.01f, 0.6365875f, 0.0f, 1.01f, 0.2728094f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.7271906f, 0.976378f, 0.0f, 0.046875f, 0.0f, 0.02686907f, 0.6558273f,
			0.4878918f, 0.01815034f, 0.134867f, 0.2047213f, 0.1916666f, 0.09502035f, 0.01782227f, 0.331333f, 0.7520011f,
			0.08955744f}},
	{12,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.5110497f, 1.0f, 0.0f, 1.01f,
			0.5067337f, 0.0f, 0.5f, 1.0f, 0.0f, 0.0f, 1.01f, 0.4886466f, 0.0f, 1.01f, 0.1681446f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.2479989f, 0.5137534f, 0.0f, 0.015625f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.0f, 0.0f, 0.015625f, 0.04234175f, 0.0f, 0.0f, 0.199163f, 0.2142857f, 0.02939517f}},
	{13,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 1.0f, 1.0f, 2.0f, 0.0f, 0.1573331f, 2.0f, 0.0f, 1.01f,
			0.5067337f, 1.01f, 0.5f, 1.0f, 0.0f, 0.0f, 1.01f, 0.4886466f, 0.0f, 1.01f, 0.6187472f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.5881224f, 0.5137534f, 0.0f, 0.0f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.0f, 0.0f, 0.015625f, 0.04234175f, 0.0f, 0.0f, 0.199163f, 0.2142857f, 0.02939517f}},
	{14,
		{0.8985323f, 0.0f, 1.0f, 1.01f, 0.02299962f, 0.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.5f, 1.0f, 0.0f, 1.01f,
			0.6761634f, 0.0f, 0.5f, 1.0f, 0.0f, 1.01f, 0.0f, 0.4886466f, 0.0f, 1.01f, 0.1961568f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.7222759f, 0.0f, 0.0f, 0.015625f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.0f, 0.0f, 0.07933191f, 0.04234175f, 0.0f, 0.0f, 0.199163f, 0.2142857f, 0.02939517f}},
	{15,
		{0.8985323f, 0.0f, 1.0f, 1.01f, 0.02299962f, 0.0f, 1.0f, 2.0f, 1.0f, 1.0f, 0.0f, 0.5f, 1.0f, 1.01f, 1.01f,
			0.2054914f, 0.0f, 0.5f, 3.0f, 0.0f, 1.01f, 0.0f, 0.4886466f, 0.0f, 1.01f, 0.7239999f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.9556533f, 0.0f, 0.0f, 0.015625f, 0.0f, 0.07142857f, 0.8661783f,
			0.8700478f, 0.4457056f, 0.0f, 0.07933191f, 0.04234175f, 0.0f, 0.0f, 0.199163f, 0.1103644f, 0.02939517f}},
	{16,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.1573331f, 2.0f, 1.01f, 0.0f,
			0.5067337f, 0.0f, 0.5314f, 1.0f, 1.01f, 0.0f, 0.0f, 0.4886466f, 0.0f, 1.01f, 0.3667073f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.5881224f, 0.5137534f, 0.0f, 0.0f, 0.0f, 0.1198575f, 0.8563461f,
			0.8700478f, 0.1865201f, 0.03125f, 0.2937044f, 0.04234175f, 0.1392718f, 0.015625f, 0.199163f, 0.2142857f,
			0.02939517f}},
	{17,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.0118777f, 2.0f, 0.0f, 1.01f,
			0.4365616f, 0.0f, 0.5f, 2.0f, 0.0f, 0.0f, 1.01f, 0.5964417f, 0.0f, 1.01f, 0.1557621f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.01f, 0.0f, 0.0f, 0.7756196f, 0.5137534f, 0.0f, 0.1949154f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.1525713f, 0.08211575f, 0.2699224f, 0.04234175f, 0.1098246f, 0.0f, 0.199163f, 0.2142857f,
			0.1929846f}},
	{18,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 0.0118777f, 2.0f, 1.01f, 1.01f,
			0.4365616f, 0.0f, 0.5f, 2.0f, 0.0f, 0.0f, 1.01f, 0.5964417f, 0.0f, 1.01f, 0.3128773f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.01f, 1.01f, 0.0f, 0.7756196f, 0.5137534f, 0.0f, 0.015625f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.2142857f, 0.08211575f, 0.2699224f, 0.04234175f, 0.1098246f, 0.0f, 0.199163f, 0.2142857f,
			0.1929846f}},
	{21,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 2.0f, 0.5110497f, 1.0f, 0.0f, 1.01f,
			0.5067337f, 0.0f, 0.5f, 1.0f, 0.0f, 0.0f, 1.01f, 0.4886466f, 0.0f, 1.01f, 0.1681446f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.2479989f, 0.5137534f, 0.0f, 0.015625f, 0.0f, 0.0f, 0.8661783f,
			0.1101602f, 0.4156665f, 0.0f, 0.08539271f, 0.1716475f, 0.0f, 0.0f, 0.199163f, 0.2142857f, 0.02939517f}},
	{22,
		{0.9776546f, 0.0f, 1.0f, 1.01f, 0.875558f, 1.01f, 1.0f, 2.0f, 1.0f, 2.0f, 2.0f, 0.8082021f, 2.0f, 0.0f, 1.01f,
			0.4271997f, 1.01f, 0.5f, 2.0f, 1.01f, 0.0f, 0.0f, 0.7459403f, 0.0f, 1.01f, 0.2263939f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.8474287f, 1.0f, 0.0f, 0.03125f, 0.0f, 0.1259843f, 0.4173228f,
			0.1574803f, 0.1417323f, 0.004642822f, 1.0f, 0.01037882f, 0.09502035f, 0.0f, 0.331333f, 0.1261634f,
			0.08955744f}},
	{23,
		{0.9776546f, 0.0f, 1.0f, 1.01f, 0.875558f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f, 0.8082021f, 2.0f, 0.0f, 1.01f,
			0.5982977f, 1.01f, 0.5f, 2.0f, 1.01f, 0.0f, 1.01f, 0.7459403f, 0.0f, 1.01f, 0.2142857f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.046875f, 0.0f, 0.4156665f, 0.9055118f, 0.1574803f,
			0.1417323f, 0.004642822f, 1.0f, 0.01037882f, 0.09502035f, 0.0f, 0.331333f, 0.1261634f, 0.08955744f}},
	{24,
		{0.9776546f, 1.01f, 1.0f, 1.01f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 1.01f, 0.7579487f,
			1.01f, 0.5f, 1.0f, 1.01f, 0.0f, 1.01f, 0.7459403f, 0.0f, 1.01f, 0.173033f, 0.0f, 1.01f, 0.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.3370153f, 0.0f, 0.046875f, 1.01f, 0.2047244f, 0.9055118f, 0.266316f,
			0.4173228f, 0.0f, 0.02126186f, 0.0f, 0.09502035f, 0.0f, 0.331333f, 0.1261634f, 0.08955744f}},
	{25,
		{0.9776546f, 0.0f, 0.3335511f, 1.01f, 0.875558f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 1.01f,
			0.7579487f, 1.01f, 0.5f, 1.0f, 1.01f, 0.0f, 1.01f, 0.7459403f, 0.0f, 1.01f, 0.1997653f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.09155616f, 0.0f, 0.046875f, 0.0f, 0.6220472f, 0.1102362f,
			0.6614173f, 0.6771653f, 0.004642822f, 1.0f, 0.01037882f, 0.09502035f, 0.0f, 0.331333f, 0.1261634f,
			0.08955744f}},
	{26,
		{0.9776546f, 0.0f, 0.07142857f, 1.01f, 0.875558f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f, 1.0f, 2.0f, 0.0f, 1.01f,
			0.7579487f, 1.01f, 0.5f, 1.0f, 1.01f, 0.0f, 1.01f, 0.7459403f, 0.0f, 1.01f, 0.204191f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.09155616f, 0.0f, 0.046875f, 0.0f, 0.1417323f, 0.8818898f,
			0.6614173f, 0.6771653f, 0.004642822f, 1.0f, 0.01037882f, 0.09502035f, 0.0f, 0.331333f, 0.1261634f,
			0.08955744f}},
	{27,
		{1.0f, 0.0f, 0.0f, 1.01f, 0.6859379f, 1.01f, 1.0f, 1.0f, 1.0f, 2.0f, 0.0f, 0.1573331f, 2.0f, 0.0f, 1.01f,
			0.5067337f, 1.01f, 0.5f, 1.0f, 0.0f, 0.0f, 1.01f, 0.4886466f, 0.0f, 1.01f, 0.1697262f, 0.0f, 1.01f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.5881224f, 0.5137534f, 0.0f, 0.0f, 0.0f, 0.1198575f, 0.8661783f,
			0.8700478f, 0.0f, 0.0625f, 0.0625f, 0.04234175f, 0.0f, 0.0f, 0.199163f, 0.2142857f, 0.02939517f}},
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

/* Factory slot 11 (pro111.mem) is the default panel; the editor's
 * post-sync call must not overwrite it with host state. Kept as a
 * no-op for API compatibility. */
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

/* Sequencer seam: in Bristol the GUI keeps the sequence in
 * synth->seq1.param (arpeggiatorMemory) and fillSequencer() sends
 * it to the engine; the engine learns panel/host key-ons while
 * BRISTOL_SEQ_RESEQ is on. In the plugin the processor IS the
 * engine and already receives those key-ons and the controller-64
 * sequencer messages, so it owns the sequence. loadSequence()
 * allocates the GUI-side structure exactly as brightonRoutines.c
 * does and asks the processor to recall any sequence saved with
 * that memory slot (internal message 0x1004; no factory .seq
 * files ship with Bristol, and a slot with no saved sequence
 * leaves the current sequence untouched, as a failed Bristol
 * loadSequence does). saveSequence() asks the processor to store
 * the current sequence with the slot (0x1003), persisted in host
 * state. fillSequencer() is a no-op for the same reason: the
 * in-process engine already has the sequence. */
int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	(void) algo;
	(void) flags;
	if (seq->param == NULL)
	{
		seq->param = (float *) brightonmalloc(sizeof(arpeggiatorMemory));
		memset(seq->param, 0, sizeof(arpeggiatorMemory));
		seq->count = sizeof(arpeggiatorMemory) / sizeof(float);
		seq->active = seq->count;
		seq->vers = 0;
		sprintf(&seq->algo[0], "bristol sequencer");
	}
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1004, location, 0);
	}
	return -1; /* no .seq file, as in the Bristol tree */
}

int
saveSequence(guiSynth *synth, char *algo, int location, int flags)
{
	(void) synth;
	(void) algo;
	(void) flags;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1003, location, 0);
	}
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

/* The engine seam: every panel/keyboard/mod change in brightonProOne.c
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
	return bjMemoryTarget(&pro1App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&pro1App, panel, device);
}
