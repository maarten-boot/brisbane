/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjPresets.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjLog.h"

namespace
{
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
    root = bjCacheRoot()
               .getChildFile("bristol-rhodes-stage-73-brighton");
    int ok = 0;
    for (const auto& b : kBjBitmaps)
    {
        int size = 0;
        const char* data = BinaryData::getNamedResource(b.symbol, size);
        if (data == nullptr || size <= 0)
        {
            bjLog((juce::String("extractBitmaps: resource missing: ")
                   + b.symbol).toRawUTF8());
            continue;
        }
        auto file = root.getChildFile(b.relPath);
        file.getParentDirectory().createDirectory();
        if (file.replaceWithData(data, (size_t) size)
            && file.existsAsFile() && file.getSize() == size)
            ++ok;
        else
            bjLog((juce::String("extractBitmaps: write failed: ")
                   + file.getFullPathName()).toRawUTF8());
    }
    extractedCount = ok;
    rootOut = root;
    bjLog((juce::String("extractBitmaps: ") + juce::String(ok) + "/"
           + juce::String((int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0])))
           + " bitmaps in " + root.getFullPathName()).toRawUTF8());
    return ok;
}
constexpr int kNumBitmaps =
    (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));

RhodesProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton Rhodes panel device index
// (brightonRhodes.c: Opts panel 0 devices 0..11 = programme
// buttons + chorus knobs, Mods panel 1 devices 0..3 = Bass,
// Volume, panel switch, Chorus).
struct DeviceSync { const char* param; int panel; int device; float scale; };
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f}, {"d1", 0, 1, 1.0f},
    {"d2", 0, 2, 1.0f}, {"d3", 0, 3, 1.0f},
    {"d4", 0, 4, 1.0f}, {"d5", 0, 5, 1.0f},
    {"d6", 0, 6, 1.0f}, {"d7", 0, 7, 1.0f},
    {"d8", 0, 8, 1.0f}, {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f}, {"d11", 0, 11, 1.0f},
    {"d12", 1, 0, 1.0f}, {"d13", 1, 1, 1.0f},
    {"d14", 1, 2, 1.0f}, {"d15", 1, 3, 1.0f},
};
} // namespace

RhodesEditor::RhodesEditor(RhodesProcessor& p) : AudioProcessorEditor(&p),
                                           processor_(p)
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
        bjLog(brightonWin_ != nullptr ? "editor ctor: bjCreate ok"
                                      : "editor ctor: bjCreate FAILED");
    }
    else
    {
        bjLog("editor ctor: bitmap extraction incomplete, Brighton NOT started");
    }

    frame_ = juce::Image(juce::Image::ARGB, BJ_WIDTH, BJ_HEIGHT, false);
    setResizable(true, true);
    setResizeLimits(BJ_WIDTH / 2, BJ_HEIGHT / 2, BJ_WIDTH * 2,
                    BJ_HEIGHT * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio((double) BJ_WIDTH / (double) BJ_HEIGHT);
    setSize(BJ_WIDTH, BJ_HEIGHT);
    if (brightonWin_ != nullptr)
    {
        syncParamsToGui();
        bjMemorySeedFromCurrent();
        startTimerHz(30);
    }
    bjLog("editor ctor: end");
}

RhodesEditor::~RhodesEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void RhodesEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Rhodes Stage 73: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-rhodes-stage-73-log.txt in " + bjCacheRoot().getFullPathName() + " "
                         "(DiagLog build).",
                         getLocalBounds().reduced(20),
                         juce::Justification::centred, 3);
        return;
    }
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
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
}

juce::Point<int> RhodesEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void RhodesEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (52,662,900,305) in 1000-scale; in
    // 750x250 pixels: x 39..714, y 165..241. The Mods panel
    // (y 559..659) sits above it, outside.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void RhodesEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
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

void RhodesEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void RhodesEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void RhodesEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
        return;
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        const juce::String key = juce::String(s.param) + "@"
                                 + juce::String(s.panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end()
            || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, s.panel, s.device,
                        s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f)
                                       : v * s.scale);
            lastSynced_[key] = v;
        }
    }
    processor_.syncingToGui = false;
}

