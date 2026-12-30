/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonArp2600.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and
 * bristolMidiSendMsg() forwarding to the JUCE processor instead of a
 * socket to the Bristol engine. The ARP 2600 panel has no keyboard;
 * its Manual Start button and patch jacks use the same seam. The
 * key tables come from the real brightonKeyboards.h, included below
 * exactly as brighton.c includes it (libbrighton references).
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

extern brightonApp arp2600App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonArp2600.c's arp2600Init() expects to find. */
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
	/* OPERATIONAL is set by brightonArp2600.c arp2600Configure() itself;
	 * pre-setting it would make arp2600Configure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36; /* arp2600Configure sets 36 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "arp2600");
	/* Brisbane P4.7: as brighton.c, for the loadMemory panel walk */
	bj_synth.resources = &arp2600App;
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

/* brightonArp2600.c calls configureGlobals() (defined in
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
 * (bjMemoryExport/Import). Empty slot returns -1 so brightonArp2600.c
 * shows "FRE", exactly as Bristol does. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memory, decoded verbatim from
 * memory/arp2600/arp2600*.mem in Bristol 0.60.11 (72-byte header
 * with algo "arp2600", then 122 device floats in locations-table
 * order; ACTIVE_DEVS = 122 = 82 controls + 40 patch outputs,
 * whose stored value is the connected input operator, 0 = none).
 * brightonArp2600.c loadMemory asks for algo "arp2600", so all
 * 17 files (slots 0..9 and 17..23) pass Bristol's algo check and
 * are seeded at their filename slots. arp2600Configure loads
 * slot 0 at startup. Seeded only when no slot is occupied, so
 * user memories from a DAW project are never overwritten. Empty
 * slot = FRE (load returns -1), as Bristol. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.0f, 1.0f, 0.3500000238418579f, 1.0f, 0.0f, 0.0f, 0.0023193359375f, 0.0f, 0.0f, 0.5f, 0.47681158781051636f,
			2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.7405796647071838f, 0.7681159377098083f, 3.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.5f, 0.7840579748153687f, 0.47826087474823f, 0.7833333015441895f, 0.4833333492279053f, 0.0f,
			0.0f, 0.25f, 0.3999999761581421f, 1.0f, 0.0f, 0.028985507786273956f, 0.8840579986572266f, 0.07818603515625f,
			0.9333333373069763f, 0.0f, 0.550000011920929f, 0.00030517578125f, 0.18333333730697632f, 1.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 0.8166666626930237f, 0.8666666746139526f, 0.25f, 0.18333333730697632f,
			0.3500000238418579f, 0.8166666626930237f, 0.23333334922790527f, 1.0f, 0.7166666984558105f,
			0.7666666507720947f, 0.0f, 0.8166666626930237f, 0.6333333253860474f, 0.625f, 0.0625f, 1.0f,
			0.4637681245803833f, 0.5f, 0.0f, 0.03125f, 0.15942029654979706f, 1.0f, 1.0f, 0.03125f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 18.0f, 0.0f, 0.0f, 0.0f,
			46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 47.0f, 3.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* arp26000.mem algo "arp2600" 122 floats */
	{1,
		{0.0f, 0.296875f, 0.484375f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.49275362491607666f, 0.49275362491607666f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.49275362491607666f, 0.36231884360313416f, 0.6086956262588501f, 2.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.5797101259231567f, 0.260869562625885f, 0.0f, 0.71875f,
			0.71875f, 0.0f, 0.0f, 0.0f, 0.234375f, 0.0f, 0.0f, 0.9855072498321533f, 0.015625f, 0.84375f, 0.515625f,
			0.15625f, 0.15625f, 0.171875f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.71875f, 0.03125f,
			0.078125f, 0.828125f, 0.109375f, 0.421875f, 0.265625f, 0.8125f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f,
			1.0f, 0.4202898442745209f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f}}, /* arp26001.mem algo "arp2600" 122 floats */
	{2,
		{0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.49275362491607666f, 0.49275362491607666f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.28985506296157837f, 0.10144927352666855f, 0.6086956262588501f, 2.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.5797101259231567f, 0.260869562625885f, 1.0f, 0.25f, 0.4375f, 0.0f,
			0.0f, 0.0f, 0.234375f, 0.0f, 0.0f, 0.9855072498321533f, 0.015625f, 0.84375f, 0.515625f, 0.15625f, 0.15625f,
			0.171875f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.71875f, 0.03125f, 0.078125f, 0.828125f,
			0.109375f, 0.421875f, 0.265625f, 0.8125f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f, 1.0f,
			0.4202898442745209f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp26002.mem algo "arp2600" 122 floats */
	{3,
		{0.0f, 1.0f, 0.84375f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 2.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 2.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.5797101259231567f, 0.260869562625885f, 0.875f, 0.328125f,
			0.71875f, 0.0f, 0.0f, 0.0f, 0.703125f, 0.0f, 0.0f, 0.7971014380455017f, 0.0f, 0.84375f, 0.140625f, 0.15625f,
			0.15625f, 0.171875f, 1.0f, 0.59375f, 0.3125f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.171875f, 0.015625f,
			0.1875f, 1.0f, 0.140625f, 0.046875f, 0.328125f, 0.65625f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f, 1.0f,
			0.4202898442745209f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp26003.mem algo "arp2600" 122 floats */
	{4,
		{0.0f, 1.0f, 0.84375f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.4637681245803833f, 0.4637681245803833f, 0.260869562625885f, 0.5f, 0.25f, 0.75f, 1.0f,
			0.0f, 0.0f, 0.703125f, 0.0f, 0.0f, 0.7971014380455017f, 0.0f, 0.84375f, 0.140625f, 0.15625f, 0.15625f,
			0.171875f, 1.0f, 0.96875f, 0.125f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.265625f, 0.1875f, 0.1875f, 1.0f,
			0.140625f, 0.046875f, 0.328125f, 0.65625f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f, 1.0f,
			0.4202898442745209f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp26004.mem algo "arp2600" 122 floats */
	{5,
		{0.0f, 1.0f, 0.84375f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 3.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 4.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.43478259444236755f, 0.5797101259231567f, 0.4637681245803833f, 1.0f, 0.234375f, 0.125f,
			0.203125f, 0.0f, 0.0f, 0.734375f, 0.390625f, 0.043478261679410934f, 0.9275362491607666f, 0.0f, 1.0f, 0.0f,
			0.0625f, 0.09375f, 0.171875f, 1.0f, 0.859375f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.0f, 0.125f,
			0.296875f, 0.046875f, 0.21875f, 0.328125f, 0.578125f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f,
			0.8840579986572266f, 0.4202898442745209f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 3.0f, 0.0f, 17.0f, 25.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* arp26005.mem algo "arp2600" 122 floats */
	{6,
		{0.0f, 1.0f, 0.78125f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.5666666626930237f, 0.0f, 0.5f, 0.5f, 4.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.28333336114883423f, 0.5f, 0.5f, 0.4637681245803833f, 3.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.5f, 0.2594203054904938f, 0.4057970941066742f, 0.0f, 1.0f, 0.4833333492279053f, 0.7833333015441895f, 0.0f,
			0.0f, 0.8999999761581421f, 0.0f, 0.043478261679410934f, 1.0f, 0.0f, 0.7333333492279053f,
			0.3500000238418579f, 0.13333332538604736f, 0.003173828125f, 0.00030517578125f, 0.0f, 0.5f, 0.0f,
			0.19999998807907104f, 0.36666667461395264f, 0.0f, 1.0f, 0.10000002384185791f, 0.08333331346511841f,
			0.18333333730697632f, 0.050000011920928955f, 0.25f, 0.3166666626930237f, 0.1666666865348816f, 0.25f,
			0.10000002384185791f, 0.1666666865348816f, 0.0f, 1.0f, 1.0f, 0.10000002384185791f, 0.05146080255508423f,
			1.0f, 0.3478260934352875f, 0.5f, 0.0f, 0.0f, 0.15942029654979706f, 0.17391304671764374f,
			0.18840579688549042f, 0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f, 21.0f, 0.0f, 0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 17.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp26006.mem algo "arp2600" 122 floats */
	{7,
		{0.0f, 1.0f, 0.78125f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.5666666626930237f, 0.0f, 0.5f, 0.5f, 2.0f, 0.0f,
			0.0010986328125f, 0.0f, 0.0f, 0.1666666865348816f, 0.5f, 0.5f, 1.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.5f, 0.2594203054904938f, 0.4057970941066742f, 0.0f, 1.0f, 0.699999988079071f, 0.3333333134651184f, 0.0f,
			0.0f, 0.8999999761581421f, 0.0f, 0.043478261679410934f, 1.0f, 0.0f, 0.7333333492279053f,
			0.3500000238418579f, 0.13333332538604736f, 0.0f, 0.0037841796875f, 0.0f, 0.5f, 0.0f, 0.19999998807907104f,
			0.36666667461395264f, 0.0f, 1.0f, 0.10000002384185791f, 0.08333331346511841f, 0.18333333730697632f,
			0.050000011920928955f, 0.25f, 0.3166666626930237f, 0.1666666865348816f, 0.25f, 0.10000002384185791f,
			0.1666666865348816f, 0.0f, 1.0f, 0.23333334922790527f, 0.10000002384185791f, 0.05146080255508423f, 0.0f,
			1.0f, 0.5f, 0.0f, 0.0f, 0.15942029654979706f, 0.17391304671764374f, 0.18840579688549042f, 0.03125f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f,
			21.0f, 0.0f, 0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 17.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp26007.mem algo "arp2600" 122 floats */
	{8,
		{0.0f, 1.0f, 0.78125f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.5666666626930237f, 0.0f, 0.5f, 0.5f, 2.0f, 0.0f,
			0.0010986328125f, 0.0f, 0.0f, 0.1666666865348816f, 0.5f, 0.5f, 1.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.5f, 0.2594203054904938f, 0.4057970941066742f, 0.0f, 1.0f, 0.699999988079071f, 0.3333333134651184f, 0.0f,
			0.0f, 0.8999999761581421f, 0.016666650772094727f, 0.043478261679410934f, 1.0f, 0.0f, 0.7333333492279053f,
			0.3500000238418579f, 0.13333332538604736f, 0.0f, 0.0037841796875f, 0.0f, 0.5f, 0.0f, 0.19999998807907104f,
			0.36666667461395264f, 0.0f, 1.0f, 0.10000002384185791f, 0.08333331346511841f, 0.18333333730697632f,
			0.050000011920928955f, 0.25f, 0.3166666626930237f, 0.1666666865348816f, 0.25f, 0.10000002384185791f,
			0.1666666865348816f, 0.0f, 1.0f, 0.23333334922790527f, 0.10000002384185791f, 0.05739337205886841f, 1.0f,
			0.47826087474823f, 0.5f, 0.0f, 0.0f, 0.15942029654979706f, 0.17391304671764374f, 0.18840579688549042f,
			0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 19.0f,
			0.0f, 0.0f, 21.0f, 0.0f, 0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 17.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp26008.mem algo "arp2600" 122 floats */
	{9,
		{0.0f, 1.0f, 0.78125f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.5666666626930237f, 0.0f, 0.5f, 0.5f, 2.0f, 0.0f,
			0.0010986328125f, 0.0f, 0.0f, 0.1666666865348816f, 0.5f, 0.5f, 1.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
			0.5f, 0.2594203054904938f, 0.4057970941066742f, 0.0f, 1.0f, 0.699999988079071f, 0.3333333134651184f, 0.0f,
			0.13333332538604736f, 1.0f, 0.016666650772094727f, 0.014492753893136978f, 0.95652174949646f, 0.0f,
			0.7333333492279053f, 0.3500000238418579f, 0.13333332538604736f, 0.050000011920928955f, 0.00018310546875f,
			0.0f, 0.5f, 0.0f, 0.19999998807907104f, 0.36666667461395264f, 0.0f, 1.0f, 0.21666663885116577f, 0.25f,
			0.016666650772094727f, 0.13333332538604736f, 0.10000002384185791f, 1.0f, 0.18333333730697632f,
			0.19999998807907104f, 0.2666666507720947f, 1.0f, 0.0f, 1.0f, 0.23333334922790527f, 0.10000002384185791f,
			0.016666650772094727f, 1.0f, 0.5507246255874634f, 0.5f, 0.0f, 0.0f, 0.15942029654979706f,
			0.17391304671764374f, 0.18840579688549042f, 0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f, 21.0f, 0.0f, 0.0f, 24.0f, 0.0f, 0.0f, 0.0f, 17.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp26009.mem algo "arp2600" 122 floats */
	{17,
		{0.390625f, 1.0f, 0.84375f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 3.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 4.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 1.0f, 0.43478259444236755f, 0.5797101259231567f, 0.4637681245803833f, 1.0f, 0.234375f,
			0.125f, 0.203125f, 0.0f, 0.0f, 0.734375f, 0.390625f, 0.043478261679410934f, 0.9275362491607666f, 0.0f, 1.0f,
			0.0f, 0.0625f, 0.09375f, 0.171875f, 1.0f, 0.859375f, 0.890625f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f,
			0.0f, 0.125f, 0.296875f, 0.046875f, 0.21875f, 0.328125f, 0.578125f, 0.0f, 1.0f, 1.0f, 0.015380859375f,
			0.0625f, 1.0f, 0.8840579986572266f, 0.4202898442745209f, 0.15049132704734802f, 0.0f, 0.6811594367027283f,
			0.6666666865348816f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 45.0f, 3.0f, 0.0f, 17.0f, 25.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 31.0f, 46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp260017.mem algo "arp2600" 122 floats */
	{18,
		{0.390625f, 1.0f, 0.84375f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 3.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 4.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.43478259444236755f, 0.5797101259231567f, 0.4637681245803833f, 1.0f, 0.234375f,
			0.125f, 0.203125f, 0.0f, 0.0f, 0.734375f, 0.390625f, 0.47826087474823f, 0.9275362491607666f, 0.0f, 1.0f,
			0.23333334922790527f, 0.0625f, 0.09375f, 0.171875f, 1.0f, 1.0f, 0.550000011920929f, 0.0f, 1.0f, 0.0f, 1.0f,
			1.0f, 1.0f, 0.5f, 0.25f, 0.8333333134651184f, 0.7333333492279053f, 0.46666663885116577f,
			0.36666667461395264f, 0.328125f, 0.6166666746139526f, 0.0f, 1.0f, 1.0f, 0.015380859375f, 0.0625f, 1.0f,
			0.8840579986572266f, 0.4202898442745209f, 0.15049132704734802f, 0.0f, 0.6811594367027283f,
			0.6666666865348816f, 1.0f, 0.8260869383811951f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 45.0f, 3.0f, 0.0f,
			17.0f, 25.0f, 0.0f, 0.0f, 0.0f, 0.0f, 48.0f, 31.0f, 46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			30.0f, 0.0f, 0.0f, 0.0f, 39.0f, 0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp260018.mem algo "arp2600" 122 floats */
	{19,
		{0.0f, 1.0f, 0.3500000238418579f, 1.0f, 0.0f, 0.0f, 0.0023193359375f, 0.0f, 0.0f, 0.5f, 0.47681158781051636f,
			2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.7405796647071838f, 0.7681159377098083f, 3.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.5f, 0.7840579748153687f, 0.47826087474823f, 0.7833333015441895f, 0.4833333492279053f, 0.0f,
			0.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8840579986572266f, 0.07818603515625f, 0.5166666507720947f,
			0.03333336114883423f, 0.550000011920929f, 0.00030517578125f, 0.3166666626930237f, 1.0f, 1.0f, 0.0f, 1.0f,
			0.0f, 0.0f, 1.0f, 0.8166666626930237f, 0.8666666746139526f, 0.25f, 0.18333333730697632f,
			0.3500000238418579f, 0.8166666626930237f, 0.23333334922790527f, 1.0f, 0.7166666984558105f,
			0.7666666507720947f, 0.0f, 0.8166666626930237f, 0.6333333253860474f, 0.625f, 0.0625f, 1.0f,
			0.4637681245803833f, 0.5f, 0.0f, 0.0f, 0.15942029654979706f, 1.0f, 1.0f, 0.03125f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 14.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 18.0f, 0.0f, 0.0f, 1.0f, 46.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 47.0f, 3.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, /* arp260019.mem algo "arp2600" 122 floats */
	{20,
		{0.390625f, 1.0f, 0.84375f, 4.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7246376872062683f, 0.4492753744125366f, 3.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.43478259444236755f, 0.43478259444236755f, 0.6086956262588501f, 4.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 1.0f, 0.43478259444236755f, 0.5797101259231567f, 0.4637681245803833f,
			0.21666663885116577f, 0.9666666388511658f, 0.125f, 0.203125f, 0.0f, 0.0f, 0.734375f, 0.390625f,
			0.7681159377098083f, 0.7712862491607666f, 0.0f, 1.0f, 0.23333334922790527f, 0.0625f, 0.09375f, 0.171875f,
			1.0f, 0.2666666507720947f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.25f, 0.8333333134651184f,
			0.7333333492279053f, 0.46666663885116577f, 0.36666667461395264f, 0.328125f, 0.6166666746139526f, 0.0f, 1.0f,
			1.0f, 0.10000002384185791f, 0.06666666269302368f, 1.0f, 0.8840579986572266f, 0.4202898442745209f,
			0.15049132704734802f, 0.0f, 0.6811594367027283f, 0.6666666865348816f, 0.8840579986572266f,
			0.8840579986572266f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 45.0f, 3.0f, 0.0f, 17.0f, 25.0f, 0.0f, 47.0f,
			0.0f, 0.0f, 48.0f, 18.0f, 46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 19.0f, 0.0f, 0.0f, 0.0f,
			39.0f, 0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp260020.mem algo "arp2600" 122 floats */
	{21,
		{0.0f, 1.0f, 0.3500000238418579f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.0f, 0.0f, 1.0f, 0.47681158781051636f,
			2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.9579709768295288f, 0.7681159377098083f, 3.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.04202898591756821f, 0.23043477535247803f, 0.47826087474823f, 0.7833333015441895f, 1.0f, 0.0f,
			0.0f, 0.0009765625f, 0.0f, 1.0f, 0.0f, 0.1304347813129425f, 0.7246376872062683f, 0.07818603515625f,
			0.5166666507720947f, 0.03333336114883423f, 0.550000011920929f, 0.00030517578125f, 0.3166666626930237f, 1.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.8166666626930237f, 0.8666666746139526f, 0.25f, 0.18333333730697632f,
			0.3500000238418579f, 0.8166666626930237f, 0.23333334922790527f, 1.0f, 0.7166666984558105f,
			0.7666666507720947f, 0.0f, 1.0f, 1.0f, 0.625f, 0.0625f, 1.0f, 0.4637681245803833f, 0.5f, 0.0f, 0.0f,
			0.15942029654979706f, 1.0f, 1.0f, 0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 0.0f, 0.0f,
			19.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 18.0f, 0.0f, 0.0f, 1.0f, 46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 47.0f, 3.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* arp260021.mem algo "arp2600" 122 floats */
	{22,
		{0.0f, 1.0f, 0.5333333015441895f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.0f, 0.0f, 0.5f, 0.47681158781051636f,
			3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.7405796647071838f, 0.7681159377098083f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 0.5f, 0.7840579748153687f, 0.0f, 0.7833333015441895f, 0.5166666507720947f, 0.7166666984558105f,
			0.0f, 0.0f, 0.3999999761581421f, 1.0f, 0.0f, 0.0f, 0.8840579986572266f, 0.03125f, 0.5166666507720947f,
			0.03333336114883423f, 0.550000011920929f, 0.00030517578125f, 0.3166666626930237f, 1.0f, 1.0f, 0.0f, 1.0f,
			0.0f, 0.0f, 1.0f, 0.8166666626930237f, 0.8666666746139526f, 0.25f, 0.18333333730697632f,
			0.3500000238418579f, 0.8166666626930237f, 0.23333334922790527f, 1.0f, 0.7166666984558105f,
			0.7666666507720947f, 0.0f, 0.8166666626930237f, 0.6333333253860474f, 0.7166666984558105f,
			0.08333331346511841f, 1.0f, 0.4637681245803833f, 0.5f, 0.0f, 0.03125f, 0.15942029654979706f, 1.0f, 1.0f,
			0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 20.0f,
			18.0f, 0.0f, 19.0f, 0.0f, 46.0f, 0.0f, 0.0f, 0.0f, 0.0f, 17.0f, 0.0f, 0.0f, 0.0f, 0.0f, 47.0f, 3.0f, 24.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp260022.mem algo "arp2600" 122 floats */
	{23,
		{0.0f, 1.0f, 0.5333333015441895f, 0.0f, 0.0f, 0.0f, 0.0023193359375f, 0.0f, 0.0f, 0.5f, 0.47681158781051636f,
			1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.7405796647071838f, 0.7681159377098083f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 0.5f, 0.7840579748153687f, 0.0f, 0.7833333015441895f, 0.5166666507720947f, 0.7166666984558105f,
			0.0f, 0.0f, 0.3999999761581421f, 1.0f, 0.0f, 0.0f, 0.8840579986572266f, 0.03125f, 0.5166666507720947f,
			0.03333336114883423f, 0.550000011920929f, 0.00030517578125f, 0.3166666626930237f, 1.0f, 1.0f,
			0.06666666269302368f, 1.0f, 0.0f, 0.0f, 1.0f, 0.8166666626930237f, 0.8666666746139526f, 0.25f,
			0.18333333730697632f, 0.6833333373069763f, 0.8166666626930237f, 0.23333334922790527f, 1.0f,
			0.7166666984558105f, 0.7666666507720947f, 0.0f, 0.3333333134651184f, 0.75f, 0.7166666984558105f,
			0.08333331346511841f, 1.0f, 0.4637681245803833f, 0.5f, 0.0f, 0.03125f, 0.15942029654979706f, 1.0f, 1.0f,
			0.03125f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 20.0f,
			18.0f, 0.0f, 19.0f, 0.0f, 46.0f, 0.0f, 0.0f, 0.0f, 31.0f, 17.0f, 0.0f, 0.0f, 0.0f, 0.0f, 47.0f, 3.0f, 24.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* arp260023.mem algo "arp2600" 122 floats */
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

/* Factory slot 0 (arp26000.mem) is the default panel; the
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

/* Sequencer seam: libbrighton references these; the ARP 2600 has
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
 * brightonArp2600.c arrives here as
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

/* Panel-memory diff forward: mem.param is the authoritative
 * raw device value (stepped transposes 0..4, three-way tracking
 * 0..2, gains, switches), easier to take raw than to invert the
 * dispatch scaling of every routine. arp2600Callback updates
 * synth->mem.param before the routine runs, so diffing devices
 * 0..81 and 198 (global volume) after every event pump and
 * forwarding changes as controller 0x1002 / operator = device
 * index / value = raw*16383/4 (raw range 0..4) makes host
 * parameters track the panel exactly, including memory loads.
 * Patch outputs 82..121 are excluded: mem.param holds 1.0
 * transiently while an output jack is selected; patch state
 * arrives through the 100/101/102 seam messages instead.
 * Platform-layer seam only; panel code is verbatim. The
 * snapshot updates even when the processor suppresses callbacks
 * during GUI sync, so host->panel sync never echoes back. */
static float bj_mem_snapshot[201];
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
	for (i = 0; i < 201; i++)
	{
		float v;
		if (i >= 82 && i != 198)
		{
			continue;
		}
		v = bj_synth.mem.param[i];
		if (v != bj_mem_snapshot[i])
		{
			bj_mem_snapshot[i] = v;
			if (bj_midi_fn)
			{
				int iv = (int) (v * 16383.0f / 4.0f);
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
	/* No panel device uses bristolMidiControl on the 2600;
	 * forward as controller 0x1001 with the operator preserved
	 * for completeness (distinct id: panel dispatch uses
	 * controller 0/1/2 for the osc groups and patch IO). */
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
	return bjMemoryTarget(&arp2600App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&arp2600App, panel, device);
}
