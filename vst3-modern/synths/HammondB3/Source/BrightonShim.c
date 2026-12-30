/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonHammondB3.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and bristolMidiSendMsg() forwarding to the JUCE processor
 * instead of a socket to the Bristol engine. The panel has upper
 * and lower keyboards (first 12 keys each are preset keys) and a
 * pedalboard; key events forward with operator = manual
 * (0 upper, 1 lower/pedal). The key tables come from the real
 * brightonKeyboards.h, included below exactly as brighton.c
 * includes it (libbrighton references).
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "brighton.h"
#include "brightoninternals.h"
#include "brightonMini.h"
#include "brightonKeys.h"
#include "BrightonBridge.h"
#include "bj_memory.h"

guimain global;
extern brightonApp hammondB3App;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonHammondB3.c's hammondB3Init() expects to find. */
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
	/* OPERATIONAL is set by brightonHammondB3.c hammondB3Configure()
	 * itself; pre-setting it would make it return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 0;
	bj_synth.velocity = 100;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.location = 0; /* startup slot 0: hammondB30.mem,
	 * loaded by hammondB3Configure() itself, sounds at once */
	bj_synth.synthtype = 0x0006; /* BRISTOL_HAMMONDB3: dual-manual
	 * init path in brightonHammondB3.c (two engine connections) */
	bj_synth.resources = &hammondB3App;
	strcpy(bj_synth.name, "hammondB3");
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

/* brightonHammondB3.c calls configureGlobals() (defined in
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
 * memory/hammondB3/hammondB30.mem .. hammondB322.mem in
 * Bristol 0.60.11: 72-byte header (algo "hammondB3", name
 * "no name", count 71, active 77) then 77 device floats in
 * memory order. Algo check: every file's algo string is
 * "hammondB3", matching the loadMemory() name in
 * brightonHammondB3.c, so Bristol accepts all of them.
 * Damaged/quirky files seeded as-is, documented: devices
 * 67..74 (withdrawn Opts dummies) are NaN in every factory
 * file; they are seeded as 0.0 here because a NaN host
 * parameter is not representable, and the devices are
 * withdrawn/passthrough so the value is inaudible.
 * hammondB312.mem is short (70 floats, header active 70):
 * Bristol's loadMemory reads 77 floats and leaves the rest
 * at their previous values; here the missing tail
 * (devices 70..76, incl. volume) is seeded 0.0.
 * Seeded only when no slot is occupied, so user memories
 * from a DAW project are never overwritten. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 4.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 5.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.3262616693973541f, 6.103515625e-05f, 0.977854311466217f, 0.41566649079322815f,
			0.30785995721817017f, 0.014446339569985867f, 0.3678300380706787f, 0.3479020893573761f, 0.6428571343421936f,
			0.37469059228897095f, 0.9425355792045593f, 0.38490843772888184f, 0.0625f, 0.6841098666191101f, 0.015625f,
			0.015625f, 1.0f, 0.0f, 1.0f, 0.0f, 0.8131826519966125f, 0.6629847288131714f, 0.20359854400157928f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.48864656686782837f, 0.0f}},
	{1,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 4.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{2,
		{8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{3,
		{8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{4,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 5.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 8.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{5,
		{8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 8.0f, 8.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{6,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 5.0f, 8.0f, 8.0f, 8.0f, 0.0f, 0.0f, 0.0f, 8.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{7,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 5.0f, 7.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 8.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{8,
		{8.0f, 8.0f, 5.0f, 3.0f, 2.0f, 4.0f, 5.0f, 8.0f, 8.0f, 7.0f, 5.0f, 7.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 7.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{9,
		{8.0f, 4.0f, 8.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 8.0f, 8.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{10,
		{7.0f, 4.0f, 7.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 7.0f, 5.0f, 7.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 7.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{11,
		{7.0f, 4.0f, 7.0f, 0.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 7.0f, 5.0f, 7.0f, 7.0f, 7.0f, 0.0f, 0.0f, 0.0f, 7.0f,
			1.0f, 1.0f, 6.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.11182335019111633f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{12,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.2233727127313614f, 0.0f,
			0.9708251953125f, 0.3605743646621704f, 0.791224479675293f, 0.12399069964885712f, 0.562393069267273f,
			0.311362624168396f, 0.6428571343421936f, 0.05746442824602127f, 0.10274859517812729f, 0.01210364606231451f,
			0.020979702472686768f, 0.31736886501312256f, 0.00244140625f, 0.0f, 1.0f, 0.0f, 7.0f, 0.20602361857891083f,
			0.0f, 0.460509330034256f, 0.6150915622711182f, 0.22824986279010773f, 0.9059523344039917f, 1.0f,
			0.7473182082176208f, 0.49465179443359375f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{13,
		{0.0f, 0.0f, 8.0f, 4.0f, 0.0f, 8.0f, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, 4.0f, 4.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{14,
		{0.0f, 0.0f, 7.0f, 3.0f, 7.0f, 3.0f, 4.0f, 3.0f, 0.0f, 0.0f, 0.0f, 8.0f, 7.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{15,
		{0.0f, 0.0f, 4.0f, 5.0f, 4.0f, 5.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 4.0f, 5.0f, 4.0f, 4.0f, 2.0f, 2.0f, 2.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{16,
		{0.0f, 0.0f, 6.0f, 6.0f, 4.0f, 4.0f, 3.0f, 2.0f, 2.0f, 0.0f, 0.0f, 5.0f, 4.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{17,
		{0.0f, 0.0f, 5.0f, 6.0f, 4.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 6.0f, 7.0f, 5.0f, 3.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{18,
		{0.0f, 0.0f, 6.0f, 7.0f, 4.0f, 5.0f, 4.0f, 3.0f, 3.0f, 0.0f, 0.0f, 5.0f, 6.0f, 4.0f, 4.0f, 3.0f, 2.0f, 0.0f,
			0.0f, 1.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{19,
		{0.0f, 0.0f, 8.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 6.0f, 8.0f, 7.0f, 6.0f, 5.0f, 4.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{20,
		{4.0f, 2.0f, 7.0f, 8.0f, 6.0f, 6.0f, 2.0f, 4.0f, 4.0f, 3.0f, 2.0f, 7.0f, 6.0f, 4.0f, 5.0f, 2.0f, 2.0f, 2.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{21,
		{0.0f, 0.0f, 4.0f, 5.0f, 4.0f, 5.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 5.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
	{22,
		{0.0f, 0.0f, 4.0f, 5.0f, 4.0f, 5.0f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 5.0f, 3.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 0.7919839024543762f, 6.103515625e-05f, 0.9811335802078247f, 0.8657178282737732f,
			0.2588452100753784f, 0.2098502218723297f, 0.2263938933610916f, 0.9425355792045593f, 0.1533999741077423f,
			0.3975376486778259f, 0.20602361857891083f, 0.1875f, 0.0625f, 0.6841098666191101f, 0.015625f, 0.0f, 1.0f,
			0.0f, 1.0f, 0.13428214192390442f, 0.7986844778060913f, 0.6629847288131714f, 0.8122726678848267f,
			0.598297655582428f, 0.8241103291511536f, 0.8491527438163757f, 0.11182335019111633f, 0.8481073975563049f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}},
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

/* Factory slot 0 (hammondB30.mem) is the default panel; the
 * editor's post-sync call must not overwrite it with host state.
 * Kept as a no-op for API compatibility. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

/* Seed factory slots 0..22 if no slot is occupied yet, so host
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

/* Sequencer seam: libbrighton references these; the Hammond has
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
	/* Panel mapping as brightonRoutines.c (bj_memory.c)
	 * loadMemory: find which panel hosts each memory index
	 * (Hammond B3: HammondB3 0..34, Opts 35..74, volume 75,
	 * leslie 76), skip display devices and
	 * out-of-range values. */
	for (i = 0; i < count; i++)
	{
		event.type = BRIGHTON_FLOAT;
		event.value = synth->mem.param[i];
		/* Withdrawn dummy devices are NaN in Bristol factory
		 * files; Bristol passes NaN to brightonParamChange
		 * (range checks are false for NaN). Skip non-finite
		 * values in the plugin so no NaN reaches a device
		 * or host parameter (platform guard only). */
		if (!isfinite(event.value))
		{
			continue;
		}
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

/* The engine seam: every panel/keyboard change in
 * brightonHammondB3.c arrives here as
 * (operator, controller, value), the same triple Bristol sends
 * to its engine. Forward to JUCE. */
int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	/* Panel keyboards: brightonHammondB3.c sends upper-manual
	 * notes on midichannel (0) and lower/pedal notes on
	 * midichannel + 1. Forward that manual as the operator so
	 * the processor routes the note to the right manual.
	 * Other messages keep their dispatch operator. */
	if (controller == 0xd00 || controller == 0xe00)
	{
		oper = chan ? 1 : 0;
	}
	if (bj_midi_fn)
	{
		bj_midi_fn(controller, oper, value);
	}
	return 0;
}

