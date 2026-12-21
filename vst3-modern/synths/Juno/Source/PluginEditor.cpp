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
               .getChildFile("bristol-juno-brighton");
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

JunoProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton Juno panel device index (brightonJuno.c
// locations table). Value scale: device value = param * scale.
struct DeviceSync { const char* param; int device; float scale; };
const DeviceSync kDeviceSync[] = {
    {"power", 0, 1.0f},       {"pitchBendRange", 1, 1.0f},
    {"wheelVcf", 2, 1.0f},    {"tune", 3, 1.0f},
    {"glide", 4, 1.0f},       {"lfoManual", 5, 1.0f},
    {"keyTranspose", 6, 1.0f},{"hold", 7, 1.0f},
    {"lfoRate", 8, 1.0f},     {"lfoDelay", 9, 1.0f},
    {"lfoAuto", 10, 1.0f},    {"dcoLfoMod", 11, 1.0f},
    {"pwmAmount", 12, 1.0f},  {"pwmSource", 13, 1.0f},
    {"pulse", 14, 1.0f},      {"saw", 15, 1.0f},
    {"noiseLevel", 18, 1.0f},
    {"hpf", 19, 1.0f},        {"cutoff", 20, 1.0f},
    {"resonance", 21, 1.0f},  {"envPolarity", 22, 1.0f},
    {"envAmt", 23, 1.0f},     {"lfoAmt", 24, 1.0f},
    {"keyTrack", 25, 1.0f},   {"ampGate", 26, 1.0f},
    {"level", 27, 1.0f},      {"attack", 28, 1.0f},
    {"decay", 29, 1.0f},      {"sustain", 30, 1.0f},
    {"release", 31, 1.0f},    {"arpOn", 35, 1.0f},
    {"arpDir", 36, 1.0f},     {"arpRange", 37, 1.0f},
    {"arpRate", 38, 1.0f},
};
} // namespace

JunoEditor::JunoEditor(JunoProcessor& p) : AudioProcessorEditor(&p),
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

JunoEditor::~JunoEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void JunoEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol Juno: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-juno-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> JunoEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void JunoEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel occupies x>=93, y>=140 in Brighton pixels
    // (mods/wheels panel is x<94); see brightonJuno.c junoApp panels.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void JunoEditor::mouseUp(const juce::MouseEvent& e)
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

void JunoEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void JunoEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void JunoEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
        return;
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        auto it = lastSynced_.find(s.param);
        if (it == lastSynced_.end()
            || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, s.device, v * s.scale);
            lastSynced_[s.param] = v;
        }
    }
    // Chorus buttons I/II/III (devices 32/33/34).
    int chorus = (int) processor_.apvts.getRawParameterValue("chorus")
                     ->load();
    float key = (float) chorus;
    auto it = lastSynced_.find("chorus");
    if (it == lastSynced_.end() || it->second != key)
    {
        // Device "to" values are 1/2/4 (brightonJuno.c locations).
        bjSetDevice(brightonWin_, 32, (chorus & 1) ? 1.0f : 0.0f);
        bjSetDevice(brightonWin_, 33, (chorus & 2) ? 2.0f : 0.0f);
        bjSetDevice(brightonWin_, 34, (chorus & 4) ? 4.0f : 0.0f);
        lastSynced_["chorus"] = key;
    }
    // SubOsc: Square button (device 16) gates the slider (device
    // 17) inside Brighton (junoSublevel). The host param is the
    // effective level, so syncing the slider to 0 when Square is
    // off would destroy the slider position. Only push the slider
    // when the effective level is non-zero; Square shows on/off.
    float sub = processor_.apvts.getRawParameterValue("subLevel")->load();
    auto subIt = lastSynced_.find("subButton");
    if (subIt == lastSynced_.end() || subIt->second != sub)
    {
        if (sub > 0.0f)
            bjSetDevice(brightonWin_, 17, sub);
        bjSetDevice(brightonWin_, 16, sub > 0.0f ? 1.0f : 0.0f);
        lastSynced_["subButton"] = sub;
    }
    processor_.syncingToGui = false;
}

void JunoEditor::timerCallback()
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
