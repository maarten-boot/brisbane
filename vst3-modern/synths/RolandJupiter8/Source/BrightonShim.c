/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonJupiter.c (compiled verbatim) talks to the Bristol
 * engine through the guiSynth/guimain app layer that brighton.c +
 * brightonRoutines.c provide in the standalone GUI. This file
 * provides that same layer for the plugin: one guiSynth (lower +
 * upper layer), findSynth/displayText with brightonRoutines
 * semantics, standard memory load/save (loadMemory/saveMemory/
 * loadSequence/saveSequence/fillSequencer) backed by in-process
 * slots persisted through host state, and bristolMidiSendMsg()
 * forwarding to the JUCE processor instead of a socket.
 *
 * Memory: 1000 slots x 101 active floats. Factory slots 11..18
 * seeded verbatim from Bristol memory/jupiter8 (algo "jupiter8"
 * in every file, so Bristol's algo check accepts all 8; slots
 * 13..18 store 99 floats, devices 99/100 zero-filled where
 * Bristol's read() would leave previous values). Empty slot load
 * returns -1 = FRE, as Bristol. Load dispatch replicates
 * brightonRoutines.c: multi-panel walk (panel 0 hosts all 134
 * devices, so indices 0..100 dispatch there, Mods placeholders
 * included) with the from/to range check that skips out-of-range
 * values (function mask, split point, memory links). The
 * sequencer load replicates Bristol's `if (BRISTOL_SID2)` bug:
 * sequence loads always target seq2 (upper layer).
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
#include "FactoryMemories.h"

guimain global;
extern brightonApp jupiterApp;
#include "bj_controls.h" /* bjAppIsSwitch */
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;
static int bj_suppress = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}
void
bjSetSuppressDispatch(int suppress)
{
	bj_suppress = suppress;
}
int
bjDispatchSuppressed(void)
{
	return bj_suppress;
}

char *
getBristolCache(char *name)
{
	(void) name;
	return (char *) ".";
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
	global.home = (char *) ".";
	/* voices = BRISTOL_VOICECOUNT makes jupiterInit() set up
	 * 8 voices lower / 4 upper, exactly as in Bristol.
	 * jupiterConfigure() sets transpose = 12 itself. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.transpose = 12;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "jupiter8");
	bj_synth.resources = &jupiterApp;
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
	/* No socket. jupiterInit() connects twice, lower layer
	 * first then upper; hand out sids 5 and 10 so the chan
	 * argument of every dispatch identifies its layer. */
	static int nextSid = BJ_SID_A;
	(void) g;
	(void) synth;
	if (nextSid == BJ_SID_A)
	{
		nextSid = BJ_SID_B;
		return BJ_SID_A;
	}
	nextSid = BJ_SID_A;
	return BJ_SID_B;
}

int
bjPanelLayer(void)
{
	if (bj_synth.mem.param == 0)
	{
		return -1;
	}
	return bj_synth.mem.param[105] != 0.0f ? 1 : 0;
}

float
bjMemParam(int index)
{
	if (bj_synth.mem.param == 0 || index < 0 || index > 133)
	{
		return -1.0f;
	}
	return bj_synth.mem.param[index];
}

void
bjSetMemParam(int index, float value)
{
	if (bj_synth.mem.param == 0 || index < 0 || index > 133)
	{
		return;
	}
	bj_synth.mem.param[index] = value;
}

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

/* ------------------------------------------------------------------ */
/* Memory slots. */
static float bj_mem_slots[BJ_MEM_SLOTS][BJ_MEM_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEM_SLOTS];
static float bj_seq_slots[BJ_MEM_SLOTS][BJ_SEQ_FLOATS];
static unsigned char bj_seq_occupied[BJ_MEM_SLOTS];

