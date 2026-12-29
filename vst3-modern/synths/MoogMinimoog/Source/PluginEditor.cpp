/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjControls.h" // G43
#include "BjPresets.h"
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
    root = bjCacheRoot().getChildFile("bristol-moog-minimoog-brighton");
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

MiniProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Mini panel device index (brightonMini.c
// locations table, devices 0..41). Value scale: device value =
// param * scale. osc3Lfo is inverted (scale -1 handled in
// syncParamsToGui): Bristol device 36 value 0 = OSC3_TRACKING off
// = LFO mode on.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"tune", 0, 1.0f},          {"glide", 1, 1.0f},           {"modMix", 2, 1.0f},
    {"osc1Transpose", 3, 1.0f}, {"osc2Transpose", 4, 1.0f},   {"osc3Transpose", 5, 1.0f},
    {"osc2Tune", 6, 1.0f},      {"osc3Tune", 7, 1.0f},        {"osc1Wave", 8, 1.0f},
    {"osc2Wave", 9, 1.0f},      {"osc3Wave", 10, 1.0f},       {"osc1Mix", 11, 1.0f},
    {"extMix", 12, 1.0f},       {"osc2Mix", 13, 1.0f},        {"noiseMix", 14, 1.0f},
    {"osc3Mix", 15, 1.0f},      {"cutoff", 16, 1.0f},         {"emphasis", 17, 1.0f},
    {"contour", 18, 1.0f},      {"filtAttack", 19, 1.0f},     {"filtDecay", 20, 1.0f},
    {"filtSustain", 21, 1.0f},  {"attack", 22, 1.0f},         {"decay", 23, 1.0f},
    {"sustain", 24, 1.0f},      {"masterVolume", 25, 1.0f},   {"power", 26, 1.0f},
    {"a440", 27, 1.0f},         {"mixOsc1", 28, 1.0f},        {"mixExt", 29, 1.0f},
    {"mixOsc2", 30, 1.0f},      {"mixNoise", 31, 1.0f},       {"mixOsc3", 32, 1.0f},
    {"noisePink", 33, 1.0f},    {"oscMod1", 34, 1.0f},        {"oscMod2", 35, 1.0f},
    {"osc3Lfo", 36, -1.0f},     {"releaseSwitch", 37, 1.0f},  {"multitrig", 38, 1.0f},
    {"filterMod", 39, 1.0f},    {"filterVelocity", 40, 1.0f}, {"filterKbd", 41, 1.0f},
};
} // namespace

MiniEditor::MiniEditor(MiniProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

MiniEditor::~MiniEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void MiniEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Moog Minimoog: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-mini-log.txt in " +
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
juce::Point<int> MiniEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> MiniEditor::targetSize() const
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

void MiniEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void MiniEditor::applyPendingResize(bool now)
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

void MiniEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    // P4.5: ask libbrighton (BRIGHTON_KEY_PANEL) instead of a fixed rectangle.
    pressWasKeyboard_ = bjKeyPanelAt(brightonWin_, pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void MiniEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary panel keyboard: Brighton keys toggle on press and
        // ignore release, and this key panel presses every key the
        // pointer is dragged onto. Re-pressing the first key (porter)
        // left the others on: hanging notes (P4.5). Switch off every
        // key that is still on.
        bjReleaseKeys(brightonWin_, 0);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void MiniEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        bjReleaseKeys(brightonWin_, 1); // glide: only the key under the pointer stays on
    }
    repaint();
}

void MiniEditor::mouseMove(const juce::MouseEvent& e)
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

void MiniEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        auto it = lastSynced_.find(s.param);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, s.device, s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f) : v * s.scale);
            lastSynced_[s.param] = v;
        }
    }
    processor_.syncingToGui = false;
}

void MiniEditor::timerCallback()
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

