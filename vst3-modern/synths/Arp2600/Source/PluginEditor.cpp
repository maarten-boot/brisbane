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
    root = bjCacheRoot().getChildFile("bristol-arp-2600-brighton");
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

Arp2600Processor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton ARP 2600 panel device index
// (brightonArp2600.c locations table, devices 0..81 + 198
// global volume). Patch outputs 82..121 are not synced:
// bjSetDevice with a stored connect value would trigger
// arp2600IOSelect and clear the link; cable graphics are
// restored by Brighton memory loads, and the DSP patch state
// comes from the params immediately. Device 62 (Manual
// Start, momentary) is not synced either. Memory/MIDI
// buttons (182..197) and displays (199/200) are internal.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},   {"d1", 0, 1, 1.0f},     {"d2", 0, 2, 1.0f},   {"d3", 0, 3, 1.0f},   {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},   {"d6", 0, 6, 1.0f},     {"d7", 0, 7, 1.0f},   {"d8", 0, 8, 1.0f},   {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f}, {"d11", 0, 11, 1.0f},   {"d12", 0, 12, 1.0f}, {"d13", 0, 13, 1.0f}, {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f}, {"d16", 0, 16, 1.0f},   {"d17", 0, 17, 1.0f}, {"d18", 0, 18, 1.0f}, {"d19", 0, 19, 1.0f},
    {"d20", 0, 20, 1.0f}, {"d21", 0, 21, 1.0f},   {"d22", 0, 22, 1.0f}, {"d23", 0, 23, 1.0f}, {"d24", 0, 24, 1.0f},
    {"d25", 0, 25, 1.0f}, {"d26", 0, 26, 1.0f},   {"d27", 0, 27, 1.0f}, {"d28", 0, 28, 1.0f}, {"d29", 0, 29, 1.0f},
    {"d30", 0, 30, 1.0f}, {"d31", 0, 31, 1.0f},   {"d32", 0, 32, 1.0f}, {"d33", 0, 33, 1.0f}, {"d34", 0, 34, 1.0f},
    {"d35", 0, 35, 1.0f}, {"d36", 0, 36, 1.0f},   {"d37", 0, 37, 1.0f}, {"d38", 0, 38, 1.0f}, {"d39", 0, 39, 1.0f},
    {"d40", 0, 40, 1.0f}, {"d41", 0, 41, 1.0f},   {"d42", 0, 42, 1.0f}, {"d43", 0, 43, 1.0f}, {"d44", 0, 44, 1.0f},
    {"d45", 0, 45, 1.0f}, {"d46", 0, 46, 1.0f},   {"d47", 0, 47, 1.0f}, {"d48", 0, 48, 1.0f}, {"d49", 0, 49, 1.0f},
    {"d50", 0, 50, 1.0f}, {"d51", 0, 51, 1.0f},   {"d52", 0, 52, 1.0f}, {"d53", 0, 53, 1.0f}, {"d54", 0, 54, 1.0f},
    {"d55", 0, 55, 1.0f}, {"d56", 0, 56, 1.0f},   {"d57", 0, 57, 1.0f}, {"d58", 0, 58, 1.0f}, {"d59", 0, 59, 1.0f},
    {"d60", 0, 60, 1.0f}, {"d61", 0, 61, 1.0f},   {"d63", 0, 63, 1.0f}, {"d64", 0, 64, 1.0f}, {"d65", 0, 65, 1.0f},
    {"d66", 0, 66, 1.0f}, {"d67", 0, 67, 1.0f},   {"d68", 0, 68, 1.0f}, {"d69", 0, 69, 1.0f}, {"d70", 0, 70, 1.0f},
    {"d71", 0, 71, 1.0f}, {"d72", 0, 72, 1.0f},   {"d73", 0, 73, 1.0f}, {"d74", 0, 74, 1.0f}, {"d75", 0, 75, 1.0f},
    {"d76", 0, 76, 1.0f}, {"d77", 0, 77, 1.0f},   {"d78", 0, 78, 1.0f}, {"d79", 0, 79, 1.0f}, {"d80", 0, 80, 1.0f},
    {"d81", 0, 81, 1.0f}, {"d198", 0, 198, 1.0f},
};
} // namespace

