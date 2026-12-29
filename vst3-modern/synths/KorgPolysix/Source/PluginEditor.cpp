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
    root = bjCacheRoot().getChildFile("bristol-korg-polysix-brighton");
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

PolysixProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Polysix panel device index
// (brightonPoly6.c locations table, devices 0..32; raw APVTS
// values are in device units, stepped devices raw 0..3/0..2).
// Memory/MIDI buttons (33..52) are Brighton-internal.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"masterVolume", 0, 0, 1.0f}, {"masterTuning", 0, 1, 1.0f}, {"bendDepth", 0, 2, 1.0f},
    {"transpose", 0, 3, 1.0f},    {"wave", 0, 4, 1.0f},         {"pwm", 0, 5, 1.0f},
    {"oscTuning", 0, 6, 1.0f},    {"subwave", 0, 7, 1.0f},      {"noise", 0, 8, 1.0f},
    {"lfoFreq", 0, 9, 1.0f},      {"lfoDelay", 0, 10, 1.0f},    {"lfoLevel", 0, 11, 1.0f},
    {"lfoDest", 0, 12, 1.0f},     {"cutoff", 0, 13, 1.0f},      {"resonance", 0, 14, 1.0f},
    {"vcfEnv", 0, 15, 1.0f},      {"vcfKbd", 0, 16, 1.0f},      {"hold", 0, 17, 1.0f},
    {"modeMono", 0, 18, 1.0f},    {"modePoly", 0, 19, 1.0f},    {"vcfAttack", 0, 20, 1.0f},
    {"vcfDecay", 0, 21, 1.0f},    {"vcfSustain", 0, 22, 1.0f},  {"vcfRelease", 0, 23, 1.0f},
    {"vcaAttack", 0, 24, 1.0f},   {"vcaDecay", 0, 25, 1.0f},    {"vcaSustain", 0, 26, 1.0f},
    {"vcaRelease", 0, 27, 1.0f},  {"ampGate", 0, 28, 1.0f},     {"ampGain", 0, 29, 1.0f},
    {"chorusMode", 0, 30, 1.0f},  {"chorusDepth", 0, 31, 1.0f}, {"glide", 0, 32, 1.0f},
};
} // namespace

PolysixEditor::PolysixEditor(PolysixProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

PolysixEditor::~PolysixEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void PolysixEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Korg Polysix: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-korg-polysix-log.txt in " +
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
juce::Point<int> PolysixEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> PolysixEditor::targetSize() const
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

void PolysixEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void PolysixEditor::applyPendingResize(bool now)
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

void PolysixEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (105,550,908,435) in 1000-scale; in
    // 800x240 pixels: x>=84, y>=132. The Mods panel (bend/mod
    // wheels, 15,550,90,435) is left of it at x<84 and must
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

void PolysixEditor::mouseUp(const juce::MouseEvent& e)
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

void PolysixEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void PolysixEditor::mouseMove(const juce::MouseEvent& e)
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

void PolysixEditor::syncParamsToGui()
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

void PolysixEditor::timerCallback()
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

// P4.7: brightonPoly6.c's Load button runs fixModes after the load: mono if memory 18 is set, else poly (the
// processor then clears hold), then poly6Hold sets hold from memory 17. The mode buttons are silent while loading.
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    const bool mono = slot[18] != 0.0f;
    set("modeMono", mono ? 1.0f : 0.0f);
    set("modePoly", mono ? 0.0f : 1.0f);
    set("hold", slot[17] != 0.0f ? 1.0f : 0.0f);
}

// P4.7 S-V20: the Schematic view's routing, from voice/voices/polysix_voice.cpp (MG, PWM LFO and noise are global).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Polysix";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.0f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("mg", "MG", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate", "wheel"}, {"out"}, "LFO"),
        block("pwml", "PWM LFO", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {}, {"out"}, "VCO"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 7.2f, {}, {"out"}, "NOISE"),
        block("vco", "VCO", U::Vco, Shape::Triangle, 6.4f, 0.4f, {"pitch", "fm", "pwm"}, {"osc", "sub"}, "VCO"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 9.6f, 0.4f, {"osc", "sub", "noise", "env", "mg", "key"}, {"out"},
              "VCF"),
        block("aenv", "ENV", U::Env, Shape::Env, 9.6f, 5.2f, {"gate", "vel"}, {"out"}, "ENV"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 12.8f, 1.0f, {"in", "env", "mg"}, {"out"}, "VCA"),
        block("fx", "CHORUS", U::Effect, Shape::Triangle, 16.0f, 1.4f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 19.2f, 1.9f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco", "pitch"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("keys", "gate", "mg", "gate", {}, "Any key starts the MG delay"),
        edge("keys", "wheel", "mg", "wheel", {}, "Mod wheel: MG depth"),
        edge("mg", "out", "vco", "fm", {{"lfoDest", '=', 2}, {"lfoLevel", '>', 0}}, "MG Destination VCO, MG Level"),
        edge("mg", "out", "vcf", "mg", {{"lfoDest", '=', 1}, {"lfoLevel", '>', 0}}, "MG Destination VCF, MG Level"),
        edge("mg", "out", "vca", "mg", {{"lfoDest", '=', 0}, {"lfoLevel", '>', 0}}, "MG Destination VCA, MG Level"),
        edge("pwml", "out", "vco", "pwm", {{"wave", '=', 3}, {"pwm", '>', 0}},
             "OSC Waveform PWM, OSC PWM (rate: Osc Tuning)"),
        edge("vco", "osc", "vcf", "osc"),
        edge("vco", "sub", "vcf", "sub", {{"subwave", '!', 2}}, "Sub Oscillator (1 or 2 octaves down; off)"),
        edge("noise", "out", "vcf", "noise", {{"noise", '>', 0}}, "Noise"),
        edge("fenv", "out", "vcf", "env", {{"vcfEnv", '>', 0}}, "VCF Env"),
        edge("keys", "pitch", "vcf", "key", {{"vcfKbd", '>', 0}}, "VCF Keyboard (key tracking)"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "env", {}, "Amp Env/Gate picks ADSR or gate shape"),
        edge("vca", "out", "fx", "in", {{"masterVolume", '>', 0}, {"ampGain", '>', 0}}, "Master Volume, Amp Gain"),
        edge("fx", "out", "out", "in", {}, "Chorus Mode / Depth (depth 0: dry)"),
    };
    d.notes = {"Mode Mono (unison) / Poly / Hold set how keys reach the voices"};
    return d;
}
