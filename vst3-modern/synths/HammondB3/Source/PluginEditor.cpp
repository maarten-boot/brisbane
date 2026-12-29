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
    root = bjCacheRoot().getChildFile("bristol-hammond-b3-brighton");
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

HammondB3Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton Hammond B3 panel device index
// (brightonHammondB3.c: HammondB3 panel 0 devices 0..34 =
// memory 0..34, Opts panel 1 devices 0..39 = memory 35..74,
// volume panel 2 device 0 = memory 75, leslie panel 3
// device 0 = memory 76; leslie device 1 is the GUI view
// switch and Memory/keyboard devices are not synced.)
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},   {"d1", 0, 1, 1.0f},   {"d2", 0, 2, 1.0f},   {"d3", 0, 3, 1.0f},   {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},   {"d6", 0, 6, 1.0f},   {"d7", 0, 7, 1.0f},   {"d8", 0, 8, 1.0f},   {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f}, {"d11", 0, 11, 1.0f}, {"d12", 0, 12, 1.0f}, {"d13", 0, 13, 1.0f}, {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f}, {"d16", 0, 16, 1.0f}, {"d17", 0, 17, 1.0f}, {"d18", 0, 18, 1.0f}, {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f}, {"d21", 0, 21, 1.0f}, {"d22", 0, 22, 1.0f}, {"d23", 0, 23, 1.0f}, {"d24", 0, 24, 1.0f},
    {"d25", 0, 25, 1.0f}, {"d26", 0, 26, 1.0f}, {"d27", 0, 27, 1.0f}, {"d28", 0, 28, 1.0f}, {"d29", 0, 29, 1.0f},
    {"d30", 0, 30, 1.0f}, {"d31", 0, 31, 1.0f}, {"d32", 0, 32, 1.0f}, {"d33", 0, 33, 1.0f}, {"d34", 0, 34, 1.0f},
    {"d35", 1, 0, 1.0f},  {"d36", 1, 1, 1.0f},  {"d37", 1, 2, 1.0f},  {"d38", 1, 3, 1.0f},  {"d39", 1, 4, 1.0f},
    {"d40", 1, 5, 1.0f},  {"d41", 1, 6, 1.0f},  {"d42", 1, 7, 1.0f},  {"d43", 1, 8, 1.0f},  {"d44", 1, 9, 1.0f},
    {"d45", 1, 10, 1.0f}, {"d46", 1, 11, 1.0f}, {"d47", 1, 12, 1.0f}, {"d48", 1, 13, 1.0f}, {"d49", 1, 14, 1.0f},
    {"d50", 1, 15, 1.0f}, {"d51", 1, 16, 1.0f}, {"d52", 1, 17, 1.0f}, {"d53", 1, 18, 1.0f}, {"d54", 1, 19, 1.0f},
    {"d55", 1, 20, 1.0f}, {"d56", 1, 21, 1.0f}, {"d57", 1, 22, 1.0f}, {"d58", 1, 23, 1.0f}, {"d59", 1, 24, 1.0f},
    {"d60", 1, 25, 1.0f}, {"d61", 1, 26, 1.0f}, {"d62", 1, 27, 1.0f}, {"d63", 1, 28, 1.0f}, {"d64", 1, 29, 1.0f},
    {"d65", 1, 30, 1.0f}, {"d66", 1, 31, 1.0f}, {"d67", 1, 32, 1.0f}, {"d68", 1, 33, 1.0f}, {"d69", 1, 34, 1.0f},
    {"d70", 1, 35, 1.0f}, {"d71", 1, 36, 1.0f}, {"d72", 1, 37, 1.0f}, {"d73", 1, 38, 1.0f}, {"d74", 1, 39, 1.0f},
    {"d75", 2, 0, 1.0f},  {"d76", 3, 0, 1.0f},
};
} // namespace

