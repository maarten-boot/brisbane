/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim + finished
 * Mixer memory system.
 *
 * brightonMixer.c and brightonMixerMenu.c (compiled verbatim)
 * talk to the Bristol engine/app layer that brighton.c +
 * brightonRoutines.c + brightonMixerMemory.c provide in the
 * standalone GUI. This file provides that layer for the plugin:
 * one guiSynth, findSynth/displayPanel with brightonRoutines.c
 * semantics, bristolMidiSendMsg() forwarding to the JUCE
 * processor instead of a socket, and the mixer memory system.
 *
 * Memory: Bristol's model is named memories in song directories
 * (memory/mixer/<song>/<name>.mem, mixerMem struct). The
 * setMixerMemory/doLoadMixerMemory logic below follows
 * brightonMixerMemory.c; the filesystem is replaced by
 * in-process named slots seeded verbatim from the 27 factory
 * .mem files (MixerFactory.h) and persisted through host state.
 * Two Bristol bugs are finished here (documented in README):
 *  - mixCallback() calls mixerMemory(MM_GET, ...) for bus and
 *    stereo-bus devices, but mixerMemory() has no MM_GET case
 *    (commented out), so bus values were never stored. MM_GET
 *    is implemented as the set it was meant to be.
 *  - the function-panel master gain reaches functionOp with
 *    operator -1 and is dropped; the wrapper below forwards it
 *    to the processor (controller 0x1003). The menu file is
 *    compiled with -DfunctionOp=mixMenuFunctionOp so the
 *    wrapper can sit in front of the verbatim menu code.
 * Quit (brightonRemoveInterface) and Print (brightonXpmWrite)
 * are inert in a plugin.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "brighton.h"
#include "brightoninternals.h"
#include "brightonMini.h"
#include "brightonKeys.h"
#include "brightonMixer.h"
#include "brightonMixerMemory.h"
#include "BrightonBridge.h"
#include "MixerFactory.h"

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
	/* OPERATIONAL is set by mixConfigure() itself. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.midichannel = 0;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "mixer");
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
	return 0; /* sid 0: no socket, bristolMidiSendMsg in-process */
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

/* Same implementation as brightonRoutines.c displayPanel(). */
void
displayPanel(guiSynth *synth, char *text, int value, int panel, int index)
{
	brightonEvent event;
	char display[64];
	(void) value;
	if (synth == 0 || synth->win == 0)
	{
		return;
	}
	memset(&event, 0, sizeof(brightonEvent));
	snprintf(display, sizeof(display), "%s", text);
	event.type = BRIGHTON_MEM;
	event.m = (void *) &display[0];
	brightonParamChange(synth->win, panel, index, &event);
}

/* Same implementation as brightonRoutines.c displayPanelText(). */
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

/* Sequencer / generic memory seams libbrighton references; the
 * Mixer uses its own named memories below. */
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
	(void) synth;
	(void) name;
	(void) unused;
	(void) location;
	(void) active;
	(void) firstDev;
	(void) flags;
	return -1;
}

int
saveMemory(guiSynth *synth, char *name, char *unused, int location, int firstDev)
{
	(void) synth;
	(void) name;
	(void) unused;
	(void) location;
	(void) firstDev;
	return 0;
}

/* The engine seam: mixCallback() sends (controller, operator,
 * value) exactly as Bristol sends it to bristolmixer.c's
 * mixerController. Forward to JUCE. */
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

