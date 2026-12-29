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
    root = bjCacheRoot().getChildFile("bristol-moog-voyager-blue-ice-brighton");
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

VoyagerBlueIceProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Voyager (Blue Ice) panel device index
// (brightonVoyager.c locations table, identical to Explorer, devices 0..55 incl.
// touch Y/X). Memory/MIDI/panel-select buttons (57..74) and
// displays/pic (56/75/76) are Brighton-internal.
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
    {"d45", 0, 45, 1.0f}, {"d46", 0, 46, 1.0f}, {"d47", 0, 47, 1.0f}, {"d48", 0, 48, 1.0f}, {"d49", 0, 49, 1.0f},
    {"d50", 0, 50, 1.0f}, {"d51", 0, 51, 1.0f}, {"d52", 0, 52, 1.0f}, {"d53", 0, 53, 1.0f}, {"d54", 0, 54, 1.0f},
    {"d55", 0, 55, 1.0f},
};
} // namespace

VoyagerBlueIceEditor::VoyagerBlueIceEditor(VoyagerBlueIceProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

VoyagerBlueIceEditor::~VoyagerBlueIceEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void VoyagerBlueIceEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Moog Voyager Blue Ice: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-moog-voyager-blue-ice-log.txt in " +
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
juce::Point<int> VoyagerBlueIceEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> VoyagerBlueIceEditor::targetSize() const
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

void VoyagerBlueIceEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void VoyagerBlueIceEditor::applyPendingResize(bool now)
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

void VoyagerBlueIceEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (140,675,840,300) in 1000-scale; in
    // 817x472 pixels: x>=114, y>=319. The Mods panel (bend/mod
    // wheels, 15,675,125,300) is left of it at x<114 and must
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

void VoyagerBlueIceEditor::mouseUp(const juce::MouseEvent& e)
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

void VoyagerBlueIceEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void VoyagerBlueIceEditor::mouseMove(const juce::MouseEvent& e)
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

void VoyagerBlueIceEditor::syncParamsToGui()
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

void VoyagerBlueIceEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/voyager_voice.cpp (parameter ids d0..d55 = Bristol
// devices). Mod bus 1 (wheel) and 2 (pedal): Source x Shape x Gain to the Dest; Dest Pitch = all three VCOs.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Voyager Blue Ice";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 5.0f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.0f, 0.0f, {}, {"out"}, "MIX"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.0f, 2.2f, {"s&h in"}, {"out"}, "LFO"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.0f, 4.8f, {"gate"}, {"out"}, "ENV VCF"),
        block("mod1", "MOD 1 WHEEL", U::Lfo, Shape::Triangle, 6.0f, 0.0f, {"lfo", "osc 3", "f.env", "wheel"}, {"out"},
              "MOD"),
        block("mod2", "MOD 2 PEDAL", U::Lfo, Shape::Triangle, 6.0f, 3.4f, {"lfo", "osc 3", "f.env"}, {"out"}, "MOD"),
        block("vco3", "VCO 3", U::Vco, Shape::Triangle, 9.0f, 0.0f, {"pitch", "fm", "wave"}, {"out"}, "VCO 3"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 9.0f, 2.6f, {"pitch", "fm", "wave", "fm 3"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 9.0f, 5.8f, {"pitch", "fm", "wave", "sync"}, {"out"}, "VCO 2"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 12.0f, 0.6f, {"osc 1", "osc 2", "osc 3", "noise"}, {"out"},
              "MIX O"),
        block("vcf1", "VCF 1", U::Vcf, Shape::Triangle, 15.0f, 0.0f, {"in", "env", "mod", "key"}, {"out"}, "VCF"),
        block("vcf2", "VCF 2", U::Vcf, Shape::Triangle, 15.0f, 3.4f, {"in", "env", "space", "key"}, {"out"}, "VCF"),
        block("aenv", "ENV VCA", U::Env, Shape::Env, 15.0f, 7.0f, {"gate", "vel"}, {"out"}, "ENV VCA"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 18.0f, 1.4f, {"left", "right", "env"}, {"out"}, "VCA"),
        block("out", "OUT", U::Other, Shape::Out, 21.0f, 2.0f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco1", "pitch"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("keys", "pitch", "vco3", "pitch", {{"d22", '>', 0}},
             "KBD-3: VCO 3 follows the keys (off: low, rate from the mod wheel)", "General"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {{"d48", '>', 0}}, "VCA Veloc", "VCA"),
        edge("noise", "out", "lfo", "s&h in", {}, "Noise feeds the sample and hold"),
        edge("keys", "wheel", "mod1", "wheel", {}, "Mod wheel: amount of bus 1"),
        edge("lfo", "out", "mod1", "lfo", {{"d4", '<', 3}}, "Mod1 Source LFO (tri, ramp, S&H)", "MOD"),
        edge("vco3", "out", "mod1", "osc 3", {{"d4", '=', 3}}, "Mod1 Source Osc 3", "MOD"),
        edge("fenv", "out", "mod1", "f.env", {{"d5", '=', 2}}, "Mod1 Shape Filter Env", "MOD"),
        edge("mod1", "out", "vco1", "fm", {{"d6", '=', 0}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco2", "fm", {{"d6", '=', 0}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco2", "fm", {{"d6", '=', 1}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Osc 2, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco3", "fm", {{"d6", '=', 0}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco3", "fm", {{"d6", '=', 2}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Osc 3, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vcf1", "mod", {{"d6", '=', 3}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Filter, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vcf2", "space", {{"d6", '=', 4}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Filter Space, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco1", "wave", {{"d6", '=', 5}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Wave, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco2", "wave", {{"d6", '=', 5}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Wave, Shape on, Gain", "MOD"),
        edge("mod1", "out", "vco3", "wave", {{"d6", '=', 5}, {"d5", '!', 0}, {"d7", '>', 0}},
             "Mod1 Dest Wave, Shape on, Gain", "MOD"),
        edge("lfo", "out", "mod2", "lfo", {{"d8", '<', 3}}, "Mod2 Source LFO (tri, ramp, S&H)", "MOD"),
        edge("vco3", "out", "mod2", "osc 3", {{"d8", '=', 3}}, "Mod2 Source Osc 3", "MOD"),
        edge("fenv", "out", "mod2", "f.env", {{"d9", '=', 2}}, "Mod2 Shape Filter Env", "MOD"),
        edge("mod2", "out", "vco1", "fm", {{"d10", '=', 0}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco2", "fm", {{"d10", '=', 0}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco2", "fm", {{"d10", '=', 1}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Osc 2, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco3", "fm", {{"d10", '=', 0}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Pitch, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco3", "fm", {{"d10", '=', 2}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Osc 3, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vcf1", "mod", {{"d10", '=', 3}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Filter, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vcf2", "space", {{"d10", '=', 4}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Filter Space, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco1", "wave", {{"d10", '=', 5}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Wave, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco2", "wave", {{"d10", '=', 5}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Wave, Shape on, Gain", "MOD"),
        edge("mod2", "out", "vco3", "wave", {{"d10", '=', 5}, {"d9", '!', 0}, {"d11", '>', 0}},
             "Mod2 Dest Wave, Shape on, Gain", "MOD"),
        edge("vco3", "out", "vco1", "fm 3", {{"d21", '>', 0}}, "FM-1/3 (VCO 3 modulates VCO 1)", "General"),
        edge("vco1", "out", "vco2", "sync", {{"d20", '>', 0}}, "Sync-1/2", "VCO"),
        edge("vco1", "out", "mix", "osc 1", {{"d30", '>', 0}, {"d25", '>', 0}}, "Mix O1 on, level"),
        edge("vco2", "out", "mix", "osc 2", {{"d31", '>', 0}, {"d26", '>', 0}}, "Mix O2 on, level"),
        edge("vco3", "out", "mix", "osc 3", {{"d32", '>', 0}, {"d27", '>', 0}}, "Mix O3 on, level"),
        edge("noise", "out", "mix", "noise", {{"d33", '>', 0}, {"d28", '>', 0}}, "Mix Nse on, level", "MIX"),
        edge("mix", "out", "vcf1", "in"),
        edge("mix", "out", "vcf2", "in", {{"d38", '=', 0}}, "VCF Mode parallel (VCF 2 on the right)", "VCF"),
        edge("vcf1", "out", "vcf2", "in", {{"d38", '>', 0}}, "VCF Mode serial", "VCF"),
        edge("fenv", "out", "vcf1", "env", {{"d43", '!', 0.5}}, "VCF Env Level (centre: none; below: inverted)"),
        edge("fenv", "out", "vcf2", "env", {{"d43", '!', 0.5}}, "VCF Env Level (centre: none; below: inverted)"),
        edge("keys", "pitch", "vcf1", "key", {{"d37", '>', 0}}, "VCF KBD (key tracking)", "VCF"),
        edge("keys", "pitch", "vcf2", "key", {{"d37", '>', 0}}, "VCF KBD (key tracking)", "VCF"),
        edge("vcf1", "out", "vca", "left"),
        edge("vcf2", "out", "vca", "right"),
        edge("aenv", "out", "vca", "env"),
        edge("vca", "out", "out", "in", {{"d49", '>', 0}, {"d50", '>', 0}}, "Volume, On/Off", "OUT"),
    };
    d.notes = {"Mod Source Ext / Mix EXT: no external input in the plugin; Mod Shape Key/On = constant amount",
               "VCF Mode parallel: VCF 1 left, VCF 2 right; serial: VCF 1 into VCF 2, both sides"};
    return d;
}
