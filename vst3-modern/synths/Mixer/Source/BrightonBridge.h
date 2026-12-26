/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonMixer.c +
 * brightonMixerMenu.c, compiled verbatim) and the JUCE plugin
 * editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (965x720,
 * the mixApp window size for CHAN_COUNT 16) via
 * BrightonBackend.c, which replaces libbrightonX11. Panels:
 * 0/1 borders, 2 function (33 devices: master gain, menu
 * buttons, memory buttons, VU, 6 alpha displays), 3 bussing
 * (252 devices: 8 FX busses x30 + 4 stereo busses x3),
 * 4..19 mix channels (80 devices each).
 *
 * Device changes leave Brighton through the same seam they use
 * in Bristol: mixCallback() calls bristolMidiSendMsg with
 * controller = track (0..15), operator = channel device, or
 * controller = 64+bus, operator = bus device, or controller =
 * 80, operator = stereo-bus device (0..11); value is
 * value*16383 for to=1 devices (knobs/sliders) and the raw
 * 0/1.01 button value truncated to int for buttons. The
 * function-panel master gain never reaches that seam in Bristol
 * (functionOp has no case for it); the shim's functionOp
 * wrapper forwards it as controller 0x1003, operator 0,
 * value = gain*16383 (finished here, documented).
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 965
#define BJ_HEIGHT 720

    typedef void (*BjMidiFn)(int controller, int oper, int value);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Mixer interface. bitmapRoot contains
 * bitmaps/ (real Brighton XPMs), given to libbrighton via
 * brightonSetHome() (Brisbane G24; was $BRIGHTON). One live Brighton
 * window at a time (Brighton globals). */
    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);

    /* Mouse injection. type: 0=press, 1=release, 2=motion.
 * Coordinates in Brighton window pixels (965x720). */
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);

    /* Host -> GUI device set via brightonParamChange. */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* No-op for the Mixer (all changes use the dispatch seam);
 * kept for the shared backend shape. */
    void bjPollMemParams(void);

    /* Named mixer memories (Bristol's song/name .mem model, seeded
 * from the factory files, user saves persisted through host
 * state). Export packs only slots that differ from factory:
 * int count, then per slot song[32] + name[32] + mixerMem. */
    int bjMixerMemExportSize(void);
    void bjMixerMemExport(unsigned char* dst);
    int bjMixerMemImport(const unsigned char* src, int size);
    void bjMemorySeedFromCurrent(void);
    int bjMixerSaveMemory(const char* name);
    int bjMixerLoadMemory(const char* name);

    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

#ifdef __cplusplus
}
#endif

#endif
