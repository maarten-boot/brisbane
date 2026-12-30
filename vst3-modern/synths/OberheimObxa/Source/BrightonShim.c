/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonShim.c — Bristol GUI application layer shim.
 *
 * brightonOBXa.c (compiled verbatim) talks to the Bristol engine
 * through the guiSynth/guimain app layer that brighton.c +
 * brightonRoutines.c provide in the standalone GUI. This file
 * provides that same layer for the plugin: one guiSynth (plus
 * its second layer), findSynth/displayText with brightonRoutines
 * semantics, memory load/save backed by in-process slots
 * persisted through host state, and bristolMidiSendMsg()
 * forwarding to the JUCE processor instead of a socket.
 *
 * OB-Xa memories are non-standard (obxaLoadMemory/
 * obxaSaveMemory in the panel file): loadMemory() loads layer A,
 * then the panel opens the .mem file itself and reads the
 * second-layer param image at offset DEVICE_COUNT floats (320).
 * To keep that verbatim code working, the shim materializes the
 * slot as a real Bristol .mem file in a temp directory (header
 * + layer A + pad to 320 + second layer) before loadMemory
 * returns, and saveMemory creates the file so the panel's
 * second-layer write lands in it; bjMemorySync() folds saved
 * files back into the slots. Sequencer memories work the same
 * way in-process: loadSequence/saveSequence/fillSequencer keep
 * brightonRoutines.c semantics, with per-slot patterns stored
 * in the shim and persisted through host state.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define bj_mkdir(p) _mkdir(p)
#else
#define bj_mkdir(p) mkdir(p, 0777)
#endif

#include "brighton.h"
#include "brightoninternals.h"
#include "brightonMini.h"
#include "brightonKeys.h"
#include "BrightonBridge.h"
#include "bj_memory.h"

guimain global;
extern brightonApp obxaApp;
static guiSynth bj_synth;
static BjMidiFn bj_midi_fn = 0;

void
bjSetMidiCallback(BjMidiFn fn)
{
	bj_midi_fn = fn;
}

/* Root for materialized Bristol memory files.
 * Brisbane P3.4 (Spec S-V5): on Linux/BSD $XDG_CACHE_HOME/brisbane (absolute
 * only) or ~/.cache/brisbane, on macOS ~/Library/Caches/brisbane, as
 * common/BjPaths.h does for the bitmaps; Windows keeps %TEMP% as delivered.
 * Was $TMPDIR or /tmp: a fixed name in a shared directory. */
static char bj_root[512];
static const char *
bjRoot(void)
{
	const char *tmp;
	if (bj_root[0])
	{
		return bj_root;
	}
#ifdef _WIN32
	tmp = getenv("TMPDIR");
	if (!tmp || !tmp[0])
	{
		tmp = getenv("TEMP");
	}
	if (!tmp || !tmp[0])
	{
		tmp = getenv("TMP");
	}
	if (!tmp || !tmp[0])
	{
		tmp = ".";
	}
	snprintf(bj_root, sizeof(bj_root), "%s/bristol-oberheim-ob-xa-memory", tmp);
#else
	{
		char base[400];
		const char *xdg = getenv("XDG_CACHE_HOME");
		const char *home = getenv("HOME");
#ifdef __APPLE__
		xdg = 0;
#endif
		if (xdg && xdg[0] == '/')
		{
			snprintf(base, sizeof(base), "%s", xdg);
		}
		else if (home && home[0] == '/')
		{
#ifdef __APPLE__
			snprintf(base, sizeof(base), "%s/Library/Caches", home);
#else
			snprintf(base, sizeof(base), "%s/.cache", home);
#endif
		}
		else
		{
			snprintf(base, sizeof(base), "/tmp"); /* no HOME: last resort */
		}
		bj_mkdir(base);
		strncat(base, "/brisbane", sizeof(base) - strlen(base) - 1);
		bj_mkdir(base);
		snprintf(bj_root, sizeof(bj_root), "%s/bristol-oberheim-ob-xa-memory", base);
	}
#endif
	return bj_root;
}

