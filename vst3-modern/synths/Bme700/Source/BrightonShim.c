/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c - Bristol GUI application layer shim.
 *
 * brightonBME700.c (compiled verbatim) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c + brightonRoutines.c
 * provide in the standalone GUI. This file provides that same layer for
 * the plugin: one guiSynth, findSynth/displayText with the same
 * semantics as brightonRoutines.c, memory load/save backed by
 * in-process slots persisted through host state (no Bristol memory
 * files), and bristolMidiSendMsg() forwarding to the JUCE processor
 * instead of a socket to the Bristol engine. The BME-700 panel
 * keyboard uses the same seam. The key tables come from the real
 * brightonKeyboards.h, included below exactly as brighton.c
 * includes it (libbrighton references).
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

extern brightonApp bme700App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Called by the editor before bjCreate(): set up the single guiSynth
 * brightonBME700.c's BME700Init() expects to find. */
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
	/* OPERATIONAL is set by brightonBME700.c BME700Configure() itself;
	 * pre-setting it would make BME700Configure return early. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 36; /* BME700Configure sets 36 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "BME700");
	/* brighton.c: global.synths->resources =
	 * synthesisers[synthtype]; BME700Configure derefs
	 * synth->resources->name (SYNTH_NAME) for loadMemory. */
	bj_synth.resources = &bme700App;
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

