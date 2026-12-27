// BjLayout.h — Brisbane G40 (Spec S-V24): moved modules, the model behind the Simple and Schematic views (no JUCE,
// unit test tools/check-layout.cpp). LMW's rack and schematic layouts were the model (own code).
//   Simple view: per layer the order of its modules. Text: "layer|title,title;layer|title" ("" = the global modules),
//   only layers whose order differs from the default. Modules flow into rows by the window width as before; only the
//   order moves. A saved order is applied to the modules there are: unknown titles are skipped, modules missing from
//   it (a later version) keep their default place among the others.
//   Schematic view: block positions in grid units. Text: "id:x,y;id:x,y", only moved blocks.
// Text fields escape '%', '|', ',', ';', ':', '=', '#' and control characters as %XX, so a layout also fits one line
// of standalone.conf.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bj::layout {

inline std::string escape(const std::string& s)
{
    std::string o;
    for (const char ch : s)
    {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '%' || c == '|' || c == ',' || c == ';' || c == ':' || c == '=' || c == '#' || c < 0x20)
        {
            char buf[4];
            std::snprintf(buf, sizeof buf, "%%%02X", (unsigned) c);
            o += buf;
        }
        else
        {
            o += ch;
        }
    }
    return o;
}

inline std::string unescape(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size())
        {
            const std::string hex = s.substr(i + 1, 2);
            char* end = nullptr;
            const long v = std::strtol(hex.c_str(), &end, 16);
            if (end == hex.c_str() + 2)
            {
                o += (char) v;
                i += 2;
                continue;
            }
        }
        o += s[i];
    }
    return o;
}

inline std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i)
    {
        if (i == s.size() || s[i] == sep)
        {
            out.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

// ---- Simple view: module order per layer ----

using Order = std::vector<std::pair<std::string, std::vector<std::string>>>; // layer -> module titles

inline std::string orderToText(const Order& o)
{
    std::string t;
    for (auto& [layer, titles] : o)
    {
        if (!t.empty())
        {
            t += ';';
        }
        t += escape(layer) + '|';
        for (size_t i = 0; i < titles.size(); ++i)
        {
            t += (i ? "," : "") + escape(titles[i]);
        }
    }
    return t;
}

inline Order orderFromText(const std::string& text)
{
    Order o;
    if (text.empty())
    {
        return o;
    }
    for (auto& part : split(text, ';'))
    {
        const auto bar = part.find('|');
        if (bar == std::string::npos)
        {
            continue; // not ours: skipped
        }
        std::vector<std::string> titles;
        if (bar + 1 < part.size())
        {
            for (auto& t : split(part.substr(bar + 1), ','))
            {
                titles.push_back(unescape(t));
            }
        }
        o.push_back({unescape(part.substr(0, bar)), titles});
    }
    return o;
}

// The modules' order after a saved one: indices into defaults (titles, duplicates allowed). Saved titles in their
// saved order (each matched once, unknown ones skipped); a default module not in the saved list goes right after the
// module that precedes it by default (or first).
inline std::vector<size_t> applyOrder(const std::vector<std::string>& defaults, const std::vector<std::string>& saved)
{
    std::vector<size_t> out;
    std::vector<bool> used(defaults.size(), false);
    for (auto& t : saved)
    {
        for (size_t i = 0; i < defaults.size(); ++i)
        {
            if (!used[i] && defaults[i] == t)
            {
                used[i] = true;
                out.push_back(i);
                break;
            }
        }
    }
    for (size_t i = 0; i < defaults.size(); ++i)
    {
        if (used[i])
        {
            continue;
        }
        size_t at = 0; // after the nearest earlier default module already placed
        for (size_t j = i; j-- > 0;)
        {
            const auto it = std::find(out.begin(), out.end(), j);
            if (it != out.end())
            {
                at = (size_t) (it - out.begin()) + 1;
                break;
            }
        }
        out.insert(out.begin() + (long) at, i);
        used[i] = true;
    }
    return out;
}

// Move element from -> before index to (0..size; to == size: last). Returns false when nothing changes.
template <typename T> bool moveTo(std::vector<T>& v, size_t from, size_t to)
{
    if (from >= v.size() || to > v.size() || to == from || to == from + 1)
    {
        return false;
    }
    T x = v[from];
    v.erase(v.begin() + (long) from);
    v.insert(v.begin() + (long) (to > from ? to - 1 : to), x);
    return true;
}

// ---- Schematic view: block positions ----

using Positions = std::map<std::string, std::pair<float, float>>; // block id -> top left, grid units

inline float snap(float v, float step = 0.1f)
{
    return std::round(v / step) * step;
}

inline std::string positionsToText(const Positions& p)
{
    std::string t;
    char buf[64];
    for (auto& [id, xy] : p)
    {
        std::snprintf(buf, sizeof buf, "%.1f,%.1f", (double) xy.first, (double) xy.second);
        t += (t.empty() ? "" : ";") + escape(id) + ':' + buf;
    }
    return t;
}

inline Positions positionsFromText(const std::string& text)
{
    Positions p;
    if (text.empty())
    {
        return p;
    }
    for (auto& part : split(text, ';'))
    {
        const auto colon = part.rfind(':');
        if (colon == std::string::npos)
        {
            continue;
        }
        const auto xy = split(part.substr(colon + 1), ',');
        if (xy.size() != 2)
        {
            continue;
        }
        char *e1 = nullptr, *e2 = nullptr;
        const float x = std::strtof(xy[0].c_str(), &e1), y = std::strtof(xy[1].c_str(), &e2);
        if (e1 == xy[0].c_str() || e2 == xy[1].c_str() || !std::isfinite(x) || !std::isfinite(y) || x < 0 || y < 0)
        {
            continue;
        }
        p[unescape(part.substr(0, colon))] = {x, y};
    }
    return p;
}

struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;
};

// Overlap of two rectangles; touching edges is no overlap (small tolerance for float grid positions).
inline bool overlaps(const Rect& a, const Rect& b)
{
    const float eps = 0.01f;
    return a.x < b.x + b.w - eps && b.x < a.x + a.w - eps && a.y < b.y + b.h - eps && b.y < a.y + a.h - eps;
}

// Where a view's layout is kept (the editor fills it in): load() gives the instance's saved text, else the own
// default, else ""; save() keeps a new text for the instance; myDefault()/saveMyDefault() the own default for new
// instances (standalone.conf; "" forgets it).
struct Store
{
    std::function<std::string()> load, myDefault;
    std::function<void(const std::string&)> save, saveMyDefault;
    bool valid() const { return load && save && myDefault && saveMyDefault; }
};

} // namespace bj::layout