char *
getBristolCache(char *name)
{
	(void) name;
	return (char *) bjRoot();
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
	global.home = (char *) bjRoot();
	/* OPERATIONAL is set by obxaConfigure() itself. voices =
	 * BRISTOL_VOICECOUNT makes obxaInit() set up 10 voices on
	 * layer A / 5 on layer B, exactly as in Bristol. */
	bj_synth.flags = 0;
	bj_synth.sid = 0;
	bj_synth.sid2 = 0;
	bj_synth.midichannel = 0;
	bj_synth.voices = BRISTOL_VOICECOUNT;
	bj_synth.transpose = 36;
	bj_synth.velocity = 100;
	strcpy(bj_synth.name, "obxa");
	bj_synth.resources = &obxaApp; /* obxaInit prints resources->name */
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
	/* No socket. obxaInit() connects twice, layer A first then
	 * layer B; hand out the libtest sids (5 and 10) so the chan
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
	return bj_synth.mem.param[70] != 0.0f ? 1 : 0;
}

float
bjMemParam(int index)
{
	if (bj_synth.mem.param == 0 || index < 0 || index >= 160)
	{
		return -1.0f;
	}
	return bj_synth.mem.param[index];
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
/* Memory slots (see header comment). Slot image: [0..44] layer A
 * devices, [45..124] second-layer param image param[80..159]. */
static float bj_mem_slots[BJ_MEMORY_SLOTS][BJ_MEMORY_ACTIVE];
static unsigned char bj_mem_occupied[BJ_MEMORY_SLOTS];

/* Bristol factory memories decoded verbatim from memory/obxa/
 * obxa<slot>.mem (72-byte header, algo "obxa" in every file so
 * Bristol's algo check accepts all 13; layer A 45 floats at
 * offset 72, second layer 80 floats at offset 320). Short files
 * (obxa1/18 have no second layer, obxa0/2/10/12/13/31 truncated)
 * zero-fill the missing tail: Bristol's read() would leave the
 * previous param values there, seeded deterministically as 0.
 * Damaged raw PW values are seeded as-is. Panel programmer
 * addresses bank*10+location (11-18, 21-28, ... 88); startup
 * loads slot 11. Seeded only when no slot is occupied. */
static const struct
{
	int slot;
	float param[BJ_MEMORY_ACTIVE];
} bj_factory[] = {
	{0,
		{0.17961014807224274f, 0.0f, 0.5f, 1.0f, 0.9989407658576965f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.5843334794044495f, 0.5731787085533142f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.18504436314105988f, 0.8302738070487976f,
			0.14063939452171326f, 0.4794188141822815f, 0.4741901457309723f, 0.47130322456359863f, 0.2142857164144516f,
			1.0f, 0.1991630494594574f, 1.0f, 0.196156844496727f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f,
			0.9731309413909912f, 0.961877703666687f, 0.9791917204856873f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.9698241949081421f, 0.3772704601287842f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
			0.9909645318984985f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.8144110441207886f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{1,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6170473098754883f,
			0.6428571343421936f, 0.5811427235603333f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5973036885261536f,
			0.6033333539962769f, 0.7013807892799377f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{10,
		{0.17961014807224274f, 0.0f, 1.0f, 0.2376265972852707f, 0.7978224754333496f, 0.950644314289093f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.19298464059829712f, 0.8302738070487976f, 0.7244760394096375f,
			1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.10146769136190414f, 0.7857142686843872f, 0.32123830914497375f, 0.0f,
			1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.18504436314105988f, 0.8302738070487976f, 0.14063939452171326f, 0.0f,
			0.8134799003601074f, 0.9285714030265808f, 0.1599913388490677f, 0.0f, 0.0f, 0.0f, 0.8170343041419983f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{11,
		{0.41566649079322815f, 0.0f, 0.5371091365814209f, 0.32710373401641846f, 1.0f, 0.0f, 0.0f, 0.12995222210884094f,
			1.0f, 0.0f, 0.0f, 0.3983955979347229f, 1.0f, 1.0f, 1.0f, 142253584.0f, 7.999999523162842f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.0f, 1.0f, 0.0f, 0.2853337526321411f, 0.8840119242668152f, 0.8994846343994141f, 1.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 0.674628496170044f, 0.08791882544755936f, 0.6143726110458374f, 0.0f, 0.6428571343421936f,
			0.44147634506225586f, 0.15864898264408112f, 0.6428571343421936f, 0.0f, 0.0f, 0.6069526076316833f,
			0.5431991815567017f, 0.0f, 0.0f, 0.5190762281417847f, 0.6342021822929382f, 1.0f, 0.0f, 0.0f,
			0.037606656551361084f, 1.0f, 1.0f, 10363.0f, 0.3856273889541626f, 1.0f, 1.0f, 0.0f, 15482.0f,
			0.9999999403953552f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.3182070553302765f, 0.8083333969116211f,
			0.9716521501541138f, 1.0f, 0.0f, 0.13314296305179596f, 0.2588452100753784f, 0.0f, 0.0f,
			0.24009555578231812f, 0.11598807573318481f, 0.5736463069915771f, 0.0f, 0.19779546558856964f,
			0.4239286184310913f, 0.2369048148393631f, 0.7013807892799377f, 0.0f, 0.0f, 0.3829527199268341f, 0.5f,
			0.7857142686843872f, 1.0f, 1.0f, 0.039125360548496246f, 0.0f, 0.47058820724487305f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 1.0f, 169777024.0f, 0.0f, 0.0f, 1.0f, 3881.0f, 253641600.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{12,
		{0.0f, 0.0f, 0.5f, 0.10051538795232773f, 1.0f, 0.0f, 0.0f, 0.8408064246177673f, 0.0f, 1.0f, 0.0f,
			0.556032121181488f, 1.0f, 0.0f, 2.0f, 227445184.0f, 31.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			0.11598807573318481f, 0.10146769136190414f, 0.5585236549377441f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.11598807573318481f, 0.7857142686843872f, 0.6958706378936768f, 0.2416369765996933f, 0.0f,
			0.8549250960350037f, 0.8269670605659485f, 0.2142857164144516f, 0.8700478076934814f, 1.0f, 0.0f,
			0.4457056224346161f, 0.54881352186203f, 1.0f, 0.0f, 0.2142857164144516f, 1.0f, 0.0f, 2.0f, 192958976.0f,
			31.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.11598807573318481f, 0.10146769136190414f,
			0.5585236549377441f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.11598807573318481f, 0.7857142686843872f,
			0.6958706378936768f, 0.2416369765996933f, 0.0f, 0.8549250960350037f, 0.8269670605659485f,
			0.2142857164144516f, 0.8509715795516968f, 1.0f, 0.0f, 0.5794187188148499f, 0.5300391316413879f,
			0.1884758621454239f, 1.0f, 0.0f, 0.08791882544755936f, 0.5f, 0.38235294818878174f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 8191.0f, 8191.0f, 0.0f, 4.01222946e-34f, 1.76563607e-43f, 0.0f,
			0.0f, 0.0f, 4.01222946e-34f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{13,
		{0.00054931640625f, 0.0f, 0.5f, 0.10051538795232773f, 1.0f, 0.0f, 0.0f, 0.8408064246177673f, 0.0f, 1.0f, 0.0f,
			0.556032121181488f, 1.0f, 0.0f, 2.0f, 13883.0f, 31.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
			0.11598807573318481f, 0.10146769136190414f, 0.5585236549377441f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.11598807573318481f, 0.7857142686843872f, 0.6958706378936768f, 0.2416369765996933f, 0.0018310546875f,
			0.8549250960350037f, 0.8269670605659485f, 0.2142857164144516f, 0.8700478076934814f, 1.0f, 0.0f,
			0.4457056224346161f, 0.54881352186203f, 1.0f, 0.0f, 0.2142857164144516f, 1.0f, 0.0f, 2.0f, 192958976.0f,
			31.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.11598807573318481f, 0.10146769136190414f,
			0.5585236549377441f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.11598807573318481f, 0.7857142686843872f,
			0.6958706378936768f, 0.2416369765996933f, 0.00115966796875f, 0.8549250960350037f, 0.8269670605659485f,
			0.2142857164144516f, 0.8509715795516968f, 1.0f, 0.0f, 0.5794187188148499f, 0.5300391316413879f,
			0.1884758621454239f, 1.0f, 1.0f, 0.39304739236831665f, 0.5f, 0.29411762952804565f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 8191.0f, 8191.0f, 0.0f, 4.01222946e-34f, 1.76563607e-43f, 0.0f,
			0.0f, 0.0f, 4.01222946e-34f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{14,
		{0.0f, 0.0f, 0.589119017124176f, 0.48272910714149475f, 1.0f, 0.0f, 0.0f, 0.04626372456550598f, 1.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f, 10954.0f, 19.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.7857142686843872f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.4809238016605377f, 0.2142857164144516f,
			0.9543812870979309f, 0.0f, 0.3772704601287842f, 0.44147634506225586f, 0.09155616164207458f,
			0.7857142686843872f, 0.0f, 0.0f, 0.5652573108673096f, 0.5f, 0.03125f, 0.0f, 0.4394993484020233f,
			0.28793203830718994f, 1.0f, 0.0f, 0.0f, 0.04754342883825302f, 1.0f, 1.0f, 1.0f, 0.5397740006446838f, 1.0f,
			1.0f, 1.0f, 4186.0f, 12.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.2142857164144516f,
			0.7857142686843872f, 0.7350940108299255f, 1.0f, 0.0f, 0.13314296305179596f, 0.9364748001098633f, 0.0f, 0.0f,
			0.24009555578231812f, 0.27280935645103455f, 0.5736463069915771f, 0.0f, 0.34987106919288635f,
			0.4239286184310913f, 0.1382143199443817f, 0.8387277722358704f, 0.0f, 0.0f, 0.4091731309890747f,
			0.5605539083480835f, 0.3345237672328949f, 0.0f, 1.0f, 0.9665908813476562f, 0.5f, 0.5588235259056091f, 0.0f,
			0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 3739.0f, 169777024.0f, 0.0f, 0.0f, 1.0f, 8191.0f, 68579240.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{18,
		{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{2,
		{0.17961014807224274f, 0.0f, 0.5f, 1.0f, 0.9989407658576965f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.5843334794044495f, 0.5731787085533142f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f,
			0.2142857164144516f, 0.24605707824230194f, 0.23155660927295685f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.18504436314105988f, 0.8302738070487976f, 0.14063939452171326f, 0.4794188141822815f,
			0.4741901457309723f, 0.47130322456359863f, 0.2142857164144516f, 1.0f, 0.1991630494594574f, 1.0f,
			0.196156844496727f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.9731309413909912f, 0.961877703666687f,
			0.9791917204856873f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.9698241949081421f, 0.3772704601287842f, 1.0f,
			0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.9909645318984985f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
			0.0f, 1.0f, 0.8144110441207886f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{21,
		{0.0f, 0.0f, 0.5371091365814209f, 0.5359045267105103f, 1.0f, 0.0f, 0.0f, 0.2272559255361557f, 1.0f, 0.0f, 0.0f,
			0.6841098666191101f, 1.0f, 1.0f, 1.0f, 99592256.0f, 7.999999523162842f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.18652011454105377f, 0.7300775647163391f, 0.8994846343994141f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.987095057964325f, 0.08791882544755936f, 0.6143726110458374f, 0.0f, 0.6428571343421936f,
			0.44147634506225586f, 0.15864898264408112f, 0.6958706378936768f, 0.0f, 0.0f, 0.6069526076316833f,
			0.5431991815567017f, 0.0f, 0.0f, 0.5190762281417847f, 0.0f, 1.0f, 0.0f, 1.0f, 0.2142857164144516f, 1.0f,
			1.0f, 10363.0f, 19.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.9999999403953552f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
			0.0f, 0.3182070553302765f, 0.7364314198493958f, 0.9716521501541138f, 1.0f, 0.0f, 0.13314296305179596f,
			0.2588452100753784f, 0.0f, 0.0f, 0.24009555578231812f, 0.0f, 0.5736463069915771f, 0.0f,
			0.19779546558856964f, 0.4239286184310913f, 0.2369048148393631f, 0.7013807892799377f, 0.0f, 0.0f,
			0.3829527199268341f, 0.5f, 0.1884758621454239f, 1.0f, 1.0f, 0.9406796097755432f, 0.0f, 1.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 0.0f, 3739.0f, 169777024.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{24,
		{0.0f, 0.0f, 0.589119017124176f, 0.48272910714149475f, 1.0f, 0.0f, 0.0f, 0.04626372456550598f, 1.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f, 10954.0f, 19.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.7857142686843872f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.4809238016605377f, 0.19779546558856964f,
			0.9543812870979309f, 0.0f, 0.6428571343421936f, 0.26490601897239685f, 0.09155616164207458f,
			0.7857142686843872f, 0.0f, 0.0f, 0.5652573108673096f, 0.5f, 0.03125f, 0.0f, 0.4394993484020233f,
			0.28793203830718994f, 1.0f, 0.0f, 0.0f, 0.04754342883825302f, 1.0f, 1.0f, 1.0f, 0.7857142686843872f, 1.0f,
			1.0f, 1.0f, 4186.0f, 12.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0999130979180336f,
			0.8575233817100525f, 0.0f, 1.0f, 0.0f, 0.13314296305179596f, 0.9364748001098633f, 0.0f, 0.6428571343421936f,
			0.24009555578231812f, 0.11598807573318481f, 0.5736463069915771f, 0.0f, 0.0f, 0.27280935645103455f,
			0.1382143199443817f, 0.8387277722358704f, 0.0f, 0.0f, 0.4091731309890747f, 0.5605539083480835f,
			0.18652011454105377f, 0.0f, 1.0f, 0.20032157003879547f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			3739.0f, 169777024.0f, 0.0f, 0.0f, 1.0f, 8191.0f, 12872.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{31,
		{0.0f, 0.0f, 0.5f, 0.7204570174217224f, 1.0f, 0.0f, 0.0f, 0.1474999636411667f, 0.0f, 1.0f, 0.0f,
			0.7411547899246216f, 1.0f, 0.0f, 2.0f, -2147483648.0f, 13.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f,
			0.11598807573318481f, 0.6428571343421936f, 0.5585236549377441f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
			0.651246190071106f, 0.15576206147670746f, 0.2416369765996933f, 0.0f, 0.32123830914497375f,
			0.43656155467033386f, 0.2142857164144516f, 0.5f, 1.0f, 0.0f, 0.4457056224346161f, 0.5f, 0.0f, 0.0f,
			0.1474999636411667f, 0.0f, 1.0f, 0.0f, 0.2142857164144516f, 1.0f, 0.0f, 4.0f, -2147483648.0f, 12.0f, 0.0f,
			1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.8549250960350037f, 0.8817664384841919f, 1.0f, 1.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.2142857164144516f, 0.15576206147670746f, 0.2416369765996933f, 0.0f, 0.2903571128845215f,
			0.1697262078523636f, 0.041389454156160355f, 0.9543812870979309f, 0.0f, 0.0f, 0.4457056224346161f, 0.5f,
			0.0f, 0.23529410362243652f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 11913.0f, 0.0f, 0.0f, 0.0f, 4.01222946e-34f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
	{88,
		{0.4567396938800812f, 0.0f, 0.5371091365814209f, 0.25405970215797424f, 1.0f, 0.0f, 0.0f, 0.41566649079322815f,
			0.0f, 0.0f, 0.0f, 0.2369048148393631f, 1.0f, 1.0f, 2.0f, 11913.0f, 1.9999998807907104f, 0.0f, 1.0f, 1.0f,
			1.0f, 1.0f, 1.0f, 0.0f, 0.10146769136190414f, 0.8216188549995422f, 0.15084728598594666f, 1.0f, 0.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 0.05388082563877106f, 0.08791882544755936f, 0.6143726110458374f, 0.0f,
			0.19779546558856964f, 0.44147634506225586f, 0.15864898264408112f, 0.6428571343421936f, 0.0f, 0.0f,
			0.6069526076316833f, 0.5431991815567017f, 0.0f, 0.0f, 0.5190762281417847f, 0.6342021822929382f, 1.0f, 0.0f,
			0.0f, 0.037606656551361084f, 1.0f, 1.0f, 10363.0f, 0.3856273889541626f, 1.0f, 1.0f, 0.0f, 15482.0f,
			0.9999999403953552f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.3182070553302765f, 0.8083333969116211f,
			0.9716521501541138f, 1.0f, 0.0f, 0.13314296305179596f, 0.2588452100753784f, 0.0f, 0.0f,
			0.24009555578231812f, 0.11598807573318481f, 0.5736463069915771f, 0.0f, 0.19779546558856964f,
			0.4239286184310913f, 0.2369048148393631f, 0.7013807892799377f, 0.0f, 0.0f, 0.3829527199268341f, 0.5f,
			0.33303287625312805f, 0.0f, 1.0f, 0.8651329874992371f, 0.0f, 0.3235294222831726f, 0.0f, 0.0f, 1.0f, 1.0f,
			1.0f, 0.0f, 0.0f, 169777024.0f, 0.0f, 0.0f, 1.0f, 3881.0f, 253641600.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
};

static void
bjMemorySeed(void)
{
	int i;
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
}

void
bjMemorySeedFromCurrent(void)
{
}

static void
bjSlotPath(int location, char *path, size_t size)
{
	snprintf(path, size, "%s/memory/obxa/obxa%i.mem", bjRoot(), location);
}

static void
bjEnsureDirs(void)
{
	char path[640];
	snprintf(path, sizeof(path), "%s", bjRoot());
	bj_mkdir(path);
	snprintf(path, sizeof(path), "%s/memory", bjRoot());
	bj_mkdir(path);
	snprintf(path, sizeof(path), "%s/memory/obxa", bjRoot());
	bj_mkdir(path);
}

/* Write the slot as a Bristol .mem file for the panel's own
 * second-layer file I/O. */
static void
bjMaterialize(int location)
{
	char path[640];
	FILE *fd;
	unsigned char header[72];
	static const float pad[17] = {0};
	bjEnsureDirs();
	bjSlotPath(location, path, sizeof(path));
	fd = fopen(path, "wb");
	if (!fd)
	{
		return;
	}
	memset(header, 0, sizeof(header));
	strcpy((char *) header, "obxa");
	strcpy((char *) header + 32, "no name");
	header[64] = 71; /* count */
	header[68] = 45; /* active */
	fwrite(header, 1, 72, fd);
	fwrite(bj_mem_slots[location], sizeof(float), 45, fd);
	fwrite(pad, sizeof(float), 17, fd); /* 252 -> 320 */
	fwrite(bj_mem_slots[location] + 45, sizeof(float), 80, fd);
	fclose(fd);
}

/* Fold panel-saved .mem files back into the slots. */
void
bjMemorySync(void)
{
	int i;
	for (i = 0; i < BJ_MEMORY_SLOTS; i++)
	{
		char path[640];
		FILE *fd;
		if (!bj_mem_occupied[i])
		{
			continue;
		}
		bjSlotPath(i, path, sizeof(path));
		fd = fopen(path, "rb");
		if (!fd)
		{
			continue;
		}
		if (fseek(fd, 72, SEEK_SET) == 0)
		{
			(void) fread(bj_mem_slots[i], sizeof(float), 45, fd);
		}
		if (fseek(fd, 320, SEEK_SET) == 0)
		{
			(void) fread(bj_mem_slots[i] + 45, sizeof(float), 80, fd);
		}
		fclose(fd);
	}
}

void
bjMemoryExport(float *slots, unsigned char *occupied)
{
	bjMemorySync();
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
	bjMemorySeed();
	bjMemorySync();
	synth->lmem = synth->cmem;
	synth->cmem = location;
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEMORY_SLOTS)
	{
		return -1;
	}
	if (!bj_mem_occupied[location])
	{
		return -1; /* FRE, as Bristol */
	}
	if (flags & BRISTOL_STAT)
	{
		return 0;
	}
	count = active < 45 ? active : 45;
	memcpy(synth->mem.param, bj_mem_slots[location], count * sizeof(float));
	bjMemoryNoteLoad(location); /* G45: the preset box follows the panel */
	/* Materialize so obxaLoadMemory's own second-layer read
	 * finds the file Bristol would have on disk. */
	bjMaterialize(location);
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
	bjMemorySeed();
	bjMemorySync();
	location += synth->mbi;
	if (location < 0 || location >= BJ_MEMORY_SLOTS)
	{
		return -1;
	}
	count = synth->mem.active;
	if (count <= 0 || count > 45)
	{
		count = 45;
	}
	memcpy(bj_mem_slots[location], synth->mem.param, count * sizeof(float));
	bj_mem_occupied[location] = 1;
	/* Create the file; obxaSaveMemory then writes the second
	 * layer into it at offset 320 (folded back by bjMemorySync). */
	bjMaterialize(location);
	return 0;
}

/* ------------------------------------------------------------------ */
/* Sequencer/chord memories (brightonRoutines.c semantics).
 * Per-slot patterns stored in-process; factory .seq files for
 * slots 0 and 11 decoded verbatim (obxa11.seq is all zero,
 * obxa0.seq s_max 4 sequence 48,2,3,5 c_count 2 chord 0,0). */
#define BJ_SEQ_SLOTS  64
#define BJ_SEQ_FLOATS 270
static struct
{
	int slot;
	float param[BJ_SEQ_FLOATS];
} bj_seq_store[BJ_SEQ_SLOTS];
static int bj_seq_count = 0;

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

int
loadSequence(memory *seq, char *algo, int location, int flags)
{
	int i;
	(void) algo;
	(void) flags;
	bjSeqAlloc(seq);
	for (i = 0; i < bj_seq_count; i++)
	{
		if (bj_seq_store[i].slot == location)
		{
			memcpy(seq->param, bj_seq_store[i].param, BJ_SEQ_FLOATS * sizeof(float));
			return 0;
		}
	}
	if (location == 0)
	{
		arpeggiatorMemory *m = (arpeggiatorMemory *) seq->param;
		memset(m, 0, sizeof(*m));
		m->s_max = 4;
		m->c_count = 2;
		m->s_dif = 50;
		m->c_dif = 50;
		m->sequence[0] = 48;
		m->sequence[1] = 2;
		m->sequence[2] = 3;
		m->sequence[3] = 5;
		m->chord[0] = 0;
		m->chord[1] = 0;
		return 0;
	}
	if (location == 11)
	{
		memset(seq->param, 0, sizeof(arpeggiatorMemory));
		return 0;
	}
	return -1; /* param keeps previous contents, as Bristol */
}

int
saveSequence(guiSynth *synth, char *algo, int location, int flags)
{
	int i;
	(void) algo;
	(void) flags;
	if (synth->seq1.param == NULL)
	{
		return -1;
	}
	for (i = 0; i < bj_seq_count; i++)
	{
		if (bj_seq_store[i].slot == location)
		{
			memcpy(bj_seq_store[i].param, synth->seq1.param, BJ_SEQ_FLOATS * sizeof(float));
			return 0;
		}
	}
	if (bj_seq_count < BJ_SEQ_SLOTS)
	{
		bj_seq_store[bj_seq_count].slot = location;
		memcpy(bj_seq_store[bj_seq_count].param, synth->seq1.param, BJ_SEQ_FLOATS * sizeof(float));
		bj_seq_count++;
	}
	return 0;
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

/* seqInsert/chordInsert: same implementation as Bristol's
 * (brightonBitOne.c, linked into the standalone GUI). */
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
 * save writes what was actually learned. Offsets are stored in
 * GUI form (first entry 0), which fillSequencer sends back
 * verbatim. Declared in PluginProcessor.cpp. */
void
bjSeqSetPattern(const int *seq, int seqCount, const int *chord, int chordCount)
{
	arpeggiatorMemory *m;
	int i;
	bjSeqAlloc(&bj_synth.seq1);
	m = (arpeggiatorMemory *) bj_synth.seq1.param;
	if (seqCount > BRISTOL_SEQ_MAX)
	{
		seqCount = BRISTOL_SEQ_MAX;
	}
	if (chordCount > BRISTOL_CHORD_MAX)
	{
		chordCount = BRISTOL_CHORD_MAX;
	}
	m->s_max = (float) seqCount;
	m->s_dif = 0;
	for (i = 0; i < seqCount; i++)
	{
		m->sequence[i] = (float) seq[i];
	}
	m->c_count = (float) chordCount;
	m->c_dif = 0;
	for (i = 0; i < chordCount; i++)
	{
		m->chord[i] = (float) chord[i];
	}
}

/* Sparse seq-store persistence for host state: flat buffer of
 * BJ_SEQ_SLOTS entries (slot int + 270 floats), count returned. */
int
bjSeqExport(float *out)
{
	int i;
	for (i = 0; i < bj_seq_count; i++)
	{
		out[i * (BJ_SEQ_FLOATS + 1)] = (float) bj_seq_store[i].slot;
		memcpy(out + i * (BJ_SEQ_FLOATS + 1) + 1, bj_seq_store[i].param, BJ_SEQ_FLOATS * sizeof(float));
	}
	return bj_seq_count;
}

void
bjSeqImport(const float *in, int count)
{
	int i;
	if (count > BJ_SEQ_SLOTS)
	{
		count = BJ_SEQ_SLOTS;
	}
	bj_seq_count = count;
	for (i = 0; i < count; i++)
	{
		bj_seq_store[i].slot = (int) in[i * (BJ_SEQ_FLOATS + 1)];
		memcpy(bj_seq_store[i].param, in + i * (BJ_SEQ_FLOATS + 1) + 1, BJ_SEQ_FLOATS * sizeof(float));
	}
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

/* P4.7 presets (Brisbane, BjPresets.h) */
void
bjMemoryEnsureSeeded(void)
{
	bjMemorySeed();
}

/* The panel's Load button (brightonOBXa.c obxaMemory c 16 at
 * dispatch[MEM_START = 50]): obxaLoadMemory of bank * 10 + location
 * loads both layers, the mode, the four PWs and the mods. */
int
bjMemoryLoadViaPanel(int slot)
{
	int loc = slot - bj_synth.mbi;
	dispatcher *d;
	if (bj_synth.win == 0 || bj_synth.mem.param == 0 || bj_synth.dispatch == 0)
	{
		return -1;
	}
	bjMemorySeed();
	bjMemorySync();
	if (loc < 0 || slot >= BJ_MEMORY_SLOTS || !bj_mem_occupied[slot])
	{
		return -1;
	}
	bj_synth.bank = loc / 10;
	bj_synth.location = loc % 10;
	d = &bj_synth.dispatch[50];
	if (d->routine == 0)
	{
		return -1;
	}
	d->routine(&bj_synth, global.controlfd, bj_synth.midichannel, d->controller, d->operator, 1);
	return 0;
}

/* Brisbane P4.7 presets (BjPresets.h): slot index -> device as
 * obxaLoadMemory sets it: [0..44] layer A main panel 0, [45..89]
 * layer B (pseudo panel 10: the main panel with LAYER_SWITCH 1),
 * [90..103] mods panel 2 except the wheels 4 and 5; mode, split and
 * the PWs ([104..109]) go through brisbanePresetExtra. */
int
bjMemoryDeviceOf(int index, float value, int *panel, int *device)
{
	(void) value;
	if (index >= 0 && index < 45)
	{
		*panel = 0;
		*device = index;
	}
	else if (index >= 45 && index < 90)
	{
		*panel = 10;
		*device = index - 45;
	}
	else if (index >= 90 && index < 104 && index != 94 && index != 95)
	{
		*panel = 2;
		*device = index - 90;
	}
	else
	{
		return 0;
	}
	return 1;
}

/* Simple view On/Off (S-V21): a two-state button in Bristol's panel table */
#include "bj_controls.h" /* bjAppIsSwitch */
int
bjDeviceIsSwitch(int panel, int device)
{
	return bjAppIsSwitch(&obxaApp, panel, device);
}
