// BjPresets.h — Brisbane P4.7 (Spec S-V19): the Bristol memories (the panels' program switchers) as a preset list for
// the Simple view. The memories live in the synth's Brighton shim (1000 slots of device values, factory ones seeded
// from the Bristol .mem files, user ones saved with the host state). Bristol memories have no names: "Memory 012".
//
// Loading without the Brighton panel: every slot value is a panel device value. Which device: Bristol's loadMemory
// walk over the panels (the shim's bjMemoryDeviceOf, vst3-modern/brighton/bj_memory.c: memory index -> panel, device;
// without it memory index = device index of panel 0). The editor's kDeviceSync table (parameter -> panel, device,
// scale) gives the way back:
//   parameter = device / scale in the parameter's own range (stepped controls store their position, 0..5), or for a
//   scale < 0 (inverted switch) parameter = device > 0.5 ? 0 : 1.
// With the panel open, loadViaPanel() runs Brighton's own loadMemory (the panel's callbacks set the parameters, as
// a click on the panel's Load does); the selftest (T-V46) loads each factory memory both ways and compares.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <functional>
#include <vector>

namespace bj {

struct PresetMapEntry
{
    juce::String param;
    int panel = 0; // tables without a panel field: panel 0 (bjSetDevice)
    int device = 0;
    float scale = 1.0f;
    bool invert = false;
};

// Simple view On/Off (S-V21, BjRadio.h SwitchParams): the parameters of a preset map whose panel device is a
// two-state button (isSwitch = the shim's bjDeviceIsSwitch).
inline juce::StringArray switchParamsFrom(const std::vector<PresetMapEntry>& map, int (*isSwitch)(int, int))
{
    juce::StringArray ids;
    for (const auto& e : map)
    {
        if (isSwitch(e.panel, e.device) != 0)
        {
            ids.addIfNotAlreadyThere(e.param);
        }
    }
    return ids;
}

// From an editor's kDeviceSync table, whatever its fields: param, device, and optionally panel (missing = 0),
// scale (missing = 1, < 0 = inverted switch).
template <class T, size_t N> std::vector<PresetMapEntry> presetMap(const T (&table)[N])
{
    std::vector<PresetMapEntry> r;
    for (const auto& e : table)
    {
        PresetMapEntry m;
        if constexpr (requires { e.panel; })
        {
            m.panel = e.panel;
        }
        m.param = e.param;
        m.device = e.device;
        if constexpr (requires { e.scale; })
        {
            m.invert = e.scale < 0.0f;
            m.scale = m.invert || e.scale == 0.0f ? 1.0f : e.scale;
        }
        r.push_back(m);
    }
    return r;
}

// What a synth's shim offers (C functions of its BrightonShim.c)
struct PresetBackend
{
    void (*seed)() = nullptr;                              // factory memories into empty slots
    void (*exportSlots)(float*, unsigned char*) = nullptr; // all slots + occupied flags
    int (*loadViaPanel)(int slot) = nullptr;               // Brighton loadMemory; -1 without a panel
    int slots = 1000, active = 0;                          // slots, device values per slot
    std::function<std::vector<PresetMapEntry>()> map;      // from the editor's kDeviceSync
    int (*deviceOf)(int index, float value, int* panel, int* device) = nullptr; // bj_memory.c walk; null: panel 0
    // the optional members have {} initializers: synths that leave them out need no -Wmissing-field-initializers
    // optional, after the map: what the panel's Load does besides the device walk (e.g. OB-X sends the stored PW to
    // the engine); set(param, value in the parameter's units). extraParams: compared by the selftest too.
    std::function<void(const float* slot, const std::function<void(const char*, float)>& set)> extra{};
    std::vector<juce::String> extraParams{};
    // optional: called with true before load() sets the parameters and with false after (G33: Bit One applies a
    // memory's parameter batch as Bristol's load does, without the interactive side effects)
    std::function<void(bool start)> loadPhase{};
};

class Presets
{
public:
    Presets(juce::AudioProcessorValueTreeState& s, PresetBackend b) : state_(s), b_(std::move(b)) {}

    bool available() const { return b_.exportSlots != nullptr && b_.map != nullptr && b_.active > 0; }

    // occupied slots, after seeding the factory ones
    std::vector<int> list()
    {
        std::vector<int> r;
        if (!available())
        {
            return r;
        }
        if (b_.seed)
        {
            b_.seed();
        }
        refresh();
        for (int i = 0; i < b_.slots; ++i)
        {
            if (occ_[(size_t) i])
            {
                r.push_back(i);
            }
        }
        return r;
    }

    static juce::String name(int slot) { return "Memory " + juce::String(slot).paddedLeft('0', 3); }

