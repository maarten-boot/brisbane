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
    root = bjCacheRoot().getChildFile("bristol-yamaha-dx7-brighton");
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

DxProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value);
    }
}

// APVTS param -> Brighton DX panel device index
// (brightonDX.c: operator panels 0..5 devices 0..19,
// algorithm panel 6 devices 0..28). Spares (16..18), OP
// pictures (19) and the algorithm picture (148) are not
// synced: type -1/pic devices with junk memory values; the
// algorithm picture bitmap is set by dxAlgo itself.
struct DeviceSync
{
    const char* param;
    int panel;
    int device;
    float scale;
};
const DeviceSync kDeviceSync[] = {
    {"d0", 0, 0, 1.0f},    {"d1", 0, 1, 1.0f},    {"d2", 0, 2, 1.0f},    {"d3", 0, 3, 1.0f},    {"d4", 0, 4, 1.0f},
    {"d5", 0, 5, 1.0f},    {"d6", 0, 6, 1.0f},    {"d7", 0, 7, 1.0f},    {"d8", 0, 8, 1.0f},    {"d9", 0, 9, 1.0f},
    {"d10", 0, 10, 1.0f},  {"d11", 0, 11, 1.0f},  {"d12", 0, 12, 1.0f},  {"d13", 0, 13, 1.0f},  {"d14", 0, 14, 1.0f},
    {"d15", 0, 15, 1.0f},  {"d20", 1, 0, 1.0f},   {"d21", 1, 1, 1.0f},   {"d22", 1, 2, 1.0f},   {"d23", 1, 3, 1.0f},
    {"d24", 1, 4, 1.0f},   {"d25", 1, 5, 1.0f},   {"d26", 1, 6, 1.0f},   {"d27", 1, 7, 1.0f},   {"d28", 1, 8, 1.0f},
    {"d29", 1, 9, 1.0f},   {"d30", 1, 10, 1.0f},  {"d31", 1, 11, 1.0f},  {"d32", 1, 12, 1.0f},  {"d33", 1, 13, 1.0f},
    {"d34", 1, 14, 1.0f},  {"d35", 1, 15, 1.0f},  {"d40", 2, 0, 1.0f},   {"d41", 2, 1, 1.0f},   {"d42", 2, 2, 1.0f},
    {"d43", 2, 3, 1.0f},   {"d44", 2, 4, 1.0f},   {"d45", 2, 5, 1.0f},   {"d46", 2, 6, 1.0f},   {"d47", 2, 7, 1.0f},
    {"d48", 2, 8, 1.0f},   {"d49", 2, 9, 1.0f},   {"d50", 2, 10, 1.0f},  {"d51", 2, 11, 1.0f},  {"d52", 2, 12, 1.0f},
    {"d53", 2, 13, 1.0f},  {"d54", 2, 14, 1.0f},  {"d55", 2, 15, 1.0f},  {"d60", 3, 0, 1.0f},   {"d61", 3, 1, 1.0f},
    {"d62", 3, 2, 1.0f},   {"d63", 3, 3, 1.0f},   {"d64", 3, 4, 1.0f},   {"d65", 3, 5, 1.0f},   {"d66", 3, 6, 1.0f},
    {"d67", 3, 7, 1.0f},   {"d68", 3, 8, 1.0f},   {"d69", 3, 9, 1.0f},   {"d70", 3, 10, 1.0f},  {"d71", 3, 11, 1.0f},
    {"d72", 3, 12, 1.0f},  {"d73", 3, 13, 1.0f},  {"d74", 3, 14, 1.0f},  {"d75", 3, 15, 1.0f},  {"d80", 4, 0, 1.0f},
    {"d81", 4, 1, 1.0f},   {"d82", 4, 2, 1.0f},   {"d83", 4, 3, 1.0f},   {"d84", 4, 4, 1.0f},   {"d85", 4, 5, 1.0f},
    {"d86", 4, 6, 1.0f},   {"d87", 4, 7, 1.0f},   {"d88", 4, 8, 1.0f},   {"d89", 4, 9, 1.0f},   {"d90", 4, 10, 1.0f},
    {"d91", 4, 11, 1.0f},  {"d92", 4, 12, 1.0f},  {"d93", 4, 13, 1.0f},  {"d94", 4, 14, 1.0f},  {"d95", 4, 15, 1.0f},
    {"d100", 5, 0, 1.0f},  {"d101", 5, 1, 1.0f},  {"d102", 5, 2, 1.0f},  {"d103", 5, 3, 1.0f},  {"d104", 5, 4, 1.0f},
    {"d105", 5, 5, 1.0f},  {"d106", 5, 6, 1.0f},  {"d107", 5, 7, 1.0f},  {"d108", 5, 8, 1.0f},  {"d109", 5, 9, 1.0f},
    {"d110", 5, 10, 1.0f}, {"d111", 5, 11, 1.0f}, {"d112", 5, 12, 1.0f}, {"d113", 5, 13, 1.0f}, {"d114", 5, 14, 1.0f},
    {"d115", 5, 15, 1.0f}, {"d120", 6, 0, 1.0f},  {"d121", 6, 1, 1.0f},  {"d122", 6, 2, 1.0f},  {"d123", 6, 3, 1.0f},
    {"d124", 6, 4, 1.0f},  {"d125", 6, 5, 1.0f},  {"d126", 6, 6, 1.0f},  {"d127", 6, 7, 1.0f},  {"d128", 6, 8, 1.0f},
    {"d129", 6, 9, 1.0f},  {"d130", 6, 10, 1.0f}, {"d131", 6, 11, 1.0f}, {"d132", 6, 12, 1.0f}, {"d133", 6, 13, 1.0f},
    {"d134", 6, 14, 1.0f}, {"d135", 6, 15, 1.0f}, {"d136", 6, 16, 1.0f}, {"d137", 6, 17, 1.0f}, {"d138", 6, 18, 1.0f},
    {"d139", 6, 19, 1.0f}, {"d140", 6, 20, 1.0f}, {"d141", 6, 21, 1.0f}, {"d142", 6, 22, 1.0f}, {"d143", 6, 23, 1.0f},
    {"d144", 6, 24, 1.0f}, {"d145", 6, 25, 1.0f}, {"d146", 6, 26, 1.0f}, {"d147", 6, 27, 1.0f},
};
} // namespace

