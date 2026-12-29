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
    root = bjCacheRoot().getChildFile("bristol-moog-sonic-six-brighton");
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

Sonic6Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Sonic6 panel device index
// (brightonSonic6.c locations table, devices 0..59 plus
// Global 60 on panel 0; Glide/Volume are Mods panel 2
// devices 0/1). Memory/MIDI buttons (68..83) and display
// (84) are Brighton-internal.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},      {"d1", 0, 1, 1.0f},    {"d2", 0, 2, 1.0f},     {"d3", 0, 3, 1.0f},   {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},      {"d6", 0, 6, 1.0f},    {"d7", 0, 7, 1.0f},     {"d8", 0, 8, 1.0f},   {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f},    {"d11", 0, 11, 1.0f},  {"d12", 0, 12, 1.0f},   {"d13", 0, 13, 1.0f}, {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f},    {"d16", 0, 16, 1.0f},  {"d17", 0, 17, 1.0f},   {"d18", 0, 18, 1.0f}, {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f},    {"d21", 0, 21, 1.0f},  {"d22", 0, 22, 1.0f},   {"d23", 0, 23, 1.0f}, {"d24", 0, 24, 1.0f},
    {"d25", 0, 25, 1.0f},    {"d26", 0, 26, 1.0f},  {"d27", 0, 27, 1.0f},   {"d28", 0, 28, 1.0f}, {"d29", 0, 29, 1.0f},
    {"d30", 0, 30, 1.0f},    {"d31", 0, 31, 1.0f},  {"d32", 0, 32, 1.0f},   {"d33", 0, 33, 1.0f}, {"d34", 0, 34, 1.0f},
    {"d35", 0, 35, 1.0f},    {"d36", 0, 36, 1.0f},  {"d37", 0, 37, 1.0f},   {"d38", 0, 38, 1.0f}, {"d39", 0, 39, 1.0f},
    {"d40", 0, 40, 1.0f},    {"d41", 0, 41, 1.0f},  {"d42", 0, 42, 1.0f},   {"d43", 0, 43, 1.0f}, {"d44", 0, 44, 1.0f},
    {"d45", 0, 45, 1.0f},    {"d46", 0, 46, 1.0f},  {"d47", 0, 47, 1.0f},   {"d48", 0, 48, 1.0f}, {"d49", 0, 49, 1.0f},
    {"d50", 0, 50, 1.0f},    {"d51", 0, 51, 1.0f},  {"d52", 0, 52, 1.0f},   {"d53", 0, 53, 1.0f}, {"d54", 0, 54, 1.0f},
    {"d55", 0, 55, 1.0f},    {"d56", 0, 56, 1.0f},  {"d57", 0, 57, 1.0f},   {"d58", 0, 58, 1.0f}, {"d59", 0, 59, 1.0f},
    {"global", 0, 60, 1.0f}, {"glide", 2, 0, 1.0f}, {"volume", 2, 1, 1.0f},
};
} // namespace