/* Modwheel seam: libbrighton mod-wheel devices send CCs via
 * bristolMidiSendControlMsg. Forward as controller 0x1003,
 * operator = CC number. (Hammond B3 panel has no mod wheel.) */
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
 * raw device value (drawbar levels 0..7, rockers, rotaries),
 * easier to take raw than to invert the dispatch scaling of
 * every routine (doDrawbar sends cont*9+value).
 * hammondB3Callback updates synth->mem.param before the routine
 * runs, so diffing devices 0..76 after every event pump and
 * forwarding changes as controller 0x1002 / operator =
 * device index / value = raw*1000000 makes host parameters
 * track the panel exactly, including memory loads.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses
 * callbacks during GUI sync, so host->panel sync never
 * echoes back. */
static float bj_mem_snapshot[BJ_MEMORY_ACTIVE];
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
	for (i = 0; i < BJ_MEMORY_ACTIVE; i++)
	{
		float v = bj_synth.mem.param[i];
		if (!isfinite(v))
		{
			continue; /* withdrawn dummies: NaN in factory files */
		}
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
 * controller 0x1001 for completeness. */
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


/* Host MIDI program change sets the location the panel
 * memory buttons load/save (factory slots 0..22). */
void
bjSetMemoryLocation(int location)
{
	if (location >= 0 && location < BJ_MEMORY_SLOTS)
	{
		bj_synth.bank = 0;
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
	return bjMemoryTarget(&hammondB3App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&hammondB3App, panel, device);
}
