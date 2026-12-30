/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonPoly800.c (compiled verbatim) talks to the Bristol
 * engine through the guiSynth/guimain app layer that brighton.c +
 * brightonRoutines.c provide in the standalone GUI. This file
 * provides that same layer for the plugin: one guiSynth,
 * findSynth/displayText with brightonRoutines.c semantics, memory
 * load/save backed by in-process slots persisted through host
 * state (no Bristol memory files), chord sequence memory, and
 * bristolMidiSendMsg() forwarding to the JUCE processor instead
 * of a socket. Keyboard tables come from the real
 * brightonKeyboards.h, included below as brighton.c includes it.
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

extern brightonApp poly800App;

guimain global;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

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
	/* OPERATIONAL is set by poly800Configure() itself. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.transpose = 24; /* poly800Configure sets 24 */
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "poly800");
	/* brighton.c main(): synth->resources = synthesisers[type];
	 * brightonPoly800.c SYNTH_NAME dereferences it in
	 * loadMemoryShim/loadSequence. */
	bj_synth.resources = &poly800App;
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

/* brightonPoly800.c calls configureGlobals() (brighton.c in
 * Bristol, NRP/RP option messages); no-op in the plugin. */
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

/* Host -> panel memory cell (see BrightonBridge.h). */
void
bjSyncMemParam(int index, float value)
{
	if (bj_synth.mem.param && index >= 0 && index < bj_synth.mem.count)
	{
		bj_synth.mem.param[index] = value;
	}
}

float
bjMemParam(int index)
{
	if (bj_synth.mem.param && index >= 0 && index < bj_synth.mem.count)
	{
		return bj_synth.mem.param[index];
	}
	return 0.0f;
}

/* Memory slots: brightonRoutines.c loadMemory/saveMemory
 * semantics backed by in-process slots persisted in host state.
 * Empty slot returns -1 so the panel shows FRE, as Bristol. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];
static int bj_mem_autoseeded = 0;

/* Bristol factory memory, decoded verbatim from
 * memory/poly800/poly800*.mem (72-byte header, algo "poly800",
 * then 89 device floats). loadMemoryShim asks for the synth name
 * "poly800", so all four files pass Bristol's algo check and are
 * seeded at their filename slots 11, 12, 13, 15 (15 is all
 * zero, seeded as-is). poly800Configure loads slot 11 at startup
 * (bank 1, location 1). Seeded only when no slot is occupied. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{11,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.1916666179895401f,
			0.2233727127313614f, 0.635585367679596f, 0.4032839834690094f, 0.8363345861434937f, 0.6277344822883606f,
			1.0f, 0.0f, 0.0f, 0.5f, 0.6069526076316833f, 0.9475574493408203f, 0.36002978682518005f, 0.6349537968635559f,
			1.0f, 0.2563191056251526f, 0.0f, 0.0f, 0.0f, 0.0f, 0.09315165877342224f, 0.0f, 0.5118457078933716f, 0.0f,
			0.4955644905567169f, 0.5393040180206299f, 0.13668586313724518f, 0.0f, 0.0f, 0.16748075187206268f,
			0.10982462763786316f, 0.0f, 1.0f, 0.47291821241378784f, 1.0f, 0.4296306371688843f, 0.5964416861534119f,
			0.0f, 0.0f, 0.0f, 0.2142857164144516f, 0.5520302653312683f, 0.5258098244667053f, 0.25405970215797424f,
			0.2142857164144516f, 0.0f, 0.10414236783981323f, 0.0f, 0.0f, 0.0f, 0.09919416904449463f,
			0.24009555578231812f, 0.2142857164144516f, 0.5423769354820251f, 0.12995222210884094f, 0.0f,
			0.7134889364242554f, 0.0f, 0.0f, 0.4347427189350128f, 0.5201275944709778f, 0.44147634506225586f,
			0.6713416576385498f, 0.10146769136190414f, 0.20293226838111877f, 0.0f, 0.15955092012882233f, 0.0f, 0.0f,
			0.8787027597427368f, 0.11598807573318481f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* poly80011.mem algo "poly800" 89 floats */
	{12,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.1916666179895401f,
			0.2233727127313614f, 0.635585367679596f, 0.0f, 0.8363345861434937f, 0.6277344822883606f, 1.0f, 0.0f, 0.0f,
			0.5f, 1.0f, 0.9475574493408203f, 0.0f, 0.6349537968635559f, 1.0f, 0.2563191056251526f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0865512415766716f, 0.0f, 0.5118457078933716f, 0.0f, 0.4955644905567169f, 0.5393040180206299f, 0.0f,
			0.0f, 0.0f, 0.16748075187206268f, 0.10982462763786316f, 0.0f, 1.0f, 0.2685800790786743f, 1.0f,
			0.4296306371688843f, 0.5964416861534119f, 0.0f, 0.0f, 0.0f, 0.2142857164144516f, 0.5520302653312683f,
			0.5258098244667053f, 0.25405970215797424f, 0.2142857164144516f, 0.0f, 0.10414236783981323f, 0.0f, 0.0f,
			0.0f, 0.09919416904449463f, 0.24009555578231812f, 0.2142857164144516f, 0.5423769354820251f,
			0.12995222210884094f, 0.0f, 0.7134889364242554f, 0.0f, 0.0f, 0.18157191574573517f, 0.5201275944709778f,
			0.44147634506225586f, 0.6713416576385498f, 0.10146769136190414f, 0.20293226838111877f, 0.0f,
			0.15955092012882233f, 0.0f, 0.0f, 0.8787027597427368f, 0.11598807573318481f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* poly80012.mem algo "poly800" 89 floats */
	{13,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.1916666179895401f,
			0.2233727127313614f, 0.635585367679596f, 0.0f, 0.8363345861434937f, 0.6277344822883606f, 1.0f, 0.0f, 0.0f,
			0.5f, 1.0f, 0.9475574493408203f, 0.0f, 0.6349537968635559f, 1.0f, 0.2563191056251526f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.09807277470827103f, 0.0f, 0.5118457078933716f, 0.0f, 0.4955644905567169f, 0.5393040180206299f,
			0.0584583580493927f, 0.0f, 0.0f, 0.16748075187206268f, 0.10982462763786316f, 0.0f, 1.0f,
			0.9828658103942871f, 1.0f, 0.4296306371688843f, 0.5964416861534119f, 0.0f, 0.0f, 0.0f, 0.2142857164144516f,
			0.5520302653312683f, 0.5258098244667053f, 0.25405970215797424f, 0.2142857164144516f, 0.0f,
			0.10414236783981323f, 0.0f, 0.0f, 0.0f, 0.09919416904449463f, 0.24009555578231812f, 0.2142857164144516f,
			0.5423769354820251f, 0.12995222210884094f, 0.0f, 0.7134889364242554f, 0.0f, 0.0f, 0.4347427189350128f,
			0.5201275944709778f, 0.44147634506225586f, 0.6713416576385498f, 0.10146769136190414f, 0.20293226838111877f,
			0.0f, 0.15955092012882233f, 0.0f, 0.0f, 0.8787027597427368f, 0.11598807573318481f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f}}, /* poly80013.mem algo "poly800" 89 floats */
	{15,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f}}, /* poly80015.mem algo "poly800" 89 floats */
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