void RhodesEditor::timerCallback()
{
    if (brightonWin_ == nullptr) return;
    bjPump(brightonWin_);
    if (!juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        syncParamsToGui();
    if (bjFramebufferDirty())
        repaint();
}

// P4.7 presets: the memories' device values back to host parameters (BjPresets.h)
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    return bj::presetMap(kDeviceSync);
}

// P4.7 S-V20: the Schematic view's routing, from the voice code (parameter ids = Bristol devices): two FM
// stacks per note, two modulators into a carrier each, then the chorus.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Rhodes Stage 73";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 1.6f, {}, {"pitch"}, ""),
        block("bass", "BASS", U::Other, Shape::Box, 0.0f, 6.0f, {}, {"out"}, "General"),
        block("op1", "OP 1", U::Vco, Shape::Triangle, 3.2f, 0.0f, {"pitch", "fm"}, {"out"}, "Programme"),
        block("op2", "OP 2", U::Vco, Shape::Triangle, 3.2f, 2.6f, {"pitch", "fm"}, {"out"}, "Programme"),
        block("op3", "OP 3", U::Vco, Shape::Triangle, 6.8f, 1.3f, {"pitch", "mod"}, {"out"}, "Programme"),
        block("op4", "OP 4", U::Vco, Shape::Triangle, 3.2f, 5.2f, {"pitch", "fm"}, {"out"}, "Programme"),
        block("op5", "OP 5", U::Vco, Shape::Triangle, 3.2f, 7.8f, {"pitch", "fm"}, {"out"}, "Programme"),
        block("op6", "OP 6", U::Vco, Shape::Triangle, 6.8f, 6.5f, {"pitch", "mod"}, {"out"}, "Programme"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 10.4f, 3.6f, {"pair 1", "pair 2"}, {"out"}, "Programme"),
        block("chorus", "CHORUS", U::Effect, Shape::Triangle, 13.6f, 3.6f, {"in"}, {"out"}, "FX"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 16.8f, 3.6f, {"in"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 20.0f, 4.1f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "op1", "pitch"),
        edge("keys", "pitch", "op2", "pitch"),
        edge("keys", "pitch", "op3", "pitch"),
        edge("op1", "out", "op3", "mod", {}, "modulator (programme sets level and envelope)"),
        edge("op2", "out", "op3", "mod", {}, "modulator (programme sets level and envelope)"),
        edge("bass", "out", "op1", "fm", {{"d12", '>', 0}}, "Bass (= mod wheel): FM depth where the programme uses it"),
        edge("bass", "out", "op2", "fm", {{"d12", '>', 0}}, "Bass (= mod wheel): FM depth where the programme uses it"),
        edge("op3", "out", "mix", "pair 1", {}, "carrier"),
        edge("keys", "pitch", "op4", "pitch"),
        edge("keys", "pitch", "op5", "pitch"),
        edge("keys", "pitch", "op6", "pitch"),
        edge("op4", "out", "op6", "mod", {}, "modulator (programme sets level and envelope)"),
        edge("op5", "out", "op6", "mod", {}, "modulator (programme sets level and envelope)"),
        edge("bass", "out", "op4", "fm", {{"d12", '>', 0}}, "Bass (= mod wheel): FM depth where the programme uses it"),
        edge("bass", "out", "op5", "fm", {{"d12", '>', 0}}, "Bass (= mod wheel): FM depth where the programme uses it"),
        edge("op6", "out", "mix", "pair 2", {}, "carrier"),
        edge("mix", "out", "chorus", "in", {}, "Chorus (Speed, Depth, Scan, Gain)"),
        edge("chorus", "out", "vol", "in"),
        edge("vol", "out", "out", "in", {{"d13", '>', 0}}, "Volume"),
    };
    d.notes = {"Programme 1..8 chooses the FM voice: operator levels, ratios and envelopes",
               "two operator stacks per note (DX algorithm, Bristol DXalgoN case 3)"};
    return d;
}
