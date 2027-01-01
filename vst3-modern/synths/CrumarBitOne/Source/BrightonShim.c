/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonBitOne.c (compiled verbatim) talks to the Bristol
 * engine through the guiSynth/guimain app layer that brighton.c +
 * brightonRoutines.c provide in the standalone GUI. This file
 * provides that same layer for the plugin: one guiSynth (lower +
 * upper layer), findSynth/displayText with brightonRoutines
 * semantics, standard memory load/save (loadMemory/saveMemory/
 * loadSequence/saveSequence/fillSequencer) backed by in-process
 * slots persisted through host state, and bristolMidiSendMsg()
 * forwarding to the JUCE processor instead of a socket.
 *
 * Memory: 1000 slots x 200 active floats. Factory slots
 * 0..7,12,18,24,99 seeded verbatim from Bristol memory/bitone;
 * the panel loads with BRISTOL_FORCE so Bristol's algo check
 * accepts the empty-algo files too (see FactoryMemories.h).
 * Empty slot load returns -1 = FRE, as Bristol. Loads are
 * BRISTOL_NOCALLS + panel bitoneMemoryShim, so loadMemory only
 * copies; the panel shim dispatches. The sequencer load
 * replicates Bristol's `if (BRISTOL_SID2)` bug: sequence loads
 * always target seq2 (upper layer). NRP sends (glide, detune,
 * velocity, gain, enable, debug) forward to the processor as
 * controller 0x2001, oper = NRP id, chan = sid.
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
extern brightonApp bitoneApp;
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
	/* voices = BRISTOL_VOICECOUNT makes bitoneInit() set up
	 * 6 voices lower / 3 upper, exactly as in Bristol.
	 * bitoneConfigure() sets transpose = 36 itself. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "bitone");
	bj_synth.resources = &bitoneApp;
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
	/* No socket. bitoneInit() connects twice, lower layer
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
	return bj_synth.mem.param[221] != 0.0f ? 1 : 0;
}

float
bjMemParam(int index)
{
	if (bj_synth.mem.param == 0 || index < 0 || index > 238)
	{
		return -1.0f;
	}
	return bj_synth.mem.param[index];
}

float
bjSecondMemParam(int index)
{
	guiSynth *second = (guiSynth *) bj_synth.second;
	if (second == 0 || second->mem.param == 0 || index < 0 || index > 238)
	{
		return -1.0f;
	}
	return second->mem.param[index];
}

void
bjSetMemParam(int index, float value)
{
	if (bj_synth.mem.param == 0 || index < 0 || index > 238)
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
	for (i = 0; i < (int) (sizeof(kFactoryMem) / sizeof(kFactoryMem[0])); i++)
	{
		memcpy(bj_mem_slots[kFactoryMem[i].slot], kFactoryMem[i].param, BJ_MEM_ACTIVE * sizeof(float));
		bj_mem_occupied[kFactoryMem[i].slot] = 1;
	}
	/* bitone5.seq verbatim (all-zero pattern). */
	memcpy(bj_seq_slots[5], kFactorySeq5, BJ_SEQ_FLOATS * sizeof(float));
	bj_seq_occupied[5] = 1;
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
/* Brisbane P4.7: set by every memory load, the next bjAddrPoll sends
 * all addresses (a load can leave the memory as it was while the
 * engine-message reverse map rewrote parameters, e.g. 1.0 -> 0.5). */
static int bj_addr_force;

