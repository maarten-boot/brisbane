// BjModules.h — Brisbane P4.7 (Spec S-V19): sorts a synth's host parameters into layers and modules for the
// Simple view, from the parameter names alone (no per-synth code). Plain C++17, no JUCE: unit-tested by
// project-brisbane/tools/check-bjmodules.cpp on the real names of all synths.
//
//   layer  : a first name part that names a layer, manual, channel or operator: "Upper", "Lower", "Layer A",
//            "CH-I", "a_" (Jupiter-8 ids), "OP1" (DX7). Empty = the synth's global controls.
//   unit   : the module type, as LMW colours them: VCO, NOISE, VCF, VCA, ENV, LFO, MIX, FX, or OTHER.
//            Any envelope stage word (Attack, Decay, Sustain, Release) makes it ENV; else the first word that
//            names a unit, left to right ("PWM" and "Gain"/"Level" only when nothing stronger follows).
//   module : unit + qualifier ("VCO A", "VCO 1", "ENV VCF", "ENV 2"); OTHER modules keep the old rule
//            (first word shared by two or more names, else "General").
//   label  : the name without the layer and the words that made the module ("Upper Osc A Pulse" -> "Pulse").
// Names written as ids ("a_osc1Tri") are shown with spaces and capitals ("Osc1 Tri").
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace bj::modules {

enum class Unit
{
    Other,
    Vco,
    Noise,
    Vcf,
    Vca,
    Env,
    Lfo,
    Mix,
    Effect
};

inline const char* unitName(Unit u)
{
    switch (u)
    {
        case Unit::Vco:
            return "VCO";
        case Unit::Noise:
            return "NOISE";
        case Unit::Vcf:
            return "VCF";
        case Unit::Vca:
            return "VCA";
        case Unit::Env:
            return "ENV";
        case Unit::Lfo:
            return "LFO";
        case Unit::Mix:
            return "MIX";
        case Unit::Effect:
            return "FX";
        case Unit::Other:
            break;
    }
    return "";
}

// Signal-flow order of the modules inside a layer (OTHER last).
inline int unitOrder(Unit u)
{
    switch (u)
    {
        case Unit::Vco:
            return 0;
        case Unit::Noise:
            return 1;
        case Unit::Mix:
            return 2;
        case Unit::Vcf:
            return 3;
        case Unit::Vca:
            return 4;
        case Unit::Env:
            return 5;
        case Unit::Lfo:
            return 6;
        case Unit::Effect:
            return 7;
        case Unit::Other:
            break;
    }
    return 8;
}

struct Token
{
    std::string text;          // as written
    std::string lower;         // lower case
    size_t begin = 0, end = 0; // in the (prettified) name
};

inline std::string lowerOf(const std::string& s)
{
    std::string r(s);
    for (auto& c : r)
    {
        c = (char) std::tolower((unsigned char) c);
    }
    return r;
}

inline bool isRoman(const std::string& s)
{
    if (s.empty() || s.size() > 4)
    {
        return false;
    }
    for (char c : s)
    {
        if (c != 'I' && c != 'V' && c != 'X')
        {
            return false;
        }
    }
    return true;
}

// "a_osc1Tri" -> "a_Osc1 Tri": names without a space get spaces at camelCase steps and a capital first letter
// after '_' (the layer prefix before '_' stays as it is).
inline std::string prettify(const std::string& n)
{
    if (n.find(' ') != std::string::npos)
    {
        return n;
    }
    bool camel = false;
    for (size_t i = 1; i < n.size(); ++i)
    {
        if (std::islower((unsigned char) n[i - 1]) && std::isupper((unsigned char) n[i]))
        {
            camel = true;
        }
    }
    if (!camel && n.find('_') == std::string::npos)
    {
        std::string r(n); // "volume" -> "Volume"
        if (!r.empty())
        {
            r[0] = (char) std::toupper((unsigned char) r[0]);
        }
        return r;
    }
    std::string r;
    bool start = true;
    for (size_t i = 0; i < n.size(); ++i)
    {
        const char c = n[i];
        if (c == '_')
        {
            r += '_';
            start = true;
            continue;
        }
        if (i > 0 && !start && std::isupper((unsigned char) c) &&
            (std::islower((unsigned char) n[i - 1]) || std::isdigit((unsigned char) n[i - 1])))
        {
            r += ' ';
        }
        r += start ? (char) std::toupper((unsigned char) c) : c;
        start = false;
    }
    return r;
}

// Words, split at spaces, '_', '/', '-' ("CH-I" stays one word: '-' before a roman numeral), and between
// letters and digits ("Osc1" -> "Osc", "1"; "adsr1A" -> "adsr", "1", "A").
inline std::vector<Token> tokens(const std::string& n)
{
    std::vector<Token> r;
    size_t i = 0;
    auto sep = [&](size_t k) {
        const char c = n[k];
        if (c == ' ' || c == '_' || c == '/')
        {
            return true;
        }
        if (c == '-')
        {
            size_t e = k + 1;
            while (e < n.size() && std::isalpha((unsigned char) n[e]))
            {
                ++e;
            }
            return !(k > 0 && std::isalpha((unsigned char) n[k - 1]) && isRoman(n.substr(k + 1, e - k - 1)));
        }
        return false;
    };
    while (i < n.size())
    {
        while (i < n.size() && sep(i))
        {
            ++i;
        }
        if (i >= n.size())
        {
            break;
        }
        size_t b = i;
        const bool digit = std::isdigit((unsigned char) n[i]);
        while (i < n.size() && !sep(i))
        {
            const bool d = std::isdigit((unsigned char) n[i]) || n[i] == '.';
            if (d != digit && std::isalnum((unsigned char) n[i]))
            {
                break;
            }
            ++i;
        }
        if (i == b) // a lone non-alphanumeric char ("+", "(")
        {
            ++i;
        }
        Token t;
        t.text = n.substr(b, i - b);
        t.lower = lowerOf(t.text);
        t.begin = b;
        t.end = i;
        r.push_back(t);
    }
    return r;
}

inline bool isIn(const std::string& w, std::initializer_list<const char*> l)
{
    for (auto* x : l)
    {
        if (w == x)
        {
            return true;
        }
    }
    return false;
}

// Unit of one word; strong = decides alone.
inline Unit wordUnit(const std::string& w, bool& strong)
{
    strong = true;
    if (isIn(w, {"osc",      "oscillator", "vco",       "dco",      "saw",    "sawtooth", "pulse", "square",
                 "sqr",      "tri",        "triangle",  "ramp",     "sine",   "sin",      "sub",   "detune",
                 "tune",     "tuning",     "transpose", "sync",     "octave", "coarse",   "fine",  "drawbar",
                 "drawbars", "pw",         "wave",      "waveform", "waves",  "footage",  "op"}))
    {
        return Unit::Vco;
    }
    if (isIn(w, {"noise"}))
    {
        return Unit::Noise;
    }
    if (isIn(w, {"vcf", "filter", "filt", "cutoff", "resonance", "emphasis", "hpf", "lpf", "brilliance", "res"}))
    {
        return Unit::Vcf;
    }
    if (isIn(w, {"vca", "amp", "amplifier"}))
    {
        return Unit::Vca;
    }
    if (isIn(w, {"env", "envelope", "adsr", "ar", "eg", "contour"}))
    {
        return Unit::Env;
    }
    if (isIn(w, {"lfo", "mg", "mod", "polymod", "wheelmod", "modulation"}))
    {
        return Unit::Lfo;
    }
    if (isIn(w, {"mix", "mixer", "balance", "pan", "panning", "volume", "master", "out", "output"}))
    {
        return Unit::Mix;
    }
    if (isIn(w, {"reverb",   "chorus",    "leslie",  "vibrachorus", "vibrato", "tremolo", "tremelo", "trem",
                 "ensemble", "echo",      "phaser",  "flanger",     "wah",     "fx",      "effect",  "effects",
                 "rotor",    "overdrive", "scanner", "space",       "fx-1",    "fx-2",    "fx-3",    "fx-4"}))
    {
        return Unit::Effect;
    }
    strong = false;
    if (isIn(w, {"pwm"}))
    {
        return Unit::Vco;
    }
    if (isIn(w, {"gain", "level"}))
    {
        return Unit::Vca;
    }
    return Unit::Other;
}

inline bool isStage(const std::string& w)
{
    return isIn(w, {"attack", "decay", "sustain", "release"});
}

// Placeholders the Simple view leaves out (host and Classic view keep them).
inline bool isPlaceholder(const std::vector<Token>& ts)
{
    for (auto& t : ts)
    {
        if (isIn(t.lower, {"spare", "dummy", "unused", "picture", "withdrawn", "reserved"}) ||
            (t.lower.rfind("pad", 0) == 0 && t.lower.find_first_not_of("0123456789", 3) == std::string::npos))
        {
            return true;
        }
    }
    return false;
}

struct Place
{
    std::string layer; // "" = global
    Unit unit = Unit::Other;
    std::string module; // title (unit + qualifier), or for OTHER the first-word key ("" until grouped)
    std::string label;
    std::string pretty;    // the prettified full name
    std::string firstWord; // OTHER grouping key (first word after the layer)
    size_t restBegin = 0;  // where the name after the layer starts (in pretty)
};

inline std::string upperFirst(std::string s)
{
    if (!s.empty())
    {
        s[0] = (char) std::toupper((unsigned char) s[0]);
    }
    return s;
}

inline Place place(const std::string& rawName, bool allowLayer = true)
{
    Place p;
    p.pretty = prettify(rawName);
    const auto& n = p.pretty;
    auto ts = tokens(n);
    size_t k = 0; // first token after the layer
    if (!ts.empty() && allowLayer)
    {
        const auto& t0 = ts[0];
        if (isIn(t0.lower, {"upper", "lower"}) && ts.size() > 1)
        {
            p.layer = t0.text;
            k = 1;
        }
        else if (t0.lower == "layer" && ts.size() > 2 && ts[1].text.size() <= 2)
        {
            p.layer = "Layer " + ts[1].text;
            k = 2;
        }
        else if (t0.lower.rfind("ch-", 0) == 0 && ts.size() > 1)
        {
            p.layer = t0.text;
            k = 1;
        }
        else if (t0.text.size() == 1 && std::isalpha((unsigned char) t0.text[0]) && t0.end < n.size() &&
                 n[t0.end] == '_' && ts.size() > 1)
        {
            p.layer = "Layer " + std::string(1, (char) std::toupper((unsigned char) t0.text[0]));
            k = 1;
        }
        else if (t0.lower == "op" && ts.size() > 2 && std::isdigit((unsigned char) ts[1].text[0]))
        {
            p.layer = "OP" + ts[1].text;
            k = 2;
        }
        else if (t0.lower == "v" && ts.size() > 2 && std::isdigit((unsigned char) ts[1].text[0]) &&
                 ts[1].begin == t0.end && n[ts[1].end] == '-')
        {
            p.layer = "Voice " + ts[1].text; // SID "V1-Tri" (G42)
            k = 2;
        }
    }
    p.restBegin = k < ts.size() ? ts[k].begin : n.size();
    const std::string rest = n.substr(p.restBegin);
    // OTHER key: first word of the rest, up to a space or '-' (as before P4.7 modules)
    {
        size_t e = 0;
        while (e < rest.size() && rest[e] != ' ' && rest[e] != '-')
        {
            ++e;
        }
        p.firstWord = rest.substr(0, e);
    }
    // unit
    bool stage = false;
    for (size_t i = k; i < ts.size(); ++i)
    {
        if (isStage(ts[i].lower))
        {
            stage = true;
        }
    }
    size_t uTok = ts.size(); // token that decided the unit
    Unit weak = Unit::Other;
    size_t weakTok = ts.size();
    // sequencer, arpeggiator and patch-matrix names stay OTHER ("Page A Step 1 Octave", "Pin Osc1 to Filter")
    const bool seq = k < ts.size() && isIn(ts[k].lower, {"page", "step", "seq", "sequencer", "pattern", "arp",
                                                         "arpeggiator", "pin", "patch", "cable", "matrix"});
    if (seq)
    {
        stage = false;
    }
    for (size_t i = k; i < ts.size() && uTok == ts.size() && !seq; ++i)
    {
        bool strong = false;
        const Unit u = wordUnit(ts[i].lower, strong);
        if (u == Unit::Other)
        {
            continue;
        }
        if (strong)
        {
            p.unit = u;
            uTok = i;
        }
        else if (weakTok == ts.size())
        {
            weak = u;
            weakTok = i;
        }
    }
    if (uTok == ts.size() && weakTok != ts.size())
    {
        p.unit = weak;
        uTok = weakTok;
    }
    // a stage word makes an envelope of a VCF, VCA or ENV word, or of a name that starts with it ("Attack");
    // "Reverb Decay", "LFO Delay", "Perc Slow Decay" stay where they are
    if (stage && (p.unit == Unit::Env || p.unit == Unit::Vcf || p.unit == Unit::Vca ||
                  (p.unit == Unit::Other && k < ts.size() && isStage(ts[k].lower))))
    {
        // envelope: qualifier = the unit it shapes, or its number ("Filter Attack" -> ENV VCF, "Env2 Attack" -> ENV 2)
        std::string q;
        size_t used = k;
        if (uTok < ts.size())
        {
            if (p.unit == Unit::Vcf)
            {
                q = "VCF";
            }
            else if (p.unit == Unit::Vca)
            {
                q = "VCA";
            }
            if (p.unit != Unit::Env || q.empty())
            {
                used = uTok + 1;
            }
            if (p.unit == Unit::Env && used < ts.size() && std::isdigit((unsigned char) ts[used].text[0]))
            {
                q = ts[used].text;
                used++;
            }
            if (p.unit == Unit::Env && q.empty() && isIn(ts[uTok].lower, {"adsr", "ar"}))
            {
                q = ts[uTok].text;
            }
            if (p.unit != Unit::Env && p.unit != Unit::Vcf && p.unit != Unit::Vca)
            {
                used = k; // "Osc Attack": keep the words
            }
            // "Filter Env Attack": drop the "Env" after the unit word too
            if (used < ts.size() && isIn(ts[used].lower, {"env", "envelope", "eg"}))
            {
                used++;
            }
        }
        p.unit = Unit::Env;
        p.module = q.empty() ? "ENV" : "ENV " + q;
        p.label = used < ts.size() ? n.substr(ts[used].begin) : rest;
    }
    else if (p.unit != Unit::Other)
    {
        // the unit word names a module ("Osc", "VCF", "LFO"), not a control ("Cutoff", "Noise", "Chorus")
        const bool nameWord =
            isIn(ts[uTok].lower, {"osc", "oscillator", "vco",      "dco",     "vcf",      "filter", "filt",  "vca",
                                  "amp", "env",        "envelope", "lfo",     "mg",       "mix",    "mixer", "adsr",
                                  "ar",  "eg",         "mod",      "polymod", "wheelmod", "fx",     "op"});
        // qualifier: a number or single letter right after a module word ("Osc A", "VCO1", "Env2", "Mix 1")
        std::string q;
        size_t used = uTok + 1;
        if (nameWord && used < ts.size() &&
            (std::isdigit((unsigned char) ts[used].text[0]) ||
             (ts[used].text.size() == 1 && std::isupper((unsigned char) ts[used].text[0]))))
        {
            q = ts[used].text;
            used++;
        }
        else if (p.unit == Unit::Env && isIn(ts[uTok].lower, {"adsr", "ar"}))
        {
            q = ts[uTok].text;
        }
        p.module = std::string(unitName(p.unit)) + (q.empty() ? "" : " " + q);
        if (isIn(ts[uTok].lower, {"drawbar", "drawbars"}))
        {
            p.module = uTok > k ? ts[k].text + " Drawbars" : "Drawbars";
        }
        if (p.unit == Unit::Mix &&
            isIn(ts[uTok].lower, {"master", "volume", "balance", "pan", "panning", "out", "output"}))
        {
            p.module = "OUT";
        }
        if (p.unit == Unit::Lfo && isIn(ts[uTok].lower, {"mod", "polymod", "wheelmod", "modulation"}))
        {
            p.module = ts[uTok].lower == "polymod" ? "PolyMod" : ts[uTok].lower == "wheelmod" ? "WheelMod" : "MOD";
        }
        if (uTok > k || !nameWord)
        {
            p.label = rest; // the deciding word is not first, or it names the control: keep every word
        }
        else
        {
            p.label = used < ts.size() ? n.substr(ts[used].begin) : rest;
        }
    }
    else
    {
        p.label = rest;
    }
    // a leading "Opts" / "Options" (Bristol's options panels) says nothing inside a module: drop it
    if (p.unit != Unit::Other)
    {
        for (const char* w : {"Opts ", "Options ", "Opt "})
        {
            if (p.label.rfind(w, 0) == 0 && p.label.size() > std::string(w).size())
            {
                p.label = p.label.substr(std::string(w).size());
            }
        }
    }
    // trim
    while (!p.label.empty() && (p.label[0] == ' ' || p.label[0] == '-' || p.label[0] == '_'))
    {
        p.label.erase(0, 1);
    }
    if (p.label.empty())
    {
        p.label = rest.empty() ? n : rest;
    }
    return p;
}

// ---- Grouping (shared by the Simple view and check-bjmodules) ----

struct Module
{
    std::string title;
    Unit unit = Unit::Other;
    std::vector<size_t> params; // indexes into the names given to group()
    std::vector<std::string> labels;
};
struct Layer
{
    std::string title; // "" = global
    std::vector<Module> modules;
};
struct Grouping
{
    std::vector<Layer> layers;
    std::vector<size_t> hidden; // placeholders
    size_t largest = 0;         // controls in the largest module
};

// names: the host parameter names in host order. Layers keep the order of their first parameter, the global
// layer first; modules in signal-flow order (unitOrder), large OTHER families last, then first parameter. OTHER names: by first word when
// two or more share it, else "General"; such a module above maxModule controls splits by one more word while it
// can ("Page A Step 1 Note" -> "Page A Step 1"). A VCO 1 / LFO 2 ... with one control joins the plain VCO / LFO of
// its layer, with its full name.
inline Grouping group(const std::vector<std::string>& names, size_t maxModule = 40)
{
    Grouping g;
    std::vector<Place> ps;
    std::vector<size_t> idx;
    for (size_t i = 0; i < names.size(); ++i)
    {
        if (isPlaceholder(tokens(prettify(names[i]))))
        {
            g.hidden.push_back(i);
            continue;
        }
        ps.push_back(place(names[i]));
        idx.push_back(i);
    }
    const size_t np = ps.size();
    // a "layer" with one control is no layer ("Layer I On"): place it again without
    {
        std::map<std::string, size_t> perLayer;
        for (auto& p : ps)
        {
            perLayer[p.layer]++;
        }
        for (size_t i = 0; i < np; ++i)
        {
            if (!ps[i].layer.empty() && perLayer[ps[i].layer] < 2)
            {
                ps[i] = place(names[idx[i]], false);
            }
        }
    }
    // OTHER keys: n leading words of the rest (by spaces and '-'); 0 = General
    std::vector<std::vector<std::string>> words(np);
    for (size_t i = 0; i < np; ++i)
    {
        const std::string rest = ps[i].pretty.substr(ps[i].restBegin);
        std::string w;
        for (char c : rest + " ")
        {
            if (c == ' ' || c == '-')
            {
                if (!w.empty())
                {
                    words[i].push_back(w);
                }
                w.clear();
            }
            else
            {
                w += c;
            }
        }
    }
    auto keyOf = [&](size_t i, size_t n) {
        std::string k = ps[i].layer + "|";
        for (size_t j = 0; j < n && j < words[i].size(); ++j)
        {
            k += (j ? " " : "") + words[i][j];
        }
        return k;
    };
    std::vector<size_t> keyLen(np, 0);
    for (size_t n = 1;; ++n)
    {
        std::map<std::string, size_t> size, cand;
        for (size_t i = 0; i < np; ++i)
        {
            if (ps[i].unit == Unit::Other)
            {
                size[keyOf(i, keyLen[i])]++;
            }
        }
        std::vector<size_t> grow;
        for (size_t i = 0; i < np; ++i)
        {
            if (ps[i].unit == Unit::Other && keyLen[i] == n - 1 && (n == 1 || size[keyOf(i, keyLen[i])] > maxModule) &&
                words[i].size() > n)
            {
                grow.push_back(i);
                cand[keyOf(i, n)]++;
            }
        }
        bool changed = false;
        for (auto i : grow)
        {
            if (cand[keyOf(i, n)] >= 2)
            {
                keyLen[i] = n;
                changed = true;
            }
        }
        if (!changed)
        {
            break;
        }
    }
    for (size_t i = 0; i < np; ++i)
    {
        if (ps[i].unit == Unit::Other)
        {
            if (keyLen[i] == 0)
            {
                ps[i].module = "General";
            }
            else
            {
                std::string t, rest;
                for (size_t j = 0; j < words[i].size(); ++j)
                {
                    (j < keyLen[i] ? t : rest) +=
                        (j < keyLen[i] ? (j ? " " : "") : (rest.empty() ? "" : " ")) + words[i][j];
                }
                ps[i].module = t;
                ps[i].label = rest.empty() ? t : rest;
            }
        }
    }
    // singleton qualified modules join the plain one
    {
        std::map<std::string, size_t> count;
        for (auto& p : ps)
        {
            count[p.layer + "|" + p.module]++;
        }
        for (auto& p : ps)
        {
            const std::string plain = unitName(p.unit);
            if (p.unit != Unit::Other && p.unit != Unit::Env && p.module != plain &&
                p.module.rfind(plain + " ", 0) == 0 && count[p.layer + "|" + p.module] == 1)
            {
                p.module = plain;
                p.label = p.pretty.substr(p.restBegin);
            }
        }
    }
    // build: layers by first parameter (global first), modules by unit order then first parameter
    std::vector<std::string> layerOrder{""};
    std::map<std::string, std::vector<std::pair<std::string, size_t>>> modOrder; // layer -> (module, first)
    std::map<std::string, Module> mods;
    for (size_t i = 0; i < np; ++i)
    {
        auto& p = ps[i];
        if (std::find(layerOrder.begin(), layerOrder.end(), p.layer) == layerOrder.end())
        {
            layerOrder.push_back(p.layer);
        }
        const std::string key = p.layer + "|" + p.module;
        auto it = mods.find(key);
        if (it == mods.end())
        {
            Module m;
            m.title = p.module;
            m.unit = p.unit;
            it = mods.emplace(key, m).first;
            modOrder[p.layer].push_back({p.module, i});
        }
        it->second.params.push_back(idx[i]);
        it->second.labels.push_back(p.label);
    }
    for (auto& l : layerOrder)
    {
        auto& v = modOrder[l];
        if (v.empty())
        {
            continue;
        }
        // OTHER modules of a large family (8 or more titles with the same first word and word count: "Page A Step 1"
        // .. "Page D Step 16", "Pin Ch1" .. "Pin Joy") come after the rest, so the few global controls are not buried
        std::map<std::string, size_t> family;
        auto familyOf = [&](const std::string& t) {
            const size_t sp = t.find(' ');
            return lowerOf(t.substr(0, sp)) + "#" + std::to_string(std::count(t.begin(), t.end(), ' '));
        };
        for (auto& [t, first] : v)
        {
            if (mods[l + "|" + t].unit == Unit::Other)
            {
                family[familyOf(t)]++;
            }
        }
        auto rank = [&](const std::string& t) {
            const Unit u = mods[l + "|" + t].unit;
            return unitOrder(u) + (u == Unit::Other && family[familyOf(t)] >= 8 ? 1 : 0);
        };
        std::stable_sort(v.begin(), v.end(), [&](auto& a, auto& b) {
            const int ua = rank(a.first), ub = rank(b.first);
            return ua != ub ? ua < ub : a.second < b.second;
        });
        Layer L;
        L.title = l;
        for (auto& [t, first] : v)
        {
            // a module still above maxModule (names without more words: "Lower 000" .. "Lower 199") is cut into
            // pieces of 20, titled by their first and last label
            const auto& m = mods[l + "|" + t];
            if (m.params.size() <= maxModule)
            {
                L.modules.push_back(m);
                g.largest = std::max(g.largest, m.params.size());
                continue;
            }
            for (size_t b = 0; b < m.params.size(); b += 20)
            {
                Module part;
                part.unit = m.unit;
                const size_t e = std::min(m.params.size(), b + 20);
                part.params.assign(m.params.begin() + (long) b, m.params.begin() + (long) e);
                part.labels.assign(m.labels.begin() + (long) b, m.labels.begin() + (long) e);
                part.title = (m.title == "General" ? std::string() : m.title + " ") + part.labels.front() + " .. " +
                             part.labels.back();
                g.largest = std::max(g.largest, part.params.size());
                L.modules.push_back(std::move(part));
            }
        }
        g.layers.push_back(std::move(L));
    }
    return g;
}

} // namespace bj::modules
