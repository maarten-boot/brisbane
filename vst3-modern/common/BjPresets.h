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
// G45 "Save as" by name: the slot shown in the box (or slot 0) as the base, the mapped host parameters written over
// it (the inverse of load), stored with the shim's bjMemoryImport into the next free slot or a named one; names
// in the state (child BjPresetNames: slot -> name). Unnamed slots (factory, or saved with the panel) stay as they are.
// G44: a synth may name its memories from their values (setAutoName: organ drawbars "88 8000 000", Solina registers);
// a user name wins, then the auto name, then "Memory 012". Auto names are not stored and never block Save as.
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
    // optional: the inverse of extra for Save as: writes what extra reads into the slot image; get(param) = the
    // parameter's value in its units (OB-X PW raw, buttons, mode; Bit One key mode)
    std::function<void(float* slot, const std::function<float(const char*)>& get)> captureExtra{};
};

// G44 organ names: drawbar digits from memory values first..first+n-1 (0..8, Hammond 0..7), a space after each
// group size in `groups` ({2, 4, 3}: "88 8000 000"); a value outside 0..9 gives "?".
inline juce::String drawbarDigits(const float* v, int first, int n, std::initializer_list<int> groups)
{
    juce::String s;
    int i = 0;
    for (int g : groups)
    {
        if (s.isNotEmpty())
        {
            s << " ";
        }
        for (int k = 0; k < g && i < n; ++k, ++i)
        {
            const int d = (int) std::lround(v[first + i]);
            s << (d >= 0 && d <= 9 ? juce::String(d) : juce::String("?"));
        }
    }
    return s;
}

// G44: player names for famous upper-manual registrations ("88 8000 000"), exact match only. Source list: the
// Hammond-Leslie FAQ (user 2026-12-30). Empty until the list is in (the FAQ could not be fetched); "" = no name.
inline juce::String organPlayer(const juce::String& upper)
{
    struct Entry
    {
        const char* bars;
        const char* who;
    };
    static const Entry kPlayers[] = {
        {"", ""}, // filled from the FAQ list
    };
    for (const auto& e : kPlayers)
    {
        if (upper == e.bars && *e.who != 0)
        {
            return e.who;
        }
    }
    return {};
}

// G44: "88 8000 000 | 00 8400 000" (upper | lower), the player's name first when the upper manual matches
inline juce::String organName(const juce::String& upper, const juce::String& lower = {})
{
    const auto who = organPlayer(upper);
    juce::String s = who.isEmpty() ? upper : who + " " + upper;
    if (lower.isNotEmpty())
    {
        s << " | " << lower;
    }
    return s;
}

class Presets
{
public:
    // G45: importSlots = the shim's bjMemoryImport (Save as), lastLoad = bj_memory.c's bjMemoryLastLoad (the box
    // follows the panel's own Load); null: no Save as / no following
    Presets(juce::AudioProcessorValueTreeState& s, PresetBackend b,
            void (*importSlots)(const float*, const unsigned char*) = nullptr, int (*lastLoad)(int*) = nullptr)
        : state_(s), b_(std::move(b)), import_(importSlots), lastLoad_(lastLoad)
    {}

    bool available() const { return b_.exportSlots != nullptr && b_.map != nullptr && b_.active > 0; }

    // G45: what the synth's own Save does to the memory besides copying the panel (SID: memory 109 = 1, new layout)
    void setSaveFixup(std::function<void(float*)> f) { saveFixup_ = std::move(f); }
    bool canSave() const { return available() && import_ != nullptr; }

    // G45 (J8): a sound over two memories (lower layer + linked upper layer). Save as puts the second one into another
    // free slot, named "<name> <suffix>"; fill(main, mainSlot, companion, companionSlot) fills the companion image
    // (a copy of the main one) and links the two; false: this sound needs none (Bit One Single), slot stays free.
    void setSaveCompanion(std::function<bool(float*, int, float*, int)> fill, const juce::String& suffix)
    {
        companion_ = std::move(fill);
        companionSuffix_ = suffix;
    }
    // G45: the Save as selftest moves the compared continuous parameters before saving (J8, SID, OB-Xa, Bit One)
    void setStrictSaveTest(bool on) { strictSave_ = on; }
    // G45: parameters the panel's load derives from others (SID Poly-1 voices 2/3 follow voice 1, OB-Xa PW knob =
    // osc 1 PW): the Save as selftest neither moves nor compares them
    void setSaveDerived(juce::StringArray ids) { derived_ = std::move(ids); }

