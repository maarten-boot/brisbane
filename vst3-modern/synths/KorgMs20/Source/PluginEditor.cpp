/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjControls.h" // G43
#include "BjPresets.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjLog.h"

namespace {
// Extract the real Brighton XPM bitmaps (embedded via BinaryData) to a
// temp directory once; Brighton finds them under bitmaps/ (root set
// with brightonSetHome(), G24), exactly as in
// the standalone GUI.
// Returns the number of bitmaps successfully written AND verified on
// disk. The caller must check this: Brighton calls _exit(0) when a
// bitmap is missing (brightonDisplay.c createDisplay), which kills
// the host DAW. Never call bjCreate() unless extraction is complete.
int extractBitmaps(juce::File& rootOut)
{
    static juce::File root;
    static int extractedCount = -1;
    // Cached only when complete: a short count (disk full, permissions)
    // is retried on the next editor open (G16).
    if (extractedCount == (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0])))
    {
        rootOut = root;
        return extractedCount;
    }
    root = bjCacheRoot().getChildFile("bristol-korg-ms-20-brighton");
    int ok = 0;
    for (const auto& b : kBjBitmaps)
    {
        int size = 0;
        const char* data = BinaryData::getNamedResource(b.symbol, size);
        if (data == nullptr || size <= 0)
        {
            bjLog((juce::String("extractBitmaps: resource missing: ") + b.symbol).toRawUTF8());
            continue;
        }
        auto file = root.getChildFile(b.relPath);
        file.getParentDirectory().createDirectory();
        if (file.replaceWithData(data, (size_t) size) && file.existsAsFile() && file.getSize() == size)
        {
            ++ok;
        }
        else
        {
            bjLog((juce::String("extractBitmaps: write failed: ") + file.getFullPathName()).toRawUTF8());
        }
    }
    extractedCount = ok;
    rootOut = root;
    bjLog((juce::String("extractBitmaps: ") + juce::String(ok) + "/" +
           juce::String((int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]))) + " bitmaps in " + root.getFullPathName())
              .toRawUTF8());
    return ok;
}
constexpr int kNumBitmaps = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));

Ms20Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton MS-20 panel device index
// (brightonMS20.c locations table, knobs/dummies 0..39).
// Patch outputs 40..55 are not synced: bjSetDevice with a
// stored link value would trigger ms20IOSelect; cable
// graphics are restored by Brighton memory loads, and the
// DSP patch state comes from the params immediately.
// Memory/MIDI buttons (80..95) and displays (96/97) are
// internal.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},   {"d1", 0, 1, 1.0f},   {"d2", 0, 2, 1.0f},   {"d3", 0, 3, 1.0f},   {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},   {"d6", 0, 6, 1.0f},   {"d7", 0, 7, 1.0f},   {"d8", 0, 8, 1.0f},   {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f}, {"d11", 0, 11, 1.0f}, {"d12", 0, 12, 1.0f}, {"d13", 0, 13, 1.0f}, {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f}, {"d16", 0, 16, 1.0f}, {"d17", 0, 17, 1.0f}, {"d18", 0, 18, 1.0f}, {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f}, {"d21", 0, 21, 1.0f}, {"d22", 0, 22, 1.0f}, {"d23", 0, 23, 1.0f}, {"d24", 0, 24, 1.0f},
    {"d25", 0, 25, 1.0f}, {"d26", 0, 26, 1.0f}, {"d27", 0, 27, 1.0f}, {"d28", 0, 28, 1.0f}, {"d29", 0, 29, 1.0f},
    {"d30", 0, 30, 1.0f}, {"d31", 0, 31, 1.0f}, {"d32", 0, 32, 1.0f}, {"d33", 0, 33, 1.0f}, {"d34", 0, 34, 1.0f},
    {"d35", 0, 35, 1.0f}, {"d36", 0, 36, 1.0f}, {"d37", 0, 37, 1.0f}, {"d38", 0, 38, 1.0f}, {"d39", 0, 39, 1.0f},
};
} // namespace