/* brightonBME700.c calls configureGlobals() (defined in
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
 * memory/BME700/BME7001..8.mem in Bristol 0.60.11:
 * 72-byte header (algo "BME700", count 76, active 75)
 * then 75 device floats in memory order (main 0..42,
 * opts 43..74; Tuning/Volume outside memory). The algo
 * name matches the synth name, so Bristol's loadMemory
 * algo check accepts all eight. Seeded into slots 1..8
 * (the mods panel memory locations) only when no slot
 * is occupied, so user memories from a DAW project are
 * never overwritten. Empty slot = FRE (load returns
 * -1), as Bristol. loadMemory(active=43) recalls only
 * the main devices, exactly as brightonBME700.c calls
 * it on a single Load click; double-click loads 75. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{1,
		{1.0099999904632568f, 0.8575233817100525f, 0.7655866742134094f, 1.0099999904632568f, 1.0099999904632568f, 0.0f,
			0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.5718091130256653f, 0.0526789166033268f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0099999904632568f, 1.0f, 0.0f, 1.0099999904632568f, 1.0099999904632568f, 1.0099999904632568f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.4017023742198944f, 1.0099999904632568f, 0.11598807573318481f,
			0.20032157003879547f, 0.2142857164144516f, 0.10982462763786316f, 0.23077596724033356f, 0.12995222210884094f,
			0.5445594787597656f, 0.4281909167766571f, 1.0099999904632568f, 1.0099999904632568f, 0.0f,
			0.27280935645103455f, 0.956337034702301f, 1.0099999904632568f, 1.0099999904632568f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.0f, 0.10414236783981323f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.924859881401062f, 0.8413510322570801f, 1.0f,
			0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.4798724055290222f, 0.6965952515602112f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{2,
		{1.0099999904632568f, 0.8575233817100525f, 0.6971515417098999f, 1.0099999904632568f, 1.0099999904632568f,
			0.5397740006446838f, 0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.3650462031364441f,
			0.08099297434091568f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0099999904632568f, 1.0f, 1.0099999904632568f,
			1.0099999904632568f, 0.0f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f, 0.0f, 0.03871477395296097f,
			1.0099999904632568f, 0.14068603515625f, 0.11036436259746552f, 0.0714285746216774f, 0.23441331088542938f,
			0.8765411376953125f, 0.33249154686927795f, 0.7539429068565369f, 0.3441726565361023f, 1.0099999904632568f,
			0.0f, 0.0f, 0.2218601405620575f, 1.0f, 0.0f, 1.0099999904632568f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f, 0.984375f, 0.0f, 1.0f, 1.0f,
			1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f, 0.17225231230258942f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{3,
		{1.0099999904632568f, 0.8575233817100525f, 0.6912860870361328f, 1.0099999904632568f, 1.0099999904632568f,
			0.5397740006446838f, 0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.3650462031364441f,
			0.08099297434091568f, 0.908443808555603f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0099999904632568f, 1.0f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.03871477395296097f, 1.0099999904632568f, 0.14068603515625f, 0.11036436259746552f, 0.0714285746216774f,
			0.11036436259746552f, 0.9000868797302246f, 0.5201275944709778f, 0.7539429068565369f, 0.10414236783981323f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.2218601405620575f, 1.0f, 0.0f, 1.0099999904632568f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f, 0.984375f,
			0.0f, 0.953125f, 1.0f, 1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f,
			0.17225231230258942f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{4,
		{1.0099999904632568f, 0.8575233817100525f, 0.6912860870361328f, 1.0099999904632568f, 1.0099999904632568f,
			0.5397740006446838f, 0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.05493832007050514f,
			0.15576206147670746f, 0.908443808555603f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0099999904632568f, 0.6826311349868774f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f, 0.03125f,
			0.03871477395296097f, 1.0099999904632568f, 0.14068603515625f, 0.11036436259746552f, 0.0714285746216774f,
			0.11036436259746552f, 0.9000868797302246f, 0.5692108273506165f, 1.0f, 0.0f, 1.0099999904632568f,
			1.0099999904632568f, 0.0f, 0.6227295398712158f, 1.0f, 0.0f, 1.0099999904632568f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f, 0.984375f, 0.0f, 1.0f, 1.0f,
			1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f, 0.17225231230258942f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{5,
		{1.0099999904632568f, 0.5944281816482544f, 0.7655866742134094f, 1.0099999904632568f, 1.0099999904632568f, 0.0f,
			0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.0714285746216774f, 0.0526789166033268f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0099999904632568f, 1.0f, 0.0f, 1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.3125833570957184f, 0.4017023742198944f, 1.0099999904632568f, 0.11598807573318481f,
			0.20032157003879547f, 0.2142857164144516f, 0.10982462763786316f, 0.6739124059677124f, 0.07969067245721817f,
			0.8582020998001099f, 0.2294083833694458f, 1.0099999904632568f, 1.0099999904632568f, 0.0f,
			0.2324145883321762f, 0.956337034702301f, 1.0099999904632568f, 1.0099999904632568f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f, 0.984375f, 0.0f, 0.953125f,
			1.0f, 1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f, 0.17225231230258942f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{6,
		{1.0099999904632568f, 0.8575233817100525f, 0.6912860870361328f, 1.0099999904632568f, 1.0099999904632568f,
			0.5397740006446838f, 0.0f, 1.0099999904632568f, 0.1026785746216774f, 0.7705916166305542f,
			0.0714285746216774f, 0.05329970270395279f, 0.0f, 0.0f, 1.0099999904632568f, 0.0f, 1.0099999904632568f, 1.0f,
			0.0f, 1.0099999904632568f, 1.0099999904632568f, 1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.0f,
			0.24009555578231812f, 0.1026785746216774f, 1.0099999904632568f, 0.14068603515625f, 0.11036436259746552f,
			0.1234588548541069f, 0.11036436259746552f, 1.0f, 0.0f, 0.7857142686843872f, 0.6826311349868774f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.2142857164144516f, 1.0f, 0.0f, 1.0099999904632568f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f, 0.984375f,
			0.0f, 0.953125f, 1.0f, 1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f,
			0.17225231230258942f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{7,
		{1.0099999904632568f, 0.8575233817100525f, 0.0f, 1.0099999904632568f, 1.0099999904632568f, 1.0f,
			1.0099999904632568f, 1.0099999904632568f, 0.0947117954492569f, 0.5718091130256653f, 0.09315165877342224f,
			0.737285315990448f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0099999904632568f, 1.0f, 0.0f, 1.0099999904632568f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f, 0.0f, 0.4017023742198944f, 1.0099999904632568f,
			0.11598807573318481f, 0.20032157003879547f, 0.2142857164144516f, 0.10982462763786316f, 0.23077596724033356f,
			0.12995222210884094f, 0.5445594787597656f, 0.4281909167766571f, 1.0099999904632568f, 1.0099999904632568f,
			0.0f, 0.27280935645103455f, 0.956337034702301f, 1.0099999904632568f, 1.0099999904632568f, 0.0f, 1.0f, 0.0f,
			1.0f, 0.0f, 0.10414236783981323f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.924859881401062f, 0.8413510322570801f,
			1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.4798724055290222f, 0.6965952515602112f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{8,
		{1.0099999904632568f, 0.8575233817100525f, 0.7655866742134094f, 1.0099999904632568f, 1.0099999904632568f, 0.0f,
			0.0f, 1.0099999904632568f, 0.0947117954492569f, 0.0714285746216774f, 0.0526789166033268f,
			0.9914249777793884f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0099999904632568f, 1.0f, 0.0f, 1.0099999904632568f,
			1.0099999904632568f, 1.0099999904632568f, 0.0f, 0.0f, 0.0f, 0.0f, 0.4017023742198944f, 1.0099999904632568f,
			0.11598807573318481f, 0.20032157003879547f, 0.2142857164144516f, 0.10982462763786316f, 0.6739124059677124f,
			0.07969067245721817f, 0.5445594787597656f, 0.4281909167766571f, 1.0099999904632568f, 1.0099999904632568f,
			1.0099999904632568f, 0.5794187188148499f, 0.956337034702301f, 1.0099999904632568f, 1.0099999904632568f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.17451171576976776f, 0.32442906498908997f, 1.0f, 0.0f, 0.8005901575088501f,
			0.984375f, 0.0f, 0.953125f, 1.0f, 1.0f, 0.0f, 0.9927773475646973f, 1.0f, 0.0f, 1.0f, 0.5038694739341736f,
			0.17225231230258942f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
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

/* Factory slot 1 (BME7001.mem) is the default panel; the
 * editor's post-sync call must not overwrite it with host state.
 * Kept as a no-op for API compatibility. */
void
bjMemorySeedFromCurrent(void)
{
	bj_mem_autoseeded = 0;
}

/* Seed factory slots 1..8 if no slot is occupied yet, so host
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

/* Sequencer seam: libbrighton references these; the BME-700 has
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
 * brightonBME700.c arrives here as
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
 * raw device value (switches, sliders), easier to take raw
 * than to invert the dispatch scaling of every routine
 * (BME700MidiDetune/PW/WF send derived values).
 * BME700Callback updates synth->mem.param before the routine
 * runs, so diffing devices 0..74 after every event pump and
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
 * the BME-700 dispatch table). */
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
 * mods panel double-click save (BME700ModCallback index 9)
 * writes to. */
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
	return bjMemoryTarget(&bme700App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&bme700App, panel, device);
}
