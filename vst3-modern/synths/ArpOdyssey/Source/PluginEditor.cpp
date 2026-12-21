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
               .getChildFile("bristol-sequential-odyssey-brighton");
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

OdysseyProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
}

// APVTS param -> Brighton Odyssey panel device index
// (brightonOdyssey.c locations table, devices 0..60; bjSetDevice
// addresses panel 0 and odysseyCallback syncs the alt panel 4).
// Raw APVTS values are in device units except the inverted
// repeat/dual switches (53/54/55/60, scale -1: device 0 = on).
// Transpose (device 1) is Brighton-internal (odysseyTranspose
// sends nothing to the engine; it offsets the panel keyboard),
// so it is not synced. altPanel has no device.
struct DeviceSync { const char* param; int device; float scale; };
const DeviceSync kDeviceSync[] = {
    {"glide", 0, 1.0f},
    {"vco1Fm1", 2, 1.0f},
    {"vco1Fm2", 3, 1.0f},
    {"vco1Pw", 4, 1.0f},
    {"vco1Pwm", 5, 1.0f},
    {"vco1Coarse", 6, 1.0f},
    {"vco1Fine", 7, 1.0f},
    {"vco1Mod1Sin", 8, 1.0f},
    {"vco1Mod2Sh", 9, 1.0f},
    {"vco1PwmSine", 10, 1.0f},
    {"vco1Kbd", 11, 1.0f},
    {"vco2Fm1", 12, 1.0f},
    {"vco2Fm2", 13, 1.0f},
    {"vco2Pw", 14, 1.0f},
    {"vco2Pwm", 15, 1.0f},
    {"vco2Coarse", 16, 1.0f},
    {"vco2Fine", 17, 1.0f},
    {"vco2Mod1Sin", 18, 1.0f},
    {"vco2Mod2Sh", 19, 1.0f},
    {"vco2PwmSine", 20, 1.0f},
    {"vco2Sync", 21, 1.0f},
    {"shMix1", 22, 1.0f},
    {"shMix2", 23, 1.0f},
    {"shGain", 24, 1.0f},
    {"lfoFreq", 25, 1.0f},
    {"shMix1Ramp", 26, 1.0f},
    {"shMix2Noise", 27, 1.0f},
    {"shTrigKbd", 28, 1.0f},
    {"mix1", 29, 1.0f},
    {"mix2", 30, 1.0f},
    {"mix3", 31, 1.0f},
    {"vcfMod1", 32, 1.0f},
    {"vcfMod2", 33, 1.0f},
    {"vcfMod3", 34, 1.0f},
    {"vcaEnvLvl", 35, 1.0f},
    {"cutoff", 36, 1.0f},
    {"resonance", 37, 1.0f},
    {"hpfCutoff", 38, 1.0f},
    {"vcaGain", 39, 1.0f},
    {"mixNoise", 40, 1.0f},
    {"mixVco1Ramp", 41, 1.0f},
    {"mixVco2Ramp", 42, 1.0f},
    {"vcfMod1Sh", 43, -1.0f},
    {"vcfMod2Sh", 44, 1.0f},
    {"vcfMod3Adsr", 45, 1.0f},
    {"vcaAr", 46, 1.0f},
    {"attack", 47, 1.0f},
    {"decay", 48, 1.0f},
    {"sustain", 49, 1.0f},
    {"release", 50, 1.0f},
    {"arAttack", 51, 1.0f},
    {"arRelease", 52, 1.0f},
    {"adsrRepeat", 53, -1.0f},
    {"multitrig", 54, -1.0f},
    {"arRepeat", 55, -1.0f},
    {"noisePink", 56, 1.0f},
    {"pitchFlat", 57, 1.0f},
    {"pitchTrill", 58, 1.0f},
    {"pitchSharp", 59, 1.0f},
    {"vco2Dual", 60, -1.0f},
};
} // namespace

OdysseyEditor::OdysseyEditor(OdysseyProcessor& p) : AudioProcessorEditor(&p),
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

OdysseyEditor::~OdysseyEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void OdysseyEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - ARP Odyssey: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-odyssey-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> OdysseyEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void OdysseyEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (60,750,900,250) in 1000-scale; in
    // 600x450 pixels: x>=36, y>=338 (memory strip above it).
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void OdysseyEditor::mouseUp(const juce::MouseEvent& e)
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

void OdysseyEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void OdysseyEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void OdysseyEditor::syncParamsToGui()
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
            bjSetDevice(brightonWin_, s.device,
                        s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f)
                                       : v * s.scale);
            lastSynced_[s.param] = v;
        }
    }
    processor_.syncingToGui = false;
}

void OdysseyEditor::timerCallback()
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