Arp2600Editor::Arp2600Editor(Arp2600Processor& p) : AudioProcessorEditor(&p), processor_(p)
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

Arp2600Editor::~Arp2600Editor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void Arp2600Editor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - ARP 2600: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-arp-2600-log.txt in " +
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
juce::Point<int> Arp2600Editor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> Arp2600Editor::targetSize() const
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

void Arp2600Editor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void Arp2600Editor::applyPendingResize(bool now)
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

void Arp2600Editor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // No keyboard panel on the 2600. The Manual Start button
    // (device 62, locations 712,382,12,15 in 1000-scale =
    // x 631..642, y 191..199 px) latches in Brighton; make it
    // momentary like the panel keyboards of the other Bristol
    // plugins: mouse-up re-presses it to send KEYOFF.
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

void Arp2600Editor::mouseUp(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 1, pt.x, pt.y, 1);
    if (pressWasKeyboard_)
    {
        // Momentary Manual Start: Brighton checkbuttons toggle
        // on press and ignore release, so re-press to switch it
        // off (KEYOFF). Without this a clicked Manual Start
        // drones forever.
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    repaint();
}

void Arp2600Editor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void Arp2600Editor::mouseMove(const juce::MouseEvent& e)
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

void Arp2600Editor::syncParamsToGui()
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