    // G44: a name from the memory's own values (drawbars, registers); empty: none
    void setAutoName(std::function<juce::String(const float* slot)> f) { autoName_ = std::move(f); }

    // "012 My lead" (user name), "012 88 8000 000 | 00 8400 000" (G44 auto name), else "Memory 012"
    juce::String label(int slot) const
    {
        auto n = userName(slot);
        if (n.isEmpty() && autoName_ && slot >= 0 && (size_t) (slot + 1) * (size_t) b_.active <= slots_.size())
        {
            n = autoName_(slots_.data() + (size_t) slot * (size_t) b_.active);
        }
        return n.isEmpty() ? name(slot) : juce::String(slot).paddedLeft('0', 3) + " " + n;
    }
    juce::String userName(int slot) const
    {
        return names().getChildWithProperty("slot", slot).getProperty("name").toString();
    }

    // Save the current sound as `newName`: into `slot` when it is a named (user) slot, else the next free slot.
    // Returns the slot, -1 if none is free or saving is not possible.
    int saveAs(const juce::String& newName, int slot = -1)
    {
        if (!canSave() || newName.trim().isEmpty())
        {
            return -1;
        }
        refresh();
        if (slot < 0 || slot >= b_.slots || userName(slot).isEmpty())
        {
            slot = -1;
            for (int i = 1; i < b_.slots && slot < 0; ++i) // slot 0 is the default panel
            {
                slot = occ_[(size_t) i] ? -1 : i;
            }
            if (slot < 0)
            {
                return -1;
            }
        }
        int base = current();
        if (base < 0 || base >= b_.slots || !occ_[(size_t) base])
        {
            base = 0;
        }
        std::vector<float> v(slots_.begin() + (std::ptrdiff_t) ((size_t) base * (size_t) b_.active),
                             slots_.begin() + (std::ptrdiff_t) ((size_t) (base + 1) * (size_t) b_.active));
        if (!occ_[(size_t) base])
        {
            std::fill(v.begin(), v.end(), 0.0f);
        }
        capture(v);
        fixedParams_.clear();
        if (saveFixup_)
        {
            const auto before = v;
            saveFixup_(v.data());
            for (int i = 0; i < b_.active; ++i)
            {
                int panel = 0, device = i;
                if (std::abs(v[(size_t) i] - before[(size_t) i]) > 1.0e-6f &&
                    (b_.deviceOf == nullptr || b_.deviceOf(i, v[(size_t) i], &panel, &device) != 0))
                {
                    for (auto& m : map_)
                    {
                        if (m.panel == panel && m.device == device)
                        {
                            fixedParams_.add(m.param);
                        }
                    }
                }
            }
        }
        lastCompanion_ = -1;
        if (companion_)
        {
            // Overwrite: the slot's own companion again; else a free slot
            int comp = (int) names().getChildWithProperty("slot", slot).getProperty("companion", -1);
            if (comp < 0 || comp >= b_.slots || comp == slot || userName(comp).isEmpty())
            {
                comp = -1;
                for (int i = 1; i < b_.slots && comp < 0; ++i)
                {
                    comp = occ_[(size_t) i] || i == slot ? -1 : i;
                }
            }
            if (comp < 0)
            {
                return -1;
            }
            std::vector<float> c = v;
            if (companion_(v.data(), slot, c.data(), comp))
            {
                std::copy(c.begin(), c.end(), slots_.begin() + (std::ptrdiff_t) ((size_t) comp * (size_t) b_.active));
                occ_[(size_t) comp] = 1;
                lastCompanion_ = comp;
            }
        }
        std::copy(v.begin(), v.end(), slots_.begin() + (std::ptrdiff_t) ((size_t) slot * (size_t) b_.active));
        occ_[(size_t) slot] = 1;
        import_(slots_.data(), occ_.data());
        auto tree = names(true);
        auto nameSlot = [&tree](int s, const juce::String& n) {
            auto e = tree.getChildWithProperty("slot", s);
            if (!e.isValid())
            {
                e = juce::ValueTree("Name");
                e.setProperty("slot", s, nullptr);
                tree.appendChild(e, nullptr);
            }
            e.setProperty("name", n, nullptr);
            return e;
        };
        auto e = nameSlot(slot, newName.trim());
        if (lastCompanion_ >= 0)
        {
            nameSlot(lastCompanion_, newName.trim() + " " + companionSuffix_);
            e.setProperty("companion", lastCompanion_, nullptr);
        }
        else
        {
            e.removeProperty("companion", nullptr);
        }
        state_.state.setProperty("bjPreset", slot, nullptr);
        return slot;
    }

