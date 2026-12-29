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
    root = bjCacheRoot().getChildFile("bristol-juno-brighton");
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

JunoProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Juno panel device index (brightonJuno.c
// locations table). Value scale: device value = param * scale.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"power", 0, 1.0f},        {"pitchBendRange", 1, 1.0f}, {"wheelVcf", 2, 1.0f},     {"tune", 3, 1.0f},
    {"glide", 4, 1.0f},        {"lfoManual", 5, 1.0f},      {"keyTranspose", 6, 1.0f}, {"hold", 7, 1.0f},
    {"lfoRate", 8, 1.0f},      {"lfoDelay", 9, 1.0f},       {"lfoAuto", 10, 1.0f},     {"dcoLfoMod", 11, 1.0f},
    {"pwmAmount", 12, 1.0f},   {"pwmSource", 13, 1.0f},     {"pulse", 14, 1.0f},       {"saw", 15, 1.0f},
    {"noiseLevel", 18, 1.0f},  {"hpf", 19, 1.0f},           {"cutoff", 20, 1.0f},      {"resonance", 21, 1.0f},
    {"envPolarity", 22, 1.0f}, {"envAmt", 23, 1.0f},        {"lfoAmt", 24, 1.0f},      {"keyTrack", 25, 1.0f},
    {"ampGate", 26, 1.0f},     {"level", 27, 1.0f},         {"attack", 28, 1.0f},      {"decay", 29, 1.0f},
    {"sustain", 30, 1.0f},     {"release", 31, 1.0f},       {"arpOn", 35, 1.0f},       {"arpDir", 36, 1.0f},
    {"arpRange", 37, 1.0f},    {"arpRate", 38, 1.0f},
};
} // namespace

JunoEditor::JunoEditor(JunoProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

JunoEditor::~JunoEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void JunoEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol Juno: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-juno-log.txt in " +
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
juce::Point<int> JunoEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> JunoEditor::targetSize() const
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

void JunoEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void JunoEditor::applyPendingResize(bool now)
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

void JunoEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel occupies x>=93, y>=140 in Brighton pixels
    // (mods/wheels panel is x<94); see brightonJuno.c junoApp panels.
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

void JunoEditor::mouseUp(const juce::MouseEvent& e)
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

void JunoEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void JunoEditor::mouseMove(const juce::MouseEvent& e)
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

void JunoEditor::syncParamsToGui()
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
            bjSetDevice(brightonWin_, s.device, v * s.scale);
            lastSynced_[s.param] = v;
        }
    }
    // Chorus buttons I/II/III (devices 32/33/34).
    int chorus = (int) processor_.apvts.getRawParameterValue("chorus")->load();
    float key = (float) chorus;
    auto it = lastSynced_.find("chorus");
    if (it == lastSynced_.end() || it->second != key)
    {
        // Device "to" values are 1/2/4 (brightonJuno.c locations).
        bjSetDevice(brightonWin_, 32, (chorus & 1) ? 1.0f : 0.0f);
        bjSetDevice(brightonWin_, 33, (chorus & 2) ? 2.0f : 0.0f);
        bjSetDevice(brightonWin_, 34, (chorus & 4) ? 4.0f : 0.0f);
        lastSynced_["chorus"] = key;
    }
    // SubOsc: Square button (device 16) gates the slider (device
    // 17) inside Brighton (junoSublevel). The host param is the
    // effective level, so syncing the slider to 0 when Square is
    // off would destroy the slider position. Only push the slider
    // when the effective level is non-zero; Square shows on/off.
    float sub = processor_.apvts.getRawParameterValue("subLevel")->load();
    auto subIt = lastSynced_.find("subButton");
    if (subIt == lastSynced_.end() || subIt->second != sub)
    {
        if (sub > 0.0f)
        {
            bjSetDevice(brightonWin_, 17, sub);
        }
        bjSetDevice(brightonWin_, 16, sub > 0.0f ? 1.0f : 0.0f);
        lastSynced_["subButton"] = sub;
    }
    processor_.syncingToGui = false;
}

void JunoEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/juno_voice.cpp; the chorus is global (processor).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Juno";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 3.6f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate"}, {"out"}, "LFO"),
        block("env", "ENV", U::Env, Shape::Env, 3.2f, 2.6f, {"gate", "vel"}, {"out"}, "ENV"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 5.4f, {}, {"out"}, "NOISE"),
        block("dco", "DCO", U::Vco, Shape::Triangle, 6.4f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO"),
        block("hpf", "HPF", U::Vcf, Shape::Triangle, 9.6f, 0.4f, {"dco", "noise"}, {"out"}, "VCF"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 12.8f, 0.0f, {"in", "env", "lfo", "wheel", "key"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 16.0f, 0.6f, {"in", "env", "gate"}, {"out"}, "VCA"),
        block("fx", "CHORUS", U::Effect, Shape::Triangle, 19.2f, 2.6f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 22.4f, 0.9f, {"in"}, {}, "VCA"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "dco", "pitch"),
        edge("keys", "gate", "env", "gate"),
        edge("keys", "vel", "env", "vel", {}, "Velocity on the envelope"),
        edge("keys", "gate", "lfo", "gate", {{"lfoAuto", '=', 1}},
             "LFO Man/Auto on Auto: the key starts the LFO delay"),
        edge("lfo", "out", "dco", "fm", {{"dcoLfoMod", '>', 0}}, "DCO-LFO Mod"),
        edge("lfo", "out", "dco", "pwm", {{"pwmSource", '=', 1}, {"pwmAmount", '>', 0}}, "PWM Source LFO, PWM Amount"),
        edge("env", "out", "dco", "pwm", {{"pwmSource", '=', 2}, {"pwmAmount", '>', 0}}, "PWM Source ENV, PWM Amount"),
        edge("dco", "out", "hpf", "dco"),
        edge("noise", "out", "hpf", "noise", {{"noiseLevel", '>', 0}}, "Noise Level"),
        edge("hpf", "out", "vcf", "in"),
        edge("env", "out", "vcf", "env", {{"envAmt", '>', 0}}, "Filter Env Amt (Env +/- sets the polarity)"),
        edge("lfo", "out", "vcf", "lfo", {{"lfoAmt", '>', 0}}, "Filter LFO Amt"),
        edge("keys", "wheel", "vcf", "wheel", {{"wheelVcf", '>', 0}}, "VCF Mod (Wheel)"),
        edge("keys", "pitch", "vcf", "key", {{"keyTrack", '>', 0}}, "Filter Key Track"),
        edge("vcf", "out", "vca", "in"),
        edge("env", "out", "vca", "env", {{"ampGate", '=', 0}}, "Amp Env/Gate on Env"),
        edge("keys", "gate", "vca", "gate", {{"ampGate", '=', 1}}, "Amp Env/Gate on Gate", "VCA"),
        edge("vca", "out", "fx", "in", {{"chorus", '!', 0}, {"level", '>', 0}}, "Chorus on, Level"),
        edge("vca", "out", "out", "in", {{"chorus", '=', 0}, {"level", '>', 0}, {"power", '=', 1}},
             "Chorus off, Level, Power"),
        edge("fx", "out", "out", "in", {{"power", '=', 1}}, "Power"),
    };
    d.notes = {"LFO Manual holds the LFO on without a key; the arpeggiator plays the keys"};
    return d;
}