DxEditor::DxEditor(DxProcessor& p) : AudioProcessorEditor(&p), processor_(p)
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

DxEditor::~DxEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void DxEditor::paint(juce::Graphics& g)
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
        g.drawFittedText("Bristol - Yamaha DX7: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-yamaha-dx7-log.txt in " +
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
juce::Point<int> DxEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> DxEditor::targetSize() const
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

void DxEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void DxEditor::applyPendingResize(bool now)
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

void DxEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel (110,735,870,260) in 1000-scale; in
    // 820x300 pixels: x 90..803, y 220..298. The Mods panel
    // (19,745,90,230) sits left of it, outside.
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

void DxEditor::mouseUp(const juce::MouseEvent& e)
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

void DxEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void DxEditor::mouseMove(const juce::MouseEvent& e)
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

void DxEditor::syncParamsToGui()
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

void DxEditor::timerCallback()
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

// P4.7 S-V20: the Schematic view's routing, from voice/voices/dx_voice.cpp (parameter ids d0..d149 = Bristol
// devices; operator n has d(20(n-1))..): six operators, the lines of each algorithm generated from renderVoice.
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "DX7";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 2.0f, {}, {"pitch"}, "General"),
        opening(block("op1", "OP 1", U::Vco, Shape::Triangle, 3.6f, 0.0f, {"pitch", "mod"}, {"out"}, "VCO"), "OP1"),
        opening(block("op2", "OP 2", U::Vco, Shape::Triangle, 7.8f, 0.0f, {"pitch", "mod"}, {"out"}, "VCO"), "OP2"),
        opening(block("op3", "OP 3", U::Vco, Shape::Triangle, 12.0f, 0.0f, {"pitch", "mod"}, {"out"}, "VCO"), "OP3"),
        opening(block("op4", "OP 4", U::Vco, Shape::Triangle, 5.7f, 4.2f, {"pitch", "mod"}, {"out"}, "VCO"), "OP4"),
        opening(block("op5", "OP 5", U::Vco, Shape::Triangle, 9.9f, 4.2f, {"pitch", "mod"}, {"out"}, "VCO"), "OP5"),
        opening(block("op6", "OP 6", U::Vco, Shape::Triangle, 14.1f, 4.2f, {"pitch", "mod"}, {"out"}, "VCO"), "OP6"),
        block("mix", "MIX", U::Mix, Shape::Triangle, 18.3f, 1.6f, {"in"}, {"out"}, "OUT"),
        block("vol", "VOLUME", U::Vca, Shape::Triangle, 21.5f, 1.6f, {"in"}, {"out"}, "OUT"),
        block("out", "OUT", U::Other, Shape::Out, 24.7f, 2.1f, {"in"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "op1", "pitch"),
        edge("keys", "pitch", "op2", "pitch"),
        edge("keys", "pitch", "op3", "pitch"),
        edge("keys", "pitch", "op4", "pitch"),
        edge("keys", "pitch", "op5", "pitch"),
        edge("keys", "pitch", "op6", "pitch"),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d120", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 0: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op5", "mod", {{"d120", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 0: OP 2 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op6", "mod", {{"d120", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 0: OP 3 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d120", '=', 1}}, "Algorithm 0: OP 4 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d120", '=', 1}}, "Algorithm 0: OP 5 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d120", '=', 1}}, "Algorithm 0: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d121", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 1: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d121", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 1: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d121", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 1: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d121", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 1: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d121", '=', 1}}, "Algorithm 1: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d121", '=', 1}}, "Algorithm 1: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d122", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 2: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d122", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 2: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d122", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 2: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d122", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 2: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d122", '=', 1}}, "Algorithm 2: OP 2 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d122", '=', 1}}, "Algorithm 2: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d122", '=', 1}}, "Algorithm 2: OP 5 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d122", '=', 1}}, "Algorithm 2: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d123", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 3: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d123", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 3: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d123", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 3: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d123", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 3: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d123", '=', 1}}, "Algorithm 3: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d123", '=', 1}}, "Algorithm 3: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d124", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 4: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d124", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 4: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op5", "mod", {{"d124", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 4: OP 1 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d124", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 4: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d124", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 4: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d124", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 4: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d124", '=', 1}}, "Algorithm 4: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d124", '=', 1}}, "Algorithm 4: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d125", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 5: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d125", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 5: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d125", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 5: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d125", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 5: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d125", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 5: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d125", '=', 1}}, "Algorithm 5: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d125", '=', 1}}, "Algorithm 5: OP 5 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d125", '=', 1}}, "Algorithm 5: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d126", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 6: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op2", "mod", {{"d126", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 6: OP 4 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op3", "mod", {{"d126", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 6: OP 4 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d126", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 6: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d126", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 6: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d126", '=', 1}}, "Algorithm 6: OP 2 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d126", '=', 1}}, "Algorithm 6: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d126", '=', 1}}, "Algorithm 6: OP 5 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d126", '=', 1}}, "Algorithm 6: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d127", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 7: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d127", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 7: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d127", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 7: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d127", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 7: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d127", '=', 1}}, "Algorithm 7: OP 3 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d127", '=', 1}}, "Algorithm 7: OP 5 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d127", '=', 1}}, "Algorithm 7: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d128", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 8: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op4", "mod", {{"d128", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 8: OP 3 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d128", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 8: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d128", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 8: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d128", '=', 1}}, "Algorithm 8: OP 2 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d128", '=', 1}}, "Algorithm 8: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op6", "mod", {{"d129", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 9: OP 1 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op6", "mod", {{"d129", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 9: OP 2 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op4", "mod", {{"d129", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 9: OP 3 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d129", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 9: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d129", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 9: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d129", '=', 1}}, "Algorithm 9: OP 6 is a carrier (Out Gain, Pan)",
                        "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d130", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 10: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op6", "mod", {{"d130", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 10: OP 3 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d130", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 10: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d130", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 10: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d130", '=', 1}},
                        "Algorithm 10: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d130", '=', 1}},
                        "Algorithm 10: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d131", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 11: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d131", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 11: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op5", "mod", {{"d131", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 11: OP 1 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d131", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 11: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d131", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 11: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d131", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 11: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d131", '=', 1}},
                        "Algorithm 11: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d131", '=', 1}},
                        "Algorithm 11: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d132", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 12: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op5", "mod", {{"d132", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 12: OP 3 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d132", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 12: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d132", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 12: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d132", '=', 1}},
                        "Algorithm 12: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d132", '=', 1}},
                        "Algorithm 12: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op6", "mod", {{"d133", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 13: OP 1 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d133", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 13: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op6", "mod", {{"d133", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 13: OP 3 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d133", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 13: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d133", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 13: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d134", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 14: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d134", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 14: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d134", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 14: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d134", '=', 1}},
                        "Algorithm 14: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d134", '=', 1}},
                        "Algorithm 14: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d134", '=', 1}},
                        "Algorithm 14: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d135", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 15: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d135", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 15: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op4", "mod", {{"d135", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 15: OP 2 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op5", "mod", {{"d135", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 15: OP 2 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op6", "mod", {{"d135", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 15: OP 2 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d135", '=', 1}},
                        "Algorithm 15: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d135", '=', 1}},
                        "Algorithm 15: OP 4 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d135", '=', 1}},
                        "Algorithm 15: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d135", '=', 1}},
                        "Algorithm 15: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d136", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 16: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op6", "mod", {{"d136", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 16: OP 3 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d136", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 16: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "op6", "mod", {{"d136", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 16: OP 5 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d136", '=', 1}},
                        "Algorithm 16: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d136", '=', 1}},
                        "Algorithm 16: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d137", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 17: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op4", "mod", {{"d137", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 17: OP 3 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op5", "mod", {{"d137", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 17: OP 3 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "op6", "mod", {{"d137", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 17: OP 3 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d137", '=', 1}},
                        "Algorithm 17: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d137", '=', 1}},
                        "Algorithm 17: OP 4 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d137", '=', 1}},
                        "Algorithm 17: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d137", '=', 1}},
                        "Algorithm 17: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d138", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 18: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "op3", "mod", {{"d138", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 18: OP 2 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d138", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 18: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d138", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 18: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d138", '=', 1}},
                        "Algorithm 18: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d138", '=', 1}},
                        "Algorithm 18: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d138", '=', 1}},
                        "Algorithm 18: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d139", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 19: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d139", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 19: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d139", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 19: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d139", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 19: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d139", '=', 1}},
                        "Algorithm 19: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d139", '=', 1}},
                        "Algorithm 19: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d139", '=', 1}},
                        "Algorithm 19: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d139", '=', 1}},
                        "Algorithm 19: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d140", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 20: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d140", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 20: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op5", "mod", {{"d140", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 20: OP 4 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "op6", "mod", {{"d140", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 20: OP 4 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d140", '=', 1}},
                        "Algorithm 20: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d140", '=', 1}},
                        "Algorithm 20: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d140", '=', 1}},
                        "Algorithm 20: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d140", '=', 1}},
                        "Algorithm 20: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d141", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 21: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d141", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 21: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d141", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 21: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op5", "mod", {{"d141", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 21: OP 1 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op6", "mod", {{"d141", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 21: OP 1 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d141", '=', 1}},
                        "Algorithm 21: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d141", '=', 1}},
                        "Algorithm 21: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d141", '=', 1}},
                        "Algorithm 21: OP 4 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d141", '=', 1}},
                        "Algorithm 21: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d141", '=', 1}},
                        "Algorithm 21: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op2", "mod", {{"d142", '=', 1}, {"d20", '>', 0}},
                        "Algorithm 22: OP 1 modulates OP 2 (OP 2 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op3", "mod", {{"d142", '=', 1}, {"d40", '>', 0}},
                        "Algorithm 22: OP 1 modulates OP 3 (OP 3 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op4", "mod", {{"d142", '=', 1}, {"d60", '>', 0}},
                        "Algorithm 22: OP 1 modulates OP 4 (OP 4 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op5", "mod", {{"d142", '=', 1}, {"d80", '>', 0}},
                        "Algorithm 22: OP 1 modulates OP 5 (OP 5 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "op6", "mod", {{"d142", '=', 1}, {"d100", '>', 0}},
                        "Algorithm 22: OP 1 modulates OP 6 (OP 6 In Gain)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d142", '=', 1}},
                        "Algorithm 22: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d142", '=', 1}},
                        "Algorithm 22: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d142", '=', 1}},
                        "Algorithm 22: OP 4 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d142", '=', 1}},
                        "Algorithm 22: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d142", '=', 1}},
                        "Algorithm 22: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op1", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 1 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op2", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 2 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op3", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 3 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op4", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 4 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op5", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 5 is a carrier (Out Gain, Pan)", "Algorithm")),
        onlyWhenOn(edge("op6", "out", "mix", "in", {{"d143", '=', 1}},
                        "Algorithm 23: OP 6 is a carrier (Out Gain, Pan)", "Algorithm")),
        edge("mix", "out", "vol", "in"),
        edge("vol", "out", "out", "in", {{"d146", '>', 0}}, "Volume"),
    };
    d.notes = {
        "only the selected algorithm's lines are drawn (Algorithm 0..23, the last one on wins)",
        "a click on an operator opens its OP page; Algorithm 13 is silent in Bristol (it mixes an unused buffer)"};
    return d;
}