/* Chord sequence memory: poly800ChordRelearn/Insert dereference
 * synth->seq1.param (arpeggiatorMemory). Allocate zeroed on
 * first load, as brightonRoutines.c loadSequence does when no
 * sequencer file exists. The Poly-800 sequencer code itself is
 * commented out in brightonPoly800.c; chord learn is live. */
int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	(void) algo;
	(void) location;
	(void) flags;
	if (seq->param == NULL)
	{
		seq->param = (float *) calloc(1, sizeof(arpeggiatorMemory));
	}
	return seq->param ? 0 : -1;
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

/* The engine seam. Most poly800Range op/cont triples map to one
 * parameter; the ambiguous ones are additionally forwarded as
 * controller 0x1002, operator = parameter index, value =
 * mem.param[index] * 16383 (mem.param is already updated by
 * poly800EntryPot before dispatch), so host parameters track the
 * panel exactly:
 *   (1,2) DCO2 octave+interval combined -> params 21, 31
 *   (100,3) chorus amount/on-off -> params 47, 48
 *   (4,10) env velocity bits -> param 57
 *   (127,0) MIDI channel/omni -> params 86, 88 (hold bits are
 *           forwarded as-is for the processor)
 *   (126,126) prog enable / dummy entries -> param 87
 * Platform-layer seam only; panel code is verbatim. */
static void
bjForwardMem(int index)
{
	if (bj_midi_fn && bj_synth.mem.param)
	{
		bj_midi_fn(0x1002, index, (int) (bj_synth.mem.param[index] * 16383.0f));
	}
}

int
bristolMidiSendMsg(int fd, int chan, int controller, int oper, int value)
{
	(void) fd;
	(void) chan;
	if (bj_midi_fn)
	{
		bj_midi_fn(controller, oper, value);
	}
	if (controller == 1 && oper == 2)
	{
		bjForwardMem(21);
		bjForwardMem(31);
	}
	else if (controller == 100 && oper == 3)
	{
		bjForwardMem(47);
		bjForwardMem(48);
	}
	else if (controller == 4 && oper == 10)
	{
		bjForwardMem(57);
	}
	else if (controller == 127 && oper == 0 && (value & 0x0c00) != 0x0c00)
	{
		bjForwardMem(86);
		bjForwardMem(88);
	}
	else if (controller == 126 && oper == 126)
	{
		bjForwardMem(87);
	}
	return 0;
}

int
bristolMidiControl(int fd, int chan, int controller, int oper, int value)
{
	/* Joystick Y: poly800ModCallback sends CC1 via
	 * bristolMidiControl(fd, chan, 1, 1, value>>7). Forward as
	 * 0x1001/1 (panel dispatch uses controller 1 for DCO2). */
	(void) fd;
	(void) chan;
	(void) controller;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, oper, value);
	}
	return 0;
}

int
bristolMidiSendControlMsg(int fd, int chan, int controller, int value)
{
	/* Joystick Y (poly800Callback case 22): CC1, 7-bit value.
	 * Same forward as bristolMidiControl. */
	(void) fd;
	(void) chan;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, controller, value);
	}
	return 0;
}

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

/* NRP/RP: the bend slider's RP pitch range is tracked by the
 * processor from the (126,6) message; global detune NRP is
 * documented in poly800_voice.h. No-ops here. */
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
	return bjMemoryTarget(&poly800App, bj_synth.panel, index, value, panel, device);
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&poly800App, panel, device);
}
