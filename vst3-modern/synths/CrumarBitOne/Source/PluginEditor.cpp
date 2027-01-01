/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginEditor.h"
#include "BitOneRange.h"
#include "BjKeyRegion.h"
#include "BitmapManifest.h"
#include "BjControls.h" // G43
#include "BjLog.h"

namespace {
// Extract the real Brighton XPM bitmaps (embedded via BinaryData)
// to a temp directory once; Brighton finds them under bitmaps/
// (root set with brightonSetHome(), G24). Returns
// the number verified on disk. The caller must check this:
// Brighton calls _exit(0) when a bitmap is missing, which kills
// the host DAW. Never call bjCreate() unless extraction is
// complete.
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
    root = bjCacheRoot().getChildFile("bristol-crumar-bit-one-brighton");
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

BitOneProcessor* g_processorForBrighton = nullptr;
void brightonCallback(int controller, int oper, int value, int chan)
{
    if (g_processorForBrighton != nullptr)
    {
        g_processorForBrighton->handleBrightonMsg(controller, oper, value, chan);
    }
}
} // namespace

BitOneEditor::BitOneEditor(BitOneProcessor& p) : AudioProcessorEditor(&p), processor_(p)
{
    bjLog("editor ctor: start");
    juce::File root;
    int extracted = extractBitmaps(root);
    // Host-protection guard: Brighton _exit(0)s the whole DAW if
    // a bitmap is missing. Only start Brighton complete.
    if (extracted == kNumBitmaps)
    {
        g_processorForBrighton = &processor_;
        bjSetMidiCallback(&brightonCallback);
        bjLog("editor ctor: bjInitSynth");
        bjInitSynth();
        bjLog("editor ctor: bjCreate");
        // Brighton configure loads slot 0 and shims every
        // address. Suppress those callbacks so they cannot
        // clobber host state; syncParamsToGui() injects host
        // differences into the panel scratchpads instead.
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
        startTimerHz(30);
    }
    bjLog("editor ctor: end");
}

BitOneEditor::~BitOneEditor()
{
    stopTimer();
    processor_.requestPanic(); // no stuck notes after editor close
    bjDestroy(brightonWin_);   // P4.4: torn down when the last editor closes
    if (g_processorForBrighton == &processor_)
    {
        g_processorForBrighton = nullptr;
    }
}

