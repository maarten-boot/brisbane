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
    root = bjCacheRoot().getChildFile("bristol-arp-axxe-brighton");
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

AxxeProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Axxe panel device index
// (brightonAxxe.c locations table, devices 0..29). Raw APVTS
// values are in device units except lfoAutoRepeat (device 26,
// scale -1: device 0 = repeat on, axxeAutoTrig). Transpose
// (device 1) is Brighton-internal (axxeTranspose sends nothing
// to the engine; it offsets the panel keyboard), so it is not
// synced.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"glide", 0, 1.0f},       {"vcoSineMod", 2, 1.0f},      {"vcoSquareMod", 3, 1.0f}, {"vcoShMod", 4, 1.0f},
    {"vcoAdsrMod", 5, 1.0f},  {"vcoPw", 6, 1.0f},           {"vcoPwmLfo", 7, 1.0f},    {"vcoPwmAdsr", 8, 1.0f},
    {"lfoFreq", 9, 1.0f},     {"mixNoise", 10, 1.0f},       {"mixRamp", 11, 1.0f},     {"mixPulse", 12, 1.0f},
    {"cutoff", 13, 1.0f},     {"resonance", 14, 1.0f},      {"kbdTrack", 15, 1.0f},    {"vcfSine", 16, 1.0f},
    {"vcfAdsr", 17, 1.0f},    {"vcaGain", 18, 1.0f},        {"vcaAdsr", 19, 1.0f},     {"attack", 20, 1.0f},
    {"decay", 21, 1.0f},      {"sustain", 22, 1.0f},        {"release", 23, 1.0f},     {"noisePink", 24, 1.0f},
    {"multitrig", 25, 1.0f},  {"lfoAutoRepeat", 26, -1.0f}, {"pitchFlat", 27, 1.0f},   {"pitchTrill", 28, 1.0f},
    {"pitchSharp", 29, 1.0f},
};
} // namespace

AxxeEditor::AxxeEditor(AxxeProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

AxxeEditor::~AxxeEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void AxxeEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - ARP Axxe: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-axxe-log.txt in " +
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
juce::Point<int> AxxeEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> AxxeEditor::targetSize() const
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

void AxxeEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void AxxeEditor::applyPendingResize(bool now)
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

void AxxeEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (120,700,800,300) in 1000-scale; in
    // 600x350 pixels: x>=72, y>=245 (memory strip above it,
    // inside the main panel).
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

void AxxeEditor::mouseUp(const juce::MouseEvent& e)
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

void AxxeEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void AxxeEditor::mouseMove(const juce::MouseEvent& e)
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

void AxxeEditor::syncParamsToGui()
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

void AxxeEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/axxe_voice.cpp. The VCO is Bristol's two oscillators
// (ramp, pulse) on one pitch; the VCA mixes a fixed gate envelope (VCA Gain) and the ADSR (VCA ADSR).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Axxe";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.2f, {}, {"pitch", "gate"}, "General"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 0.0f, {}, {"out"}, "MIX"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {"s&h in"}, {"sine", "square", "s&h"}, "LFO"),
        block("env", "ADSR", U::Env, Shape::Env, 3.2f, 5.4f, {"gate"}, {"out"}, "ENV"),
        block("genv", "GATE ENV", U::Env, Shape::Env, 3.2f, 7.8f, {"gate"}, {"out"}, "VCA"),
        block("vco", "VCO", U::Vco, Shape::Triangle, 6.6f, 1.6f, {"pitch", "fm", "trill", "pwm"}, {"ramp", "pulse"},
              "VCO"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 9.8f, 0.6f, {"noise", "ramp", "pulse"}, {"out"}, "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 13.0f, 0.8f, {"in", "mod", "key"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 16.2f, 1.0f, {"in", "gate env", "adsr"}, {"out"}, "VCA"),
        block("out", "OUT", U::Other, Shape::Out, 19.4f, 1.5f, {"in"}, {}, "VCA"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco", "pitch"),
        edge("keys", "pitch", "vcf", "key", {{"kbdTrack", '>', 0}}, "VCF KBD (key tracking)"),
        edge("keys", "gate", "env", "gate"),
        edge("keys", "gate", "genv", "gate"),
        edge("noise", "out", "lfo", "s&h in", {}, "Noise feeds the sample and hold"),
        edge("lfo", "sine", "vco", "fm", {{"vcoSineMod", '>', 0}}, "VCO LFO Sine Mod"),
        edge("lfo", "square", "vco", "fm", {{"vcoSquareMod", '>', 0}}, "VCO LFO Square Mod"),
        edge("lfo", "s&h", "vco", "fm", {{"vcoShMod", '>', 0}}, "VCO S/H Mod"),
        edge("env", "out", "vco", "fm", {{"vcoAdsrMod", '>', 0}}, "VCO ADSR Mod"),
        edge("lfo", "sine", "vco", "trill", {{"pitchTrill", '=', 1}}, "Pitch Trill", "Pitch"),
        edge("lfo", "sine", "vco", "pwm", {{"vcoPwmLfo", '>', 0}}, "VCO PWM LFO"),
        edge("env", "out", "vco", "pwm", {{"vcoPwmAdsr", '>', 0}}, "VCO PWM ADSR"),
        edge("noise", "out", "mix", "noise", {{"mixNoise", '>', 0}}, "Mix Noise"),
        edge("vco", "ramp", "mix", "ramp", {{"mixRamp", '>', 0}}, "Mix VCO Ramp"),
        edge("vco", "pulse", "mix", "pulse", {{"mixPulse", '>', 0}}, "Mix VCO Pulse"),
        edge("mix", "out", "vcf", "in"),
        edge("lfo", "sine", "vcf", "mod", {{"vcfSine", '>', 0}}, "VCF LFO Sine"),
        edge("env", "out", "vcf", "mod", {{"vcfAdsr", '>', 0}}, "VCF ADSR"),
        edge("vcf", "out", "vca", "in"),
        edge("genv", "out", "vca", "gate env", {{"vcaGain", '>', 0}}, "VCA Gain (fixed gate envelope)"),
        edge("env", "out", "vca", "adsr", {{"vcaAdsr", '>', 0}}, "VCA ADSR"),
        edge("vca", "out", "out", "in"),
    };
    d.notes = {"LFO Trig (Auto Repeat) retriggers both envelopes at the LFO Freq rate while a key is held",
               "Pitch Flat / Sharp bend the pitch; Pink/White picks the noise colour"};
    return d;
}
