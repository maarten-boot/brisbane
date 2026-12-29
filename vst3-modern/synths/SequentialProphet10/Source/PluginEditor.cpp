/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjControls.h" // G43
#include "BjLog.h"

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
    root = bjCacheRoot().getChildFile("bristol-sequential-prophet-10-brighton");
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

Prophet10Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value, chan);
    }
}

// APVTS param -> Brighton Prophet-10 panel device index
// (brightonProphet10.c locations table). Layer devices 0..47 are
// synced for the currently selected manual only (u_/l_ prefix);
// globals are MasterVolume 54 / MasterPan 55 / MasterTune 56 /
// A-440 49. Release (48), Retune (50), chord (57/58), memory,
// MIDI and Upper/Lower (95/96) buttons are Brighton-internal or
// side-effect checkbuttons, not synced; mode buttons 51-53 are
// synced separately in syncParamsToGui().
struct DeviceSync
{
    const char* param;
    int device;
};
const DeviceSync kLayerSync[] = {
    {"polyModFilt", 0},    {"polyModOscB", 1},  {"pmFreqA", 2},       {"pmPwA", 3},       {"pmFilter", 4},
    {"lfoFreq", 5},        {"lfoRamp", 6},      {"lfoTri", 7},        {"lfoSquare", 8},   {"wheelMix", 9},
    {"wmFreqA", 10},       {"wmFreqB", 11},     {"wmPwA", 12},        {"wmPwB", 13},      {"wmFilter", 14},
    {"oscATranspose", 15}, {"oscARamp", 16},    {"oscAPulse", 17},    {"oscAPW", 18},     {"oscASync", 19},
    {"oscBTranspose", 20}, {"oscBTune", 21},    {"oscBRamp", 22},     {"oscBTri", 23},    {"oscBPulse", 24},
    {"oscBPW", 25},        {"oscBLfo", 26},     {"oscBKbd", 27},      {"glide", 28},      {"unison", 29},
    {"mixA", 30},          {"mixB", 31},        {"mixNoise", 32},     {"cutoff", 33},     {"resonance", 34},
    {"vcfEnv", 35},        {"vcfKbd", 36},      {"vcfAttack", 37},    {"vcfDecay", 38},   {"vcfSustain", 39},
    {"vcfRelease", 40},    {"vcaAttack", 41},   {"vcaDecay", 42},     {"vcaSustain", 43}, {"vcaRelease", 44},
    {"layerTuning", 45},   {"layerVolume", 46}, {"layerPanning", 47},
};
const DeviceSync kGlobalSync[] = {
    {"a440", 49},
    {"masterVolume", 54},
    {"masterBalance", 55},
    {"masterTune", 56},
};
} // namespace

Prophet10Editor::Prophet10Editor(Prophet10Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Prophet10Editor::~Prophet10Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Prophet10Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Sequential Prophet-10: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-prophet-10-log.txt in " +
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
juce::Point<int> Prophet10Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Prophet10Editor::targetSize() const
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

void Prophet10Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Prophet10Editor::applyPendingResize(bool now)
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

void Prophet10Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Two keyboard panels: upper (148,505,860,240) and lower
    // (153,745,850,240) in 1000-scale; in 745x410 pixels both are
    // x>=110, y>=207. The Mods panels (pitch/mod sliders left,
    // arp/seq buttons below) are at x<115 and must stay free of
    // the momentary re-press.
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

void Prophet10Editor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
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
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Prophet10Editor::mouseMove(const juce::MouseEvent& e)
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

void Prophet10Editor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    // Reconcile manual selection: a panel Upper/Lower click
    // changes bjPanelUpper() (update the host parameter); a host
    // automation change of panelUpper switches the Brighton panel.
    const int guiUpper = bjPanelUpper() ? 1 : 0;
    const int paramUpper = processor_.apvts.getRawParameterValue("panelUpper")->load() > 0.5f ? 1 : 0;
    if (lastPanelUpper_ < 0)
    {
        lastPanelUpper_ = guiUpper;
    }
    if (guiUpper != lastPanelUpper_)
    {
        // User clicked Upper/Lower in Brighton.
        lastPanelUpper_ = guiUpper;
        if (auto* p = processor_.apvts.getParameter("panelUpper"))
        {
            p->setValueNotifyingHost((float) guiUpper);
        }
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
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, device, v);
            lastSynced_[id] = v;
        }
    };
    for (const auto& s : kLayerSync)
    {
        syncOne(juce::String(prefix) + s.param, s.device);
    }
    for (const auto& s : kGlobalSync)
    {
        syncOne(s.param, s.device);
    }
    // Mode buttons 51/52/53 (Dual/Layer/Poly): click the selected
    // one in Brighton when the host parameter changed. Routing is
    // updated first because dispatch is suppressed while syncing.
    {
        const int m = (int) processor_.apvts.getRawParameterValue("mode")->load();
        auto it = lastSynced_.find("mode");
        if (it == lastSynced_.end() || std::abs(it->second - (float) m) > 0.001f)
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

// P4.7 presets: a memory is one manual's patch; loaded as the upper Load does (u_ devices 0..47), then mode Poly
// (shim bjMemoryLoadViaPanel), so the result never depends on the lower manual.
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (const auto& s : kLayerSync)
    {
        m.push_back({juce::String("u_") + s.param, 0, s.device});
    }
    return m;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    (void) slot;
    set("mode", 2.0f); // Poly
}

