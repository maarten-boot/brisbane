/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonMini.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp miniApp;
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
 * brightonMini.c's miniInit() expects to find. */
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
	/* OPERATIONAL is set by brightonMini.c miniConfigure() itself;
	 * pre-setting it would make miniConfigure return early and the
	 * keyboard panel would never be exposed. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "mini");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &miniApp;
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

/* configureGlobals() is defined by brightonMini.c itself; it sends
 * NRP/RP option messages through bristolMidiSendNRP/RP and
 * bristolMidiOption, stubbed below (host MIDI covers these). */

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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonMini.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from memory/mini/
 * mini<N>.mem in Bristol 0.60.11 (72-byte header: algo[32] name[32]
 * 4 shorts, then device floats in locations-table order; all named
 * "no name", so Brighton shows PRG: <slot>). Older files carry 40
 * floats; devices 40..41 padded 0 where Bristol would read past EOF.
 * mini3.mem and mini12.mem are all-zero in the Bristol tree (damaged
 * factory files); seeded as-is, exactly as Bristol loads them.
 * Seeded only when no slot is occupied (fresh instance / empty host
 * state), so user memories from a DAW project are never overwritten. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.503738f, 0.101625f, 0.0f, 2.0f, 2.0f, 4.0f, 0.482022f, 0.526238f, 3.0f, 3.0f, 0.0f, 0.672896f, 0.0f,
			0.812796f, 0.0f, 0.569211f, 0.478944f, 0.271537f, 0.96345f, 0.0f, 0.0991942f, 0.0f, 0.0129049f, 0.390856f,
			0.122049f, 0.507272f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			1.0f, 0.0f}},
	{1,
		{0.5f, 0.337015f, 0.0f, 3.0f, 4.0f, 4.0f, 0.5f, 0.121429f, 1.0f, 3.0f, 0.0f, 1.0f, 0.0f, 0.393047f, 0.74981f,
			1.0f, 0.232415f, 0.606953f, 0.520128f, 0.247999f, 0.364717f, 0.0240272f, 0.0821157f, 0.19521f, 0.701381f,
			0.892667f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f}},
	{2,
		{0.5f, 0.0901782f, 0.0f, 3.0f, 2.0f, 1.0f, 0.5f, 0.518879f, 5.0f, 3.0f, 0.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.124442f, 0.0f, 0.0f, 0.5f, 0.181572f, 0.306976f, 0.0671993f, 0.0f, 0.0779219f, 0.98865f, 1.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f}},
	{3,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{4,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 4.0f, 0.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.973503f, 0.263944f, 0.0972384f, 0.642857f, 0.0f, 0.31589f, 0.642857f, 0.0f, 0.808333f, 0.737285f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{5,
		{0.5f, 0.00488281f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 1.0f, 0.0f, 0.708801f, 0.0f, 0.736056f,
			0.0f, 0.973503f, 0.263944f, 0.0972384f, 0.642857f, 0.0f, 0.31589f, 0.642857f, 0.0f, 0.709643f, 0.897516f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{6,
		{0.5f, 0.00488281f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 1.0f, 4.0f, 0.708801f, 0.0f, 0.736056f,
			0.0f, 0.973503f, 0.430789f, 0.0972384f, 0.642857f, 0.0f, 0.31589f, 0.642857f, 0.0f, 0.709643f, 0.897516f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{7,
		{0.5f, 0.00488281f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 1.0f, 4.0f, 0.708801f, 0.0f, 0.736056f,
			0.0167847f, 0.973503f, 0.430789f, 0.22385f, 0.642857f, 0.0f, 0.31589f, 0.642857f, 0.0f, 0.709643f,
			0.897516f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f}},
	{8,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 1.0f, 4.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.973503f, 0.430789f, 0.22385f, 0.642857f, 0.0f, 0.31589f, 0.642857f, 0.0f, 0.709643f, 0.897516f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{9,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 1.0f, 0.490265f, 0.515123f, 5.0f, 1.0f, 4.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.973503f, 0.173637f, 0.020752f, 1.0f, 0.0f, 0.31589f, 0.556032f, 0.0f, 0.199163f, 0.888177f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{10,
		{0.5f, 0.0f, 0.0f, 4.0f, 3.0f, 1.0f, 0.490265f, 0.515123f, 3.0f, 2.0f, 4.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.973503f, 0.173637f, 0.020752f, 1.0f, 0.0f, 0.31589f, 0.556032f, 0.0f, 0.199163f, 0.888177f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}},
	{11,
		{0.5f, 0.0f, 0.00414585f, 2.0f, 2.0f, 1.0f, 0.5f, 0.290716f, 5.0f, 5.0f, 0.0f, 0.186093f, 0.0f, 0.736056f, 0.0f,
			0.19267f, 0.316599f, 0.125552f, 0.74594f, 0.181572f, 0.306976f, 0.516872f, 0.0f, 0.0779219f, 0.98865f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}},
	{12,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{13,
		{0.5f, 0.0293952f, 0.0f, 3.0f, 2.0f, 2.0f, 0.5f, 0.0f, 5.0f, 4.0f, 5.0f, 0.708801f, 0.0f, 0.736056f, 0.0f, 1.0f,
			0.261091f, 0.173891f, 0.562393f, 0.0609865f, 0.31589f, 0.704095f, 0.0f, 0.75723f, 0.884012f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f}},
	{14,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 2.0f, 0.491345f, 1.0f, 5.0f, 3.0f, 4.0f, 0.708801f, 0.0f, 0.736056f, 0.0f,
			0.530039f, 0.0999131f, 0.146824f, 0.682631f, 0.115988f, 0.292937f, 0.5f, 0.000305176f, 0.214286f, 0.811524f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
	{15,
		{0.512712f, 0.0f, 0.0f, 1.0f, 1.0f, 4.0f, 0.500046f, 0.49958f, 5.0f, 5.0f, 5.0f, 0.973131f, 0.0f, 0.985139f,
			0.0f, 0.921667f, 0.390449f, 0.415666f, 0.488647f, 0.0f, 0.073896f, 0.793976f, 0.0f, 0.0492023f, 0.904434f,
			0.912657f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f}},
	{16,
		{0.512712f, 0.0f, 0.0f, 1.0f, 0.0f, 4.0f, 0.500046f, 0.49958f, 4.0f, 3.0f, 5.0f, 0.973131f, 0.0f, 0.985139f,
			0.0f, 0.871904f, 0.390449f, 0.415666f, 0.488647f, 0.0f, 0.073896f, 0.793976f, 0.0f, 0.0492023f, 0.904434f,
			0.912657f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f}},
	{17,
		{0.512712f, 0.015625f, 0.0f, 1.0f, 1.0f, 4.0f, 0.500046f, 0.49958f, 5.0f, 5.0f, 5.0f, 0.973131f, 0.0f,
			0.985139f, 0.0f, 0.921667f, 0.390449f, 0.415666f, 0.488647f, 0.015625f, 0.150847f, 0.793976f, 0.0f,
			0.0492023f, 0.904434f, 0.912657f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.0f, 1.0f}},
	{18,
		{0.512712f, 0.015625f, 0.0f, 0.0f, 0.0f, 3.0f, 0.500046f, 0.49958f, 5.0f, 5.0f, 5.0f, 0.973131f, 0.0f,
			0.985139f, 0.0f, 0.921667f, 0.390449f, 0.415666f, 0.488647f, 0.015625f, 0.150847f, 0.793976f, 0.0f,
			0.0492023f, 0.904434f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 0.0f, 1.0f}},
	{19,
		{0.503738f, 0.214286f, 0.0f, 1.0f, 1.0f, 2.0f, 0.5f, 0.503235f, 1.0f, 3.0f, 5.0f, 0.672896f, 0.0f, 0.812796f,
			0.0f, 0.755675f, 0.107333f, 0.530039f, 0.720457f, 0.0f, 0.0776982f, 0.0396572f, 0.0f, 0.390856f, 0.122049f,
			0.992248f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}},
	{20,
		{0.5f, 0.0f, 0.0289127f, 3.0f, 2.0f, 5.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.701381f, 0.0f, 0.998628f, 0.0f,
			0.858202f, 0.180573f, 0.310338f, 0.129952f, 0.0915562f, 0.25019f, 0.837334f, 0.000183105f, 0.435482f,
			0.815753f, 0.999142f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 0.0f}},
	{50,
		{0.503013f, 0.0f, 0.974713f, 0.0f, 0.0f, 1.0f, 0.505849f, 0.5f, 2.0f, 3.0f, 4.0f, 0.892667f, 0.510687f,
			0.616105f, 0.0f, 0.690258f, 0.602071f, 0.135634f, 0.0f, 0.0f, 0.0166938f, 0.0595461f, 0.0f, 0.538396f,
			0.357143f, 0.754659f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 1.0f}},
	{51,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 2.0f, 4.0f, 5.0f, 0.905379f, 1.0f, 0.592853f, 0.0f,
			0.357143f, 0.0212619f, 0.558524f, 0.437527f, 0.0106171f, 0.865133f, 0.860313f, 0.0541577f, 0.0260309f,
			0.491921f, 0.909495f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f}},
	{52,
		{0.5f, 0.0f, 0.0f, 3.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 0.0f, 0.0f, 0.905379f, 0.211924f, 0.592853f, 0.0f,
			0.357143f, 0.245341f, 0.264906f, 0.245341f, 0.262715f, 0.542033f, 0.0488095f, 0.0f, 0.181572f, 0.00137175f,
			0.909495f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f}},
	{53,
		{0.5f, 0.0f, 0.45544f, 2.0f, 4.0f, 2.0f, 0.505849f, 0.5f, 0.0f, 1.0f, 0.0f, 0.905379f, 0.211924f, 0.155762f,
			0.0f, 0.98231f, 0.47419f, 0.642857f, 0.0478368f, 0.262715f, 0.542033f, 0.0488095f, 0.0f, 0.181572f,
			0.00137175f, 0.909495f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 1.0f}},
	{54,
		{0.5f, 0.0f, 0.0f, 4.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 0.0f, 4.0f, 0.219714f, 0.211924f, 0.592853f, 0.0f,
			0.99201f, 0.0972384f, 0.598298f, 0.5f, 0.0f, 0.229408f, 0.0488095f, 0.0f, 0.140639f, 0.47419f, 0.909495f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f}},
	{55,
		{0.5f, 0.0f, 0.163665f, 3.0f, 2.0f, 0.0f, 0.505849f, 0.5f, 1.0f, 4.0f, 0.0f, 0.5f, 0.211924f, 0.0f, 0.0f,
			0.99201f, 0.0972384f, 0.617047f, 0.0879188f, 0.387182f, 0.305113f, 0.584333f, 0.0f, 0.140639f, 0.47419f,
			0.909495f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f}},
	{56,
		{0.5f, 0.0f, 0.101468f, 5.0f, 3.0f, 1.0f, 0.505849f, 0.5f, 5.0f, 5.0f, 3.0f, 0.709643f, 0.68411f, 0.847429f,
			0.0f, 0.48351f, 0.0f, 0.120512f, 0.0f, 1.0f, 0.0f, 0.584333f, 0.008575f, 0.140639f, 0.47419f, 0.705711f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{57,
		{0.5f, 0.0f, 0.101468f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 3.0f, 0.0f, 1.0f, 0.373633f, 0.68411f, 0.847429f,
			0.0f, 0.48351f, 0.0f, 0.445706f, 0.0f, 1.0f, 0.0f, 0.584333f, 0.008575f, 0.140639f, 0.47419f, 0.705711f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{58,
		{0.5f, 0.0f, 0.101468f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 1.0f, 1.0f, 0.373633f, 0.68411f, 0.847429f,
			0.0f, 0.48351f, 0.0f, 0.445706f, 0.0f, 1.0f, 0.0f, 0.584333f, 0.008575f, 0.140639f, 0.47419f, 0.705711f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{59,
		{0.5f, 0.0f, 0.101468f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 1.0f, 1.0f, 0.373633f, 0.68411f, 0.847429f,
			0.0f, 0.48351f, 0.184247f, 0.169726f, 0.0f, 1.0f, 0.0f, 0.584333f, 0.0149718f, 0.140639f, 0.47419f,
			0.705711f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{60,
		{0.5f, 0.0f, 0.0129049f, 1.0f, 2.0f, 0.0f, 0.505849f, 0.5f, 2.0f, 1.0f, 2.0f, 0.717871f, 1.0f, 0.732701f, 0.0f,
			0.188476f, 0.0f, 0.691286f, 0.0f, 0.980403f, 0.0481701f, 0.0519612f, 0.0f, 0.190945f, 0.0558759f, 0.37727f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
	{61,
		{0.5f, 0.0f, 0.0129049f, 1.0f, 1.0f, 5.0f, 0.505849f, 0.5f, 1.0f, 0.0f, 3.0f, 0.922302f, 1.0f, 0.70525f,
			0.000380524f, 0.895265f, 0.0f, 0.135634f, 0.382953f, 0.0163364f, 0.0f, 0.132667f, 0.0f, 0.652422f,
			0.182514f, 0.37727f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 0.0f}},
	{62,
		{0.5f, 0.0f, 0.0129049f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0289127f, 0.777452f,
			0.00096152f, 1.0f, 0.0f, 0.799678f, 1.0f, 0.382953f, 0.0f, 0.132667f, 0.0163073f, 0.652422f, 0.182514f,
			0.37727f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f}},
	{63,
		{0.5f, 0.0f, 0.0129049f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0289127f, 0.777452f,
			0.00096152f, 1.0f, 0.0f, 0.799678f, 1.0f, 0.382953f, 0.0f, 0.132667f, 0.0f, 0.124442f, 0.0f, 0.252682f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f}},
	{64,
		{0.5f, 0.0f, 0.0129049f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 0.0f, 0.0f, 0.191667f, 0.0289127f, 0.606953f,
			0.0f, 1.0f, 0.0f, 0.799678f, 1.0f, 0.382953f, 0.0f, 0.132667f, 0.0f, 0.232415f, 0.134867f, 0.433214f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f}},
	{65,
		{0.5f, 0.0f, 0.0129049f, 2.0f, 2.0f, 1.0f, 0.505849f, 0.5f, 1.0f, 0.0f, 0.0f, 0.191667f, 0.0289127f, 0.606953f,
			0.0f, 1.0f, 0.0f, 0.799678f, 1.0f, 0.382953f, 0.0f, 0.132667f, 0.0671993f, 0.232415f, 0.134867f, 0.433214f,
			1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f}},
	{66,
		{0.503013f, 0.0f, 0.974713f, 0.0f, 0.0f, 0.0f, 0.505849f, 0.5f, 0.0f, 3.0f, 0.0f, 0.895265f, 0.510687f,
			0.616105f, 0.0f, 0.479872f, 1.0f, 0.00175016f, 0.0865512f, 0.523592f, 0.0166938f, 0.581143f, 0.0f,
			0.538396f, 0.357143f, 0.754659f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f}},
	{67,
		{0.503013f, 0.0f, 0.974713f, 0.0f, 0.0f, 0.0f, 0.505849f, 0.5f, 0.0f, 3.0f, 0.0f, 0.895265f, 0.510687f,
			0.616105f, 0.0f, 0.479872f, 0.0184151f, 0.51649f, 0.452599f, 0.523592f, 0.0166938f, 0.581143f, 0.0f,
			0.00294823f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}},
	{68,
		{0.503013f, 0.0f, 0.974713f, 0.0f, 0.0f, 0.0f, 0.505849f, 0.5f, 0.0f, 3.0f, 0.0f, 0.895265f, 0.510687f,
			0.616105f, 0.0f, 0.479872f, 0.179728f, 0.0574644f, 0.452599f, 0.523592f, 0.0166938f, 0.581143f, 0.0f,
			0.00294823f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}},
	{69,
		{0.503013f, 0.0f, 0.974713f, 0.0f, 0.0f, 0.0f, 0.133147f, 0.5f, 0.0f, 1.0f, 0.0f, 0.895265f, 0.510687f,
			0.616105f, 0.0f, 0.479872f, 0.0229996f, 0.744841f, 0.452599f, 0.523592f, 0.0166938f, 0.581143f, 0.0f,
			0.0188664f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}},
	{70,
		{0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.133147f, 0.5f, 2.0f, 3.0f, 0.0f, 0.0850449f, 0.510687f, 0.771194f, 0.0f,
			0.954381f, 0.262715f, 0.0499487f, 0.163665f, 0.523592f, 0.0166938f, 0.581143f, 0.0f, 0.0478368f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}},
	{71,
		{0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, 4.0f, 0.0f, 0.0f, 0.94202f, 0.957056f, 0.753f, 0.0f, 0.194698f,
			0.785714f, 0.0555139f, 0.163665f, 0.479872f, 0.801722f, 0.581143f, 0.0f, 0.0478368f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
	{72,
		{0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 4.0f, 0.014476f, 0.860443f, 0.0f, 2.0f, 0.0f, 0.952457f, 0.446987f, 0.771194f,
			0.110364f, 0.546415f, 0.0423418f, 0.767585f, 0.0295536f, 0.0f, 0.0117822f, 0.0f, 0.0f, 0.0478368f, 0.0f,
			1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f}},
	{73,
		{0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.014476f, 0.0529482f, 0.0f, 2.0f, 4.0f, 0.952457f, 0.446987f, 0.771194f,
			0.0800835f, 0.573179f, 1.0f, 0.547401f, 0.0295536f, 0.321238f, 0.0117822f, 0.0f, 0.0f, 0.0478368f, 0.0f,
			1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f}},
	{74,
		{0.5f, 0.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.60076f, 0.0529482f, 0.0f, 0.0f, 4.0f, 0.952457f, 0.446987f, 0.771194f,
			0.0800835f, 0.573179f, 0.576071f, 0.727191f, 0.139445f, 0.695252f, 0.45422f, 0.0f, 0.0f, 0.0316546f, 0.0f,
			1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{75,
		{0.5f, 0.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.60076f, 0.0529482f, 0.0f, 0.0f, 4.0f, 0.952457f, 0.446987f, 0.771194f,
			0.0800835f, 0.573179f, 0.5f, 0.165857f, 0.353952f, 0.695252f, 0.45422f, 0.0f, 0.0f, 0.0246236f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{76,
		{0.5f, 0.0f, 0.5f, 5.0f, 3.0f, 2.0f, 0.60076f, 0.0928301f, 0.0f, 4.0f, 5.0f, 0.952457f, 0.446987f, 0.771194f,
			0.058355f, 0.573179f, 0.870048f, 0.741155f, 1.0f, 0.0745112f, 0.0f, 0.0864381f, 0.0f, 0.018708f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{77,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 3.0f, 2.0f, 0.60076f, 0.0928301f, 0.0f, 4.0f, 5.0f, 0.952457f,
			0.446987f, 0.771194f, 0.0714286f, 0.573179f, 0.845938f, 0.834997f, 0.349871f, 0.0745112f, 0.604838f,
			0.0864381f, 0.0f, 0.0473186f, 0.0f, 0.430789f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f}},
	{78,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 5.0f, 5.0f, 0.164509f, 0.96103f, 0.0f, 5.0f, 4.0f, 0.0163364f,
			0.446987f, 0.035524f, 0.035524f, 0.085949f, 0.400544f, 0.80143f, 1.0f, 0.10715f, 0.0598954f, 0.134537f,
			0.0f, 0.140639f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f}},
	{79,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 5.0f, 5.0f, 0.164509f, 0.96103f, 0.0f, 5.0f, 4.0f, 0.0163364f,
			0.446987f, 0.035524f, 0.035524f, 0.085949f, 0.923061f, 0.80143f, 1.0f, 0.10715f, 0.0598954f, 0.134537f,
			0.0f, 0.178381f, 0.000380524f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f}},
	{80,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 5.0f, 5.0f, 0.164509f, 0.96103f, 0.0f, 5.0f, 4.0f, 0.0163364f,
			0.446987f, 0.035524f, 0.035524f, 0.085949f, 0.923061f, 0.80143f, 1.0f, 0.10715f, 0.0598954f, 0.134537f,
			0.0f, 0.0148607f, 0.000380524f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{81,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 5.0f, 5.0f, 0.164509f, 0.96103f, 0.0f, 5.0f, 4.0f, 0.0163364f,
			0.446987f, 0.035524f, 0.035524f, 0.085949f, 0.923061f, 0.80143f, 1.0f, 0.10715f, 0.0598954f, 0.134537f,
			0.0f, 0.035524f, 0.000380524f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f}},
	{82,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 5.0f, 1.0f, 0.164509f, 0.0985922f, 0.0f, 5.0f, 4.0f, 0.0163364f,
			0.446987f, 0.035524f, 0.0301758f, 0.085949f, 0.701381f, 0.523592f, 0.738313f, 0.10715f, 0.0598954f,
			0.134537f, 0.230776f, 0.364717f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f}},
	{83,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 0.0f, 1.0f, 0.0801758f, 0.512393f, 0.0f, 1.0f, 1.0f, 0.0163364f,
			0.446987f, 0.250985f, 0.00584473f, 1.0f, 1.0f, 0.139909f, 0.0483333f, 0.306523f, 0.45544f, 0.134537f,
			0.152571f, 0.328658f, 0.651512f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 1.0f}},
	{84,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 0.0f, 2.0f, 0.0801758f, 0.0f, 0.0f, 1.0f, 5.0f, 0.0163364f, 0.446987f,
			0.250985f, 0.00584473f, 1.0f, 1.0f, 0.139909f, 0.0483333f, 0.306523f, 0.45544f, 0.134537f, 0.152571f,
			0.328658f, 0.651512f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f}},
	{85,
		{0.90396f, 0.00358533f, 0.928571f, 5.0f, 2.0f, 0.0f, 0.5f, 0.612985f, 4.0f, 0.0f, 0.0f, 0.673912f, 0.446987f,
			0.904686f, 0.0f, 1.0f, 0.0280276f, 0.48703f, 0.481871f, 0.0f, 0.5f, 0.134537f, 0.00548491f, 0.180573f,
			0.0117083f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f,
			1.0f}},
	{86,
		{0.5f, 0.0f, 0.0574034f, 5.0f, 0.0f, 3.0f, 0.505849f, 0.151468f, 4.0f, 2.0f, 0.0f, 0.598298f, 1.0f, 0.909822f,
			0.000380524f, 0.590295f, 0.0915562f, 0.122582f, 0.0413895f, 0.00863604f, 0.0607414f, 0.0830229f, 0.0246236f,
			0.178381f, 0.00574401f, 0.933767f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.0f}},
	{96,
		{0.5f, 0.0f, 0.280628f, 3.0f, 2.0f, 1.0f, 0.491345f, 0.50852f, 5.0f, 3.0f, 5.0f, 0.708801f, 0.0f, 0.736056f,
			0.0456187f, 1.0f, 0.0256483f, 0.0208083f, 0.158898f, 0.0574644f, 0.0659184f, 0.654965f, 0.0f, 0.0895574f,
			1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f}},
	{97,
		{0.5f, 0.0120239f, 0.280628f, 3.0f, 2.0f, 1.0f, 0.491345f, 0.50852f, 5.0f, 3.0f, 5.0f, 0.708801f, 0.0f,
			0.736056f, 0.0456187f, 1.0f, 0.0256483f, 0.0208083f, 0.507272f, 0.0229996f, 0.37727f, 0.5f, 0.0f,
			0.0895574f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f}},
	{98,
		{0.5f, 0.0120239f, 0.0f, 3.0f, 2.0f, 1.0f, 0.491345f, 0.50852f, 5.0f, 3.0f, 5.0f, 0.708801f, 0.0f, 0.736056f,
			0.0f, 1.0f, 0.0256483f, 0.0208083f, 0.507272f, 0.0229996f, 0.37727f, 0.5f, 0.0f, 0.0895574f, 1.0f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f}},
	{99,
		{0.5f, 0.0236206f, 0.0f, 3.0f, 2.0f, 1.0f, 0.491345f, 0.50852f, 5.0f, 3.0f, 5.0f, 0.708801f, 0.0f, 0.736056f,
			0.0f, 1.0f, 0.0256483f, 0.0f, 0.507272f, 0.0f, 0.37727f, 0.5f, 0.0f, 0.0895574f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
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

/* Factory slot 0 (mini0.mem) is the default panel; the editor's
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

/* The engine seam: every panel/keyboard/mod change in brightonMini.c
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
	 * Forward as controller 0x1001: the Mini panel dispatch also
	 * uses controller 1 (osc2 group), so a distinct id avoids any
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

/* brightonMini.c configureGlobals() option messages: no-ops in the
 * plugin (host MIDI / panel cover glide, gain, channel, etc.). */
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
	return bjMemoryTarget(&miniApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&miniApp, panel, device);
}