void
bjPollMemParams(void)
{
	/* All Mixer changes use the dispatch seam (see header). */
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

/* brightonControllers.c functions libbrighton references. */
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

/* Menu Quit/Print: inert in a plugin (host owns the window;
 * no /tmp/mixer.xpm dump). */
int
bjRemoveInterfaceStub(brightonWindow *win)
{
	(void) win;
	return 0;
}
int
bjXpmWriteStub(brightonWindow *win, char *file)
{
	(void) win;
	(void) file;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Mixer memories: brightonMixerMemory.c logic, in-process slots      */
/* ------------------------------------------------------------------ */

static mixerMem *bj_new = NULL, *bj_prev = NULL;
static char bj_songDir[32] = "default";

#define BJ_MAX_MEMS 128
typedef struct
{
	char song[32];
	char name[32];
	mixerMem *mem;
	int dirty; /* differs from factory / user-created */
} BjMemSlot;
static BjMemSlot bj_slots[BJ_MAX_MEMS];
static int bj_slotCount = 0;
static int bj_slotsSeeded = 0;

static void
bjMemDefaults(mixerMem *m, int count)
{
	int i;
	memset(m, 0, sizeof(mixerMem));
	snprintf(m->name, sizeof(m->name), "no name");
	m->version = MIXER_VERSION;
	m->chancount = count;
	for (i = 0; i < MAX_CHAN_COUNT; i++)
	{
		m->chan[i].inputSelect = -1;
		m->chan[i].dynamics = -1;
		m->chan[i].filter = -1;
		m->chan[i].fxAlgo = -1;
		m->chan[i].stereoBus = -1;
		snprintf(m->chan[i].scratch, sizeof(m->chan[i].scratch), "Trk: %i", i + 1);
	}
	for (i = 0; i < MAX_VBUS_COUNT; i++)
	{
		m->bus[i].b.clear.algorithm = -1;
	}
}

/* Apply one plugin device value (MixerFactory.h order) to a
 * mixerMem, inverse of doLoadMixerMemory's device mapping. */
static void
bjApplyDevice(mixerMem *m, int index, float value)
{
	if (index <= 0)
	{
		return; /* master gain is not saved in Bristol */
	}
	if (index < 253)
	{
		int dev = index - 1;
		if (dev >= 240)
		{
			m->vbus[(dev - 240) / 3].opaque[(dev - 240) % 3] = value;
			return;
		}
		{
			int bus = dev / 30, off = dev % 30;
			if (off < 6)
			{
				m->bus[bus].b.opaque[off] = value;
			}
			else if (off < 14)
			{
				if (value > 0.5f)
				{
					m->bus[bus].b.clear.algorithm = off - 6;
				}
			}
			else
			{
				m->bus[bus].b.clear.outputSelect[off - 14] = value;
			}
		}
		return;
	}
	{
		int chan = (index - 253) / 80;
		int off = (index - 253) % 80;
		chanMem *c;
		if (chan >= MAX_CHAN_COUNT)
		{
			return;
		}
		c = &m->chan[chan];
		if (off < 16)
		{
			if (value > 0.5f)
			{
				c->inputSelect = off;
			}
		}
		else if (off < 20)
		{
			c->preSend[off - 16] = (int) value;
		}
		else if (off < 23)
		{
			if (value > 0.5f)
			{
				c->dynamics = off - 20;
			}
		}
		else if (off < 27)
		{
			if (value > 0.5f)
			{
				c->filter = off - 23;
			}
		}
		else if (off < 31)
		{
			c->postSend[off - 27] = (int) value;
		}
		else if (off < 38)
		{
			if (value > 0.5f)
			{
				c->fxAlgo = off - 31;
			}
		}
		else if (off < 55)
		{
			c->p.opaque[off - 38] = value;
		}
		else if (off == 55)
		{
			c->mute = (int) value;
		}
		else if (off == 56)
		{
			c->solo = (int) value;
		}
		else if (off == 57)
		{
			c->boost = (int) value;
		}
		else if (off < 74)
		{
			c->outputSelect[off - 58] = (int) value;
		}
		else if (off < 78)
		{
			if (value > 0.5f)
			{
				c->stereoBus = off - 74;
			}
		}
		else if (off == 78)
		{
			c->p.clear.vol = value;
		}
	}
}

static BjMemSlot *
bjFindSlot(const char *song, const char *name, int create)
{
	int i;
	for (i = 0; i < bj_slotCount; i++)
	{
		if (strcmp(bj_slots[i].song, song) == 0 && strcmp(bj_slots[i].name, name) == 0)
		{
			return &bj_slots[i];
		}
	}
	if (!create || bj_slotCount >= BJ_MAX_MEMS)
	{
		return NULL;
	}
	{
		BjMemSlot *s = &bj_slots[bj_slotCount++];
		memset(s, 0, sizeof(*s));
		snprintf(s->song, sizeof(s->song), "%s", song);
		snprintf(s->name, sizeof(s->name), "%s", name);
		s->mem = (mixerMem *) malloc(sizeof(mixerMem));
		bjMemDefaults(s->mem, CHAN_COUNT);
		s->dirty = 1;
		return s;
	}
}

static void
bjSeedSlots(void)
{
	int i, j;
	if (bj_slotsSeeded)
	{
		return;
	}
	bj_slotsSeeded = 1;
	for (i = 0; i < BJ_FACTORY_COUNT; i++)
	{
		BjMemSlot *s = bjFindSlot(bj_factory[i].song, bj_factory[i].name, 1);
		if (s == NULL)
		{
			continue;
		}
		bjMemDefaults(s->mem, CHAN_COUNT);
		for (j = 0; j < bj_factory[i].count; j++)
		{
			bjApplyDevice(s->mem, bj_factory[i].index[j], bj_factory[i].value[j]);
		}
		for (j = 0; j < 16; j++)
		{
			snprintf(s->mem->chan[j].scratch, sizeof(s->mem->chan[j].scratch), "%s", bj_factory[i].scratch[j]);
		}
		snprintf(s->mem->name, sizeof(s->mem->name), "%s", bj_factory[i].name);
		s->dirty = 0;
	}
}

void *
initMixerMemory(int count)
{
	mixerMem *m;
	bjSeedSlots();
	/* Brisbane P4.4: init runs on every editor open; drop the last copies */
	free(bj_new);
	free(bj_prev);
	m = (mixerMem *) malloc(sizeof(mixerMem));
	bj_new = (mixerMem *) malloc(sizeof(mixerMem));
	bj_prev = (mixerMem *) malloc(sizeof(mixerMem));
	if (m == NULL || bj_new == NULL || bj_prev == NULL)
	{
		return 0;
	}
	bjMemDefaults(m, count);
	memcpy(bj_prev, m, sizeof(mixerMem));
	memcpy(bj_new, m, sizeof(mixerMem));
	return m;
}

/* Verbatim logic from brightonMixerMemory.c setMixerMemory(),
 * with bounds guards (the menu's setTrackText passes
 * 79 + track*80, which the original silently drops). */
int
setMixerMemory(mixerMem *m, int op, int param, float *value, char *text)
{
	int channel = 0, offset = 0;

	if (m == NULL)
	{
		return -1;
	}
	switch (op)
	{
		case VBUS_PANEL:
			channel = param / 3;
			offset = param % 3;
			if (channel < 0 || channel >= MAX_VBUS_COUNT || value == NULL)
			{
				return -1;
			}
			m->vbus[channel].opaque[offset] = *value;
			break;
		case BUS_PANEL:
			channel = param / 30;
			offset = param % 30;
			if (channel < 0 || channel >= MAX_BUS_COUNT || value == NULL)
			{
				return -1;
			}
			if (offset < 6)
			{
				m->bus[channel].b.opaque[offset] = *value;
			}
			else if (offset < 14)
			{
				if (*value == 0)
				{
					m->bus[channel].b.clear.algorithm = -1;
				}
				else
				{
					m->bus[channel].b.clear.algorithm = offset - 6;
				}
			}
			else if (offset < 30)
			{
				m->bus[channel].b.clear.outputSelect[offset - 14] = *value;
			}
			break;
		default:
			channel = op - 4;
			offset = param;
			if (channel < 0 || channel >= MAX_CHAN_COUNT)
			{
				return -1;
			}
			if (offset < 16)
			{
				if (value == NULL)
				{
					return -1;
				}
				if (*value == 0)
				{
					m->chan[channel].inputSelect = -1;
				}
				else
				{
					m->chan[channel].inputSelect = offset;
				}
			}
			else if (offset < 20)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].preSend[offset - 16] = *value;
			}
			else if (offset < 23)
			{
				if (value == NULL)
				{
					return -1;
				}
				if (*value == 0)
				{
					m->chan[channel].dynamics = -1;
				}
				else
				{
					m->chan[channel].dynamics = offset - 20;
				}
			}
			else if (offset < 27)
			{
				if (value == NULL)
				{
					return -1;
				}
				if (*value == 0)
				{
					m->chan[channel].filter = -1;
				}
				else
				{
					m->chan[channel].filter = offset - 23;
				}
			}
			else if (offset < 31)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].postSend[offset - 27] = *value;
			}
			else if (offset < 38)
			{
				if (value == NULL)
				{
					return -1;
				}
				if (*value == 0)
				{
					m->chan[channel].fxAlgo = -1;
				}
				else
				{
					m->chan[channel].fxAlgo = offset - 31;
				}
			}
			else if (offset < 55)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].p.opaque[offset - 38] = *value;
			}
			else if (offset == 55)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].mute = *value;
			}
			else if (offset == 56)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].solo = *value;
			}
			else if (offset == 57)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].boost = *value;
			}
			else if (offset < 74)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].outputSelect[offset - 58] = *value;
			}
			else if (offset < 78)
			{
				if (value == NULL)
				{
					return -1;
				}
				if (*value == 0)
				{
					m->chan[channel].stereoBus = -1;
				}
				else
				{
					m->chan[channel].stereoBus = offset - 74;
				}
			}
			else if (offset == 78)
			{
				if (value == NULL)
				{
					return -1;
				}
				m->chan[channel].p.clear.vol = *value;
			}
			else if (offset == 79)
			{
				if (text != NULL)
				{
					snprintf(m->chan[channel].scratch, sizeof(m->chan[channel].scratch), "%s", text);
				}
			}
			break;
	}
	return 0;
}

