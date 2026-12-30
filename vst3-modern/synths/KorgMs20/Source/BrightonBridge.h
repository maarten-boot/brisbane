/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonMS20.c, compiled
 * verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (865x440,
 * the ms20App window size) via BrightonBackend.c, which replaces
 * libbrightonX11. Five panels: ms-20 (98 devices, ACTIVE_DEVS
 * 79 = 36 knobs + 4 dummies + 16 patch outputs + 4 dummy
 * outputs + dummy input + 17 patch inputs + dummy), Keyboard
 * (3-octave), Mods (pitch/mod wheels), SP1/SP2 side pictures.
 *
 * Bristol ships no MS-20 engine: knob dispatch controller/
 * operator are never assigned. Device changes leave Brighton
 * through the seam that exists: bristolMidiSendMsg for the
 * patching messages (100 = link output->input, 101 = unlink,
 * ms20IOSelect), keyboard KEYON/KEYOFF/PITCH and MIDI channel,
 * forwarded to bjSetMidiCallback(); knob values are diffed
 * from synth->mem.param (devices 0..39) after every
 * mouse/device/pump call and forwarded as controller 0x1002,
 * operator = device index, value = raw*16383/4
 * (bjPollMemParams, platform layer only). Patch outputs
 * 40..55 are deliberately NOT polled: mem.param holds the
 * linked input operator (1.0 transiently while selected);
 * patch state comes from the 100/101 seam instead.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 865
#define BJ_HEIGHT 440

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Korg MS-20 interface. bitmapRoot contains
 * bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (865x440). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange (panel 0). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..39)
 * since the last poll as (0x1002, deviceIndex, value*16383/4).
 * Called by the backend after mouse/device/pump; also callable
 * directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 79 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 79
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
    /* Memory up/down scan (finished: display devices 96/97
 * never call back on clicks in libbrighton). */
    void bjMemoryScan(int dir);

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
