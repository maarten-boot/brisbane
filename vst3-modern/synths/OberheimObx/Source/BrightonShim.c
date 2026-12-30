/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonOBX.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp obxApp;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonOBX.c's obxInit() expects to find. */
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
	/* OPERATIONAL is set by brightonOBX.c obxConfigure() itself;
	 * pre-setting it would make obxConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "obx");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &obxApp;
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

/* brightonOBX.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonOBX.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memories, decoded verbatim from memory/obx/
 * obx<slot>.mem in Bristol 0.60.11 (72-byte header with algo
 * "obx" in every file, then device floats in locations-table
 * order; ACTIVE_DEVS = 43). All 21 shipped files are seeded at
 * their filename slot; the panel programmer addresses
 * bank*10+location (11-18, 21-28, ... 88), so 11-17, 22, 23,
 * 36 and 41 are panel-reachable and obxConfigure loads slot 11
 * at startup. Device 15 carries raw Osc1 PW and device 42 raw
 * Osc2 PW (0..16383, obxWaveform storage) in most files;
 * obx3.mem carries only 42 floats (device 42 seeded 0.0).
 * Seeded only when no slot is occupied, so user memories from
 * a DAW project are never overwritten. Empty slot = FRE (load
 * returns -1), as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{1,
		{0.0f, 1.0f, 0.38073462f, 0.12204888f, 1.0f, 0.0f, 0.0f, 0.38718197f, 0.0f, 0.0f, 1.0f, 0.80220455f, 0.0f, 1.0f,
			3.0f, 0.71070039f, 12.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.24852158f, 0.025013098f, 0.64959079f, 0.0f,
			1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.012904924f, 0.47419015f, 0.74115479f, 0.50166869f, 0.003585326f, 0.5f,
			0.87555796f, 0.51471573f, 0.87654114f, 1.0f, 2681.0f}},
	{2,
		{0.0f, 1.0f, 0.5f, 0.12204888f, 0.0f, 0.0f, 1.0f, 0.9285714f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 2.0f, 2892.0f,
			0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.071428575f, 0.97108728f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.012904924f, 0.47419015f, 0.0010592196f, 0.50166869f, 0.0f, 0.5f, 0.87555796f, 0.51471573f,
			0.87654114f, 1.0f, 2892.0f}},
	{3,
		{0.0f, 1.0f, 0.38073462f, 0.12204888f, 1.0f, 0.0f, 0.0f, 0.38718197f, 0.0f, 0.0f, 1.0f, 0.25884521f, 1.0f, 0.0f,
			3.0f, 0.35247999f, 12.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.65614259f, 0.19615684f, 0.72399992f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.082115747f, 0.47419015f, 0.6974557f, 0.50166869f, 0.0f, 0.5f, 0.87555796f,
			0.51471573f, 0.87654114f, 1.0f, 0.0f}},
	{4,
		{0.0f, 1.0f, 0.5f, 0.015579605f, 1.0f, 0.0f, 0.0f, 0.60695261f, 0.0f, 0.0f, 1.0f, 0.97422665f, 1.0f, 1.0f, 2.0f,
			5790.0f, 12.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.70457155f, 0.45874724f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.20217754f, 0.19976532f, 0.50166869f, 0.0f, 0.83311564f, 0.82823014f, 0.51471573f,
			0.92183781f, 1.0f, 11820.0f}},
	{5,
		{0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 0.53893578f, 0.0f, 0.0f, 1.0f, 0.94434839f, 0.0f, 1.0f, 2.0f,
			13110.0f, 31.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.12995222f, 0.12345885f, 0.5f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.012904924f, 0.33701527f, 0.74980974f, 0.50166869f, 0.00030517578f, 0.83311564f, 0.87555796f,
			0.51471573f, 0.87654114f, 1.0f, 13110.0f}},
	{6,
		{0.0f, 1.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 0.53893578f, 0.0f, 0.0f, 1.0f, 0.94434839f, 0.0f, 1.0f, 2.0f,
			13110.0f, 31.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.12995222f, 0.12345885f, 0.5f, 1.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.012904924f, 0.85277689f, 0.89266688f, 0.50166869f, 0.00030517578f, 1.0f, 0.64729261f,
			0.51471573f, 0.87654114f, 1.0f, 13110.0f}},
	{8,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{9,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{10,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{11,
		{0.0f, 0.0f, 0.54881352f, 0.012904924f, 1.0f, 0.0f, 0.0f, 0.94584233f, 0.0f, 0.0f, 1.0f, 0.84423792f, 1.0f,
			1.0f, 1.0f, 12311.0f, 24.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.14808108f, 0.77360612f, 0.19017574f,
			1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.091556162f, 0.21428572f, 0.078700349f, 0.17303297f, 0.0f, 0.20217754f,
			0.24605708f, 0.21428572f, 1.0f, 0.0f, 11361.0f}},
	{12,
		{0.0f, 0.0f, 0.50879431f, 0.15955092f, 1.0f, 0.0f, 0.0f, 0.0068441229f, 0.0f, 0.0f, 0.0f, 0.94154161f, 0.0f,
			1.0f, 0.0f, 12519.0f, 36.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.58065945f, 0.8047905f, 0.948699f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.21428572f, 0.0f, 0.17303297f, 0.0f, 0.20217754f, 0.24605708f,
			0.21428572f, 1.0f, 0.0f, 12519.0f}},
	{13,
		{0.0f, 0.0f, 0.50879431f, 0.020599436f, 1.0f, 0.0f, 0.0f, 0.9399249f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1836.0f, 12.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.61180186f, 0.90080583f, 0.948699f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.49413458f, 0.0f, 0.17303297f, 0.0f, 0.60308313f, 0.24605708f, 0.21428572f,
			0.81036562f, 0.0f, 1836.0f}},
	{14,
		{0.0f, 0.0f, 0.50879431f, 0.020599436f, 1.0f, 0.0f, 0.0f, 0.9399249f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1836.0f, 12.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.14682379f, 0.96447599f, 0.948699f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.14902842f, 0.49413458f, 0.0f, 0.17303297f, 0.0f, 0.60308313f, 0.24605708f, 0.21428572f,
			0.81036562f, 0.0f, 1836.0f}},
	{15,
		{0.00091552734f, 0.0f, 0.50879431f, 0.15955092f, 1.0f, 0.0f, 0.0f, 0.071428575f, 1.0f, 0.0f, 1.0f, 0.1842466f,
			1.0f, 1.0f, 1.0f, 14646.0f, 12.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0563059f, 0.8047905f, 0.948699f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.51768953f, 0.0f, 0.17303297f, 0.0f, 0.20217754f, 0.24605708f,
			0.21428572f, 1.0f, 0.0f, 14646.0f}},
	{16,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{17,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{22,
		{0.0f, 0.0f, 0.53955001f, 0.0045380797f, 1.0f, 0.0f, 0.0f, 0.32342967f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			2.0f, 5342.0f, 7.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.21428572f, 0.070466191f, 0.52848452f, 0.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.67289627f, 0.17303297f, 0.0012207031f, 0.98709506f, 0.81942749f,
			0.21428572f, 0.84423792f, 0.0f, 5342.0f}},
	{23,
		{0.078125f, 0.0f, 0.54881352f, 0.54455948f, 1.0f, 0.0f, 0.0f, 0.11036436f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			1.0f, 12196.0f, 24.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.37886596f, 0.6016044f, 0.76558667f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 0.0f, 0.091556162f, 0.21428572f, 0.078700349f, 0.17303297f, 0.0f, 0.20217754f,
			0.24605708f, 0.21428572f, 1.0f, 0.0f, 11361.0f}},
	{36,
		{0.0f, 0.0f, 0.5f, 0.12204888f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.059320398f, 0.0f, 1.0f, 2.0f,
			10760.0f, 27.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.460226f, 0.8997134f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.25019026f, 0.13522296f, 0.50166869f, 0.0f, 0.27280936f, 0.57607138f, 0.2540597f,
			0.99535716f, 0.0f, 0.0f}},
	{41,
		{0.0f, 0.0f, 0.93866611f, 0.38718197f, 1.0f, 0.0f, 0.0f, 0.19615684f, 0.0f, 0.0f, 1.0f, 0.25884521f, 1.0f, 0.0f,
			1.0f, 5095.0f, 19.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.75990444f, 0.28107145f, 1.0f, 1.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 0.0f, 0.23690481f, 0.025287444f, 0.17303297f, 0.0f, 0.48350975f, 0.24605708f, 0.21428572f,
			1.0f, 0.0f, 5095.0f}},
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

/* Factory slot 11 (obx11.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the OB-X has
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

/* The engine seam: every panel/keyboard/mod change in brightonOBX.c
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
	 * Forward as controller 0x1001: the OB-X panel dispatch also
	 * uses controller 1 (Osc2 group), so a distinct id avoids any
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
	{
		/* as brightonOBX.c obxLoadMemory (the Load button): load with
		 * MEM_LOADING (the PW knob routine stays quiet), then send the
		 * stored PW of both oscillators raw and reset Auto (device 42) */
		brightonEvent event;
		int r;
		bj_synth.flags |= MEM_LOADING;
		r = loadMemory(&bj_synth, bj_synth.name, 0, slot - bj_synth.mbi, bj_synth.mem.active, 0, 0);
		if (r == 0)
		{
			bristolMidiSendMsg(bj_synth.sid, bj_synth.midichannel, 0, 0, (int) bj_synth.mem.param[15]);
			bristolMidiSendMsg(bj_synth.sid, bj_synth.midichannel, 1, 0, (int) bj_synth.mem.param[42]);
			memset(&event, 0, sizeof(event));
			event.value = 0;
			brightonParamChange(bj_synth.win, 0, 42, &event);
		}
		bj_synth.flags &= ~MEM_LOADING;
		return r;
	}
}

/* Brisbane P4.7 presets (BjPresets.h): memory index -> panel device, Bristol's loadMemory walk
 * (bj_memory.c); 0 when the value sets no device. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	return bjMemoryTarget(&obxApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&obxApp, panel, device);
}
