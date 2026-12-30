/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonHammondB3.c,
 * compiled verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (765x400,
 * the hammondB3App window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: HammondB3 (35 devices:
 * lower drawbars 0..8, upper drawbars 9..17, rockers/rotary
 * 18..25, bass drawbars 26..27, withdrawn dummies 28..34),
 * Opts (40, devices 35..74, last 8 withdrawn dummies),
 * volume (75), leslie (76 = fast/slow select, 77 = view
 * switch, GUI only), Memory (16, GUI/memory only), bar,
 * upper/lower keyboards (73 keys each, first 12 = preset
 * keys loading memories 0..11 / 12..23) and pedalboard (24).
 * ACTIVE_DEVS 77 in memory order (devices 0..76).
 * Device changes leave Brighton through the same seam they use
 * in Bristol: bristolMidiSendMsg(operator, controller, value)
 * with the brightonHammondB3.c dispatch table, forwarded to
 * bjSetMidiCallback(). Panel key events (BRISTOL_EVENT_KEYON/
 * KEYOFF) carry operator = manual (0 upper, 1 lower/pedal),
 * from the channel brightonHammondB3.c sends them on. In
 * addition the shim diffs synth->mem.param for devices 0..76
 * after every mouse/device/pump call and forwards changes as
 * controller 0x1002, operator = device index, value =
 * mem.param*1000000 (bjPollMemParams, platform layer only),
 * so host parameters track the panel exactly, including
 * memory loads. Non-finite mem.param values (the withdrawn
 * dummy devices are NaN in Bristol's factory .mem files) are
 * never forwarded.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 765
#define BJ_HEIGHT 400

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Hammond B3 interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (765x400). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..76) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 77 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. The Memory
 * panel digits select location 0..999, Load/Save and bank
 * select work as in brightonHammondB3.c; the first 12 keys of
 * each manual load memories 0..11 (upper) and 12..23 (lower,
 * drawbars only, C_COUNT dispatch as in Bristol). Factory
 * slots 0..22 are Bristol's hammondB30..22.mem, seeded only
 * when no slot is occupied. Startup location 0 sounds
 * immediately. Host MIDI program change also sets location
 * and recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 77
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