char *
getMixerMemory(mixerMem *m, int op, int param)
{
	static int listIndex = 0;
	static int listSong = 0; /* 0 = memories, 1 = songs */
	static char listName[32];

	bjSeedSlots();
	switch (op)
	{
		case MM_GETLIST:
		{
			int i, seen = 0;
			if (param != listSong)
			{
				listSong = param;
				listIndex = 0;
			}
			for (i = 0; i < bj_slotCount; i++)
			{
				const char *entry;
				if (param == 1)
				{
					/* Song list: unique song names. */
					int j, dup = 0;
					for (j = 0; j < i; j++)
					{
						if (strcmp(bj_slots[j].song, bj_slots[i].song) == 0)
						{
							dup = 1;
						}
					}
					if (dup)
					{
						continue;
					}
					entry = bj_slots[i].song;
				}
				else
				{
					if (strcmp(bj_slots[i].song, bj_songDir) != 0)
					{
						continue;
					}
					entry = bj_slots[i].name;
				}
				if (seen++ == listIndex)
				{
					listIndex++;
					snprintf(listName, sizeof(listName), "%s", entry);
					return listName;
				}
			}
			listIndex = 0; /* next call restarts the list */
			return 0;
		}
		default:
			if (param == 79 && m != NULL && op - 4 >= 0 && op - 4 < MAX_CHAN_COUNT)
			{
				return &m->chan[op - 4].scratch[0];
			}
	}
	return 0;
}

