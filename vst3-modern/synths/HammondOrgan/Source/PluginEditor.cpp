/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjControls.h" // G43
#include "BjPresets.h"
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
    root = bjCacheRoot().getChildFile("bristol-hammond-organ-brighton");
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

HammondProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Hammond panel device index
// (brightonHammond.c: Options panel 0 devices 0..26 =
// memory 0..26, Harmonics panel 1 devices 0..8 = memory
// 27..35, Modulations panel 2 devices 0..13 = memory
// 36..49, Volume panel 3 device 0 = memory 50; Memories
// panel devices are GUI/memory only, not synced.)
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
    {"d25", 0, 25, 1.0f}, {"d26", 0, 26, 1.0f}, {"d27", 1, 0, 1.0f},  {"d28", 1, 1, 1.0f},  {"d29", 1, 2, 1.0f},
    {"d30", 1, 3, 1.0f},  {"d31", 1, 4, 1.0f},  {"d32", 1, 5, 1.0f},  {"d33", 1, 6, 1.0f},  {"d34", 1, 7, 1.0f},
    {"d35", 1, 8, 1.0f},  {"d36", 2, 0, 1.0f},  {"d37", 2, 1, 1.0f},  {"d38", 2, 2, 1.0f},  {"d39", 2, 3, 1.0f},
    {"d40", 2, 4, 1.0f},  {"d41", 2, 5, 1.0f},  {"d42", 2, 6, 1.0f},  {"d43", 2, 7, 1.0f},  {"d44", 2, 8, 1.0f},
    {"d45", 2, 9, 1.0f},  {"d46", 2, 10, 1.0f}, {"d47", 2, 11, 1.0f}, {"d48", 2, 12, 1.0f}, {"d49", 2, 13, 1.0f},
    {"d50", 3, 0, 1.0f},
};
} // namespace

HammondEditor::HammondEditor(HammondProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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
        // load of slot 1). Suppress those callbacks so they cannot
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

HammondEditor::~HammondEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void HammondEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Hammond Organ: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-hammond-organ-log.txt in " +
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
juce::Point<int> HammondEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> HammondEditor::targetSize() const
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

void HammondEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void HammondEditor::applyPendingResize(bool now)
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

void HammondEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    int button = e.mods.isRightButtonDown() ? 3 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void HammondEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    repaint();
}

void HammondEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void HammondEditor::mouseMove(const juce::MouseEvent& e)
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

void HammondEditor::syncParamsToGui()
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

void HammondEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/hammond_voice.cpp (parameter ids d0..d50 = Bristol
// devices): tonewheels, drawbars, percussion buses, vibrato, reverb, Leslie.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Hammond";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 3.0f, {}, {"note", "gate"}, ""),
        block("wheels", "TONEWHEELS", U::Vco, Shape::Triangle, 3.2f, 0.6f, {"note"},
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, "Drawbars"),
        block("bars", "DRAWBARS", U::Mix, Shape::Triangle, 7.2f, 0.6f,
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, {"main", "perc"}, "Drawbars"),
        block("penv", "PERC ENV", U::Env, Shape::Env, 7.2f, 9.6f, {"gate"}, {"out"}, "Percussion"),
        block("perc", "PERC", U::Vca, Shape::Triangle, 11.2f, 7.0f, {"in", "env"}, {"out"}, "Percussion"),
        block("vibra", "VIBRATO", U::Effect, Shape::Triangle, 11.2f, 0.0f, {"in"}, {"out"}, "FX"),
        block("sum", "SUM", U::Mix, Shape::Triangle, 14.4f, 2.0f, {"vibra", "dry", "perc"}, {"out"}, "General"),
        block("rev", "REVERB", U::Effect, Shape::Triangle, 17.6f, 0.6f, {"in"}, {"out"}, "FX"),
        block("leslie", "LESLIE", U::Effect, Shape::Triangle, 20.8f, 2.0f, {"in", "dry"}, {"out"}, "FX"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 24.0f, 2.0f, {"in"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 27.2f, 2.5f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "note", "wheels", "note"),
        edge("wheels", "16'", "bars", "16'", {{"d27", '>', 0}}, "Drawbar 16"),
        edge("wheels", "5 1/3'", "bars", "5 1/3'", {{"d28", '>', 0}}, "Drawbar 5 1/3"),
        edge("wheels", "8'", "bars", "8'", {{"d29", '>', 0}}, "Drawbar 8"),
        edge("wheels", "4'", "bars", "4'", {{"d30", '>', 0}}, "Drawbar 4"),
        edge("wheels", "2 2/3'", "bars", "2 2/3'", {{"d31", '>', 0}}, "Drawbar 2 2/3"),
        edge("wheels", "2'", "bars", "2'", {{"d32", '>', 0}}, "Drawbar 2"),
        edge("wheels", "1 3/5'", "bars", "1 3/5'", {{"d33", '>', 0}}, "Drawbar 1 3/5"),
        edge("wheels", "1 1/3'", "bars", "1 1/3'", {{"d34", '>', 0}}, "Drawbar 1 1/3"),
        edge("wheels", "1'", "bars", "1'", {{"d35", '>', 0}}, "Drawbar 1"),
        edge("keys", "gate", "penv", "gate", {}, "first key after all keys up (single trigger)", "Percussion"),
        edge("bars", "perc", "perc", "in", {{"d41", '=', 1}, {"d30", '>', 0}},
             "Percussion Bus 3: the 4' drawbar to the percussion"),
        edge("bars", "perc", "perc", "in", {{"d42", '=', 1}, {"d31", '>', 0}},
             "Percussion Bus 4: the 2 2/3' drawbar to the percussion"),
        edge("penv", "out", "perc", "env", {}, "Decay Select (A/B)"),
        edge("perc", "out", "sum", "perc", {}, "the percussion skips the vibrato", "Percussion"),
        edge("bars", "main", "vibra", "in", {{"d39", '=', 1}}, "Vibrato on (Selector, Chorus)", "FX"),
        edge("vibra", "out", "sum", "vibra"),
        edge("bars", "main", "sum", "dry", {{"d39", '=', 0}}, "Vibrato off", "FX"),
        edge("sum", "out", "rev", "in", {{"d45", '=', 1}}, "Reverb 1", "FX"),
        edge("sum", "out", "rev", "in", {{"d46", '=', 1}}, "Reverb 2", "FX"),
        edge("rev", "out", "leslie", "in"),
        edge("sum", "out", "leslie", "dry", {{"d45", '=', 0}, {"d46", '=', 0}}, "Reverb off: dry", "FX"),
        edge("leslie", "out", "vol", "in", {}, "Leslie on rotates (Fast, Type, Brake); off passes through"),
        edge("vol", "out", "out", "in", {{"d50", '>', 0}}, "Volume"),
    };
    d.notes = {"Bright, Preacher, Compress, Grooming and Click shape the tone; Overdrive drives the Leslie"};
    return d;
}
