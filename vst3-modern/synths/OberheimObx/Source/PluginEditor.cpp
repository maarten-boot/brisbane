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
    root = bjCacheRoot().getChildFile("bristol-oberheim-ob-x-brighton");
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

ObxProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton OB-X panel device index
// (brightonOBX.c locations table, devices 0..44; raw APVTS
// values are in device units, transpose 0..5, Osc2 tune 0..47).
// Device 15 is the shared PW knob (oscPWPanel; osc1PW/osc2PW
// are the per-oscillator values obxWaveform routes it to).
// Device 42 Auto is a checkbutton with side effects (and holds
// raw PW2 in memory files), not synced; memory/MIDI buttons
// and Mods narrow/osc2/transpose buttons are Brighton-internal.
// Mods panel (panel 2) device 1 is the mod slider, which
// obxModCallback sends as (2,0) = LFO frequency, synced here.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"glide", 0, 0, 1.0f},         {"unison", 0, 1, 1.0f},        {"osc2Detune", 0, 2, 1.0f},
    {"lfoFreq", 0, 3, 1.0f},       {"lfoSine", 0, 4, 1.0f},       {"lfoSquare", 0, 5, 1.0f},
    {"lfoSH", 0, 6, 1.0f},         {"fmDepth", 0, 7, 1.0f},       {"fmOsc1", 0, 8, 1.0f},
    {"fmOsc2", 0, 9, 1.0f},        {"fmFilt", 0, 10, 1.0f},       {"pwmDepth", 0, 11, 1.0f},
    {"pwmOsc1", 0, 12, 1.0f},      {"pwmOsc2", 0, 13, 1.0f},      {"osc1Transpose", 0, 14, 1.0f},
    {"oscPWPanel", 0, 15, 1.0f},   {"osc2Tune", 0, 16, 1.0f},     {"osc1Saw", 0, 17, 1.0f},
    {"osc1Pulse", 0, 18, 1.0f},    {"crossMod", 0, 19, 1.0f},     {"sync", 0, 20, 1.0f},
    {"osc2Saw", 0, 21, 1.0f},      {"osc2Pulse", 0, 22, 1.0f},    {"cutoff", 0, 23, 1.0f},
    {"resonance", 0, 24, 1.0f},    {"modLevel", 0, 25, 1.0f},     {"mixOsc1", 0, 26, 1.0f},
    {"vcfKbd", 0, 27, 1.0f},       {"mixOsc2Half", 0, 28, 1.0f},  {"mixOsc2Full", 0, 29, 1.0f},
    {"mixNoiseHalf", 0, 30, 1.0f}, {"mixNoiseFull", 0, 31, 1.0f}, {"vcfAttack", 0, 32, 1.0f},
    {"vcfDecay", 0, 33, 1.0f},     {"vcfSustain", 0, 34, 1.0f},   {"vcfRelease", 0, 35, 1.0f},
    {"vcaAttack", 0, 36, 1.0f},    {"vcaDecay", 0, 37, 1.0f},     {"vcaSustain", 0, 38, 1.0f},
    {"vcaRelease", 0, 39, 1.0f},   {"masterVolume", 0, 40, 1.0f}, {"reset", 0, 41, 1.0f},
    {"hold", 0, 43, 1.0f},         {"masterTuning", 0, 44, 1.0f}, {"lfoFreq", 2, 1, 1.0f},
};
} // namespace

ObxEditor::ObxEditor(ObxProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

ObxEditor::~ObxEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void ObxEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Oberheim OB-X: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-oberheim-ob-x-log.txt in " +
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
juce::Point<int> ObxEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> ObxEditor::targetSize() const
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

void ObxEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void ObxEditor::applyPendingResize(bool now)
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

void ObxEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (155,690,854,290) in 1000-scale; in
    // 770x350 pixels: x>=119, y>=242. The Mods panel (bend/mod
    // sliders) is left of it at x<119 and must stay free of the
    // momentary re-press.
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

void ObxEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary panel keyboard: Brighton keys toggle on press
        // and ignore release, so re-press the same key to switch it
        // off. Without this a clicked key drones forever (the
        // "something gets stuck" field report).
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void ObxEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void ObxEditor::mouseMove(const juce::MouseEvent& e)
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

void ObxEditor::syncParamsToGui()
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

void ObxEditor::timerCallback()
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

// P4.7: brightonOBX.c obxLoadMemory (the Load button) sends the stored PW raw to the engine after the load:
// (0,0,(int) param[15]), (1,0,(int) param[42]); handleBrightonMsg sets osc1PW + oscPWPanel and osc2PW = value / 16383.
// Factory files hold either an engine value (obx0: 5342) or a knob position (obx1: 0.71 -> 0, as in Bristol).
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    const float pw1 = (float) (int) slot[15] / 16383.0f, pw2 = (float) (int) slot[42] / 16383.0f;
    set("osc1PW", pw1);
    set("oscPWPanel", pw1);
    set("osc2PW", pw2);
}