/* doLoadMixerMemory() from brightonMixerMemory.c: push the
 * loaded memory into the GUI device by device (callbacks update
 * the engine/processor and synth->mem.param). */
static int
bjDoLoadMixerMemory(guiSynth *synth)
{
	brightonEvent event;
	int channel, param;

	memset(&event, 0, sizeof(event));
	event.type = BRIGHTON_FLOAT;

	for (channel = 0; channel < 4; channel++)
	{
		event.value = bj_new->vbus[channel].clear.vol;
		brightonParamChange(synth->win, BUS_PANEL, 240 + channel * 3, &event);
		event.value = bj_new->vbus[channel].clear.left;
		brightonParamChange(synth->win, BUS_PANEL, 240 + channel * 3 + 1, &event);
		event.value = bj_new->vbus[channel].clear.right;
		brightonParamChange(synth->win, BUS_PANEL, 240 + channel * 3 + 2, &event);
	}

	for (channel = 0; channel < 8; channel++)
	{
		for (param = 0; param < 6; param++)
		{
			event.value = bj_new->bus[channel].b.opaque[param];
			brightonParamChange(synth->win, BUS_PANEL, channel * 30 + param, &event);
		}
		event.value = 1.01f;
		if (bj_new->bus[channel].b.clear.algorithm < 0)
		{
			brightonParamChange(synth->win, BUS_PANEL, channel * 30 + 6, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, BUS_PANEL, channel * 30 + 6, &event);
		}
		else
		{
			if (bj_new->bus[channel].b.clear.algorithm != bj_prev->bus[channel].b.clear.algorithm)
			{
				brightonParamChange(
					synth->win, BUS_PANEL, channel * 30 + 6 + bj_new->bus[channel].b.clear.algorithm, &event);
			}
		}
		for (param = 0; param < 16; param++)
		{
			event.value = bj_new->bus[channel].b.clear.outputSelect[param];
			brightonParamChange(synth->win, BUS_PANEL, channel * 30 + 14 + param, &event);
		}
	}

	for (channel = 0; channel < bj_new->chancount && channel < CHAN_COUNT; channel++)
	{
		if (bj_new->chan[channel].inputSelect >= 0)
		{
			if (bj_new->chan[channel].inputSelect != bj_prev->chan[channel].inputSelect)
			{
				event.value = 1.0f;
				brightonParamChange(synth->win, channel + 4, bj_new->chan[channel].inputSelect, &event);
			}
		}
		else
		{
			event.value = 1.0f;
			brightonParamChange(synth->win, channel + 4, 0, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, channel + 4, 0, &event);
		}
		for (param = 0; param < 4; param++)
		{
			event.value = bj_new->chan[channel].preSend[param];
			brightonParamChange(synth->win, channel + 4, 16 + param, &event);
		}
		if (bj_new->chan[channel].dynamics >= 0)
		{
			if (bj_new->chan[channel].dynamics != bj_prev->chan[channel].dynamics)
			{
				event.value = 1.01f;
				brightonParamChange(synth->win, channel + 4, 20 + bj_new->chan[channel].dynamics, &event);
			}
		}
		else
		{
			event.value = 1.01f;
			brightonParamChange(synth->win, channel + 4, 20, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, channel + 4, 20, &event);
		}
		if (bj_new->chan[channel].filter >= 0)
		{
			if (bj_new->chan[channel].filter != bj_prev->chan[channel].filter)
			{
				event.value = 1.01f;
				brightonParamChange(synth->win, channel + 4, 23 + bj_new->chan[channel].filter, &event);
			}
		}
		else
		{
			event.value = 1.01f;
			brightonParamChange(synth->win, channel + 4, 23, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, channel + 4, 23, &event);
		}
		for (param = 0; param < 4; param++)
		{
			event.value = bj_new->chan[channel].postSend[param];
			brightonParamChange(synth->win, channel + 4, 27 + param, &event);
		}
		if (bj_new->chan[channel].fxAlgo >= 0)
		{
			if (bj_new->chan[channel].fxAlgo != bj_prev->chan[channel].fxAlgo)
			{
				event.value = 1.01f;
				brightonParamChange(synth->win, channel + 4, 31 + bj_new->chan[channel].fxAlgo, &event);
			}
		}
		else
		{
			event.value = 1.01f;
			brightonParamChange(synth->win, channel + 4, 31, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, channel + 4, 31, &event);
		}
		for (param = 0; param < 17; param++)
		{
			event.value = bj_new->chan[channel].p.opaque[param];
			brightonParamChange(synth->win, channel + 4, 38 + param, &event);
		}
		event.value = bj_new->chan[channel].mute;
		brightonParamChange(synth->win, channel + 4, 55, &event);
		event.value = bj_new->chan[channel].solo;
		brightonParamChange(synth->win, channel + 4, 56, &event);
		event.value = bj_new->chan[channel].boost;
		brightonParamChange(synth->win, channel + 4, 57, &event);
		for (param = 0; param < 16; param++)
		{
			event.value = bj_new->chan[channel].outputSelect[param];
			brightonParamChange(synth->win, channel + 4, 58 + param, &event);
		}
		if (bj_new->chan[channel].stereoBus >= 0)
		{
			if (bj_new->chan[channel].stereoBus != bj_prev->chan[channel].stereoBus)
			{
				event.value = 1.01f;
				brightonParamChange(synth->win, channel + 4, 74 + bj_new->chan[channel].stereoBus, &event);
			}
		}
		else
		{
			event.value = 1.01f;
			brightonParamChange(synth->win, channel + 4, 74, &event);
			event.value = 0.0f;
			brightonParamChange(synth->win, channel + 4, 74, &event);
		}
		event.value = bj_new->chan[channel].p.clear.vol;
		brightonParamChange(synth->win, channel + 4, 78, &event);

		displayPanel(synth, bj_new->chan[channel].scratch, 0, channel + 4, 79);
		snprintf(((mixerMem *) synth->mem.param)->chan[channel].scratch,
			sizeof(((mixerMem *) synth->mem.param)->chan[channel].scratch), "%s", bj_new->chan[channel].scratch);
	}
	return 0;
}

