/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonSID.c, compiled
 * verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (1000x330,
 * the sidApp window size) via BrightonBackend.c, which replaces
 * libbrightonX11. Panels: main Sid800 panel (135 devices),
 * keyboard (5 octave, transpose 24), mods (mod wheel + pitch/
 * LFO/ENV select + centre spring). ACTIVE_DEVS 118 in memory
 * order. Device changes leave Brighton through the same seam
 * they use in Bristol: bristolMidiSendMsg(controller, operator,
 * value) with the brightonSID.c dispatch table, forwarded to
 * bjSetMidiCallback(). In addition the shim diffs
 * synth->mem.param for devices 0..117 after every
 * mouse/device/pump call and forwards changes as controller
 * 0x1002, operator = device index, value = mem.param*1000000
 * (bjPollMemParams, platform layer only), so host parameters
 * track the panel exactly, including memory loads and the
 * sidMode/sidLFOWave radio-button exclusions.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 1000
#define BJ_HEIGHT 330

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton SID interface. bitmapRoot contains
 * bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (1000x330). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..117) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 118 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. The memory
 * buttons select bank*10 + digit 1..8, Load/Save (double-click
 * save, as in Bristol) and mem up/down search occupied slots,
 * MIDI buttons change channel. Factory slots are seeded from
 * the Bristol sidney<N>.mem programmes as shipped (9
 * locations: 11-18, 21) only when no slot is occupied, so
 * user memories are never overwritten. Host MIDI program
 * change also sets bank/location and recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 118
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

    /* Brisbane G42: the knobs, faders, buttons, piano keys and wheel, for the editor to draw. Place and
 * size in native pixels; value 0..1 (fader, wheel: 1 = top; button, key: 1 = on). White keys before black ones. Returns their number. */
    typedef struct BjControl
    {
        int type; /* 0 knob, 1 fader, 2 button, 3 white key, 4 black key, 5 wheel */
        float x, y, w, h;
        float value;
        const char* image; /* Bristol's bitmap (its colour): the knob's, the lit button's */
    } BjControl;
    int bjControls(BjControl* out, int max);

    /* Brisbane G42: text of the memory display ("" without a panel) */
    const char* bjDisplayText(void);

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
