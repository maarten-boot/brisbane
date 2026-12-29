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
    root = bjCacheRoot().getChildFile("bristol-vox-continental-300-brighton");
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

VoxM2Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton VoxM2 panel device:
//  Drawbars panel 0 devices 0..18 = d0..18, withdrawn
//  dummies 34..36 = d34..36 (kept in mem.param for saves);
//  Mods panel 1 devices 0..2 = d19..21 (device 3 is the
//  panel-switch rocker, GUI only, not synced);
//  Variables panel 4 devices 0..10 = d23..33.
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
    {"d15", 0, 15, 1.0f}, {"d16", 0, 16, 1.0f}, {"d17", 0, 17, 1.0f}, {"d18", 0, 18, 1.0f}, {"d34", 0, 34, 1.0f},
    {"d35", 0, 35, 1.0f}, {"d36", 0, 36, 1.0f}, {"d19", 1, 0, 1.0f},  {"d20", 1, 1, 1.0f},  {"d21", 1, 2, 1.0f},
    {"d23", 4, 0, 1.0f},  {"d24", 4, 1, 1.0f},  {"d25", 4, 2, 1.0f},  {"d26", 4, 3, 1.0f},  {"d27", 4, 4, 1.0f},
    {"d28", 4, 5, 1.0f},  {"d29", 4, 6, 1.0f},  {"d30", 4, 7, 1.0f},  {"d31", 4, 8, 1.0f},  {"d32", 4, 9, 1.0f},
    {"d33", 4, 10, 1.0f},
};
} // namespace