void BitOneEditor::paint(juce::Graphics& g)
{
    if (brightonWin_ == nullptr)
    {
        g.fillAll(juce::Colours::darkgrey);
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawFittedText("Bristol - Crumar Bit One: Brighton bitmaps failed to extract.\n"
                         "The synth still plays; see bristol-crumar-bit-one-log.txt in " +
                             bjCacheRoot().getFullPathName() + " (DiagLog build).",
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
                // Brighton framebuffer and JUCE Image::ARGB both
                // hold 0xAARRGGBB; copy straight through (forcing
                // opaque). Swapping R/B was the bluish-UI bug.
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
juce::Point<int> BitOneEditor::toBrighton(juce::Point<float> pos) const
{
    int w = 0, h = 0;
    bjFramebuffer(&w, &h);
    return {juce::jlimit(0, w - 1, (int) (pos.x * (float) w / (float) juce::jmax(1, getWidth()))),
            juce::jlimit(0, h - 1, (int) (pos.y * (float) h / (float) juce::jmax(1, getHeight())))};
}

// G29: the editor's size in physical pixels: component transforms, the desktop scale and the display's own
// scale (HiDPI); capped at 4x the native size. {0, 0} while there is nothing to render.
juce::Point<int> BitOneEditor::targetSize() const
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

void BitOneEditor::resized()
{
    // the timer applies the new size once it has settled
    pendingSince_ = juce::Time::getMillisecondCounter();
}

void BitOneEditor::applyPendingResize(bool now)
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

void BitOneEditor::mouseDown(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    applyPendingResize(true); // the click must hit the panel as drawn
    auto pt = toBrighton(e.position);
    pressPoint_ = pt;
    // Keyboard panel: x>=11, y>=238 in 788x350 pixels.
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

void BitOneEditor::mouseUp(const juce::MouseEvent& e)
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
        // to switch it off.
        bjMouse(brightonWin_, 0, pressPoint_.x, pressPoint_.y, 1);
        bjMouse(brightonWin_, 1, pressPoint_.x, pressPoint_.y, 1);
        pressWasKeyboard_ = false;
    }
    pollMemToParams();
    repaint();
}

void BitOneEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto pt = toBrighton(e.position);
    bjMouse(brightonWin_, 2, pt.x, pt.y, 1);
    repaint();
}

void BitOneEditor::mouseMove(const juce::MouseEvent& e)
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

// Brighton mem -> host params for values whose dispatch does not
// carry the full address value: panel globals and the extended
// addresses (stereo gains, flags) that live in synth mem.
void BitOneEditor::pollMemToParams()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    auto setHost = [this](const juce::String& id, float v) {
        if (auto* p = processor_.apvts.getParameter(id))
        {
            p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.0f, 1.0f, v)));
        }
    };
    // Mode buttons 200 (split) / 201 (layer).
    const float split = bjMemParam(200);
    const float layer = bjMemParam(201);
    if (split >= 0.0f && layer >= 0.0f)
    {
        const float mode = split > 0.5f ? 1.0f : layer > 0.5f ? 2.0f : 0.0f;
        auto it = lastSynced_.find("mem:keyMode");
        const float host = processor_.apvts.getRawParameterValue("keyMode")->load();
        if (it != lastSynced_.end() && std::abs(it->second - host) < 0.01f && std::abs(mode - host) > 0.01f)
        {
            setHost("keyMode", mode);
        }
        lastSynced_["mem:keyMode"] = processor_.apvts.getRawParameterValue("keyMode")->load();
    }
    struct Poll
    {
        const char* id;
        int mem;
    };
    static const Poll kPolls[] = {
        {"stereo", 202},  {"masterTune", 203}, {"volumeL", 206},
        {"volumeR", 207}, {"modSlider", 226},  {"bendSlider", 227},
    };
    for (const auto& poll : kPolls)
    {
        const float gui = bjMemParam(poll.mem);
        if (gui < 0.0f)
        {
            continue;
        }
        const float host = processor_.apvts.getRawParameterValue(poll.id)->load();
        const juce::String key = juce::String("mem:") + poll.id;
        auto it = lastSynced_.find(key);
        if (it != lastSynced_.end() && std::abs(it->second - host) < 0.001f && std::abs(gui - host) > 0.001f)
        {
            setHost(poll.id, gui);
        }
        lastSynced_[key] = processor_.apvts.getRawParameterValue(poll.id)->load();
    }
    // Extended addresses in lower synth mem (100..199): memory
    // loads and extended entry write them there; mirror to host
    // so stereo/flag logic and state stay current. Only when the
    // panel value changed since last poll, so host automation
    // waiting for injection is not clobbered.
    for (int addr = 100; addr < 200; ++addr)
    {
        const float gui = bjMemParam(addr);
        if (gui < 0.0f || gui > 1.0f)
        {
            continue;
        }
        const juce::String key = "ext:" + juce::String(addr);
        auto it = lastSynced_.find(key);
        if (it == lastSynced_.end())
        {
            lastSynced_[key] = gui;
            continue;
        }
        if (std::abs(it->second - gui) > 0.0001f)
        {
            lastSynced_[key] = gui;
            setHost("a_p" + juce::String(addr), gui);
            processor_.panelSyncDone(0, addr, gui);
        }
    }
}

