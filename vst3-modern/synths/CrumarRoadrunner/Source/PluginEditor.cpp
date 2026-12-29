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
    root = bjCacheRoot().getChildFile("bristol-crumar-roadrunner-brighton");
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

RoadrunnerProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Roadrunner panel device index
// (brightonRoadRunner.c: Front Panel Mods panel 4 devices
// 0..3 = memory 0..3, Options panel 0 devices 0..21 =
// memory 4..25, Memory Panel 3 devices 0..1 = memory 26..27).
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 4, 0, 1.0f},   {"d1", 4, 1, 1.0f},   {"d2", 4, 2, 1.0f},   {"d3", 4, 3, 1.0f},   {"d4", 0, 0, 1.0f},
    {"d5", 0, 1, 1.0f},   {"d6", 0, 2, 1.0f},   {"d7", 0, 3, 1.0f},   {"d8", 0, 4, 1.0f},   {"d9", 0, 5, 1.0f},
    {"d10", 0, 6, 1.0f},  {"d11", 0, 7, 1.0f},  {"d12", 0, 8, 1.0f},  {"d13", 0, 9, 1.0f},  {"d14", 0, 10, 1.0f},
    {"d15", 0, 11, 1.0f}, {"d16", 0, 12, 1.0f}, {"d17", 0, 13, 1.0f}, {"d18", 0, 14, 1.0f}, {"d19", 0, 15, 1.0f},
    {"d20", 0, 16, 1.0f}, {"d21", 0, 17, 1.0f}, {"d22", 0, 18, 1.0f}, {"d23", 0, 19, 1.0f}, {"d24", 0, 20, 1.0f},
    {"d25", 0, 21, 1.0f}, {"d26", 3, 0, 1.0f},  {"d27", 3, 1, 1.0f},
};
} // namespace

RoadrunnerEditor::RoadrunnerEditor(RoadrunnerProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

RoadrunnerEditor::~RoadrunnerEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void RoadrunnerEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Crumar Roadrunner: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-crumar-roadrunner-log.txt in " +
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
juce::Point<int> RoadrunnerEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> RoadrunnerEditor::targetSize() const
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

void RoadrunnerEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void RoadrunnerEditor::applyPendingResize(bool now)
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

void RoadrunnerEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (204,305,790,555) in 1000-scale; in
    // 660x138 pixels: x 135..656, y 42..119. Memory Panel
    // (x 10..135) sits beside it and Front Panel Mods below
    // (y 119..138), outside this rect.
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

void RoadrunnerEditor::mouseUp(const juce::MouseEvent& e)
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

void RoadrunnerEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void RoadrunnerEditor::mouseMove(const juce::MouseEvent& e)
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

void RoadrunnerEditor::syncParamsToGui()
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

void RoadrunnerEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/roadrunner_voice.cpp (parameter ids d0..d27 =
// Bristol devices): mid, treble and bass oscillators, one envelope, reverb and chorus.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Roadrunner";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 3.2f, {}, {"pitch", "gate"}, ""),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 0.0f, 0.0f, {}, {"out"}, "LFO"),
        block("mid", "MID", U::Vco, Shape::Triangle, 3.6f, 0.0f, {"pitch", "vib", "pwm"}, {"out"}, "Mid"),
        block("treb", "TREBLE", U::Vco, Shape::Triangle, 3.6f, 3.0f, {"pitch", "vib", "pwm"}, {"out"}, "Treble"),
        block("bass", "BASS", U::Vco, Shape::Triangle, 3.6f, 6.0f, {"pitch", "vib", "pwm"}, {"out"}, "Bass"),
        block("env", "ENV", U::Env, Shape::Env, 7.2f, 7.2f, {"gate"}, {"out"}, "ENV"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 7.6f, 1.8f, {"mid", "treble", "bass"}, {"out"}, "General"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 10.8f, 2.6f, {"in", "env", "trem"}, {"out"}, "OUT"),
        block("rev", "REVERB", U::Effect, Shape::Triangle, 14.0f, 2.6f, {"in"}, {"out"}, "FX"),
        block("chorus", "CHORUS", U::Effect, Shape::Triangle, 17.2f, 2.6f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 20.4f, 3.1f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "mid", "pitch"),
        edge("keys", "pitch", "treb", "pitch"),
        edge("keys", "pitch", "bass", "pitch"),
        edge("keys", "gate", "env", "gate", {}, "Touch Sense: velocity on the level"),
        edge("lfo", "out", "mid", "vib", {{"d2", '>', 0}}, "Vibrato", "FX"),
        edge("lfo", "out", "mid", "pwm", {{"d6", '>', 0}}, "Pulse Width Mod", "VCO"),
        edge("lfo", "out", "treb", "vib", {{"d2", '>', 0}}, "Vibrato", "FX"),
        edge("lfo", "out", "treb", "pwm", {{"d6", '>', 0}}, "Pulse Width Mod", "VCO"),
        edge("lfo", "out", "bass", "vib", {{"d2", '>', 0}}, "Vibrato", "FX"),
        edge("lfo", "out", "bass", "pwm", {{"d6", '>', 0}}, "Pulse Width Mod", "VCO"),
        edge("mid", "out", "mix", "mid", {{"d9", '=', 1}}, "Mid 1 (ramp)", "Mid"),
        edge("mid", "out", "mix", "mid", {{"d10", '=', 1}}, "Mid 2 (pulse)", "Mid"),
        edge("treb", "out", "mix", "treble", {{"d27", '>', 0}}, "Treble level; Treble 1 / 2 (both off: sine)"),
        edge("bass", "out", "mix", "bass", {{"d26", '>', 0}}, "Bass level; Bass 1 / 2 (both off: sine)"),
        edge("mix", "out", "vca", "in"),
        edge("env", "out", "vca", "env", {{"d3", '>', 0}}, "Decay, Release, Volume", "OUT"),
        edge("lfo", "out", "vca", "trem", {{"d16", '>', 0}}, "Tremelo", "FX"),
        edge("vca", "out", "rev", "in", {}, "Reverb (Length, Cross, Feed, Wet)"),
        edge("rev", "out", "chorus", "in", {}, "Chorus (Speed, D1, D2, Wet)"),
        edge("chorus", "out", "out", "in"),
    };
    d.notes = {"LFO Multi: one LFO per voice, else one shared"};
    return d;
}
