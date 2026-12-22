/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjLog.h"

namespace
{
// Extract the real Brighton XPM bitmaps (embedded via BinaryData)
// to a temp directory once; Brighton finds them under bitmaps/
// (root set with brightonSetHome(), G24). Returns
// the number verified on disk. The caller must check this:
// Brighton calls _exit(0) when a bitmap is missing, which kills
// the host DAW. Never call bjCreate() unless extraction is
// complete.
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
               .getChildFile("bristol-roland-jupiter-8-brighton");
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

JupiterProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper,
                                                  value, chan);
}

// Layer device param ids, devices 0..52 (brightonJupiter.c order).
const char* kDeviceIds[53] = {
    "lfoRate", "lfoDelay", "lfoWave", "modLfoLvl", "modEnvLvl",
    "modOscSel", "pwmLvl", "pwmSrc", "xmodLvl",
    "osc1_2", "osc1_4", "osc1_8", "osc1_16",
    "osc1Tri", "osc1Ramp", "osc1Pulse", "osc1Square", "sync",
    "osc2Sub", "osc2_2", "osc2_4", "osc2_8", "osc2_16", "osc2Tune",
    "osc2Tri", "osc2Ramp", "osc2Pulse", "noise", "mix", "hpf",
    "cutoff", "resonance", "vcfMode", "vcfEnvLvl", "vcfEnvSel",
    "vcfLfo", "vcfKbd", "vcaEnv", "vcaLfo",
    "adsr1A", "adsr1D", "adsr1S", "adsr1R", "adsr1Kbd", "envInv",
    "adsr2A", "adsr2D", "adsr2S", "adsr2R", "adsr2Kbd",
    "pw", "xmodEnv", "layerPan",
};
// Mods panel (panel 2) devices 0..14 = memory 65..79.
const char* kModsIds[15] = {
    "bendVcoDepth", "bendVcfDepth", "lfo2VcoDepth", "lfo2VcfDepth",
    "bendVco1En", "bendVco2En", "bendVcfEn", "lfo2VcoEn",
    "lfo2VcfEn", "lfo2Delay", "glide", "glideMode",
    "transposeLower", "transposeUpper", "bendSlider",
};
// Global main-panel devices.
struct GlobalSync { const char* param; int device; int mem; };
const GlobalSync kGlobals[] = {
    {"holdLower", 92, 92}, {"holdUpper", 93, 93},
    {"modEnLower", 94, 94}, {"modEnUpper", 95, 95},
    {"arpRate", 99, 99}, {"arpIntExt", 100, 100},
    {"volume", 101, 101}, {"balance", 102, 102},
    {"masterTune", 103, 103},
};
} // namespace

JupiterEditor::JupiterEditor(JupiterProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    bjLog("editor ctor: start");
    juce::File root;
    int extracted = extractBitmaps(root);
    // Host-protection guard: Brighton _exit(0)s the whole DAW if
    // a bitmap is missing. Only start Brighton complete.
    if (extracted == kNumBitmaps)
    {
        g_processorForBrighton = &processor_;
        bjSetMidiCallback(&brightonCallback);
        bjLog("editor ctor: bjInitSynth");
        bjInitSynth();
        bjLog("editor ctor: bjCreate");
        // Brighton init dispatches every device (including the
        // slot 11/12 linked memory load). Suppress those
        // callbacks so they cannot zero the host parameters;
        // syncParamsToGui() pushes APVTS values instead.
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
        startTimerHz(30);
    }
    bjLog("editor ctor: end");
}

JupiterEditor::~JupiterEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void JupiterEditor::paint(juce::Graphics& g)
{
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText(
            "Bristol - Roland Jupiter-8: Brighton bitmaps failed to extract.\n"
            "The synth still plays; see bristol-roland-jupiter-8-log.txt in " + bjCacheRoot().getFullPathName() + " "
            "(DiagLog build).",
            getLocalBounds().reduced(20),
            juce::Justification::centred, 3);
        return;
    }
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    {
        juce::Image::BitmapData bd(frame_,
                                   juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            auto* row = (uint32_t*) bd.getLinePointer(y);
            for (int x = 0; x < w; ++x)
            {
                uint32_t argb = fb[y * w + x];
                // Brighton framebuffer and JUCE Image::ARGB both
                // hold 0xAARRGGBB; copy straight through (forcing
                // opaque). Swapping R/B was the bluish-UI bug.
                row[x] = 0xff000000u | (argb & 0x00ffffffu);
            }
        }
    }
    bjFramebufferClearDirty();
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.drawImage(frame_, getLocalBounds().toFloat());
}