VoxM2Editor::VoxM2Editor(VoxM2Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

VoxM2Editor::~VoxM2Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void VoxM2Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Vox Continental 300: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-vox-continental-300-log.txt in " +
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
juce::Point<int> VoxM2Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> VoxM2Editor::targetSize() const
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

void VoxM2Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void VoxM2Editor::applyPendingResize(bool now)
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

void VoxM2Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard/pedal panels in 520x310 pixels (1000-scale
    // geometry from voxM2App): upper keyboard (224,386,
    // 730,210) -> x 116..496, y 120..185; lower keyboard
    // (55,612,710,210) -> x 28..398, y 190..255; pedalboard
    // (250,850,500,150) -> x 130..390, y 264..310.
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

void VoxM2Editor::mouseUp(const juce::MouseEvent& e)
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

void VoxM2Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void VoxM2Editor::mouseMove(const juce::MouseEvent& e)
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

void VoxM2Editor::syncParamsToGui()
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

void VoxM2Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/vox_voice.cpp (parameter ids d0..d36 = Bristol
// devices): per manual tone generator, drawbars, flute and reed; lower bass; upper percussion; vibrato shared.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Vox Continental 300";
    d.blocks = {
        block("l_keys", "LOWER KEYS", U::Other, Shape::Keys, 0.0f, 2.0f, {}, {"note", "bass", "gate"}, "", "Lower"),
        block("l_gen", "TONE GEN", U::Vco, Shape::Triangle, 3.2f, 0.0f, {"note"}, {"8'", "4'", "2'", "IV"}, "General",
              "Lower"),
        block("l_bars", "DRAWBARS", U::Mix, Shape::Triangle, 6.4f, 0.0f, {"8'", "4'", "2'", "IV"}, {"out"}, "General",
              "Lower"),
        block("l_flute", "FLUTE", U::Vcf, Shape::Triangle, 9.6f, 0.0f, {"in"}, {"out"}, "General", "Lower"),
        block("l_reed", "REED", U::Vcf, Shape::Triangle, 9.6f, 2.0f, {"in"}, {"out"}, "General", "Lower"),
        block("l_tone", "TONE", U::Mix, Shape::Triangle, 12.8f, 0.6f, {"flute", "reed"}, {"out"}, "General", "Lower"),
        block("bgen", "BASS GEN", U::Vco, Shape::Triangle, 3.2f, 4.2f, {"note"}, {"out"}, "Bass", "Lower"),
        block("bflute", "BASS FLUTE", U::Vcf, Shape::Triangle, 6.4f, 3.6f, {"in"}, {"out"}, "Bass", "Lower"),
        block("breed", "BASS REED", U::Vcf, Shape::Triangle, 6.4f, 5.6f, {"in"}, {"out"}, "Bass", "Lower"),
        block("benv", "BASS ENV", U::Env, Shape::Env, 9.6f, 6.4f, {"gate"}, {"out"}, "Bass", "Lower"),
        block("bvca", "BASS VCA", U::Vca, Shape::Triangle, 12.8f, 4.4f, {"flute", "reed", "env"}, {"out"}, "Bass",
              "Lower"),
        block("u_keys", "UPPER KEYS", U::Other, Shape::Keys, 0.0f, 2.0f, {}, {"note", "gate"}, "", "Upper"),
        block("u_gen", "TONE GEN", U::Vco, Shape::Triangle, 3.2f, 0.0f, {"note"}, {"16'", "8'", "4'", "II", "III"},
              "General", "Upper"),
        block("u_bars", "DRAWBARS", U::Mix, Shape::Triangle, 6.4f, 0.0f, {"16'", "8'", "4'", "II", "III"}, {"out"},
              "General", "Upper"),
        block("u_flute", "FLUTE", U::Vcf, Shape::Triangle, 9.6f, 0.0f, {"in"}, {"out"}, "General", "Upper"),
        block("u_reed", "REED", U::Vcf, Shape::Triangle, 9.6f, 2.0f, {"in"}, {"out"}, "General", "Upper"),
        block("penv", "PERC ENV", U::Env, Shape::Env, 3.2f, 5.0f, {"gate"}, {"out"}, "Perc", "Upper"),
        block("perc", "PERC", U::Vca, Shape::Triangle, 9.6f, 4.4f, {"4'", "II", "env"}, {"out"}, "VCA", "Upper"),
        block("u_tone", "TONE", U::Mix, Shape::Triangle, 12.8f, 0.6f, {"flute", "reed", "perc"}, {"out"}, "General",
              "Upper"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 16.0f, 0.6f, {"lower", "upper"}, {"out"}, "OUT"),
        block("vib", "VIBRATO", U::Effect, Shape::Triangle, 19.2f, 0.0f, {"in", "bass"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 22.4f, 2.2f, {"in", "dry", "bass"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("l_keys", "note", "l_gen", "note", {}, "lower manual (MIDI channel 1), C2 and up"),
        edge("l_keys", "bass", "bgen", "note", {}, "lower manual below C2: the bass", "Bass"),
        edge("l_keys", "gate", "benv", "gate", {}, "", "Bass"),
        edge("l_gen", "8'", "l_bars", "8'", {{"d0", '>', 0}}, "Lower 8"),
        edge("l_gen", "4'", "l_bars", "4'", {{"d1", '>', 0}}, "Lower 4"),
        edge("l_gen", "2'", "l_bars", "2'", {{"d2", '>', 0}}, "Lower 2"),
        edge("l_gen", "IV", "l_bars", "IV", {{"d3", '>', 0}}, "Lower IV"),
        edge("l_bars", "out", "l_flute", "in", {{"d4", '>', 0}}, "Lower Flute"),
        edge("l_bars", "out", "l_reed", "in", {{"d5", '>', 0}}, "Lower Reed"),
        edge("l_flute", "out", "l_tone", "flute"),
        edge("l_reed", "out", "l_tone", "reed"),
        edge("bgen", "out", "bflute", "in", {{"d13", '>', 0}}, "Bass Flute (Harmonics adds the upper footage)"),
        edge("bgen", "out", "breed", "in", {{"d14", '>', 0}}, "Bass Reed"),
        edge("bflute", "out", "bvca", "flute"),
        edge("breed", "out", "bvca", "reed"),
        edge("benv", "out", "bvca", "env", {}, "Bass Sustain (release)"),
        edge("bvca", "out", "vib", "bass", {{"d21", '=', 1}}, "Vibrato on (the bass skips the volume)", "FX"),
        edge("bvca", "out", "out", "bass", {{"d21", '=', 0}}, "Vibrato off: dry", "FX"),
        edge("u_keys", "note", "u_gen", "note", {}, "upper manual (MIDI channel 2)"),
        edge("u_keys", "gate", "penv", "gate", {}, "the percussion restarts on a key", "Perc"),
        edge("u_gen", "16'", "u_bars", "16'", {{"d6", '>', 0}}, "Upper 16"),
        edge("u_gen", "8'", "u_bars", "8'", {{"d7", '>', 0}}, "Upper 8"),
        edge("u_gen", "4'", "u_bars", "4'", {{"d8", '>', 0}}, "Upper 4 (Perc I forces full)"),
        edge("u_gen", "II", "u_bars", "II", {{"d9", '>', 0}}, "Upper II (Perc II forces full)"),
        edge("u_gen", "III", "u_bars", "III", {{"d10", '>', 0}}, "Upper III"),
        edge("u_bars", "out", "u_flute", "in", {{"d11", '>', 0}}, "Upper Flute"),
        edge("u_bars", "out", "u_reed", "in", {{"d12", '>', 0}}, "Upper Reed"),
        edge("u_gen", "4'", "perc", "4'", {{"d15", '=', 1}}, "Perc I", "Perc"),
        edge("u_gen", "II", "perc", "II", {{"d16", '=', 1}}, "Perc II", "Perc"),
        edge("penv", "out", "perc", "env", {}, "Perc Long / Soft, decay and gain", "Perc"),
        edge("u_flute", "out", "u_tone", "flute"),
        edge("u_reed", "out", "u_tone", "reed"),
        edge("perc", "out", "u_tone", "perc"),
        edge("l_tone", "out", "vol", "lower", {{"d23", '>', 0}}, "Volume"),
        edge("u_tone", "out", "vol", "upper", {{"d23", '>', 0}}, "Volume"),
        edge("vol", "out", "vib", "in", {{"d21", '=', 1}}, "Vibrato on (Speed, Depth, Vibra Chorus)", "FX"),
        edge("vol", "out", "out", "dry", {{"d21", '=', 0}}, "Vibrato off: dry", "FX"),
        edge("vib", "out", "out", "in"),
    };
    d.notes = {"the layer buttons show the Lower or Upper manual",
               "the lower manual below C2 plays the bass with its own envelope"};
    return d;
}