    // apply a slot to the host parameters (no panel needed); false if empty
    bool load(int slot)
    {
        if (!available() || slot < 0 || slot >= b_.slots)
        {
            return false;
        }
        refresh();
        if (!occ_[(size_t) slot])
        {
            return false;
        }
        const float* v = &slots_[(size_t) slot * (size_t) b_.active];
        if (b_.loadPhase)
        {
            b_.loadPhase(true);
        }
        if (map_.empty())
        {
            map_ = b_.map();
        }
        for (int i = 0; i < b_.active; ++i)
        {
            const float d = v[i];
            if (!std::isfinite(d)) // withdrawn devices in factory files (HammondB3 shim skips them too)
            {
                continue;
            }
            int panel = 0, device = i;
            if (b_.deviceOf != nullptr && b_.deviceOf(i, d, &panel, &device) == 0)
            {
                continue; // Bristol sets no device for this value
            }
            for (auto& m : map_)
            {
                if (m.panel == panel && m.device == device)
                {
                    apply(m, d);
                }
            }
        }
        if (b_.extra)
        {
            b_.extra(v, [this](const char* id, float x) {
                PresetMapEntry m;
                m.param = id;
                apply(m, x);
            });
        }
        if (b_.loadPhase)
        {
            b_.loadPhase(false);
        }
        state_.state.setProperty("bjPreset", slot, nullptr);
        return true;
    }

private:
    void apply(const PresetMapEntry& m, float d)
    {
        auto* p = state_.getParameter(m.param);
        if (p == nullptr)
        {
            return;
        }
        // stepped panel controls keep their position (0..5) in the memory: the parameter's own range converts
        const float x =
            m.invert
                ? (d > 0.5f ? 0.0f : 1.0f)
                : juce::jlimit(0.0f, 1.0f, p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(d / m.scale)));
        p->beginChangeGesture();
        p->setValueNotifyingHost(x);
        p->endChangeGesture();
    }

public:
    bool loadViaPanel(int slot) { return b_.loadViaPanel != nullptr && b_.loadViaPanel(slot) == 0; }

    int current() const { return (int) state_.state.getProperty("bjPreset", -1); }

    // T-V46: with the Classic panel open, load each occupied slot (at most maxSlots) through the panel and through
    // load(); every mapped parameter must agree within tol. Restores the parameters. Returns mismatching slots.
    int selftest(juce::String& log, int maxSlots = 64, float tol = 0.011f)
    {
        if (map_.empty() && b_.map)
        {
            map_ = b_.map();
        }
        std::vector<juce::String> ids;
        for (auto& m : map_)
        {
            ids.push_back(m.param);
        }
        for (auto& id : b_.extraParams)
        {
            ids.push_back(id);
        }
        std::vector<float> before;
        for (auto& id : ids)
        {
            before.push_back(value(id));
        }
        int bad = 0, n = 0;
        // a mapped id that is no parameter would compare 0 with 0 (an empty pass)
        for (auto& id : ids)
        {
            if (state_.getParameter(id) == nullptr)
            {
                log << "BRISBANE_PRESET_MISSING " << id << "\n";
                bad = 1;
            }
        }
        for (int slot : list())
        {
            if (n++ >= maxSlots)
            {
                break;
            }
            if (!loadViaPanel(slot))
            {
                log << "slot " << slot << ": panel load failed\n";
                bad++;
                continue;
            }
            std::vector<float> a;
            for (auto& id : ids)
            {
                a.push_back(value(id));
            }
            load(slot);
            juce::String diffs;
            for (size_t i = 0; i < ids.size(); ++i)
            {
                const float b = value(ids[i]);
                if (std::abs(a[i] - b) > tol)
                {
                    diffs << " " << ids[i] << "=" << juce::String(a[i], 3) << "/" << juce::String(b, 3);
                }
            }
            if (diffs.isNotEmpty())
            {
                bad++;
                log << "BRISBANE_PRESET_DIFF " << name(slot) << " (panel/simple):" << diffs << "\n";
            }
        }
        for (size_t i = 0; i < ids.size(); ++i)
        {
            if (auto* p = state_.getParameter(ids[i]))
            {
                p->setValueNotifyingHost(before[i]);
            }
        }
        state_.state.removeProperty("bjPreset", nullptr);
        log << "checked " << juce::jmin(n, maxSlots) << " memories, " << (int) ids.size() << " mapped parameters\n";
        return bad;
    }

private:
    float value(const juce::String& id) const
    {
        auto* p = state_.getParameter(id);
        return p ? p->getValue() : 0.0f;
    }
    void refresh()
    {
        slots_.resize((size_t) b_.slots * (size_t) b_.active);
        occ_.resize((size_t) b_.slots);
        b_.exportSlots(slots_.data(), occ_.data());
    }

    juce::AudioProcessorValueTreeState& state_;
    PresetBackend b_;
    std::vector<float> slots_;
    std::vector<unsigned char> occ_;
    std::vector<PresetMapEntry> map_;
};

} // namespace bj
