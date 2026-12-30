/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonBassMaker.c (verbatim except one documented OOB
 * fix in bmCallback) talks to the Bristol engine through
 * the guiSynth/guimain app layer that brighton.c +
 * brightonRoutines.c provide in the standalone GUI. This
 * file provides that same layer for the plugin: one
 * guiSynth, findSynth/displayPanel/displayPanelText with
 * brightonRoutines.c semantics, memory load/save backed by
 * in-process slots persisted through host state (factory
 * slots 0/1 seeded from the real bassmaker{0,1}.mem), and
 * bristolMidiSendMsg/bristolMidiSendKeyMsg forwarding to
 * the JUCE processor instead of a socket. The key tables
 * come from the real brightonKeyboards.h, included below
 * exactly as brighton.c includes it (libbrighton refs).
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
#include "BassMakerFactory.h"

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;
/* Set by loadMemory, cleared by bjPollMemParams after the
 * pump: bmMemShim() replays every step LED after a load,
 * which would fire 64 preview notes. Suppress key sends
 * for that one dispatch round only. */
static int bj_suppress_keys = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}
int
bjGetMidiChannel(void)
{
	return bj_synth.midichannel & 15;
}

/* Called by the editor before bjCreate(): set up the single
 * guiSynth brightonBassMaker.c's bmInit() expects. */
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
	/* OPERATIONAL is set by bmConfigure() itself. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 24; /* BM_TRANSPOSE, bmConfigure */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "bassmaker");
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
	return 0; /* sid 0: in-process seam */
}

/* brightonBassMaker.c does not call configureGlobals();
 * libbrighton/keyboard code may reference it. No-op. */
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

/* Memory slots: brightonRoutines.c loadMemory/saveMemory
 * semantics, in-process slots persisted through host state
 * (bjMemoryExport/Import). Empty slot returns -1 so the
 * panel shows "FREE", exactly as Bristol. Factory slots
 * 0/1 = bassmaker{0,1}.mem verbatim (slot 1 damaged in
 * Bristol, seeded as-is), only when no slot is occupied. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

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
	for (i = 0; i < 2; i++)
	{
		memcpy(bj_mem_slots[i], kBassMakerFactory[i], BJ_MEMORY_ACTIVE * sizeof(float));
		bj_mem_occupied[i] = 1;
	}
	bj_mem_autoseeded = 1;
}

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

/* Same implementation as brightonRoutines.c
 * displayPanelText(): "LOAD: 12" / "FREE: 12" etc. */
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

/* Sequencer seam stubs libbrighton references (the
 * BassMaker panel does its own sequencing, no arpeggiator
 * memory files). */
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
	int i, count, savedFlags;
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
	/* bmCallback does not check MEM_LOADING: dispatching
	 * stored LED/button devices would fire preview notes
	 * and cycle trigger modes (unfinished Bristol).
	 * Finished in the platform layer: clear OPERATIONAL
	 * during the value dispatch (bmCallback returns early,
	 * device graphics still update), then re-dispatch
	 * direction/page-active so their LEDs and the verbatim
	 * bmStuffCallbacks list match the loaded memory.
	 * Step LED colours are set by the panel's own
	 * bmMemShim() after load; key sends from that replay
	 * are suppressed until the next poll. */
	bj_suppress_keys = 1;
	synth->flags |= MEM_LOADING;
	savedFlags = synth->flags;
	synth->flags &= ~OPERATIONAL;
	memset(&event, 0, sizeof(event));
	event.type = BRIGHTON_FLOAT;
	for (i = 0; i < count; i++)
	{
		int panel = i < 512 ? i / 128 : 4;
		int dev = i < 512 ? i % 128 : i - 512;
		event.value = bj_mem_slots[location][i];
		brightonParamChange(synth->win, panel, dev, &event);
	}
	synth->flags = savedFlags;
	/* Restore exact stored values (dispatch side effects
	 * such as bmDirection zeroing siblings must not
	 * rewrite the loaded memory). */
	memcpy(synth->mem.param, bj_mem_slots[location], count * sizeof(float));
	for (i = 0; i < 4; i++)
	{
		if (synth->mem.param[512 + 2 + i] != 0)
		{
			event.value = 1.0f;
			brightonParamChange(synth->win, 4, 2 + i, &event);
		}
		if (synth->mem.param[512 + 6 + i] != 0)
		{
			event.value = 1.0f;
			brightonParamChange(synth->win, 4, 6 + i, &event);
		}
	}
	memcpy(synth->mem.param, bj_mem_slots[location], count * sizeof(float));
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

