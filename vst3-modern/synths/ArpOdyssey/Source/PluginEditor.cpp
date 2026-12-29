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
    root = bjCacheRoot().getChildFile("bristol-sequential-odyssey-brighton");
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

OdysseyProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Odyssey panel device index
// (brightonOdyssey.c locations table, devices 0..60; bjSetDevice
// addresses panel 0 and odysseyCallback syncs the alt panel 4).
// Raw APVTS values are in device units except the inverted
// repeat/dual switches (53/54/55/60, scale -1: device 0 = on).
// Transpose (device 1) is Brighton-internal (odysseyTranspose
// sends nothing to the engine; it offsets the panel keyboard),
// so it is not synced. altPanel has no device.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"glide", 0, 1.0f},        {"vco1Fm1", 2, 1.0f},      {"vco1Fm2", 3, 1.0f},      {"vco1Pw", 4, 1.0f},
    {"vco1Pwm", 5, 1.0f},      {"vco1Coarse", 6, 1.0f},   {"vco1Fine", 7, 1.0f},     {"vco1Mod1Sin", 8, 1.0f},
    {"vco1Mod2Sh", 9, 1.0f},   {"vco1PwmSine", 10, 1.0f}, {"vco1Kbd", 11, 1.0f},     {"vco2Fm1", 12, 1.0f},
    {"vco2Fm2", 13, 1.0f},     {"vco2Pw", 14, 1.0f},      {"vco2Pwm", 15, 1.0f},     {"vco2Coarse", 16, 1.0f},
    {"vco2Fine", 17, 1.0f},    {"vco2Mod1Sin", 18, 1.0f}, {"vco2Mod2Sh", 19, 1.0f},  {"vco2PwmSine", 20, 1.0f},
    {"vco2Sync", 21, 1.0f},    {"shMix1", 22, 1.0f},      {"shMix2", 23, 1.0f},      {"shGain", 24, 1.0f},
    {"lfoFreq", 25, 1.0f},     {"shMix1Ramp", 26, 1.0f},  {"shMix2Noise", 27, 1.0f}, {"shTrigKbd", 28, 1.0f},
    {"mix1", 29, 1.0f},        {"mix2", 30, 1.0f},        {"mix3", 31, 1.0f},        {"vcfMod1", 32, 1.0f},
    {"vcfMod2", 33, 1.0f},     {"vcfMod3", 34, 1.0f},     {"vcaEnvLvl", 35, 1.0f},   {"cutoff", 36, 1.0f},
    {"resonance", 37, 1.0f},   {"hpfCutoff", 38, 1.0f},   {"vcaGain", 39, 1.0f},     {"mixNoise", 40, 1.0f},
    {"mixVco1Ramp", 41, 1.0f}, {"mixVco2Ramp", 42, 1.0f}, {"vcfMod1Sh", 43, -1.0f},  {"vcfMod2Sh", 44, 1.0f},
    {"vcfMod3Adsr", 45, 1.0f}, {"vcaAr", 46, 1.0f},       {"attack", 47, 1.0f},      {"decay", 48, 1.0f},
    {"sustain", 49, 1.0f},     {"release", 50, 1.0f},     {"arAttack", 51, 1.0f},    {"arRelease", 52, 1.0f},
    {"adsrRepeat", 53, -1.0f}, {"multitrig", 54, -1.0f},  {"arRepeat", 55, -1.0f},   {"noisePink", 56, 1.0f},
    {"pitchFlat", 57, 1.0f},   {"pitchTrill", 58, 1.0f},  {"pitchSharp", 59, 1.0f},  {"vco2Dual", 60, -1.0f},
};
} // namespace