void BitOneEditor::syncParamsToGui()
{
    if (brightonWin_ == nullptr)
    {
        return;
    }
    pollMemToParams();
    processor_.syncingToGui = true;
    // Panel globals.
    auto syncGlobal = [this](const char* id, int device) {
        const float v = processor_.apvts.getRawParameterValue(id)->load();
        auto it = lastSynced_.find(id);
        if (it == lastSynced_.end() || std::abs(it->second - v) > 0.001f)
        {
            bjSetDevice(brightonWin_, device, v);
            lastSynced_[id] = v;
        }
    };
    const float mode = processor_.apvts.getRawParameterValue("keyMode")->load();
    auto itMode = lastSynced_.find("keyMode");
    if (itMode == lastSynced_.end() || std::abs(itMode->second - mode) > 0.01f)
    {
        if ((int) mode == 1)
        {
            bjSetDevice(brightonWin_, 200, 1.0f);
        }
        else if ((int) mode == 2)
        {
            bjSetDevice(brightonWin_, 201, 1.0f);
        }
        else
        {
            bjSetDevice(brightonWin_, 200, 0.0f);
            bjSetDevice(brightonWin_, 201, 0.0f);
        }
        lastSynced_["keyMode"] = mode;
    }
    syncGlobal("stereo", 202);
    syncGlobal("masterTune", 203);
    syncGlobal("volumeL", 206);
    syncGlobal("volumeR", 207);
    syncGlobal("modSlider", 226);
    syncGlobal("bendSlider", 227);
    // Address values through the data-entry path. Upper-layer
    // injection needs split/layer mode (panel refuses upper
    // selection in single mode); leave those pending.
    int layers[400];
    int addrs[400];
    float values[400];
    const int n = processor_.pendingPanelSync(layers, addrs, values);
    int currentLayer = -1;
    for (int i = 0; i < n; ++i)
    {
        if (layers[i] == 1 && processor_.keyMode() == 0)
        {
            continue;
        }
        if (layers[i] != currentLayer)
        {
            bjSetDevice(brightonWin_, layers[i] == 1 ? 221 : 220, 1.0f);
            currentLayer = layers[i];
        }
        bjSetDevice(brightonWin_, addrs[i], 1.0f); // select address
        bjSetDevice(brightonWin_, 208, values[i]); // entry pot
        processor_.panelSyncDone(layers[i], addrs[i], values[i]);
    }
    if (n > 0)
    {
        bjSetMemParam(0, 0.0f); // exit extended entry flag
    }
    processor_.syncingToGui = false;
}

void BitOneEditor::timerCallback()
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

// P4.7 presets (user 2026-12-22): a memory into the lower layer (a_p, as a Load click with Lower selected); a memory
// saved as split/double with a peer: that mode and the peer into the upper layer (b_p, as the Load double click);
// otherwise mode Single. Shim bjMemoryLoadViaPanel does the same through the panel.
namespace {
constexpr int kB1Inactive = 0x001, kB1InheritPri = 0x002, kB1InactivePeer = 0x004, kB1UsePri = 0x008, kB1NoLoad = 0x040,
              kB1Inherit120 = 0x080, kB1Inherit121 = 0x100, kB1Inherit122 = 0x200;
}

std::vector<bj::PresetMapEntry> brisbanePresetMap()
{
    std::vector<bj::PresetMapEntry> m;
    for (int a = 0; a < 200; ++a)
    {
        m.push_back({"a_p" + juce::String(a), 0, a});
    }
    return m;
}

// bitoneMemoryShim of the lower layer: addresses 189..0, not inactive, not no-load
int brisbanePresetDeviceOf(int index, float, int* panel, int* device)
{
    if (index < 0 || index >= 190 || (kBitOneRange[index].flags & (kB1Inactive | kB1NoLoad)) != 0)
    {
        return 0;
    }
    *panel = 0;
    *device = index;
    return 1;
}

std::vector<juce::String> brisbanePresetExtraParams()
{
    std::vector<juce::String> r{"keyMode"};
    for (int a = 0; a < 100; ++a)
    {
        r.push_back("b_p" + juce::String(a));
    }
    return r;
}

void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set)
{
    const int mode = (int) slot[196];
    const float* peer = mode >= 1 && mode <= 2 ? bjMemoryPeek((int) slot[198]) : nullptr;
    if (peer == nullptr)
    {
        set("keyMode", 0.0f); // Single
        return;
    }
    set("keyMode", (float) mode);
    // the upper load (bitoneMemoryShim + bitoneEntryPot while loading, entry Upper): addresses 99..0; the primary
    // (lower) value for inherit/use-primary addresses, and for inherit-120/121/122 ones while that lower DE is 0
    for (int a = 0; a < 100; ++a)
    {
        const int f = kBitOneRange[a].flags;
        if ((f & (kB1Inactive | kB1NoLoad | kB1InactivePeer)) != 0)
        {
            continue;
        }
        float v = (f & (kB1InheritPri | kB1UsePri)) != 0 ? slot[a] : peer[a];
        const int de = (f & kB1Inherit120) != 0   ? 120
                       : (f & kB1Inherit121) != 0 ? 121
                       : (f & kB1Inherit122) != 0 ? 122
                                                  : 0;
        if (de != 0 ? slot[de] == 0.0f : (f & kB1InheritPri) != 0)
        {
            v = slot[a];
        }
        set(("b_p" + juce::String(a)).toRawUTF8(), juce::jlimit(0.0f, 1.0f, v));
    }
}