Ms20Editor::Ms20Editor(Ms20Processor& p) : AudioProcessorEditor(&p), processor_(p)
{
    bjLog("editor ctor: start");
    juce::File root;
    int extracted = extractBitmaps(root);
    // Host-protection guard: Brighton _exit(0)s the whole DAW if a
    // bitmap is missing. Only start Brighton with a complete set.
    if (extracted == kNumBitmaps)
    {
        g_processorForBrighton = &processor_;
        bjSetMidiCallback(&brightonCallback);
        bjLog("editor ctor: bjInitSynth");
        bjInitSynth();
        bjLog("editor ctor: bjCreate");
        // Brighton init dispatches every device (including a memory
        // load of slot 0). Suppress those callbacks so they cannot
        // zero the host parameters; syncParamsToGui() below pushes
        // the authoritative APVTS values into the panel instead.
        processor_.syncingToGui = true;
        brightonWin_ = bjCreate(root.getFullPathName().toRawUTF8());
        processor_.syncingToGui = false;
        bjLog(brightonWin_ != nullptr ? "editor ctor: bjCreate ok" : "editor ctor: bjCreate FAILED");
    }
    else
    {
        bjLog("editor ctor: bitmap extraction incomplete, Brighton NOT started");
    }

    frame_ = juce::Image(juce::Image::ARGB, BJ_WIDTH, BJ_HEIGHT, false);
    setResizable(true, true);
    setResizeLimits(BJ_WIDTH / 2, BJ_HEIGHT / 2, BJ_WIDTH * 3, BJ_HEIGHT * 3);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio((double) BJ_WIDTH / (double) BJ_HEIGHT);
    }
    setSize(BJ_WIDTH, BJ_HEIGHT);
    if (brightonWin_ != nullptr)
    {
        syncParamsToGui();
        bjMemorySeedFromCurrent();
        startTimerHz(30);
    }
    bjLog("editor ctor: end");
}

Ms20Editor::~Ms20Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Ms20Editor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint)
    {
        firstPaint = false;
        bjLog("editor: first paint");
    }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Korg MS-20: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-korg-ms-20-log.txt in " +
                             bjCacheRoot().getFullPathName() +
                             " "
                             "(DiagLog build).",
                         getLocalBounds().reduced(20), juce::Justification::centred, 3);
        return;
    }
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    if (frame_.getWidth() != w || frame_.getHeight() != h)
    {
        frame_ = juce::Image(juce::Image::ARGB, w, h, false);
    }
    {
        juce::Image::BitmapData bd(frame_, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            auto* row = (uint32_t*) bd.getLinePointer(y);
            for (int x = 0; x < w; ++x)
            {
                uint32_t argb = fb[y * w + x];
                // Brighton framebuffer and JUCE Image::ARGB both hold
                // 0xAARRGGBB in a uint32_t; copy straight through
                // (forcing opaque). Swapping R/B here was the
                // bluish-UI bug (fix round 2).
                row[x] = 0xff000000u | (argb & 0x00ffffffu);
            }
        }
    }
    bjFramebufferClearDirty();
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.drawImage(frame_, getLocalBounds().toFloat());
    bj::drawControls(g, brightonWin_, getLocalBounds().toFloat()); // G43 (S-V26)
}

// G29: Brighton window pixels = the framebuffer's current size
juce::Point<int> Ms20Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Ms20Editor::targetSize() const
{
    if (brightonWin_ == nullptr || getWidth() <= 0 || getHeight() <= 0)
    {
        return {0, 0};
    }
    double scale = juce::Component::getApproximateScaleFactorForComponent(this);
    if (auto* peer = getPeer())
    {
        scale *= peer->getPlatformScaleFactor();
    }
    scale = juce::jlimit(0.25, 8.0, scale);
    return {juce::jlimit(BJ_WIDTH / 4, BJ_WIDTH * 4, juce::roundToInt(getWidth() * scale)),
            juce::jlimit(BJ_HEIGHT / 4, BJ_HEIGHT * 4, juce::roundToInt(getHeight() * scale))};
}

