/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton
 * GUI code (Bristol 0.60.11 libbrighton + brightonBassMaker.c)
 * and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer
 * (820x410, the bmApp window size) via BrightonBackend.c,
 * which replaces libbrightonX11. Eight panels: 4 step pages
 * BM-20 A/B/C/D (128 devices each, one visible), Mods
 * (60 controls), Wood/SP1/SP2 pictures. DEVICE_COUNT 572,
 * ACTIVE_DEVS 532 (512 step + 20 control, .mem layout).
 *
 * Panel changes leave Brighton through the seams that exist:
 * bristolMidiSendMsg / bristolMidiSendKeyMsg (the panel's
 * own sequencer/preview note + control sends, forwarded to
 * bjSetMidiCallback) and a mem.param diff over devices
 * 0..571 forwarded as controller 0x1002, operator = device
 * index, value = (raw + 8) * 16383 / 48 (raw range covers
 * ctype -5 .. transpose 36). The processor sequencer is
 * authoritative (audio thread); the panel fast-timer list
 * is built verbatim but never clocked, so notes are not
 * doubled. See README.txt "completed vs original".
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 820
#define BJ_HEIGHT 410

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton BassMaker interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live
 * Brighton window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (820x410). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward synth->mem.param changes (devices 0..571) since
 * the last poll as (0x1002, device, (raw+8)*16383/48).
 * Called by the backend after mouse/device/pump. */
    void bjPollMemParams(void);

    /* Panel MIDI channel (menu "First MIDI"), for MIDI out. */
    int bjGetMidiChannel(void);

/* Memory slots (1000 x 532 active devices, Bristol .mem
 * layout), persisted through host state. Empty = FRE.
 * Factory slots 0/1 seeded from bassmaker{0,1}.mem. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 532
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    void bjMemorySeedFromCurrent(void);
    /* P4.7 presets (BjPresets.h) */
    void bjMemoryEnsureSeeded(void);
    int bjMemoryLoadViaPanel(int slot);
    int bjMemoryLastLoad(int* count); // G45 (bj_memory.c)

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
