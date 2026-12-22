/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include <set>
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
               .getChildFile("bristol-oberheim-ob-xa-brighton");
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

ObxaProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
        g_processorForBrighton->handleBrightonMsg(controller, oper, value,
                                                  chan);
}

// APVTS param -> Brighton OB-Xa panel device index
// (brightonOBXa.c locations table). The main panel edits the
// selected layer only, so layer params sync with the a_/b_
// prefix of the panel layer; globals sync to the Mods panel
// (panel 2) and the mode/arp/rate devices. Bend/mod sliders
// and the Copy button are Brighton-internal (not synced).
struct DeviceSync { const char* param; int panel; int device; bool layer; };
const DeviceSync kDeviceSync[] = {
    {"glide", 0, 0, true}, {"unison", 0, 1, true},
    {"osc2Detune", 0, 2, true}, {"lfoFreq", 0, 3, true},
    {"lfoSine", 0, 4, true}, {"lfoSquare", 0, 5, true},
    {"lfoSH", 0, 6, true}, {"fmDepth", 0, 7, true},
    {"fmOsc1", 0, 8, true}, {"fmOsc2", 0, 9, true},
    {"fmFilt", 0, 10, true}, {"pwmDepth", 0, 11, true},
    {"pwmOsc1", 0, 12, true}, {"pwmOsc2", 0, 13, true},
    {"osc1Transpose", 0, 14, true}, {"oscPWPanel", 0, 15, true},
    {"osc2Tune", 0, 16, true}, {"osc1Saw", 0, 17, true},
    {"osc1Pulse", 0, 18, true}, {"osc1Env", 0, 19, true},
    {"sync", 0, 20, true}, {"osc2Saw", 0, 21, true},
    {"osc2Pulse", 0, 22, true}, {"filter12_24", 0, 23, true},
    {"cutoff", 0, 24, true}, {"resonance", 0, 25, true},
    {"modLevel", 0, 26, true}, {"mixOsc1", 0, 27, true},
    {"vcfKbd", 0, 28, true}, {"mixOsc2Half", 0, 29, true},
    {"mixOsc2Full", 0, 30, true}, {"mixNoise", 0, 31, true},
    {"vcfAttack", 0, 32, true}, {"vcfDecay", 0, 33, true},
    {"vcfSustain", 0, 34, true}, {"vcfRelease", 0, 35, true},
    {"vcaAttack", 0, 36, true}, {"vcaDecay", 0, 37, true},
    {"vcaSustain", 0, 38, true}, {"vcaRelease", 0, 39, true},
    {"masterVolume", 0, 40, true}, {"reset", 0, 41, true},
    {"tremolo", 0, 42, true}, {"balance", 0, 43, true},
    {"masterTuning", 0, 44, true},
    {"seqRate", 0, 79, false},
    {"modLfoRate", 2, 0, false}, {"modLower", 2, 1, false},
    {"modUpper", 2, 2, false}, {"modLfoDepth", 2, 3, false},
    {"modOsc1Btn", 2, 6, false}, {"modOsc2Btn", 2, 7, false},
    {"modPwmBtn", 2, 8, false}, {"modNarrow", 2, 9, false},
    {"transposeDown", 2, 10, false}, {"transposeUp", 2, 11, false},
    {"multiLfo", 2, 12, false},
};
} // namespace

ObxaEditor::ObxaEditor(ObxaProcessor& p) : AudioProcessorEditor(&p),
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
        // load of slot 11). Suppress those callbacks so they cannot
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

ObxaEditor::~ObxaEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
        g_processorForBrighton = nullptr;
}

void ObxaEditor::paint(juce::Graphics& g)
{
    static bool firstPaint = true;
    if (firstPaint) { firstPaint = false; bjLog("editor: first paint"); }
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Oberheim OB-Xa: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-oberheim-ob-xa-log.txt in " + bjCacheRoot().getFullPathName() + " "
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

juce::Point<int> ObxaEditor::toBrighton(juce::Point<float> pos) const
{
    return {juce::jlimit(0, BJ_WIDTH - 1,
                         (int) (pos.x * BJ_WIDTH / (float) getWidth())),
            juce::jlimit(0, BJ_HEIGHT - 1,
                         (int) (pos.y * BJ_HEIGHT / (float) getHeight()))};
}

void ObxaEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (155,690,854,290) in 1000-scale; in
    // 770x350 pixels: x>=119, y>=242. The Mods panel (bend/mod
    // sliders) is left of it at x<119 and must stay free of the
    // momentary re-press.
    pressWasKeyboard_ = bjKeyboardArea(pt.x, pt.y) != 0;
    int button = e.mods.isRightButtonDown() ? 3
                 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void ObxaEditor::mouseUp(const juce::MouseEvent& e)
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

void ObxaEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void ObxaEditor::mouseMove(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr) return;
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 0);
    if (bjFramebufferDirty())
        repaint();
}

void ObxaEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
        return;
    processor_.syncingToGui = true;
    // Panel layer reconciliation: a panel LayerSelect click
    // changes Brighton first (host param follows); a host
    // automation change clicks the Brighton button instead.
    const int hostLayer =
        processor_.apvts.getRawParameterValue("panelLayer")->load()
                > 0.5f
            ? 1
            : 0;
    const int guiLayer = bjPanelLayer();
    if (guiLayer >= 0 && guiLayer != hostLayer)
    {
        auto it = lastSynced_.find("panelLayer");
        const bool hostChanged =
            it != lastSynced_.end()
            && std::abs(it->second - (float) hostLayer) > 0.5f;
        if (hostChanged)
            bjSetDevicePanel(brightonWin_, 0, 70, (float) hostLayer);
        else if (auto* p = processor_.apvts.getParameter("panelLayer"))
            p->setValueNotifyingHost((float) guiLayer);
        lastSynced_.clear();
    }
    // Narrow button sends no dispatch (flag only in Bristol):
    // a panel click changes Brighton mem first, host follows.
    {
        const float guiNarrow = bjMemParam(134);
        const float hostNarrow =
            processor_.apvts.getRawParameterValue("modNarrow")->load();
        auto it = lastSynced_.find("modNarrow@2");
        if (guiNarrow >= 0.0f
            && std::abs(guiNarrow - hostNarrow) > 0.5f
            && it != lastSynced_.end()
            && std::abs(it->second - hostNarrow) < 0.5f)
        {
            if (auto* p = processor_.apvts.getParameter("modNarrow"))
                p->setValueNotifyingHost(guiNarrow != 0.0f ? 1.0f : 0.0f);
            lastSynced_["modNarrow@2"] = guiNarrow;
        }
    }
    const int layer = bjPanelLayer() == 1 ? 1 : 0;
    lastSynced_["panelLayer"] =
        processor_.apvts.getRawParameterValue("panelLayer")->load();
    for (const auto& s : kDeviceSync)
    {
        const juce::String id =
            s.layer ? juce::String(layer == 0 ? "a_" : "b_") + s.param
                    : juce::String(s.param);
        float v = processor_.apvts.getRawParameterValue(id)->load();
        const juce::String key = id + "@" + juce::String(s.panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end()
            || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, s.panel, s.device, v);
            lastSynced_[key] = v;
        }
    }
    // Mode / arp direction / arp range radio buttons.
    const int mode =
        (int) processor_.apvts.getRawParameterValue("mode")->load();
    if (lastSynced_.count("mode") == 0
        || std::abs(lastSynced_["mode"] - (float) mode) > 0.5f)
    {
        processor_.applyGuiMode(
            mode,
            (int) processor_.apvts.getRawParameterValue("splitPoint")
                ->load());
        bjSetDevicePanel(brightonWin_, 0, 45 + mode, 1.0f);
        lastSynced_["mode"] = (float) mode;
    }
    const int arpDir =
        (int) processor_.apvts.getRawParameterValue("arpDir")->load();
    if (lastSynced_.count("arpDir") == 0
        || std::abs(lastSynced_["arpDir"] - (float) arpDir) > 0.5f)
    {
        bjSetDevicePanel(brightonWin_, 0, 72 + arpDir, 1.0f);
        lastSynced_["arpDir"] = (float) arpDir;
    }
    const int arpRange =
        (int) processor_.apvts.getRawParameterValue("arpRange")->load();
    if (lastSynced_.count("arpRange") == 0
        || std::abs(lastSynced_["arpRange"] - (float) arpRange) > 0.5f)
    {
        bjSetDevicePanel(brightonWin_, 0, 76 + arpRange, 1.0f);
        lastSynced_["arpRange"] = (float) arpRange;
    }
    processor_.syncingToGui = false;
}