static void
bjMemorySeed(void)
{
	int i;
	for (i = 0; i < BJ_MEM_SLOTS; i++)
	{
		if (bj_mem_occupied[i])
		{
			return;
		}
	}
	for (i = 0; i < 8; i++)
	{
		memcpy(bj_mem_slots[11 + i], kFactoryMem[i], BJ_MEM_ACTIVE * sizeof(float));
		bj_mem_occupied[11 + i] = 1;
	}
	/* jupiter812.seq is all zero; jupiter815.seq verbatim. */
	bj_seq_occupied[12] = 1;
	memcpy(bj_seq_slots[15], kFactorySeq15, BJ_SEQ_FLOATS * sizeof(float));
	bj_seq_occupied[15] = 1;
}

void
bjMemExport(float *slots, unsigned char *occupied)
{
	bjMemorySeed();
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
bjMemImport(const float *slots, const unsigned char *occupied)
{
	if (slots)
	{
		memcpy(bj_mem_slots, slots, sizeof(bj_mem_slots));
	}
	if (occupied)
	{
		memcpy(bj_mem_occupied, occupied, sizeof(bj_mem_occupied));
	}
}

void
bjSeqExport(float *seqs, unsigned char *seqOccupied)
{
	bjMemorySeed();
	if (seqs)
	{
		memcpy(seqs, bj_seq_slots, sizeof(bj_seq_slots));
	}
	if (seqOccupied)
	{
		memcpy(seqOccupied, bj_seq_occupied, sizeof(bj_seq_occupied));
	}
}

void
bjSeqImport(const float *seqs, const unsigned char *seqOccupied)
{
	if (seqs)
	{
		memcpy(bj_seq_slots, seqs, sizeof(bj_seq_slots));
	}
	if (seqOccupied)
	{
		memcpy(bj_seq_occupied, seqOccupied, sizeof(bj_seq_occupied));
	}
}

static void
bjSeqAlloc(memory *seq)
{
	if (seq->param == NULL)
	{
		seq->param = (float *) calloc(1, sizeof(arpeggiatorMemory));
		seq->count = sizeof(arpeggiatorMemory) / sizeof(float);
		seq->active = seq->count;
		seq->vers = 0;
		sprintf(&seq->algo[0], "bristol sequencer");
	}
}

static int
checkSeqMem(arpeggiatorMemory *mem)
{
	if ((mem->s_max < 0) || (mem->s_max > BRISTOL_SEQ_MAX) || (mem->c_count < 0) || (mem->c_count > BRISTOL_CHORD_MAX))
	{
		return -1;
	}
	return 0;
}

/* Same implementation as brightonRoutines.c fillSequencer(). */
int
fillSequencer(guiSynth *synth, arpeggiatorMemory *mem, int flags)
{
	int sid = synth->sid;
	int i;
	if (flags & BRISTOL_NOCALLS)
	{
		return 0;
	}
	if (checkSeqMem(mem) < 0)
	{
		return -1;
	}
	if (flags & BRISTOL_SID2)
	{
		sid = synth->sid2;
	}
	if (mem->s_max > 0)
	{
		bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_SEQ_RESEQ, 1);
		for (i = 0; i < mem->s_max; i++)
		{
			bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_SEQ_KEY, (int) mem->sequence[i]);
		}
	}
	bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_SEQ_RESEQ, 0);
	if (mem->c_count > 0)
	{
		bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_CHORD_RESEQ, 1);
		for (i = 0; i < mem->c_count; i++)
		{
			bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_CHORD_KEY, (int) mem->chord[i]);
		}
	}
	bristolMidiSendMsg(global.controlfd, sid, BRISTOL_ARPEGGIATOR, BRISTOL_CHORD_RESEQ, 0);
	return 0;
}

int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	(void) algo;
	(void) flags;
	bjSeqAlloc(seq);
	bjMemorySeed();
	if (location < 0 || location >= BJ_MEM_SLOTS || !bj_seq_occupied[location])
	{
		return -1; /* param keeps previous contents, as Bristol */
	}
	memcpy(seq->param, bj_seq_slots[location], BJ_SEQ_FLOATS * sizeof(float));
	return 0;
}