// P4.7 S-V20: the Schematic view's routing: per layer (Upper, Lower) the Prophet voice of voice/voices/prophet_voice.cpp
// (Poly Mod and Wheel Mod buses), the keys and the master shared. Mode Poly: the upper layer only, ten voices.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Prophet-10";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.2f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("u_lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO", "Upper"),
        block("u_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 2.5f, {}, {"out"}, "MIX", "Upper"),
        block("u_vcob", "VCO B", U::Vco, Shape::Triangle, 3.2f, 4.8f, {"pitch", "fm", "pw"}, {"out"}, "VCO B", "Upper"),
        block("u_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 7.6f, {"gate", "vel"}, {"out"}, "ENV VCF", "Upper"),
        block("u_wmod", "WHEEL MOD", U::Lfo, Shape::Triangle, 6.4f, 0.4f, {"lfo", "noise", "wheel"}, {"out"},
              "WheelMod", "Upper"),
        block("u_pmod", "POLY MOD", U::Lfo, Shape::Triangle, 6.4f, 5.6f, {"f.env", "osc b"}, {"out"}, "PolyMod",
              "Upper"),
        block("u_vcoa", "VCO A", U::Vco, Shape::Triangle, 9.6f, 2.4f, {"pitch", "fm", "pw", "sync"}, {"out"}, "VCO A",
              "Upper"),
        block("u_mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 0.4f, {"osc a", "osc b", "noise"}, {"out"}, "MIX",
              "Upper"),
        block("u_vcf", "VCF", U::Vcf, Shape::Triangle, 16.0f, 0.4f, {"in", "poly", "wheel", "key"}, {"out"}, "VCF",
              "Upper"),
        block("u_aenv", "ENV VCA", U::Env, Shape::Env, 12.8f, 4.8f, {"gate", "vel"}, {"out"}, "ENV VCA", "Upper"),
        block("u_vca", "VCA", U::Vca, Shape::Triangle, 19.2f, 1.2f, {"in", "cv"}, {"out"}, "OUT", "Upper"),
        block("l_lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO", "Lower"),
        block("l_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 2.5f, {}, {"out"}, "MIX", "Lower"),
        block("l_vcob", "VCO B", U::Vco, Shape::Triangle, 3.2f, 4.8f, {"pitch", "fm", "pw"}, {"out"}, "VCO B", "Lower"),
        block("l_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 7.6f, {"gate", "vel"}, {"out"}, "ENV VCF", "Lower"),
        block("l_wmod", "WHEEL MOD", U::Lfo, Shape::Triangle, 6.4f, 0.4f, {"lfo", "noise", "wheel"}, {"out"},
              "WheelMod", "Lower"),
        block("l_pmod", "POLY MOD", U::Lfo, Shape::Triangle, 6.4f, 5.6f, {"f.env", "osc b"}, {"out"}, "PolyMod",
              "Lower"),
        block("l_vcoa", "VCO A", U::Vco, Shape::Triangle, 9.6f, 2.4f, {"pitch", "fm", "pw", "sync"}, {"out"}, "VCO A",
              "Lower"),
        block("l_mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 0.4f, {"osc a", "osc b", "noise"}, {"out"}, "MIX",
              "Lower"),
        block("l_vcf", "VCF", U::Vcf, Shape::Triangle, 16.0f, 0.4f, {"in", "poly", "wheel", "key"}, {"out"}, "VCF",
              "Lower"),
        block("l_aenv", "ENV VCA", U::Env, Shape::Env, 12.8f, 4.8f, {"gate", "vel"}, {"out"}, "ENV VCA", "Lower"),
        block("l_vca", "VCA", U::Vca, Shape::Triangle, 19.2f, 1.2f, {"in", "cv"}, {"out"}, "OUT", "Lower"),
        block("master", "MASTER", U::Vca, Shape::Triangle, 22.2f, 1.2f, {"upper", "lower"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 25.4f, 1.7f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "u_vcoa", "pitch"),
        edge("keys", "pitch", "u_vcob", "pitch", {{"u_oscBKbd", '=', 1}}, "Osc B Keyboard: osc B follows the keys",
             "VCO B"),
        edge("keys", "pitch", "u_vcf", "key", {{"u_vcfKbd", '=', 1}}, "VCF Keyboard (key tracking)"),
        edge("keys", "gate", "u_fenv", "gate"),
        edge("keys", "gate", "u_aenv", "gate"),
        edge("keys", "vel", "u_fenv", "vel", {}, "Velocity on the filter envelope"),
        edge("keys", "vel", "u_aenv", "vel", {}, "Velocity on the loudness"),
        edge("keys", "wheel", "u_wmod", "wheel", {}, "Mod wheel: amount of the wheel mod bus"),
        edge("u_lfo", "out", "u_wmod", "lfo", {{"u_wheelMix", '<', 1}}, "Wheel Mix towards the LFO", "MIX"),
        edge("u_noise", "out", "u_wmod", "noise", {{"u_wheelMix", '>', 0}}, "Wheel Mix towards noise", "MIX"),
        edge("u_fenv", "out", "u_pmod", "f.env", {{"u_polyModFilt", '>', 0}}, "PolyMod Filter Env"),
        edge("u_vcob", "out", "u_pmod", "osc b", {{"u_polyModOscB", '>', 0}}, "PolyMod Osc B"),
        edge("u_pmod", "out", "u_vcoa", "fm", {{"u_pmFreqA", '=', 1}}, "PolyMod Freq A"),
        edge("u_pmod", "out", "u_vcoa", "pw", {{"u_pmPwA", '=', 1}}, "PolyMod PW A"),
        edge("u_pmod", "out", "u_vcf", "poly", {{"u_pmFilter", '=', 1}},
             "PolyMod Filter (filter env scaled by VCF Envelope Amt)"),
        edge("u_wmod", "out", "u_vcoa", "fm", {{"u_wmFreqA", '=', 1}}, "WheelMod Freq A"),
        edge("u_wmod", "out", "u_vcob", "fm", {{"u_wmFreqB", '=', 1}}, "WheelMod Freq B"),
        edge("u_wmod", "out", "u_vcoa", "pw", {{"u_wmPwA", '=', 1}}, "WheelMod PW A (replaces PolyMod PW A)"),
        edge("u_wmod", "out", "u_vcob", "pw", {{"u_wmPwB", '=', 1}}, "WheelMod PW B"),
        edge("u_wmod", "out", "u_vcf", "wheel", {{"u_wmFilter", '=', 1}}, "WheelMod Filter"),
        edge("u_vcob", "out", "u_vcoa", "sync", {{"u_oscASync", '=', 1}}, "Osc A Sync (to osc B)", "VCO A"),
        edge("u_vcoa", "out", "u_mix", "osc a", {{"u_mixA", '>', 0}}, "Mixer Osc A"),
        edge("u_vcob", "out", "u_mix", "osc b", {{"u_mixB", '>', 0}}, "Mixer Osc B"),
        edge("u_noise", "out", "u_mix", "noise", {{"u_mixNoise", '>', 0}}, "Mixer Noise"),
        edge("u_mix", "out", "u_vcf", "in"),
        edge("u_vcf", "out", "u_vca", "in"),
        edge("u_aenv", "out", "u_vca", "cv"),
        edge("u_vca", "out", "master", "upper", {{"u_layerVolume", '>', 0}, {"masterBalance", '>', 0}},
             "Upper Layer Volume, Master Balance", "OUT"),
        edge("keys", "pitch", "l_vcoa", "pitch", {{"mode", '!', 2}}, "Mode Dual or Layer: the lower layer plays"),
        edge("keys", "pitch", "l_vcob", "pitch", {{"mode", '!', 2}, {"l_oscBKbd", '=', 1}},
             "Osc B Keyboard: osc B follows the keys", "VCO B"),
        edge("keys", "pitch", "l_vcf", "key", {{"mode", '!', 2}, {"l_vcfKbd", '=', 1}}, "VCF Keyboard (key tracking)"),
        edge("keys", "gate", "l_fenv", "gate", {{"mode", '!', 2}}, "Mode Dual or Layer: the lower layer plays"),
        edge("keys", "gate", "l_aenv", "gate", {{"mode", '!', 2}}, "Mode Dual or Layer: the lower layer plays"),
        edge("keys", "vel", "l_fenv", "vel", {{"mode", '!', 2}}, "Velocity on the filter envelope"),
        edge("keys", "vel", "l_aenv", "vel", {{"mode", '!', 2}}, "Velocity on the loudness"),
        edge("keys", "wheel", "l_wmod", "wheel", {{"mode", '!', 2}}, "Mod wheel: amount of the wheel mod bus"),
        edge("l_lfo", "out", "l_wmod", "lfo", {{"l_wheelMix", '<', 1}}, "Wheel Mix towards the LFO", "MIX"),
        edge("l_noise", "out", "l_wmod", "noise", {{"l_wheelMix", '>', 0}}, "Wheel Mix towards noise", "MIX"),
        edge("l_fenv", "out", "l_pmod", "f.env", {{"l_polyModFilt", '>', 0}}, "PolyMod Filter Env"),
        edge("l_vcob", "out", "l_pmod", "osc b", {{"l_polyModOscB", '>', 0}}, "PolyMod Osc B"),
        edge("l_pmod", "out", "l_vcoa", "fm", {{"l_pmFreqA", '=', 1}}, "PolyMod Freq A"),
        edge("l_pmod", "out", "l_vcoa", "pw", {{"l_pmPwA", '=', 1}}, "PolyMod PW A"),
        edge("l_pmod", "out", "l_vcf", "poly", {{"l_pmFilter", '=', 1}},
             "PolyMod Filter (filter env scaled by VCF Envelope Amt)"),
        edge("l_wmod", "out", "l_vcoa", "fm", {{"l_wmFreqA", '=', 1}}, "WheelMod Freq A"),
        edge("l_wmod", "out", "l_vcob", "fm", {{"l_wmFreqB", '=', 1}}, "WheelMod Freq B"),
        edge("l_wmod", "out", "l_vcoa", "pw", {{"l_wmPwA", '=', 1}}, "WheelMod PW A (replaces PolyMod PW A)"),
        edge("l_wmod", "out", "l_vcob", "pw", {{"l_wmPwB", '=', 1}}, "WheelMod PW B"),
        edge("l_wmod", "out", "l_vcf", "wheel", {{"l_wmFilter", '=', 1}}, "WheelMod Filter"),
        edge("l_vcob", "out", "l_vcoa", "sync", {{"l_oscASync", '=', 1}}, "Osc A Sync (to osc B)", "VCO A"),
        edge("l_vcoa", "out", "l_mix", "osc a", {{"l_mixA", '>', 0}}, "Mixer Osc A"),
        edge("l_vcob", "out", "l_mix", "osc b", {{"l_mixB", '>', 0}}, "Mixer Osc B"),
        edge("l_noise", "out", "l_mix", "noise", {{"l_mixNoise", '>', 0}}, "Mixer Noise"),
        edge("l_mix", "out", "l_vcf", "in"),
        edge("l_vcf", "out", "l_vca", "in"),
        edge("l_aenv", "out", "l_vca", "cv"),
        edge("l_vca", "out", "master", "lower", {{"l_layerVolume", '>', 0}, {"masterBalance", '<', 1}},
             "Lower Layer Volume, Master Balance", "OUT"),
        edge("master", "out", "out", "in", {{"masterVolume", '>', 0}}, "Master Volume"),
    };
    d.notes = {"the layer buttons show the Upper or the Lower voice; Mode Dual splits the keyboard, Layer plays both",
               "the filter envelope reaches the filter only through PolyMod Filter, as in Bristol"};
    return d;
}
