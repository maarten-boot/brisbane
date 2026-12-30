/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonProphet10.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth (plus its dual-manual second),
 * findSynth/displayText with the same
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

extern brightonApp pro10App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonProphet.c's prophetInit() expects to find. */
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
	/* OPERATIONAL is set by brightonProphet10.c pro10Configure()
	 * itself; pre-setting it would make pro10Configure return early
	 * and the keyboard panels would never be exposed. voices =
	 * BRISTOL_VOICECOUNT (Bristol's default) makes pro10Init() set
	 * up the dual manual as 10 voices upper / 5 lower, exactly as
	 * in Bristol. transpose is set to 12 by pro10Configure. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.transpose = 12;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "prophet10");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &pro10App;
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
	/* No socket: bristolMidiSendMsg is in-process. pro10Init()
	 * connects twice, upper manual first then lower; hand out the
	 * same sids Bristol libtest mode uses (5 and 10) so the chan
	 * argument of every dispatch identifies its layer. */
	static int nextSid = BJ_SID_UPPER;
	(void) g;
	(void) synth;
	if (nextSid == BJ_SID_UPPER)
	{
		nextSid = BJ_SID_LOWER;
		return BJ_SID_UPPER;
	}
	nextSid = BJ_SID_UPPER;
	return BJ_SID_LOWER;
}

int
bjPanelUpper(void)
{
	if (bj_synth.mem.param == 0)
	{
		return 1;
	}
	return bj_synth.mem.param[95] != 0.0f;
}

float
bjMemParam(int layer, int device)
{
	guiSynth *synth = &bj_synth;
	if (layer == 1)
	{
		if (bj_synth.second == 0)
		{
			return -1.0f;
		}
		synth = (guiSynth *) bj_synth.second;
	}
	if (synth->mem.param == 0 || device < 0 || device >= 121)
	{
		return -1.0f;
	}
	return synth->mem.param[device];
}