int
loadMixerMemory(guiSynth *synth, char *name, int param)
{
	BjMemSlot *slot;

	bjSeedSlots();
	if (name == NULL)
	{
		return -1;
	}
	if (param == 1)
	{
		snprintf(bj_songDir, sizeof(bj_songDir), "%s", name);
		return 0;
	}
	if (param == 2)
	{
		/* Create song: register it by switching to it; the
		 * first save creates the slot (no directories). */
		if (strlen(name) != 0)
		{
			snprintf(bj_songDir, sizeof(bj_songDir), "%s", name);
		}
		return 0;
	}
	if (synth == NULL || synth->win == NULL || synth->mem.param == NULL || bj_new == NULL)
	{
		return -1;
	}
	if (strcmp(name, "revert") == 0)
	{
		mixerMem *t;
		memcpy(bj_new, bj_prev, sizeof(mixerMem));
		t = bj_prev;
		bj_prev = (mixerMem *) synth->mem.param;
		synth->mem.param = (float *) t;
		bjDoLoadMixerMemory(synth);
		return 0;
	}
	slot = bjFindSlot(bj_songDir, name, 0);
	if (slot == NULL)
	{
		return -1; /* empty / unknown memory */
	}
	memcpy(bj_new, slot->mem, sizeof(mixerMem));
	memcpy(bj_prev, synth->mem.param, sizeof(mixerMem));
	bjDoLoadMixerMemory(synth);
	return 0;
}