void Arp2600Editor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/arp2600_voice.cpp (parameter ids d0..d121 = Bristol
// devices). Patching as the engine does it: every input has one source, its normalled output unless a patch output
// device (d82 + engine output, value = engine input + 1) names it. Patch lines are drawn only while patched.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "ARP 2600";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 0.0f, {}, {"cv", "gate"}, "General"),
        block("preamp", "PREAMP", U::Other, Shape::Box, 0.0f, 2.6f, {}, {"out"}, "VCA"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 0.0f, 5.2f, {}, {"out"}, "NOISE"),
        block("lfo", "CLOCK / S&H", U::Lfo, Shape::Triangle, 3.6f, 0.0f, {"s&h in"}, {"clock", "s&h"}, "LFO"),
        block("envf", "ENV FOLLOW", U::Other, Shape::Box, 3.6f, 2.6f, {"in"}, {"out"}, "VCA"),
        block("adsr", "ADSR", U::Env, Shape::Env, 3.6f, 5.2f, {"gate"}, {"out"}, "ENV"),
        block("ar", "AR", U::Env, Shape::Env, 3.6f, 7.2f, {"gate", "ext gate"}, {"out"}, "ENV AR"),
        block("vco1", "VCO 1", U::Vco, Shape::Triangle, 7.2f, 0.0f, {"kbd", "fm 1", "fm 2", "fm 3"}, {"saw", "sqr"},
              "VCO 1"),
        block("vco2", "VCO 2", U::Vco, Shape::Triangle, 7.2f, 3.4f, {"kbd", "fm 1", "fm 2", "fm 3", "pwm"},
              {"tri", "sin", "saw", "sqr"}, "VCO 2"),
        block("vco3", "VCO 3", U::Vco, Shape::Triangle, 7.2f, 7.4f, {"kbd", "fm 1", "fm 2", "fm 3", "pwm"},
              {"tri", "sin", "saw", "sqr"}, "VCO 3"),
        block("ring", "RING MOD", U::Mix, Shape::Triangle, 7.2f, 11.4f, {"in 1", "in 2"}, {"out"}, "VCA"),
        block("vcf", "VCF", U::Vcf, Shape::Triangle, 10.8f, 0.0f,
              {"mix 1", "mix 2", "mix 3", "mix 4", "mix 5", "mod 1", "mod 2", "mod 3"}, {"out"}, "VCF"),
        block("vproc", "VOLTAGE PROC", U::Mix, Shape::Triangle, 10.8f, 5.6f,
              {"mix1 1", "mix1 2", "mix1 3", "mix1 4", "mix2 1", "mix2 2", "lag"}, {"mix 1", "mix 2", "mix 2b", "lag"},
              "MIX 1"),
        block("switch", "SWITCH", U::Other, Shape::Box, 10.8f, 10.6f, {"1", "2", "clock"}, {"out"}, ""),
        block("vca", "VCA", U::Vca, Shape::Triangle, 14.4f, 0.0f, {"vcf", "rm", "ar", "adsr"}, {"out"}, "VCA"),
        block("mixer", "MIXER", U::Mix, Shape::Triangle, 14.4f, 3.4f, {"vcf", "vca"}, {"out 1", "out 2", "sum"}, "MIX"),
        block("chorus", "CHORUS", U::Effect, Shape::Triangle, 18.0f, 3.6f, {"in"}, {"out"}, "FX"),
        block("output", "OUTPUT", U::Vca, Shape::Triangle, 21.2f, 3.2f, {"fx", "pan", "left", "right"}, {"out"}, "OUT"),
        block("rev", "REVERB", U::Effect, Shape::Triangle, 24.4f, 3.6f, {"in"}, {"out"}, "FX"),
        block("out", "OUT", U::Other, Shape::Out, 27.6f, 4.0f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    for (auto& b : d.blocks) // a little wider: room for the title next to the long input name "s&h in"
    {
        if (b.id == "lfo")
        {
            b.w = 2.8f;
        }
    }
    struct Port
    {
        const char* block;
        const char* port;
    };
    // engine outputs (ARP_O_*); nullptr = not drawn (jack IO, zero, pan)
    static const Port outs[35] = {
        {"preamp", "out"},  {"ring", "out"},     {"envf", "out"},    {"vco1", "saw"},    {"vco1", "sqr"},
        {"vco2", "tri"},    {"vco2", "sin"},     {"vco2", "saw"},    {"vco2", "sqr"},    {"vco3", "tri"},
        {"vco3", "sin"},    {"vco3", "saw"},     {"vco3", "sqr"},    {"vcf", "out"},     {"adsr", "out"},
        {"ar", "out"},      {"vca", "out"},      {"mixer", "sum"},   {"noise", "out"},   {"lfo", "clock"},
        {"lfo", "s&h"},     {"switch", "out"},   {"mixer", "out 1"}, {"mixer", "out 2"}, {"vproc", "mix 1"},
        {"vproc", "mix 2"}, {"vproc", "mix 2b"}, {"vproc", "lag"},   {nullptr, nullptr}, {nullptr, nullptr},
        {nullptr, nullptr}, {nullptr, nullptr},  {nullptr, nullptr}, {"keys", "cv"},     {nullptr, nullptr}};
    // engine inputs (ARP_I_*): port, gain device (-1 none), normalled output; nullptr = unused by the engine
    struct In
    {
        const char* block;
        const char* port;
        int gain;
        int normal;
    };
    static const In ins[55] = {{"envf", "in", -1, 0},       {"ring", "in 1", -1, 3},     {"ring", "in 2", -1, 6},
                               {"vco1", "kbd", -1, 33},     {"vco1", "fm 1", 5, 20},     {"vco1", "fm 2", 6, 14},
                               {"vco1", "fm 3", 7, 6},      {"vco2", "kbd", -1, 33},     {"vco2", "fm 1", 13, 20},
                               {"vco2", "fm 2", 14, 14},    {"vco2", "fm 3", 15, 4},     {"vco2", "pwm", 16, 18},
                               {"vco3", "kbd", -1, 33},     {"vco3", "fm 1", 22, 18},    {"vco3", "fm 2", 23, 14},
                               {"vco3", "fm 3", 24, 6},     {"vco3", "pwm", 25, 5},      {"vcf", "mix 1", 29, 1},
                               {"vcf", "mix 2", 30, 4},     {"vcf", "mix 3", 31, 8},     {"vcf", "mix 4", 32, 11},
                               {"vcf", "mix 5", 33, 18},    {"vcf", "mod 1", 34, 33},    {"vcf", "mod 2", 35, 14},
                               {"vcf", "mod 3", 36, 6},     {nullptr, nullptr, -1, 34},  {"ar", "ext gate", -1, 19},
                               {nullptr, nullptr, -1, 34},  {nullptr, nullptr, -1, 34},  {"vca", "vcf", 46, 13},
                               {"vca", "rm", 47, 1},        {"vca", "ar", 48, 15},       {"vca", "adsr", 49, 14},
                               {"mixer", "vcf", 50, 13},    {"mixer", "vca", 51, 16},    {"output", "fx", -1, 17},
                               {"output", "left", -1, 34},  {"output", "right", -1, 34}, {"switch", "1", -1, 34},
                               {"switch", "2", -1, 34},     {"lfo", "s&h in", -1, 18},   {nullptr, nullptr, -1, 34},
                               {"switch", "clock", -1, 19}, {"output", "pan", -1, 17},   {"vproc", "mix1 1", 72, 34},
                               {"vproc", "mix1 2", 73, 34}, {"vproc", "mix2 1", 74, 34}, {"vproc", "lag", -1, 34},
                               {"vproc", "mix1 3", -1, 34}, {"vproc", "mix1 4", -1, 34}, {"vproc", "mix2 2", -1, 34},
                               {nullptr, nullptr, -1, 34},  {nullptr, nullptr, -1, 34},  {nullptr, nullptr, -1, 34},
                               {nullptr, nullptr, -1, 34}};
    auto dev = [](int i) { return "d" + std::to_string(i); };
    d.edges = {edge("keys", "gate", "adsr", "gate", {}, "the keyboard gate"),
               edge("keys", "gate", "ar", "gate", {}, "the keyboard gate (AR Gate: also needs the AR gate input)"),
               edge("chorus", "out", "output", "fx", {}, "Chorus Speed, Depth, Scan, Gain"),
               edge("output", "out", "rev", "in", {{"d68", '>', 0}}, "Volume Program (Volume Pan)"),
               edge("rev", "out", "out", "in", {}, "Reverb (Delay, Feedback, Crossover, Wet)")};
    for (int i = 0; i < 55; ++i)
    {
        const In& in = ins[i];
        if (in.block == nullptr)
        {
            continue;
        }
        std::vector<Cond> base;
        std::string level;
        if (in.gain >= 0)
        {
            base.push_back({dev(in.gain), '>', 0});
            level = " (level " + dev(in.gain) + ")";
        }
        const Port& n = outs[in.normal];
        if (n.block != nullptr)
        {
            auto when = base;
            for (int o = 0; o < 35; ++o)
            {
                when.push_back({dev(82 + o), '!', (float) (i + 1)});
            }
            d.edges.push_back(edge(n.block, n.port, in.block, in.port, when,
                                   std::string("normalled") + level + "; a patch cord into this input replaces it",
                                   "Patch"));
        }
        for (int o = 0; o < 35; ++o)
        {
            if (outs[o].block == nullptr)
            {
                continue;
            }
            auto when = base;
            when.push_back({dev(82 + o), '=', (float) (i + 1)});
            d.edges.push_back(onlyWhenOn(edge(outs[o].block, outs[o].port, in.block, in.port, when,
                                              "Patch Output " + std::to_string(o + 1) + level, "Patch")));
        }
    }
    d.notes = {"normalled lines are drawn while no patch cord replaces them; patch cords are drawn while patched",
               "a click on a line opens the Patch module; the ARP 2600 is monophonic"};
    return d;
}
