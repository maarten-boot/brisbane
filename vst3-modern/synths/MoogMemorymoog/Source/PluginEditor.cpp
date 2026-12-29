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
    root = bjCacheRoot().getChildFile("bristol-moog-memorymoog-brighton");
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

MemorymoogProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Memorymoog panel device index
// (brightonMemoryMoog.c locations table, devices 0..92 + 94;
// 93 autotune is momentary). Memory/MIDI buttons (95..110) and
// display/pic (111/112) are Brighton-internal.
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
    {"d55", 0, 55, 1.0f}, {"d56", 0, 56, 1.0f}, {"d57", 0, 57, 1.0f}, {"d58", 0, 58, 1.0f}, {"d59", 0, 59, 1.0f},
    {"d60", 0, 60, 1.0f}, {"d61", 0, 61, 1.0f}, {"d62", 0, 62, 1.0f}, {"d63", 0, 63, 1.0f}, {"d64", 0, 64, 1.0f},
    {"d65", 0, 65, 1.0f}, {"d66", 0, 66, 1.0f}, {"d67", 0, 67, 1.0f}, {"d68", 0, 68, 1.0f}, {"d69", 0, 69, 1.0f},
    {"d70", 0, 70, 1.0f}, {"d71", 0, 71, 1.0f}, {"d72", 0, 72, 1.0f}, {"d73", 0, 73, 1.0f}, {"d74", 0, 74, 1.0f},
    {"d75", 0, 75, 1.0f}, {"d76", 0, 76, 1.0f}, {"d77", 0, 77, 1.0f}, {"d78", 0, 78, 1.0f}, {"d79", 0, 79, 1.0f},
    {"d80", 0, 80, 1.0f}, {"d81", 0, 81, 1.0f}, {"d82", 0, 82, 1.0f}, {"d83", 0, 83, 1.0f}, {"d84", 0, 84, 1.0f},
    {"d85", 0, 85, 1.0f}, {"d86", 0, 86, 1.0f}, {"d87", 0, 87, 1.0f}, {"d88", 0, 88, 1.0f}, {"d89", 0, 89, 1.0f},
    {"d90", 0, 90, 1.0f}, {"d91", 0, 91, 1.0f}, {"d92", 0, 92, 1.0f}, {"d94", 0, 94, 1.0f},
};
} // namespace