int
saveMixerMemory(guiSynth *synth, char *name)
{
	BjMemSlot *slot;

	bjSeedSlots();
	if (synth == NULL || synth->mem.param == NULL)
	{
		return -1;
	}
	if (name == NULL || strlen(name) == 0)
	{
		name = "no name";
	}
	slot = bjFindSlot(bj_songDir, name, 1);
	if (slot == NULL)
	{
		return -1;
	}
	memcpy(slot->mem, synth->mem.param, sizeof(mixerMem));
	snprintf(slot->mem->name, sizeof(slot->mem->name), "%s", name);
	slot->dirty = 1;
	snprintf(synth->mem.algo, sizeof(synth->mem.algo), "mixer");
	snprintf(synth->mem.name, sizeof(synth->mem.name), "%s", name);
	return 0;
}

int
mixerMemory(guiSynth *synth, int op, int subop, int param, void *value)
{
	switch (op)
	{
		case MM_SAVE:
			return saveMixerMemory(synth, value);
		case MM_LOAD:
			return loadMixerMemory(synth, value, param);
		case MM_INIT:
			return 0;
		case MM_SET:
			return setMixerMemory((mixerMem *) synth->mem.param, subop, param, value, NULL);
		case MM_GET:
			/* Finished: mixCallback() calls MM_GET for
			 * bus/stereo-bus devices meaning "store
			 * this value"; Bristol has no MM_GET case
			 * (commented out) so bus values were never
			 * saved. Implement the intended set. */
			return setMixerMemory((mixerMem *) synth->mem.param, subop, param, value, NULL);
	}
	return 0;
}