    // G45: the slot the panel's own Load set last, when it changed since the previous call (else -1)
    int pollPanelLoad()
    {
        int count = 0;
        const int slot = lastLoad_ != nullptr ? lastLoad_(&count) : -1;
        if (count == loadsSeen_ || slot < 0)
        {
            return -1;
        }
        loadsSeen_ = count;
        state_.state.setProperty("bjPreset", slot, nullptr);
        return slot;
    }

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
        applied_.clear();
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
    // the inverse of apply(): the mapped parameters as device values into a memory image
    void capture(std::vector<float>& v)
    {
        if (map_.empty())
        {
            map_ = b_.map();
        }
        for (int i = 0; i < b_.active; ++i)
        {
            int panel = 0, device = i;
            if (!std::isfinite(v[(size_t) i]) ||
                (b_.deviceOf != nullptr && b_.deviceOf(i, v[(size_t) i], &panel, &device) == 0))
            {
                continue;
            }
            for (auto& m : map_)
            {
                if (m.panel == panel && m.device == device)
                {
                    if (auto* p = state_.getParameter(m.param))
                    {
                        const float x = p->getValue();
                        v[(size_t) i] = m.invert ? (x > 0.5f ? 0.0f : 1.0f) : p->convertFrom0to1(x) * m.scale;
                    }
                    break;
                }
            }
        }
        if (b_.captureExtra)
        {
            b_.captureExtra(v.data(), [this](const char* id) {
                auto* p = state_.getParameter(id);
                return p ? p->convertFrom0to1(p->getValue()) : 0.0f;
            });
        }
    }

    juce::ValueTree names(bool create = false) const
    {
        auto t = state_.state.getChildWithName("BjPresetNames");
        if (!t.isValid() && create)
        {
            t = juce::ValueTree("BjPresetNames");
            state_.state.appendChild(t, nullptr);
        }
        return t;
    }