MemorymoogEditor::MemorymoogEditor(MemorymoogProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

MemorymoogEditor::~MemorymoogEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void MemorymoogEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Moog Memorymoog: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-moog-memorymoog-log.txt in " +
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
juce::Point<int> MemorymoogEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> MemorymoogEditor::targetSize() const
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

void MemorymoogEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void MemorymoogEditor::applyPendingResize(bool now)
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

void MemorymoogEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (100,650,913,340) in 1000-scale; in
    // 817x310 pixels: x>=82, y>=202. The Mods panel (bend/mod
    // wheels, 14,656,86,334) is left of it at x<82 and must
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

void MemorymoogEditor::mouseUp(const juce::MouseEvent& e)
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

void MemorymoogEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void MemorymoogEditor::mouseMove(const juce::MouseEvent& e)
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

void MemorymoogEditor::syncParamsToGui()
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

void MemorymoogEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/memorymoog_voice.cpp (parameter ids d0..d94 = Bristol
// devices; a switch is on above 0). MOD = LFO x Mod Depth x mod wheel; POLY MOD = Osc 3 and the filter envelope.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Memorymoog";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.6f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.0f, 0.0f, {}, {"out"}, "LFO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.0f, 2.4f, {}, {"out"}, "MIX"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.0f, 4.8f, {"gate"}, {"out"}, "ENV VCF"),
        block("mod", "MOD", U::Lfo, Shape::Triangle, 6.0f, 0.0f, {"lfo", "wheel"}, {"out"}, "MOD"),
        block("pmod", "POLY MOD", U::Lfo, Shape::Triangle, 6.0f, 5.0f, {"osc 3", "env"}, {"out"}, "PolyMod"),
        block("vco3", "VCO 3", U::Vco, Shape::Triangle, 9.0f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 3"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 9.0f, 2.6f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 9.0f, 5.2f, {"pitch", "fm", "pwm", "sync"}, {"out"}, "VCO 2"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 12.0f, 0.6f, {"osc 1", "osc 2", "osc 3", "noise"}, {"out"},
              "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 15.0f, 0.2f, {"in", "env", "mod", "poly", "key"}, {"out"}, "VCF"),
        block("aenv", "ENV VCA", U::Env, Shape::Env, 15.0f, 5.2f, {"gate", "vel"}, {"out"}, "ENV VCA"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 18.0f, 1.0f, {"in", "cv"}, {"out"}, "OUT"),
        block("fx", "CHORUS", U::Effect, Shape::Triangle, 21.0f, 1.4f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 24.0f, 1.9f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vco1", "pitch"),
        edge("keys", "pitch", "vco2", "pitch"),
        edge("keys", "pitch", "vco3", "pitch", {{"d28", '=', 0}},
             "Osc3 KBD off in Bristol's sense: osc 3 follows the keys", "VCO 3"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("lfo", "out", "mod", "lfo"),
        edge("keys", "wheel", "mod", "wheel", {{"d90", '>', 0}}, "Mod Depth (x mod wheel)"),
        edge("mod", "out", "vco1", "fm", {{"d58", '>', 0}}, "Mod FM1"),
        edge("mod", "out", "vco2", "fm", {{"d59", '>', 0}}, "Mod FM2"),
        edge("mod", "out", "vco3", "fm", {{"d60", '>', 0}}, "Mod FM3"),
        edge("mod", "out", "vco1", "pwm", {{"d61", '>', 0}}, "Mod PW1"),
        edge("mod", "out", "vco2", "pwm", {{"d62", '>', 0}}, "Mod PW2"),
        edge("mod", "out", "vco3", "pwm", {{"d63", '>', 0}}, "Mod PW3"),
        edge("mod", "out", "vcf", "mod", {{"d64", '>', 0}}, "Mod Filter"),
        edge("vco3", "out", "pmod", "osc 3", {{"d65", '>', 0}}, "PolyMod Osc3"),
        edge("fenv", "out", "pmod", "env", {{"d66", '>', 0}}, "PolyMod Env (Contour: Osc3 x Env)"),
        edge("pmod", "out", "vco1", "fm", {{"d69", '>', 0}}, "PolyMod FM1"),
        edge("pmod", "out", "vco2", "fm", {{"d70", '>', 0}}, "PolyMod FM2"),
        edge("pmod", "out", "vco1", "pwm", {{"d71", '>', 0}}, "PolyMod PM1"),
        edge("pmod", "out", "vco2", "pwm", {{"d72", '>', 0}}, "PolyMod PM2"),
        edge("pmod", "out", "vcf", "poly", {{"d73", '>', 0}}, "PolyMod Filter"),
        edge("vco1", "out", "vco2", "sync", {{"d4", '>', 0}}, "Osc1 Sync (osc 2 synced to osc 1)", "VCO 1"),
        edge("vco1", "out", "mix", "osc 1", {{"d29", '>', 0}}, "Mix Osc1"),
        edge("vco2", "out", "mix", "osc 2", {{"d30", '>', 0}}, "Mix Osc2"),
        edge("vco3", "out", "mix", "osc 3", {{"d31", '>', 0}}, "Mix Osc3"),
        edge("noise", "out", "mix", "noise", {{"d32", '>', 0}}, "Mix Noise"),
        edge("mix", "out", "vcf", "in"),
        edge("fenv", "out", "vcf", "env", {{"d35", '>', 0}}, "VCF Env"),
        edge("keys", "pitch", "vcf", "key", {{"d40", '>', 0}}, "VCF KBD 1/3", "VCF"),
        edge("keys", "pitch", "vcf", "key", {{"d41", '>', 0}}, "VCF KBD 2/3", "VCF"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "fx", "in", {{"d50", '>', 0}}, "Prog Volume"),
        edge("fx", "out", "out", "in", {{"d92", '>', 0}}, "Master Volume (chorus: Depth, Gain)"),
    };
    d.notes = {"PolyMod Invert flips the poly mod; Osc3 LFO makes osc 3 a slow LFO",
               "pedals 1 and 2 (pitch, filter, volume, osc 2): no pedal input in the plugin"};
    return d;
}