Sonic6Editor::Sonic6Editor(Sonic6Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Sonic6Editor::~Sonic6Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Sonic6Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Moog Sonic Six: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-moog-sonic-six-log.txt in " +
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
juce::Point<int> Sonic6Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Sonic6Editor::targetSize() const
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

void Sonic6Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Sonic6Editor::applyPendingResize(bool now)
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

void Sonic6Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (160,700,810,280) in 1000-scale; in
    // 900x520 pixels: x>=144, y>=364. The Mods panel
    // (glide/volume/bend/mod, 27,685,115,280) is left of it
    // at x<144 and must stay free of the momentary re-press.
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

void Sonic6Editor::mouseUp(const juce::MouseEvent& e)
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

void Sonic6Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Sonic6Editor::mouseMove(const juce::MouseEvent& e)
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

void Sonic6Editor::syncParamsToGui()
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

void Sonic6Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/sonic6_voice.cpp (parameter ids d0..d59 = Bristol
// devices). XY MIX = LFO-MIX between LFO X and LFO Y; the Direct knobs bypass the filter.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Sonic Six";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 5.0f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.0f, 0.0f, {}, {"out"}, "MIX"),
        block("lfox", "LFO X", U::Lfo, Shape::Triangle, 3.0f, 2.2f, {"env", "wheel"}, {"out"}, "LFO"),
        block("lfoy", "LFO Y", U::Lfo, Shape::Triangle, 3.0f, 4.8f, {"env", "wheel"}, {"out"}, "LFO Y"),
        block("env", "ENV", U::Env, Shape::Env, 3.0f, 7.6f, {"gate", "vel", "retrig"}, {"out"}, "ENV"),
        block("xy", "XY MIX", U::Lfo, Shape::Triangle, 6.0f, 2.8f, {"x", "y"}, {"out"}, "LFO"),
        block("osca", "OSC A", U::Vco, Shape::Triangle, 9.0f, 0.0f, {"pitch", "fm"}, {"out"}, "VCO A"),
        block("oscb", "OSC B", U::Vco, Shape::Triangle, 9.0f, 2.6f, {"pitch", "fm", "pwm"}, {"out"}, "VCO B"),
        block("rm", "RING MOD", U::Mix, Shape::Triangle, 12.0f, 4.4f, {"src 1", "src 2"}, {"out"}, "RM"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 15.0f, 0.2f, {"osc a/b", "rm", "noise"}, {"out"}, "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 18.0f, 0.2f, {"in", "env", "xy", "key"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 21.0f, 0.6f, {"in", "env"}, {"out"}, "ENV"),
        block("out", "OUT", U::Other, Shape::Out, 24.0f, 1.0f, {"vca", "direct"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "gate", "env", "gate"),
        edge("keys", "vel", "env", "vel", {{"d40", '>', 0}}, "Velocity"),
        edge("lfox", "out", "env", "retrig", {{"d47", '>', 0}}, "Trigger LFO X (retriggers the envelope)", "Trigger"),
        edge("lfoy", "out", "env", "retrig", {{"d48", '>', 0}}, "Trigger LFO-Y (retriggers the envelope)", "LFO Y"),
        edge("env", "out", "lfox", "env", {{"d3", '=', 0}}, "LFO X Dest ADSR: the envelope sets the depth"),
        edge("keys", "wheel", "lfox", "wheel", {{"d3", '=', 1}}, "LFO X Dest Wheel: the mod wheel sets the depth",
             "LFO"),
        edge("env", "out", "lfoy", "env", {{"d6", '=', 0}}, "LFO Y Dest ADSR: the envelope adds depth"),
        edge("keys", "wheel", "lfoy", "wheel", {{"d6", '=', 1}}, "LFO Y Dest Wheel: the mod wheel sets the depth",
             "LFO Y"),
        edge("lfox", "out", "xy", "x", {{"d7", '<', 1}}, "LFO MIX towards X"),
        edge("lfoy", "out", "xy", "y", {{"d7", '>', 0}}, "LFO MIX towards Y"),
        edge("keys", "pitch", "osca", "pitch", {{"d16", '=', 1}}, "OscA Mode KBD (High / LFO: fixed pitch)", "VCO A"),
        edge("xy", "out", "osca", "fm", {{"d14", '>', 0}}, "OscA FM-XY", "VCO A"),
        edge("env", "out", "osca", "fm", {{"d15", '>', 0}}, "OscA FM-ADSR"),
        edge("keys", "pitch", "oscb", "pitch"),
        edge("osca", "out", "oscb", "fm", {{"d23", '>', 0}}, "OscB FM-XY knob (Bristol: FM from Osc A)", "VCO B"),
        edge("xy", "out", "oscb", "fm", {{"d24", '>', 0}}, "OscB FM-OscA knob (Bristol: FM from the LFO)", "VCO B"),
        edge("xy", "out", "oscb", "pwm", {{"d25", '>', 0}}, "OscB PWM"),
        edge("osca", "out", "rm", "src 1", {{"d27", '=', 0}}, "RM Src1 on Osc A (else Ext: no input in the plugin)"),
        edge("xy", "out", "rm", "src 2", {{"d28", '=', 0}}, "RM Src2 on XY"),
        edge("oscb", "out", "rm", "src 2", {{"d28", '>', 0}}, "RM Src2 on Osc B"),
        edge("osca", "out", "mix", "osc a/b", {{"d26", '<', 1}, {"d30", '>', 0}}, "Osc A/B Mix towards A, Mix Osc A/B",
             "MIX"),
        edge("oscb", "out", "mix", "osc a/b", {{"d26", '>', 0}, {"d30", '>', 0}}, "Osc A/B Mix towards B, Mix Osc A/B",
             "MIX"),
        edge("rm", "out", "mix", "rm", {{"d31", '>', 0}}, "Mix RM"),
        edge("noise", "out", "mix", "noise", {{"d33", '>', 0}}, "Mix Noise"),
        edge("mix", "out", "vcf", "in"),
        edge("env", "out", "vcf", "env", {{"d49", '>', 0}}, "Filter FM-ADSR"),
        edge("xy", "out", "vcf", "xy", {{"d51", '>', 0}}, "Filter FM-X/Y"),
        edge("keys", "pitch", "vcf", "key", {{"d50", '>', 0}}, "Filter FM-KBD (key tracking)"),
        edge("vcf", "out", "vca", "in"),
        edge("env", "out", "vca", "env", {{"d34", '=', 0}}, "Bypass off: the envelope shapes the loudness", "ENV"),
        edge("vca", "out", "out", "vca", {{"volume", '>', 0}}, "Volume"),
        edge("osca", "out", "out", "direct", {{"d43", '>', 0}, {"volume", '>', 0}}, "Direct-Osc A", "VCO A"),
        edge("oscb", "out", "out", "direct", {{"d44", '>', 0}, {"volume", '>', 0}}, "Direct-Osc B", "VCO B"),
        edge("rm", "out", "out", "direct", {{"d45", '>', 0}, {"volume", '>', 0}}, "Direct-Ringmod", "General"),
    };
    d.notes = {"FX-1..4: the reverb after the output; Mix Ext / RM Ext: no external input in the plugin"};
    return d;
}
