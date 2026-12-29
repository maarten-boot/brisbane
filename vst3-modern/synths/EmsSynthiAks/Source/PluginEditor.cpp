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
    root = bjCacheRoot().getChildFile("bristol-ems-synthi-aks-brighton");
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

AksProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS params d0..d318 map 1:1 onto brightonSAks.c panel
// devices 0..318 (knobs, pins, joystick, monitor switches).
// Trigger (319), memory/MIDI buttons (320..335) and display
// (336) are Brighton-internal and not synced.
} // namespace

AksEditor::AksEditor(AksProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

AksEditor::~AksEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void AksEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - EMS Synthi AKS: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-ems-synthi-aks-log.txt in " +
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
juce::Point<int> AksEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> AksEditor::targetSize() const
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

void AksEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void AksEditor::applyPendingResize(bool now)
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

void AksEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // No keyboard panel on the AKS. The trigger button
    // (device 319, locations 928,850,20,30 in 1000-scale =
    // x 650..664, y 425..440 px) latches in Brighton; make it
    // momentary: mouse-up re-presses it to send KEYOFF.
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

void AksEditor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary trigger: Brighton buttons toggle on press
        // and ignore release, so re-press to switch it off
        // (KEYOFF).
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void AksEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void AksEditor::mouseMove(const juce::MouseEvent& e)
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

void AksEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (int i = 0; i < AksVoice::kDevices; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        float v = processor_.apvts.getRawParameterValue(id)->load();
        auto it = lastSynced_.find(i);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, 0, i, v);
            lastSynced_[i] = v;
        }
    }
    processor_.syncingToGui = false;
}

void AksEditor::timerCallback()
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

// P4.7 presets: memory index i = panel device i = parameter d<i> (the panel's Load, shim bjMemoryLoadViaPanel).
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (int i = 0; i < BJ_MEMORY_ACTIVE; ++i)
    {
        m.push_back({"d" + juce::String(i), 0, i});
    }
    return m;
}

