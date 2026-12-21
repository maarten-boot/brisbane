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
               .getChildFile("bristol-yamaha-dx7-brighton");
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

DxProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton DX panel device index
// (brightonDX.c: operator panels 0..5 devices 0..19,
// algorithm panel 6 devices 0..28). Spares (16..18), OP
// pictures (19) and the algorithm picture (148) are not
// synced: type -1/pic devices with junk memory values; the
// algorithm picture bitmap is set by dxAlgo itself.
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
    {"d20", 1, 0, 1.0f},
    {"d21", 1, 1, 1.0f},
    {"d22", 1, 2, 1.0f},
    {"d23", 1, 3, 1.0f},
    {"d24", 1, 4, 1.0f},
    {"d25", 1, 5, 1.0f},
    {"d26", 1, 6, 1.0f},
    {"d27", 1, 7, 1.0f},
    {"d28", 1, 8, 1.0f},
    {"d29", 1, 9, 1.0f},
    {"d30", 1, 10, 1.0f},
    {"d31", 1, 11, 1.0f},
    {"d32", 1, 12, 1.0f},
    {"d33", 1, 13, 1.0f},
    {"d34", 1, 14, 1.0f},
    {"d35", 1, 15, 1.0f},
    {"d40", 2, 0, 1.0f},
    {"d41", 2, 1, 1.0f},
    {"d42", 2, 2, 1.0f},
    {"d43", 2, 3, 1.0f},
    {"d44", 2, 4, 1.0f},
    {"d45", 2, 5, 1.0f},
    {"d46", 2, 6, 1.0f},
    {"d47", 2, 7, 1.0f},
    {"d48", 2, 8, 1.0f},
    {"d49", 2, 9, 1.0f},
    {"d50", 2, 10, 1.0f},
    {"d51", 2, 11, 1.0f},
    {"d52", 2, 12, 1.0f},
    {"d53", 2, 13, 1.0f},
    {"d54", 2, 14, 1.0f},
    {"d55", 2, 15, 1.0f},
    {"d60", 3, 0, 1.0f},
    {"d61", 3, 1, 1.0f},
    {"d62", 3, 2, 1.0f},
    {"d63", 3, 3, 1.0f},
    {"d64", 3, 4, 1.0f},
    {"d65", 3, 5, 1.0f},
    {"d66", 3, 6, 1.0f},
    {"d67", 3, 7, 1.0f},
    {"d68", 3, 8, 1.0f},
    {"d69", 3, 9, 1.0f},
    {"d70", 3, 10, 1.0f},
    {"d71", 3, 11, 1.0f},
    {"d72", 3, 12, 1.0f},
    {"d73", 3, 13, 1.0f},
    {"d74", 3, 14, 1.0f},
    {"d75", 3, 15, 1.0f},
    {"d80", 4, 0, 1.0f},
    {"d81", 4, 1, 1.0f},
    {"d82", 4, 2, 1.0f},
    {"d83", 4, 3, 1.0f},
    {"d84", 4, 4, 1.0f},
    {"d85", 4, 5, 1.0f},
    {"d86", 4, 6, 1.0f},
    {"d87", 4, 7, 1.0f},
    {"d88", 4, 8, 1.0f},
    {"d89", 4, 9, 1.0f},
    {"d90", 4, 10, 1.0f},
    {"d91", 4, 11, 1.0f},
    {"d92", 4, 12, 1.0f},
    {"d93", 4, 13, 1.0f},
    {"d94", 4, 14, 1.0f},
    {"d95", 4, 15, 1.0f},
    {"d100", 5, 0, 1.0f},
    {"d101", 5, 1, 1.0f},
    {"d102", 5, 2, 1.0f},
    {"d103", 5, 3, 1.0f},
    {"d104", 5, 4, 1.0f},
    {"d105", 5, 5, 1.0f},
    {"d106", 5, 6, 1.0f},
    {"d107", 5, 7, 1.0f},
    {"d108", 5, 8, 1.0f},
    {"d109", 5, 9, 1.0f},
    {"d110", 5, 10, 1.0f},
    {"d111", 5, 11, 1.0f},
    {"d112", 5, 12, 1.0f},
    {"d113", 5, 13, 1.0f},
    {"d114", 5, 14, 1.0f},
    {"d115", 5, 15, 1.0f},
    {"d120", 6, 0, 1.0f},
    {"d121", 6, 1, 1.0f},
    {"d122", 6, 2, 1.0f},
    {"d123", 6, 3, 1.0f},
    {"d124", 6, 4, 1.0f},
    {"d125", 6, 5, 1.0f},
    {"d126", 6, 6, 1.0f},
    {"d127", 6, 7, 1.0f},
    {"d128", 6, 8, 1.0f},
    {"d129", 6, 9, 1.0f},
    {"d130", 6, 10, 1.0f},
    {"d131", 6, 11, 1.0f},
    {"d132", 6, 12, 1.0f},
    {"d133", 6, 13, 1.0f},
    {"d134", 6, 14, 1.0f},
    {"d135", 6, 15, 1.0f},
    {"d136", 6, 16, 1.0f},
    {"d137", 6, 17, 1.0f},
    {"d138", 6, 18, 1.0f},
    {"d139", 6, 19, 1.0f},
    {"d140", 6, 20, 1.0f},
    {"d141", 6, 21, 1.0f},
    {"d142", 6, 22, 1.0f},
    {"d143", 6, 23, 1.0f},
    {"d144", 6, 24, 1.0f},
    {"d145", 6, 25, 1.0f},
    {"d146", 6, 26, 1.0f},
    {"d147", 6, 27, 1.0f},
};
} // namespace

DxEditor::DxEditor(DxProcessor& p) : AudioProcessorEditor(&p),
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

DxEditor::~DxEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void DxEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Yamaha DX7: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-yamaha-dx7-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> DxEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void DxEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (110,735,870,260) in 1000-scale; in
    // 820x300 pixels: x 90..803, y 220..298. The Mods panel
    // (19,745,90,230) sits left of it, outside.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void DxEditor::mouseUp(const juce::MouseEvent& e)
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

void DxEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void DxEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void DxEditor::syncParamsToGui()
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

void DxEditor::timerCallback()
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