/* brightonProphet10.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonProphet.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from memory/prophet/
 * prophet<slot>.mem in Bristol 0.60.11 (72-byte header, then device
 * floats in locations-table order; ACTIVE_DEVS = 48). The
 * Prophet-10 panel loads the same "prophet" memories as the
 * Prophet-5 (pro10Memory/pro10MemoryLower call
 * loadMemory(synth, "prophet", ...)), and every shipped file's
 * header algo string is "prophet", so Bristol's loader accepts all
 * 66 of them here — no algo-string rejection. Upper manual starts
 * on slot 11, lower on slot 12 (pro10Configure). Most files carry
 * 47 floats; Bristol's read(active=48) then leaves device 47
 * (LayerPanning) at its previous value (0 after memForce at
 * startup). Seeded here deterministically as 0.0 for those files;
 * prophet11/12/882.mem carry a 48th float (~0.5, pan centre) and
 * seed it verbatim. Seeded only when no slot is occupied, so user
 * memories from a DAW project are never overwritten. Empty slot =
 * FRE, as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{0.99382871f, 0.97624874f, 0.0f, 1.0f, 1.0f, 0.17838116f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.91130054f, 0.0f, 2.0f, 0.48548213f, 1.0f, 0.0f, 1.0f, 0.12345885f, 0.0f,
			1.0f, 0.0f, 0.0f, 0.73062217f, 0.95705599f, 0.0f, 0.0f, 0.85039371f, 0.27280936f, 1.0f, 0.071428575f,
			0.14976782f, 0.0f, 0.10146769f, 0.0f, 0.70866144f, 0.84000868f, 0.093151659f, 0.5f, 0.99224806f, 0.5f}},
	{12,
		{0.97624874f, 0.0f, 0.0f, 1.0f, 1.0f, 0.63734698f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f,
			1.0f, 1.0f, 0.97376913f, 1.0f, 3.0f, 0.49419692f, 1.0f, 0.0f, 1.0f, 0.61180186f, 0.0f, 1.0f, 0.0061035156f,
			0.0f, 1.0f, 1.0f, 0.0f, 0.06352523f, 0.74594027f, 0.37226552f, 1.0f, 0.0f, 0.79640144f, 0.16127224f,
			0.10218663f, 0.0f, 0.58433348f, 0.29227674f, 0.035524026f, 0.5f, 0.8917709f, 0.53839606f}},
	{13,
		{0.97624874f, 0.0f, 0.0f, 0.0f, 1.0f, 0.79106247f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.87840474f, 0.0f, 3.0f, 0.49419692f, 1.0f, 1.0f, 1.0f, 0.18323046f, 0.0f, 1.0f, 0.025114544f,
			0.0f, 1.0f, 1.0f, 0.0f, 0.086981244f, 0.0f, 1.0f, 1.0f, 0.21428572f, 0.24163698f, 0.52089506f, 0.10218663f,
			0.00067138672f, 0.58433348f, 0.87347931f, 0.035524026f, 0.5f, 0.99118185f, 0.0f}},
	{14,
		{0.97624874f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.83872777f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.87840474f, 0.0f, 3.0f, 0.49419692f, 1.0f, 0.0f, 1.0f, 0.18323046f, 0.0f, 1.0f,
			0.0036621094f, 1.0f, 1.0f, 1.0f, 0.0f, 0.17588966f, 0.16972621f, 1.0f, 1.0f, 0.0f, 0.34417266f, 0.52089506f,
			0.10218663f, 0.0f, 0.58433348f, 0.9285714f, 0.035524026f, 0.5f, 0.99118185f, 0.0f}},
	{15,
		{0.97624874f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.83872777f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.87840474f, 0.0f, 3.0f, 0.49419692f, 1.0f, 0.0f, 1.0f, 0.18323046f, 0.0f, 1.0f,
			0.0061035156f, 0.0f, 1.0f, 1.0f, 0.0f, 0.17588966f, 0.16972621f, 1.0f, 1.0f, 0.0f, 0.34417266f, 0.52089506f,
			0.10218663f, 0.0f, 0.58433348f, 0.9285714f, 0.035524026f, 0.5f, 0.99118185f, 0.0f}},
	{16,
		{0.97624874f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.83872777f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.87840474f, 0.0f, 3.0f, 0.49419692f, 1.0f, 0.0f, 1.0f, 0.18323046f, 0.0f, 1.0f,
			0.0061035156f, 0.0f, 1.0f, 1.0f, 0.0f, 0.17588966f, 0.16972621f, 1.0f, 1.0f, 0.0f, 0.34417266f, 0.52089506f,
			0.10218663f, 0.0f, 0.58433348f, 0.9285714f, 0.035524026f, 0.5f, 0.99118185f, 0.0f}},
	{17,
		{0.97624874f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.87347931f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			4.0f, 0.0f, 1.0f, 0.87840474f, 0.0f, 1.0f, 0.49694824f, 0.0f, 0.0f, 1.0f, 0.84915274f, 0.0f, 1.0f,
			0.0061035156f, 1.0f, 1.0f, 1.0f, 0.0f, 0.1205118f, 0.30871391f, 1.0f, 1.0f, 0.00061035156f, 0.34417266f,
			0.52089506f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{18,
		{1.0f, 0.002555208f, 1.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 2.0f, 1.0f, 1.0f, 0.36622986f, 1.0f, 1.0f, 0.45034209f, 0.0f, 1.0f, 1.0f, 0.69214004f, 0.0f, 1.0f,
			0.0f, 0.0f, 0.72447604f, 0.95029449f, 0.0f, 0.24314374f, 0.040833212f, 0.56746191f, 0.0f, 0.039657205f,
			0.5f, 0.19339065f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.89680004f,
			0.0f}},
	{21,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.01019033f, 0.071428575f, 1.0f, 0.028912706f, 0.053299703f,
			0.0f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{22,
		{0.77399558f, 0.0f, 1.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.84632856f, 1.0f, 0.0f, 1.0f, 0.11087601f, 0.0f, 1.0f,
			0.0048828125f, 1.0f, 0.9553237f, 0.72150838f, 0.0f, 0.34503469f, 0.17363726f, 0.12995222f, 1.0f,
			0.022999624f, 0.033032518f, 0.0f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f,
			0.99118185f, 0.0f}},
	{23,
		{0.77399558f, 0.0f, 1.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.11087601f, 0.0f, 1.0f, 0.0048828125f,
			0.0f, 0.9553237f, 0.72150838f, 0.12482987f, 0.34503469f, 0.17363726f, 0.12995222f, 1.0f, 0.022999624f,
			0.13522296f, 0.0f, 0.25019026f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f,
			0.0f}},
	{24,
		{0.77399558f, 0.0f, 1.0f, 1.0f, 1.0f, 0.98060173f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.67557096f, 0.0f, 2.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.11087601f, 0.0f, 1.0f, 0.0048828125f, 0.0f,
			0.9553237f, 0.72150838f, 0.12482987f, 0.34503469f, 0.17363726f, 0.12995222f, 1.0f, 0.022999624f,
			0.13522296f, 0.0f, 0.25019026f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f,
			0.0f}},
	{25,
		{0.73197615f, 0.64872259f, 0.0f, 1.0f, 1.0f, 0.98060173f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.11087601f, 0.0f, 1.0f, 0.0048828125f,
			0.0f, 0.9553237f, 0.72150838f, 0.12482987f, 0.34503469f, 0.17363726f, 0.12995222f, 1.0f, 0.022999624f,
			0.13522296f, 0.0f, 0.25019026f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f,
			0.0f}},
	{26,
		{0.73197615f, 0.64872259f, 0.0f, 1.0f, 1.0f, 0.98060173f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.72150838f, 0.12482987f, 0.18097943f, 0.30068606f, 1.0f, 1.0f, 0.11823353f, 0.27880362f,
			0.75896198f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{27,
		{0.55062032f, 0.017395157f, 0.0f, 1.0f, 1.0f, 0.4809238f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.18652011f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.55852365f, 1.0f, 0.0f, 0.43911427f, 0.50727177f, 1.0f, 1.0f, 0.11823353f, 0.27880362f, 0.75896198f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{28,
		{0.55062032f, 0.017395157f, 0.0f, 1.0f, 1.0f, 0.4809238f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.071428575f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.18652011f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.55852365f, 1.0f, 0.0f, 0.21428572f, 0.15576206f, 0.47827691f, 1.0f, 0.11823353f, 0.27880362f, 0.75896198f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{31,
		{0.96696746f, 0.67194396f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.55429441f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.64285713f, 0.0f, 1.0f, 0.0030517578f, 0.0f,
			1.0f, 0.59146285f, 0.0f, 0.038122296f, 0.22254781f, 0.83710861f, 1.0f, 0.031033792f, 0.19553606f,
			0.12159529f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{32,
		{0.55062032f, 0.0f, 1.0f, 1.0f, 1.0f, 0.98060173f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.89948463f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.83733398f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.55852365f, 1.0f, 0.0f, 0.49134505f, 0.22254781f, 0.23077597f, 1.0f, 0.30458072f, 0.3265475f, 0.55125189f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{33,
		{0.55062032f, 0.0f, 1.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.3224673f, 0.0f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.32960898f, 0.0f, 1.0f, 0.0030517578f, 0.0f,
			0.82855791f, 1.0f, 0.0f, 0.49134505f, 0.22254781f, 0.23077597f, 1.0f, 0.30458072f, 0.3265475f, 0.55125189f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{34,
		{0.55062032f, 0.0f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			1.0f, 1.0f, 0.89948463f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.83733398f, 0.0f, 1.0f, 0.0030517578f, 0.0f,
			0.82855791f, 1.0f, 0.0f, 0.49134505f, 0.22254781f, 0.23077597f, 1.0f, 0.077293999f, 0.12108649f,
			0.55125189f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{35,
		{0.55062032f, 0.0f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.89948463f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.83733398f, 0.0f, 1.0f, 0.0030517578f, 0.0f,
			0.0f, 1.0f, 0.0f, 0.35064951f, 0.83027381f, 0.0f, 1.0f, 0.077293999f, 0.48299739f, 0.55125189f, 0.25019026f,
			0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{36,
		{0.96696746f, 0.24247828f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.89948463f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.28349653f, 0.0f, 1.0f, 0.0030517578f,
			0.0f, 0.91560119f, 0.86782968f, 0.0f, 0.20131551f, 0.35343131f, 0.21428572f, 1.0f, 0.031033792f,
			0.19553606f, 0.55125189f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f,
			0.99118185f, 0.0f}},
	{37,
		{0.96696746f, 0.67194396f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.89948463f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.28349653f, 0.0f, 1.0f, 0.0030517578f,
			0.0f, 0.91560119f, 0.86782968f, 0.0f, 0.20131551f, 0.35343131f, 0.83710861f, 1.0f, 0.031033792f,
			0.19553606f, 0.12159529f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f,
			0.99118185f, 0.0f}},
	{38,
		{0.96696746f, 0.67194396f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.55429441f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.64285713f, 0.0f, 1.0f, 0.0030517578f,
			0.0f, 1.0f, 0.59146285f, 0.0f, 0.038122296f, 0.22254781f, 0.83710861f, 1.0f, 0.031033792f, 0.19553606f,
			0.12159529f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{41,
		{0.36300829f, 0.4062261f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.55429441f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.64285713f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.0f, 0.0057287277f, 0.65242153f, 1.0f, 0.0f, 0.3983956f, 0.80584186f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{42,
		{0.96696746f, 0.4062261f, 0.0f, 1.0f, 1.0f, 0.97919172f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			2.0f, 0.0f, 1.0f, 0.55429441f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.64285713f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.0f, 0.0057287277f, 0.65242153f, 1.0f, 0.0f, 0.3983956f, 0.68741667f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{43,
		{0.96696746f, 0.4062261f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.0f, 0.0057287277f, 0.65242153f, 1.0f, 0.0f, 0.3983956f, 0.68741667f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{44,
		{0.96696746f, 0.19415812f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.00038052365f, 0.18772735f, 0.65242153f, 1.0f, 0.0f, 0.3983956f,
			0.68741667f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{45,
		{0.96696746f, 0.19415812f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.14682379f, 0.18772735f, 0.27280936f, 1.0f, 0.0f, 0.3983956f, 0.68741667f,
			0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.053299703f, 0.5f, 0.99118185f, 0.0f}},
	{46,
		{0.96696746f, 0.86262774f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.14682379f, 0.18772735f, 0.99585414f, 1.0f, 0.69870609f, 0.68038565f,
			0.68741667f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.053299703f, 0.5f, 0.99118185f, 0.0f}},
	{47,
		{0.96696746f, 0.86262774f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.14682379f, 0.18772735f, 0.99585414f, 1.0f, 0.19956996f, 0.68038565f,
			0.42134875f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.053299703f, 0.5f, 0.99118185f, 0.0f}},
	{48,
		{0.96696746f, 0.86262774f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0030517578f, 1.0f,
			0.87004781f, 0.99002856f, 0.0f, 0.14682379f, 0.18772735f, 0.99585414f, 1.0f, 0.19956996f, 0.68038565f,
			0.42134875f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.053299703f, 0.5f, 0.99118185f, 0.0f}},
	{51,
		{0.96696746f, 0.86262774f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.17717661f, 0.0f, 3.0f, 0.56530941f, 1.0f, 1.0f, 1.0f, 0.15576206f, 0.0f, 1.0f, 0.0030517578f,
			1.0f, 0.87004781f, 0.99002856f, 0.0f, 0.14682379f, 0.18772735f, 0.99585414f, 1.0f, 0.19956996f, 0.68038565f,
			0.42134875f, 0.25019026f, 0.00061035156f, 0.21428572f, 0.88243032f, 0.053299703f, 0.020808266f, 1.0f,
			0.0f}},
	{52,
		{0.54455948f, 0.59707689f, 0.0f, 1.0f, 1.0f, 0.25598103f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 3.0f, 1.0f, 1.0f, 0.2789728f, 1.0f, 1.0f, 0.61926538f, 0.0f, 1.0f, 1.0f, 0.70525026f, 0.0f,
			1.0f, 0.038714774f, 0.0f, 0.9553237f, 0.86544394f, 0.0f, 0.62378091f, 0.12746072f, 0.69286084f, 1.0f,
			0.0018310547f, 0.25164536f, 0.46996087f, 0.10218663f, 0.00061035156f, 1.0f, 0.96447599f, 0.10733312f, 0.5f,
			1.0f, 0.0f}},
	{53,
		{0.54455948f, 0.38295272f, 1.0f, 1.0f, 1.0f, 0.25598103f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 3.0f, 1.0f, 1.0f, 0.2789728f, 1.0f, 1.0f, 0.86685705f, 1.0f, 0.0f, 1.0f, 0.70525026f, 0.0f,
			1.0f, 0.038714774f, 0.0f, 0.9553237f, 0.61926538f, 0.0f, 0.32123831f, 0.20217754f, 0.69286084f, 1.0f,
			0.0018310547f, 0.25164536f, 0.46996087f, 0.10218663f, 0.00061035156f, 1.0f, 0.96447599f, 0.10733312f, 0.5f,
			1.0f, 0.0f}},
	{54,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.01019033f, 0.071428575f, 1.0f, 0.0018310547f, 0.053299703f,
			0.0f, 0.10218663f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.10733312f, 0.5f, 0.90523052f, 0.0f}},
	{55,
		{0.69128609f, 0.0f, 1.0f, 1.0f, 1.0f, 0.29293695f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.266316f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.22186014f, 0.0f, 1.0f, 0.11268132f, 0.0f,
			0.48187113f, 0.4672862f, 0.0f, 0.28929961f, 0.12995222f, 0.53271377f, 1.0f, 0.033467747f, 0.061864167f,
			0.0f, 0.10146769f, 0.0f, 0.70866144f, 0.33133301f, 0.093151659f, 0.5f, 0.99224806f, 0.0f}},
	{61,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 0.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.10543849f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.74368089f, 0.0f, 0.39753765f, 0.085392714f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{62,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 0.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.10543849f, 0.0f, 1.0f, 0.0061035156f,
			0.0f, 0.9553237f, 0.74368089f, 0.0f, 0.39753765f, 0.085392714f, 0.74287069f, 1.0f, 0.0061035156f,
			0.056290425f, 0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f,
			0.99118185f, 0.0f}},
	{63,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.10543849f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.74368089f, 0.0f, 0.39753765f, 0.01019033f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{64,
		{1.0f, 0.10982463f, 0.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.10543849f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.74368089f, 0.0f, 0.39753765f, 0.01019033f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{65,
		{1.0f, 0.10982463f, 0.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 0.0f, 1.0f, 1.0f, 0.85936058f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.74797249f, 1.0f, 0.0f, 0.096079893f, 0.14292243f, 0.74287069f, 1.0f, 0.0061035156f, 0.59285343f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.099913098f, 0.87004781f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{66,
		{1.0f, 0.10982463f, 0.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 0.0f, 1.0f, 1.0f, 0.85936058f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.74797249f, 1.0f, 0.28008115f, 0.096079893f, 0.14292243f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{67,
		{1.0f, 0.10982463f, 0.0f, 1.0f, 1.0f, 0.90276158f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 5.0f,
			0.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 1.0f, 1.0f, 1.0f, 0.85936058f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.74797249f, 1.0f, 0.28008115f, 0.096079893f, 0.14292243f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{68,
		{1.0f, 0.36101231f, 0.0f, 1.0f, 1.0f, 0.065158941f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			1.0f, 1.0f, 0.22410811f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.85936058f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.74797249f, 1.0f, 0.0f, 0.096079893f, 0.14292243f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{71,
		{0.16585676f, 1.0f, 1.0f, 1.0f, 0.0f, 0.30175495f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f,
			1.0f, 1.0f, 0.52664423f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.85936058f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.93443686f, 1.0f, 0.0f, 0.21428572f, 0.14292243f, 0.74287069f, 1.0f, 0.0061035156f, 0.056290425f,
			0.7766273f, 0.10218663f, 0.00061035156f, 0.58433348f, 0.9285714f, 0.10733312f, 0.5f, 0.99118185f, 0.0f}},
	{88,
		{0.97624874f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.83872777f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.87840474f, 0.0f, 3.0f, 0.49419692f, 1.0f, 0.0f, 1.0f, 0.18323046f, 0.0f, 1.0f,
			0.0061035156f, 0.0f, 1.0f, 1.0f, 0.0f, 0.17588966f, 0.16972621f, 1.0f, 1.0f, 0.0f, 0.34417266f, 0.52089506f,
			0.10218663f, 0.0f, 0.58433348f, 0.9285714f, 0.035524026f, 0.5f, 0.99118185f, 0.0f}},
	{111,
		{0.94344729f, 1.0f, 0.0f, 1.0f, 1.0f, 0.98476326f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.61577535f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.20755208f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.92337596f, 0.0f, 0.64285713f, 0.20131551f, 0.99059254f, 1.0f, 0.0f, 0.18251435f, 0.55125189f,
			0.083536744f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{112,
		{0.94344729f, 1.0f, 0.0f, 1.0f, 1.0f, 0.98476326f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.61577535f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.20755208f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.92337596f, 0.31492516f, 0.64285713f, 0.20131551f, 0.99059254f, 1.0f, 0.0f, 0.18251435f, 0.55125189f,
			0.083536744f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{113,
		{0.94344729f, 0.87891352f, 0.0f, 1.0f, 1.0f, 0.98476326f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.66866702f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.4722344f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.55062032f, 0.0f, 0.64285713f, 0.20131551f, 0.99059254f, 1.0f, 0.0f, 0.18251435f, 0.55125189f,
			0.083536744f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{114,
		{0.94344729f, 0.87891352f, 0.0f, 1.0f, 1.0f, 0.98476326f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.66866702f, 0.0f, 4.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.4722344f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.55062032f, 0.0f, 0.64285713f, 0.20131551f, 0.99059254f, 1.0f, 0.0f, 0.18251435f, 0.55125189f,
			0.083536744f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{115,
		{0.94344729f, 0.87891352f, 0.0f, 1.0f, 1.0f, 0.98476326f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.55062032f,
			0.0f, 0.64285713f, 0.20131551f, 0.99059254f, 1.0f, 0.038714774f, 0.18251435f, 0.55125189f, 0.083536744f,
			0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{116,
		{0.94344729f, 0.87891352f, 0.0f, 1.0f, 0.0f, 0.98476326f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			2.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0015258789f, 0.0f, 1.0f,
			0.55062032f, 0.0f, 0.64285713f, 0.083536744f, 0.99059254f, 1.0f, 0.038714774f, 0.18251435f, 0.55125189f,
			0.083536744f, 0.00061035156f, 0.21428572f, 0.83027381f, 0.22360532f, 0.5f, 0.99118185f, 0.0f}},
	{221,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.67557096f, 0.0f, 1.0f, 0.49209666f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.1172088f, 0.0f, 0.39883816f, 0.51512265f, 0.87004781f, 0.0f, 0.0f, 0.66098601f, 0.54064846f,
			0.10218663f, 0.00061035156f, 0.78571427f, 0.54308075f, 0.10733312f, 0.5f, 1.0f, 0.0f}},
	{222,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.1851989f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.67557096f, 1.0f, 2.0f, 0.49209666f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.2637867f, 0.033409104f, 0.39883816f, 0.51512265f, 0.87004781f, 1.0f, 0.0f, 0.66098601f,
			0.54064846f, 0.10218663f, 0.00061035156f, 0.78571427f, 0.54308075f, 0.10733312f, 0.5f, 1.0f, 0.0f}},
	{223,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.1851989f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.67557096f, 0.0f, 2.0f, 0.49209666f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.2637867f, 0.0f, 0.39883816f, 0.51512265f, 0.87004781f, 1.0f, 0.0f, 0.66098601f, 0.54064846f,
			0.10218663f, 0.00061035156f, 0.78571427f, 0.54308075f, 0.10733312f, 0.5f, 1.0f, 0.0f}},
	{661,
		{0.8852154f, 0.071428575f, 1.0f, 0.0f, 1.0f, 0.17838116f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.82696706f, 0.0f, 2.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.9285714f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.71534491f, 0.95705599f, 0.047836799f, 0.0f, 0.88605559f, 0.44147635f, 1.0f, 0.015625f, 0.078162208f,
			0.8866179f, 0.071428575f, 0.00061035156f, 0.7675854f, 0.84000868f, 0.49272823f, 0.5f, 1.0f, 0.0f}},
	{771,
		{1.0f, 0.079331912f, 0.0f, 1.0f, 1.0f, 0.99998879f, 0.0f, 1.0f, 0.0f, 0.010927922f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 2.0f, 0.0f, 1.0f, 0.4376069f, 0.0f, 2.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.34923953f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.30946553f, 0.2766788f, 0.0f, 0.18251435f, 0.12345885f, 0.23441331f, 1.0f, 0.66866702f, 0.89585763f,
			0.76558667f, 0.10218663f, 0.024258368f, 0.7675854f, 0.77360612f, 0.10733312f, 0.5f, 0.90523052f, 0.0f}},
	{881,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.31406212f, 0.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.57865125f, 0.0f, 1.0f, 0.11823353f, 0.12995222f, 0.0f,
			0.10218663f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.10733312f, 0.5f, 1.0f, 0.0f}},
	{882,
		{1.0f, 0.73957318f, 1.0f, 1.0f, 0.0f, 0.13712841f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			4.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 0.0f, 1.0f, 0.12995222f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.9553237f, 1.0f, 0.0f, 0.39753765f, 0.57865125f, 0.0f, 1.0f, 0.11823353f, 0.12995222f, 0.0f,
			0.10218663f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.10733312f, 0.5f, 1.0f, 0.50908703f}},
	{883,
		{1.0f, 0.51754773f, 0.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.57865125f, 0.0f, 1.0f, 0.11823353f, 0.12995222f, 0.0f,
			0.79480129f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.49373037f, 0.5f, 1.0f, 0.0f}},
	{884,
		{1.0f, 0.39085606f, 0.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.39691684f, 0.48864657f, 1.0f, 0.11823353f, 0.12995222f,
			0.0f, 0.79480129f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.49373037f, 0.5f, 1.0f, 0.0f}},
	{885,
		{1.0f, 0.39085606f, 0.0f, 1.0f, 1.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.39691684f, 0.48864657f, 1.0f, 0.11823353f, 0.12995222f,
			0.8184281f, 0.79480129f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.49373037f, 0.5f, 1.0f, 0.0f}},
	{886,
		{1.0f, 0.39085606f, 0.0f, 1.0f, 1.0f, 0.1247068f, 0.0f, 1.0f, 0.0f, 0.010927922f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.39691684f, 0.48864657f, 1.0f, 0.0f, 0.065918401f,
			0.85752338f, 0.79480129f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.49373037f, 0.5f, 1.0f, 0.0f}},
	{887,
		{1.0f, 0.39085606f, 1.0f, 0.0f, 1.0f, 0.1247068f, 0.0f, 1.0f, 0.0f, 0.010927922f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.31406212f, 1.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.03125f,
			1.0f, 0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.39691684f, 0.48864657f, 1.0f, 0.0f, 0.065918401f,
			0.85752338f, 0.79480129f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.49373037f, 0.5f, 1.0f, 0.0f}},
	{888,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.92390859f, 0.0f, 1.0f, 0.0f, 0.010927922f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.31406212f, 0.0f, 1.0f, 0.84632856f, 1.0f, 1.0f, 0.0f, 0.11087601f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.72150838f, 0.0f, 0.39753765f, 0.01019033f, 0.0f, 1.0f, 0.11823353f, 0.12995222f, 0.0f,
			0.10218663f, 0.00061035156f, 0.7675854f, 0.77360612f, 0.10733312f, 0.5f, 0.90523052f, 0.0f}},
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

/* Factory slots 11/12 are the startup manuals; the editor's
 * post-sync call must not overwrite them with host state.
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

/* Sequencer seam: libbrighton references these; the panel file drives
 * the engine arpeggiator/sequencer directly through controller-64
 * messages (forwarded below); sequence/chord learn state lives in
 * the processor, so these file seams are inert stubs. */
