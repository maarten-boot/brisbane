/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BjControls.h" // G43
#include "BjPresets.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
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
    root = bjCacheRoot().getChildFile("bristol-prophet-52-brighton");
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

ProphetProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Prophet-52 panel device index
// (brightonProphet52.c locations table, devices 0..50 in memory
// order plus 52 A-440; raw APVTS values are in device units,
// transpose knobs 0..5). Release (51) and Tune (53) are
// checkbuttons with side effects, not synced; memory/MIDI
// buttons are Brighton-internal.
struct DeviceSync
{
    const char* param;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"polyModFilt", 0, 1.0f},    {"polyModOscB", 1, 1.0f},   {"pmFreqA", 2, 1.0f},       {"pmPwA", 3, 1.0f},
    {"pmFilter", 4, 1.0f},       {"lfoFreq", 5, 1.0f},       {"lfoRamp", 6, 1.0f},       {"lfoTri", 7, 1.0f},
    {"lfoSquare", 8, 1.0f},      {"wheelMix", 9, 1.0f},      {"wmFreqA", 10, 1.0f},      {"wmFreqB", 11, 1.0f},
    {"wmPwA", 12, 1.0f},         {"wmPwB", 13, 1.0f},        {"wmFilter", 14, 1.0f},     {"oscATranspose", 15, 1.0f},
    {"oscARamp", 16, 1.0f},      {"oscAPulse", 17, 1.0f},    {"oscAPW", 18, 1.0f},       {"oscASync", 19, 1.0f},
    {"oscBTranspose", 20, 1.0f}, {"oscBTune", 21, 1.0f},     {"oscBRamp", 22, 1.0f},     {"oscBTri", 23, 1.0f},
    {"oscBPulse", 24, 1.0f},     {"oscBPW", 25, 1.0f},       {"oscBLfo", 26, 1.0f},      {"oscBKbd", 27, 1.0f},
    {"glide", 28, 1.0f},         {"unison", 29, 1.0f},       {"mixA", 30, 1.0f},         {"mixB", 31, 1.0f},
    {"mixNoise", 32, 1.0f},      {"cutoff", 33, 1.0f},       {"resonance", 34, 1.0f},    {"vcfEnv", 35, 1.0f},
    {"vcfKbd", 36, 1.0f},        {"vcfAttack", 37, 1.0f},    {"vcfDecay", 38, 1.0f},     {"vcfSustain", 39, 1.0f},
    {"vcfRelease", 40, 1.0f},    {"vcaAttack", 41, 1.0f},    {"vcaDecay", 42, 1.0f},     {"vcaSustain", 43, 1.0f},
    {"vcaRelease", 44, 1.0f},    {"masterTuning", 45, 1.0f}, {"masterVolume", 46, 1.0f}, {"chorusSpeed", 47, 1.0f},
    {"chorusDepth", 48, 1.0f},   {"chorusPhase", 49, 1.0f},  {"chorusGain", 50, 1.0f},   {"a440", 52, 1.0f},
};
} // namespace

ProphetEditor::ProphetEditor(ProphetProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

ProphetEditor::~ProphetEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void ProphetEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Prophet-52: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-prophet-52-log.txt in " +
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
juce::Point<int> ProphetEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> ProphetEditor::targetSize() const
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

void ProphetEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void ProphetEditor::applyPendingResize(bool now)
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

void ProphetEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (110,660,900,320) in 1000-scale; in
    // 753x310 pixels: x>=83, y>=205. The Mods panel (pitch/mod
    // wheels) is left of it at x<83 and must stay latching-free
    // of the momentary re-press.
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

void ProphetEditor::mouseUp(const juce::MouseEvent& e)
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

void ProphetEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void ProphetEditor::mouseMove(const juce::MouseEvent& e)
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

void ProphetEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        auto it = lastSynced_.find(s.param);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, s.device, s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f) : v * s.scale);
            lastSynced_[s.param] = v;
        }
    }
    processor_.syncingToGui = false;
}

void ProphetEditor::timerCallback()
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

// P4.7 presets: the memories' device values back to host parameters (BjPresets.h)
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    return bj::presetMap(kDeviceSync);
}