OdysseyEditor::OdysseyEditor(OdysseyProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

OdysseyEditor::~OdysseyEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void OdysseyEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - ARP Odyssey: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-odyssey-log.txt in " +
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
juce::Point<int> OdysseyEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> OdysseyEditor::targetSize() const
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

void OdysseyEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void OdysseyEditor::applyPendingResize(bool now)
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

void OdysseyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (60,750,900,250) in 1000-scale; in
    // 600x450 pixels: x>=36, y>=338 (memory strip above it).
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

void OdysseyEditor::mouseUp(const juce::MouseEvent& e)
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

void OdysseyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void OdysseyEditor::mouseMove(const juce::MouseEvent& e)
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

void OdysseyEditor::syncParamsToGui()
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

void OdysseyEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/odyssey_voice.cpp. Each two-way switch picks the source
// of one input; the slider next to it sets the amount (both on the edge).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Odyssey";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 5.0f, {}, {"pitch", "gate"}, "General"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 0.0f, {}, {"out"}, "NOISE"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {"s&h in"}, {"sine", "square", "s&h"}, "LFO"),
        block("adsr", "ADSR", U::Env, Shape::Env, 3.2f, 5.2f, {"gate", "repeat"}, {"out"}, "ENV ADSR"),
        block("ar", "AR", U::Env, Shape::Env, 3.2f, 7.6f, {"gate", "repeat"}, {"out"}, "ENV AR"),
        block("genv", "GATE ENV", U::Env, Shape::Env, 3.2f, 10.0f, {"gate"}, {"out"}, "VCA"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 6.4f, 0.0f, {"pitch", "fm 1", "fm 2", "pwm"}, {"ramp", "pulse"},
              "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 6.4f, 3.4f, {"pitch", "fm 1", "fm 2", "pwm", "sync"},
              {"ramp", "pulse"}, "VCO 2"),
        block("ring", "RING MOD", U::Mix, Shape::Triangle, 9.6f, 4.0f, {"a", "b"}, {"out"}, "MIX"),
        block("shmix", "S/H MIXER", U::Mix, Shape::Triangle, 9.6f, 7.0f, {"mix 1", "mix 2"}, {"out"}, "MIX 1"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 0.4f, {"noise/rm", "vco 1", "vco 2"}, {"out"}, "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 16.0f, 0.4f, {"in", "mod 1", "mod 2", "mod 3", "key"}, {"out"},
              "VCF"),
        block("hpf", "HPF", U::Vcf, Shape::Triangle, 19.2f, 0.6f, {"in"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 22.4f, 0.6f, {"in", "s&h", "gate env", "env"}, {"out"}, "VCA"),
        block("out", "OUT", U::Other, Shape::Out, 25.6f, 1.4f, {"in"}, {}, "VCA"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco1", "pitch", {{"vco1Kbd", '=', 1}}, "VCO1 KBD/LFO on KBD: VCO 1 follows the keys",
             "VCO 1"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("keys", "gate", "adsr", "gate"),
        edge("keys", "gate", "ar", "gate"),
        edge("keys", "gate", "genv", "gate"),
        edge("lfo", "square", "adsr", "repeat", {{"adsrRepeat", '=', 1}}, "ADSR Repeat (from the LFO)"),
        edge("lfo", "square", "ar", "repeat", {{"arRepeat", '=', 1}}, "AR Repeat (from the LFO)"),
        edge("vco1", "ramp", "shmix", "mix 1", {{"shMix1Ramp", '=', 1}, {"shMix1", '>', 0}}, "S/H Mix 1 (Ramp)"),
        edge("vco1", "pulse", "shmix", "mix 1", {{"shMix1Ramp", '=', 0}, {"shMix1", '>', 0}}, "S/H Mix 1 (Square)"),
        edge("noise", "out", "shmix", "mix 2", {{"shMix2Noise", '=', 1}, {"shMix2", '>', 0}}, "S/H Mix 2 (Noise)",
             "MIX 2"),
        edge("vco2", "pulse", "shmix", "mix 2", {{"shMix2Noise", '=', 0}, {"shMix2", '>', 0}}, "S/H Mix 2 (VCO 2)",
             "MIX 2"),
        edge("shmix", "out", "lfo", "s&h in", {}, "S/H mixer feeds the sample and hold"),
        edge("lfo", "sine", "vco1", "fm 1", {{"vco1Mod1Sin", '=', 1}, {"vco1Fm1", '>', 0}}, "VCO1 FM 1 (Sine)"),
        edge("lfo", "square", "vco1", "fm 1", {{"vco1Mod1Sin", '=', 0}, {"vco1Fm1", '>', 0}}, "VCO1 FM 1 (Square)"),
        edge("lfo", "s&h", "vco1", "fm 2", {{"vco1Mod2Sh", '=', 1}, {"vco1Fm2", '>', 0}}, "VCO1 FM 2 (S/H)"),
        edge("adsr", "out", "vco1", "fm 2", {{"vco1Mod2Sh", '=', 0}, {"vco1Fm2", '>', 0}}, "VCO1 FM 2 (ADSR)"),
        edge("lfo", "sine", "vco1", "pwm", {{"vco1PwmSine", '=', 1}, {"vco1Pwm", '>', 0}}, "VCO1 PWM (Sine)"),
        edge("adsr", "out", "vco1", "pwm", {{"vco1PwmSine", '=', 0}, {"vco1Pwm", '>', 0}}, "VCO1 PWM (ADSR)"),
        edge("lfo", "sine", "vco2", "fm 1", {{"vco2Mod1Sin", '=', 1}, {"vco2Fm1", '>', 0}}, "VCO2 FM 1 (Sine)"),
        edge("shmix", "out", "vco2", "fm 1", {{"vco2Mod1Sin", '=', 0}, {"vco2Fm1", '>', 0}}, "VCO2 FM 1 (S/H mixer)",
             "VCO 2"),
        edge("lfo", "s&h", "vco2", "fm 2", {{"vco2Mod2Sh", '=', 1}, {"vco2Fm2", '>', 0}}, "VCO2 FM 2 (S/H)"),
        edge("adsr", "out", "vco2", "fm 2", {{"vco2Mod2Sh", '=', 0}, {"vco2Fm2", '>', 0}}, "VCO2 FM 2 (ADSR)"),
        edge("lfo", "sine", "vco2", "pwm", {{"vco2PwmSine", '=', 1}, {"vco2Pwm", '>', 0}}, "VCO2 PWM (Sine)"),
        edge("adsr", "out", "vco2", "pwm", {{"vco2PwmSine", '=', 0}, {"vco2Pwm", '>', 0}}, "VCO2 PWM (ADSR)"),
        edge("vco1", "ramp", "vco2", "sync", {{"vco2Sync", '=', 1}}, "VCO2 Sync (to VCO 1)", "VCO 2"),
        edge("vco1", "pulse", "ring", "a"),
        edge("vco2", "pulse", "ring", "b"),
        edge("noise", "out", "mix", "noise/rm", {{"mixNoise", '=', 1}, {"mix1", '>', 0}},
             "Mix Noise/RM on Noise, Mix 1 Level"),
        edge("ring", "out", "mix", "noise/rm", {{"mixNoise", '=', 0}, {"mix1", '>', 0}},
             "Mix Noise/RM on RM, Mix 1 Level"),
        edge("vco1", "ramp", "mix", "vco 1", {{"mixVco1Ramp", '=', 1}, {"mix2", '>', 0}}, "Mix VCO1 Ramp, Mix 2 Level"),
        edge("vco1", "pulse", "mix", "vco 1", {{"mixVco1Ramp", '=', 0}, {"mix2", '>', 0}},
             "Mix VCO1 Square, Mix 2 Level"),
        edge("vco2", "ramp", "mix", "vco 2", {{"mixVco2Ramp", '=', 1}, {"mix3", '>', 0}}, "Mix VCO2 Ramp, Mix 3 Level"),
        edge("vco2", "pulse", "mix", "vco 2", {{"mixVco2Ramp", '=', 0}, {"mix3", '>', 0}},
             "Mix VCO2 Square, Mix 3 Level"),
        edge("mix", "out", "vcf", "in"),
        edge("keys", "pitch", "vcf", "key", {{"vcfMod1Sh", '=', 0}, {"vcfMod1", '>', 0}},
             "VCF Mod 1 (KBD: key tracking)", "VCF"),
        edge("shmix", "out", "vcf", "mod 1", {{"vcfMod1Sh", '=', 1}, {"vcfMod1", '>', 0}}, "VCF Mod 1 (S/H mixer)",
             "VCF"),
        edge("lfo", "s&h", "vcf", "mod 2", {{"vcfMod2Sh", '=', 1}, {"vcfMod2", '>', 0}}, "VCF Mod 2 (S/H)"),
        edge("lfo", "sine", "vcf", "mod 2", {{"vcfMod2Sh", '=', 0}, {"vcfMod2", '>', 0}}, "VCF Mod 2 (LFO sine)"),
        edge("adsr", "out", "vcf", "mod 3", {{"vcfMod3Adsr", '=', 1}, {"vcfMod3", '>', 0}}, "VCF Mod 3 (ADSR)"),
        edge("ar", "out", "vcf", "mod 3", {{"vcfMod3Adsr", '=', 0}, {"vcfMod3", '>', 0}}, "VCF Mod 3 (AR)"),
        edge("vcf", "out", "hpf", "in"),
        edge("hpf", "out", "vca", "in"),
        edge("shmix", "out", "vca", "s&h", {{"shGain", '>', 0}}, "S/H Gain (S/H mixer straight to the VCA)", "VCA"),
        edge("genv", "out", "vca", "gate env", {{"vcaGain", '>', 0}}, "VCA Gain (fixed gate envelope)"),
        edge("ar", "out", "vca", "env", {{"vcaAr", '=', 1}, {"vcaEnvLvl", '>', 0}}, "VCA ADSR/AR on AR, Env Level"),
        edge("adsr", "out", "vca", "env", {{"vcaAr", '=', 0}, {"vcaEnvLvl", '>', 0}}, "VCA ADSR/AR on ADSR, Env Level"),
        edge("vca", "out", "out", "in"),
    };
    d.notes = {"VCO2 Dual: VCO 2 plays the second held key; S/H Trig KBD/LFO: sample on key or LFO",
               "Pitch Trill adds the LFO sine to both VCOs; Alt Panel picks the filter type"};
    return d;
}