int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	(void) algo;
	(void) location;
	(void) flags;
	/* Same allocation brightonRoutines.c loadSequence() does before
	 * looking for the file: brightonProphet10.c writes into
	 * seq->param (chord/seq learn) and must not dereference NULL.
	 * No sequence files in the plugin, so report not-found. */
	if (seq->param == NULL)
	{
		seq->param = (float *) calloc(1, sizeof(arpeggiatorMemory));
		seq->count = sizeof(arpeggiatorMemory) / sizeof(float);
		seq->active = seq->count;
		seq->vers = 0;
	}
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

/* The engine seam: every panel/keyboard/mod change in
 * brightonProphet10.c and brightonKeyboards.h arrives here as
 * (chan, controller, operator, value), the same tuple Bristol sends
 * to its engine. chan is the layer sid (5 upper / 10 lower) for
 * panel dispatch, or the manual MIDI channel for keyboard/mod
 * panels. Forward to JUCE. */
int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	if (bj_midi_fn)
	{
		bj_midi_fn(controller, oper, value, chan);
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
	(void) controller;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, oper, value, chan);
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

/* Brisbane P4.7 presets (BjPresets.h). A memory is one manual's
 * patch (48 devices); the preset box loads it as the upper Load does
 * (pro10Memory case 1: panel to Upper, loadMemory into the upper
 * manual) and then selects Poly, so the result never depends on the
 * lower manual. The Classic Load buttons are unchanged. */