int
loadMemory(guiSynth *synth, char *algo, char *name, int location, int active, int skip, int flags)
{
	brightonEvent event;
	int i, panel = 0, index = 0;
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
	if (flags & BRISTOL_STAT)
	{
		int loc = location + synth->mbi;
		if (loc < 0 || loc >= BJ_MEM_SLOTS || !bj_mem_occupied[loc])
		{
			return -1; /* FRE */
		}
		return 0;
	}
	synth->lmem = synth->cmem;
	synth->cmem = location;
	bj_addr_force = 1;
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
	if (active > BJ_MEM_ACTIVE)
	{
		active = BJ_MEM_ACTIVE;
	}
	memcpy(&synth->mem.param[skip], bj_mem_slots[location], active * sizeof(float));
	if (skip == 0)
	{
		bjMemoryNoteLoad(location); /* G45: the preset box follows the panel (lower layer) */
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
		if (synth->resources->nresources == 1)
		{
			brightonParamChange(synth->win, synth->panel, i, &event);
		}
		else
		{
			index = i;
			for (panel = 0; panel < synth->resources->nresources; panel++)
			{
				if ((index - synth->resources->resources[panel].ndevices) < 0)
				{
					if (synth->resources->resources[panel].devlocn[index].device == 3)
					{
						continue;
					}
					if ((synth->resources->resources[panel].devlocn[index].from
							< synth->resources->resources[panel].devlocn[index].to)
						&& ((synth->resources->resources[panel].devlocn[index].from > event.value)
							|| (synth->resources->resources[panel].devlocn[index].to < event.value)))
					{
						continue;
					}
					brightonParamChange(synth->win, panel, index, &event);
					break;
				}
				else
				{
					index -= synth->resources->resources[panel].ndevices;
				}
			}
		}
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

/* bjSeqInsert/bjChordInsert: same implementation as Bristol's. */
int
bjSeqInsert(arpeggiatorMemory *seq, int note, int transpose)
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
bjChordInsert(arpeggiatorMemory *seq, int note, int transpose)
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
	if (bj_midi_fn)
	{
		bj_midi_fn(0x2001, controller, value, chan);
	}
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

/* Brisbane P4.7 presets (BjPresets.h). A memory is one layer (200
 * addresses) plus its saved mode (196, 1 split / 2 double) and peer
 * memory (198). List load (user 2026-12-22): the memory into the lower
 * layer, as a Load click with Lower selected (synth->loadMemory =
 * bitoneMemoryKey: addresses 189..0 through the entry pot); a dual
 * memory then sets its mode and loads the peer into the upper layer
 * (as the Load double click); otherwise mode Single. */
void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed();
}

/* A memory's floats (a peer), 0 when it is empty. */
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

/* Brisbane G45: slot of memory 0 (Save as writes peers as memory numbers) */
int
bjMemoryBase(void)
{
	return bj_synth.mbi;
}

/* Brisbane P4.7: the processor rebuilt the address parameters from
 * engine messages (reverseMap), which misses values a load sets
 * (they kept the previous load's). Each pump diffs both layers'
 * memories (0..199) and tells the processor (0x1004, oper = address,
 * value = layer), which mirrors the loaded addresses; after a memory
 * load all of them. The first call per panel only takes the snapshot. */
static float bj_addr_snap[2][BJ_MEM_ACTIVE];
static const float *bj_addr_snap_of;

void
bjAddrPoll(void)
{
	guiSynth *second = (guiSynth *) bj_synth.second;
	const float *mem[2];
	int l, a, first, force;
	if (bj_synth.mem.param == 0 || second == 0 || second->mem.param == 0)
	{
		return;
	}
	mem[0] = bj_synth.mem.param;
	mem[1] = second->mem.param;
	first = bj_addr_snap_of != mem[0];
	bj_addr_snap_of = mem[0];
	force = bj_addr_force && !first;
	bj_addr_force = 0;
	for (l = 0; l < 2; l++)
	{
		for (a = 0; a < BJ_MEM_ACTIVE; a++)
		{
			if (force || mem[l][a] != bj_addr_snap[l][a])
			{
				bj_addr_snap[l][a] = mem[l][a];
				if (!first && bj_midi_fn)
				{
					bj_midi_fn(0x1004, a, l, 0);
				}
			}
		}
	}
}

int
bjMemoryLoadViaPanel(int slot)
{
	const float *m;
	int loc = slot - bj_synth.mbi, mode, peer;
	if (bj_synth.win == 0 || bj_synth.mem.param == 0 || bj_synth.loadMemory == 0 || loc < 0)
	{
		return -1;
	}
	bjMemorySeed();
	if (slot >= BJ_MEM_SLOTS || !bj_mem_occupied[slot])
	{
		return -1;
	}
	m = bj_mem_slots[slot];
	mode = (int) m[196];
	peer = (int) m[198];
	bjSetDevicePanel(bj_synth.win, 0, 220, 1.0f); /* enter Lower */
	if (bj_synth.loadMemory(&bj_synth, "bitone", 0, loc, bj_synth.mem.active, 0, 0) != 0)
	{
		return -1;
	}
	if (mode >= 1 && mode <= 2 && bjMemoryPeek(peer) != 0)
	{
		bjSetDevicePanel(bj_synth.win, 0, 200 + mode - 1, 1.0f); /* split / double */
		bjSetDevicePanel(bj_synth.win, 0, 221, 1.0f); /* enter Upper */
		bj_synth.loadMemory(&bj_synth, "bitone", 0, peer, bj_synth.mem.active, 0, 0);
	}
	else
	{
		bjSetDevicePanel(bj_synth.win, 0, 200, 0.0f); /* Single */
		bjSetDevicePanel(bj_synth.win, 0, 201, 0.0f);
	}
	bjAddrPoll();
	return 0;
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&bitoneApp, panel, device);
}
