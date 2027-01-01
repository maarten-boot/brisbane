/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjControls.h" // G43
#include "J8Labels.h"   // G47
#include "BjLog.h"

namespace {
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
    root = bjCacheRoot().getChildFile("bristol-roland-jupiter-8-brighton");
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

JupiterProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value, chan);
    }
}

// Layer device param ids, devices 0..52 (brightonJupiter.c order).
const char* kDeviceIds[53] = {
    "lfoRate", "lfoDelay", "lfoWave", "modLfoLvl", "modEnvLvl", "modOscSel", "pwmLvl",    "pwmSrc",     "xmodLvl",
    "osc1_2",  "osc1_4",   "osc1_8",  "osc1_16",   "osc1Tri",   "osc1Ramp",  "osc1Pulse", "osc1Square", "sync",
    "osc2Sub", "osc2_2",   "osc2_4",  "osc2_8",    "osc2_16",   "osc2Tune",  "osc2Tri",   "osc2Ramp",   "osc2Pulse",
    "noise",   "mix",      "hpf",     "cutoff",    "resonance", "vcfMode",   "vcfEnvLvl", "vcfEnvSel",  "vcfLfo",
    "vcfKbd",  "vcaEnv",   "vcaLfo",  "adsr1A",    "adsr1D",    "adsr1S",    "adsr1R",    "adsr1Kbd",   "envInv",
    "adsr2A",  "adsr2D",   "adsr2S",  "adsr2R",    "adsr2Kbd",  "pw",        "xmodEnv",   "layerPan",
};
// Mods panel (panel 2) devices 0..14 = memory 65..79.
const char* kModsIds[15] = {
    "bendVcoDepth", "bendVcfDepth", "lfo2VcoDepth",   "lfo2VcfDepth",   "bendVco1En",
    "bendVco2En",   "bendVcfEn",    "lfo2VcoEn",      "lfo2VcfEn",      "lfo2Delay",
    "glide",        "glideMode",    "transposeLower", "transposeUpper", "bendSlider",
};
// Global main-panel devices.
struct GlobalSync
{
    const char* param;
    int device;
    int mem;
};
const GlobalSync kGlobals[] = {
    {"holdLower", 92, 92},  {"holdUpper", 93, 93}, {"modEnLower", 94, 94},
    {"modEnUpper", 95, 95}, {"arpRate", 99, 99},   {"arpIntExt", 100, 100},
    {"volume", 101, 101},   {"balance", 102, 102}, {"masterTune", 103, 103},
};
} // namespace

JupiterEditor::JupiterEditor(JupiterProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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
        startTimerHz(30);
    }
    bjLog("editor ctor: end");
}

JupiterEditor::~JupiterEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}


// G47: the panel texts in a real font, sharp at every size (their pixels are out of our pictures, make-j8flat.py).
// Places from Bristol's panel table: panel 0 at 5, 30 (990 x 670), Mods at 5, 695 (175 x 300), thousandths.
static void drawLabels(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    static const float panelX[3] = {5.0f, 0.0f, 5.0f}, panelY[3] = {30.0f, 0.0f, 695.0f};
    static const float panelW[3] = {990.0f, 0.0f, 175.0f}, panelH[3] = {670.0f, 0.0f, 300.0f};
    for (const auto& l : bj::j8::kLabels)
    {
        const float sx = bounds.getWidth() * panelW[l.panel] / 1000.0f / bj::j8::kPictureW[l.panel];
        const float sy = bounds.getHeight() * panelH[l.panel] / 1000.0f / bj::j8::kPictureH[l.panel];
        const float ox = bounds.getX() + bounds.getWidth() * panelX[l.panel] / 1000.0f;
        const float oy = bounds.getY() + bounds.getHeight() * panelY[l.panel] / 1000.0f;
        const juce::Rectangle<float> box(ox + l.x0 * sx, oy + l.y0 * sy, (l.x1 - l.x0) * sx, (l.y1 - l.y0) * sy);
        // Bristol's letters are 5 pixels high ("f(n)" has taller brackets)
        float height = juce::jmin(box.getHeight(), 5.0f * sy) * 1.45f, room = box.getWidth() * 1.05f + sx;
        if (l.tag)
        {
            g.setColour(juce::Colour(0xffff633f));
            g.fillRoundedRectangle(box, box.getHeight() * 0.3f);
            height = box.getHeight() * 1.0f;
            room = box.getWidth() - sx;
        }
        g.setColour(juce::Colour(l.colour));
        g.setFont(juce::Font(height, juce::Font::bold));
        // narrower letters before an ellipsis: the lower strip's texts sit close, down to 60 %
        const float w = g.getCurrentFont().getStringWidthFloat(l.text);
        if (w > room)
        {
            g.setFont(g.getCurrentFont().withHorizontalScale(juce::jmax(0.6f, room / w)));
        }
        g.drawText(l.text,
                   juce::Rectangle<float>(juce::jmax(room, w) + 2.0f, height * 1.2f).withCentre(box.getCentre()),
                   juce::Justification::centred, false);
    }
}

