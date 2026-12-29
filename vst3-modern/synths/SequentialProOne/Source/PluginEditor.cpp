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
    root = bjCacheRoot().getChildFile("bristol-sequential-pro-one-brighton");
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

ProOneProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Pro-One panel device index
// (brightonProOne.c locations table, devices 0..53). Raw APVTS
// values are already in device units: knobs 0..1, buttons 0/1,
// mod/arp sliders 0..2, octave 0..3.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"modFiltEnv", 0, 1.0f},  {"filtEnvWheel", 1, 1.0f},  {"modOscB", 2, 1.0f},      {"oscBWheel", 3, 1.0f},
    {"modLfo", 4, 1.0f},      {"lfoWheel", 5, 1.0f},      {"modOscAFreq", 6, 1.0f},  {"modOscAPW", 7, 1.0f},
    {"modOscBFreq", 8, 1.0f}, {"modOscBPW", 9, 1.0f},     {"modFilter", 10, 1.0f},   {"oscAFine", 11, 1.0f},
    {"oscAOct", 12, 1.0f},    {"oscASaw", 13, 1.0f},      {"oscAPulse", 14, 1.0f},   {"oscAPW", 15, 1.0f},
    {"oscASync", 16, 1.0f},   {"oscBFine", 17, 1.0f},     {"oscBOct", 18, 1.0f},     {"oscBSaw", 19, 1.0f},
    {"oscBTri", 20, 1.0f},    {"oscBPulse", 21, 1.0f},    {"oscBPW", 22, 1.0f},      {"oscBLfo", 23, 1.0f},
    {"oscBKey", 24, 1.0f},    {"lfoRate", 25, 1.0f},      {"lfoSaw", 26, 1.0f},      {"lfoTri", 27, 1.0f},
    {"lfoPulse", 28, 1.0f},   {"seqOn", 29, 1.0f},        {"recPlay", 30, 1.0f},     {"upDown", 31, 1.0f},
    {"metro", 32, 1.0f},      {"repeat", 33, 1.0f},       {"drone", 34, 1.0f},       {"mixA", 35, 1.0f},
    {"mixB", 36, 1.0f},       {"mixNoise", 37, 1.0f},     {"glide", 38, 1.0f},       {"glideAuto", 39, 1.0f},
    {"cutoff", 40, 1.0f},     {"emphasis", 41, 1.0f},     {"envAmt", 42, 1.0f},      {"keyAmt", 43, 1.0f},
    {"filtAttack", 44, 1.0f}, {"filtDecay", 45, 1.0f},    {"filtSustain", 46, 1.0f}, {"filtRelease", 47, 1.0f},
    {"attack", 48, 1.0f},     {"decay", 49, 1.0f},        {"sustain", 50, 1.0f},     {"release", 51, 1.0f},
    {"tune", 52, 1.0f},       {"masterVolume", 53, 1.0f},
};
} // namespace