int
saveSequence(guiSynth *synth, char *algo, int location, int flags)
{
	memory *seq = &synth->seq1;
	(void) algo;
	if (flags & BRISTOL_SID2)
	{
		seq = &synth->seq2;
	}
	if (seq->param == NULL)
	{
		return 0;
	}
	if (location < 0 || location >= BJ_MEM_SLOTS)
	{
		return -1;
	}
	if (checkSeqMem((arpeggiatorMemory *) seq->param) < 0)
	{
		return -1;
	}
	bjMemorySeed();
	memcpy(bj_seq_slots[location], seq->param, BJ_SEQ_FLOATS * sizeof(float));
	bj_seq_occupied[location] = 1;
	return 0;
}

/* brightonRoutines.c loadMemory(), in-process slots. */
int
loadMemory(guiSynth *synth, char *algo, char *name, int location, int active, int skip, int flags)
{
	brightonEvent event;
	int i;
	(void) algo;
	(void) name;
	if (synth == 0 || synth->win == 0 || synth->mem.param == 0)
	{
		return -1;
	}
	memset(&event, 0, sizeof(brightonEvent));
	if (active == 0)
	{
		active = synth->mem.active;
	}
	bjMemorySeed();
	synth->lmem = synth->cmem;
	synth->cmem = location;
	if (flags & BRISTOL_SEQLOAD)
	{
		/* Bristol bug, verbatim: `if (BRISTOL_SID2)` is a
		 * nonzero constant, so sequence loads always target
		 * seq2 (upper layer). */
		if (loadSequence(&synth->seq2, algo, location, flags) >= 0)
		{
			fillSequencer(synth, (arpeggiatorMemory *) synth->seq2.param, flags);
		}
	}
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEM_SLOTS || !bj_mem_occupied[location])
	{
		return -1; /* FRE, as Bristol */
	}
	if (flags & BRISTOL_STAT)
	{
		return 0;
	}
	if (active > BJ_MEM_ACTIVE)
	{
		active = BJ_MEM_ACTIVE;
	}
	memcpy(&synth->mem.param[skip], bj_mem_slots[location], active * sizeof(float));
	/* G45: the preset box follows the panel (lower layer). Not the peer layer of a full load
	 * (brisbaneJupiterFullLoad: 65 layer devices with BRISTOL_SEQFORCE): the box jumped to the
	 * linked memory (11 -> 12). A single click Load (65 devices, no flags) still counts. */
	if ((skip == 0) && !((flags & BRISTOL_SEQFORCE) && (active <= 65)))
	{
		bjMemoryNoteLoad(location);
	}
	if (flags & BRISTOL_NOCALLS)
	{
		return 0;
	}
	synth->flags |= MEM_LOADING;
	for (i = 0; i < active; i++)
	{
		event.type = BRIGHTON_FLOAT;
		event.value = synth->mem.param[i];
		bjMemoryParamChange(synth->win, synth->resources, synth->panel, i, &event);
	}
	synth->flags &= ~MEM_LOADING;
	return 0;
}

int
saveMemory(guiSynth *synth, char *algo, char *name, int location, int skip)
{
	int count;
	(void) algo;
	(void) name;
	if (synth == 0 || synth->mem.param == 0 || location < 0)
	{
		return 0;
	}
	bjMemorySeed();
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEM_SLOTS)
	{
		return -1;
	}
	count = synth->mem.active;
	if (count <= 0 || count > BJ_MEM_ACTIVE)
	{
		count = BJ_MEM_ACTIVE;
	}
	memcpy(bj_mem_slots[location], &synth->mem.param[skip], count * sizeof(float));
	bj_mem_occupied[location] = 1;
	return 0;
}

/* seqInsert/chordInsert: same implementation as Bristol's. */
int
seqInsert(arpeggiatorMemory *seq, int note, int transpose)
{
	if (seq->s_max == 0)
	{
		seq->s_dif = note + transpose;
	}
	seq->sequence[(int) (seq->s_max)] = (float) (note + transpose - seq->s_dif);
	if ((seq->s_max += 1) >= BRISTOL_SEQ_MAX)
	{
		seq->s_max = BRISTOL_SEQ_MAX;
		return -1;
	}
	return 0;
}

