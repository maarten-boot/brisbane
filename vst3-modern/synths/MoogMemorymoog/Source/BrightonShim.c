/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonMemoryMoog.c (compiled verbatim) talks to the Bristol engine through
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

extern brightonApp memMoogApp;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonMemoryMoog.c's memMoogInit() expects to find. */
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
	/* OPERATIONAL is set by brightonMemoryMoog.c memMoogConfigure() itself;
	 * pre-setting it would make memMoogConfigure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 48; /* memMoogConfigure sets 48 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "memoryMoog");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &memMoogApp;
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

/* brightonMemoryMoog.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonMemoryMoog.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memory, decoded verbatim from
 * memory/memoryMoog/memoryMoog*.mem in Bristol 0.60.11 (72-byte
 * header with algo "memoryMoog", then device floats in
 * locations-table order; ACTIVE_DEVS = 91).
 * brightonMemoryMoog.c loadMemory asks for algo "memoryMoog",
 * so all 9 files pass Bristol's algo check and are seeded at
 * their filename slots 0..8. Most files carry 93 floats (first
 * 91 read, as Bristol's loadMemory reads ACTIVE_DEVS floats);
 * memoryMoog4.mem carries exactly 91. memMoogConfigure loads
 * slot 0 at startup, then forces pedal amounts/master/autotune.
 * Seeded only when no slot is occupied, so user memories from a
 * DAW project are never overwritten. Empty slot = FRE (load
 * returns -1), as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.499694824f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.817485631f, 0.252027482f, 0.990285814f, 0.0f, 0.0f, 0.838727772f, 1.0f, 0.000610351562f,
			0.687416673f, 0.122048877f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.03017582f, 0.229408383f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.20032157f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.214285716f, 1.0f,
			0.0f, 1.0f, 0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			0.337015271f}}, /* memoryMoog0.mem algo "memoryMoog" 93 floats */
	{1,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.642857134f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.512970209f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.49431774f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.817485631f, 0.834143221f, 0.00820188597f, 0.0f, 0.112681322f, 0.701380789f, 1.0f, 0.0f,
			0.687416673f, 0.0625f, 0.321238309f, 0.0f, 1.0f, 0.0f, 0.173032969f, 0.555636704f, 0.229408383f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.0538808256f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.214285716f, 1.0f, 0.0f,
			1.0f, 0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.015625f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			1.0f}}, /* memoryMoog1.mem algo "memoryMoog" 93 floats */
	{2,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.765586674f, 0.0f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.476408243f, 0.844237924f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.817485631f,
			0.61704731f, 0.575013876f, 0.0f, 0.214285716f, 0.785714269f, 1.0f, 0.0f, 0.687416673f, 0.0625f,
			0.321238309f, 0.0f, 1.0f, 0.0f, 0.173032969f, 0.555636704f, 0.229408383f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.887318671f, 0.238395691f, 0.0763433576f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.25884521f, 0.196156844f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.214285716f, 1.0f, 0.0f, 0.0f,
			0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.015625f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			0.919007003f}}, /* memoryMoog2.mem algo "memoryMoog" 93 floats */
	{3,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.499694824f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.817485631f, 0.252027482f, 0.566785753f, 0.0f, 0.0f, 0.838727772f, 1.0f, 0.0f, 0.687416673f,
			0.122048877f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.03017582f, 0.229408383f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.5f, 0.20032157f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.214285716f, 1.0f, 0.0f, 1.0f,
			0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			0.278491616f}}, /* memoryMoog3.mem algo "memoryMoog" 93 floats */
	{4,
		{0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.341590196f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.426353693f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.499694824f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.817485631f, 0.252027482f, 0.0f, 0.0f, 0.0f, 0.96063f, 1.0f, 0.0f, 0.417322844f, 0.0549383201f,
			0.543307066f, 1.0f, 0.0f, 0.0f, 0.40610978f, 0.115988076f, 0.543307066f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.125984251f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0246236101f, 0.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0625038147f, 1.0f, 0.0f, 1.0f, 0.0f, 0.228249863f,
			0.0f}}, /* memoryMoog4.mem algo "memoryMoog" 91 floats */
	{5,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.499694824f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.817485631f, 0.252027482f, 0.990285814f, 0.0f, 0.0f, 0.908443809f, 1.0f, 0.000610351562f,
			0.687416673f, 0.0456187241f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.03017582f, 0.229408383f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.20032157f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.214285716f, 1.0f,
			0.0f, 1.0f, 0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			0.337015271f}}, /* memoryMoog5.mem algo "memoryMoog" 93 floats */
	{6,
		{0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.500305176f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.499694824f, 0.844237924f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.817485631f, 0.252027482f, 0.990285814f, 0.0f, 0.0f, 0.908443809f, 1.0f, 0.000610351562f,
			0.687416673f, 0.0456187241f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.03017582f, 0.229408383f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.20032157f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.214285716f, 1.0f,
			0.0f, 1.0f, 0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 1.0f, 0.0f, 0.0f, 0.228249863f,
			0.337015271f}}, /* memoryMoog6.mem algo "memoryMoog" 93 floats */
	{7,
		{0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.588122368f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.844237924f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f,
			0.817485631f, 0.252027482f, 0.0f, 0.0f, 0.0f, 0.908443809f, 1.0f, 0.000610351562f, 0.687416673f,
			0.0456187241f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.03017582f, 0.229408383f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.887318671f, 0.474897891f, 0.0574644282f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 0.254059702f, 0.20032157f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.214285716f, 1.0f, 0.0f,
			1.0f, 0.23336193f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 0.0f, 0.0f, 1.0f, 0.228249863f,
			0.337015271f}}, /* memoryMoog7.mem algo "memoryMoog" 93 floats */
	{8,
		{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.341590196f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.500305176f,
			0.426353693f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.987095058f, 0.844237924f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.0f, 0.817485631f, 0.252027482f, 0.0f, 0.0f, 0.598297656f, 0.912081182f, 0.0f, 0.310337901f, 0.486035854f,
			0.118233532f, 0.321238309f, 1.0f, 0.0f, 0.0f, 0.973130941f, 0.115988076f, 0.229408383f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.887318671f, 0.474897891f, 0.0787003487f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.155762061f, 0.857523382f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.00262451172f, 1.0f, 0.0f, 1.0f, 0.0f, 0.228249863f,
			0.987095058f}}, /* memoryMoog8.mem algo "memoryMoog" 93 floats */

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

