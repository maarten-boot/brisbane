/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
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
    root = bjCacheRoot().getChildFile("bristol-bassmaker-brighton");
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

BassMakerProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton device mapping is generated in
// syncParamsToGui(): devices 0..511 = 4 step pages
// (panel = dev/128, index = dev%128), 512..531 = Mods
// panel controls (panel 4, index = dev-512). Skipped:
// step button/pads (dispatch would cycle trigger mode),
// page-select buttons (GUI-only visible page; syncing
// would flip pages). Step LED (mode colour) is synced.
} // namespace

BassMakerEditor::BassMakerEditor(BassMakerProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

BassMakerEditor::~BassMakerEditor()
{
    stopTimer();
    // No panic on editor close: the sequencer keeps
    // playing in the host (its purpose); Stop/CC120 stop it.
    bjDestroy(brightonWin_); // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void BassMakerEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Korg BassMaker: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-bassmaker-log.txt in " +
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
juce::Point<int> BassMakerEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> BassMakerEditor::targetSize() const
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

void BassMakerEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void BassMakerEditor::applyPendingResize(bool now)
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

void BassMakerEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    pressWasKeyboard_ = false; // no keyboard panel
    int button = e.mods.isRightButtonDown() ? 3 : e.mods.isMiddleButtonDown() ? 2 : 1;
    bjMouse(brightonWin_, 0, pt.x, pt.y, button);
    repaint();
}

void BassMakerEditor::mouseUp(const juce::MouseEvent& e)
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
        // to switch it off (KEYOFF). Without this a clicked
        // key drones forever.
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void BassMakerEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void BassMakerEditor::mouseMove(const juce::MouseEvent& e)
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

void BassMakerEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (int dev = 0; dev < 532; ++dev)
    {
        if (dev < 512 && (dev % 8 == 5 || dev % 8 == 6 || dev % 8 == 7))
        {
            continue; // button/pads: see mapping note above
        }
        if (dev >= 522 && dev <= 525)
        {
            continue; // page select: GUI-only
        }
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", dev);
        float v = processor_.apvts.getRawParameterValue(id)->load();
        auto it = lastSynced_.find(id);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            const int panel = dev < 512 ? dev / 128 : 4;
            const int index = dev < 512 ? dev % 128 : dev - 512;
            bjSetDevicePanel(brightonWin_, panel, index, v);
            lastSynced_[id] = v;
        }
    }
    processor_.syncingToGui = false;
}

