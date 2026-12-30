/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonTrilogy.c panel +
 * brightonStratus.c shared init/dispatch, compiled verbatim) and
 * the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (900x385,
 * the trilogyApp window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: TRILOGY (87 devices, 70
 * active), Keyboard, Mods (ADSR sliders + shade button +
 * joystick), Options (19, under the trilogyshade cover), Logo,
 * Edge x2. Device changes leave Brighton through
 * bristolMidiSendMsg(controller, operator, value) with the
 * brightonStratus.c dispatch table; the shim also diffs
 * synth->mem.param for devices 0..69 after every
 * mouse/device/pump call and forwards changes as controller
 * 0x1002, operator = device index, value = mem.param*1000000
 * (bjPollMemParams, platform layer only), because several
 * routines send derived values easier taken raw from mem.param.
 * Joystick Y (CC1) forwards as controller 0x1003, joystick X
 * pitchbend as BRISTOL_EVENT_PITCH via the normal seam.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 900
#define BJ_HEIGHT 385

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Crumar Trilogy interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (900x385). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange (panel 0). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..69) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 70 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. Factory
 * slots 11,15,16,17,18 seeded from memory/trilogy (algo
 * "trilogy"); trilogy12/13/14.mem carry algo "stratus" and are
 * rejected by Bristol's loadMemory algo check, so they are NOT
 * seeded (FRE, faithful). Memory buttons load bank*10+location,
 * double-click orange saves; host MIDI program change sets the
 * location and recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 70
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    void bjMemorySeedFromCurrent(void);
    /* P4.7 presets (BjPresets.h): seed the factory memories without a panel; load a slot through Brighton's own
 * loadMemory (the panel's callbacks fire, as its Load button does); -1 without a panel or for an empty slot. */
    void bjMemoryEnsureSeeded(void);
    int bjMemoryLoadViaPanel(int slot);
    int bjMemoryLastLoad(int* count); // G45 (bj_memory.c)
    int bjMemoryDeviceOf(int index, float value, int* panel, int* device);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)
    void bjMemorySeedFactory(void);
    void bjSetMemoryLocation(int location);

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