void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed(&bj_synth);
}

int
bjMemoryLoadViaPanel(int slot)
{
	brightonEvent event;
	int loc = slot - bj_synth.mbi;
	if (bj_synth.win == 0 || bj_synth.mem.param == 0 || loc < 0)
	{
		return -1;
	}
	bjMemorySeed(&bj_synth);
	if (slot < 0 || slot >= BJ_MEMORY_SLOTS || !bj_mem_occupied[slot])
	{
		return -1;
	}
	memset(&event, 0, sizeof(event));
	if (bj_synth.mem.param[95] == 0)
	{ /* PANEL_SWITCH: show Upper */
		event.type = BRIGHTON_FLOAT;
		event.value = 1.0f;
		brightonParamChange(bj_synth.win, 0, 95, &event);
	}
	bj_synth.bank = (loc / 10) * 10;
	bj_synth.location = loc % 10;
	if (loadMemory(&bj_synth, "prophet", 0, loc, bj_synth.mem.active, 0, 0) < 0)
	{
		return -1;
	}
	bjSetDevicePanel(bj_synth.win, 0, 53, 1.0f); /* mode Poly */
	return 0;
}

/* Memory index -> device of the upper Load: [0..47] main panel. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	(void) value;
	if (index < 0 || index >= BJ_MEMORY_ACTIVE)
	{
		return 0;
	}
	*panel = 0;
	*device = index;
	return 1;
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&pro10App, panel, device);
}
