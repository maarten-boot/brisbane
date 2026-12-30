/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonBME700.c,
 * compiled verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (800x417,
 * the bme700App window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: Bme700 main (77 devices:
 * 0..42 controls, 43..74 withdrawn dummies masking the opts,
 * 75 Tuning, 76 Volume), Keyboard (keys3_octave, transpose
 * 36), Bme700Mods memory panel (12 buttons: load, memories
 * 1..8, save, up, opts toggle), Bme700Opts (32 devices,
 * withdrawn until toggled, dispatch index +43), wood strips.
 * ACTIVE_DEVS 75 in memory order (main 0..42, opts 43..74);
 * Tuning/Volume are outside memory. Device changes leave
 * Brighton through bristolMidiSendMsg(controller, operator,
 * value) with the brightonBME700.c dispatch table, forwarded
 * to bjSetMidiCallback(). In addition the shim diffs
 * synth->mem.param for devices 0..74 after every
 * mouse/device/pump call and forwards changes as controller
 * 0x1002, operator = device index, value = mem.param*1000000
 * (bjPollMemParams, platform layer only), because several
 * panel routines (pwm/footage/resFilter/envelope) send
 * derived values that are easier to take raw from mem.param.
 * Tuning/Volume arrive as dispatch 126/1 and 126/2.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 800
#define BJ_HEIGHT 417

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton BME-700 interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (800x417). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange (panel 0). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..74) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 75 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. The mods
 * panel buttons select memories 1..8 (factory BME7001..8),
 * Load recalls (single click main 43 devices only, double
 * click all 75 + opts, brightonBME700.c), double-click Save
 * stores, Up cycles, the last button toggles the opts panel.
 * Host MIDI program change also sets the location and
 * recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 75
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
