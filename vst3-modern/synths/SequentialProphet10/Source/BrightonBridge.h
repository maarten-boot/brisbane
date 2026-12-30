/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* BrightonBridge.h — platform layer between the real Brighton GUI code
 * (Bristol 0.60.11 libbrighton + brightonProphet10.c, compiled verbatim)
 * and the JUCE plugin editor/processor.
 *
 * Brighton renders into an in-memory ARGB framebuffer (745x410, the
 * pro10App window size) via the B* backend functions in
 * BrightonBackend.c, which replace libbrightonX11. Mouse input is
 * injected as Brighton events. Device changes leave Brighton through
 * the same seam they use in Bristol:
 * bristolMidiSendMsg(fd, chan, controller, operator, value), forwarded
 * to the callback registered with bjSetMidiCallback(). For the
 * Prophet-10 the chan argument carries the layer: the panel file
 * dispatches to synth->sid (upper manual, 5) or synth->sid2 (lower
 * manual, 10) exactly as brightonProphet10.c pro10Callback() routes
 * by PANEL_SWITCH; keyboard/mod panels send the MIDI channel of the
 * manual instead (lmCallback/ummodCallback). The shim's
 * initConnection() hands out sid 5 then sid2 10, the same values
 * pro10Init() uses in Bristol libtest mode.
 */
#ifndef BRIGHTON_BRIDGE_H
#define BRIGHTON_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define BJ_WIDTH 745
#define BJ_HEIGHT 410

/* Layer ids on the bristolMidiSendMsg chan argument. */
#define BJ_SID_UPPER 5
#define BJ_SID_LOWER 10

    /* controller/operator/value exactly as brightonProphet10.c dispatches
 * them (pro10Init dispatch table): knobs/buttons (to=1) send
 * 0..16383, transpose knobs (to=5) send raw 0..5. Mode buttons send
 * (126,35,halve) plus (127,0,BRISTOL_MIDICHANNEL|chan) and
 * (127,0,BRISTOL_LOWKEY|key) for the lower engine (pro10DLP);
 * Release sends (127,0,BRISTOL_ALL_NOTES_OFF=0x800); MIDI channel
 * buttons send BRISTOL_MIDICHANNEL to both engines. Keyboard is
 * (BRISTOL_EVENT_KEYON=0xd00 / KEYOFF=0xe00, 0, note+transpose) with
 * chan = the manual's MIDI channel; pitch wheel is
 * (BRISTOL_EVENT_PITCH=0xf00, 0, 0..16383) with chan = manual MIDI
 * channel; mod wheel arrives via bristolMidiControl, forwarded as
 * controller 0x1001 with chan = manual MIDI channel. Arpeggiator /
 * sequencer / chord messages are controller 64 (BRISTOL_ARPEGGIATOR)
 * with chan = sid/sid2 of the layer. */
    typedef void (*BjMidiFn)(int controller, int oper, int value, int chan);
    void bjSetMidiCallback(BjMidiFn fn);
    void bjInitSynth(void);
    void bjSetSynthWindow(void* win);

    /* Create the Brighton Prophet-10 interface. bitmapRoot is a directory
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
 * are in Brighton window pixels (745x410). button: 1=left,
 * 2=middle, 3=right. Each call pumps Brighton's event manager. */
    void bjMouse(void* win, int type, int x, int y, int button);

    /* Pump Brighton's event manager (timers, queued events). */
    void bjPump(void* win);

    /* Host -> GUI: set a Prophet-10 panel device (index in
 * brightonProphet10.c locations table, panel 0) to value (0..1, or
 * 0..5 for transpose knobs). This goes through Brighton's own
 * brightonParamChange(), so the device redraws and its callback
 * fires exactly as in Bristol; pro10Callback() stores it into the
 * currently selected manual (PANEL_SWITCH). bjSetDevicePanel()
 * addresses the other panels (1 upper keys, 2 upper mods, 3 lower
 * keys, 4 lower mods/arp). */
    void bjSetDevice(void* win, int deviceIndex, float value);
    void bjSetDevicePanel(void* win, int panel, int deviceIndex, float value);

    /* Which manual the panel currently edits (mem.param[PANEL_SWITCH],
 * device 95): 1 = Upper, 0 = Lower. The editor polls this so host
 * parameter sync only ever writes into the selected manual. */
    int bjPanelUpper(void);

    /* Read a Brighton mem.param value: layer 0 = upper manual
 * (synth->mem), 1 = lower (second->mem); device is the locations
 * index (globals 54/55/56 live in the upper mem). Returns -1 when
 * the panel has not been created. The processor uses this for the
 * two dispatch routines that only send combined values to the
 * engines (pro10Tune: layer+master tuning; pro10Balance:
 * volume*balance per layer) so host parameters stay exact. */
    float bjMemParam(int layer, int device);

/* Brighton memory slots (panel Memory buttons, upper row 71-81 and
 * lower row 82-92, one shared slot space as in Bristol where both
 * manuals load "prophet" memories). Slots live in the shim (1000
 * locations x 48 active devices, Bristol memory layout); the
 * processor copies them into/out of host state so they persist with
 * the DAW project. Export/import use a flat float buffer of
 * BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE floats plus an occupied byte
 * per slot. */
#define BJ_MEMORY_SLOTS 1000
#define BJ_MEMORY_ACTIVE 48
    void bjMemoryExport(float* slots, unsigned char* occupied);
    void bjMemoryImport(const float* slots, const unsigned char* occupied);
    /* Factory slots 11/12 are the startup manuals; the editor's
 * post-sync call must not overwrite them. No-op kept for API
 * compatibility with the other Bristol editors. */
    void bjMemorySeedFromCurrent(void);

    /* Framebuffer access for the editor paint routine. */
    const uint32_t* bjFramebuffer(int* width, int* height);
    /* Brisbane G29: render at width x height pixels (BJ_WIDTH x BJ_HEIGHT = native); 0 = ok. */
    int bjResize(void* win, int width, int height);
    int bjFramebufferDirty(void);
    void bjFramebufferClearDirty(void);

    /* P4.7 presets (BjPresets.h) */
    void bjMemoryEnsureSeeded(void);
    int bjMemoryLoadViaPanel(int slot);
    int bjMemoryLastLoad(int* count); // G45 (bj_memory.c)
    int bjMemoryDeviceOf(int index, float value, int* panel, int* device);
    int bjDeviceIsSwitch(int panel, int device); // Simple view On/Off (S-V21)

#ifdef __cplusplus
}
#endif

#endif
