/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI code
 * (Bristol 0.60.11 libbrighton + brightonJuno.c, compiled verbatim) and
 * the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (820x250, the
 * junoApp window size) via the B* backend functions in BrightonBackend.c,
 * which replace libbrightonX11. Mouse input is injected as Brighton
 * events. Device changes leave Brighton through the same seam they use
 * in Bristol: bristolMidiSendMsg(controller, operator, value), forwarded
 * to the callback registered with bjSetMidiCallback().
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 820
#define BJ_HEIGHT 250

    /* controller/operator/value exactly as brightonJuno.c dispatches them:
 * panel params are (126, operator, 0..16383) or (group, operator,
 * 0..16383); chorus is (100, 0, bits); keyboard is
 * (BRISTOL_EVENT_KEYON=0xd00 / KEYOFF=0xe00, 0, note);
 * pitch wheel is (BRISTOL_EVENT_PITCH=0xf00, 0, 0..16383);
 * mod wheel arrives via bristolMidiControl as controller 1. */
    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Juno interface. bitmapRoot is a directory that
 * contains bitmaps/ (the real Brighton XPMs); libbrighton gets it via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON).
 * Returns an opaque window handle, or NULL on failure.
 * NOTE: Brighton uses globals (one display list, one guiSynth), so this
 * POC supports one live Brighton window at a time. */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion. Coordinates are
 * in Brighton window pixels (820x250). button: 1=left, 2=middle, 3=right.
 * Each call pumps Brighton's event manager. */
    void bjMouse(void* win, int type, int x, int y, int button);

    /* Pump Brighton's event manager (timers, queued events). */
    void bjPump(void* win);

    /* Host -> GUI: set a Juno panel device (index in brightonJuno.c
 * locations table, panel 0) to value (0..1, or 0..to for buttons).
 * This goes through Brighton's own brightonParamChange(), so the device
 * redraws and its callback fires exactly as in Bristol. */
    void bjSetDevice(void* win, int deviceIndex, float value);

/* Brighton memory slots (panel Memory buttons). Slots live in the
 * shim (1000 locations x 39 active devices, Bristol memory layout);
 * the processor copies them into/out of host state so they persist
 * with the DAW project. Export/import use a flat float buffer of
 * BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE floats plus an occupied byte
 * per slot. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 39
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    /* After the editor first syncs host params into the panel, replace an
 * auto-seeded slot 0 with the real current panel state (factory
 * memory equivalent). No-op if slot 0 came from host state. */
    void bjMemorySeedFromCurrent(void);
    /* P4.7 presets (BjPresets.h): seed the factory memories without a panel; load a slot through Brighton's own
 * loadMemory (the panel's callbacks fire, as its Load button does); -1 without a panel or for an empty slot. */
    void bjMemoryEnsureSeeded(void);
    int bjMemoryLoadViaPanel(int slot);
    int bjMemoryLastLoad(int* count); // G45 (bj_memory.c)
    int bjMemoryDeviceOf(int index, float value, int* panel, int* device);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)

    /* Framebuffer access for the editor paint routine. */
    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