int
chordInsert(arpeggiatorMemory *seq, int note, int transpose)
{
	if (seq->c_count == 0)
	{
		seq->c_dif = note + transpose;
	}
	seq->chord[(int) (seq->c_count)] = (float) (note + transpose - seq->c_dif);
	if ((seq->c_count += 1) >= BRISTOL_CHORD_MAX)
	{
		seq->c_count = BRISTOL_CHORD_MAX;
		return -1;
	}
	return 0;
}

/* Processor -> GUI pattern sync (host-MIDI learn): store the
 * processor's offsets in the GUI sequencer memory so a panel
 * save writes what was actually learned. */
void
bjSeqSetPattern(int layer, const float *pattern)
{
	memory *seq = layer ? &bj_synth.seq2 : &bj_synth.seq1;
	bjSeqAlloc(seq);
	memcpy(seq->param, pattern, BJ_SEQ_FLOATS * sizeof(float));
}

int
bjSeqGetPattern(int layer, float *pattern)
{
	memory *seq = layer ? &bj_synth.seq2 : &bj_synth.seq1;
	if (seq->param == NULL)
	{
		return -1;
	}
	memcpy(pattern, seq->param, BJ_SEQ_FLOATS * sizeof(float));
	return 0;
}

/* ------------------------------------------------------------------ */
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
	(void) fd;
	(void) controller;
	if (bj_midi_fn)
	{
		bj_midi_fn(0x1001, oper, value, chan);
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

/* Brisbane P4.7 presets (BjPresets.h). */
extern int brisbaneJupiterFullLoad(guiSynth *synth);

/* Brisbane P4.7: the processor keeps the Mods panel (memory 65..79)
 * only as engine depths; when the panel changes them (a click, a
 * load) tell it (0x1003) so the host parameters follow. The first
 * call only takes the snapshot (a restored session keeps its own). */
static float bj_mods_snap[15];
static int bj_mods_snap_ok;

void
bjModsPoll(void)
{
	int i, changed = 0;
	if (bj_synth.mem.param == 0)
	{
		return;
	}
	for (i = 0; i < 15; i++)
	{
		if (bj_synth.mem.param[65 + i] != bj_mods_snap[i])
		{
			bj_mods_snap[i] = bj_synth.mem.param[65 + i];
			changed = 1;
		}
	}
	if (changed && bj_mods_snap_ok && bj_midi_fn)
	{
		bj_midi_fn(0x1003, 0, 0, 0);
	}
	bj_mods_snap_ok = 1;
}

void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed();
}

void
bjMemoryExport(float *slots, unsigned char *occupied)
{
	bjMemExport(slots, occupied);
}

/* A memory's floats (a link target), 0 when it is empty. */
const float *
bjMemoryPeek(int memory)
{
	int slot = memory + bj_synth.mbi;
	bjMemorySeed();
	if (slot < 0 || slot >= BJ_MEM_SLOTS || !bj_mem_occupied[slot])
	{
		return 0;
	}
	return bj_mem_slots[slot];
}

/* The Load button's double click (brightonJupiter.c
 * brisbaneJupiterFullLoad): memory into the lower layer, its link
 * into the upper one. */
int
bjMemoryLoadViaPanel(int slot)
{
	int loc = slot - bj_synth.mbi;
	if (bj_synth.win == 0 || bj_synth.mem.param == 0 || loc < 0)
	{
		return -1;
	}
	bj_synth.bank = (loc / 10) * 10;
	bj_synth.location = loc % 10;
	if (brisbaneJupiterFullLoad(&bj_synth) != 0)
	{
		return -1;
	}
	bjModsPoll();
	return 0;
}

/* Memory index -> device of the full load: [0..64] lower layer
 * (main panel), [65..79] the Mods panel (modPanelFix), [80..100]
 * main panel globals; the linked upper layer goes through
 * brisbanePresetExtra. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	(void) value;
	if (index < 0 || index > 100)
	{
		return 0;
	}
	if (index >= 65 && index < 80)
	{
		*panel = 2;
		*device = index - 65;
	}
	else
	{
		*panel = 0;
		*device = index;
	}
	return 1;
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&jupiterApp, panel, device);
}
