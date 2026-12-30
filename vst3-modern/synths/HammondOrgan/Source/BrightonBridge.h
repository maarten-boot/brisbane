/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonHammond.c,
 * compiled verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (808x259,
 * the hammondApp window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: Options (27 devices,
 * withdrawn at startup), Harmonics (9 drawbar sliders),
 * Modulations (14 rockers/rotaries), Volume (1 rotary),
 * Memories (18). No panel keyboard (hammondConfigure sets
 * keypanel = -1). ACTIVE_DEVS 51 in memory order: Options
 * 0..26, Harmonics 27..35, Modulations 36..49, Volume 50
 * (Memories devices are GUI/memory only, not stored).
 * Device changes leave Brighton through the same seam they use
 * in Bristol: bristolMidiSendMsg(operator, controller, value)
 * with the brightonHammond.c dispatch table, forwarded to
 * bjSetMidiCallback(). In addition the shim diffs
 * synth->mem.param for devices 0..50 after every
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

#define BJ_WIDTH 808
#define BJ_HEIGHT 259

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Hammond Organ interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (808x259). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..50) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 51 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. The
 * Memories panel digits select location 0..999, Load/Save and
 * mem up/down search occupied slots, MIDI buttons change
 * channel. Factory slots 1..2 only (hammond1/2.mem; Bristol
 * ships no hammond0.mem, so startup location is 1 and the
 * organ sounds immediately). Host MIDI program change also
 * sets location and recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 51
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