void JupiterEditor::paint(juce::Graphics& g)
{
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Roland Jupiter-8: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-roland-jupiter-8-log.txt in " +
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
    bj::drawControls(g, brightonWin_, getLocalBounds().toFloat()); // G43 (S-V26)
    drawLabels(g, getLocalBounds().toFloat());                     // G47
}

// G29: Brighton window pixels = the framebuffer's current size
juce::Point<int> JupiterEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> JupiterEditor::targetSize() const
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

void JupiterEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void JupiterEditor::applyPendingResize(bool now)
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

void JupiterEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (180,695,810,300) in 1000-scale; in
    // 900x350 pixels: x>=162, y>=243. The Mods panel is left
    // of it and must stay free of the momentary re-press.
    {
        // BjKeyRegion.h is in native pixels
        int fw = 0, fh = 0;
        bjFramebuffer(&fw, &fh);
        pressWasKeyboard_ =
            bjKeyboardArea(pt.x * BJ_WIDTH / juce::jmax(1, fw), pt.y * BJ_HEIGHT / juce::jmax(1, fh)) != 0;
    }
    int button = e.mods.isRightButtonDown() ? 3 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void JupiterEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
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
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void JupiterEditor::mouseMove(const juce::MouseEvent& e)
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

// Brighton mem -> host params for devices whose dispatch does
// not carry the full value (Mods depths/switches, bend slider,
// volume/balance/tuning, memory-load results).
void JupiterEditor::pollMemToParams()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto poll = [this](const char* id, int memIndex) {
        const float gui = bjMemParam(memIndex);
        if (gui < 0.0f)
        {
            return;
        }
        auto* raw = processor_.apvts.getRawParameterValue(id);
        if (raw == nullptr)
        {
            return;
        }
        const float host = raw->load();
        const juce::String key = juce::String("mem:") + id;
        auto it = lastSynced_.find(key);
        if (it != lastSynced_.end() && std::abs(it->second - host) < 0.001f && std::abs(gui - host) > 0.001f)
        {
            if (auto* p = processor_.apvts.getParameter(id))
            {
                p->setValueNotifyingHost(p->convertTo0to1(gui));
            }
        }
        lastSynced_[key] = processor_.apvts.getRawParameterValue(id)->load();
    };
    for (int i = 0; i < 15; ++i)
    {
        poll(kModsIds[i], 65 + i);
    }
    for (const auto& g : kGlobals)
    {
        poll(g.param, g.mem);
    }
}

void JupiterEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    pollMemToParams();
    processor_.syncingToGui = true;
    // Panel layer reconciliation (device 105).
    const int hostLayer = processor_.apvts.getRawParameterValue("panelLayer")->load() > 0.5f ? 1 : 0;
    const int guiLayer = bjPanelLayer();
    if (guiLayer >= 0 && guiLayer != hostLayer)
    {
        auto it = lastSynced_.find("panelLayer");
        const bool hostChanged = it != lastSynced_.end() && std::abs(it->second - (float) hostLayer) > 0.5f;
        if (hostChanged)
        {
            bjSetDevicePanel(brightonWin_, 0, 105, (float) hostLayer);
        }
        else if (auto* p = processor_.apvts.getParameter("panelLayer"))
        {
            p->setValueNotifyingHost((float) guiLayer);
        }
        lastSynced_.clear();
    }
    const int layer = bjPanelLayer() == 1 ? 1 : 0;
    lastSynced_["panelLayer"] = processor_.apvts.getRawParameterValue("panelLayer")->load();
    auto syncOne = [this](const juce::String& id, int panel, int device) {
        float v = processor_.apvts.getRawParameterValue(id)->load();
        const juce::String key = id + "@" + juce::String(panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, panel, device, v);
            lastSynced_[key] = v;
        }
    };
    for (int d = 0; d < 53; ++d)
    {
        syncOne(juce::String(layer == 0 ? "a_" : "b_") + kDeviceIds[d], 0, d);
    }
    for (int i = 0; i < 15; ++i)
    {
        syncOne(kModsIds[i], 2, i);
    }
    for (const auto& g : kGlobals)
    {
        syncOne(g.param, 0, g.device);
    }
    // Radio groups for the selected layer + key mode.
    const juce::String pre = layer == 0 ? "a_" : "b_";
    auto radio = [this](const juce::String& key, int value, int firstDevice, const int* order) {
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end() || std::abs(it->second - (float) value) > 0.5f)
        {
            if (value >= 0)
            {
                bjSetDevicePanel(brightonWin_, 0, firstDevice + order[value], 1.0f);
            }
            lastSynced_[key] = (float) value;
        }
    };
    static const int kIdentity[4] = {0, 1, 2, 3};
    static const int kArpDirOrder[4] = {1, 2, 0, 3}; // dir->button
    radio(pre + "arpRange", (int) processor_.apvts.getRawParameterValue(pre + "arpRange")->load(), 53, kIdentity);
    radio(pre + "arpDir", (int) processor_.apvts.getRawParameterValue(pre + "arpDir")->load(), 57, kArpDirOrder);
    radio(pre + "polyMode", (int) processor_.apvts.getRawParameterValue(pre + "polyMode")->load(), 61, kIdentity);
    radio("keyMode", (int) processor_.apvts.getRawParameterValue("keyMode")->load(), 96, kIdentity);
    processor_.syncingToGui = false;
}

void JupiterEditor::timerCallback()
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

// P4.7 presets: a Bristol full load (Load double click, brisbaneJupiterFullLoad): the memory into the lower layer
// (a_), mods and globals, the linked memory (index 90, > 0 and not empty) into the upper layer (b_); without a link
// key mode All and Poly-1.
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (int d = 0; d < 53; ++d)
    {
        m.push_back({juce::String("a_") + kDeviceIds[d], 0, d});
    }
    for (int i = 0; i < 15; ++i)
    {
        m.push_back({kModsIds[i], 2, i});
    }
    for (const auto& g : kGlobals)
    {
        if (g.mem <= 100)
        {
            m.push_back({g.param, 0, g.device});
        }
    }
    return m;
}

namespace {
const int kArpDirOrder[4] = {1, 2, 0, 3}; // dir -> button (syncParamsToGui)

// a radio group in a load: its buttons are dispatched in order, the last one set wins; -1 when none is set
int jupiterRadio(const float* v, int first, int count)
{
    int r = -1;
    for (int i = 0; i < count; ++i)
    {
        if (v[first + i] != 0.0f)
        {
            r = i;
        }
    }
    return r;
}

void jupiterLayerRadios(const float* v, const juce::String& pre, const std::function<void(const char*, float)>& set)
{
    const int range = jupiterRadio(v, 53, 4), button = jupiterRadio(v, 57, 4), poly = jupiterRadio(v, 61, 4);
    if (range >= 0)
    {
        set((pre + "arpRange").toRawUTF8(), (float) range);
    }
    for (int d = 0; d < 4 && button >= 0; ++d)
    {
        if (kArpDirOrder[d] == button)
        {
            set((pre + "arpDir").toRawUTF8(), (float) d);
        }
    }
    if (button < 0)
    {
        set((pre + "arpDir").toRawUTF8(), -1.0f); // no mode button lit: arpeggiator off (Save as writes that)
    }
    if (poly >= 0)
    {
        set((pre + "polyMode").toRawUTF8(), (float) poly);
    }
}
} // namespace