HammondB3Editor::HammondB3Editor(HammondB3Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

HammondB3Editor::~HammondB3Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void HammondB3Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Hammond B3: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-hammond-b3-log.txt in " +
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
juce::Point<int> HammondB3Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> HammondB3Editor::targetSize() const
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

void HammondB3Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void HammondB3Editor::applyPendingResize(bool now)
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

void HammondB3Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panels in 765x400 pixels: upper x54..725
    // y143..227, lower x57..722 y236..320, pedalboard
    // x199..581 y329..396. First 12 keys of each manual
    // (x<165) are preset keys, not notes: exclude them.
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

void HammondB3Editor::mouseUp(const juce::MouseEvent& e)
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
        // to switch it off (no droning stuck notes).
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void HammondB3Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void HammondB3Editor::mouseMove(const juce::MouseEvent& e)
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

void HammondB3Editor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    processor_.syncingToGui = true;
    for (const auto& s : kDeviceSync)
    {
        float v = processor_.apvts.getRawParameterValue(s.param)->load();
        const juce::String key = juce::String(s.param) + "@" + juce::String(s.panel);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevicePanel(brightonWin_, s.panel, s.device, s.scale < 0.0f ? (v > 0.5f ? 0.0f : 1.0f) : v * s.scale);
            lastSynced_[key] = v;
        }
    }
    processor_.syncingToGui = false;
}