/* Factory slot 0 (memoryMoog0.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the Memorymoog has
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

/* The engine seam: every panel/keyboard/mod change in
 * brightonMemoryMoog.c and brightonKeyboards.h arrives here as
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

/* Panel-memory diff forward: several brightonMemoryMoog.c
 * routines never send their own device value through the seam
 * above (memMoogTranspose sends nothing at all; memoryGlide and
 * jointRelease send only the resulting engine value;
 * memMoogOsc3LFO sends a DCO transpose; multiTune sends the
 * reset tune knobs). memMoogCallback updates synth->mem.param
 * before the routine runs, so diffing mem.param[0..94] after
 * every event pump and forwarding changes as controller
 * 0x1002 / operator = device index / value 0..16383 makes host
 * parameters track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses callbacks
 * during GUI sync, so host->panel sync never echoes back. */
static float bj_mem_snapshot[95];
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
	for (i = 0; i < 95; i++)
	{
		float v = bj_synth.mem.param[i];
		if (v != bj_mem_snapshot[i])
		{
			bj_mem_snapshot[i] = v;
			if (bj_midi_fn)
			{
				int iv = (int) (v * 16383.0f);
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
	/* Mods wheels: memMoogModCallback sends the mod wheel as
	 * bristolMidiControl (fd, chan, 0, 1, mod); the pitch wheel
	 * goes through bristolMidiSendMsg as BRISTOL_EVENT_PITCH
	 * (0xf00), already scaled by the Tuning knob. Forward as
	 * controller 0x1001 with the operator preserved: the panel
	 * dispatch also uses controller 0/1/2 (osc groups), so a
	 * distinct id avoids ambiguity. */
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
	return bjMemoryTarget(&memMoogApp, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&memMoogApp, panel, device);
}
