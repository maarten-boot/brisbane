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
    root = bjCacheRoot().getChildFile("bristol-yamaha-cs-80-brighton");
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

Cs80Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton CS-80 panel device index
// (brightonCS80.c: main panel 1 devices 0..79 + 128..146,
// opts panel 0 devices 80..127 as 0..47, mods panel 3
// devices 133..144 as 0..11).
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 1, 0, 1.0f},     {"d1", 1, 1, 1.0f},     {"d2", 1, 2, 1.0f},     {"d3", 1, 3, 1.0f},
    {"d4", 1, 4, 1.0f},     {"d5", 1, 5, 1.0f},     {"d6", 1, 6, 1.0f},     {"d7", 1, 7, 1.0f},
    {"d8", 1, 8, 1.0f},     {"d9", 1, 9, 1.0f},     {"d10", 1, 10, 1.0f},   {"d11", 1, 11, 1.0f},
    {"d12", 1, 12, 1.0f},   {"d13", 1, 13, 1.0f},   {"d14", 1, 14, 1.0f},   {"d15", 1, 15, 1.0f},
    {"d16", 1, 16, 1.0f},   {"d17", 1, 17, 1.0f},   {"d18", 1, 18, 1.0f},   {"d19", 1, 19, 1.0f},
    {"d20", 1, 20, 1.0f},   {"d21", 1, 21, 1.0f},   {"d22", 1, 22, 1.0f},   {"d23", 1, 23, 1.0f},
    {"d24", 1, 24, 1.0f},   {"d25", 1, 25, 1.0f},   {"d26", 1, 26, 1.0f},   {"d27", 1, 27, 1.0f},
    {"d28", 1, 28, 1.0f},   {"d29", 1, 29, 1.0f},   {"d30", 1, 30, 1.0f},   {"d31", 1, 31, 1.0f},
    {"d32", 1, 32, 1.0f},   {"d33", 1, 33, 1.0f},   {"d34", 1, 34, 1.0f},   {"d35", 1, 35, 1.0f},
    {"d36", 1, 36, 1.0f},   {"d37", 1, 37, 1.0f},   {"d38", 1, 38, 1.0f},   {"d39", 1, 39, 1.0f},
    {"d40", 1, 40, 1.0f},   {"d41", 1, 41, 1.0f},   {"d42", 1, 42, 1.0f},   {"d43", 1, 43, 1.0f},
    {"d44", 1, 44, 1.0f},   {"d45", 1, 45, 1.0f},   {"d46", 1, 46, 1.0f},   {"d47", 1, 47, 1.0f},
    {"d48", 1, 48, 1.0f},   {"d49", 1, 49, 1.0f},   {"d50", 1, 50, 1.0f},   {"d51", 1, 51, 1.0f},
    {"d52", 1, 52, 1.0f},   {"d53", 1, 53, 1.0f},   {"d54", 1, 54, 1.0f},   {"d55", 1, 55, 1.0f},
    {"d56", 1, 56, 1.0f},   {"d57", 1, 57, 1.0f},   {"d58", 1, 58, 1.0f},   {"d59", 1, 59, 1.0f},
    {"d60", 1, 60, 1.0f},   {"d61", 1, 61, 1.0f},   {"d62", 1, 62, 1.0f},   {"d63", 1, 63, 1.0f},
    {"d64", 1, 64, 1.0f},   {"d65", 1, 65, 1.0f},   {"d66", 1, 66, 1.0f},   {"d67", 1, 67, 1.0f},
    {"d68", 1, 68, 1.0f},   {"d69", 1, 69, 1.0f},   {"d70", 1, 70, 1.0f},   {"d71", 1, 71, 1.0f},
    {"d72", 1, 72, 1.0f},   {"d73", 1, 73, 1.0f},   {"d74", 1, 74, 1.0f},   {"d75", 1, 75, 1.0f},
    {"d76", 1, 76, 1.0f},   {"d77", 1, 77, 1.0f},   {"d78", 1, 78, 1.0f},   {"d79", 1, 79, 1.0f},
    {"d80", 0, 0, 1.0f},    {"d81", 0, 1, 1.0f},    {"d82", 0, 2, 1.0f},    {"d83", 0, 3, 1.0f},
    {"d84", 0, 4, 1.0f},    {"d85", 0, 5, 1.0f},    {"d86", 0, 6, 1.0f},    {"d87", 0, 7, 1.0f},
    {"d88", 0, 8, 1.0f},    {"d89", 0, 9, 1.0f},    {"d90", 0, 10, 1.0f},   {"d91", 0, 11, 1.0f},
    {"d92", 0, 12, 1.0f},   {"d93", 0, 13, 1.0f},   {"d94", 0, 14, 1.0f},   {"d95", 0, 15, 1.0f},
    {"d96", 0, 16, 1.0f},   {"d97", 0, 17, 1.0f},   {"d98", 0, 18, 1.0f},   {"d99", 0, 19, 1.0f},
    {"d100", 0, 20, 1.0f},  {"d101", 0, 21, 1.0f},  {"d102", 0, 22, 1.0f},  {"d103", 0, 23, 1.0f},
    {"d104", 0, 24, 1.0f},  {"d105", 0, 25, 1.0f},  {"d106", 0, 26, 1.0f},  {"d107", 0, 27, 1.0f},
    {"d108", 0, 28, 1.0f},  {"d109", 0, 29, 1.0f},  {"d110", 0, 30, 1.0f},  {"d111", 0, 31, 1.0f},
    {"d112", 0, 32, 1.0f},  {"d113", 0, 33, 1.0f},  {"d114", 0, 34, 1.0f},  {"d115", 0, 35, 1.0f},
    {"d116", 0, 36, 1.0f},  {"d117", 0, 37, 1.0f},  {"d118", 0, 38, 1.0f},  {"d119", 0, 39, 1.0f},
    {"d120", 0, 40, 1.0f},  {"d121", 0, 41, 1.0f},  {"d122", 0, 42, 1.0f},  {"d123", 0, 43, 1.0f},
    {"d124", 0, 44, 1.0f},  {"d125", 0, 45, 1.0f},  {"d126", 0, 46, 1.0f},  {"d127", 0, 47, 1.0f},
    {"d128", 1, 128, 1.0f}, {"d129", 1, 129, 1.0f}, {"d130", 1, 130, 1.0f}, {"d131", 1, 131, 1.0f},
    {"d132", 1, 132, 1.0f}, {"d133", 3, 0, 1.0f},   {"d134", 3, 1, 1.0f},   {"d135", 3, 2, 1.0f},
    {"d136", 3, 3, 1.0f},   {"d137", 3, 4, 1.0f},   {"d138", 3, 5, 1.0f},   {"d139", 3, 6, 1.0f},
    {"d140", 3, 7, 1.0f},   {"d141", 3, 8, 1.0f},   {"d142", 3, 9, 1.0f},   {"d143", 3, 10, 1.0f},
    {"d144", 3, 11, 1.0f},  {"d145", 1, 145, 1.0f}, {"d146", 1, 146, 1.0f}};
} // namespace