/* Engine seam: panel control sends arrive as
 * (controller, operator, value), the triple Bristol sends
 * its engine. Forward to JUCE: 126/0 glide, 126/1 tune,
 * 127/0 all-notes-off, 0 = CC (operator = CC number),
 * 1 = mod wheel. */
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

/* Panel note sends (preview while stopped, bmCallLed,
 * second-note CONT): controller = BRISTOL_EVENT_KEYON/
 * KEYOFF (0xd00/0xe00), operator = channel, value packs
 * note + velocity*128 for the processor. */
int
bristolMidiSendKeyMsg(int fd, int chan, int event, int note, int velocity)
{
	(void) fd;
	if (bj_suppress_keys)
	{
		return 0;
	}
	if (bj_midi_fn)
	{
		bj_midi_fn(event, chan & 15, (note & 127) + ((velocity & 127) << 7));
	}
	return 0;
}

/* Panel-memory diff forward: every device 0..571 (512 step
 * + 60 controls incl. memory/menu/start-stop buttons
 * beyond ACTIVE_DEVS) diffed after each pump and forwarded
 * as controller 0x1002 / operator = device index /
 * value = (raw + 8) * 16383 / 48. This makes host
 * parameters track the panel exactly, including memory
 * loads and menu edits (transpose/ctype/cc live in the
 * withdrawn pad devices 526..529). Snapshot updates even
 * during GUI sync, so host->panel sync never echoes. */
static float bj_mem_snapshot[572];
static int bj_mem_snapshot_valid = 0;

void
bjPollMemParams(void)
{
	int i;
	bj_suppress_keys = 0;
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
	for (i = 0; i < 572; i++)
	{
		float v = bj_synth.mem.param[i];
		if (v != bj_mem_snapshot[i])
		{
			int iv;
			bj_mem_snapshot[i] = v;
			iv = (int) ((v + 8.0f) * 16383.0f / 48.0f);
			if (iv < 0)
			{
				iv = 0;
			}
			if (iv > 16383)
			{
				iv = 16383;
			}
			if (bj_midi_fn)
			{
				bj_midi_fn(0x1002, i, iv);
			}
		}
	}
}

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	(void) chan;
	(void) controller;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, oper, value);
	}
	return 0;
}

/* brightonControllers.c functions libbrighton references:
 * ASCII-keyboard playing and MIDI-CC learn. No-op in the
 * plugin (host MIDI covers both). */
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
/* brightonXpmRead.c forks gzip for .xpm.gz files; the
 * plugin ships plain .xpm, so these are never called. */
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

/* NRP/RP option messages: no-ops in the plugin. */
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

/* Real Brighton keyboard/mod tables + keyCallback/
 * modCallback, included the same way brighton.c does. */
#include "brightonKeyboards.h"
#include "brightonVImages.h"

/* Brisbane P4.7 presets (BjPresets.h): memory index i = device i =
 * host parameter d<i>. The list load replays the panel's Load button
 * (bmMemory c 10: notes off, loadMemory, bmStuffCallbacks,
 * bmMemShim) and forwards the memory diff to the host parameters. */
void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed(&bj_synth);
}

int
bjMemoryLoadViaPanel(int slot)
{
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
	bj_synth.location = loc;
	bj_synth.dispatch[512 + 42].routine(&bj_synth, global.controlfd, bj_synth.sid,
		bj_synth.dispatch[512 + 42].controller, bj_synth.dispatch[512 + 42].operator, 1);
	bjPollMemParams();
	return 0;
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
extern brightonApp bmApp;
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&bmApp, panel, device);
}