/* Host-state persistence of user memories (dirty slots only;
 * factory slots re-seed from MixerFactory.h). */
int
bjMixerMemExportSize(void)
{
	int i, count = 0;
	bjSeedSlots();
	for (i = 0; i < bj_slotCount; i++)
	{
		if (bj_slots[i].dirty)
		{
			count++;
		}
	}
	return (int) sizeof(int) + count * (32 + 32 + (int) sizeof(mixerMem));
}

void
bjMixerMemExport(unsigned char *dst)
{
	int i, count = 0;
	unsigned char *p = dst + sizeof(int);
	bjSeedSlots();
	for (i = 0; i < bj_slotCount; i++)
	{
		if (!bj_slots[i].dirty)
		{
			continue;
		}
		memcpy(p, bj_slots[i].song, 32);
		p += 32;
		memcpy(p, bj_slots[i].name, 32);
		p += 32;
		memcpy(p, bj_slots[i].mem, sizeof(mixerMem));
		p += sizeof(mixerMem);
		count++;
	}
	memcpy(dst, &count, sizeof(int));
}

int
bjMixerMemImport(const unsigned char *src, int size)
{
	int i, count;
	const unsigned char *p = src + sizeof(int);
	bjSeedSlots();
	if (src == NULL || size < (int) sizeof(int))
	{
		return -1;
	}
	memcpy(&count, src, sizeof(int));
	if (count < 0 || count > BJ_MAX_MEMS)
	{
		return -1;
	}
	if (size < (int) sizeof(int) + count * (32 + 32 + (int) sizeof(mixerMem)))
	{
		return -1;
	}
	for (i = 0; i < count; i++)
	{
		char song[33], name[33];
		BjMemSlot *slot;
		memcpy(song, p, 32);
		song[32] = 0;
		p += 32;
		memcpy(name, p, 32);
		name[32] = 0;
		p += 32;
		slot = bjFindSlot(song, name, 1);
		if (slot != NULL)
		{
			memcpy(slot->mem, p, sizeof(mixerMem));
			slot->dirty = 1;
		}
		p += sizeof(mixerMem);
	}
	return 0;
}

void
bjMemorySeedFromCurrent(void)
{
	/* Factory memories are seeded by bjSeedSlots(); the
	 * editor's post-sync call must not overwrite them. */
	bjSeedSlots();
}

/* Function-panel wrapper: master gain (index 0) never reaches
 * the menu code's operator switch in Bristol; forward it to
 * the processor, pass everything else to the verbatim menu. */
extern int mixMenuFunctionOp(guiSynth *, int, int, int, float);
int
functionOp(guiSynth *synth, int panel, int index, int operator_, float value)
{
	if (index == 0)
	{
		if (bj_midi_fn)
		{
			int iv = (int) (value * 16383.0f);
			if (iv < 0)
			{
				iv = 0;
			}
			if (iv > 16383)
			{
				iv = 16383;
			}
			bj_midi_fn(0x1003, 0, iv);
		}
		return 0;
	}
	return mixMenuFunctionOp(synth, panel, index, operator_, value);
}

/* Real Brighton keyboard/mod tables + keyCallback/modCallback,
 * included the same way brighton.c includes them. */
#include "brightonKeyboards.h"
#include "brightonVImages.h"

/* Direct save/load for tests/host: same paths the menu uses. */
int
bjMixerSaveMemory(const char *name)
{
	return saveMixerMemory(&bj_synth, (char *) name);
}
int
bjMixerLoadMemory(const char *name)
{
	return loadMixerMemory(&bj_synth, (char *) name, 0);
}
