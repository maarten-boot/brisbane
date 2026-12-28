// BjSchematic.h — Brisbane P4.7 (Spec S-V20): the routing of one synth as data, for the Schematic view
// (BjSchematicView.h). Plain C++17, no JUCE: unit-tested by project-brisbane/tools/check-schematic.cpp.
//
// A Diagram is written per synth (Source/Schematic.cpp, from the voice code / bristol<synth>.c): blocks on a grid
// (units, left to right = signal flow), named ports, and edges with the switch / level conditions under which the
// path carries signal. Live state, from the host parameters:
//   edge on    : all its conditions hold;
//   block used : it is an output block, or it has an "on" edge into a used block (computed to a fixed point);
//   edge drawn solid: on and its target block is used; else dashed. A block that is not used is drawn dashed.
// Clicking a block (or an edge with a section) opens that module of the Simple view: Block::section / Edge::section
// name a Simple view module title (BjModules.h), Block::layer its layer.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "BjModules.h"

namespace bj::schematic {

enum class Shape
{
    Triangle,
    Env,
    Keys,
    Noise,
    Out,
    Box
};

struct Block
{
    std::string id, title;
    modules::Unit unit = modules::Unit::Other; // tint as in the Simple view
    Shape shape = Shape::Triangle;
    float x = 0, y = 0;                 // top left, grid units
    std::vector<std::string> ins, outs; // port names, top to bottom
    std::string section, layer;         // Simple view module to open on a click ("" = none)
    float w = 0, h = 0;                 // 0 = default for the shape
    bool output = false;                // the synth's output (reachability starts here)
    std::string openLayer;              // with no layer: the Simple view layer a click opens (DX7 OP1..OP6)

    const std::string& opens() const { return layer.empty() ? openLayer : layer; }

