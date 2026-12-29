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
    root = bjCacheRoot().getChildFile("bristol-korg-mono-poly-brighton");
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

MonoPolyProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Mono/Poly panel device index
// (brightonPoly.c locations table, devices 0..55; raw APVTS
// values are in device units, stepped devices raw 0..3/0..2).
// Memory/MIDI buttons (56..73) are Brighton-internal.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"osc1Wave", 0, 0, 1.0f},      {"osc1Transpose", 0, 1, 1.0f},
    {"osc1Gain", 0, 2, 1.0f},      {"osc2Tune", 0, 3, 1.0f},
    {"osc2Wave", 0, 4, 1.0f},      {"osc2Transpose", 0, 5, 1.0f},
    {"osc2Gain", 0, 6, 1.0f},      {"osc3Tune", 0, 7, 1.0f},
    {"osc3Wave", 0, 8, 1.0f},      {"osc3Transpose", 0, 9, 1.0f},
    {"osc3Gain", 0, 10, 1.0f},     {"osc4Tune", 0, 11, 1.0f},
    {"osc4Wave", 0, 12, 1.0f},     {"osc4Transpose", 0, 13, 1.0f},
    {"osc4Gain", 0, 14, 1.0f},     {"cutoff", 0, 15, 1.0f},
    {"resonance", 0, 16, 1.0f},    {"vcfEnv", 0, 17, 1.0f},
    {"vcfKbd", 0, 18, 1.0f},       {"vcfAttack", 0, 19, 1.0f},
    {"vcfDecay", 0, 20, 1.0f},     {"vcfSustain", 0, 21, 1.0f},
    {"vcfRelease", 0, 22, 1.0f},   {"vcaAttack", 0, 23, 1.0f},
    {"vcaDecay", 0, 24, 1.0f},     {"vcaSustain", 0, 25, 1.0f},
    {"vcaRelease", 0, 26, 1.0f},   {"volume", 0, 27, 1.0f},
    {"arpegMode", 0, 28, 1.0f},    {"mg1Rate", 0, 29, 1.0f},
    {"mg1Wave", 0, 30, 1.0f},      {"mg2Rate", 0, 31, 1.0f},
    {"pwSource", 0, 32, 1.0f},     {"pwmDepth", 0, 33, 1.0f},
    {"pw", 0, 34, 1.0f},           {"xmod", 0, 35, 1.0f},
    {"modFreq", 0, 36, 1.0f},      {"modSource", 0, 37, 1.0f},
    {"modMode", 0, 38, 1.0f},      {"modSingle", 0, 39, 1.0f},
    {"glide", 0, 40, 1.0f},        {"detune", 0, 41, 1.0f},
    {"transpose", 0, 42, 1.0f},    {"noise", 0, 43, 1.0f},
    {"multiTrigger", 0, 44, 1.0f}, {"damp", 0, 45, 1.0f},
    {"fx", 0, 46, 1.0f},           {"masterTuning", 0, 47, 1.0f},
    {"bendDepth", 0, 48, 1.0f},    {"bendDest", 0, 49, 1.0f},
    {"modDepth", 0, 50, 1.0f},     {"modDest", 0, 51, 1.0f},
    {"hold", 0, 52, 1.0f},         {"modeMono", 0, 53, 1.0f},
    {"modePoly", 0, 54, 1.0f},     {"modeShare", 0, 55, 1.0f},
};
} // namespace

