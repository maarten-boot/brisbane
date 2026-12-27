// T-V59 [S-V24] (G40): unit test of vst3-modern/common/BjLayout.h (moved modules: order and positions as text).
// build: g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-layout.cpp -o tmp/check-layout
// run:   tmp/check-layout   (exit 0 = all checks pass)
// Part of Brisbane (GPLv3); see ../../CREDITS.
#include "BjLayout.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace bj::layout;

static int checks = 0, bad = 0;
static void expect(bool ok, const char* what)
{
    ++checks;
    if (!ok)
    {
        ++bad;
        std::printf("FAIL %s\n", what);
    }
}

static std::vector<std::string> pick(const std::vector<std::string>& d, const std::vector<size_t>& idx)
{
    std::vector<std::string> o;
    for (auto i : idx)
    {
        o.push_back(d[i]);
    }
    return o;
}

int main()
{
    // escaping round trip, also the separators and a newline
    const std::string odd = "VCO 1, mod|x;y:z=w#%\n";
    expect(unescape(escape(odd)) == odd, "escape round trip");
    expect(escape(odd).find_first_of(",|;:=#\n") == std::string::npos, "escaped has no separators");
    expect(unescape("100%") == "100%", "lone % kept");
    expect(unescape("%4") == "%4", "short % kept");

    // order text round trip, empty layer (global modules), empty title list
    Order o{{"Upper", {"VCO", "VCF, 2", "ENV"}}, {"", {"FX"}}, {"Lower", {}}};
    expect(orderFromText(orderToText(o)) == o, "order round trip");
    expect(orderFromText("").empty(), "empty text, no order");
    expect(orderFromText("garbage;Upper|A").size() == 1, "part without | skipped");

    // applyOrder
    const std::vector<std::string> d{"VCO", "NOISE", "MIX", "VCF", "ENV"};
    expect(pick(d, applyOrder(d, {})) == d, "no saved order: default");
    expect(pick(d, applyOrder(d, {"ENV", "VCO", "NOISE", "MIX", "VCF"})) ==
               std::vector<std::string>({"ENV", "VCO", "NOISE", "MIX", "VCF"}),
           "full saved order");
    expect(pick(d, applyOrder(d, {"VCF", "GONE", "VCO"})) ==
               std::vector<std::string>({"VCF", "ENV", "VCO", "NOISE", "MIX"}),
           "unknown skipped, missing after their default predecessor");
    const std::vector<std::string> dup{"LFO", "ENV", "ENV"};
    expect(applyOrder(dup, {"ENV", "LFO", "ENV"}) == std::vector<size_t>({1, 0, 2}), "duplicate titles matched once");
    expect(applyOrder(dup, {"ENV", "ENV", "ENV", "LFO"}).size() == 3, "extra duplicates ignored");

    // moveTo: before index, == size = last; no-ops
    std::vector<int> v{0, 1, 2, 3};
    expect(moveTo(v, 3, 0) && v == std::vector<int>({3, 0, 1, 2}), "move last to first");
    expect(moveTo(v, 0, 4) && v == std::vector<int>({0, 1, 2, 3}), "move first to end");
    expect(!moveTo(v, 1, 1) && !moveTo(v, 1, 2), "move onto itself: no change");
    expect(!moveTo(v, 9, 0) && !moveTo(v, 0, 9), "out of range: no change");

    // positions
    Positions p{{"vco1", {1.0f, 2.5f}}, {"odd:id", {0.0f, 10.3f}}};
    const auto pt = positionsFromText(positionsToText(p));
    expect(pt.size() == 2 && pt.at("odd:id").second > 10.29f && pt.at("odd:id").second < 10.31f &&
               pt.at("vco1").first == 1.0f,
           "positions round trip, id with ':'");
    expect(positionsFromText("a:1,2;b:x,2;c:-1,2;d:3").size() == 1, "bad entries skipped (letters, negative, short)");
    expect(std::abs(snap(1.26f) - 1.3f) < 1e-4f && std::abs(snap(0.04f)) < 1e-4f, "snap 0.1");

    // overlap: touching is fine
    expect(!overlaps({0, 0, 2, 2}, {2, 0, 2, 2}), "touching right edge");
    expect(!overlaps({0, 0, 2, 2}, {0, 2, 2, 2}), "touching bottom edge");
    expect(overlaps({0, 0, 2, 2}, {1.9f, 1.9f, 2, 2}), "corner overlap");
    expect(overlaps({0, 0, 4, 4}, {1, 1, 1, 1}), "inside");

    std::printf("layout: checks=%d fail=%d\n", checks, bad);
    return bad == 0 ? 0 : 1;
}