    float width() const { return w > 0 ? w : shape == Shape::Out ? 1.2f : shape == Shape::Keys ? 2.0f : 2.2f; }
    float height() const
    {
        if (h > 0)
        {
            return h;
        }
        const float ports = (float) std::max(ins.size(), outs.size());
        const float base = shape == Shape::Out ? 1.2f : shape == Shape::Noise || shape == Shape::Env ? 1.4f : 2.0f;
        return std::max(base, 0.55f * ports + 0.6f);
    }
};

// A condition on a host parameter's real value (bool 0/1, int, float as shown by the parameter range).
struct Cond
{
    std::string param;
    char op = '>'; // '>' '<' '=' '!'
    float value = 0;
    bool holds(float v) const
    {
        switch (op)
        {
            case '>':
                return v > value;
            case '<':
                return v < value;
            case '=':
                return std::abs(v - value) < 1e-3f;
            case '!':
                return std::abs(v - value) >= 1e-3f;
            default:
                break;
        }
        return false;
    }
};

struct Edge
{
    std::string from, fromPort, to, toPort;
    std::vector<Cond> when;  // all must hold; empty = always
    std::string label;       // shown in the hover text ("Osc Mod 1")
    std::string section;     // Simple view module that holds the edge's switch ("" = the target block's)
    std::string layer;       // Simple view layer of that module ("" = the target block's)
    bool onlyWhenOn = false; // drawn only while its conditions hold (one of many alternatives, e.g. DX7 algorithms)
};

inline Edge onlyWhenOn(Edge e)
{
    e.onlyWhenOn = true;
    return e;
}

// the edge's switch sits in another layer's module (SID: "V1-Filt" in Voice 1, the line goes to the shared VCF)
inline Edge openingIn(Edge e, std::string layer)
{
    e.layer = std::move(layer);
    return e;
}

inline Block opening(Block b, std::string layer)
{
    b.openLayer = std::move(layer);
    return b;
}

struct Diagram
{
    std::string name;
    std::vector<Block> blocks;
    std::vector<Edge> edges;
    std::vector<std::string> notes; // shown under the drawing (deviations, fixed links)
};

// Builders (per-synth diagrams use these; aggregate init of the structs warns about the fields left out)
inline Block block(std::string id, std::string title, modules::Unit unit, Shape shape, float x, float y,
                   std::vector<std::string> ins, std::vector<std::string> outs, std::string section,
                   std::string layer = {})
{
    Block b;
    b.id = std::move(id);
    b.title = std::move(title);
    b.unit = unit;
    b.shape = shape;
    b.x = x;
    b.y = y;
    b.ins = std::move(ins);
    b.outs = std::move(outs);
    b.section = std::move(section);
    b.layer = std::move(layer);
    return b;
}

inline Edge edge(std::string from, std::string fromPort, std::string to, std::string toPort,
                 std::vector<Cond> when = {}, std::string label = {}, std::string section = {})
{
    Edge e;
    e.from = std::move(from);
    e.fromPort = std::move(fromPort);
    e.to = std::move(to);
    e.toPort = std::move(toPort);
    e.when = std::move(when);
    e.label = std::move(label);
    e.section = std::move(section);
    return e;
}

using Lookup = std::function<bool(const std::string& param, float& value)>; // false: no such parameter

struct State
{
    std::vector<bool> edgeOn, edgeSolid, blockUsed;
};

inline int blockIndex(const Diagram& d, const std::string& id)
{
    for (size_t i = 0; i < d.blocks.size(); ++i)
    {
        if (d.blocks[i].id == id)
        {
            return (int) i;
        }
    }
    return -1;
}

inline bool edgeOn(const Edge& e, const Lookup& value)
{
    for (auto& c : e.when)
    {
        float v = 0;
        if (!value(c.param, v) || !c.holds(v))
        {
            return false;
        }
    }
    return true;
}

inline State evaluate(const Diagram& d, const Lookup& value)
{
    State s;
    s.edgeOn.resize(d.edges.size());
    s.edgeSolid.resize(d.edges.size());
    s.blockUsed.assign(d.blocks.size(), false);
    for (size_t i = 0; i < d.edges.size(); ++i)
    {
        s.edgeOn[i] = edgeOn(d.edges[i], value);
    }
    for (size_t b = 0; b < d.blocks.size(); ++b)
    {
        s.blockUsed[b] = d.blocks[b].output;
    }
    for (bool changed = true; changed;)
    {
        changed = false;
        for (size_t i = 0; i < d.edges.size(); ++i)
        {
            const int f = blockIndex(d, d.edges[i].from), t = blockIndex(d, d.edges[i].to);
            if (f >= 0 && t >= 0 && s.edgeOn[i] && s.blockUsed[(size_t) t] && !s.blockUsed[(size_t) f])
            {
                s.blockUsed[(size_t) f] = true;
                changed = true;
            }
        }
    }
    for (size_t i = 0; i < d.edges.size(); ++i)
    {
        const int t = blockIndex(d, d.edges[i].to);
        s.edgeSolid[i] = s.edgeOn[i] && t >= 0 && s.blockUsed[(size_t) t];
    }
    return s;
}

// Problems in a diagram, against the synth's parameter ids and Simple view modules ({layer, module title}).
inline std::vector<std::string> check(const Diagram& d, const std::set<std::string>& paramIds,
                                      const std::set<std::pair<std::string, std::string>>& sections)
{
    std::vector<std::string> p;
    std::set<std::string> ids;
    bool anyOutput = false;
    for (auto& b : d.blocks)
    {
        if (!ids.insert(b.id).second)
        {
            p.push_back("duplicate block " + b.id);
        }
        anyOutput = anyOutput || b.output;
        // a layer's block may name a shared module (no layer): the click falls back to it
        if (!b.section.empty() && !sections.count({b.opens(), b.section}) && !sections.count({"", b.section}))
        {
            p.push_back("block " + b.id + ": no Simple view module \"" + b.section + "\"");
        }
    }
    if (!anyOutput)
    {
        p.push_back("no output block");
    }
    for (size_t i = 0; i < d.blocks.size(); ++i)
    {
        for (size_t j = i + 1; j < d.blocks.size(); ++j)
        {
            auto& a = d.blocks[i];
            auto& b = d.blocks[j];
            if (a.layer != b.layer && !a.layer.empty() && !b.layer.empty())
            {
                continue; // different layers are never drawn together
            }
            if (a.x < b.x + b.width() && b.x < a.x + a.width() && a.y < b.y + b.height() && b.y < a.y + a.height())
            {
                p.push_back("blocks overlap: " + a.id + " " + b.id);
            }
        }
    }
    auto hasPort = [](const std::vector<std::string>& ports, const std::string& n) {
        return std::find(ports.begin(), ports.end(), n) != ports.end();
    };
    for (auto& e : d.edges)
    {
        const std::string name = e.from + "." + e.fromPort + "->" + e.to + "." + e.toPort;
        const int f = blockIndex(d, e.from), t = blockIndex(d, e.to);
        if (f < 0 || t < 0)
        {
            p.push_back("edge " + name + ": unknown block");
        }
        else
        {
            if (!hasPort(d.blocks[(size_t) f].outs, e.fromPort))
            {
                p.push_back("edge " + name + ": unknown output port");
            }
            if (!hasPort(d.blocks[(size_t) t].ins, e.toPort))
            {
                p.push_back("edge " + name + ": unknown input port");
            }
        }
        for (auto& c : e.when)
        {
            if (!paramIds.count(c.param))
            {
                p.push_back("edge " + name + ": no parameter " + c.param);
            }
        }
        // an edge into a layer block may name a shared module (no layer): the click falls back to it
        if (!e.section.empty() &&
            !sections.count({!e.layer.empty() ? e.layer
                             : t >= 0         ? d.blocks[(size_t) t].opens()
                                              : "",
                             e.section}) &&
            !sections.count({"", e.section}))
        {
            p.push_back("edge " + name + ": no Simple view module \"" + e.section + "\"");
        }
    }
    return p;
}

} // namespace bj::schematic