void Ms20Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Ms20Editor::applyPendingResize(bool now)
{
    const auto size = targetSize();
    int fw = 0, fh = 0;
    bjFramebuffer(&fw, &fh);
    if (size.x <= 0 || (size.x == fw && size.y == fh))
    {
        return;
    }
    if (!now)
    {
        if (juce::Time::getMillisecondCounter() - pendingSince_ < (juce::uint32) kResizeSettleMs)
        {
            return;
        }
        if (juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        {
            return; // not in the middle of a drag on the panel (or on the resize corner)
        }
    }
    processor_.syncingToGui = true; // a re-render redraws devices, it does not change them
    bjResize(brightonWin_, size.x, size.y);
    processor_.syncingToGui = false;
    bjLog((juce::String("editor: Brighton at ") + juce::String(size.x) + "x" + juce::String(size.y)).toRawUTF8());
    repaint();
}

void Ms20Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel: brightonMS20.c ms20App panels in
    // 1000-scale: Keyboard at (140,700) size 840x300, Mods
    // at (12,700) size 128x300. In 865x440 pixels: keyboard
    // x>=121, y>=308. Brighton keys latch; make them
    // momentary: mouse-up re-presses to send KEYOFF.
    {
        // BjKeyRegion.h is in native pixels
        int fw = 0, fh = 0;
        bjFramebuffer(&fw, &fh);
        pressWasKeyboard_ =
            bjKeyboardArea(pt.x * BJ_WIDTH / juce::jmax(1, fw), pt.y * BJ_HEIGHT / juce::jmax(1, fh)) != 0;
    }
    int button = e.mods.isRightButtonDown() ? 3 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void Ms20Editor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary panel keyboard: Brighton keys toggle on
        // press and ignore release, so re-press the same key
        // to switch it off (KEYOFF). Without this a clicked
        // key drones forever.
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void Ms20Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Ms20Editor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
    {
        repaint();
    }
}

void Ms20Editor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        const juce::String key = juce::String(s.param) + "@" + juce::String(s.panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, s.panel, s.device, s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f) : v * s.scale);
            lastSynced_[key] = v;
        }
    }
    processor_.syncingToGui = false;
}

void Ms20Editor::timerCallback()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    bjPump(brightonWin_);
    applyPendingResize(false);
    if (!juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
    {
        syncParamsToGui();
    }
    if (bjFramebufferDirty())
    {
        repaint();
    }
}

// P4.7 presets: the memories' device values back to host parameters (BjPresets.h)
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    return bj::presetMap(kDeviceSync);
}

