/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI code
 * (Bristol 0.60.11 libbrighton + brightonPoly6.c, compiled verbatim)
 * and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (800x240, the
 * poly6App "poly" window size) via the B* backend functions in
 * BrightonBackend.c, which replace libbrightonX11. Mouse input is
 * injected as Brighton events. Device changes leave Brighton through
 * the same seam they use in Bristol:
 * bristolMidiSendMsg(controller, operator, value), forwarded to the
 * callback registered with bjSetMidiCallback().
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 800
#define BJ_HEIGHT 240

    /* controller/operator/value exactly as brightonPoly6.c dispatches
 * them (poly6Init dispatch table): continuous devices (to=1) send
 * 0..16383, stepped devices send raw values (transpose/wave/
 * chorus-mode 0..3, threeway switches 0..2, buttons 0/1).
 * Keyboard is (BRISTOL_EVENT_KEYON=0xd00 / KEYOFF=0xe00, 0,
 * note+transpose); Mods panel wheels arrive via
 * bristolMidiControl, forwarded as controller 0x1001 with
 * operator 0 = pitch bend / 1 = mod wheel, value 0..127
 * (poly6ModCallback sends pitch as a BRISTOL_EVENT_PITCH
 * bristolMidiSendMsg scaled by the BendDepth knob; the shim
 * forwards it as 0x1001/0, see BrightonShim.c). */
    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Polysix interface. bitmapRoot is a directory
 * that contains bitmaps/ (the real Brighton XPMs); libbrighton gets it
 * via brightonSetHome() (Brisbane G24; was $BRIGHTON). Returns an
 * opaque window handle, or NULL on failure.
 * NOTE: Brighton uses globals (one display list, one guiSynth), so
 * this supports one live Brighton window at a time. */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion. Coordinates
 * are in Brighton window pixels (800x240). button: 1=left,
 * 2=middle, 3=right. Each call pumps Brighton's event manager. */
    void bjMouse(void* win, int type, int x, int y, int button);

    /* Pump Brighton's event manager (timers, queued events). */
    void bjPump(void* win);

    /* Host -> GUI: set a Polysix panel device (index in
 * brightonPoly6.c locations table, panel 0) to value (0..1, or raw
 * stepped value). Goes through Brighton's own
 * brightonParamChange(), so the device redraws and its callback
 * fires exactly as in Bristol.
 * bjSetDevicePanel addresses other panels (Mods = panel 2). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

/* Brighton memory slots (panel programmer buttons). Slots live in
 * the shim (1000 locations x 33 active devices, Bristol layout);
 * the processor copies them into/out of host state so they persist
 * with the DAW project. Export/import use a flat float buffer of
 * BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE floats plus an occupied byte
 * per slot. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 33
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    /* Factory slot 11 (poly11.mem) is the default panel; the
 * editor's post-sync call must not overwrite it. No-op kept for
 * API compatibility with the other Bristol editors. */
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