// P4.7 S-V20: the Minimoog's routing for the Schematic view, from voice/voices/mini_voice.cpp (bristolmm.c).
// Osc 3 tracks the keys, or (Osc 3 LFO) runs at a rate set by the mod wheel; the mod bus is osc 3 blended with
// noise sampled at osc 3's rising zero crossing (Mod knob), times the mod wheel; Osc Mod 1/2 and Filter Mod send it
// to osc 1/2 and the filter. The Mix knobs are the oscillator gains (osc 3's also scales its part of the mod bus).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Minimoog";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.2f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 3.4f, 0.0f, {"pitch", "fm"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 3.4f, 2.4f, {"pitch", "fm"}, {"out"}, "VCO 2"),
        block("vco3", "VCO 3", U::Vco, Shape::Triangle, 3.4f, 4.8f, {"pitch", "rate"}, {"out"}, "VCO 3"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.4f, 7.4f, {}, {"out"}, "NOISE"),
        block("mod", "MOD BUS", U::Lfo, Shape::Triangle, 6.8f, 6.4f, {"osc3", "s&h", "wheel"}, {"out"}, "MOD"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 6.8f, 0.6f, {"osc1", "osc2", "osc3", "noise"}, {"out"}, "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 10.2f, 1.4f, {"in", "cutoff", "key"}, {"out"}, "VCF"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 6.9f, 3.9f, {"gate"}, {"out"}, "ENV VCF"),
        block("aenv", "ENV", U::Env, Shape::Env, 10.2f, 4.4f, {"gate", "vel"}, {"out"}, "ENV"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 13.4f, 1.4f, {"in", "cv"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 16.4f, 1.9f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco1", "pitch"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("keys", "pitch", "vco3", "pitch", {{"osc3Lfo", '=', 0}}, "Osc 3 LFO off: osc 3 follows the keys", "VCO 3"),
        edge("keys", "wheel", "vco3", "rate", {{"osc3Lfo", '=', 1}}, "Osc 3 LFO on: the mod wheel sets osc 3's rate",
             "VCO 3"),
        edge("keys", "wheel", "mod", "wheel", {}, "Mod wheel: amount of the mod bus"),
        edge("vco3", "out", "mod", "osc3", {{"modMix", '<', 1}, {"osc3Mix", '>', 0}}, "Mod knob towards osc 3"),
        edge("noise", "out", "mod", "s&h", {{"modMix", '>', 0}}, "Mod knob towards noise (sample and hold)"),
        edge("mod", "out", "vco1", "fm", {{"oscMod1", '=', 1}}, "Osc Mod 1", "VCO"),
        edge("mod", "out", "vco2", "fm", {{"oscMod2", '=', 1}}, "Osc Mod 2", "VCO"),
        edge("mod", "out", "vcf", "cutoff", {{"filterMod", '=', 1}}, "Filter Mod"),
        edge("vco1", "out", "mix", "osc1", {{"mixOsc1", '=', 1}, {"osc1Mix", '>', 0}}, "Mix Osc1 and Osc1 Mix"),
        edge("vco2", "out", "mix", "osc2", {{"mixOsc2", '=', 1}, {"osc2Mix", '>', 0}}, "Mix Osc2 and Osc2 Mix"),
        edge("vco3", "out", "mix", "osc3", {{"mixOsc3", '=', 1}, {"osc3Mix", '>', 0}}, "Mix Osc3 and Osc3 Mix"),
        edge("noise", "out", "mix", "noise", {{"mixNoise", '=', 1}, {"noiseMix", '>', 0}}, "Mix Noise and Noise Mix"),
        edge("mix", "out", "vcf", "in"),
        edge("fenv", "out", "vcf", "cutoff", {{"contour", '>', 0}}, "Filter Contour (amount)"),
        edge("keys", "pitch", "vcf", "key", {{"filterVelocity", '=', 1}},
             "Filter key tracking (switch \"Filter Velocity\")"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {{"filterKbd", '=', 1}}, "Velocity on the loudness (switch \"Filter KBD\")",
             "VCF"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "out", "in", {{"power", '=', 1}, {"masterVolume", '>', 0}}, "On/Off and Master Volume"),
    };
    d.notes = {"Mix Ext: no external input in the plugin",
               "the switch names \"Filter Velocity\" / \"Filter KBD\" are as in Bristol"};
    return d;
}