juce::Point<int> JupiterEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void JupiterEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (180,695,810,300) in 1000-scale; in
    // 900x350 pixels: x>=162, y>=243. The Mods panel is left
    // of it and must stay free of the momentary re-press.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void JupiterEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary panel keyboard: Brighton keys toggle on
        // press and ignore release, so re-press the same key
        // to switch it off.
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    pollMemToParams();
    repaint();
}

void JupiterEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void JupiterEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

// Brighton mem -> host params for devices whose dispatch does
// not carry the full value (Mods depths/switches, bend slider,
// volume/balance/tuning, memory-load results).
void JupiterEditor::pollMemToParams()
{
    if (brightonWin_ == nullptr)
        return;
    auto poll = [this](const char* id, int memIndex) {
        const float gui = bjMemParam(memIndex);
        if (gui < 0.0f)
            return;
        auto* raw = processor_.apvts.getRawParameterValue(id);
        if (raw == nullptr)
            return;
        const float host = raw->load();
        const juce::String key = juce::String("mem:") + id;
        auto it = lastSynced_.find(key);
        if (it != lastSynced_.end()
            && std::abs(it->second - host) < 0.001f
            && std::abs(gui - host) > 0.001f)
        {
            if (auto* p = processor_.apvts.getParameter(id))
                p->setValueNotifyingHost(p->convertTo0to1(gui));
        }
        lastSynced_[key] = processor_.apvts.getRawParameterValue(id)->load();
    };
    for (int i = 0; i < 15; ++i)
        poll(kModsIds[i], 65 + i);
    for (const auto& g : kGlobals)
        poll(g.param, g.mem);
}

void JupiterEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
        return;
    pollMemToParams();
    processor_.syncingToGui = true;
    // Panel layer reconciliation (device 105).
    const int hostLayer =
        processor_.apvts.getRawParameterValue("panelLayer")->load() > 0.5f
            ? 1 : 0;
    const int guiLayer = bjPanelLayer();
    if (guiLayer >= 0 && guiLayer != hostLayer)
    {
        auto it = lastSynced_.find("panelLayer");
        const bool hostChanged =
            it != lastSynced_.end()
            && std::abs(it->second - (float) hostLayer) > 0.5f;
        if (hostChanged)
            bjSetDevicePanel(brightonWin_, 0, 105, (float) hostLayer);
        else if (auto* p = processor_.apvts.getParameter("panelLayer"))
            p->setValueNotifyingHost((float) guiLayer);
        lastSynced_.clear();
    }
    const int layer = bjPanelLayer() == 1 ? 1 : 0;
    lastSynced_["panelLayer"] =
        processor_.apvts.getRawParameterValue("panelLayer")->load();
    auto syncOne = [this](const juce::String& id, int panel, int device) {
        float v = processor_.apvts.getRawParameterValue(id)->load();
        const juce::String key = id + "@" + juce::String(panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end()
            || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, panel, device, v);
            lastSynced_[key] = v;
        }
    };
    for (int d = 0; d < 53; ++d)
        syncOne(juce::String(layer == 0 ? "a_" : "b_") + kDeviceIds[d],
                0, d);
    for (int i = 0; i < 15; ++i)
        syncOne(kModsIds[i], 2, i);
    for (const auto& g : kGlobals)
        syncOne(g.param, 0, g.device);
    // Radio groups for the selected layer + key mode.
    const juce::String pre = layer == 0 ? "a_" : "b_";
    auto radio = [this](const juce::String& key, int value,
                        int firstDevice, const int* order) {
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end()
            || std::abs(it->second - (float) value) > 0.5f)
        {
            if (value >= 0)
                bjSetDevicePanel(brightonWin_, 0,
                                 firstDevice + order[value], 1.0f);
            lastSynced_[key] = (float) value;
        }
    };
    static const int kIdentity[4] = {0, 1, 2, 3};
    static const int kArpDirOrder[4] = {1, 2, 0, 3}; // dir->button
    radio(pre + "arpRange",
          (int) processor_.apvts.getRawParameterValue(pre + "arpRange")
              ->load(),
          53, kIdentity);
    radio(pre + "arpDir",
          (int) processor_.apvts.getRawParameterValue(pre + "arpDir")
              ->load(),
          57, kArpDirOrder);
    radio(pre + "polyMode",
          (int) processor_.apvts.getRawParameterValue(pre + "polyMode")
              ->load(),
          61, kIdentity);
    radio("keyMode",
          (int) processor_.apvts.getRawParameterValue("keyMode")->load(),
          96, kIdentity);
    processor_.syncingToGui = false;
}

