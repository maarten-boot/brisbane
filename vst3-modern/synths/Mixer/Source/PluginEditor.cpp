/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BitmapManifest.h"
#include "BjControls.h" // G43
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <vector>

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
    root = bjCacheRoot().getChildFile("bristol-mixer-brighton");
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

MixerProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

} // namespace

MixerEditor::MixerEditor(MixerProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

MixerEditor::~MixerEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void MixerEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Mixer: Brighton bitmaps failed to extract.\n"
                         "The mixer still processes audio; see bristol-mixer-log.txt in " +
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
juce::Point<int> MixerEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> MixerEditor::targetSize() const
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

void MixerEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void MixerEditor::applyPendingResize(bool now)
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

void MixerEditor::mouseDown(const juce::MouseEvent& e)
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

void MixerEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    repaint();
}

void MixerEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void MixerEditor::mouseMove(const juce::MouseEvent& e)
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

namespace {
// Plugin device index -> Brighton (panel, device).
void devicePanel(int i, int& panel, int& dev)
{
    if (i == 0)
    {
        panel = 2;
        dev = 0;
        return;
    } // master
    if (i < 253)
    {
        panel = 3;
        dev = i - 1;
        return;
    } // bussing
    panel = 4 + (i - 253) / 80;
    dev = (i - 253) % 80;
}
// Radio groups (base device index, count): Bristol's trackOp /
// busOp ignore the value and toggle selection by operator, so
// sync must send only the selected button (doLoadMixerMemory
// style), never every button in the group.
struct RadioGroup
{
    int base;
    int count;
};
std::vector<RadioGroup> radioGroups()
{
    std::vector<RadioGroup> g;
    for (int b = 0; b < 8; ++b)
    {
        g.push_back({MixerVoice::busIndex(b, MixerVoice::kBusAlgo), 8});
    }
    for (int c = 0; c < 16; ++c)
    {
        g.push_back({MixerVoice::chanIndex(c, MixerVoice::kInSelect), 16});
        g.push_back({MixerVoice::chanIndex(c, MixerVoice::kDynSelect), 3});
        g.push_back({MixerVoice::chanIndex(c, MixerVoice::kFiltSelect), 4});
        g.push_back({MixerVoice::chanIndex(c, MixerVoice::kFxSelect), 7});
        g.push_back({MixerVoice::chanIndex(c, MixerVoice::kStereoBus), 4});
    }
    return g;
}
} // namespace

void MixerEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    auto value = [this](int i) {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return processor_.apvts.getRawParameterValue(id)->load();
    };
    static const std::vector<RadioGroup> groups = radioGroups();
    std::array<bool, MixerVoice::kDevices> inGroup{};
    for (const auto& g : groups)
    {
        int selected = -1;
        for (int k = 0; k < g.count; ++k)
        {
            inGroup[(size_t) (g.base + k)] = true;
            if (selected < 0 && value(g.base + k) > 0.5f)
            {
                selected = k;
            }
        }
        int lastSelected = -2;
        if (syncedOnce_)
        {
            for (int k = 0; k < g.count; ++k)
            {
                if (lastSynced_[(size_t) (g.base + k)] > 0.5f)
                {
                    lastSelected = k;
                }
            }
        }
        if (!syncedOnce_ || selected != lastSelected)
        {
            int panel, dev;
            if (selected >= 0)
            {
                devicePanel(g.base + selected, panel, dev);
                bjSetDevicePanel(brightonWin_, panel, dev, 1.01f);
            }
            else
            {
                // Bristol doLoadMixerMemory none-case: press
                // then clear the first button of the group.
                devicePanel(g.base, panel, dev);
                bjSetDevicePanel(brightonWin_, panel, dev, 1.01f);
                bjSetDevicePanel(brightonWin_, panel, dev, 0.0f);
            }
        }
        for (int k = 0; k < g.count; ++k)
        {
            lastSynced_[(size_t) (g.base + k)] = value(g.base + k);
        }
    }
    for (int i = 0; i < MixerVoice::kDevices; ++i)
    {
        if (inGroup[(size_t) i])
        {
            continue;
        }
        if (i >= 253 && (i - 253) % 80 == 79)
        {
            continue; // track-name display, not a device value
        }
        float v = value(i);
        if (!syncedOnce_ || std::abs(lastSynced_[(size_t) i] - v) > 0.001f)
        {
            int panel, dev;
            devicePanel(i, panel, dev);
            bjSetDevicePanel(brightonWin_, panel, dev, v);
            lastSynced_[(size_t) i] = v;
        }
    }
    syncedOnce_ = true;
    processor_.syncingToGui = false;
}

void MixerEditor::timerCallback()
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
    // VU meter (function panel device 26): finished feed from
    // the processor peak (Bristol's doAlarm was a stub).
    {
        float peak = processor_.peakLevel();
        float vu = std::clamp(peak, 0.0f, 1.0f);
        processor_.syncingToGui = true;
        bjSetDevicePanel(brightonWin_, 2, 26, vu);
        processor_.syncingToGui = false;
    }
    if (bjFramebufferDirty())
    {
        repaint();
    }
}
