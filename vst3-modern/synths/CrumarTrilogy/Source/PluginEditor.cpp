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
    root = bjCacheRoot().getChildFile("bristol-crumar-trilogy-brighton");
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

TrilogyProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Trilogy panel device index
// (brightonTrilogy.c: TRILOGY panel 0 devices 0..69 in memory
// order; Options panel 3 devices 0..18 = memory 47..65;
// Mods panel 2 devices 0..3 = envelope memory 66..69).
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
    {"d40", 0, 40, 1.0f}, {"d41", 0, 41, 1.0f}, {"d42", 0, 42, 1.0f}, {"d43", 0, 43, 1.0f}, {"d44", 0, 44, 1.0f},
    {"d45", 0, 45, 1.0f}, {"d46", 0, 46, 1.0f}, {"d47", 3, 0, 1.0f},  {"d48", 3, 1, 1.0f},  {"d49", 3, 2, 1.0f},
    {"d50", 3, 3, 1.0f},  {"d51", 3, 4, 1.0f},  {"d52", 3, 5, 1.0f},  {"d53", 3, 6, 1.0f},  {"d54", 3, 7, 1.0f},
    {"d55", 3, 8, 1.0f},  {"d56", 3, 9, 1.0f},  {"d57", 3, 10, 1.0f}, {"d58", 3, 11, 1.0f}, {"d59", 3, 12, 1.0f},
    {"d60", 3, 13, 1.0f}, {"d61", 3, 14, 1.0f}, {"d62", 3, 15, 1.0f}, {"d63", 3, 16, 1.0f}, {"d64", 3, 17, 1.0f},
    {"d65", 3, 18, 1.0f}, {"d66", 2, 0, 1.0f},  {"d66", 0, 66, 1.0f}, {"d67", 2, 1, 1.0f},  {"d67", 0, 67, 1.0f},
    {"d68", 2, 2, 1.0f},  {"d68", 0, 68, 1.0f}, {"d69", 2, 3, 1.0f},  {"d69", 0, 69, 1.0f},
};
} // namespace

