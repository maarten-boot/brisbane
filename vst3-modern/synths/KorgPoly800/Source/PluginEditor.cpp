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
    root = bjCacheRoot().getChildFile("bristol-korg-poly-800-brighton");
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

Poly800Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS -> panel sync. The 64 membrane parameters live in
// synth->mem.param[index] (buttons only select; DataEntry edits),
// so they sync via bjSyncMemParam. Mods volume/tune/bend slider
// are real devices on panel 2 (10/11/12).
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"masterVolume", 2, 10, 1.0f},
    {"masterTuning", 2, 11, 1.0f},
    {"bendDepth", 2, 12, 1.0f},
};
} // namespace

Poly800Editor::Poly800Editor(Poly800Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Poly800Editor::~Poly800Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Poly800Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Korg Poly-800: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-korg-poly-800-log.txt in " +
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
juce::Point<int> Poly800Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Poly800Editor::targetSize() const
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

void Poly800Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Poly800Editor::applyPendingResize(bool now)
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

void Poly800Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (32,550,952,430) in 1000-scale; in
    // 1016x370 pixels: x>=33, y>=204.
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

void Poly800Editor::mouseUp(const juce::MouseEvent& e)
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

void Poly800Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Poly800Editor::mouseMove(const juce::MouseEvent& e)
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

void Poly800Editor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (const auto& d : poly800::kParamDefs)
    {
        float v = processor_.apvts.getRawParameterValue(d.id)->load();
        const juce::String key = juce::String("mem") + juce::String(d.index);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSyncMemParam(d.index, v);
            lastSynced_[key] = v;
        }
    }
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

void Poly800Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/poly800_voice.cpp. Each DCO and the noise have their
// own envelope (DEG 1..3, gain = Level); the switches are stepped, on at 0.5 and up.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Poly-800";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.6f, {}, {"pitch", "gate", "vel"}, "General"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 2.4f, {}, {"out"}, "NOISE"),
        block("deg1", "DEG 1", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "DEG1"),
        block("deg2", "DEG 2", U::Env, Shape::Env, 3.2f, 7.2f, {"gate"}, {"out"}, "DEG2"),
        block("deg3", "DEG 3", U::Env, Shape::Env, 3.2f, 9.6f, {"gate", "vel"}, {"out"}, "DEG3"),
        block("dco1", "DCO 1", U::Vco, Shape::Triangle, 6.4f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1"),
        block("dco2", "DCO 2", U::Vco, Shape::Triangle, 6.4f, 2.6f, {"pitch", "fm", "pwm", "sync"}, {"out"}, "VCO 2"),
        block("vca1", "VCA 1", U::Vca, Shape::Triangle, 9.6f, 0.0f, {"in", "env"}, {"out"}, "VCO 1"),
        block("vca2", "VCA 2", U::Vca, Shape::Triangle, 9.6f, 2.6f, {"in", "env"}, {"out"}, "VCO 2"),
        block("vca3", "VCA N", U::Vca, Shape::Triangle, 9.6f, 5.2f, {"in", "env"}, {"out"}, "NOISE"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 12.8f, 0.6f, {"dco 1", "dco 2", "noise", "env", "lfo", "key"},
              {"out"}, "VCF"),
        block("fx", "CHORUS", U::Effect, Shape::Triangle, 16.0f, 1.4f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 19.2f, 1.9f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "dco1", "pitch"),
        edge("keys", "pitch", "dco2", "pitch", {{"dcoMode", '>', 0.49f}}, "DCO Mode Double: DCO 2 sounds (4 voices)",
             "VCO"),
        edge("keys", "gate", "deg1", "gate"),
        edge("keys", "gate", "deg2", "gate"),
        edge("keys", "gate", "deg3", "gate"),
        edge("keys", "vel", "deg3", "vel", {{"deg3Velocity", '>', 0.49f}}, "DEG3 Velocity"),
        edge("lfo", "out", "dco1", "fm", {{"lfoDco", '>', 0}, {"dco2Sync", '<', 0.5f}}, "LFO DCO (sync off: DCO 1)",
             "LFO"),
        edge("lfo", "out", "dco2", "fm", {{"lfoDco", '>', 0}, {"dco2Sync", '>', 0.49f}}, "LFO DCO (sync on: DCO 2)",
             "LFO"),
        edge("lfo", "out", "dco1", "pwm", {{"dco1Pwm", '>', 0}}, "DCO1 PWM"),
        edge("lfo", "out", "dco2", "pwm", {{"dco1Pwm", '>', 0}}, "DCO1 PWM (Bristol applies it to both DCOs)", "VCO 1"),
        edge("dco1", "out", "dco2", "sync", {{"dco2Sync", '>', 0.49f}}, "DCO2 Sync"),
        edge("dco1", "out", "vca1", "in"),
        edge("dco2", "out", "vca2", "in"),
        edge("noise", "out", "vca3", "in", {{"noise", '>', 0}}, "Noise"),
        edge("deg1", "out", "vca1", "env"),
        edge("deg2", "out", "vca2", "env"),
        edge("deg3", "out", "vca3", "env"),
        edge("vca1", "out", "vcf", "dco 1", {{"dco1Level", '>', 0}}, "DCO1 Level"),
        edge("vca2", "out", "vcf", "dco 2", {{"dcoMode", '>', 0.49f}, {"dco2Level", '>', 0}},
             "DCO Mode Double, DCO2 Level"),
        edge("vca3", "out", "vcf", "noise"),
        edge("deg3", "out", "vcf", "env", {{"vcfEnvAmount", '>', 0}}, "VCF Env Amount (Env Polarity sets the sign)"),
        edge("lfo", "out", "vcf", "lfo", {{"lfoVcf", '>', 0}}, "LFO VCF"),
        edge("keys", "pitch", "vcf", "key", {{"vcfKbd", '>', 0}}, "VCF KBD Track"),
        edge("vcf", "out", "fx", "in", {}, "Chorus On/Off and Chorus Amount (off: dry)"),
        edge("fx", "out", "out", "in", {{"masterVolume", '>', 0}}, "Master Volume"),
    };
    d.notes = {"VCF Env Trigger Single: one filter and DEG 3 for all voices (highest key); Multi: one per voice",
               "joystick: down adds LFO to the DCOs, up adds LFO to the VCF"};
    return d;
}