// G45 Save as, the inverse of a load: a layer's parameters ("a_" lower, "b_" upper) into memory devices 0..64 (the 53
// voice devices, then the arp range, arp mode and poly mode buttons) and the key mode buttons 96..98
void brisbanePresetLayerImage(float* v, const char* pre, juce::AudioProcessorValueTreeState& s)
{
    const juce::String p(pre);
    auto get = [&s](const juce::String& id, float& out) {
        auto* q = s.getParameter(id);
        if (q != nullptr)
        {
            out = q->convertFrom0to1(q->getValue());
        }
        return q != nullptr;
    };
    auto radio = [v](int first, int count, int on) {
        for (int i = 0; i < count; ++i)
        {
            v[first + i] = i == on ? 1.0f : 0.0f;
        }
    };
    for (int d = 0; d < 53; ++d)
    {
        get(p + kDeviceIds[d], v[d]);
    }
    float x = 0.0f;
    if (get(p + "arpRange", x))
    {
        radio(53, 4, (int) std::lround(x));
    }
    if (get(p + "arpDir", x))
    {
        const int dir = (int) std::lround(x);
        radio(57, 4, dir >= 0 && dir < 4 ? kArpDirOrder[dir] : -1);
    }
    if (get(p + "polyMode", x))
    {
        radio(61, 4, (int) std::lround(x));
    }
    if (get("keyMode", x))
    {
        radio(96, 3, (int) std::lround(x));
    }
}

std::vector<juce::String> brisbanePresetExtraParams()
{
    std::vector<juce::String> r{"keyMode"};
    for (const char* pre : {"a_", "b_"})
    {
        for (const char* id : {"arpRange", "arpDir", "polyMode"})
        {
            r.push_back(juce::String(pre) + id);
        }
    }
    for (int d = 0; d < 53; ++d)
    {
        r.push_back(juce::String("b_") + kDeviceIds[d]);
    }
    return r;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    jupiterLayerRadios(slot, "a_", set);
    const int key = jupiterRadio(slot, 96, 3);
    if (key >= 0)
    {
        set("keyMode", (float) key);
    }
    const int link = (int) slot[90];
    const float* peer = link > 0 ? bjMemoryPeek(link) : nullptr;
    if (peer == nullptr)
    {
        set("keyMode", 2.0f);    // All
        set("a_polyMode", 2.0f); // Poly-1
        return;
    }
    for (int d = 0; d < 53; ++d)
    {
        if (std::isfinite(peer[d]))
        {
            set((juce::String("b_") + kDeviceIds[d]).toRawUTF8(), peer[d]);
        }
    }
    jupiterLayerRadios(peer, "b_", set);
}