// P4.7 S-V20: the Schematic view's routing, from voice/voices/obx_voice.cpp (LFO and noise are global).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "OB-X";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 3.8f, {}, {"pitch", "gate", "vel"}, "General"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.0f, 0.0f, {}, {"out"}, "LFO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.0f, 2.4f, {}, {"out"}, "MIX"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.0f, 4.8f, {"gate"}, {"out"}, "ENV VCF"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 6.0f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 9.0f, 2.4f, {"pitch", "fm", "x-mod", "pwm", "sync"}, {"out"},
              "VCO 2"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 12.0f, 0.0f, {"osc 1", "osc 2", "noise", "env", "lfo", "key"},
              {"out"}, "VCF"),
        block("aenv", "ENV VCA", U::Env, Shape::Env, 12.0f, 5.0f, {"gate", "vel"}, {"out"}, "ENV VCA"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 15.0f, 1.0f, {"in", "cv"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 18.0f, 1.5f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco1", "pitch"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("lfo", "out", "vco1", "fm", {{"fmOsc1", '=', 1}, {"fmDepth", '>', 0}}, "LFO FM Osc1, FM Depth"),
        edge("lfo", "out", "vco2", "fm", {{"fmOsc2", '=', 1}, {"fmDepth", '>', 0}}, "LFO FM Osc2, FM Depth"),
        edge("lfo", "out", "vco1", "pwm", {{"pwmOsc1", '=', 1}, {"pwmDepth", '>', 0}}, "LFO PWM Osc1, PWM Depth"),
        edge("lfo", "out", "vco2", "pwm", {{"pwmOsc2", '=', 1}, {"pwmDepth", '>', 0}}, "LFO PWM Osc2, PWM Depth"),
        edge("vco1", "out", "vco2", "x-mod", {{"crossMod", '=', 1}}, "Cross Modulation (osc 1 on osc 2)", "MOD"),
        edge("vco1", "out", "vco2", "sync", {{"sync", '=', 1}}, "Osc Sync", "VCO"),
        edge("vco1", "out", "vcf", "osc 1", {{"mixOsc1", '=', 1}}, "Mix Osc1"),
        edge("vco2", "out", "vcf", "osc 2", {{"mixOsc2Half", '=', 1}}, "Mix Osc2 Half", "MIX"),
        edge("vco2", "out", "vcf", "osc 2", {{"mixOsc2Full", '=', 1}}, "Mix Osc2 Full", "MIX"),
        edge("noise", "out", "vcf", "noise", {{"mixNoiseHalf", '=', 1}}, "Mix Noise Half"),
        edge("noise", "out", "vcf", "noise", {{"mixNoiseFull", '=', 1}}, "Mix Noise Full"),
        edge("fenv", "out", "vcf", "env", {{"modLevel", '>', 0}}, "VCF Mod Level", "VCF"),
        edge("lfo", "out", "vcf", "lfo", {{"fmFilt", '=', 1}, {"fmDepth", '>', 0}, {"modLevel", '>', 0}},
             "LFO FM Filter, FM Depth, VCF Mod Level"),
        edge("keys", "pitch", "vcf", "key", {{"vcfKbd", '=', 1}}, "VCF Keyboard (key tracking)"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "out", "in", {{"masterVolume", '>', 0}}, "Master Volume"),
    };
    d.notes = {"Unison / Hold set how keys reach the voices; Reset shortens the release"};
    return d;
}