ProOneEditor::ProOneEditor(ProOneProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

ProOneEditor::~ProOneEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void ProOneEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Sequential Pro-One: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-pro-one-log.txt in " +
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
juce::Point<int> ProOneEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> ProOneEditor::targetSize() const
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

void ProOneEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void ProOneEditor::applyPendingResize(bool now)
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

void ProOneEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel: brightonProOne.c pro1App panels in 1000-scale:
    // Keyboard at (140,680) size 845x300, Mods at (25,680) 110x320.
    // In 895x500 pixels: keyboard x>=125, y>=340.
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

void ProOneEditor::mouseUp(const juce::MouseEvent& e)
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

void ProOneEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void ProOneEditor::mouseMove(const juce::MouseEvent& e)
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

void ProOneEditor::syncParamsToGui()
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

void ProOneEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/proone_voice.cpp. Two mod buses: each source goes
// "direct" or through the mod wheel (its Wheel switch); each destination slider picks direct (0), off (1) or wheel (2).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Pro-One";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.2f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("vcob", "VCO B", U::Vco, Shape::Triangle, 3.4f, 0.0f, {"pitch", "fm", "pw"}, {"out"}, "VCO B"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.4f, 3.0f, {}, {"out"}, "LFO"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.4f, 5.2f, {"gate"}, {"out"}, "ENV VCF"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.4f, 7.6f, {}, {"out"}, "NOISE"),
        block("direct", "MOD DIRECT", U::Lfo, Shape::Triangle, 6.8f, 2.6f, {"f.env", "lfo", "osc b"}, {"out"}, "MOD"),
        block("wheel", "MOD WHEEL", U::Lfo, Shape::Triangle, 6.8f, 5.4f, {"f.env", "lfo", "osc b", "wheel"}, {"out"},
              "MOD"),
        block("vcoa", "VCO A", U::Vco, Shape::Triangle, 10.2f, 0.0f, {"pitch", "fm", "pw", "sync"}, {"out"}, "VCO A"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 13.6f, 0.6f, {"osc a", "osc b", "noise", "mod", "key"}, {"out"},
              "VCF"),
        block("aenv", "ENV", U::Env, Shape::Env, 13.6f, 4.8f, {"gate", "vel"}, {"out"}, "ENV"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 17.0f, 1.4f, {"in", "cv"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 20.0f, 1.9f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vcoa", "pitch"),
        edge("keys", "pitch", "vcob", "pitch", {{"oscBKey", '=', 1}}, "Osc B Keyboard: osc B follows the keys",
             "VCO B"),
        edge("keys", "pitch", "vcf", "key", {{"keyAmt", '>', 0}}, "Key Amt (filter key tracking)", "VCF"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("keys", "wheel", "wheel", "wheel", {}, "Mod wheel: amount of the wheel bus"),
        edge("vcob", "out", "vcoa", "sync", {{"oscASync", '=', 1}}, "Osc A Sync (to osc B)", "VCO A"),
        edge("fenv", "out", "direct", "f.env", {{"filtEnvWheel", '=', 0}, {"modFiltEnv", '>', 0}},
             "Filt Env direct (Mod Filt Env)"),
        edge("fenv", "out", "wheel", "f.env", {{"filtEnvWheel", '=', 1}, {"modFiltEnv", '>', 0}},
             "Filt Env Wheel (Mod Filt Env)"),
        edge("lfo", "out", "direct", "lfo", {{"lfoWheel", '=', 0}, {"modLfo", '>', 0}}, "LFO direct (Mod LFO)"),
        edge("lfo", "out", "wheel", "lfo", {{"lfoWheel", '=', 1}, {"modLfo", '>', 0}}, "LFO Wheel (Mod LFO)"),
        edge("vcob", "out", "direct", "osc b", {{"oscBWheel", '=', 0}, {"modOscB", '>', 0}},
             "Osc B direct (Mod Osc B)"),
        edge("vcob", "out", "wheel", "osc b", {{"oscBWheel", '=', 1}, {"modOscB", '>', 0}}, "Osc B Wheel (Mod Osc B)"),
        edge("direct", "out", "vcoa", "fm", {{"modOscAFreq", '=', 0}}, "Mod Osc A Freq: direct"),
        edge("wheel", "out", "vcoa", "fm", {{"modOscAFreq", '=', 2}}, "Mod Osc A Freq: wheel"),
        edge("direct", "out", "vcoa", "pw", {{"modOscAPW", '=', 0}}, "Mod Osc A PW: direct"),
        edge("wheel", "out", "vcoa", "pw", {{"modOscAPW", '=', 2}}, "Mod Osc A PW: wheel"),
        edge("direct", "out", "vcob", "fm", {{"modOscBFreq", '=', 0}}, "Mod Osc B Freq: direct"),
        edge("wheel", "out", "vcob", "fm", {{"modOscBFreq", '=', 2}}, "Mod Osc B Freq: wheel"),
        edge("direct", "out", "vcob", "pw", {{"modOscBPW", '=', 0}}, "Mod Osc B PW: direct"),
        edge("wheel", "out", "vcob", "pw", {{"modOscBPW", '=', 2}}, "Mod Osc B PW: wheel"),
        edge("direct", "out", "vcf", "mod", {{"modFilter", '=', 0}, {"envAmt", '>', 0}},
             "Mod Filter: direct (Env Amt)"),
        edge("wheel", "out", "vcf", "mod", {{"modFilter", '=', 2}, {"envAmt", '>', 0}}, "Mod Filter: wheel (Env Amt)"),
        edge("vcoa", "out", "vcf", "osc a", {{"mixA", '>', 0}}, "Osc A Mix"),
        edge("vcob", "out", "vcf", "osc b", {{"mixB", '>', 0}}, "Osc B Mix"),
        edge("noise", "out", "vcf", "noise", {{"mixNoise", '>', 0}}, "Noise Mix"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "out", "in", {{"masterVolume", '>', 0}}, "Master Volume"),
    };
    d.notes = {"the filter envelope reaches the filter only through the mod buses (Mod Filter, Env Amt), as in Bristol",
               "Drone holds the gate open; Repeat retriggers the loudness envelope from the LFO"};
    return d;
}
