/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonOBXa.c, verbatim)
 * and the JUCE plugin editor/processor.
 *
 * Brighton renders into an ARGB framebuffer (770x350, obxaApp)
 * via BrightonBackend.c (libbrightonX11 replacement). Device
 * changes leave through bristolMidiSendMsg(fd, chan, controller,
 * operator, value); chan carries the layer sid (5 = layer A /
 * sid, 10 = layer B / sid2, the values obxaInit uses in Bristol
 * libtest mode) for panel dispatch, or the MIDI channel for
 * keyboard/mod-wheel sends. Arpeggiator/sequencer/chord messages
 * are controller 64 (BRISTOL_ARPEGGIATOR) on layer A.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 770
#define BJ_HEIGHT 350

#define BJ_SID_A 5
#define BJ_SID_B 10

    typedef void (*BjMidiFn)(int controller, int oper, int value, int chan);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    void* bjCreate(const char* bitmapRoot);
    void bjDestroy(void* win);
    /* Brisbane P4.4: frees what the panel's init allocated (shim). */
    void bjFreeSynth(void);
    void bjMouse(void* win, int type, int x, int y, int button);
    void bjPump(void* win);
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Which layer the panel edits (mem.param[LAYER_SWITCH=70]):
 * 0 = layer A, 1 = layer B. -1 before the panel exists. */
    int bjPanelLayer(void);
    /* Read a Brighton mem.param value (0..159; layer B devices at
 * 80..124, Mods at 125..138, mode/PW/split spare 139..144). */
    float bjMemParam(int index);

/* Memory slots: 1000 locations x 125 floats. The slot image is
 * exactly what Bristol's .mem file holds: layer A devices
 * (45 floats, file offset 72) + second-layer param image
 * param[80..159] (80 floats, file offset 320). The shim
 * materializes slot files in a temp directory so the verbatim
 * obxaLoadMemory/obxaSaveMemory second-layer file I/O works;
 * bjMemorySync() folds any panel-saved file back into the slots
 * before export. Empty slot = FRE (load returns -1). */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 125
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    void bjMemorySync(void);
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
