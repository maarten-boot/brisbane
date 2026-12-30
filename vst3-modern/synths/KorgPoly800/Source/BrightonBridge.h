/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonPoly800.c, compiled
 * verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (1016x370,
 * the poly800App window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: 0 = Poly800 membrane
 * (locations[121], ACTIVE_DEVS 89), 1 = Keyboard (49 keys),
 * 2 = Poly800Mods (32 devices: program/param digits, volume,
 * tune, bend slider, Poly/Chord/Hold, DataEntry pot, joystick,
 * LED displays). Device changes leave Brighton through the same
 * seam they use in Bristol: bristolMidiSendMsg(controller,
 * operator, value) with the poly800Range op/cont mapping,
 * forwarded to bjSetMidiCallback(). Ambiguous seam triples are
 * additionally forwarded by the shim as controller 0x1002 with
 * operator = parameter index, value = mem.param[index]*16383
 * (see BrightonShim.c). Keyboard is (0xd00/0xe00, 0,
 * note+transpose 24); joystick Y is bristolMidiControl CC1,
 * forwarded as 0x1001/1 value 0..127; joystick X is
 * BRISTOL_EVENT_PITCH (0xf00) value 0..16383.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 1016
#define BJ_HEIGHT 370

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Poly-800 interface. bitmapRoot contains
 * bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (1016x370). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange (panel 0 or
 * bjSetDevicePanel for Mods = panel 2). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Host -> panel memory: the membrane buttons only select a
 * parameter; its value lives in synth->mem.param[index] and is
 * edited with the DataEntry pot. bjSyncMemParam writes that
 * memory cell (no dispatch) so host automation/state is what
 * poly800Select shows and saveMemory saves. */
    void bjSyncMemParam(int index, float value);
    float bjMemParam(int index);

/* Memory slots (1000 x 89 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 89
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

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