// P4.7 S-V20: the Schematic view's routing, from voice/voices/aks_voice.cpp (parameter ids d0..d314 = Bristol
// devices; pin row r, column c = d(59+16r+c)): every pin is a line, drawn while it is in.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Synthi AKS";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 0.0f, {}, {"pitch", "gate"}, ""),
        block("joy", "JOYSTICK", U::Other, Shape::Box, 0.0f, 2.4f, {}, {"h", "v"}, "Joystick"),
        block("in1", "INPUT 1", U::Other, Shape::Box, 0.0f, 5.0f, {}, {"out"}, "VCA"),
        block("in2", "INPUT 2", U::Other, Shape::Box, 0.0f, 7.2f, {}, {"out"}, "VCA"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 0.0f, 9.4f, {}, {"out"}, "NOISE"),
        block("osc1", "OSC 1", U::Vco, Shape::Triangle, 3.8f, 0.0f, {"pitch", "freq"}, {"out"}, "VCO 1"),
        block("osc2", "OSC 2", U::Vco, Shape::Triangle, 3.8f, 3.0f, {"pitch", "freq"}, {"out"}, "VCO 2"),
        block("osc3", "OSC 3", U::Vco, Shape::Triangle, 3.8f, 6.0f, {"pitch", "freq"}, {"sqr", "tri"}, "VCO 3"),
        block("ring", "RING MOD", U::Mix, Shape::Triangle, 8.0f, 0.0f, {"in 1", "in 2"}, {"out"}, "MOD"),
        block("filter", "FILTER", U::Vcf, Shape::Triangle, 8.0f, 3.0f, {"in", "cv"}, {"out"}, "VCF"),
        block("env", "TRAPEZOID", U::Env, Shape::Env, 8.0f, 6.2f, {"trigger", "in", "decay"}, {"trap", "signal"},
              "ENV"),
        block("rev", "REVERB", U::Effect, Shape::Triangle, 12.2f, 0.6f, {"in", "mix"}, {"out"}, "FX"),
        block("ch1", "CH 1", U::Vca, Shape::Triangle, 16.4f, 0.0f, {"in", "level"}, {"out"}, "VCA"),
        block("ch2", "CH 2", U::Vca, Shape::Triangle, 16.4f, 3.0f, {"in", "level"}, {"out"}, "VCA"),
        block("meter", "METER", U::Other, Shape::Box, 16.4f, 6.2f, {"in"}, {}, "Monitor"),
        block("out", "OUT", U::Other, Shape::Out, 20.6f, 1.9f, {"ch 1", "ch 2"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "osc1", "pitch"),
        edge("keys", "pitch", "osc2", "pitch"),
        edge("keys", "pitch", "osc3", "pitch"),
        edge("keys", "gate", "env", "trigger", {}, "a key starts the trapezoid"),
        onlyWhenOn(edge("ch1", "out", "ch1", "in", {{"d59", '>', 0}}, "Pin Ch1 to Ch1", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "meter", "in", {{"d60", '>', 0}}, "Pin Ch1 to Meter", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "ch2", "in", {{"d61", '>', 0}}, "Pin Ch1 to Ch2", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "env", "in", {{"d62", '>', 0}}, "Pin Ch1 to Envelope", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "ring", "in 1", {{"d63", '>', 0}}, "Pin Ch1 to RingMod1", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "ring", "in 2", {{"d64", '>', 0}}, "Pin Ch1 to RingMod2", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "rev", "in", {{"d65", '>', 0}}, "Pin Ch1 to Reverb", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "filter", "in", {{"d66", '>', 0}}, "Pin Ch1 to Filter", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "osc1", "freq", {{"d67", '>', 0}}, "Pin Ch1 to Osc1", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "osc2", "freq", {{"d68", '>', 0}}, "Pin Ch1 to Osc2", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "osc3", "freq", {{"d69", '>', 0}}, "Pin Ch1 to Osc3", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "env", "decay", {{"d70", '>', 0}}, "Pin Ch1 to Decay", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "rev", "mix", {{"d71", '>', 0}}, "Pin Ch1 to ReverbMix", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "filter", "cv", {{"d72", '>', 0}}, "Pin Ch1 to Filter CV", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "ch1", "level", {{"d73", '>', 0}}, "Pin Ch1 to Ch1 Level", "Pin Ch1")),
        onlyWhenOn(edge("ch1", "out", "ch2", "level", {{"d74", '>', 0}}, "Pin Ch1 to Ch2 Level", "Pin Ch1")),
        onlyWhenOn(edge("ch2", "out", "ch1", "in", {{"d75", '>', 0}}, "Pin Ch2 to Ch1", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "meter", "in", {{"d76", '>', 0}}, "Pin Ch2 to Meter", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "ch2", "in", {{"d77", '>', 0}}, "Pin Ch2 to Ch2", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "env", "in", {{"d78", '>', 0}}, "Pin Ch2 to Envelope", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "ring", "in 1", {{"d79", '>', 0}}, "Pin Ch2 to RingMod1", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "ring", "in 2", {{"d80", '>', 0}}, "Pin Ch2 to RingMod2", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "rev", "in", {{"d81", '>', 0}}, "Pin Ch2 to Reverb", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "filter", "in", {{"d82", '>', 0}}, "Pin Ch2 to Filter", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "osc1", "freq", {{"d83", '>', 0}}, "Pin Ch2 to Osc1", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "osc2", "freq", {{"d84", '>', 0}}, "Pin Ch2 to Osc2", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "osc3", "freq", {{"d85", '>', 0}}, "Pin Ch2 to Osc3", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "env", "decay", {{"d86", '>', 0}}, "Pin Ch2 to Decay", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "rev", "mix", {{"d87", '>', 0}}, "Pin Ch2 to ReverbMix", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "filter", "cv", {{"d88", '>', 0}}, "Pin Ch2 to Filter CV", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "ch1", "level", {{"d89", '>', 0}}, "Pin Ch2 to Ch1 Level", "Pin Ch2")),
        onlyWhenOn(edge("ch2", "out", "ch2", "level", {{"d90", '>', 0}}, "Pin Ch2 to Ch2 Level", "Pin Ch2")),
        onlyWhenOn(edge("osc1", "out", "ch1", "in", {{"d91", '>', 0}}, "Pin Osc1 to Ch1", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "meter", "in", {{"d92", '>', 0}}, "Pin Osc1 to Meter", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "ch2", "in", {{"d93", '>', 0}}, "Pin Osc1 to Ch2", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "env", "in", {{"d94", '>', 0}}, "Pin Osc1 to Envelope", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "ring", "in 1", {{"d95", '>', 0}}, "Pin Osc1 to RingMod1", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "ring", "in 2", {{"d96", '>', 0}}, "Pin Osc1 to RingMod2", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "rev", "in", {{"d97", '>', 0}}, "Pin Osc1 to Reverb", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "filter", "in", {{"d98", '>', 0}}, "Pin Osc1 to Filter", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "osc1", "freq", {{"d99", '>', 0}}, "Pin Osc1 to Osc1", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "osc2", "freq", {{"d100", '>', 0}}, "Pin Osc1 to Osc2", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "osc3", "freq", {{"d101", '>', 0}}, "Pin Osc1 to Osc3", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "env", "decay", {{"d102", '>', 0}}, "Pin Osc1 to Decay", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "rev", "mix", {{"d103", '>', 0}}, "Pin Osc1 to ReverbMix", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "filter", "cv", {{"d104", '>', 0}}, "Pin Osc1 to Filter CV", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "ch1", "level", {{"d105", '>', 0}}, "Pin Osc1 to Ch1 Level", "Pin Osc1")),
        onlyWhenOn(edge("osc1", "out", "ch2", "level", {{"d106", '>', 0}}, "Pin Osc1 to Ch2 Level", "Pin Osc1")),
        onlyWhenOn(edge("osc2", "out", "ch1", "in", {{"d107", '>', 0}}, "Pin Osc2 to Ch1", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "meter", "in", {{"d108", '>', 0}}, "Pin Osc2 to Meter", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "ch2", "in", {{"d109", '>', 0}}, "Pin Osc2 to Ch2", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "env", "in", {{"d110", '>', 0}}, "Pin Osc2 to Envelope", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "ring", "in 1", {{"d111", '>', 0}}, "Pin Osc2 to RingMod1", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "ring", "in 2", {{"d112", '>', 0}}, "Pin Osc2 to RingMod2", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "rev", "in", {{"d113", '>', 0}}, "Pin Osc2 to Reverb", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "filter", "in", {{"d114", '>', 0}}, "Pin Osc2 to Filter", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "osc1", "freq", {{"d115", '>', 0}}, "Pin Osc2 to Osc1", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "osc2", "freq", {{"d116", '>', 0}}, "Pin Osc2 to Osc2", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "osc3", "freq", {{"d117", '>', 0}}, "Pin Osc2 to Osc3", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "env", "decay", {{"d118", '>', 0}}, "Pin Osc2 to Decay", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "rev", "mix", {{"d119", '>', 0}}, "Pin Osc2 to ReverbMix", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "filter", "cv", {{"d120", '>', 0}}, "Pin Osc2 to Filter CV", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "ch1", "level", {{"d121", '>', 0}}, "Pin Osc2 to Ch1 Level", "Pin Osc2")),
        onlyWhenOn(edge("osc2", "out", "ch2", "level", {{"d122", '>', 0}}, "Pin Osc2 to Ch2 Level", "Pin Osc2")),
        onlyWhenOn(edge("osc3", "sqr", "ch1", "in", {{"d123", '>', 0}}, "Pin Osc3 Sqr to Ch1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "meter", "in", {{"d124", '>', 0}}, "Pin Osc3 Sqr to Meter", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "ch2", "in", {{"d125", '>', 0}}, "Pin Osc3 Sqr to Ch2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "env", "in", {{"d126", '>', 0}}, "Pin Osc3 Sqr to Envelope", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "ring", "in 1", {{"d127", '>', 0}}, "Pin Osc3 Sqr to RingMod1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "ring", "in 2", {{"d128", '>', 0}}, "Pin Osc3 Sqr to RingMod2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "rev", "in", {{"d129", '>', 0}}, "Pin Osc3 Sqr to Reverb", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "filter", "in", {{"d130", '>', 0}}, "Pin Osc3 Sqr to Filter", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "osc1", "freq", {{"d131", '>', 0}}, "Pin Osc3 Sqr to Osc1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "osc2", "freq", {{"d132", '>', 0}}, "Pin Osc3 Sqr to Osc2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "osc3", "freq", {{"d133", '>', 0}}, "Pin Osc3 Sqr to Osc3", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "env", "decay", {{"d134", '>', 0}}, "Pin Osc3 Sqr to Decay", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "rev", "mix", {{"d135", '>', 0}}, "Pin Osc3 Sqr to ReverbMix", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "filter", "cv", {{"d136", '>', 0}}, "Pin Osc3 Sqr to Filter CV", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "ch1", "level", {{"d137", '>', 0}}, "Pin Osc3 Sqr to Ch1 Level", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "sqr", "ch2", "level", {{"d138", '>', 0}}, "Pin Osc3 Sqr to Ch2 Level", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ch1", "in", {{"d139", '>', 0}}, "Pin Osc3 Tri to Ch1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "meter", "in", {{"d140", '>', 0}}, "Pin Osc3 Tri to Meter", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ch2", "in", {{"d141", '>', 0}}, "Pin Osc3 Tri to Ch2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "env", "in", {{"d142", '>', 0}}, "Pin Osc3 Tri to Envelope", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ring", "in 1", {{"d143", '>', 0}}, "Pin Osc3 Tri to RingMod1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ring", "in 2", {{"d144", '>', 0}}, "Pin Osc3 Tri to RingMod2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "rev", "in", {{"d145", '>', 0}}, "Pin Osc3 Tri to Reverb", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "filter", "in", {{"d146", '>', 0}}, "Pin Osc3 Tri to Filter", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "osc1", "freq", {{"d147", '>', 0}}, "Pin Osc3 Tri to Osc1", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "osc2", "freq", {{"d148", '>', 0}}, "Pin Osc3 Tri to Osc2", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "osc3", "freq", {{"d149", '>', 0}}, "Pin Osc3 Tri to Osc3", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "env", "decay", {{"d150", '>', 0}}, "Pin Osc3 Tri to Decay", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "rev", "mix", {{"d151", '>', 0}}, "Pin Osc3 Tri to ReverbMix", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "filter", "cv", {{"d152", '>', 0}}, "Pin Osc3 Tri to Filter CV", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ch1", "level", {{"d153", '>', 0}}, "Pin Osc3 Tri to Ch1 Level", "Pin Osc3")),
        onlyWhenOn(edge("osc3", "tri", "ch2", "level", {{"d154", '>', 0}}, "Pin Osc3 Tri to Ch2 Level", "Pin Osc3")),
        onlyWhenOn(edge("noise", "out", "ch1", "in", {{"d155", '>', 0}}, "Pin Noise to Ch1", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "meter", "in", {{"d156", '>', 0}}, "Pin Noise to Meter", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "ch2", "in", {{"d157", '>', 0}}, "Pin Noise to Ch2", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "env", "in", {{"d158", '>', 0}}, "Pin Noise to Envelope", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "ring", "in 1", {{"d159", '>', 0}}, "Pin Noise to RingMod1", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "ring", "in 2", {{"d160", '>', 0}}, "Pin Noise to RingMod2", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "rev", "in", {{"d161", '>', 0}}, "Pin Noise to Reverb", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "filter", "in", {{"d162", '>', 0}}, "Pin Noise to Filter", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "osc1", "freq", {{"d163", '>', 0}}, "Pin Noise to Osc1", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "osc2", "freq", {{"d164", '>', 0}}, "Pin Noise to Osc2", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "osc3", "freq", {{"d165", '>', 0}}, "Pin Noise to Osc3", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "env", "decay", {{"d166", '>', 0}}, "Pin Noise to Decay", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "rev", "mix", {{"d167", '>', 0}}, "Pin Noise to ReverbMix", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "filter", "cv", {{"d168", '>', 0}}, "Pin Noise to Filter CV", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "ch1", "level", {{"d169", '>', 0}}, "Pin Noise to Ch1 Level", "Pin Noise")),
        onlyWhenOn(edge("noise", "out", "ch2", "level", {{"d170", '>', 0}}, "Pin Noise to Ch2 Level", "Pin Noise")),
        onlyWhenOn(edge("in1", "out", "ch1", "in", {{"d171", '>', 0}}, "Pin Input1 to Ch1", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "meter", "in", {{"d172", '>', 0}}, "Pin Input1 to Meter", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "ch2", "in", {{"d173", '>', 0}}, "Pin Input1 to Ch2", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "env", "in", {{"d174", '>', 0}}, "Pin Input1 to Envelope", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "ring", "in 1", {{"d175", '>', 0}}, "Pin Input1 to RingMod1", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "ring", "in 2", {{"d176", '>', 0}}, "Pin Input1 to RingMod2", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "rev", "in", {{"d177", '>', 0}}, "Pin Input1 to Reverb", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "filter", "in", {{"d178", '>', 0}}, "Pin Input1 to Filter", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "osc1", "freq", {{"d179", '>', 0}}, "Pin Input1 to Osc1", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "osc2", "freq", {{"d180", '>', 0}}, "Pin Input1 to Osc2", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "osc3", "freq", {{"d181", '>', 0}}, "Pin Input1 to Osc3", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "env", "decay", {{"d182", '>', 0}}, "Pin Input1 to Decay", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "rev", "mix", {{"d183", '>', 0}}, "Pin Input1 to ReverbMix", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "filter", "cv", {{"d184", '>', 0}}, "Pin Input1 to Filter CV", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "ch1", "level", {{"d185", '>', 0}}, "Pin Input1 to Ch1 Level", "Pin Input1")),
        onlyWhenOn(edge("in1", "out", "ch2", "level", {{"d186", '>', 0}}, "Pin Input1 to Ch2 Level", "Pin Input1")),
        onlyWhenOn(edge("in2", "out", "ch1", "in", {{"d187", '>', 0}}, "Pin Input2 to Ch1", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "meter", "in", {{"d188", '>', 0}}, "Pin Input2 to Meter", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "ch2", "in", {{"d189", '>', 0}}, "Pin Input2 to Ch2", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "env", "in", {{"d190", '>', 0}}, "Pin Input2 to Envelope", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "ring", "in 1", {{"d191", '>', 0}}, "Pin Input2 to RingMod1", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "ring", "in 2", {{"d192", '>', 0}}, "Pin Input2 to RingMod2", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "rev", "in", {{"d193", '>', 0}}, "Pin Input2 to Reverb", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "filter", "in", {{"d194", '>', 0}}, "Pin Input2 to Filter", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "osc1", "freq", {{"d195", '>', 0}}, "Pin Input2 to Osc1", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "osc2", "freq", {{"d196", '>', 0}}, "Pin Input2 to Osc2", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "osc3", "freq", {{"d197", '>', 0}}, "Pin Input2 to Osc3", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "env", "decay", {{"d198", '>', 0}}, "Pin Input2 to Decay", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "rev", "mix", {{"d199", '>', 0}}, "Pin Input2 to ReverbMix", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "filter", "cv", {{"d200", '>', 0}}, "Pin Input2 to Filter CV", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "ch1", "level", {{"d201", '>', 0}}, "Pin Input2 to Ch1 Level", "Pin Input2")),
        onlyWhenOn(edge("in2", "out", "ch2", "level", {{"d202", '>', 0}}, "Pin Input2 to Ch2 Level", "Pin Input2")),
        onlyWhenOn(edge("filter", "out", "ch1", "in", {{"d203", '>', 0}}, "Pin Filter to Ch1", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "meter", "in", {{"d204", '>', 0}}, "Pin Filter to Meter", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "ch2", "in", {{"d205", '>', 0}}, "Pin Filter to Ch2", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "env", "in", {{"d206", '>', 0}}, "Pin Filter to Envelope", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "ring", "in 1", {{"d207", '>', 0}}, "Pin Filter to RingMod1", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "ring", "in 2", {{"d208", '>', 0}}, "Pin Filter to RingMod2", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "rev", "in", {{"d209", '>', 0}}, "Pin Filter to Reverb", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "filter", "in", {{"d210", '>', 0}}, "Pin Filter to Filter", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "osc1", "freq", {{"d211", '>', 0}}, "Pin Filter to Osc1", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "osc2", "freq", {{"d212", '>', 0}}, "Pin Filter to Osc2", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "osc3", "freq", {{"d213", '>', 0}}, "Pin Filter to Osc3", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "env", "decay", {{"d214", '>', 0}}, "Pin Filter to Decay", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "rev", "mix", {{"d215", '>', 0}}, "Pin Filter to ReverbMix", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "filter", "cv", {{"d216", '>', 0}}, "Pin Filter to Filter CV", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "ch1", "level", {{"d217", '>', 0}}, "Pin Filter to Ch1 Level", "Pin Filter")),
        onlyWhenOn(edge("filter", "out", "ch2", "level", {{"d218", '>', 0}}, "Pin Filter to Ch2 Level", "Pin Filter")),
        onlyWhenOn(edge("env", "trap", "ch1", "in", {{"d219", '>', 0}}, "Pin Trapezoid to Ch1", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "meter", "in", {{"d220", '>', 0}}, "Pin Trapezoid to Meter", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "ch2", "in", {{"d221", '>', 0}}, "Pin Trapezoid to Ch2", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "env", "in", {{"d222", '>', 0}}, "Pin Trapezoid to Envelope", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "ring", "in 1", {{"d223", '>', 0}}, "Pin Trapezoid to RingMod1", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "ring", "in 2", {{"d224", '>', 0}}, "Pin Trapezoid to RingMod2", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "rev", "in", {{"d225", '>', 0}}, "Pin Trapezoid to Reverb", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "filter", "in", {{"d226", '>', 0}}, "Pin Trapezoid to Filter", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "osc1", "freq", {{"d227", '>', 0}}, "Pin Trapezoid to Osc1", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "osc2", "freq", {{"d228", '>', 0}}, "Pin Trapezoid to Osc2", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "osc3", "freq", {{"d229", '>', 0}}, "Pin Trapezoid to Osc3", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "trap", "env", "decay", {{"d230", '>', 0}}, "Pin Trapezoid to Decay", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "rev", "mix", {{"d231", '>', 0}}, "Pin Trapezoid to ReverbMix", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "filter", "cv", {{"d232", '>', 0}}, "Pin Trapezoid to Filter CV", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "ch1", "level", {{"d233", '>', 0}}, "Pin Trapezoid to Ch1 Level", "Pin Trapezoid")),
        onlyWhenOn(
            edge("env", "trap", "ch2", "level", {{"d234", '>', 0}}, "Pin Trapezoid to Ch2 Level", "Pin Trapezoid")),
        onlyWhenOn(edge("env", "signal", "ch1", "in", {{"d235", '>', 0}}, "Pin Envelope to Ch1", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "meter", "in", {{"d236", '>', 0}}, "Pin Envelope to Meter", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "ch2", "in", {{"d237", '>', 0}}, "Pin Envelope to Ch2", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "env", "in", {{"d238", '>', 0}}, "Pin Envelope to Envelope", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "ring", "in 1", {{"d239", '>', 0}}, "Pin Envelope to RingMod1", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "ring", "in 2", {{"d240", '>', 0}}, "Pin Envelope to RingMod2", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "rev", "in", {{"d241", '>', 0}}, "Pin Envelope to Reverb", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "filter", "in", {{"d242", '>', 0}}, "Pin Envelope to Filter", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "osc1", "freq", {{"d243", '>', 0}}, "Pin Envelope to Osc1", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "osc2", "freq", {{"d244", '>', 0}}, "Pin Envelope to Osc2", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "osc3", "freq", {{"d245", '>', 0}}, "Pin Envelope to Osc3", "Pin Envelope")),
        onlyWhenOn(edge("env", "signal", "env", "decay", {{"d246", '>', 0}}, "Pin Envelope to Decay", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "rev", "mix", {{"d247", '>', 0}}, "Pin Envelope to ReverbMix", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "filter", "cv", {{"d248", '>', 0}}, "Pin Envelope to Filter CV", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "ch1", "level", {{"d249", '>', 0}}, "Pin Envelope to Ch1 Level", "Pin Envelope")),
        onlyWhenOn(
            edge("env", "signal", "ch2", "level", {{"d250", '>', 0}}, "Pin Envelope to Ch2 Level", "Pin Envelope")),
        onlyWhenOn(edge("ring", "out", "ch1", "in", {{"d251", '>', 0}}, "Pin RingMod to Ch1", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "meter", "in", {{"d252", '>', 0}}, "Pin RingMod to Meter", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "ch2", "in", {{"d253", '>', 0}}, "Pin RingMod to Ch2", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "env", "in", {{"d254", '>', 0}}, "Pin RingMod to Envelope", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "ring", "in 1", {{"d255", '>', 0}}, "Pin RingMod to RingMod1", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "ring", "in 2", {{"d256", '>', 0}}, "Pin RingMod to RingMod2", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "rev", "in", {{"d257", '>', 0}}, "Pin RingMod to Reverb", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "filter", "in", {{"d258", '>', 0}}, "Pin RingMod to Filter", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "osc1", "freq", {{"d259", '>', 0}}, "Pin RingMod to Osc1", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "osc2", "freq", {{"d260", '>', 0}}, "Pin RingMod to Osc2", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "osc3", "freq", {{"d261", '>', 0}}, "Pin RingMod to Osc3", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "env", "decay", {{"d262", '>', 0}}, "Pin RingMod to Decay", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "rev", "mix", {{"d263", '>', 0}}, "Pin RingMod to ReverbMix", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "filter", "cv", {{"d264", '>', 0}}, "Pin RingMod to Filter CV", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "ch1", "level", {{"d265", '>', 0}}, "Pin RingMod to Ch1 Level", "Pin RingMod")),
        onlyWhenOn(edge("ring", "out", "ch2", "level", {{"d266", '>', 0}}, "Pin RingMod to Ch2 Level", "Pin RingMod")),
        onlyWhenOn(edge("rev", "out", "ch1", "in", {{"d267", '>', 0}}, "Pin Reverb to Ch1", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "meter", "in", {{"d268", '>', 0}}, "Pin Reverb to Meter", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "ch2", "in", {{"d269", '>', 0}}, "Pin Reverb to Ch2", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "env", "in", {{"d270", '>', 0}}, "Pin Reverb to Envelope", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "ring", "in 1", {{"d271", '>', 0}}, "Pin Reverb to RingMod1", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "ring", "in 2", {{"d272", '>', 0}}, "Pin Reverb to RingMod2", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "rev", "in", {{"d273", '>', 0}}, "Pin Reverb to Reverb", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "filter", "in", {{"d274", '>', 0}}, "Pin Reverb to Filter", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "osc1", "freq", {{"d275", '>', 0}}, "Pin Reverb to Osc1", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "osc2", "freq", {{"d276", '>', 0}}, "Pin Reverb to Osc2", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "osc3", "freq", {{"d277", '>', 0}}, "Pin Reverb to Osc3", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "env", "decay", {{"d278", '>', 0}}, "Pin Reverb to Decay", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "rev", "mix", {{"d279", '>', 0}}, "Pin Reverb to ReverbMix", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "filter", "cv", {{"d280", '>', 0}}, "Pin Reverb to Filter CV", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "ch1", "level", {{"d281", '>', 0}}, "Pin Reverb to Ch1 Level", "Pin Reverb")),
        onlyWhenOn(edge("rev", "out", "ch2", "level", {{"d282", '>', 0}}, "Pin Reverb to Ch2 Level", "Pin Reverb")),
        onlyWhenOn(edge("joy", "h", "ch1", "in", {{"d283", '>', 0}}, "Pin Joy H to Ch1", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "meter", "in", {{"d284", '>', 0}}, "Pin Joy H to Meter", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "ch2", "in", {{"d285", '>', 0}}, "Pin Joy H to Ch2", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "env", "in", {{"d286", '>', 0}}, "Pin Joy H to Envelope", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "ring", "in 1", {{"d287", '>', 0}}, "Pin Joy H to RingMod1", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "ring", "in 2", {{"d288", '>', 0}}, "Pin Joy H to RingMod2", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "rev", "in", {{"d289", '>', 0}}, "Pin Joy H to Reverb", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "filter", "in", {{"d290", '>', 0}}, "Pin Joy H to Filter", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "osc1", "freq", {{"d291", '>', 0}}, "Pin Joy H to Osc1", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "osc2", "freq", {{"d292", '>', 0}}, "Pin Joy H to Osc2", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "osc3", "freq", {{"d293", '>', 0}}, "Pin Joy H to Osc3", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "env", "decay", {{"d294", '>', 0}}, "Pin Joy H to Decay", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "rev", "mix", {{"d295", '>', 0}}, "Pin Joy H to ReverbMix", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "filter", "cv", {{"d296", '>', 0}}, "Pin Joy H to Filter CV", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "ch1", "level", {{"d297", '>', 0}}, "Pin Joy H to Ch1 Level", "Pin Joy")),
        onlyWhenOn(edge("joy", "h", "ch2", "level", {{"d298", '>', 0}}, "Pin Joy H to Ch2 Level", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ch1", "in", {{"d299", '>', 0}}, "Pin Joy V to Ch1", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "meter", "in", {{"d300", '>', 0}}, "Pin Joy V to Meter", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ch2", "in", {{"d301", '>', 0}}, "Pin Joy V to Ch2", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "env", "in", {{"d302", '>', 0}}, "Pin Joy V to Envelope", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ring", "in 1", {{"d303", '>', 0}}, "Pin Joy V to RingMod1", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ring", "in 2", {{"d304", '>', 0}}, "Pin Joy V to RingMod2", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "rev", "in", {{"d305", '>', 0}}, "Pin Joy V to Reverb", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "filter", "in", {{"d306", '>', 0}}, "Pin Joy V to Filter", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "osc1", "freq", {{"d307", '>', 0}}, "Pin Joy V to Osc1", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "osc2", "freq", {{"d308", '>', 0}}, "Pin Joy V to Osc2", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "osc3", "freq", {{"d309", '>', 0}}, "Pin Joy V to Osc3", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "env", "decay", {{"d310", '>', 0}}, "Pin Joy V to Decay", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "rev", "mix", {{"d311", '>', 0}}, "Pin Joy V to ReverbMix", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "filter", "cv", {{"d312", '>', 0}}, "Pin Joy V to Filter CV", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ch1", "level", {{"d313", '>', 0}}, "Pin Joy V to Ch1 Level", "Pin Joy")),
        onlyWhenOn(edge("joy", "v", "ch2", "level", {{"d314", '>', 0}}, "Pin Joy V to Ch2 Level", "Pin Joy")),
        edge("ch1", "out", "out", "ch 1", {{"d35", '>', 0}}, "Channel 1 Level (Pan, Output Filter 1)"),
        edge("ch2", "out", "out", "ch 2", {{"d38", '>', 0}}, "Channel 2 Level (Pan, Output Filter 2)"),
    };
    d.notes = {
        "only the pins that are in are drawn: the pin matrix (rows = sources, columns = destinations) is the patch",
        "a click on a line opens that source's pin row"};
    return d;
}
