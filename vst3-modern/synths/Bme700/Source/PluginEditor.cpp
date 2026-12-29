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
    root = bjCacheRoot().getChildFile("bristol-bme-700-brighton");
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

Bme700Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton BME-700 panel device index
// (brightonBME700.c: main panel 0 devices 0..42 =
// memory 0..42 and 75/76 Tuning/Volume, opts panel 3
// devices 0..31 = memory 43..74).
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
    {"d40", 0, 40, 1.0f}, {"d41", 0, 41, 1.0f}, {"d42", 0, 42, 1.0f}, {"d43", 3, 0, 1.0f},  {"d44", 3, 1, 1.0f},
    {"d45", 3, 2, 1.0f},  {"d46", 3, 3, 1.0f},  {"d47", 3, 4, 1.0f},  {"d48", 3, 5, 1.0f},  {"d49", 3, 6, 1.0f},
    {"d50", 3, 7, 1.0f},  {"d51", 3, 8, 1.0f},  {"d52", 3, 9, 1.0f},  {"d53", 3, 10, 1.0f}, {"d54", 3, 11, 1.0f},
    {"d55", 3, 12, 1.0f}, {"d56", 3, 13, 1.0f}, {"d57", 3, 14, 1.0f}, {"d58", 3, 15, 1.0f}, {"d59", 3, 16, 1.0f},
    {"d60", 3, 17, 1.0f}, {"d61", 3, 18, 1.0f}, {"d62", 3, 19, 1.0f}, {"d63", 3, 20, 1.0f}, {"d64", 3, 21, 1.0f},
    {"d65", 3, 22, 1.0f}, {"d66", 3, 23, 1.0f}, {"d67", 3, 24, 1.0f}, {"d68", 3, 25, 1.0f}, {"d69", 3, 26, 1.0f},
    {"d70", 3, 27, 1.0f}, {"d71", 3, 28, 1.0f}, {"d72", 3, 29, 1.0f}, {"d73", 3, 30, 1.0f}, {"d74", 3, 31, 1.0f},
    {"d75", 0, 75, 1.0f}, {"d76", 0, 76, 1.0f},
};
} // namespace