MonoPolyEditor::MonoPolyEditor(MonoPolyProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

MonoPolyEditor::~MonoPolyEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void MonoPolyEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Korg Mono-Poly: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-korg-mono-poly-log.txt in " +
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
juce::Point<int> MonoPolyEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> MonoPolyEditor::targetSize() const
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

void MonoPolyEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void MonoPolyEditor::applyPendingResize(bool now)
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

void MonoPolyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (150,620,845,350) in 1000-scale; in
    // 750x400 pixels: x>=113, y>=248. The Mods panel (bend/mod
    // wheels, 15,620,135,350) is left of it at x<113 and must
    // stay free of the momentary re-press.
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

void MonoPolyEditor::mouseUp(const juce::MouseEvent& e)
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

void MonoPolyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void MonoPolyEditor::mouseMove(const juce::MouseEvent& e)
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

void MonoPolyEditor::syncParamsToGui()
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

void MonoPolyEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/monopoly_voice.cpp. EFFECTS = X-Mod / Sync from VCO 1
// (Single: on VCO 2..4; Double: VCO 1 on 2, VCO 3 on 4), plus the Mod Source envelope on the same targets.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Mono/Poly";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 5.0f, {}, {"pitch", "gate", "vel", "wheel", "bend"},
              "General"),
        block("mg1", "MG 1", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO 1"),
        block("mg2", "MG 2", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {}, {"out"}, "LFO"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 10.6f, {}, {"out"}, "NOISE"),
        block("pwm", "PWM", U::Lfo, Shape::Triangle, 6.4f, 0.0f, {"mg 2", "mg 1", "env"}, {"out"}, "VCO"),
        block("mgw", "MG WHEEL", U::Lfo, Shape::Triangle, 6.4f, 3.0f, {"mg 1", "wheel"}, {"out"}, "MOD"),
        block("fxb", "EFFECTS", U::Lfo, Shape::Triangle, 6.4f, 5.6f, {"vco 1", "vco 3", "env", "wheel"}, {"out"},
              "MOD"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 9.6f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 9.6f, 2.6f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 2"),
        block("vco3", "VCO 3", U::Vco, Shape::Triangle, 9.6f, 5.2f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 3"),
        block("vco4", "VCO 4", U::Vco, Shape::Triangle, 9.6f, 7.8f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 4"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 12.8f, 0.6f,
              {"vco 1", "vco 2", "vco 3", "vco 4", "noise", "env", "mg", "bend", "key"}, {"out"}, "VCF"),
        block("aenv", "ENV VCA", U::Env, Shape::Env, 12.8f, 7.2f, {"gate", "vel"}, {"out"}, "ENV VCA"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 16.0f, 2.6f, {"in", "cv"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 19.2f, 3.1f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("mg2", "out", "pwm", "mg 2", {{"pwSource", '=', 0}, {"pwmDepth", '>', 0}}, "PW Source MG2, PWM Depth"),
        edge("mg1", "out", "pwm", "mg 1", {{"pwSource", '=', 1}, {"pwmDepth", '>', 0}}, "PW Source MG1, PWM Depth"),
        edge("fenv", "out", "pwm", "env", {{"pwSource", '=', 2}, {"pwmDepth", '>', 0}}, "PW Source Env, PWM Depth"),
        edge("mg1", "out", "mgw", "mg 1"),
        edge("keys", "wheel", "mgw", "wheel", {{"modDepth", '>', 0}}, "Mod Wheel Depth"),
        edge("vco1", "out", "fxb", "vco 1", {}, "X-Mod / Sync source"),
        edge("vco3", "out", "fxb", "vco 3", {{"modSingle", '=', 1}}, "Mod Double: VCO 3 modulates VCO 4", "MOD"),
        edge("fenv", "out", "fxb", "env", {{"modSource", '=', 0}, {"modFreq", '>', 0}}, "Mod Source Env, Mod Freq",
             "MOD"),
        edge("mgw", "out", "fxb", "wheel", {{"modDest", '=', 2}}, "Mod Wheel Destination VCO (the effect targets)"),
        edge("mgw", "out", "vcf", "mg", {{"modDest", '=', 0}}, "Mod Wheel Destination VCF"),
        edge("keys", "bend", "vcf", "bend", {{"bendDest", '=', 0}, {"bendDepth", '>', 0}},
             "Bend Destination VCF, Bend Depth", "Bend"),
        edge("fenv", "out", "vcf", "env", {{"vcfEnv", '>', 0}}, "VCF Env"),
        edge("keys", "pitch", "vcf", "key", {{"vcfKbd", '>', 0}}, "VCF Keyboard (key tracking)"),
        edge("noise", "out", "vcf", "noise", {{"noise", '>', 0}}, "Noise"),
        edge("keys", "pitch", "vco1", "pitch"),
        edge("pwm", "out", "vco1", "pwm", {{"osc1Wave", '=', 2}}, "Osc1 Wave on pulse (PWM)", "VCO 1"),
        edge("mgw", "out", "vco1", "fm", {{"modDest", '=', 1}}, "Mod Wheel Destination Pitch", "MOD"),
        edge("vco1", "out", "vcf", "vco 1", {{"osc1Gain", '>', 0}}, "Osc1 Gain"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("pwm", "out", "vco2", "pwm", {{"osc2Wave", '=', 2}}, "Osc2 Wave on pulse (PWM)", "VCO 2"),
        edge("mgw", "out", "vco2", "fm", {{"modDest", '=', 1}}, "Mod Wheel Destination Pitch", "MOD"),
        edge("vco2", "out", "vcf", "vco 2", {{"osc2Gain", '>', 0}}, "Osc2 Gain"),
        edge("keys", "pitch", "vco3", "pitch"),
        edge("pwm", "out", "vco3", "pwm", {{"osc3Wave", '=', 2}}, "Osc3 Wave on pulse (PWM)", "VCO 3"),
        edge("mgw", "out", "vco3", "fm", {{"modDest", '=', 1}}, "Mod Wheel Destination Pitch", "MOD"),
        edge("vco3", "out", "vcf", "vco 3", {{"osc3Gain", '>', 0}}, "Osc3 Gain"),
        edge("keys", "pitch", "vco4", "pitch"),
        edge("pwm", "out", "vco4", "pwm", {{"osc4Wave", '=', 2}}, "Osc4 Wave on pulse (PWM)", "VCO 4"),
        edge("mgw", "out", "vco4", "fm", {{"modDest", '=', 1}}, "Mod Wheel Destination Pitch", "MOD"),
        edge("vco4", "out", "vcf", "vco 4", {{"osc4Gain", '>', 0}}, "Osc4 Gain"),
        edge("fxb", "out", "vco2", "fm", {{"fx", '=', 1}}, "Effects On: X-Mod / Sync (Mod Mode)"),
        edge("fxb", "out", "vco3", "fm", {{"fx", '=', 1}, {"modSingle", '=', 0}},
             "Effects On, Mod Single: X-Mod / Sync"),
        edge("fxb", "out", "vco4", "fm", {{"fx", '=', 1}}, "Effects On: X-Mod / Sync (Mod Mode)"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "out", "in", {{"volume", '>', 0}}, "Volume"),
    };
    d.notes = {"Mode Mono / Poly / Share and Hold (chord arpeggio) set how keys reach the four VCOs",
               "Bend to Pitch / VCO bends the VCOs; Mod Mode picks X-Mod, X-Mod + Sync or Sync"};
    return d;
}
