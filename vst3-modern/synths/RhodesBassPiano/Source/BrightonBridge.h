/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h - platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonRhodesBass.c,
 * compiled verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (290x200,
 * the rhodesBassApp window size) via BrightonBackend.c, which
 * replaces libbrightonX11. Panels: Opts (8 programme buttons,
 * withdrawn - the panel-switch rocker is commented out in
 * brightonRhodesBass.c, so Opts/Mem can never be exposed from
 * the panel, exactly as in Bristol), Mods (Bass, Volume), Mem
 * (17, withdrawn), Keyboard (2 octaves, transpose 48), Rhodes
 * picture and backing. ACTIVE_DEVS 9 in memory order: Opts
 * 0..7, Bass 8 (Volume 9 is NOT stored, Bristol ACTIVE_DEVS =
 * OPTS+MOD-1 quirk). Device changes leave Brighton through the
 * same seam they use in Bristol: bristolMidiSendMsg(controller,
 * operator, value) with the brightonRhodesBass.c dispatch
 * table, forwarded to bjSetMidiCallback(). In addition the
 * shim diffs synth->mem.param for devices 0..9 after every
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

#define BJ_WIDTH 290
#define BJ_HEIGHT 200

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Rhodes Bass Piano interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (290x200). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Expose/withdraw a panel (BRIGHTON_EXPOSE, the same event
 * rBassPanelSwitch sends; that routine is unreachable from the
 * Bass panel itself). Audit-test seam only: the editor never
 * calls this, so Opts/Mem stay withdrawn as in Bristol. */
    void bjExposePanel(void* win, int panel, int on);

    /* Forward any synth->mem.param changes (devices 0..9) since
 * the last poll. Called by the backend after mouse/device/pump;
 * also callable directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 9 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. Bristol
 * ships no panel memories for Rhodes Bass (only the DX
 * programme memories rhodes1000..1007.mem, loaded by the
 * programme buttons through loadMemory location 1000+op with
 * 148 floats and BRISTOL_FORCE; the shim serves those from the
 * decoded factory table). Host MIDI program change also sets
 * location and recalls (processor). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 9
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