Bme700Editor::Bme700Editor(Bme700Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Bme700Editor::~Bme700Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Bme700Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - BME-700: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-bme-700-log.txt in " +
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
juce::Point<int> Bme700Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Bme700Editor::targetSize() const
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

void Bme700Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Bme700Editor::applyPendingResize(bool now)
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

void Bme700Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (172,600,800,350) in 1000-scale; in
    // 800x417 pixels: x 138..778, y 250..396. Mods memory
    // panel (x 18..138) sits beside it, outside this rect.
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

void Bme700Editor::mouseUp(const juce::MouseEvent& e)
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

void Bme700Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Bme700Editor::mouseMove(const juce::MouseEvent& e)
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

void Bme700Editor::syncParamsToGui()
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

void Bme700Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/bme700_voice.cpp (parameter ids d0..d76 = Bristol
// devices; a switch is on above 0.5). Each mix knob crossfades between its two inputs.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "BME-700";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.0f, {}, {"pitch", "gate", "vel"}, "General"),
        block("lfo1", "LFO 1", U::Lfo, Shape::Triangle, 3.0f, 0.0f, {}, {"out"}, "MOD"),
        block("lfo2", "LFO 2", U::Lfo, Shape::Triangle, 3.0f, 2.2f, {}, {"out"}, "MOD"),
        block("env1", "ENV 1", U::Env, Shape::Env, 3.0f, 4.4f, {"gate", "vel"}, {"out"}, "ENV 1"),
        block("env2", "ENV 2", U::Env, Shape::Env, 3.0f, 6.8f, {"gate", "vel"}, {"out"}, "ENV 2"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.0f, 9.2f, {}, {"out"}, "NOISE"),
        block("vco", "VCO", U::Vco, Shape::Triangle, 6.0f, 0.0f, {"pitch", "vib", "pwm"}, {"out"}, "VCO"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 9.0f, 0.6f, {"vco", "noise"}, {"out"}, "MIX"),
        block("res", "RESONATOR", U::Vcf, Shape::Triangle, 12.0f, 4.4f, {"in"}, {"out"}, "VCF"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 12.0f, 0.4f, {"in", "mod", "key"}, {"out"}, "VCF"),
        block("omix", "VCF/RES", U::Mix, Shape::Triangle, 15.0f, 1.0f, {"vcf", "res"}, {"out"}, "MIX"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 18.0f, 0.8f, {"in", "env", "lfo"}, {"out"}, "VCA"),
        block("out", "OUT", U::Other, Shape::Out, 21.0f, 1.3f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco", "pitch"),
        edge("keys", "gate", "env1", "gate"),
        edge("keys", "gate", "env2", "gate"),
        edge("keys", "vel", "env1", "vel", {{"d56", '>', 0}}, "Opts Env1 Velocity", "ENV 1"),
        edge("keys", "vel", "env2", "vel", {{"d59", '>', 0}}, "Opts Env2 Velocity", "ENV 2"),
        edge("env1", "out", "vco", "vib", {{"d4", '<', 0.5f}, {"d5", '<', 1}, {"d10", '>', 0}},
             "Mod1/Env on Env, ModMix, Vibrato", "MOD"),
        edge("lfo1", "out", "vco", "vib", {{"d4", '>', 0.5f}, {"d5", '<', 1}, {"d10", '>', 0}},
             "Mod1/Env on Mod1, ModMix, Vibrato", "MOD"),
        edge("lfo2", "out", "vco", "vib", {{"d5", '>', 0}, {"d10", '>', 0}}, "ModMix towards Mod2, Vibrato", "MOD"),
        edge("env1", "out", "vco", "pwm", {{"d13", '<', 0.5f}, {"d14", '>', 0.5f}, {"d9", '>', 0}},
             "PW Auto, PW Env, PW amount", "VCO"),
        edge("lfo1", "out", "vco", "pwm", {{"d13", '<', 0.5f}, {"d14", '<', 0.5f}, {"d9", '>', 0}},
             "PW Auto, PW Mod, PW amount", "VCO"),
        edge("lfo2", "out", "vco", "pwm", {{"d13", '<', 0.5f}, {"d14", '<', 0.5f}, {"d6", '<', 0.5f}, {"d9", '>', 0}},
             "PW Auto, PW Mod, Double, PW amount", "VCO"),
        edge("vco", "out", "mix", "vco", {{"d17", '>', 0}}, "Mix Noise/VCO towards VCO"),
        edge("noise", "out", "mix", "noise", {{"d17", '<', 1}}, "Mix Noise/VCO towards noise"),
        edge("mix", "out", "vcf", "in"),
        edge("mix", "out", "res", "in"),
        edge("env1", "out", "vcf", "mod", {{"d30", '<', 1}, {"d35", '>', 0}}, "VCF Env Mix towards Env 1, Filt ModMix",
             "VCF"),
        edge("env2", "out", "vcf", "mod", {{"d30", '>', 0}, {"d35", '>', 0}}, "VCF Env Mix towards Env 2, Filt ModMix",
             "VCF"),
        edge("lfo1", "out", "vcf", "mod", {{"d38", '<', 0.5f}, {"d37", '>', 0.5f}, {"d35", '<', 1}},
             "F-KBD/Mod on Mod, F-Mod1, Filt ModMix", "MOD"),
        edge("lfo2", "out", "vcf", "mod", {{"d38", '<', 0.5f}, {"d37", '<', 0.5f}, {"d35", '<', 1}},
             "F-KBD/Mod on Mod, F-Mod2, Filt ModMix", "MOD"),
        edge("keys", "pitch", "vcf", "key", {{"d38", '>', 0.5f}, {"d62", '>', 0}},
             "F-KBD/Mod on KBD, Filter Tracking Amount", "MOD"),
        edge("vcf", "out", "omix", "vcf", {{"d39", '<', 1}}, "Mix VCF/Res towards the VCF"),
        edge("res", "out", "omix", "res", {{"d39", '>', 0}}, "Mix VCF/Res towards the resonator"),
        edge("omix", "out", "vca", "in"),
        edge("env1", "out", "vca", "env", {{"d31", '<', 1}, {"d40", '>', 0}}, "VCA Env Mix towards Env 1, VCA ModMix",
             "VCA"),
        edge("env2", "out", "vca", "env", {{"d31", '>', 0}, {"d40", '>', 0}}, "VCA Env Mix towards Env 2, VCA ModMix",
             "VCA"),
        edge("lfo1", "out", "vca", "lfo", {{"d41", '>', 0.5f}, {"d40", '<', 1}}, "VCA Mod Mod1, VCA ModMix (tremolo)",
             "VCA"),
        edge("lfo2", "out", "vca", "lfo", {{"d41", '<', 0.5f}, {"d40", '<', 1}}, "VCA Mod Mod2, VCA ModMix (tremolo)",
             "VCA"),
        edge("vca", "out", "out", "in", {{"d76", '>', 0}}, "Volume"),
    };
    d.notes = {"the Tri/Square switches pick each LFO's wave per destination; Res 1..16 set the resonator's frequency"};
    return d;
}