// P4.7 S-V20: the Schematic view's routing: per layer (Layer A = lower, Layer B = upper) the voice of
// voice/voices/jupiter_voice.cpp; keys, LFO 2 and the master shared. Key Mode All: layer A only, eight voices.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Jupiter-8";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.6f, {}, {"pitch", "gate"}, "General"),
        block("lfo2", "LFO 2", U::Lfo, Shape::Triangle, 0.0f, 0.0f, {}, {"out"}, "LFO 2"),
        block("a_lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate"}, {"out"}, "LFO", "Layer A"),
        block("a_env1", "ENV 1", U::Env, Shape::Env, 3.2f, 2.4f, {"gate"}, {"out"}, "ENV 1", "Layer A"),
        block("a_env2", "ENV 2", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV 2", "Layer A"),
        block("a_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 7.2f, {}, {"out"}, "NOISE", "Layer A"),
        block("a_mod", "MOD", U::Lfo, Shape::Triangle, 6.4f, 0.0f, {"lfo", "env 1"}, {"out"}, "MOD", "Layer A"),
        block("a_pwm", "PWM", U::Lfo, Shape::Triangle, 6.4f, 2.6f, {"env 1", "lfo"}, {"out"}, "VCO", "Layer A"),
        block("a_vco1", "VCO 1", U::Vco, Shape::Triangle, 9.6f, 0.0f, {"pitch", "fm", "pwm", "x-mod", "sync"}, {"out"},
              "VCO 1", "Layer A"),
        block("a_vco2", "VCO 2", U::Vco, Shape::Triangle, 9.6f, 3.8f, {"pitch", "fm", "pwm", "sync"}, {"out"}, "VCO 2",
              "Layer A"),
        block("a_mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 1.0f, {"vco 1", "vco 2", "noise"}, {"out"}, "MIX",
              "Layer A"),
        block("a_hpf", "HPF", U::Vcf, Shape::Triangle, 16.0f, 1.2f, {"in"}, {"out"}, "VCF", "Layer A"),
        block("a_vcf", "VCF", U::Vcf, Shape::Triangle, 19.2f, 0.6f, {"in", "env", "lfo", "lfo 2", "key"}, {"out"},
              "VCF", "Layer A"),
        block("a_vca", "VCA", U::Vca, Shape::Triangle, 22.4f, 1.2f, {"in", "env", "lfo"}, {"out"}, "VCA", "Layer A"),
        block("b_lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate"}, {"out"}, "LFO", "Layer B"),
        block("b_env1", "ENV 1", U::Env, Shape::Env, 3.2f, 2.4f, {"gate"}, {"out"}, "ENV 1", "Layer B"),
        block("b_env2", "ENV 2", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV 2", "Layer B"),
        block("b_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 7.2f, {}, {"out"}, "NOISE", "Layer B"),
        block("b_mod", "MOD", U::Lfo, Shape::Triangle, 6.4f, 0.0f, {"lfo", "env 1"}, {"out"}, "MOD", "Layer B"),
        block("b_pwm", "PWM", U::Lfo, Shape::Triangle, 6.4f, 2.6f, {"env 1", "lfo"}, {"out"}, "VCO", "Layer B"),
        block("b_vco1", "VCO 1", U::Vco, Shape::Triangle, 9.6f, 0.0f, {"pitch", "fm", "pwm", "x-mod", "sync"}, {"out"},
              "VCO 1", "Layer B"),
        block("b_vco2", "VCO 2", U::Vco, Shape::Triangle, 9.6f, 3.8f, {"pitch", "fm", "pwm", "sync"}, {"out"}, "VCO 2",
              "Layer B"),
        block("b_mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 1.0f, {"vco 1", "vco 2", "noise"}, {"out"}, "MIX",
              "Layer B"),
        block("b_hpf", "HPF", U::Vcf, Shape::Triangle, 16.0f, 1.2f, {"in"}, {"out"}, "VCF", "Layer B"),
        block("b_vcf", "VCF", U::Vcf, Shape::Triangle, 19.2f, 0.6f, {"in", "env", "lfo", "lfo 2", "key"}, {"out"},
              "VCF", "Layer B"),
        block("b_vca", "VCA", U::Vca, Shape::Triangle, 22.4f, 1.2f, {"in", "env", "lfo"}, {"out"}, "VCA", "Layer B"),
        block("master", "MASTER", U::Vca, Shape::Triangle, 25.6f, 1.2f, {"lower", "upper"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 28.8f, 1.7f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "a_vco1", "pitch", {}),
        edge("keys", "pitch", "a_vco2", "pitch", {}),
        edge("keys", "gate", "a_env1", "gate", {}),
        edge("keys", "gate", "a_env2", "gate", {}),
        edge("keys", "gate", "a_lfo", "gate", {}, "the key starts the LFO delay"),
        edge("keys", "pitch", "a_vcf", "key", {{"a_vcfKbd", '>', 0}}, "VCF Kbd (key tracking)"),
        edge("a_lfo", "out", "a_mod", "lfo", {{"a_modLfoLvl", '>', 0}}, "Mod Lfo Lvl"),
        edge("a_env1", "out", "a_mod", "env 1", {{"a_modEnvLvl", '>', 0}}, "Mod Env Lvl"),
        edge("a_mod", "out", "a_vco1", "fm", {{"a_modOscSel", '!', 0}}, "Mod Osc Sel: VCO 1 or both"),
        edge("a_mod", "out", "a_vco2", "fm", {{"a_modOscSel", '!', 2}}, "Mod Osc Sel: VCO 2 or both"),
        edge("a_env1", "out", "a_pwm", "env 1", {{"a_pwmSrc", '=', 0}}, "Pwm Src Env 1"),
        edge("a_lfo", "out", "a_pwm", "lfo", {{"a_pwmSrc", '=', 1}}, "Pwm Src LFO (Manual: fixed width)"),
        edge("a_pwm", "out", "a_vco1", "pwm", {{"a_pwmLvl", '>', 0}}, "Pwm Lvl"),
        edge("a_pwm", "out", "a_vco2", "pwm", {{"a_pwmLvl", '>', 0}}, "Pwm Lvl"),
        edge("a_vco2", "out", "a_vco1", "x-mod", {{"a_xmodLvl", '>', 0}}, "Xmod Lvl (Xmod Env: shaped by Env 1)",
             "General"),
        edge("a_vco2", "out", "a_vco1", "sync", {{"a_sync", '=', 0}}, "Sync: VCO 1 to VCO 2", "VCO"),
        edge("a_vco1", "out", "a_vco2", "sync", {{"a_sync", '=', 2}}, "Sync: VCO 2 to VCO 1", "VCO"),
        edge("a_vco1", "out", "a_mix", "vco 1", {{"a_mix", '<', 1}}, "Mix towards VCO 1"),
        edge("a_vco2", "out", "a_mix", "vco 2", {{"a_mix", '>', 0}}, "Mix towards VCO 2"),
        edge("a_noise", "out", "a_mix", "noise", {{"a_noise", '=', 1}, {"a_mix", '>', 0}},
             "Noise (added to VCO 2), Mix"),
        edge("a_mix", "out", "a_hpf", "in"),
        edge("a_hpf", "out", "a_vcf", "in"),
        edge("a_env1", "out", "a_vcf", "env", {{"a_vcfEnvSel", '=', 0}, {"a_vcfEnvLvl", '>', 0}},
             "Env Sel Env 1, Env Lvl"),
        edge("a_env2", "out", "a_vcf", "env", {{"a_vcfEnvSel", '=', 1}, {"a_vcfEnvLvl", '>', 0}},
             "Env Sel Env 2, Env Lvl"),
        edge("a_lfo", "out", "a_vcf", "lfo", {{"a_vcfLfo", '>', 0}}, "VCF Lfo"),
        edge("lfo2", "out", "a_vcf", "lfo 2", {{"modEnLower", '=', 1}, {"lfo2VcfEn", '=', 1}, {"lfo2VcfDepth", '>', 0}},
             "MOD En Lower, LFO 2 Vcf En, Vcf Depth", "LFO 2"),
        edge("lfo2", "out", "a_vco1", "fm", {{"modEnLower", '=', 1}, {"lfo2VcoEn", '=', 1}, {"lfo2VcoDepth", '>', 0}},
             "MOD En Lower, LFO 2 Vco En, Vco Depth", "LFO 2"),
        edge("lfo2", "out", "a_vco2", "fm", {{"modEnLower", '=', 1}, {"lfo2VcoEn", '=', 1}, {"lfo2VcoDepth", '>', 0}},
             "MOD En Lower, LFO 2 Vco En, Vco Depth", "LFO 2"),
        edge("a_vcf", "out", "a_vca", "in"),
        edge("a_env2", "out", "a_vca", "env", {{"a_vcaEnv", '>', 0}}, "VCA Env (Env 2)"),
        edge("a_lfo", "out", "a_vca", "lfo", {{"a_vcaLfo", '>', 0}}, "VCA Lfo"),
        edge("a_vca", "out", "master", "lower", {}, "Layer Pan; lower layer into the master"),
        edge("keys", "pitch", "b_vco1", "pitch", {{"keyMode", '!', 2}},
             "Key Mode Dual or Split: the upper layer plays"),
        edge("keys", "pitch", "b_vco2", "pitch", {{"keyMode", '!', 2}},
             "Key Mode Dual or Split: the upper layer plays"),
        edge("keys", "gate", "b_env1", "gate", {{"keyMode", '!', 2}}, "Key Mode Dual or Split: the upper layer plays"),
        edge("keys", "gate", "b_env2", "gate", {{"keyMode", '!', 2}}, "Key Mode Dual or Split: the upper layer plays"),
        edge("keys", "gate", "b_lfo", "gate", {{"keyMode", '!', 2}},
             "Key Mode Dual or Split: the upper layer plays; the key starts the LFO delay"),
        edge("keys", "pitch", "b_vcf", "key", {{"keyMode", '!', 2}, {"b_vcfKbd", '>', 0}}, "VCF Kbd (key tracking)"),
        edge("b_lfo", "out", "b_mod", "lfo", {{"b_modLfoLvl", '>', 0}}, "Mod Lfo Lvl"),
        edge("b_env1", "out", "b_mod", "env 1", {{"b_modEnvLvl", '>', 0}}, "Mod Env Lvl"),
        edge("b_mod", "out", "b_vco1", "fm", {{"b_modOscSel", '!', 0}}, "Mod Osc Sel: VCO 1 or both"),
        edge("b_mod", "out", "b_vco2", "fm", {{"b_modOscSel", '!', 2}}, "Mod Osc Sel: VCO 2 or both"),
        edge("b_env1", "out", "b_pwm", "env 1", {{"b_pwmSrc", '=', 0}}, "Pwm Src Env 1"),
        edge("b_lfo", "out", "b_pwm", "lfo", {{"b_pwmSrc", '=', 1}}, "Pwm Src LFO (Manual: fixed width)"),
        edge("b_pwm", "out", "b_vco1", "pwm", {{"b_pwmLvl", '>', 0}}, "Pwm Lvl"),
        edge("b_pwm", "out", "b_vco2", "pwm", {{"b_pwmLvl", '>', 0}}, "Pwm Lvl"),
        edge("b_vco2", "out", "b_vco1", "x-mod", {{"b_xmodLvl", '>', 0}}, "Xmod Lvl (Xmod Env: shaped by Env 1)",
             "General"),
        edge("b_vco2", "out", "b_vco1", "sync", {{"b_sync", '=', 0}}, "Sync: VCO 1 to VCO 2", "VCO"),
        edge("b_vco1", "out", "b_vco2", "sync", {{"b_sync", '=', 2}}, "Sync: VCO 2 to VCO 1", "VCO"),
        edge("b_vco1", "out", "b_mix", "vco 1", {{"b_mix", '<', 1}}, "Mix towards VCO 1"),
        edge("b_vco2", "out", "b_mix", "vco 2", {{"b_mix", '>', 0}}, "Mix towards VCO 2"),
        edge("b_noise", "out", "b_mix", "noise", {{"b_noise", '=', 1}, {"b_mix", '>', 0}},
             "Noise (added to VCO 2), Mix"),
        edge("b_mix", "out", "b_hpf", "in"),
        edge("b_hpf", "out", "b_vcf", "in"),
        edge("b_env1", "out", "b_vcf", "env", {{"b_vcfEnvSel", '=', 0}, {"b_vcfEnvLvl", '>', 0}},
             "Env Sel Env 1, Env Lvl"),
        edge("b_env2", "out", "b_vcf", "env", {{"b_vcfEnvSel", '=', 1}, {"b_vcfEnvLvl", '>', 0}},
             "Env Sel Env 2, Env Lvl"),
        edge("b_lfo", "out", "b_vcf", "lfo", {{"b_vcfLfo", '>', 0}}, "VCF Lfo"),
        edge("lfo2", "out", "b_vcf", "lfo 2", {{"modEnUpper", '=', 1}, {"lfo2VcfEn", '=', 1}, {"lfo2VcfDepth", '>', 0}},
             "MOD En Upper, LFO 2 Vcf En, Vcf Depth", "LFO 2"),
        edge("lfo2", "out", "b_vco1", "fm", {{"modEnUpper", '=', 1}, {"lfo2VcoEn", '=', 1}, {"lfo2VcoDepth", '>', 0}},
             "MOD En Upper, LFO 2 Vco En, Vco Depth", "LFO 2"),
        edge("lfo2", "out", "b_vco2", "fm", {{"modEnUpper", '=', 1}, {"lfo2VcoEn", '=', 1}, {"lfo2VcoDepth", '>', 0}},
             "MOD En Upper, LFO 2 Vco En, Vco Depth", "LFO 2"),
        edge("b_vcf", "out", "b_vca", "in"),
        edge("b_env2", "out", "b_vca", "env", {{"b_vcaEnv", '>', 0}}, "VCA Env (Env 2)"),
        edge("b_lfo", "out", "b_vca", "lfo", {{"b_vcaLfo", '>', 0}}, "VCA Lfo"),
        edge("b_vca", "out", "master", "upper", {}, "Layer Pan; upper layer into the master"),
        edge("master", "out", "out", "in", {{"volume", '>', 0}}, "Volume"),
    };
    d.notes = {
        "the layer buttons show Layer A (lower) or Layer B (upper); bend (wheel) reaches the VCOs and VCF as LFO 2 does",
        "Key Mode: Dual plays both layers, Split divides the keyboard at the Split Point, All plays layer A"};
    return d;
}