void ObxaEditor::timerCallback()
{
    if (brightonWin_ == nullptr) return;
    bjPump(brightonWin_);
    if (!juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        syncParamsToGui();
    if (bjFramebufferDirty())
        repaint();
}

// P4.7 presets: the memories' device values back to host parameters (BjPresets.h)
namespace
{
// brightonOBXa.c device types: buttons (type 2) are on for any value other than 0 in a load
bool obxaButton(int panel, int device)
{
    static const std::set<int> main{1, 4, 5, 6, 8, 9, 10, 12, 13, 17, 18, 19, 20, 21, 22, 23, 27, 28, 29, 30, 31, 41, 42};
    static const std::set<int> mods{1, 2, 6, 7, 8, 9, 10, 11, 12, 13};
    return panel == 2 ? mods.count(device) != 0 : main.count(device) != 0;
}

// Devices brisbanePresetExtra sets: the PW knob (15), osc 2 tune (16, Brighton rounding), the buttons, transpose (mods 10/11)
bool obxaExtra(int panel, int device)
{
    return obxaButton(panel, device) || (panel == 0 && (device == 15 || device == 16));
}

// A stepped rotary in a load (libbrighton brightonRotary.c): value / to, considercallback rounds the position
// (fraction > 0.5 up) and calls back with position / to * to in float; the panel takes (int) of that
int obxaRotaryStep(float v, float to)
{
    volatile float dv = v / to;
    volatile float x = dv * to;
    const int n = (int) x;
    dv = (x - (float) n > 0.5f ? (float) (n + 1) : (float) n) / to;
    x = dv * to;
    return (int) x;
}

// obxaLoadMemory sends the stored PW raw: bristolMidiSendMsg(.., (int) pw); the processor takes value / 16383
float obxaRawPw(float x)
{
    const double d = juce::jlimit(-2147483648.0, 2147483647.0, (double) x);
    return (float) (int) d / 16383.0f;
}
} // namespace

std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    // OB-Xa memory (shim slot image, obxaLoadMemory): [0..44] layer A on the main panel, [45..89] layer B (the main
    // panel with the layer switch on: pseudo panel 10 in bjMemoryDeviceOf), [90..103] the Mods panel (panel 2).
    // seqRate (device 79) is not in a memory. Devices obxaExtra names go through brisbanePresetExtra.
    std::vector<bj::PresetMapEntry> m;
    for (const auto& s : kDeviceSync)
    {
        if (s.layer && !obxaExtra(0, s.device))
        {
            m.push_back({juce::String("a_") + s.param, 0, s.device});
            m.push_back({juce::String("b_") + s.param, 10, s.device});
        }
        else if (!s.layer && s.panel == 2 && !obxaExtra(2, s.device))
            m.push_back({s.param, 2, s.device});
    }
    return m;
}

std::vector<juce::String> brisbanePresetExtraParams()
{
    std::vector<juce::String> r{"a_osc1PW", "b_osc1PW", "a_osc2PW", "b_osc2PW", "mode"};
    for (const auto& s : kDeviceSync)
        if (s.layer && obxaExtra(0, s.device))
        {
            r.push_back(juce::String("a_") + s.param);
            r.push_back(juce::String("b_") + s.param);
        }
        else if (!s.layer && s.panel == 2 && obxaExtra(2, s.device))
            r.push_back(s.param);
    return r;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    // Slot image: layer A slot[d], layer B slot[45 + d], mods slot[90 + d]; slot[104..106] Poly/Split/Layer,
    // slot[107/108] osc 2 PW of A/B (Bristol param index - 35 from slot 45 on).
    for (const auto& s : kDeviceSync)
    {
        if (s.layer && obxaButton(0, s.device))
        {
            set((juce::String("a_") + s.param).toRawUTF8(), slot[s.device] != 0.0f ? 1.0f : 0.0f);
            set((juce::String("b_") + s.param).toRawUTF8(), slot[45 + s.device] != 0.0f ? 1.0f : 0.0f);
        }
        else if (!s.layer && s.panel == 2 && obxaButton(2, s.device) && s.device != 10 && s.device != 11)
            set(s.param, slot[90 + s.device] != 0.0f ? 1.0f : 0.0f);
    }
    // Transpose radio pair (obxaMods 10, 11; the load sets Down first, Down on clears Up; brightonOBXa.c fixed so
    // Up off no longer resets layer B after Down)
    const bool down = slot[100] != 0.0f;
    set("transposeDown", down ? 1.0f : 0.0f);
    set("transposeUp", !down && slot[101] != 0.0f ? 1.0f : 0.0f);
    // osc 2 tune (0..47): Brighton's rotary rounding, then (int)
    set("a_osc2Tune", (float) obxaRotaryStep(juce::jlimit(0.0f, 47.0f, slot[16]), 47.0f));
    set("b_osc2Tune", (float) obxaRotaryStep(juce::jlimit(0.0f, 47.0f, slot[61]), 47.0f));
    const float a1 = obxaRawPw(slot[15]), b1 = obxaRawPw(slot[60]);
    set("a_osc1PW", a1);
    set("a_oscPWPanel", a1);
    set("b_osc1PW", b1);
    set("b_oscPWPanel", b1);
    set("a_osc2PW", obxaRawPw(slot[107]));
    set("b_osc2PW", obxaRawPw(slot[108]));
    if (slot[104] != 0.0f)
        set("mode", 0.0f);
    else if (slot[105] != 0.0f)
        set("mode", 1.0f);
    else if (slot[106] != 0.0f)
        set("mode", 2.0f);
}
