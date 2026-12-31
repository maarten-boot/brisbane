/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjPresets.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjLog.h"
#include "BjControls.h"
#include "SidLabels.h"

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
    root = bjCacheRoot().getChildFile("bristol-sid-brighton");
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

SidProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton SID panel device index (main panel
// devices 0..117; memory/display devices 118..134 are not
// host parameters). Mode buttons 69..73 and LFO wave buttons
// 76..79 are radio groups whose Brighton routines ignore the
// value and act on any change, so syncParamsToGui only pushes
// the lit button of each group (see below).
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},     {"d1", 0, 1, 1.0f},     {"d2", 0, 2, 1.0f},     {"d3", 0, 3, 1.0f},
    {"d4", 0, 4, 1.0f},     {"d5", 0, 5, 1.0f},     {"d6", 0, 6, 1.0f},     {"d7", 0, 7, 1.0f},
    {"d8", 0, 8, 1.0f},     {"d9", 0, 9, 1.0f},     {"d10", 0, 10, 1.0f},   {"d11", 0, 11, 1.0f},
    {"d12", 0, 12, 1.0f},   {"d13", 0, 13, 1.0f},   {"d14", 0, 14, 1.0f},   {"d15", 0, 15, 1.0f},
    {"d16", 0, 16, 1.0f},   {"d17", 0, 17, 1.0f},   {"d18", 0, 18, 1.0f},   {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f},   {"d21", 0, 21, 1.0f},   {"d22", 0, 22, 1.0f},   {"d23", 0, 23, 1.0f},
    {"d24", 0, 24, 1.0f},   {"d25", 0, 25, 1.0f},   {"d26", 0, 26, 1.0f},   {"d27", 0, 27, 1.0f},
    {"d28", 0, 28, 1.0f},   {"d29", 0, 29, 1.0f},   {"d30", 0, 30, 1.0f},   {"d31", 0, 31, 1.0f},
    {"d32", 0, 32, 1.0f},   {"d33", 0, 33, 1.0f},   {"d34", 0, 34, 1.0f},   {"d35", 0, 35, 1.0f},
    {"d36", 0, 36, 1.0f},   {"d37", 0, 37, 1.0f},   {"d38", 0, 38, 1.0f},   {"d39", 0, 39, 1.0f},
    {"d40", 0, 40, 1.0f},   {"d41", 0, 41, 1.0f},   {"d42", 0, 42, 1.0f},   {"d43", 0, 43, 1.0f},
    {"d44", 0, 44, 1.0f},   {"d45", 0, 45, 1.0f},   {"d46", 0, 46, 1.0f},   {"d47", 0, 47, 1.0f},
    {"d48", 0, 48, 1.0f},   {"d49", 0, 49, 1.0f},   {"d50", 0, 50, 1.0f},   {"d51", 0, 51, 1.0f},
    {"d52", 0, 52, 1.0f},   {"d53", 0, 53, 1.0f},   {"d54", 0, 54, 1.0f},   {"d55", 0, 55, 1.0f},
    {"d56", 0, 56, 1.0f},   {"d57", 0, 57, 1.0f},   {"d58", 0, 58, 1.0f},   {"d59", 0, 59, 1.0f},
    {"d60", 0, 60, 1.0f},   {"d61", 0, 61, 1.0f},   {"d62", 0, 62, 1.0f},   {"d63", 0, 63, 1.0f},
    {"d64", 0, 64, 1.0f},   {"d65", 0, 65, 1.0f},   {"d66", 0, 66, 1.0f},   {"d67", 0, 67, 1.0f},
    {"d68", 0, 68, 1.0f},   {"d69", 0, 69, 1.0f},   {"d70", 0, 70, 1.0f},   {"d71", 0, 71, 1.0f},
    {"d72", 0, 72, 1.0f},   {"d73", 0, 73, 1.0f},   {"d74", 0, 74, 1.0f},   {"d75", 0, 75, 1.0f},
    {"d76", 0, 76, 1.0f},   {"d77", 0, 77, 1.0f},   {"d78", 0, 78, 1.0f},   {"d79", 0, 79, 1.0f},
    {"d80", 0, 80, 1.0f},   {"d81", 0, 81, 1.0f},   {"d82", 0, 82, 1.0f},   {"d83", 0, 83, 1.0f},
    {"d84", 0, 84, 1.0f},   {"d85", 0, 85, 1.0f},   {"d86", 0, 86, 1.0f},   {"d87", 0, 87, 1.0f},
    {"d88", 0, 88, 1.0f},   {"d89", 0, 89, 1.0f},   {"d90", 0, 90, 1.0f},   {"d91", 0, 91, 1.0f},
    {"d92", 0, 92, 1.0f},   {"d93", 0, 93, 1.0f},   {"d94", 0, 94, 1.0f},   {"d95", 0, 95, 1.0f},
    {"d96", 0, 96, 1.0f},   {"d97", 0, 97, 1.0f},   {"d98", 0, 98, 1.0f},   {"d99", 0, 99, 1.0f},
    {"d100", 0, 100, 1.0f}, {"d101", 0, 101, 1.0f}, {"d102", 0, 102, 1.0f}, {"d103", 0, 103, 1.0f},
    {"d104", 0, 104, 1.0f}, {"d105", 0, 105, 1.0f}, {"d106", 0, 106, 1.0f}, {"d107", 0, 107, 1.0f},
    {"d108", 0, 108, 1.0f}, {"d109", 0, 109, 1.0f}, {"d110", 0, 110, 1.0f}, {"d111", 0, 111, 1.0f},
    {"d112", 0, 112, 1.0f}, {"d113", 0, 113, 1.0f}, {"d114", 0, 114, 1.0f}, {"d115", 0, 115, 1.0f},
    {"d116", 0, 116, 1.0f}, {"d117", 0, 117, 1.0f},
};
} // namespace