// P4.7 S-V20: the Schematic view's routing, from voice/voices/ms20_voice.cpp (parameter ids d0..d78 = panel devices).
// Patch output device d40 + o holds the input it feeds (1..17, 0 = unpatched); a patched input replaces its normal.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "MS-20";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 0.0f, {}, {"cv", "gate"}, "General"),
        block("mg", "MG", U::Lfo, Shape::Triangle, 0.0f, 2.6f, {}, {"shaped", "pulse"}, "LFO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 0.0f, 5.2f, {}, {"pink", "white"}, ""),
        block("extin", "EXT IN", U::Other, Shape::Box, 0.0f, 7.2f, {}, {"out"}, "ESP"),
        block("sh", "S&H", U::Other, Shape::Box, 3.6f, 5.4f, {"in", "clock"}, {"out"}, ""),
        block("eg1", "EG 1", U::Env, Shape::Env, 3.6f, 0.0f, {"gate"}, {"out", "rev"}, "ENV 1"),
        block("eg2", "EG 2", U::Env, Shape::Env, 3.6f, 2.4f, {"gate"}, {"out", "rev"}, "ENV 2"),
        block("esp", "ESP", U::Other, Shape::Box, 3.6f, 8.0f, {"sig"}, {"out", "bp", "cv", "env", "trig"}, "ESP"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 7.2f, 0.0f, {"kbd", "fm", "cv", "pwm"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 7.2f, 3.2f, {"kbd", "fm", "cv", "freq", "ring"}, {"out"},
              "VCO 2"),
        block("mixer", "MIXER", U::Mix, Shape::Triangle, 10.8f, 1.4f, {"vco 1", "vco 2", "ext"}, {"out"}, "MIX"),
        block("hpf", "HPF", U::Vcf, Shape::Triangle, 14.0f, 1.0f, {"in", "mod", "cv"}, {"out"}, "VCF"),
        block("lpf", "LPF", U::Vcf, Shape::Triangle, 17.2f, 1.0f, {"in", "mod", "cv"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 20.4f, 1.0f, {"in", "gain", "cv"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 23.6f, 1.5f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "cv", "vco1", "kbd",
             {{"d40", '!', 9},
              {"d41", '!', 9},
              {"d42", '!', 9},
              {"d43", '!', 9},
              {"d44", '!', 9},
              {"d45", '!', 9},
              {"d46", '!', 9},
              {"d47", '!', 9},
              {"d48", '!', 9},
              {"d49", '!', 9},
              {"d50", '!', 9},
              {"d51", '!', 9},
              {"d52", '!', 9},
              {"d53", '!', 9},
              {"d54", '!', 9},
              {"d55", '!', 9}},
             "keyboard CV (KBD CV IN unpatched)", "Patch"),
        edge("keys", "cv", "vco2", "kbd",
             {{"d40", '!', 9},
              {"d41", '!', 9},
              {"d42", '!', 9},
              {"d43", '!', 9},
              {"d44", '!', 9},
              {"d45", '!', 9},
              {"d46", '!', 9},
              {"d47", '!', 9},
              {"d48", '!', 9},
              {"d49", '!', 9},
              {"d50", '!', 9},
              {"d51", '!', 9},
              {"d52", '!', 9},
              {"d53", '!', 9},
              {"d54", '!', 9},
              {"d55", '!', 9}},
             "keyboard CV (KBD CV IN unpatched)", "Patch"),
        edge("keys", "gate", "eg1", "gate",
             {{"d40", '!', 10}, {"d41", '!', 10}, {"d42", '!', 10}, {"d43", '!', 10}, {"d44", '!', 10},
              {"d45", '!', 10}, {"d46", '!', 10}, {"d47", '!', 10}, {"d48", '!', 10}, {"d49", '!', 10},
              {"d50", '!', 10}, {"d51", '!', 10}, {"d52", '!', 10}, {"d53", '!', 10}, {"d54", '!', 10},
              {"d55", '!', 10}, {"d40", '!', 7},  {"d41", '!', 7},  {"d42", '!', 7},  {"d43", '!', 7},
              {"d44", '!', 7},  {"d45", '!', 7},  {"d46", '!', 7},  {"d47", '!', 7},  {"d48", '!', 7},
              {"d49", '!', 7},  {"d50", '!', 7},  {"d51", '!', 7},  {"d52", '!', 7},  {"d53", '!', 7},
              {"d54", '!', 7},  {"d55", '!', 7}},
             "keyboard trigger (KBD TRIG IN, EG1 CTRL IN unpatched)", "Patch"),
        edge("keys", "gate", "eg2", "gate",
             {{"d40", '!', 10}, {"d41", '!', 10}, {"d42", '!', 10}, {"d43", '!', 10}, {"d44", '!', 10},
              {"d45", '!', 10}, {"d46", '!', 10}, {"d47", '!', 10}, {"d48", '!', 10}, {"d49", '!', 10},
              {"d50", '!', 10}, {"d51", '!', 10}, {"d52", '!', 10}, {"d53", '!', 10}, {"d54", '!', 10},
              {"d55", '!', 10}, {"d40", '!', 8},  {"d41", '!', 8},  {"d42", '!', 8},  {"d43", '!', 8},
              {"d44", '!', 8},  {"d45", '!', 8},  {"d46", '!', 8},  {"d47", '!', 8},  {"d48", '!', 8},
              {"d49", '!', 8},  {"d50", '!', 8},  {"d51", '!', 8},  {"d52", '!', 8},  {"d53", '!', 8},
              {"d54", '!', 8},  {"d55", '!', 8}},
             "keyboard trigger (KBD TRIG IN, EG2 TRIG IN unpatched)", "Patch"),
        edge("mg", "shaped", "vco1", "fm",
             {{"d10", '>', 0},
              {"d40", '!', 1},
              {"d41", '!', 1},
              {"d42", '!', 1},
              {"d43", '!', 1},
              {"d44", '!', 1},
              {"d45", '!', 1},
              {"d46", '!', 1},
              {"d47", '!', 1},
              {"d48", '!', 1},
              {"d49", '!', 1},
              {"d50", '!', 1},
              {"d51", '!', 1},
              {"d52", '!', 1},
              {"d53", '!', 1},
              {"d54", '!', 1},
              {"d55", '!', 1}},
             "FM MG/TEXT (TOTAL unpatched)", "LFO"),
        edge("mg", "shaped", "vco2", "fm",
             {{"d10", '>', 0},
              {"d40", '!', 1},
              {"d41", '!', 1},
              {"d42", '!', 1},
              {"d43", '!', 1},
              {"d44", '!', 1},
              {"d45", '!', 1},
              {"d46", '!', 1},
              {"d47", '!', 1},
              {"d48", '!', 1},
              {"d49", '!', 1},
              {"d50", '!', 1},
              {"d51", '!', 1},
              {"d52", '!', 1},
              {"d53", '!', 1},
              {"d54", '!', 1},
              {"d55", '!', 1}},
             "FM MG/TEXT (TOTAL unpatched)", "LFO"),
        edge("eg1", "out", "vco1", "fm", {{"d11", '>', 0}}, "FM EG1/EXT", "ENV 1"),
        edge("eg1", "out", "vco2", "fm", {{"d11", '>', 0}}, "FM EG1/EXT", "ENV 1"),
        edge("mg", "shaped", "vco1", "pwm", {{"d0", '=', 3}}, "VCO1 Waveform PWM", "VCO 1"),
        edge("vco1", "out", "vco2", "ring", {{"d4", '=', 0}}, "VCO2 Waveform ring (VCO1 x VCO2)", "VCO 2"),
        edge("vco1", "out", "mixer", "vco 1", {{"d8", '>', 0}}, "Mixer VCO1", ""),
        edge("vco2", "out", "mixer", "vco 2", {{"d9", '>', 0}}, "Mixer VCO2", ""),
        edge("mixer", "out", "hpf", "in", {}, "", ""),
        edge("hpf", "out", "lpf", "in", {}, "", ""),
        edge("mg", "shaped", "hpf", "mod", {{"d14", '>', 0}}, "HPF FcM MG/TEXT", ""),
        edge("eg2", "out", "hpf", "mod", {{"d15", '>', 0}}, "HPF FcM EG2/EXT", ""),
        edge("mg", "shaped", "lpf", "mod", {{"d18", '>', 0}}, "LPF FcM MG/TEXT", ""),
        edge("eg2", "out", "lpf", "mod", {{"d19", '>', 0}}, "LPF FcM EG2/EXT", ""),
        edge("lpf", "out", "vca", "in",
             {{"d40", '!', 14},
              {"d41", '!', 14},
              {"d42", '!', 14},
              {"d43", '!', 14},
              {"d44", '!', 14},
              {"d45", '!', 14},
              {"d46", '!', 14},
              {"d47", '!', 14},
              {"d48", '!', 14},
              {"d49", '!', 14},
              {"d50", '!', 14},
              {"d51", '!', 14},
              {"d52", '!', 14},
              {"d53", '!', 14},
              {"d54", '!', 14},
              {"d55", '!', 14}},
             "normalled (VCA IN unpatched)", "Patch"),
        edge("eg2", "out", "vca", "gain", {}, "EG2 opens the VCA (velocity on the level)", ""),
        edge("vca", "out", "out", "in", {{"d35", '>', 0}}, "Volume", "OUT"),
        edge("noise", "white", "sh", "in",
             {{"d40", '!', 13},
              {"d41", '!', 13},
              {"d42", '!', 13},
              {"d43", '!', 13},
              {"d44", '!', 13},
              {"d45", '!', 13},
              {"d46", '!', 13},
              {"d47", '!', 13},
              {"d48", '!', 13},
              {"d49", '!', 13},
              {"d50", '!', 13},
              {"d51", '!', 13},
              {"d52", '!', 13},
              {"d53", '!', 13},
              {"d54", '!', 13},
              {"d55", '!', 13}},
             "white noise (S&H IN unpatched)", "Patch"),
        edge("mg", "pulse", "sh", "clock",
             {{"d40", '!', 12},
              {"d41", '!', 12},
              {"d42", '!', 12},
              {"d43", '!', 12},
              {"d44", '!', 12},
              {"d45", '!', 12},
              {"d46", '!', 12},
              {"d47", '!', 12},
              {"d48", '!', 12},
              {"d49", '!', 12},
              {"d50", '!', 12},
              {"d51", '!', 12},
              {"d52", '!', 12},
              {"d53", '!', 12},
              {"d54", '!', 12},
              {"d55", '!', 12}},
             "MG pulse (S&H CLOCK unpatched)", "Patch"),
        edge("extin", "out", "esp", "sig",
             {{"d40", '!', 17},
              {"d41", '!', 17},
              {"d42", '!', 17},
              {"d43", '!', 17},
              {"d44", '!', 17},
              {"d45", '!', 17},
              {"d46", '!', 17},
              {"d47", '!', 17},
              {"d48", '!', 17},
              {"d49", '!', 17},
              {"d50", '!', 17},
              {"d51", '!', 17},
              {"d52", '!', 17},
              {"d53", '!', 17},
              {"d54", '!', 17},
              {"d55", '!', 17},
              {"d30", '>', 0}},
             "host audio input (ESP SIG IN unpatched), ESP Sig Level", "Patch"),
    };
    struct Port
    {
        const char* block;
        const char* port;
        const char* name;
    };
    static const Port outs[16] = {
        {"mg", "shaped", "MG OUT"},        {"mg", "pulse", "MG OUT Pulse"},   {"eg1", "out", "ENV1 OUT"},
        {"eg1", "rev", "ENV1 REV OUT"},    {"eg2", "rev", "ENV2 REV OUT"},    {"keys", "cv", "KBD CV OUT"},
        {"keys", "gate", "KBD TRIG OUT"},  {"sh", "out", "S&H OUT"},          {"vca", "out", "VCA OUT"},
        {"noise", "pink", "Noise Pink"},   {"noise", "white", "Noise White"}, {"esp", "out", "ESP OUT"},
        {"esp", "bp", "ESP Bandpass OUT"}, {"esp", "cv", "ESP CV OUT"},       {"esp", "env", "ESP Env OUT"},
        {"esp", "trig", "ESP Trig OUT"}};
    struct Dest
    {
        int input;
        const char* name;
        const char* block;
        const char* port;
        const char* level;
    };
    static const Dest dests[] = {
        {1, "TOTAL", "vco1", "fm", "d10"},           {1, "TOTAL", "vco2", "fm", "d10"},
        {2, "VCO2 FREQ", "vco2", "freq", nullptr},   {3, "EXT IN", "mixer", "ext", nullptr},
        {4, "HPF Cutoff", "hpf", "cv", nullptr},     {5, "LPF Cutoff", "lpf", "cv", nullptr},
        {6, "VCA Gain", "vca", "cv", nullptr},       {7, "EG1 Ctrl In", "eg1", "gate", nullptr},
        {8, "EG2 Trig In", "eg2", "gate", nullptr},  {9, "KBD CV In", "vco1", "kbd", nullptr},
        {9, "KBD CV In", "vco2", "kbd", nullptr},    {10, "KBD Trig In", "eg1", "gate", nullptr},
        {10, "KBD Trig In", "eg2", "gate", nullptr}, {11, "VCO1+2 CV In", "vco1", "cv", nullptr},
        {11, "VCO1+2 CV In", "vco2", "cv", nullptr}, {12, "S&H Clock", "sh", "clock", nullptr},
        {13, "S&H In", "sh", "in", nullptr},         {14, "VCA In", "vca", "in", nullptr},
        {15, "Aux Trig In", "eg1", "gate", nullptr}, {15, "Aux Trig In", "eg2", "gate", nullptr},
        {16, "Aux CV In", "vco1", "cv", nullptr},    {16, "Aux CV In", "vco2", "cv", nullptr},
        {17, "ESP Sig In", "esp", "sig", "d30"}};
    for (const auto& t : dests)
    {
        for (int o = 0; o < 16; ++o)
        {
            std::vector<Cond> when{{"d" + std::to_string(40 + o), '=', (float) t.input}};
            if (t.level != nullptr)
            {
                when.push_back({t.level, '>', 0});
            }
            d.edges.push_back(onlyWhenOn(edge(outs[o].block, outs[o].port, t.block, t.port, when,
                                              std::string("patch ") + outs[o].name + " to " + t.name, "Patch")));
        }
    }
    d.notes = {"normalled lines are drawn while no patch cord replaces them; patch cords are drawn while patched",
               "the MS-20 engine is finished in Brisbane (Bristol 0.60.11 has the panel only)"};
    return d;
}
