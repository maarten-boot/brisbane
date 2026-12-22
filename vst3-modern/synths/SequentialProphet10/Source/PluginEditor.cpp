/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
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
               .getChildFile("bristol-sequential-prophet-10-brighton");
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

Prophet10Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value,
                                                  chan);
}

// APVTS param -> Brighton Prophet-10 panel device index
// (brightonProphet10.c locations table). Layer devices 0..47 are
// synced for the currently selected manual only (u_/l_ prefix);
// globals are MasterVolume 54 / MasterPan 55 / MasterTune 56 /
// A-440 49. Release (48), Retune (50), chord (57/58), memory,
// MIDI and Upper/Lower (95/96) buttons are Brighton-internal or
// side-effect checkbuttons, not synced; mode buttons 51-53 are
// synced separately in syncParamsToGui().
struct DeviceSync { const char* param; int device; };
const DeviceSync kLayerSync[] = {
    {"polyModFilt", 0}, {"polyModOscB", 1}, {"pmFreqA", 2},
    {"pmPwA", 3}, {"pmFilter", 4}, {"lfoFreq", 5},
    {"lfoRamp", 6}, {"lfoTri", 7}, {"lfoSquare", 8},
    {"wheelMix", 9}, {"wmFreqA", 10}, {"wmFreqB", 11},
    {"wmPwA", 12}, {"wmPwB", 13}, {"wmFilter", 14},
    {"oscATranspose", 15}, {"oscARamp", 16}, {"oscAPulse", 17},
    {"oscAPW", 18}, {"oscASync", 19}, {"oscBTranspose", 20},
    {"oscBTune", 21}, {"oscBRamp", 22}, {"oscBTri", 23},
    {"oscBPulse", 24}, {"oscBPW", 25}, {"oscBLfo", 26},
    {"oscBKbd", 27}, {"glide", 28}, {"unison", 29},
    {"mixA", 30}, {"mixB", 31}, {"mixNoise", 32},
    {"cutoff", 33}, {"resonance", 34}, {"vcfEnv", 35},
    {"vcfKbd", 36}, {"vcfAttack", 37}, {"vcfDecay", 38},
    {"vcfSustain", 39}, {"vcfRelease", 40}, {"vcaAttack", 41},
    {"vcaDecay", 42}, {"vcaSustain", 43}, {"vcaRelease", 44},
    {"layerTuning", 45}, {"layerVolume", 46}, {"layerPanning", 47},
};
const DeviceSync kGlobalSync[] = {
    {"a440", 49}, {"masterVolume", 54}, {"masterBalance", 55},
    {"masterTune", 56},
};
} // namespace

Prophet10Editor::Prophet10Editor(Prophet10Processor& p) : AudioProcessorEditor(&p),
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

Prophet10Editor::~Prophet10Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void Prophet10Editor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Sequential Prophet-10: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-prophet-10-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> Prophet10Editor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void Prophet10Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Two keyboard panels: upper (148,505,860,240) and lower
    // (153,745,850,240) in 1000-scale; in 745x410 pixels both are
    // x>=110, y>=207. The Mods panels (pitch/mod sliders left,
    // arp/seq buttons below) are at x<115 and must stay free of
    // the momentary re-press.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void Prophet10Editor::mouseUp(const juce::MouseEvent& e)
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

void Prophet10Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Prophet10Editor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void Prophet10Editor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
        return;
    // Reconcile manual selection: a panel Upper/Lower click
    // changes bjPanelUpper() (update the host parameter); a host
    // automation change of panelUpper switches the Brighton panel.
    const int guiUpper = bjPanelUpper() ? 1 : 0;
    const int paramUpper =
        processor_.apvts.getRawParameterValue("panelUpper")->load() > 0.5f
            ? 1 : 0;
    if (lastPanelUpper_ < 0)
        lastPanelUpper_ = guiUpper;
    if (guiUpper != lastPanelUpper_)
    {
        // User clicked Upper/Lower in Brighton.
        lastPanelUpper_ = guiUpper;
        if (auto* p = processor_.apvts.getParameter("panelUpper"))
            p->setValueNotifyingHost((float) guiUpper);
        lastSynced_.clear(); // layer devices now show other manual
    }
    else if (paramUpper != guiUpper)
    {
        // Host changed the parameter: click the Brighton button.
        processor_.syncingToGui = true;
        bjSetDevice(brightonWin_, paramUpper ? 95 : 96, 1.0f);
        processor_.syncingToGui = false;
        lastPanelUpper_ = paramUpper;
        lastSynced_.clear();
    }
    const int layer = bjPanelUpper() ? 0 : 1;
    const char* prefix = layer == 0 ? "u_" : "l_";

    processor_.syncingToGui = true;
    auto syncOne = [this](const juce::String& id, int device) {
        float v = processor_.apvts.getRawParameterValue(id)->load();
        auto it = lastSynced_.find(id);
        if (it == lastSynced_.end()
            || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, device, v);
            lastSynced_[id] = v;
        }
    };
    for (const auto& s : kLayerSync)
        syncOne(juce::String(prefix) + s.param, s.device);
    for (const auto& s : kGlobalSync)
        syncOne(s.param, s.device);
    // Mode buttons 51/52/53 (Dual/Layer/Poly): click the selected
    // one in Brighton when the host parameter changed. Routing is
    // updated first because dispatch is suppressed while syncing.
    {
        const int m = (int) processor_.apvts
                          .getRawParameterValue("mode")->load();
        auto it = lastSynced_.find("mode");
        if (it == lastSynced_.end()
            || std::abs(it->second - (float) m) > 0.001f)
        {
            processor_.applyGuiMode(m);
            bjSetDevice(brightonWin_, 51 + juce::jlimit(0, 2, m), 1.0f);
            lastSynced_["mode"] = (float) m;
        }
    }
    processor_.syncingToGui = false;
}

void Prophet10Editor::timerCallback()
{
    if (brightonWin_ == nullptr) return;
    bjPump(brightonWin_);
    if (!juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        syncParamsToGui();
    if (bjFramebufferDirty())
        repaint();
}

// P4.7 presets: a memory is one manual's patch; loaded as the upper Load does (u_ devices 0..47), then mode Poly
// (shim bjMemoryLoadViaPanel), so the result never depends on the lower manual.
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (const auto& s : kLayerSync)
        m.push_back({juce::String("u_") + s.param, 0, s.device});
    return m;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    (void) slot;
    set("mode", 2.0f); // Poly
}