SidEditor::SidEditor(SidProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

SidEditor::~SidEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void SidEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - SID: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-sid-log.txt in " +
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
    bj::drawControls(g, brightonWin_, getLocalBounds().toFloat());                               // G43 (S-V26)
    bj::sid::drawLabels(g, getLocalBounds().toFloat(), juce::String::fromUTF8(bjDisplayText())); // G42
}

// G29: Brighton window pixels = the framebuffer's current size
juce::Point<int> SidEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> SidEditor::targetSize() const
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

void SidEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void SidEditor::applyPendingResize(bool now)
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

void SidEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (90,680,893,318) in 1000-scale; in
    // 1000x330 pixels: x 90..983, y 224..329. The Mods panel
    // (32,695,50,220) sits left of it, outside.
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

void SidEditor::mouseUp(const juce::MouseEvent& e)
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

void SidEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void SidEditor::mouseMove(const juce::MouseEvent& e)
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

void SidEditor::syncParamsToGui()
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
        const bool radioOff = ((s.device >= 69 && s.device <= 73) || (s.device >= 76 && s.device <= 79)) && v <= 0.5f;
        if (!radioOff && (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f))
        {
            bjSetDevicePanel(brightonWin_, s.panel, s.device, s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f) : v * s.scale);
            lastSynced_[key] = v;
        }
    }
    processor_.syncingToGui = false;
}

void SidEditor::timerCallback()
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

// P4.7: brightonSID.c loads a memory with loadMemory + loadMemoryShim (Load button, MIDI program change).
// (a) In Poly-1 (memory 70 set) sidVoiceShim gangs the voices: a voice control 0..15, 20..35, 40..55 written in the
//     load copies its value to the other two voices; the load reads each memory value when it gets there, so voice
//     1's values (written first) reach voices 2 and 3.
// (b) loadMemoryShim recovers the old key mode layout when memory 109 is 0: the first set button k of 70..73 moves to
//     69 + k.
// (c) With Poly-1 still set it copies voice 1 (0..19) onto voices 2 and 3.
// (d) Device 110 (withdrawn scale, range 0..15) rounds as libbrighton brightonScale.c considercallback does: the
//     device value goes through (to - v) / to and back in float, a fraction above 0.5 rounds up (0.5 -> 1 here).
// Parameters d<N> are memory value N.
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    float m[118];
    for (int i = 0; i < 118; ++i)
    {
        m[i] = slot[i];
    }
    if (m[70] != 0.0f)
    {
        for (int i = 0; i < 16; ++i)
        {
            m[20 + i] = m[40 + i] = m[i];
        }
    }
    if (m[109] == 0.0f)
    {
        const int k = m[70] != 0.0f ? 0 : m[71] != 0.0f ? 1 : m[72] != 0.0f ? 2 : m[73] != 0.0f ? 3 : 0;
        m[70 + k] = 0.0f;
        m[69 + k] = 1.0f;
    }
    if (m[70] != 0.0f)
    {
        for (int i = 0; i < 20; ++i)
        {
            m[20 + i] = m[40 + i] = m[i];
        }
    }
    {
        const float to = 15.0f;
        float dv = juce::jlimit(0.0f, 1.0f, (to - m[110]) / to);
        float cv = (1.0f - dv) * to;
        m[110] = cv - (float) (int) cv > 0.5f ? (float) ((int) cv + 1) : (float) (int) cv;
    }
    for (int i = 0; i < 118; ++i)
    {
        if (m[i] != slot[i])
        {
            set(("d" + juce::String(i)).toRawUTF8(), m[i]);
        }
    }
}

