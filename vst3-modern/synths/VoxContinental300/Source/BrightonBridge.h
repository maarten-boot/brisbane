/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonVoxM2.c,
 * compiled verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (520x310,
 * the voxM2App window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: Drawbars (44 devices:
 * drawbars/perc buttons, withdrawn dummies, 7 memory
 * buttons), Mods (4: bass harmonics, bass sustain, vibrato,
 * panel switch), Keyboard lower (48 vkeys, transpose 36),
 * Keyboard upper (48 vkeys, transpose 48), Variables (11:
 * volume, vibrato speed/depth, vibra chorus, perc decay/
 * gain, 3 withdrawn reverb knobs), Top Panel picture,
 * Pedalboard (12 pedals, notes 24..35), Bottom Panel.
 * ACTIVE_DEVS 37 in memory order (see vox_voice.h); device
 * 22 is the GUI-only panel switch. Device changes leave
 * Brighton through bristolMidiSendMsg(channel, operator,
 * controller, value) with the brightonVoxM2.c dispatch
 * table; the shim encodes the Bristol channel (sid 0 lower,
 * sid2 1 upper) in the high half of the controller word so
 * panel keyboards reach the right manual. The shim also
 * diffs synth->mem.param for devices 0..36 after every
 * mouse/device/pump call and forwards changes as controller
 * 0x1002, operator = device index, value = mem.param*1000000
 * (bjPollMemParams, platform layer only), so host parameters
 * track the panel exactly, including memory loads.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 520
#define BJ_HEIGHT 310

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Vox Continental 300 interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (520x310). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..36) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 37 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. The panel
 * preset buttons select location 0..5 (bank from host
 * program change / MIDI bank), 7th button double-click
 * saves. Factory slots 0..5 (voxM20..5.mem). Host MIDI
 * program change also sets location and recalls
 * (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 37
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
