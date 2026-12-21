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
               .getChildFile("bristol-crumar-trilogy-brighton");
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

TrilogyProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton Trilogy panel device index
// (brightonTrilogy.c: TRILOGY panel 0 devices 0..69 in memory
// order; Options panel 3 devices 0..18 = memory 47..65;
// Mods panel 2 devices 0..3 = envelope memory 66..69).
struct DeviceSync { const char* param; int panel; int device; float scale; };
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},
    {"d1", 0, 1, 1.0f},
    {"d2", 0, 2, 1.0f},
    {"d3", 0, 3, 1.0f},
    {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},
    {"d6", 0, 6, 1.0f},
    {"d7", 0, 7, 1.0f},
    {"d8", 0, 8, 1.0f},
    {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f},
    {"d11", 0, 11, 1.0f},
    {"d12", 0, 12, 1.0f},
    {"d13", 0, 13, 1.0f},
    {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f},
    {"d16", 0, 16, 1.0f},
    {"d17", 0, 17, 1.0f},
    {"d18", 0, 18, 1.0f},
    {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f},
    {"d21", 0, 21, 1.0f},
    {"d22", 0, 22, 1.0f},
    {"d23", 0, 23, 1.0f},
    {"d24", 0, 24, 1.0f},
    {"d25", 0, 25, 1.0f},
    {"d26", 0, 26, 1.0f},
    {"d27", 0, 27, 1.0f},
    {"d28", 0, 28, 1.0f},
    {"d29", 0, 29, 1.0f},
    {"d30", 0, 30, 1.0f},
    {"d31", 0, 31, 1.0f},
    {"d32", 0, 32, 1.0f},
    {"d33", 0, 33, 1.0f},
    {"d34", 0, 34, 1.0f},
    {"d35", 0, 35, 1.0f},
    {"d36", 0, 36, 1.0f},
    {"d37", 0, 37, 1.0f},
    {"d38", 0, 38, 1.0f},
    {"d39", 0, 39, 1.0f},
    {"d40", 0, 40, 1.0f},
    {"d41", 0, 41, 1.0f},
    {"d42", 0, 42, 1.0f},
    {"d43", 0, 43, 1.0f},
    {"d44", 0, 44, 1.0f},
    {"d45", 0, 45, 1.0f},
    {"d46", 0, 46, 1.0f},
    {"d47", 3, 0, 1.0f},
    {"d48", 3, 1, 1.0f},
    {"d49", 3, 2, 1.0f},
    {"d50", 3, 3, 1.0f},
    {"d51", 3, 4, 1.0f},
    {"d52", 3, 5, 1.0f},
    {"d53", 3, 6, 1.0f},
    {"d54", 3, 7, 1.0f},
    {"d55", 3, 8, 1.0f},
    {"d56", 3, 9, 1.0f},
    {"d57", 3, 10, 1.0f},
    {"d58", 3, 11, 1.0f},
    {"d59", 3, 12, 1.0f},
    {"d60", 3, 13, 1.0f},
    {"d61", 3, 14, 1.0f},
    {"d62", 3, 15, 1.0f},
    {"d63", 3, 16, 1.0f},
    {"d64", 3, 17, 1.0f},
    {"d65", 3, 18, 1.0f},
    {"d66", 2, 0, 1.0f},
    {"d66", 0, 66, 1.0f},
    {"d67", 2, 1, 1.0f},
    {"d67", 0, 67, 1.0f},
    {"d68", 2, 2, 1.0f},
    {"d68", 0, 68, 1.0f},
    {"d69", 2, 3, 1.0f},
    {"d69", 0, 69, 1.0f},
};
} // namespace

TrilogyEditor::TrilogyEditor(TrilogyProcessor& p) : AudioProcessorEditor(&p),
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

TrilogyEditor::~TrilogyEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void TrilogyEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Crumar Trilogy: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-crumar-trilogy-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> TrilogyEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void TrilogyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (200,690,785,290) in 1000-scale; in
    // 900x385 pixels: x 180..886, y 265..376. Mods panel
    // (x 27..171) sits beside it, outside this rect.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void TrilogyEditor::mouseUp(const juce::MouseEvent& e)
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

void TrilogyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void TrilogyEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void TrilogyEditor::syncParamsToGui()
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

void TrilogyEditor::timerCallback()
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