// P4.7 S-V20: schematic (sid_voice.cpp: controller(), deviceOperator()); devices d0..d117
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "SID";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.0f, {}, {"notes"}, "Mods"),
        block("assign", "KEY ASSIGN", U::Other, Shape::Box, 3.0f, 3.8f, {"notes"}, {"pitch", "gate"}, "Mods"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.0f, 0.0f, {}, {"out"}, "LFO"),
        block("menv", "MOD ENV", U::Env, Shape::Env, 3.0f, 7.6f, {"gate"}, {"out"}, "MOD"),
        opening(block("osc1", "VOICE 1", U::Vco, Shape::Triangle, 6.6f, 0.0f, {"pitch", "pw", "sync", "ring"},
                      {"noise", "tri", "ramp", "sqr"}, "VCO"),
                "Voice 1"),
        opening(block("env1", "ENV 1", U::Env, Shape::Env, 10.2f, 0.5f, {"in", "gate"}, {"out"}, "ENV"), "Voice 1"),
        opening(block("osc2", "VOICE 2", U::Vco, Shape::Triangle, 6.6f, 3.6f, {"pitch", "pw", "sync", "ring"},
                      {"noise", "tri", "ramp", "sqr"}, "VCO"),
                "Voice 2"),
        opening(block("env2", "ENV 2", U::Env, Shape::Env, 10.2f, 4.1f, {"in", "gate"}, {"out"}, "ENV"), "Voice 2"),
        opening(block("osc3", "VOICE 3", U::Vco, Shape::Triangle, 6.6f, 7.2f, {"pitch", "pw", "sync", "ring"},
                      {"noise", "tri", "ramp", "sqr"}, "VCO"),
                "Voice 3"),
        opening(block("env3", "ENV 3", U::Env, Shape::Env, 10.2f, 7.7f, {"in", "gate"}, {"out"}, "ENV"), "Voice 3"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 13.8f, 1.6f, {"v1", "v2", "v3", "lfo", "env"}, {"lp", "bp", "hp"},
              "VCF"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 17.4f, 2.8f, {"filter", "direct"}, {"out"}, "VCF"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 20.8f, 2.8f, {"in"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 24.2f, 3.2f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "notes", "assign", "notes"),
        edge("assign", "pitch", "osc1", "pitch"),
        edge("assign", "gate", "env1", "gate"),
        edge("osc1", "noise", "env1", "in", {{"d0", '>', 0.5}}, "V1-Noise", "NOISE"),
        edge("osc1", "tri", "env1", "in", {{"d1", '>', 0.5}}, "V1-Tri", "VCO"),
        edge("osc1", "ramp", "env1", "in", {{"d2", '>', 0.5}}, "V1-Ramp", "VCO"),
        edge("osc1", "sqr", "env1", "in", {{"d3", '>', 0.5}}, "V1-Square", "VCO"),
        edge("osc3", "sqr", "osc1", "sync", {{"d9", '>', 0.5}}, "V1 Sync from voice 3"),
        edge("osc3", "tri", "osc1", "ring", {{"d8", '>', 0.5}}, "V1 Ring mod from voice 3 (with Tri)", "General"),
        edge("lfo", "out", "osc1", "pw", {{"d80", '>', 0.5}}, "LFO-PW-V1", "LFO"),
        edge("lfo", "out", "osc1", "pitch", {{"d83", '>', 0.5}}, "LFO-FM-V1", "LFO"),
        edge("menv", "out", "osc1", "pw", {{"d99", '>', 0.5}}, "ModEnv-PW-V1", "MOD"),
        edge("menv", "out", "osc1", "pitch", {{"d95", '>', 0.5}}, "ModEnv-FM-V1", "MOD"),
        openingIn(
            edge("env1", "out", "vcf", "v1", {{"d10", '<', 0.5}, {"d11", '>', 0.5}}, "V1-Filt on, not muted", "VCF"),
            "Voice 1"),
        openingIn(edge("env1", "out", "mix", "direct", {{"d10", '<', 0.5}, {"d11", '<', 0.5}},
                       "V1-Filt off, V1-Mute off", "VCF"),
                  "Voice 1"),
        edge("assign", "pitch", "osc2", "pitch"),
        edge("assign", "gate", "env2", "gate"),
        edge("osc2", "noise", "env2", "in", {{"d20", '>', 0.5}}, "V2-Noise", "NOISE"),
        edge("osc2", "tri", "env2", "in", {{"d21", '>', 0.5}}, "V2-Tri", "VCO"),
        edge("osc2", "ramp", "env2", "in", {{"d22", '>', 0.5}}, "V2-Ramp", "VCO"),
        edge("osc2", "sqr", "env2", "in", {{"d23", '>', 0.5}}, "V2-Square", "VCO"),
        edge("osc1", "sqr", "osc2", "sync", {{"d29", '>', 0.5}}, "V2 Sync from voice 1"),
        edge("osc1", "tri", "osc2", "ring", {{"d28", '>', 0.5}}, "V2 Ring mod from voice 1 (with Tri)", "General"),
        edge("lfo", "out", "osc2", "pw", {{"d81", '>', 0.5}}, "LFO-PW-V2", "LFO"),
        edge("lfo", "out", "osc2", "pitch", {{"d84", '>', 0.5}}, "LFO-FM-V2", "LFO"),
        edge("menv", "out", "osc2", "pw", {{"d100", '>', 0.5}}, "ModEnv-PW-V2", "MOD"),
        edge("menv", "out", "osc2", "pitch", {{"d96", '>', 0.5}}, "ModEnv-FM-V2", "MOD"),
        openingIn(
            edge("env2", "out", "vcf", "v2", {{"d30", '<', 0.5}, {"d31", '>', 0.5}}, "V2-Filt on, not muted", "VCF"),
            "Voice 2"),
        openingIn(edge("env2", "out", "mix", "direct", {{"d30", '<', 0.5}, {"d31", '<', 0.5}},
                       "V2-Filt off, V2-Mute off", "VCF"),
                  "Voice 2"),
        edge("assign", "pitch", "osc3", "pitch"),
        edge("assign", "gate", "env3", "gate"),
        edge("osc3", "noise", "env3", "in", {{"d40", '>', 0.5}}, "V3-Noise", "NOISE"),
        edge("osc3", "tri", "env3", "in", {{"d41", '>', 0.5}}, "V3-Tri", "VCO"),
        edge("osc3", "ramp", "env3", "in", {{"d42", '>', 0.5}}, "V3-Ramp", "VCO"),
        edge("osc3", "sqr", "env3", "in", {{"d43", '>', 0.5}}, "V3-Square", "VCO"),
        edge("osc2", "sqr", "osc3", "sync", {{"d49", '>', 0.5}}, "V3 Sync from voice 2"),
        edge("osc2", "tri", "osc3", "ring", {{"d48", '>', 0.5}}, "V3 Ring mod from voice 2 (with Tri)", "General"),
        edge("lfo", "out", "osc3", "pw", {{"d82", '>', 0.5}}, "LFO-PW-V3", "LFO"),
        edge("lfo", "out", "osc3", "pitch", {{"d85", '>', 0.5}}, "LFO-FM-V3", "LFO"),
        edge("menv", "out", "osc3", "pw", {{"d101", '>', 0.5}}, "ModEnv-PW-V3", "MOD"),
        edge("menv", "out", "osc3", "pitch", {{"d97", '>', 0.5}}, "ModEnv-FM-V3", "MOD"),
        openingIn(edge("env3", "out", "vcf", "v3", {{"d51", '>', 0.5}}, "V3-Filt on", "VCF"), "Voice 3"),
        openingIn(edge("env3", "out", "mix", "direct", {{"d50", '<', 0.5}, {"d51", '<', 0.5}},
                       "V3-Filt off, V3-Mute off", "VCF"),
                  "Voice 3"),
        edge("assign", "gate", "menv", "gate"),
        edge("lfo", "out", "vcf", "lfo", {{"d86", '>', 0.5}}, "LFO-FM-Filt", "LFO"),
        edge("menv", "out", "vcf", "env", {{"d98", '>', 0.5}}, "ModEnv-FM-Filt", "MOD"),
        edge("vcf", "lp", "mix", "filter", {{"d62", '>', 0.5}}, "VCF-LP"),
        edge("vcf", "bp", "mix", "filter", {{"d61", '>', 0.5}}, "VCF-BP"),
        edge("vcf", "hp", "mix", "filter", {{"d60", '>', 0.5}}, "VCF-HP"),
        edge("mix", "out", "vol", "in"),
        edge("vol", "out", "out", "in", {{"d68", '>', 0}}, "MasterVolume"),
    };
    d.notes = {
        "two SID chips: voices 1..3 on one, the LFO and Mod Env on the second chip's voice 3",
        "Key Assign = Mode (mono, poly, arpeggiator); VCF-Mix feeds the unfiltered sound forward; V3-Mute only cuts the direct path"};
    return d;
}