void JupiterEditor::timerCallback()
{
    if (brightonWin_ == nullptr) return;
    bjPump(brightonWin_);
    if (!juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        syncParamsToGui();
    if (bjFramebufferDirty())
        repaint();
}

// P4.7 presets: a Bristol full load (Load double click, brisbaneJupiterFullLoad): the memory into the lower layer
// (a_), mods and globals, the linked memory (index 90, > 0 and not empty) into the upper layer (b_); without a link
// key mode All and Poly-1.
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (int d = 0; d < 53; ++d)
        m.push_back({juce::String("a_") + kDeviceIds[d], 0, d});
    for (int i = 0; i < 15; ++i)
        m.push_back({kModsIds[i], 2, i});
    for (const auto& g : kGlobals)
        if (g.mem <= 100)
            m.push_back({g.param, 0, g.device});
    return m;
}

namespace
{
// a radio group in a load: its buttons are dispatched in order, the last one set wins; -1 when none is set
int jupiterRadio(const float* v, int first, int count)
{
    int r = -1;
    for (int i = 0; i < count; ++i)
        if (v[first + i] != 0.0f)
            r = i;
    return r;
}

void jupiterLayerRadios(const float* v, const juce::String& pre, const std::function<void(const char*, float)>& set)
{
    static const int kArpDirOrder[4] = {1, 2, 0, 3}; // dir -> button (syncParamsToGui)
    const int range = jupiterRadio(v, 53, 4), button = jupiterRadio(v, 57, 4), poly = jupiterRadio(v, 61, 4);
    if (range >= 0)
        set((pre + "arpRange").toRawUTF8(), (float) range);
    for (int d = 0; d < 4 && button >= 0; ++d)
        if (kArpDirOrder[d] == button)
            set((pre + "arpDir").toRawUTF8(), (float) d);
    if (poly >= 0)
        set((pre + "polyMode").toRawUTF8(), (float) poly);
}
} // namespace

std::vector<juce::String> brisbanePresetExtraParams()
{
    std::vector<juce::String> r{"keyMode"};
    for (const char* pre : {"a_", "b_"})
        for (const char* id : {"arpRange", "arpDir", "polyMode"})
            r.push_back(juce::String(pre) + id);
    for (int d = 0; d < 53; ++d)
        r.push_back(juce::String("b_") + kDeviceIds[d]);
    return r;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    jupiterLayerRadios(slot, "a_", set);
    const int key = jupiterRadio(slot, 96, 3);
    if (key >= 0)
        set("keyMode", (float) key);
    const int link = (int) slot[90];
    const float* peer = link > 0 ? bjMemoryPeek(link) : nullptr;
    if (peer == nullptr)
    {
        set("keyMode", 2.0f);   // All
        set("a_polyMode", 2.0f); // Poly-1
        return;
    }
    for (int d = 0; d < 53; ++d)
        if (std::isfinite(peer[d]))
            set((juce::String("b_") + kDeviceIds[d]).toRawUTF8(), peer[d]);
    jupiterLayerRadios(peer, "b_", set);
}

