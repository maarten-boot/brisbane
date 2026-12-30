/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonProphet.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp prophetApp;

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
	/* OPERATIONAL is set by brightonProphet.c prophetConfigure() itself;
	 * pre-setting it would make prophetConfigure return early and the
	 * keyboard panel would never be exposed. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "prophet");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &prophetApp;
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

/* brightonProphet.c calls configureGlobals() (defined in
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
 * floats in locations-table order; ACTIVE_DEVS = 47). All 66 files
 * shipped are seeded at their filename slot, addressed by the
 * panel as bank+location (11-18, 21-28, ... 71, 88, and the
 * three-digit bank-select locations 111-116, 221-223, 661, 771,
 * 881-888). prophet11.mem / prophet12.mem / prophet882.mem carry a
 * 48th float (device 47 Release); only the 47 active devices are
 * seeded, exactly as loadMemory(active=47) reads them.
 * prophetConfigure loads slot 11 at startup. Seeded only when no
 * slot is occupied, so user memories from a DAW project are never
 * overwritten. Empty slot = FRE, as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{0.9938287f, 0.9762487f, 0.0f, 1.0f, 1.0f, 0.1783812f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.9113005f, 0.0f, 2.0f, 0.4854821f, 1.0f, 0.0f, 1.0f, 0.1234589f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.7306222f, 0.957056f, 0.0f, 0.0f, 0.8503937f, 0.2728094f, 1.0f, 0.07142857f, 0.1497678f, 0.0f,
			0.1014677f, 0.0f, 0.7086614f, 0.8400087f, 0.09315166f, 0.5f, 0.9922481f}},
	{12,
		{0.9762487f, 0.0f, 0.0f, 1.0f, 1.0f, 0.637347f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f,
			1.0f, 1.0f, 0.9737691f, 1.0f, 3.0f, 0.4941969f, 1.0f, 0.0f, 1.0f, 0.6118019f, 0.0f, 1.0f, 0.006103516f,
			0.0f, 1.0f, 1.0f, 0.0f, 0.06352523f, 0.7459403f, 0.3722655f, 1.0f, 0.0f, 0.7964014f, 0.1612722f, 0.1021866f,
			0.0f, 0.5843335f, 0.2922767f, 0.03552403f, 0.5f, 0.8917709f}},
	{13,
		{0.9762487f, 0.0f, 0.0f, 0.0f, 1.0f, 0.7910625f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.8784047f, 0.0f, 3.0f, 0.4941969f, 1.0f, 1.0f, 1.0f, 0.1832305f, 0.0f, 1.0f, 0.02511454f, 0.0f,
			1.0f, 1.0f, 0.0f, 0.08698124f, 0.0f, 1.0f, 1.0f, 0.2142857f, 0.241637f, 0.5208951f, 0.1021866f,
			0.0006713867f, 0.5843335f, 0.8734793f, 0.03552403f, 0.5f, 0.9911819f}},
	{14,
		{0.9762487f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.8387278f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.8784047f, 0.0f, 3.0f, 0.4941969f, 1.0f, 0.0f, 1.0f, 0.1832305f, 0.0f, 1.0f,
			0.003662109f, 1.0f, 1.0f, 1.0f, 0.0f, 0.1758897f, 0.1697262f, 1.0f, 1.0f, 0.0f, 0.3441727f, 0.5208951f,
			0.1021866f, 0.0f, 0.5843335f, 0.9285714f, 0.03552403f, 0.5f, 0.9911819f}},
	{15,
		{0.9762487f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.8387278f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.8784047f, 0.0f, 3.0f, 0.4941969f, 1.0f, 0.0f, 1.0f, 0.1832305f, 0.0f, 1.0f,
			0.006103516f, 0.0f, 1.0f, 1.0f, 0.0f, 0.1758897f, 0.1697262f, 1.0f, 1.0f, 0.0f, 0.3441727f, 0.5208951f,
			0.1021866f, 0.0f, 0.5843335f, 0.9285714f, 0.03552403f, 0.5f, 0.9911819f}},
	{16,
		{0.9762487f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.8387278f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.8784047f, 0.0f, 3.0f, 0.4941969f, 1.0f, 0.0f, 1.0f, 0.1832305f, 0.0f, 1.0f,
			0.006103516f, 0.0f, 1.0f, 1.0f, 0.0f, 0.1758897f, 0.1697262f, 1.0f, 1.0f, 0.0f, 0.3441727f, 0.5208951f,
			0.1021866f, 0.0f, 0.5843335f, 0.9285714f, 0.03552403f, 0.5f, 0.9911819f}},
	{17,
		{0.9762487f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.8734793f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			4.0f, 0.0f, 1.0f, 0.8784047f, 0.0f, 1.0f, 0.4969482f, 0.0f, 0.0f, 1.0f, 0.8491527f, 0.0f, 1.0f,
			0.006103516f, 1.0f, 1.0f, 1.0f, 0.0f, 0.1205118f, 0.3087139f, 1.0f, 1.0f, 0.0006103516f, 0.3441727f,
			0.5208951f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{18,
		{1.0f, 0.002555208f, 1.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			2.0f, 1.0f, 1.0f, 0.3662299f, 1.0f, 1.0f, 0.4503421f, 0.0f, 1.0f, 1.0f, 0.69214f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.724476f, 0.9502945f, 0.0f, 0.2431437f, 0.04083321f, 0.5674619f, 0.0f, 0.03965721f, 0.5f, 0.1933907f,
			0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.8968f}},
	{21,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.01019033f, 0.07142857f, 1.0f, 0.02891271f, 0.0532997f, 0.0f,
			0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{22,
		{0.7739956f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.8463286f, 1.0f, 0.0f, 1.0f, 0.110876f, 0.0f, 1.0f, 0.004882812f,
			1.0f, 0.9553237f, 0.7215084f, 0.0f, 0.3450347f, 0.1736373f, 0.1299522f, 1.0f, 0.02299962f, 0.03303252f,
			0.0f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{23,
		{0.7739956f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.110876f, 0.0f, 1.0f, 0.004882812f, 0.0f,
			0.9553237f, 0.7215084f, 0.1248299f, 0.3450347f, 0.1736373f, 0.1299522f, 1.0f, 0.02299962f, 0.135223f, 0.0f,
			0.2501903f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{24,
		{0.7739956f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9806017f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.675571f, 0.0f, 2.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.110876f, 0.0f, 1.0f, 0.004882812f, 0.0f,
			0.9553237f, 0.7215084f, 0.1248299f, 0.3450347f, 0.1736373f, 0.1299522f, 1.0f, 0.02299962f, 0.135223f, 0.0f,
			0.2501903f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{25,
		{0.7319762f, 0.6487226f, 0.0f, 1.0f, 1.0f, 0.9806017f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.110876f, 0.0f, 1.0f, 0.004882812f, 0.0f,
			0.9553237f, 0.7215084f, 0.1248299f, 0.3450347f, 0.1736373f, 0.1299522f, 1.0f, 0.02299962f, 0.135223f, 0.0f,
			0.2501903f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{26,
		{0.7319762f, 0.6487226f, 0.0f, 1.0f, 1.0f, 0.9806017f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.1248299f, 0.1809794f, 0.3006861f, 1.0f, 1.0f, 0.1182335f, 0.2788036f, 0.758962f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.1073331f, 0.5f, 0.9911819f}},
	{27,
		{0.5506203f, 0.01739516f, 0.0f, 1.0f, 1.0f, 0.4809238f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.1865201f, 0.0f, 1.0f, 0.0f, 0.0f, 0.5585237f,
			1.0f, 0.0f, 0.4391143f, 0.5072718f, 1.0f, 1.0f, 0.1182335f, 0.2788036f, 0.758962f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.1073331f, 0.5f, 0.9911819f}},
	{28,
		{0.5506203f, 0.01739516f, 0.0f, 1.0f, 1.0f, 0.4809238f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.07142857f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.1865201f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.5585237f, 1.0f, 0.0f, 0.2142857f, 0.1557621f, 0.4782769f, 1.0f, 0.1182335f, 0.2788036f, 0.758962f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{31,
		{0.9669675f, 0.671944f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.5542944f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.6428571f, 0.0f, 1.0f, 0.003051758f, 0.0f,
			1.0f, 0.5914629f, 0.0f, 0.0381223f, 0.2225478f, 0.8371086f, 1.0f, 0.03103379f, 0.1955361f, 0.1215953f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{32,
		{0.5506203f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9806017f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.8994846f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.837334f, 0.0f, 1.0f, 0.0f, 0.0f, 0.5585237f,
			1.0f, 0.0f, 0.491345f, 0.2225478f, 0.230776f, 1.0f, 0.3045807f, 0.3265475f, 0.5512519f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{33,
		{0.5506203f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 0.3224673f, 0.0f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.329609f, 0.0f, 1.0f, 0.003051758f, 0.0f,
			0.8285579f, 1.0f, 0.0f, 0.491345f, 0.2225478f, 0.230776f, 1.0f, 0.3045807f, 0.3265475f, 0.5512519f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{34,
		{0.5506203f, 0.0f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			1.0f, 1.0f, 0.8994846f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.837334f, 0.0f, 1.0f, 0.003051758f, 0.0f,
			0.8285579f, 1.0f, 0.0f, 0.491345f, 0.2225478f, 0.230776f, 1.0f, 0.077294f, 0.1210865f, 0.5512519f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{35,
		{0.5506203f, 0.0f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.8994846f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.837334f, 0.0f, 1.0f, 0.003051758f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.3506495f, 0.8302738f, 0.0f, 1.0f, 0.077294f, 0.4829974f, 0.5512519f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{36,
		{0.9669675f, 0.2424783f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.8994846f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.2834965f, 0.0f, 1.0f, 0.003051758f,
			0.0f, 0.9156012f, 0.8678297f, 0.0f, 0.2013155f, 0.3534313f, 0.2142857f, 1.0f, 0.03103379f, 0.1955361f,
			0.5512519f, 0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{37,
		{0.9669675f, 0.671944f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.8994846f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.2834965f, 0.0f, 1.0f, 0.003051758f,
			0.0f, 0.9156012f, 0.8678297f, 0.0f, 0.2013155f, 0.3534313f, 0.8371086f, 1.0f, 0.03103379f, 0.1955361f,
			0.1215953f, 0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{38,
		{0.9669675f, 0.671944f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.5542944f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.6428571f, 0.0f, 1.0f, 0.003051758f,
			0.0f, 1.0f, 0.5914629f, 0.0f, 0.0381223f, 0.2225478f, 0.8371086f, 1.0f, 0.03103379f, 0.1955361f, 0.1215953f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{41,
		{0.3630083f, 0.4062261f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.5542944f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.6428571f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.8700478f, 0.9900286f, 0.0f, 0.0f, 0.005728728f, 0.6524215f, 1.0f, 0.0f, 0.3983956f, 0.8058419f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8824303f, 0.2236053f, 0.5f, 0.9911819f}},
	{42,
		{0.9669675f, 0.4062261f, 0.0f, 1.0f, 1.0f, 0.9791917f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			2.0f, 0.0f, 1.0f, 0.5542944f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.6428571f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.8700478f, 0.9900286f, 0.0f, 0.0f, 0.005728728f, 0.6524215f, 1.0f, 0.0f, 0.3983956f, 0.6874167f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8824303f, 0.2236053f, 0.5f, 0.9911819f}},
	{43,
		{0.9669675f, 0.4062261f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8700478f,
			0.9900286f, 0.0f, 0.0f, 0.005728728f, 0.6524215f, 1.0f, 0.0f, 0.3983956f, 0.6874167f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8824303f, 0.2236053f, 0.5f, 0.9911819f}},
	{44,
		{0.9669675f, 0.1941581f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8700478f,
			0.9900286f, 0.0f, 0.0003805236f, 0.1877273f, 0.6524215f, 1.0f, 0.0f, 0.3983956f, 0.6874167f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8824303f, 0.2236053f, 0.5f, 0.9911819f}},
	{45,
		{0.9669675f, 0.1941581f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8700478f,
			0.9900286f, 0.0f, 0.1468238f, 0.1877273f, 0.2728094f, 1.0f, 0.0f, 0.3983956f, 0.6874167f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8824303f, 0.0532997f, 0.5f, 0.9911819f}},
	{46,
		{0.9669675f, 0.8626277f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8700478f,
			0.9900286f, 0.0f, 0.1468238f, 0.1877273f, 0.9958541f, 1.0f, 0.6987061f, 0.6803856f, 0.6874167f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8824303f, 0.0532997f, 0.5f, 0.9911819f}},
	{47,
		{0.9669675f, 0.8626277f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8700478f,
			0.9900286f, 0.0f, 0.1468238f, 0.1877273f, 0.9958541f, 1.0f, 0.19957f, 0.6803856f, 0.4213488f, 0.2501903f,
			0.0006103516f, 0.2142857f, 0.8824303f, 0.0532997f, 0.5f, 0.9911819f}},
	{48,
		{0.9669675f, 0.8626277f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.003051758f, 1.0f,
			0.8700478f, 0.9900286f, 0.0f, 0.1468238f, 0.1877273f, 0.9958541f, 1.0f, 0.19957f, 0.6803856f, 0.4213488f,
			0.2501903f, 0.0006103516f, 0.2142857f, 0.8824303f, 0.0532997f, 0.5f, 0.9911819f}},
	{51,
		{0.9669675f, 0.8626277f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.1771766f, 0.0f, 3.0f, 0.5653094f, 1.0f, 1.0f, 1.0f, 0.1557621f, 0.0f, 1.0f, 0.003051758f,
			1.0f, 0.8700478f, 0.9900286f, 0.0f, 0.1468238f, 0.1877273f, 0.9958541f, 1.0f, 0.19957f, 0.6803856f,
			0.4213488f, 0.2501903f, 0.0006103516f, 0.2142857f, 0.8824303f, 0.0532997f, 0.02080827f, 1.0f}},
	{52,
		{0.5445595f, 0.5970769f, 0.0f, 1.0f, 1.0f, 0.255981f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 3.0f, 1.0f, 1.0f, 0.2789728f, 1.0f, 1.0f, 0.6192654f, 0.0f, 1.0f, 1.0f, 0.7052503f, 0.0f, 1.0f,
			0.03871477f, 0.0f, 0.9553237f, 0.8654439f, 0.0f, 0.6237809f, 0.1274607f, 0.6928608f, 1.0f, 0.001831055f,
			0.2516454f, 0.4699609f, 0.1021866f, 0.0006103516f, 1.0f, 0.964476f, 0.1073331f, 0.5f, 1.0f}},
	{53,
		{0.5445595f, 0.3829527f, 1.0f, 1.0f, 1.0f, 0.255981f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 3.0f, 1.0f, 1.0f, 0.2789728f, 1.0f, 1.0f, 0.8668571f, 1.0f, 0.0f, 1.0f, 0.7052503f, 0.0f, 1.0f,
			0.03871477f, 0.0f, 0.9553237f, 0.6192654f, 0.0f, 0.3212383f, 0.2021775f, 0.6928608f, 1.0f, 0.001831055f,
			0.2516454f, 0.4699609f, 0.1021866f, 0.0006103516f, 1.0f, 0.964476f, 0.1073331f, 0.5f, 1.0f}},
	{54,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.01019033f, 0.07142857f, 1.0f, 0.001831055f, 0.0532997f, 0.0f,
			0.1021866f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 0.9052305f}},
	{55,
		{0.6912861f, 0.0f, 1.0f, 1.0f, 1.0f, 0.292937f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.266316f, 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.2218601f, 0.0f, 1.0f, 0.1126813f, 0.0f,
			0.4818711f, 0.4672862f, 0.0f, 0.2892996f, 0.1299522f, 0.5327138f, 1.0f, 0.03346775f, 0.06186417f, 0.0f,
			0.1014677f, 0.0f, 0.7086614f, 0.331333f, 0.09315166f, 0.5f, 0.9922481f}},
	{61,
		{1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 0.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.1054385f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7436809f, 0.0f, 0.3975376f, 0.08539271f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{62,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 0.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.1054385f, 0.0f, 1.0f, 0.006103516f,
			0.0f, 0.9553237f, 0.7436809f, 0.0f, 0.3975376f, 0.08539271f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{63,
		{1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.1054385f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7436809f, 0.0f, 0.3975376f, 0.01019033f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{64,
		{1.0f, 0.1098246f, 0.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.1054385f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7436809f, 0.0f, 0.3975376f, 0.01019033f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{65,
		{1.0f, 0.1098246f, 0.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 0.0f, 1.0f, 1.0f, 0.8593606f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.7479725f, 1.0f, 0.0f, 0.09607989f, 0.1429224f, 0.7428707f, 1.0f, 0.006103516f, 0.5928534f, 0.7766273f,
			0.1021866f, 0.0006103516f, 0.0999131f, 0.8700478f, 0.1073331f, 0.5f, 0.9911819f}},
	{66,
		{1.0f, 0.1098246f, 0.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 0.0f, 1.0f, 1.0f, 0.8593606f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.7479725f, 1.0f, 0.2800812f, 0.09607989f, 0.1429224f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{67,
		{1.0f, 0.1098246f, 0.0f, 1.0f, 1.0f, 0.9027616f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 5.0f,
			0.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 1.0f, 1.0f, 1.0f, 0.8593606f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.7479725f, 1.0f, 0.2800812f, 0.09607989f, 0.1429224f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f,
			0.7766273f, 0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{68,
		{1.0f, 0.3610123f, 0.0f, 1.0f, 1.0f, 0.06515894f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 3.0f,
			1.0f, 1.0f, 0.2241081f, 0.0f, 1.0f, 0.8400346f, 1.0f, 0.0f, 1.0f, 0.8593606f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.7479725f, 1.0f, 0.0f, 0.09607989f, 0.1429224f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f, 0.7766273f,
			0.1021866f, 0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{71,
		{0.1658568f, 1.0f, 1.0f, 1.0f, 0.0f, 0.301755f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f,
			1.0f, 1.0f, 0.5266442f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.8593606f, 0.0f, 1.0f, 0.0f, 0.0f, 0.9344369f,
			1.0f, 0.0f, 0.2142857f, 0.1429224f, 0.7428707f, 1.0f, 0.006103516f, 0.05629043f, 0.7766273f, 0.1021866f,
			0.0006103516f, 0.5843335f, 0.9285714f, 0.1073331f, 0.5f, 0.9911819f}},
	{88,
		{0.9762487f, 0.3885847f, 0.0f, 1.0f, 1.0f, 0.8387278f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 1.0f, 1.0f, 0.8784047f, 0.0f, 3.0f, 0.4941969f, 1.0f, 0.0f, 1.0f, 0.1832305f, 0.0f, 1.0f,
			0.006103516f, 0.0f, 1.0f, 1.0f, 0.0f, 0.1758897f, 0.1697262f, 1.0f, 1.0f, 0.0f, 0.3441727f, 0.5208951f,
			0.1021866f, 0.0f, 0.5843335f, 0.9285714f, 0.03552403f, 0.5f, 0.9911819f}},
	{111,
		{0.9434473f, 1.0f, 0.0f, 1.0f, 1.0f, 0.9847633f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.6157753f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.2075521f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.923376f, 0.0f, 0.6428571f, 0.2013155f, 0.9905925f, 1.0f, 0.0f, 0.1825144f, 0.5512519f, 0.08353674f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{112,
		{0.9434473f, 1.0f, 0.0f, 1.0f, 1.0f, 0.9847633f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			1.0f, 1.0f, 0.6157753f, 0.0f, 3.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.2075521f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.923376f, 0.3149252f, 0.6428571f, 0.2013155f, 0.9905925f, 1.0f, 0.0f, 0.1825144f, 0.5512519f, 0.08353674f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{113,
		{0.9434473f, 0.8789135f, 0.0f, 1.0f, 1.0f, 0.9847633f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.668667f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.4722344f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.5506203f, 0.0f, 0.6428571f, 0.2013155f, 0.9905925f, 1.0f, 0.0f, 0.1825144f, 0.5512519f, 0.08353674f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{114,
		{0.9434473f, 0.8789135f, 0.0f, 1.0f, 1.0f, 0.9847633f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 0.668667f, 0.0f, 4.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.4722344f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
			0.5506203f, 0.0f, 0.6428571f, 0.2013155f, 0.9905925f, 1.0f, 0.0f, 0.1825144f, 0.5512519f, 0.08353674f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{115,
		{0.9434473f, 0.8789135f, 0.0f, 1.0f, 1.0f, 0.9847633f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.5506203f,
			0.0f, 0.6428571f, 0.2013155f, 0.9905925f, 1.0f, 0.03871477f, 0.1825144f, 0.5512519f, 0.08353674f,
			0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{116,
		{0.9434473f, 0.8789135f, 0.0f, 1.0f, 0.0f, 0.9847633f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			2.0f, 0.0f, 1.0f, 1.0f, 0.0f, 4.0f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.001525879f, 0.0f, 1.0f,
			0.5506203f, 0.0f, 0.6428571f, 0.08353674f, 0.9905925f, 1.0f, 0.03871477f, 0.1825144f, 0.5512519f,
			0.08353674f, 0.0006103516f, 0.2142857f, 0.8302738f, 0.2236053f, 0.5f, 0.9911819f}},
	{221,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.675571f, 0.0f, 1.0f, 0.4920967f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.1172088f, 0.0f, 0.3988382f, 0.5151227f, 0.8700478f, 0.0f, 0.0f, 0.660986f, 0.5406485f,
			0.1021866f, 0.0006103516f, 0.7857143f, 0.5430807f, 0.1073331f, 0.5f, 1.0f}},
	{222,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.1851989f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.675571f, 1.0f, 2.0f, 0.4920967f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.2637867f, 0.0334091f, 0.3988382f, 0.5151227f, 0.8700478f, 1.0f, 0.0f, 0.660986f, 0.5406485f,
			0.1021866f, 0.0006103516f, 0.7857143f, 0.5430807f, 0.1073331f, 0.5f, 1.0f}},
	{223,
		{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.1851989f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f,
			0.0f, 1.0f, 0.675571f, 0.0f, 2.0f, 0.4920967f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.2637867f, 0.0f, 0.3988382f, 0.5151227f, 0.8700478f, 1.0f, 0.0f, 0.660986f, 0.5406485f,
			0.1021866f, 0.0006103516f, 0.7857143f, 0.5430807f, 0.1073331f, 0.5f, 1.0f}},
	{661,
		{0.8852154f, 0.07142857f, 1.0f, 0.0f, 1.0f, 0.1783812f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 1.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f, 0.8269671f, 0.0f, 2.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.9285714f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.7153449f, 0.957056f, 0.0478368f, 0.0f, 0.8860556f, 0.4414763f, 1.0f, 0.015625f, 0.07816221f, 0.8866179f,
			0.07142857f, 0.0006103516f, 0.7675854f, 0.8400087f, 0.4927282f, 0.5f, 1.0f}},
	{771,
		{1.0f, 0.07933191f, 0.0f, 1.0f, 1.0f, 0.9999888f, 0.0f, 1.0f, 0.0f, 0.01092792f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			2.0f, 0.0f, 1.0f, 0.4376069f, 0.0f, 2.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.3492395f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.3094655f, 0.2766788f, 0.0f, 0.1825144f, 0.1234589f, 0.2344133f, 1.0f, 0.668667f, 0.8958576f, 0.7655867f,
			0.1021866f, 0.02425837f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 0.9052305f}},
	{881,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.5786512f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 1.0f}},
	{882,
		{1.0f, 0.7395732f, 1.0f, 1.0f, 0.0f, 0.1371284f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			4.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 0.0f, 1.0f, 0.1299522f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 1.0f, 0.0f, 0.3975376f, 0.5786512f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 1.0f}},
	{883,
		{1.0f, 0.5175477f, 0.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.5786512f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.7948013f,
			0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f}},
	{884,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.1182335f, 0.1299522f, 0.0f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f}},
	{885,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.1182335f, 0.1299522f, 0.8184281f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f}},
	{886,
		{1.0f, 0.3908561f, 0.0f, 1.0f, 1.0f, 0.1247068f, 0.0f, 1.0f, 0.0f, 0.01092792f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.0f, 0.0659184f, 0.8575234f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f}},
	{887,
		{1.0f, 0.3908561f, 1.0f, 0.0f, 1.0f, 0.1247068f, 0.0f, 1.0f, 0.0f, 0.01092792f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.3140621f, 1.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.03125f,
			1.0f, 0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.3969168f, 0.4886466f, 1.0f, 0.0f, 0.0659184f, 0.8575234f,
			0.7948013f, 0.0006103516f, 0.7675854f, 0.7736061f, 0.4937304f, 0.5f, 1.0f}},
	{888,
		{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9239086f, 0.0f, 1.0f, 0.0f, 0.01092792f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f,
			0.0f, 1.0f, 0.3140621f, 0.0f, 1.0f, 0.8463286f, 1.0f, 1.0f, 0.0f, 0.110876f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.9553237f, 0.7215084f, 0.0f, 0.3975376f, 0.01019033f, 0.0f, 1.0f, 0.1182335f, 0.1299522f, 0.0f, 0.1021866f,
			0.0006103516f, 0.7675854f, 0.7736061f, 0.1073331f, 0.5f, 0.9052305f}},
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

/* Factory slot 11 (prophet11.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the Prophet has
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

/* The engine seam: every panel/keyboard/mod change in brightonProphet.c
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
	return bjMemoryTarget(&prophetApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&prophetApp, panel, device);
}
