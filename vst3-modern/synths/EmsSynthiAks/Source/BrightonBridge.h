/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonSAks.c, compiled
 * verbatim) and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (700x500,
 * the sAksApp window size) via BrightonBackend.c, which replaces
 * libbrightonX11. One panel: synthi, 337 devices, ACTIVE_DEVS
 * 315 (59 knobs/dummies + 256 patch pins), then joystick
 * 315/316, monitor switches 317/318, trigger 319, memory/MIDI
 * buttons 320..335, display 336. No keyboard panel; the trigger
 * button sends momentary KEYON/KEYOFF (0xd00/0xe00).
 *
 * Device changes leave Brighton through the same seam they use
 * in Bristol: bristolMidiSendMsg(controller, operator, value)
 * with the brightonSAks.c dispatch table (patch pins arrive as
 * controller = input+100, operator = output, value scaled by
 * sAksPatchPanel), forwarded to bjSetMidiCallback(). In addition
 * the shim diffs synth->mem.param for devices 0..318 after every
 * mouse/device/pump call and forwards changes as controller
 * 0x1002, operator = device index, value = mem.param*16383/4
 * (bjPollMemParams, platform layer only), because the raw panel
 * value (knob 0..1, pin 0..4, switch 0..2) is exactly the host
 * parameter value. The processor takes parameters from that
 * forward; the dispatch seam itself is only used for the
 * trigger KEYON/KEYOFF.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 700
#define BJ_HEIGHT 500

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton EMS Synthi AKS interface. bitmapRoot
 * contains bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (700x500). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange (panel 0). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Forward any synth->mem.param changes (devices 0..318) since
 * the last poll as (0x1002, deviceIndex, value*16383/4).
 * Called by the backend after mouse/device/pump; also callable
 * directly. */
    void bjPollMemParams(void);

/* Memory slots (1000 x 315 active devices, Bristol layout),
 * persisted through host state. Empty slot = FRE. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 315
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
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

    /* P4.7 (bj_memory.c) */
    int bjMemoryDeviceOf(int index, float value, int* panel, int* device);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)

#ifdef __cplusplus
}
#endif

#endif
