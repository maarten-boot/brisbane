// check-bjmodules: unit test and dump of vst3-modern/common/BjModules.h (T-V44, Spec S-V19).
// Build: g++ -std=c++17 -O1 -Wall -I vst3-modern/common project-brisbane/tools/check-bjmodules.cpp -o tmp/check-bjmodules
// Run:   tmp/check-bjmodules            built-in cases, exit 0 = PASS
//        tmp/check-bjmodules <names>... one parameter name per line (e.g. from mini-daw `params`): prints the
//        layers and modules as the Simple view groups them
// Brisbane project, GPLv3+.
#include "BjModules.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace bj::modules;

static int failures = 0;

static void expect(const std::string& name, const char* layer, const char* module, const char* label)
{
    const auto p = place(name);
    if (p.layer != layer || p.module != module || p.label != label)
    {
        std::printf("FAIL \"%s\": layer \"%s\" module \"%s\" label \"%s\" (want \"%s\" \"%s\" \"%s\")\n", name.c_str(),
                    p.layer.c_str(), p.module.c_str(), p.label.c_str(), layer, module, label);
        failures++;
    }
}

static void dump(const char* file)
{
    std::ifstream in(file);
    std::string line;
    std::vector<std::string> names;
    while (std::getline(in, line))
        if (!line.empty() && line != "Bypass")
            names.push_back(line);
    const auto g = group(names);
    std::printf("== %s (%zu, hidden %zu, largest %zu)\n", file, names.size(), g.hidden.size(), g.largest);
    for (auto& l : g.layers)
    {
        std::printf("  [%s]\n", l.title.empty() ? "global" : l.title.c_str());
        for (auto& m : l.modules)
        {
            std::printf("    %-14s:", m.title.c_str());
            for (auto& s : m.labels)
                std::printf(" %s |", s.c_str());
            std::printf("\n");
        }
    }
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        for (int i = 1; i < argc; ++i)
            dump(argv[i]);
        return 0;
    }
    expect("CH-I PWM LFO Speed", "CH-I", "LFO", "PWM LFO Speed");
    expect("CH-II LPF Cutoff", "CH-II", "VCF", "LPF Cutoff");
    expect("CH-I Filter Env Attack", "CH-I", "ENV VCF", "Attack");
    expect("CH-I Amp Release", "CH-I", "ENV VCA", "Release");
    expect("Upper Osc A Pulse Width", "Upper", "VCO A", "Pulse Width");
    expect("Lower VCF Attack", "Lower", "ENV VCF", "Attack");
    expect("Layer B Mix Noise", "Layer B", "MIX", "Noise");
    expect("a_osc1Tri", "Layer A", "VCO 1", "Tri");
    expect("b_adsr2A", "Layer B", "ENV 2", "A");
    expect("OP3 Attack", "OP3", "ENV", "Attack");
    expect("Env2 Release", "", "ENV 2", "Release");
    expect("Cutoff", "", "VCF", "Cutoff");
    expect("Master Volume", "", "OUT", "Master Volume");
    expect("Reverb Decay", "", "FX", "Reverb Decay");
    expect("Leslie Fast/Slow", "", "FX", "Leslie Fast/Slow");
    expect("Page A Step 1 Note", "", "", "Page A Step 1 Note");
    expect("Glide", "", "", "Glide");
    expect("VCO1 FM 1", "", "VCO 1", "FM 1");
    expect("V1-Tri", "Voice 1", "VCO", "Tri");
    expect("V1-3-1-Sync", "Voice 1", "VCO", "3-1-Sync");
    expect("V3-Attack", "Voice 3", "ENV", "Attack");
    expect("LFO-PW-V1", "", "LFO", "PW-V1");
    expect("Opts Filter Tracking Amount", "", "VCF", "Filter Tracking Amount");
    if (!isPlaceholder(tokens("Withdrawn 11")) || !isPlaceholder(tokens("Page A Step 1 Pad2")) ||
        isPlaceholder(tokens("Padding Note")) || !isPlaceholder(tokens("OP1 OP Picture")) ||
        !isPlaceholder(tokens("Lower Reserved MIDI Panic")))
    {
        std::printf("FAIL placeholders\n");
        failures++;
    }
    // a large OTHER family (45 pins split into 9 "Pin X" modules) comes after the other OTHER modules, whatever the host order
    {
        std::vector<std::string> n{"Cutoff"};
        for (const char* src : {"Ch1", "Ch2", "Osc1", "Osc2", "Osc3", "Noise", "Input1", "Input2", "Joy"})
            for (const char* dst : {"Out", "Meter", "Envelope", "Filter", "Reverb"})
                n.push_back(std::string("Pin ") + src + " to " + dst);
        n.push_back("Monitor Switch 1");
        n.push_back("Monitor Switch 2");
        const auto g = group(n);
        const auto& m = g.layers.at(0).modules;
        if (m.size() < 3 || m[0].title != "VCF" || m[1].title != "Monitor" || m[2].title != "Pin Ch1")
        {
            std::printf("FAIL family order:");
            for (auto& x : m)
                std::printf(" \"%s\"", x.title.c_str());
            std::printf("\n");
            failures++;
        }
    }
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