void HammondB3Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/hammond_b3_voice.cpp (parameter ids d0..d76 =
// Bristol devices): per manual tonewheels and drawbars, upper percussion, pedal bass; vibrato, reverb, Leslie shared.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Hammond B3";
    d.blocks = {
        block("u_keys", "UPPER KEYS", U::Other, Shape::Keys, 0.0f, 3.0f, {}, {"note", "gate"}, "", "Upper"),
        block("u_wheels", "TONEWHEELS", U::Vco, Shape::Triangle, 3.2f, 0.6f, {"note"},
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, "Drawbars", "Upper"),
        block("u_bars", "DRAWBARS", U::Mix, Shape::Triangle, 7.2f, 0.6f,
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, {"out"}, "Drawbars", "Upper"),
        block("l_keys", "LOWER KEYS", U::Other, Shape::Keys, 0.0f, 3.0f, {}, {"note", "pedal"}, "", "Lower"),
        block("l_wheels", "TONEWHEELS", U::Vco, Shape::Triangle, 3.2f, 0.6f, {"note"},
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, "Drawbars", "Lower"),
        block("l_bars", "DRAWBARS", U::Mix, Shape::Triangle, 7.2f, 0.6f,
              {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}, {"out"}, "Drawbars", "Lower"),
        block("penv", "PERC ENV", U::Env, Shape::Env, 3.2f, 9.6f, {"gate"}, {"out"}, "Perc", "Upper"),
        block("perc", "PERC", U::Vca, Shape::Triangle, 7.2f, 9.0f, {"4'", "2 2/3'", "env"}, {"out"}, "Perc", "Upper"),
        block("pgen", "PEDAL GEN", U::Vco, Shape::Triangle, 3.2f, 9.0f, {"note"}, {"16'", "8'"}, "Bass Drawbars",
              "Lower"),
        block("pbars", "BASS DRAWBARS", U::Mix, Shape::Triangle, 7.2f, 9.0f, {"16'", "8'"}, {"out"}, "Bass Drawbars",
              "Lower"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 11.2f, 1.6f, {"upper", "lower", "pedal"}, {"out"}, "General"),
        block("vibra", "VIBRA CHORUS", U::Effect, Shape::Triangle, 14.4f, 0.0f, {"in"}, {"out"}, "FX"),
        block("sum", "SUM", U::Mix, Shape::Triangle, 17.6f, 2.0f, {"vibra", "dry", "perc"}, {"out"}, "General"),
        block("rev", "REVERB", U::Effect, Shape::Triangle, 20.8f, 0.6f, {"in"}, {"out"}, "FX"),
        block("leslie", "LESLIE", U::Effect, Shape::Triangle, 24.0f, 2.0f, {"in", "dry"}, {"out"}, "FX"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 27.2f, 2.0f, {"in"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 30.4f, 2.5f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    for (auto& b : d.blocks) // generators a little wider: room for the title between note and the 9 footages
    {
        if (b.id == "u_wheels" || b.id == "l_wheels" || b.id == "pgen")
        {
            b.w = 2.8f;
        }
    }
    d.edges = {
        edge("u_keys", "note", "u_wheels", "note", {}, "upper manual (MIDI channel 1)"),
        edge("u_wheels", "16'", "u_bars", "16'", {{"d9", '>', 0}}, "Upper Drawbar 16"),
        edge("u_wheels", "5 1/3'", "u_bars", "5 1/3'", {{"d10", '>', 0}}, "Upper Drawbar 5 1/3"),
        edge("u_wheels", "8'", "u_bars", "8'", {{"d11", '>', 0}}, "Upper Drawbar 8"),
        edge("u_wheels", "4'", "u_bars", "4'", {{"d12", '>', 0}}, "Upper Drawbar 4"),
        edge("u_wheels", "2 2/3'", "u_bars", "2 2/3'", {{"d13", '>', 0}}, "Upper Drawbar 2 2/3"),
        edge("u_wheels", "2'", "u_bars", "2'", {{"d14", '>', 0}}, "Upper Drawbar 2"),
        edge("u_wheels", "1 3/5'", "u_bars", "1 3/5'", {{"d15", '>', 0}}, "Upper Drawbar 1 3/5"),
        edge("u_wheels", "1 1/3'", "u_bars", "1 1/3'", {{"d16", '>', 0}}, "Upper Drawbar 1 1/3"),
        edge("u_wheels", "1'", "u_bars", "1'", {{"d17", '>', 0}}, "Upper Drawbar 1"),
        edge("u_bars", "out", "mix", "upper"),
        edge("l_keys", "note", "l_wheels", "note", {}, "lower manual (MIDI channel 2) C2 and up"),
        edge("l_wheels", "16'", "l_bars", "16'", {{"d0", '>', 0}}, "Lower Drawbar 16"),
        edge("l_wheels", "5 1/3'", "l_bars", "5 1/3'", {{"d1", '>', 0}}, "Lower Drawbar 5 1/3"),
        edge("l_wheels", "8'", "l_bars", "8'", {{"d2", '>', 0}}, "Lower Drawbar 8"),
        edge("l_wheels", "4'", "l_bars", "4'", {{"d3", '>', 0}}, "Lower Drawbar 4"),
        edge("l_wheels", "2 2/3'", "l_bars", "2 2/3'", {{"d4", '>', 0}}, "Lower Drawbar 2 2/3"),
        edge("l_wheels", "2'", "l_bars", "2'", {{"d5", '>', 0}}, "Lower Drawbar 2"),
        edge("l_wheels", "1 3/5'", "l_bars", "1 3/5'", {{"d6", '>', 0}}, "Lower Drawbar 1 3/5"),
        edge("l_wheels", "1 1/3'", "l_bars", "1 1/3'", {{"d7", '>', 0}}, "Lower Drawbar 1 1/3"),
        edge("l_wheels", "1'", "l_bars", "1'", {{"d8", '>', 0}}, "Lower Drawbar 1"),
        edge("l_bars", "out", "mix", "lower"),
        edge("u_keys", "gate", "penv", "gate", {}, "first key after all keys up (single trigger)", "Perc"),
        edge("u_wheels", "4'", "perc", "4'", {{"d22", '=', 1}}, "Perc 4", "Perc"),
        edge("u_wheels", "2 2/3'", "perc", "2 2/3'", {{"d23", '=', 1}}, "Perc 2 2/3", "Perc"),
        edge("penv", "out", "perc", "env", {}, "Perc Slow (decay), Perc Soft (attack)", "Perc"),
        edge("perc", "out", "sum", "perc", {}, "the percussion skips the vibrato", "Perc"),
        edge("l_keys", "pedal", "pgen", "note", {}, "lower manual below C2: the pedal bass", "Bass Drawbars"),
        edge("pgen", "16'", "pbars", "16'", {{"d26", '>', 0}}, "Bass Drawbar 16"),
        edge("pgen", "8'", "pbars", "8'", {{"d27", '>', 0}}, "Bass Drawbar 8"),
        edge("pbars", "out", "mix", "pedal"),
        edge("mix", "out", "vibra", "in", {{"d20", '!', 3}}, "VibraChorus V1..V3 / C1..C3 (3 = off)", "FX"),
        edge("vibra", "out", "sum", "vibra"),
        edge("mix", "out", "sum", "dry", {{"d20", '=', 3}}, "VibraChorus off", "FX"),
        edge("sum", "out", "rev", "in", {{"d19", '=', 1}}, "Reverb on (Reverb Wet)", "FX"),
        edge("rev", "out", "leslie", "in"),
        edge("sum", "out", "leslie", "dry", {{"d19", '=', 0}}, "Reverb off: dry", "FX"),
        edge("leslie", "out", "vol", "in", {}, "Leslie on rotates (Fast/Slow, Break); off passes through"),
        edge("vol", "out", "out", "in", {{"d75", '>', 0}}, "Master Volume (x expression pedal)"),
    };
    d.notes = {
        "the layer buttons show the Upper or Lower manual; Bright, Preacher, Compression and Click shape the tone",
        "the lower manual below C2 plays the pedal bass"};
    return d;
}