void BassMakerEditor::timerCallback()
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
    // Step LED animation: current step LED blue (4),
    // previous restored to its trigger-mode colour.
    // syncingToGui suppresses the bmCallLed note sends
    // and mem.param diffs this dispatch causes.
    {
        const int pg = processor_.currentPage();
        const int st = processor_.currentStep();
        if (pg != lastLedPage_ || st != lastLedStep_)
        {
            processor_.syncingToGui = true;
            if (lastLedPage_ >= 0 && lastLedStep_ >= 0)
            {
                char id[8];
                std::snprintf(id, sizeof(id), "d%d", lastLedPage_ * 128 + lastLedStep_ * 8 + 4);
                bjSetDevicePanel(brightonWin_, lastLedPage_, lastLedStep_ * 8 + 4,
                                 processor_.apvts.getRawParameterValue(id)->load());
            }
            if (pg >= 0 && st >= 0)
            {
                bjSetDevicePanel(brightonWin_, pg, st * 8 + 4, 4.0f);
            }
            processor_.syncingToGui = false;
            lastLedPage_ = pg;
            lastLedStep_ = st;
        }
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


// P4.7 S-V20: schematic (PluginProcessor.cpp step logic, bassmaker_voice.cpp); devices d0..d532
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "BassMaker";
    d.blocks = {
        block("keys", "MIDI IN", U::Other, Shape::Keys, 0.0f, 9.8f, {}, {"note"}, "VCO"),
        block("pageA", "PAGE A", U::Other, Shape::Box, 0.0f, 0.0f, {}, {"steps"}, "Page A"),
        block("pageB", "PAGE B", U::Other, Shape::Box, 0.0f, 2.4f, {}, {"steps"}, "Page B"),
        block("pageC", "PAGE C", U::Other, Shape::Box, 0.0f, 4.8f, {}, {"steps"}, "Page C"),
        block("pageD", "PAGE D", U::Other, Shape::Box, 0.0f, 7.2f, {}, {"steps"}, "Page D"),
        block("seq", "SEQUENCER", U::Other, Shape::Box, 3.6f, 3.2f, {"a", "b", "c", "d", "transpose"},
              {"note", "gate", "vel", "cont"}, "General"),
        block("midi", "MIDI OUT", U::Other, Shape::Box, 8.0f, 7.6f, {"note", "cont"}, {}, "Cont"),
        block("vco", "VCO", U::Vco, Shape::Triangle, 8.0f, 0.0f, {"note", "tune", "glide"}, {"out"}, "VCO"),
        block("env", "ENV", U::Env, Shape::Env, 8.0f, 3.4f, {"gate"}, {"out"}, ""),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 11.6f, 0.6f, {"in", "env", "vel", "cont"}, {"out"}, ""),
        block("vca", "VCA", U::Vca, Shape::Triangle, 15.0f, 0.8f, {"in", "env"}, {"out"}, ""),
        block("out", "OUT", U::Other, Shape::Out, 18.4f, 1.2f, {"in"}, {}, ""),
    };
    d.blocks.back().output = true;
    for (auto& b : d.blocks)
    {
        if (b.id == "midi")
        {
            b.output = true; // MIDI OUT drives another synth
        }
    }
    d.edges = {
        edge("pageA", "steps", "seq", "a", {{"d518", '>', 0.5}}, "Page A Active"),
        edge("pageB", "steps", "seq", "b", {{"d519", '>', 0.5}}, "Page B Active"),
        edge("pageC", "steps", "seq", "c", {{"d520", '>', 0.5}}, "Page C Active"),
        edge("pageD", "steps", "seq", "d", {{"d521", '>', 0.5}}, "Page D Active"),
        edge("keys", "note", "seq", "transpose", {}, "a MIDI note transposes the pattern (36 = as written)"),
        edge("seq", "note", "vco", "note"),
        edge("seq", "gate", "env", "gate", {}, "Duty sets the gate length; step Mode: note, tie, rest, sustain"),
        edge("seq", "note", "midi", "note", {}, "the sequence goes out on the First MIDI channel"),
        edge("seq", "vel", "vcf", "vel", {}, "step Velocity accents the filter envelope"),
        edge("seq", "cont", "vcf", "cont", {{"d527", '>', -0.5}}, "Cont Type CC: also opens the filter", "Cont"),
        edge("seq", "cont", "vcf", "cont", {{"d527", '=', -5}}, "Cont Type Operator: filter cutoff", "Cont"),
        edge("seq", "cont", "vco", "tune", {{"d527", '=', -2}}, "Cont Type Tune (+/-1 semitone)", "Cont"),
        edge("seq", "cont", "vco", "glide", {{"d527", '=', -3}}, "Cont Type Glide", "Cont"),
        edge("seq", "cont", "midi", "cont", {{"d527", '>', -0.5}}, "Cont Type CC: controller Cont CC/Channel", "Cont"),
        edge("seq", "cont", "midi", "cont", {{"d527", '=', -4}}, "Cont Type Mod (mod wheel, also on the filter)",
             "Cont"),
        edge("seq", "cont", "midi", "note", {{"d527", '=', -1}},
             "Cont Type Note: second note on channel Cont CC/Channel", "Cont"),
        edge("vco", "out", "vcf", "in"),
        edge("env", "out", "vcf", "env"),
        edge("env", "out", "vca", "env"),
        edge("vcf", "out", "vca", "in"),
        edge("vca", "out", "out", "in"),
    };
    d.notes = {
        "4 pages x 16 steps; Direction sets the order of the active pages; Speed = step time",
        "the bass voice is a fixed patch (saw + square + sub, lowpass, envelopes): the panel has no synth knobs"};
    return d;
}