    void apply(const PresetMapEntry& m, float d)
    {
        auto* p = state_.getParameter(m.param);
        if (p == nullptr)
        {
            return;
        }
        applied_.addIfNotAlreadyThere(m.param);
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
        int bad = 0, n = 0, full = -1, fullCount = -1;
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
            // G45: the box follows the panel's Load to this slot (J8 jumped to the linked memory)
            if (lastLoad_ != nullptr)
            {
                int count = 0;
                const int got = lastLoad_(&count);
                if (got != slot)
                {
                    bad++;
                    log << "BRISBANE_PRESET_FOLLOW " << name(slot) << ": box follows slot " << got << "\n";
                }
            }
            std::vector<float> a;
            for (auto& id : ids)
            {
                a.push_back(value(id));
            }
            load(slot);
            if (applied_.size() > fullCount)
            {
                full = slot;
                fullCount = applied_.size();
            }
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
        if (canSave())
        {
            // Save as from the memory that sets the most parameters: the last one can be a damaged factory memory
            // (Odyssey slot 88, all -1: Bristol's load sets 6 devices of it)
            if (full >= 0 && full != current())
            {
                load(full);
            }
            bad += saveSelftest(log, tol);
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

    // G45: Save as into a free slot, load it back: every parameter the base memory's load set (the last load of
    // the loop above; globals outside the memory are not saved) as saved; the name survives a state round trip
    // (XML). Removes the slot and the name again. Every compared continuous parameter is moved first (J8: edits of the linked upper
    // layer were lost, the base memory's values came back and the test did not see it).
    int saveSelftest(juce::String& log, float tol)
    {
        const juce::StringArray ids = applied_;
        const int base = current();
        for (auto& id : ids)
        {
            // continuous ones only: buttons of a radio group moved one by one give states no panel can have
            auto* p = strictSave_ && !derived_.contains(id) ? state_.getParameter(id) : nullptr;
            if (p != nullptr && !p->isBoolean() && !p->isDiscrete() &&
                p->getNumSteps() == juce::AudioProcessor::getDefaultNumParameterSteps())
            {
                const float y = p->convertTo0to1(p->getNormalisableRange().snapToLegalValue(
                    p->convertFrom0to1(p->getValue() < 0.5f ? 0.75f : 0.25f)));
                p->beginChangeGesture();
                p->setValueNotifyingHost(y);
                p->endChangeGesture();
            }
        }
        std::vector<float> a;
        for (auto& id : ids)
        {
            a.push_back(value(id));
        }
        const int slot = saveAs("Brisbane selftest");
        if (slot < 0)
        {
            log << "BRISBANE_PRESET_SAVE no free slot\n";
            return 1;
        }
        int bad = 0;
        // another memory first (a state the panel can have: radio groups stay one-on), so load() has to set them back
        for (int other : list())
        {
            if (other != base && other != slot && other != lastCompanion_)
            {
                load(other);
                break;
            }
        }
        load(slot);
        juce::String diffs;
        for (int i = 0; i < ids.size(); ++i)
        {
            if (fixedParams_.contains(ids[i]) || derived_.contains(ids[i]))
            {
                continue; // changed on purpose by the synth's own Save (setSaveFixup), or set by the load
            }
            const float b = value(ids[i]);
            if (std::abs(a[(size_t) i] - b) > tol)
            {
                diffs << " " << ids[i] << "=" << juce::String(a[(size_t) i], 3) << "/" << juce::String(b, 3);
            }
        }
        if (ids.isEmpty())
        {
            log << "BRISBANE_PRESET_SAVE nothing to compare (the memory sets no mapped parameter)\n";
        }
        if (diffs.isNotEmpty())
        {
            bad++;
            log << "BRISBANE_PRESET_SAVE_DIFF (saved/loaded):" << diffs << "\n";
        }
        std::unique_ptr<juce::XmlElement> xml(state_.copyState().createXml());
        const auto back = xml ? juce::ValueTree::fromXml(*xml) : juce::ValueTree();
        const auto got =
            back.getChildWithName("BjPresetNames").getChildWithProperty("slot", slot).getProperty("name").toString();
        if (got != "Brisbane selftest" || !label(slot).endsWith("Brisbane selftest"))
        {
            bad++;
            log << "BRISBANE_PRESET_SAVE_NAME '" << got << "' label '" << label(slot) << "'\n";
        }
        refresh();
        occ_[(size_t) slot] = 0;
        auto tree = names();
        if (lastCompanion_ >= 0)
        {
            occ_[(size_t) lastCompanion_] = 0;
            tree.removeChild(tree.getChildWithProperty("slot", lastCompanion_), nullptr);
        }
        import_(slots_.data(), occ_.data());
        tree.removeChild(tree.getChildWithProperty("slot", slot), nullptr);
        log << "saved and loaded back slot " << slot
            << (lastCompanion_ >= 0 ? " + companion " + juce::String(lastCompanion_) : juce::String()) << ", "
            << ids.size() << " parameters" << (bad ? " FAIL" : " ok") << "\n";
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
    void (*import_)(const float*, const unsigned char*) = nullptr;
    int (*lastLoad_)(int*) = nullptr;
    int loadsSeen_ = 0;
    juce::StringArray applied_; // parameters the last load() set
    std::function<void(float*)> saveFixup_;
    std::function<juce::String(const float*)> autoName_;      // G44
    std::function<bool(float*, int, float*, int)> companion_; // G45 J8, Bit One
    juce::String companionSuffix_;
    bool strictSave_ = false;
    juce::StringArray derived_;     // setSaveDerived
    int lastCompanion_ = -1;        // the companion slot of the last saveAs(), -1: none
    juce::StringArray fixedParams_; // parameters whose memory value the fixup changed in the last saveAs()
    std::vector<float> slots_;
    std::vector<unsigned char> occ_;
    std::vector<PresetMapEntry> map_;
};

} // namespace bj
