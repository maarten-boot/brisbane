// T-V48 [S-V20] (P4.7): unit test of vst3-modern/common/BjSchematic.h (no JUCE).
// build: g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-schematic.cpp -o tmp/check-schematic
// Checks: conditions (= < > !), edge on/off, block used to a fixed point (a used chain, a branch into an unused block,
// a cycle that reaches no output), solid = on and target used, and check() finding every kind of problem.
#include "BjSchematic.h"

#include <cstdio>
#include <map>

using namespace bj::schematic;
using U = bj::modules::Unit;

static int fails = 0;
static void expect(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
}

int main()
{
    // conditions
    expect(Cond{"a", '=', 1}.holds(1.0f) && !Cond{"a", '=', 1}.holds(0.0f), "cond =");
    expect(Cond{"a", '>', 0}.holds(0.1f) && !Cond{"a", '>', 0}.holds(0.0f), "cond >");
    expect(Cond{"a", '<', 1}.holds(0.9f) && !Cond{"a", '<', 1}.holds(1.0f), "cond <");
    expect(Cond{"a", '!', 2}.holds(1.0f) && !Cond{"a", '!', 2}.holds(2.0f), "cond !");

    // osc -> mix -> out, lfo -> osc (switch), noise -> dead (feeds only a block that reaches nothing), loop a <-> b
    Diagram d;
    d.blocks = {
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 0, 0, {}, {"out"}, "LFO"),
        block("osc", "VCO", U::Vco, Shape::Triangle, 3, 0, {"fm"}, {"out"}, "VCO"),
        block("noise", "NOISE", U::Noise, Shape::Noise, 3, 3, {}, {"out"}, "NOISE"),
        block("sink", "SINK", U::Other, Shape::Box, 6, 3, {"in"}, {}, ""),
        block("mix", "MIX", U::Mix, Shape::Triangle, 6, 0, {"a", "b"}, {"out"}, "MIX"),
        block("out", "OUT", U::Other, Shape::Out, 9, 0, {"in"}, {}, ""),
        block("la", "A", U::Other, Shape::Box, 0, 6, {"in"}, {"out"}, ""),
        block("lb", "B", U::Other, Shape::Box, 3, 6, {"in"}, {"out"}, ""),
    };
    d.blocks[5].output = true;
    d.edges = {
        edge("lfo", "out", "osc", "fm", {{"lfoOn", '=', 1}}),
        edge("osc", "out", "mix", "a", {{"oscLevel", '>', 0}}),
        edge("noise", "out", "sink", "in"),
        edge("mix", "out", "out", "in"),
        edge("la", "out", "lb", "in"),
        edge("lb", "out", "la", "in"),
    };
    std::map<std::string, float> v{{"lfoOn", 1}, {"oscLevel", 0.5f}};
    Lookup look = [&](const std::string& id, float& x) {
        auto it = v.find(id);
        if (it == v.end())
            return false;
        x = it->second;
        return true;
    };
    auto s = evaluate(d, look);
    expect(s.blockUsed[0] && s.blockUsed[1] && s.blockUsed[4] && s.blockUsed[5], "chain lfo-osc-mix-out used");
    expect(!s.blockUsed[2] && !s.blockUsed[3], "noise -> sink (no output) not used");
    expect(!s.blockUsed[6] && !s.blockUsed[7], "cycle without output not used");
    expect(s.edgeOn[2] && !s.edgeSolid[2], "edge into an unused block: on but dashed");
    expect(s.edgeSolid[0] && s.edgeSolid[1] && s.edgeSolid[3], "used chain solid");
    v["oscLevel"] = 0;
    s = evaluate(d, look);
    expect(!s.edgeOn[1] && !s.blockUsed[1] && !s.blockUsed[0], "level 0: osc and lfo not used");
    expect(s.edgeOn[0] && !s.edgeSolid[0], "lfo -> osc on but dashed when osc is not used");
    v["oscLevel"] = 1;
    v["lfoOn"] = 0;
    s = evaluate(d, look);
    expect(!s.edgeOn[0] && s.blockUsed[1] && !s.blockUsed[0], "switch off: lfo not used, osc still used");
    v.erase("lfoOn");
    s = evaluate(d, look);
    expect(!s.edgeOn[0], "missing parameter: edge off");

    // check(): none for a good diagram, each problem found
    std::set<std::string> ids{"lfoOn", "oscLevel"};
    std::set<std::pair<std::string, std::string>> sections{{"", "LFO"}, {"", "VCO"}, {"", "NOISE"}, {"", "MIX"}};
    expect(check(d, ids, sections).empty(), "check: good diagram has no problems");
    auto bad = d;
    bad.blocks.push_back(block("osc", "dup", U::Vco, Shape::Triangle, 3.5f, 0.5f, {}, {}, "NOPE"));
    bad.edges.push_back(edge("osc", "nope", "mix", "zz", {{"noParam", '=', 1}}, "", "NOPE2"));
    bad.edges.push_back(edge("ghost", "out", "mix", "a"));
    bad.blocks[5].output = false;
    const auto p = check(bad, ids, sections);
    auto has = [&](const char* text) {
        for (auto& x : p)
            if (x.find(text) != std::string::npos)
                return true;
        return false;
    };
    for (auto* t : {"duplicate block osc", "no Simple view module \"NOPE\"", "no output block", "blocks overlap",
                    "unknown output port", "unknown input port", "no parameter noParam",
                    "no Simple view module \"NOPE2\"", "unknown block"})
    {
        std::string what = std::string("check finds: ") + t;
        expect(has(t), what.c_str());
    }
    // layers: blocks on different layers may share a place; an edge into a layer block may name a shared module
    Diagram ld;
    ld.blocks = {
        block("lfo", "LFO", U::Lfo, Shape::Triangle, 0, 0, {}, {"out"}, "LFO"),
        block("a_osc", "VCO", U::Vco, Shape::Triangle, 3, 0, {"fm"}, {"out"}, "VCO", "Upper"),
        block("b_osc", "VCO", U::Vco, Shape::Triangle, 3, 0, {"fm"}, {"out"}, "VCO", "Lower"),
        block("out", "OUT", U::Other, Shape::Out, 6, 0, {"a", "b"}, {}, ""),
    };
    ld.blocks.back().output = true;
    ld.edges = {edge("lfo", "out", "a_osc", "fm", {}, "", "LFO"), edge("lfo", "out", "b_osc", "fm", {}, "", "LFO"),
                edge("a_osc", "out", "out", "a"), edge("b_osc", "out", "out", "b")};
    std::set<std::pair<std::string, std::string>> lsec{{"", "LFO"}, {"Upper", "VCO"}, {"Lower", "VCO"}};
    expect(check(ld, ids, lsec).empty(), "check: layers may overlap, shared module from a layer edge");
    ld.blocks[2].layer = "Upper";
    expect(!check(ld, ids, lsec).empty(), "check: same layer overlap found");

    // openLayer: a shared block opening a Simple view layer's module (DX7 operators)
    Diagram od;
    od.blocks = {opening(block("op1", "OP 1", U::Vco, Shape::Triangle, 0, 0, {"mod"}, {"out"}, "VCO"), "OP1"),
                 block("out", "OUT", U::Other, Shape::Out, 3, 0, {"in"}, {}, "")};
    od.blocks.back().output = true;
    od.edges = {onlyWhenOn(edge("op1", "out", "out", "in", {{"lfoOn", '=', 1}}, "", ""))};
    expect(od.blocks[0].opens() == "OP1" && od.edges[0].onlyWhenOn, "openLayer / onlyWhenOn set");
    expect(check(od, ids, {{"OP1", "VCO"}}).empty(), "check: openLayer module found");
    expect(!check(od, ids, {{"OP2", "VCO"}}).empty(), "check: openLayer module missing found");

    std::printf("schematic: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