Cs80Editor::Cs80Editor(Cs80Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Cs80Editor::~Cs80Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Cs80Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Yamaha CS-80: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-yamaha-cs-80-log.txt in " +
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
juce::Point<int> Cs80Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Cs80Editor::targetSize() const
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

void Cs80Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Cs80Editor::applyPendingResize(bool now)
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

void Cs80Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (208,724,758,248) in 1000-scale; in
    // 940x435 pixels: x 196..908, y 315..423. The Mods panel
    // (23,724,186,248) sits left of it, outside. The ribbon
    // (main panel device 179) is above the keys, also outside.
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

void Cs80Editor::mouseUp(const juce::MouseEvent& e)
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

void Cs80Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Cs80Editor::mouseMove(const juce::MouseEvent& e)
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

void Cs80Editor::syncParamsToGui()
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

void Cs80Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/cs80_voice.cpp (parameter ids d0..d146 = Bristol
// devices; a switch is on above 0.5): per channel (CH-I, CH-II) VCO, HPF, LPF, VCA; sub oscillator, noise, channel
// mix, ring modulator and tremolo/chorus shared.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "CS-80";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.0f, {}, {"pitch", "gate"}, "General"),
        block("sub", "SUB OSC", U::Lfo, Shape::Triangle, 0.0f, 0.0f, {}, {"out"}, "VCO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 0.0f, 7.0f, {}, {"out"}, "NOISE"),
        block("c1_pwml", "PWM LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO", "CH-I"),
        block("c1_aenv", "ENV VCA", U::Env, Shape::Env, 3.2f, 2.4f, {"gate"}, {"out"}, "ENV VCA", "CH-I"),
        block("c1_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF", "CH-I"),
        block("c1_vco", "VCO", U::Vco, Shape::Triangle, 6.4f, 0.0f, {"pitch", "pwm", "env", "sub"}, {"sq/ramp", "sine"},
              "VCO", "CH-I"),
        block("c1_hpf", "HPF", U::Vcf, Shape::Triangle, 9.6f, 0.4f, {"osc", "noise", "key"}, {"out"}, "VCF", "CH-I"),
        block("c1_lpf", "LPF", U::Vcf, Shape::Triangle, 12.8f, 0.2f, {"in", "env", "env 2", "sub", "key"}, {"out"},
              "VCF", "CH-I"),
        block("c1_vca", "VCA", U::Vca, Shape::Triangle, 16.0f, 0.6f, {"in", "sine", "env", "sub"}, {"out"}, "VCA",
              "CH-I"),
        block("c2_pwml", "PWM LFO", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {}, {"out"}, "LFO", "CH-II"),
        block("c2_aenv", "ENV VCA", U::Env, Shape::Env, 3.2f, 2.4f, {"gate"}, {"out"}, "ENV VCA", "CH-II"),
        block("c2_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF", "CH-II"),
        block("c2_vco", "VCO", U::Vco, Shape::Triangle, 6.4f, 0.0f, {"pitch", "pwm", "env", "sub"}, {"sq/ramp", "sine"},
              "VCO", "CH-II"),
        block("c2_hpf", "HPF", U::Vcf, Shape::Triangle, 9.6f, 0.4f, {"osc", "noise", "key"}, {"out"}, "VCF", "CH-II"),
        block("c2_lpf", "LPF", U::Vcf, Shape::Triangle, 12.8f, 0.2f, {"in", "env", "env 2", "sub", "key"}, {"out"},
              "VCF", "CH-II"),
        block("c2_vca", "VCA", U::Vca, Shape::Triangle, 16.0f, 0.6f, {"in", "sine", "env", "sub"}, {"out"}, "VCA",
              "CH-II"),
        block("mix", "CH MIX", U::Mix, Shape::Triangle, 19.2f, 0.6f, {"ch-i", "ch-ii"}, {"out"}, "MIX"),
        block("ring", "RING MOD", U::Mix, Shape::Triangle, 22.4f, 0.8f, {"in"}, {"out"}, "Ring"),
        block("fx", "TREM/CHORUS", U::Effect, Shape::Triangle, 25.6f, 0.8f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 28.8f, 1.3f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "c1_vco", "pitch"),
        edge("keys", "gate", "c1_aenv", "gate"),
        edge("keys", "gate", "c1_fenv", "gate"),
        edge("keys", "pitch", "c1_hpf", "key", {{"d92", '>', 0}}, "Filter Key Track (HPF and LPF)", "VCF"),
        edge("keys", "pitch", "c1_lpf", "key", {{"d92", '>', 0}}, "Filter Key Track (HPF and LPF)", "VCF"),
        edge("c1_pwml", "out", "c1_vco", "pwm", {{"d1", '>', 0}}, "PWM Depth", "VCO"),
        edge("c1_aenv", "out", "c1_vco", "env", {{"d91", '>', 0}}, "Amp Env to VCO", "VCA"),
        edge("sub", "out", "c1_vco", "sub", {{"d121", '>', 0.5}, {"d60", '>', 0}}, "Sub Osc On, Sub to VCO"),
        edge("c1_vco", "sq/ramp", "c1_hpf", "osc", {}, "Square On / Ramp On with their levels"),
        edge("noise", "out", "c1_hpf", "noise", {{"d5", '>', 0}}, "Noise Level", "NOISE"),
        edge("c1_hpf", "out", "c1_lpf", "in"),
        edge("c1_fenv", "out", "c1_lpf", "env", {{"d86", '>', 0}}, "Env Gain (the same mod drives the HPF)", "ENV"),
        edge("c1_aenv", "out", "c1_lpf", "env 2", {{"d88", '>', 0}}, "Env2 to LPF", "ENV 2"),
        edge("sub", "out", "c1_lpf", "sub", {{"d121", '>', 0.5}, {"d61", '>', 0}}, "Sub Osc On, Sub to VCF"),
        edge("c1_lpf", "out", "c1_vca", "in", {{"d15", '>', 0}}, "Filter Level", "VCF"),
        edge("c1_vco", "sine", "c1_vca", "sine", {{"d16", '>', 0}}, "Sine Level (bypasses the filters)", "VCO"),
        edge("c1_aenv", "out", "c1_vca", "env"),
        edge("sub", "out", "c1_vca", "sub", {{"d121", '>', 0.5}, {"d62", '>', 0}}, "Sub Osc On, Sub to VCA"),
        edge("c1_vca", "out", "mix", "ch-i", {{"d118", '>', 0.5}, {"d139", '<', 0.5}, {"d69", '>', 0}},
             "Layer I On (Layer Select off), Channel Mix", "Layer"),
        edge("keys", "pitch", "c2_vco", "pitch"),
        edge("keys", "gate", "c2_aenv", "gate"),
        edge("keys", "gate", "c2_fenv", "gate"),
        edge("keys", "pitch", "c2_hpf", "key", {{"d108", '>', 0}}, "Filter Key Track (HPF and LPF)", "VCF"),
        edge("keys", "pitch", "c2_lpf", "key", {{"d108", '>', 0}}, "Filter Key Track (HPF and LPF)", "VCF"),
        edge("c2_pwml", "out", "c2_vco", "pwm", {{"d27", '>', 0}}, "PWM Depth", "VCO"),
        edge("c2_aenv", "out", "c2_vco", "env", {{"d107", '>', 0}}, "Amp Env to VCO", "VCA"),
        edge("sub", "out", "c2_vco", "sub", {{"d121", '>', 0.5}, {"d60", '>', 0}}, "Sub Osc On, Sub to VCO"),
        edge("c2_vco", "sq/ramp", "c2_hpf", "osc", {}, "Square On / Ramp On with their levels"),
        edge("noise", "out", "c2_hpf", "noise", {{"d31", '>', 0}}, "Noise Level", "NOISE"),
        edge("c2_hpf", "out", "c2_lpf", "in"),
        edge("c2_fenv", "out", "c2_lpf", "env", {{"d102", '>', 0}}, "Env Gain (the same mod drives the HPF)", "ENV"),
        edge("c2_aenv", "out", "c2_lpf", "env 2", {{"d104", '>', 0}}, "Env2 to LPF", "ENV 2"),
        edge("sub", "out", "c2_lpf", "sub", {{"d121", '>', 0.5}, {"d61", '>', 0}}, "Sub Osc On, Sub to VCF"),
        edge("c2_lpf", "out", "c2_vca", "in", {{"d41", '>', 0}}, "Filter Level", "VCF"),
        edge("c2_vco", "sine", "c2_vca", "sine", {{"d42", '>', 0}}, "Sine Level (bypasses the filters)", "VCO"),
        edge("c2_aenv", "out", "c2_vca", "env"),
        edge("sub", "out", "c2_vca", "sub", {{"d121", '>', 0.5}, {"d62", '>', 0}}, "Sub Osc On, Sub to VCA"),
        edge("c2_vca", "out", "mix", "ch-ii", {{"d119", '>', 0.5}, {"d69", '<', 1}}, "Layer II On, Channel Mix",
             "Layer"),
        edge("mix", "out", "ring", "in", {}, "Ring On, Ring Depth, Ring Mod (off: dry)"),
        edge("ring", "out", "fx", "in", {}, "Tremolo On / Chorus On, Trem Chorus Master (off: dry)"),
        edge("fx", "out", "out", "in", {{"d146", '>', 0}, {"d123", '>', 0}}, "Volume, Master Trim"),
    };
    d.notes = {"the layer buttons show CH-I or CH-II; brilliance and level follow key, velocity and pressure",
               "touch (pressure) adds to pitch, the sub oscillator speed and the VCF"};
    return d;
}