// P4.7 S-V20: the Schematic view's routing, from voice/voices/prophet_voice.cpp (Poly Mod and Wheel Mod buses).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Prophet-52";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.2f, {}, {"pitch", "gate", "vel", "wheel"}, "General"),
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 2.5f, {}, {"out"}, "MIX"),
        block("vcob", "VCO B", U::Vco, Shape::Triangle, 3.2f, 4.8f, {"pitch", "fm", "pw"}, {"out"}, "VCO B"),
        block("fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 7.6f, {"gate", "vel"}, {"out"}, "ENV VCF"),
        block("wmod", "WHEEL MOD", U::Lfo, Shape::Triangle, 6.4f, 0.4f, {"lfo", "noise", "wheel"}, {"out"}, "WheelMod"),
        block("pmod", "POLY MOD", U::Lfo, Shape::Triangle, 6.4f, 5.6f, {"f.env", "osc b"}, {"out"}, "PolyMod"),
        block("vcoa", "VCO A", U::Vco, Shape::Triangle, 9.6f, 2.4f, {"pitch", "fm", "pw", "sync"}, {"out"}, "VCO A"),
        block("mix", "MIXER", U::Mix, Shape::Triangle, 12.8f, 0.4f, {"osc a", "osc b", "noise"}, {"out"}, "MIX"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 16.0f, 0.4f, {"in", "poly", "wheel", "key"}, {"out"}, "VCF"),
        block("aenv", "ENV VCA", U::Env, Shape::Env, 12.8f, 4.8f, {"gate", "vel"}, {"out"}, "ENV VCA"),
        block("vca", "VCA", U::Vca, Shape::Triangle, 19.2f, 1.2f, {"in", "cv"}, {"out"}, "OUT"),
        block("fx", "CHORUS", U::Effect, Shape::Triangle, 22.4f, 1.2f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 25.4f, 1.7f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "vcoa", "pitch"),
        edge("keys", "pitch", "vcob", "pitch", {{"oscBKbd", '=', 1}}, "Osc B Keyboard: osc B follows the keys",
             "VCO B"),
        edge("keys", "pitch", "vcf", "key", {{"vcfKbd", '=', 1}}, "VCF Keyboard (key tracking)"),
        edge("keys", "gate", "fenv", "gate"),
        edge("keys", "gate", "aenv", "gate"),
        edge("keys", "vel", "fenv", "vel", {}, "Velocity on the filter envelope"),
        edge("keys", "vel", "aenv", "vel", {}, "Velocity on the loudness"),
        edge("keys", "wheel", "wmod", "wheel", {}, "Mod wheel: amount of the wheel mod bus"),
        edge("lfo", "out", "wmod", "lfo", {{"wheelMix", '<', 1}}, "Wheel Mix towards the LFO", "MIX"),
        edge("noise", "out", "wmod", "noise", {{"wheelMix", '>', 0}}, "Wheel Mix towards noise", "MIX"),
        edge("fenv", "out", "pmod", "f.env", {{"polyModFilt", '>', 0}}, "PolyMod Filter Env"),
        edge("vcob", "out", "pmod", "osc b", {{"polyModOscB", '>', 0}}, "PolyMod Osc B"),
        edge("pmod", "out", "vcoa", "fm", {{"pmFreqA", '=', 1}}, "PolyMod Freq A"),
        edge("pmod", "out", "vcoa", "pw", {{"pmPwA", '=', 1}}, "PolyMod PW A"),
        edge("pmod", "out", "vcf", "poly", {{"pmFilter", '=', 1}},
             "PolyMod Filter (filter env scaled by VCF Envelope Amt)"),
        edge("wmod", "out", "vcoa", "fm", {{"wmFreqA", '=', 1}}, "WheelMod Freq A"),
        edge("wmod", "out", "vcob", "fm", {{"wmFreqB", '=', 1}}, "WheelMod Freq B"),
        edge("wmod", "out", "vcoa", "pw", {{"wmPwA", '=', 1}}, "WheelMod PW A (replaces PolyMod PW A)"),
        edge("wmod", "out", "vcob", "pw", {{"wmPwB", '=', 1}}, "WheelMod PW B"),
        edge("wmod", "out", "vcf", "wheel", {{"wmFilter", '=', 1}}, "WheelMod Filter"),
        edge("vcob", "out", "vcoa", "sync", {{"oscASync", '=', 1}}, "Osc A Sync (to osc B)", "VCO A"),
        edge("vcoa", "out", "mix", "osc a", {{"mixA", '>', 0}}, "Mixer Osc A"),
        edge("vcob", "out", "mix", "osc b", {{"mixB", '>', 0}}, "Mixer Osc B"),
        edge("noise", "out", "mix", "noise", {{"mixNoise", '>', 0}}, "Mixer Noise"),
        edge("mix", "out", "vcf", "in"),
        edge("vcf", "out", "vca", "in"),
        edge("aenv", "out", "vca", "cv"),
        edge("vca", "out", "fx", "in", {{"masterVolume", '>', 0}}, "Master Volume"),
        edge("fx", "out", "out", "in", {}, "Stereo chorus, always in the path (Chorus Gain sets its level)"),
    };
    d.notes = {"the filter envelope reaches the filter only through PolyMod Filter, as in Bristol",
               "WheelMod PW A replaces PolyMod PW A when both are on (Bristol)"};
    return d;
}