// G45 Save as: key mode as bitoneMemoryShim's save (SAVE_MODE 196, SAVE_PEER 198: -1 in Single; the companion sets
// the peer in Split/Double)
void brisbanePresetCaptureExtra(float* slot, const std::function<float(const char*)>& get)
{
    slot[196] = (float) juce::jlimit(0, 2, (int) get("keyMode"));
    slot[198] = -1.0f;
}

// P4.7 S-V20: the Schematic view's routing: per layer (Lower, Upper) the voice of voice/voices/bitone_voice.cpp.
// Parameter ids are the data-entry addresses (a_pN lower, b_pN upper); the Simple view groups them by module (names: BitOneNames.h).
bj::schematic::Diagram brisbaneSchematic()
{
    using namespace bj::schematic;
    using U = bj::modules::Unit;
    Diagram d;
    d.name = "Bit One";
    d.blocks = {
        block("keys", "KEYS", U::Other, Shape::Keys, 0.0f, 4.4f, {}, {"pitch", "gate"}, "General"),
        block("l_lfo1", "LFO 1", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate"}, {"out"}, "LFO 1", "Lower"),
        block("l_lfo2", "LFO 2", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {"gate"}, {"out"}, "LFO 2", "Lower"),
        block("l_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF", "Lower"),
        block("l_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 7.2f, {}, {"out"}, "NOISE", "Lower"),
        block("l_dco1", "DCO 1", U::Vco, Shape::Triangle, 6.8f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1",
              "Lower"),
        block("l_dco2", "DCO 2", U::Vco, Shape::Triangle, 6.8f, 3.4f, {"pitch", "fm", "pwm", "x-fm", "sync"}, {"out"},
              "VCO 2", "Lower"),
        block("l_mix", "MIXER", U::Mix, Shape::Triangle, 10.4f, 1.4f, {"dco 1", "dco 2", "noise"}, {"out"}, "VCO 1",
              "Lower"),
        block("l_vcf", "VCF", U::Vcf, Shape::Triangle, 13.6f, 1.0f, {"in", "env", "lfo 1", "lfo 2", "key"}, {"out"},
              "VCF", "Lower"),
        block("l_aenv", "ENV VCA", U::Env, Shape::Env, 13.6f, 5.0f, {"gate"}, {"out"}, "ENV VCA", "Lower"),
        block("l_vca", "VCA", U::Vca, Shape::Triangle, 16.8f, 1.4f, {"in", "env", "lfo 1", "lfo 2"}, {"out"}, "VCA",
              "Lower"),
        block("u_lfo1", "LFO 1", U::Lfo, Shape::Triangle, 3.2f, 0.0f, {"gate"}, {"out"}, "LFO 1", "Upper"),
        block("u_lfo2", "LFO 2", U::Lfo, Shape::Triangle, 3.2f, 2.4f, {"gate"}, {"out"}, "LFO 2", "Upper"),
        block("u_fenv", "ENV VCF", U::Env, Shape::Env, 3.2f, 4.8f, {"gate"}, {"out"}, "ENV VCF", "Upper"),
        block("u_noise", "NOISE", U::Noise, Shape::Noise, 3.2f, 7.2f, {}, {"out"}, "NOISE", "Upper"),
        block("u_dco1", "DCO 1", U::Vco, Shape::Triangle, 6.8f, 0.0f, {"pitch", "fm", "pwm"}, {"out"}, "VCO 1",
              "Upper"),
        block("u_dco2", "DCO 2", U::Vco, Shape::Triangle, 6.8f, 3.4f, {"pitch", "fm", "pwm", "x-fm", "sync"}, {"out"},
              "VCO 2", "Upper"),
        block("u_mix", "MIXER", U::Mix, Shape::Triangle, 10.4f, 1.4f, {"dco 1", "dco 2", "noise"}, {"out"}, "VCO 1",
              "Upper"),
        block("u_vcf", "VCF", U::Vcf, Shape::Triangle, 13.6f, 1.0f, {"in", "env", "lfo 1", "lfo 2", "key"}, {"out"},
              "VCF", "Upper"),
        block("u_aenv", "ENV VCA", U::Env, Shape::Env, 13.6f, 5.0f, {"gate"}, {"out"}, "ENV VCA", "Upper"),
        block("u_vca", "VCA", U::Vca, Shape::Triangle, 16.8f, 1.4f, {"in", "env", "lfo 1", "lfo 2"}, {"out"}, "VCA",
              "Upper"),
        block("out", "OUT", U::Other, Shape::Out, 20.0f, 1.9f, {"lower", "upper"}, {}, "OUT"),
    };
    d.blocks.back().output = true;
    d.edges = {
        edge("keys", "pitch", "l_dco1", "pitch", {}),
        edge("keys", "pitch", "l_dco2", "pitch", {}),
        edge("keys", "gate", "l_fenv", "gate", {}),
        edge("keys", "gate", "l_aenv", "gate", {}),
        edge("keys", "gate", "l_lfo1", "gate", {}),
        edge("keys", "gate", "l_lfo2", "gate", {}),
        edge("l_lfo1", "out", "l_dco1", "fm", {{"a_p4", '>', 0}}, "LFO 1 to DCO 1 (004)", "LFO 1"),
        edge("l_lfo1", "out", "l_dco2", "fm", {{"a_p5", '>', 0}}, "LFO 1 to DCO 2 (005)", "LFO 1"),
        edge("l_lfo1", "out", "l_vcf", "lfo 1", {{"a_p6", '>', 0}}, "LFO 1 to VCF (006)", "LFO 1"),
        edge("l_lfo1", "out", "l_vca", "lfo 1", {{"a_p7", '>', 0}}, "LFO 1 to VCA (007)", "LFO 1"),
        edge("l_lfo2", "out", "l_dco1", "fm", {{"a_p56", '>', 0}}, "LFO 2 to DCO 1 (056)", "LFO 2"),
        edge("l_lfo2", "out", "l_dco2", "fm", {{"a_p57", '>', 0}}, "LFO 2 to DCO 2 (057)", "LFO 2"),
        edge("l_lfo2", "out", "l_vcf", "lfo 2", {{"a_p58", '>', 0}}, "LFO 2 to VCF (058)", "LFO 2"),
        edge("l_lfo2", "out", "l_vca", "lfo 2", {{"a_p59", '>', 0}}, "LFO 2 to VCA (059)", "LFO 2"),
        edge("l_lfo1", "out", "l_dco1", "pwm", {{"a_p82", '>', 0}}, "LFO 1 PWM DCO 1 (082)", "LFO 1"),
        edge("l_lfo1", "out", "l_dco2", "pwm", {{"a_p83", '>', 0}}, "LFO 1 PWM DCO 2 (083)", "LFO 1"),
        edge("l_lfo2", "out", "l_dco1", "pwm", {{"a_p88", '>', 0}}, "LFO 2 PWM DCO 1 (088)", "LFO 2"),
        edge("l_lfo2", "out", "l_dco2", "pwm", {{"a_p89", '>', 0}}, "LFO 2 PWM DCO 2 (089)", "LFO 2"),
        edge("l_fenv", "out", "l_dco1", "pwm", {{"a_p93", '>', 0}}, "Env PWM DCO 1 (093)", "VCF"),
        edge("l_fenv", "out", "l_dco2", "pwm", {{"a_p94", '>', 0}}, "Env PWM DCO 2 (094)", "VCF"),
        edge("l_dco1", "out", "l_dco2", "x-fm", {{"a_p77", '>', 0}}, "FM DCO 1 to DCO 2 (077)", "VCO 2"),
        edge("l_dco1", "out", "l_dco2", "sync", {{"a_p78", '>', 0}}, "Sync DCO 2 to DCO 1 (078)", "VCO 2"),
        edge("l_dco1", "out", "l_mix", "dco 1", {{"a_p98", '>', 0}}, "DCO 1 mix (098)", "VCO 1"),
        edge("l_noise", "out", "l_mix", "noise", {{"a_p34", '>', 0}}, "Noise mix (034)", "NOISE"),
        edge("l_dco2", "out", "l_mix", "dco 2"),
        edge("l_mix", "out", "l_vcf", "in"),
        edge("l_fenv", "out", "l_vcf", "env", {{"a_p21", '>', 0}}, "Filter env mod (021); Env Invert (023)", "VCF"),
        edge("keys", "pitch", "l_vcf", "key", {{"a_p18", '>', 0}}, "Key tracking (018)", "VCF"),
        edge("l_vcf", "out", "l_vca", "in"),
        edge("l_aenv", "out", "l_vca", "env"),
        edge("l_vca", "out", "out", "lower", {}, "Volume L / R, Stereo"),
        edge("keys", "pitch", "u_dco1", "pitch", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("keys", "pitch", "u_dco2", "pitch", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("keys", "gate", "u_fenv", "gate", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("keys", "gate", "u_aenv", "gate", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("keys", "gate", "u_lfo1", "gate", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("keys", "gate", "u_lfo2", "gate", {{"keyMode", '!', 0}},
             "Key Mode Split or Double: the upper layer plays"),
        edge("u_lfo1", "out", "u_dco1", "fm", {{"b_p4", '>', 0}}, "LFO 1 to DCO 1 (004)", "LFO 1"),
        edge("u_lfo1", "out", "u_dco2", "fm", {{"b_p5", '>', 0}}, "LFO 1 to DCO 2 (005)", "LFO 1"),
        edge("u_lfo1", "out", "u_vcf", "lfo 1", {{"b_p6", '>', 0}}, "LFO 1 to VCF (006)", "LFO 1"),
        edge("u_lfo1", "out", "u_vca", "lfo 1", {{"b_p7", '>', 0}}, "LFO 1 to VCA (007)", "LFO 1"),
        edge("u_lfo2", "out", "u_dco1", "fm", {{"b_p56", '>', 0}}, "LFO 2 to DCO 1 (056)", "LFO 2"),
        edge("u_lfo2", "out", "u_dco2", "fm", {{"b_p57", '>', 0}}, "LFO 2 to DCO 2 (057)", "LFO 2"),
        edge("u_lfo2", "out", "u_vcf", "lfo 2", {{"b_p58", '>', 0}}, "LFO 2 to VCF (058)", "LFO 2"),
        edge("u_lfo2", "out", "u_vca", "lfo 2", {{"b_p59", '>', 0}}, "LFO 2 to VCA (059)", "LFO 2"),
        edge("u_lfo1", "out", "u_dco1", "pwm", {{"b_p82", '>', 0}}, "LFO 1 PWM DCO 1 (082)", "LFO 1"),
        edge("u_lfo1", "out", "u_dco2", "pwm", {{"b_p83", '>', 0}}, "LFO 1 PWM DCO 2 (083)", "LFO 1"),
        edge("u_lfo2", "out", "u_dco1", "pwm", {{"b_p88", '>', 0}}, "LFO 2 PWM DCO 1 (088)", "LFO 2"),
        edge("u_lfo2", "out", "u_dco2", "pwm", {{"b_p89", '>', 0}}, "LFO 2 PWM DCO 2 (089)", "LFO 2"),
        edge("u_fenv", "out", "u_dco1", "pwm", {{"b_p93", '>', 0}}, "Env PWM DCO 1 (093)", "VCF"),
        edge("u_fenv", "out", "u_dco2", "pwm", {{"b_p94", '>', 0}}, "Env PWM DCO 2 (094)", "VCF"),
        edge("u_dco1", "out", "u_dco2", "x-fm", {{"b_p77", '>', 0}}, "FM DCO 1 to DCO 2 (077)", "VCO 2"),
        edge("u_dco1", "out", "u_dco2", "sync", {{"b_p78", '>', 0}}, "Sync DCO 2 to DCO 1 (078)", "VCO 2"),
        edge("u_dco1", "out", "u_mix", "dco 1", {{"b_p98", '>', 0}}, "DCO 1 mix (098)", "VCO 1"),
        edge("u_noise", "out", "u_mix", "noise", {{"b_p34", '>', 0}}, "Noise mix (034)", "NOISE"),
        edge("u_dco2", "out", "u_mix", "dco 2"),
        edge("u_mix", "out", "u_vcf", "in"),
        edge("u_fenv", "out", "u_vcf", "env", {{"b_p21", '>', 0}}, "Filter env mod (021); Env Invert (023)", "VCF"),
        edge("keys", "pitch", "u_vcf", "key", {{"keyMode", '!', 0}, {"b_p18", '>', 0}}, "Key tracking (018)", "VCF"),
        edge("u_vcf", "out", "u_vca", "in"),
        edge("u_aenv", "out", "u_vca", "env"),
        edge("u_vca", "out", "out", "upper", {}, "Volume L / R, Stereo"),
    };
    d.notes = {"the layer buttons show the Lower or Upper layer; the numbers are the data-entry addresses",
               "Key Mode: Single plays the lower layer, Split and Double add the upper"};
    return d;
}