TrilogyEditor::TrilogyEditor(TrilogyProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

TrilogyEditor::~TrilogyEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void TrilogyEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Crumar Trilogy: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-crumar-trilogy-log.txt in " +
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
juce::Point<int> TrilogyEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> TrilogyEditor::targetSize() const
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

void TrilogyEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void TrilogyEditor::applyPendingResize(bool now)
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

void TrilogyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (200,690,785,290) in 1000-scale; in
    // 900x385 pixels: x 180..886, y 265..376. Mods panel
    // (x 27..171) sits beside it, outside this rect.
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

void TrilogyEditor::mouseUp(const juce::MouseEvent& e)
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

void TrilogyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void TrilogyEditor::mouseMove(const juce::MouseEvent& e)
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

void TrilogyEditor::syncParamsToGui()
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

void TrilogyEditor::timerCallback()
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


// P4.7 S-V20: the Schematic view's routing, from voice/voices/trilogy_voice.cpp (parameter ids d0..d69 = Bristol
// devices): synth section (two oscillators, VCF, VCA), organ and string sections, one mix.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Trilogy";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.4f, {}, {"pitch", "gate"}, "Glide"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 0.0f, 0.0f, {}, {"out"}, "LFO"),
        block("osc1", "OSC 1", U::Vco, Shape::Triangle, 3.6f, 0.0f, {"pitch", "lfo"}, {"out", "sync"}, "VCO 1"),
        block("osc2", "OSC 2", U::Vco, Shape::Triangle, 3.6f, 2.6f, {"pitch", "sync"}, {"out"}, "VCO 2"),
        block("env", "ENV", U::Env, Shape::Env, 3.6f, 5.2f, {"gate"}, {"out"}, "ENV"),
        block("alt", "ALTERNATE", U::Mix, Shape::Triangle, 7.2f, 1.2f, {"osc 1", "osc 2"}, {"out"}, "VCO"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 10.4f, 1.2f, {"in", "env", "lfo", "key"}, {"out"}, "VCF"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 13.6f, 1.6f, {"in", "env", "lfo"}, {"out"}, "OUT"),
        block("gen", "TOP OCTAVE", U::Vco, Shape::Triangle, 3.6f, 8.0f, {"gate"}, {"16'", "8'", "4'", "2'", "string"},
              "Organ"),
        block("organ", "ORGAN", U::Mix, Shape::Triangle, 7.2f, 7.6f, {"16'", "8'", "4'", "2'"}, {"out"}, "Organ"),
        block("oenv", "ORGAN ENV", U::Env, Shape::Env, 10.4f, 7.2f, {"in"}, {"out"}, "ENV"),
        block("string", "STRINGS", U::Vco, Shape::Triangle, 7.2f, 11.2f, {"in"}, {"out"}, "String"),
        block("senv", "STRING ENV", U::Env, Shape::Env, 10.4f, 10.6f, {"in"}, {"out"}, "String"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 16.8f, 4.6f, {"synth", "organ", "string"}, {"out"}, "MIX"),
        block("out", "OUT", U::Other, Shape::Out, 20.0f, 5.1f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "osc1", "pitch", {}, "Glide (Amount, Speed, Dir)"),
        edge("keys", "pitch", "osc2", "pitch", {}, "Osc2 Trill: an octave up with the LFO"),
        edge("keys", "gate", "env", "gate", {}, "Env Touch: velocity on the level"),
        edge("keys", "gate", "gen", "gate", {}, "every key also plays the organ and string section"),
        edge("lfo", "out", "osc1", "lfo", {{"d18", '<', 0.5}}, "LFO Routing towards O (oscillator)", "LFO"),
        edge("osc1", "sync", "osc2", "sync", {{"d13", '=', 1}}, "Osc1 Sync", "VCO 1"),
        edge("osc1", "out", "alt", "osc 1", {}, "Osc Wave Alt on: one oscillator per note, else both"),
        edge("osc2", "out", "alt", "osc 2"),
        edge("alt", "out", "vcf", "in"),
        edge("env", "out", "vcf", "env", {{"d4", '!', 0.5}}, "VCF Env (centre = none)", "VCF"),
        edge("lfo", "out", "vcf", "lfo", {{"d18", '>', 0}, {"d18", '<', 1}}, "LFO Routing through F (filter)", "LFO"),
        edge("keys", "pitch", "vcf", "key", {{"d60", '>', 0}}, "Filter Tracking", "VCF"),
        edge("vcf", "out", "vca", "in"),
        edge("env", "out", "vca", "env"),
        edge("lfo", "out", "vca", "lfo", {{"d18", '>', 0.5}}, "LFO Routing towards A (amplifier)", "LFO"),
        edge("vca", "out", "mix", "synth", {{"d21", '>', 0}}, "Mix Synth (Synth Pan)"),
        edge("gen", "16'", "organ", "16'", {{"d3", '>', 0}}, "Organ 15'"),
        edge("gen", "8'", "organ", "8'", {{"d2", '>', 0}}, "Organ 8'"),
        edge("gen", "4'", "organ", "4'", {{"d1", '>', 0}}, "Organ 4'"),
        edge("gen", "2'", "organ", "2'", {{"d0", '>', 0}}, "Organ 2'"),
        edge("organ", "out", "oenv", "in", {}, "Organ Env Click", "ENV"),
        edge("oenv", "out", "mix", "organ", {{"d22", '>', 0}}, "Mix Organ (Organ Pan, Space)"),
        edge("gen", "string", "string", "in", {}, "String Harmonics, String-footage, String-Timbre (sub)"),
        edge("string", "out", "senv", "in", {}, "String Attack, String Decay (release)", "String"),
        edge("senv", "out", "mix", "string", {{"d23", '>', 0}}, "Mix String (String Pan, Space)"),
        edge("mix", "out", "out", "in", {{"d47", '>', 0}}, "Master Volume", "OUT"),
    };
    d.notes = {"every key plays the synth, organ and string sections; Mix sets their balance"};
    return d;
}
