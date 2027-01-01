/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI
 * code (Bristol 0.60.11 libbrighton + brightonBitOne.c, verbatim)
 * and the JUCE plugin editor/processor.
 *
 * Brighton renders into an ARGB framebuffer (788x350, bitoneApp)
 * via BrightonBackend.c (libbrightonX11 replacement). Device
 * changes leave through bristolMidiSendMsg(fd, chan, controller,
 * operator, value); chan carries the layer sid (5 = lower layer /
 * sid, 10 = upper layer / sid2) for panel dispatch, or the MIDI
 * channel for keyboard/mod-wheel sends. Arpeggiator/sequencer/
 * chord messages are controller 125 from the data-entry table
 * (64 from fillSequencer/relearn); the sid selects the layer.
 * NRP messages arrive as controller 0x2001, oper = NRP id.
 * Memory is 200 active addresses (0..199), panel devices to 238.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 788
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

    /* Which layer the panel edits (mem.param[221] upper select):
 * 0 = lower/address, 1 = upper. -1 before the panel exists. */
    int bjPanelLayer(void);
    /* Read a Brighton mem.param value (0..238 device table). */
    float bjMemParam(int index);
    float bjSecondMemParam(int index);
    /* Set a mem.param value without dispatching (editor sync mirror). */
    void bjSetMemParam(int index, float value);

/* Memory store: 1000 slots x 200 floats + occupied flags +
 * per-slot sequencer/chord store (270 floats), persisted in host
 * state. Factory slots 0..7,12,18,24,99 seeded from Bristol
 * memory/bitone (all accepted: panel loads with BRISTOL_FORCE).
 * Empty slot load = FRE (Bristol loadMemory returns -1). */
#define BJ_MEM_SLOTS 1000
#define BJ_MEM_ACTIVE 200
#define BJ_SEQ_FLOATS 270
    void bjMemExport(float* slots, unsigned char* occupied);
    void bjMemImport(const float* slots, const unsigned char* occupied);
/* P4.7 presets (BjPresets.h) */
#define BJ_MEMORY_SLOTS BJ_MEM_SLOTS
#define BJ_MEMORY_ACTIVE BJ_MEM_ACTIVE
    void bjMemoryEnsureSeeded(void);
    const float* bjMemoryPeek(int memory);
    int bjMemoryBase(void); // slot of memory 0 (Bristol mbi)
    int bjMemoryLoadViaPanel(int slot);
    int bjMemoryLastLoad(int* count); // G45 (bj_memory.c)
    void bjAddrPoll(void);
    void bjSeqExport(float* seqs, unsigned char* seqOccupied);
    void bjSeqImport(const float* seqs, const unsigned char* seqOccupied);
    /* Push a processor-learned sequence/chord pattern (270 floats)
 * into the shim sequencer for the next Save. */
    void bjSeqSetPattern(int layer, const float* pattern);
    int bjSeqGetPattern(int layer, float* pattern);
    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);
    void bjSetSuppressDispatch(int suppress);
    int bjDispatchSuppressed(void);

#ifdef __cplusplus
}
#endif
#endif
