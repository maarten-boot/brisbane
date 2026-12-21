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
               .getChildFile("bristol-hammond-b3-brighton");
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

HammondB3Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton Hammond B3 panel device index
// (brightonHammondB3.c: HammondB3 panel 0 devices 0..34 =
// memory 0..34, Opts panel 1 devices 0..39 = memory 35..74,
// volume panel 2 device 0 = memory 75, leslie panel 3
// device 0 = memory 76; leslie device 1 is the GUI view
// switch and Memory/keyboard devices are not synced.)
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
    {"d35", 1, 0, 1.0f},
    {"d36", 1, 1, 1.0f},
    {"d37", 1, 2, 1.0f},
    {"d38", 1, 3, 1.0f},
    {"d39", 1, 4, 1.0f},
    {"d40", 1, 5, 1.0f},
    {"d41", 1, 6, 1.0f},
    {"d42", 1, 7, 1.0f},
    {"d43", 1, 8, 1.0f},
    {"d44", 1, 9, 1.0f},
    {"d45", 1, 10, 1.0f},
    {"d46", 1, 11, 1.0f},
    {"d47", 1, 12, 1.0f},
    {"d48", 1, 13, 1.0f},
    {"d49", 1, 14, 1.0f},
    {"d50", 1, 15, 1.0f},
    {"d51", 1, 16, 1.0f},
    {"d52", 1, 17, 1.0f},
    {"d53", 1, 18, 1.0f},
    {"d54", 1, 19, 1.0f},
    {"d55", 1, 20, 1.0f},
    {"d56", 1, 21, 1.0f},
    {"d57", 1, 22, 1.0f},
    {"d58", 1, 23, 1.0f},
    {"d59", 1, 24, 1.0f},
    {"d60", 1, 25, 1.0f},
    {"d61", 1, 26, 1.0f},
    {"d62", 1, 27, 1.0f},
    {"d63", 1, 28, 1.0f},
    {"d64", 1, 29, 1.0f},
    {"d65", 1, 30, 1.0f},
    {"d66", 1, 31, 1.0f},
    {"d67", 1, 32, 1.0f},
    {"d68", 1, 33, 1.0f},
    {"d69", 1, 34, 1.0f},
    {"d70", 1, 35, 1.0f},
    {"d71", 1, 36, 1.0f},
    {"d72", 1, 37, 1.0f},
    {"d73", 1, 38, 1.0f},
    {"d74", 1, 39, 1.0f},
    {"d75", 2, 0, 1.0f},
    {"d76", 3, 0, 1.0f},
};
} // namespace

HammondB3Editor::HammondB3Editor(HammondB3Processor& p) : AudioProcessorEditor(&p),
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

HammondB3Editor::~HammondB3Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void HammondB3Editor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Hammond B3: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-hammond-b3-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> HammondB3Editor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void HammondB3Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panels in 765x400 pixels: upper x54..725
    // y143..227, lower x57..722 y236..320, pedalboard
    // x199..581 y329..396. First 12 keys of each manual
    // (x<165) are preset keys, not notes: exclude them.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void HammondB3Editor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary panel keyboard: Brighton keys toggle on
        // press and ignore release, so re-press the same key
        // to switch it off (no droning stuck notes).
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void HammondB3Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void HammondB3Editor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void HammondB3Editor::syncParamsToGui()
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

void HammondB3Editor::timerCallback()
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
