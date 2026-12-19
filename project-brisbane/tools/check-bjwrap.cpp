// T-V38 [S-V8] (G18): unit test of vst3-modern/common/BjWrap.h.
// build + run: g++ -std=c++17 -O2 -I vst3-modern/common project-brisbane/tools/check-bjwrap.cpp -o <dir>/check-bjwrap && <dir>/check-bjwrap
// 1. Bit-identical to the old loops "while (x >= n) x -= n; while (x < 0) x += n;" for every x one period out or inside,
//    sampled densely (normal use: no change in sound).
// 2. Bounded: inf, -inf, NaN, +-1e30, 2^24 + n, -2^24 - n, FLT_MAX give a result in [0, n) (the old loop never ends there).
// 3. Far but finite values give x mod n (within float rounding).
// Prints WORKS/BROKEN per check, exit 0 when all pass.
#include "BjWrap.h"
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

static float oldLoop(float x, float n)
{
    while (x >= n) x -= n;
    while (x < 0) x += n;
    return x;
}

static int bad = 0;
static void report(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "WORKS" : "BROKEN", what);
    if (!ok) bad++;
}

int main()
{
    const float ns[] = {1024.0f, 4096.0f, 1000.0f, 3.0f};
    for (float n : ns)
    {
        // 1. identical bits for x in [-n, 2n), 2 million steps plus period edges
        long diff = 0, total = 0;
        const int steps = 2000000;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = -n + 3.0f * n * (float) i / (float) steps;
            if (x >= 2.0f * n) break;
            const float a = bjWrap(x, n), b = oldLoop(x, n);
            // the old loop could return n itself (x just below 0, x + n rounds to n): an index past the table; bjWrap gives 0
            if (b == n) { if (a != 0.0f) diff++; }
            else if (std::memcmp(&a, &b, sizeof a) != 0) diff++;
            total++;
        }
        const float edges[] = {0.0f, -0.0f, n, -n,
                               std::nextafter(n, 0.0f), std::nextafter(0.0f, -1.0f), std::nextafter(-n, 0.0f),
                               std::nextafter(2.0f * n, 0.0f)};
        for (float x : edges)
        {
            const float a = bjWrap(x, n), b = oldLoop(x, n);
            if (b == n) { if (a != 0.0f) diff++; }
            else if (std::memcmp(&a, &b, sizeof a) != 0 && !(a == 0.0f && b == 0.0f)) diff++;
            total++;
        }
        char what[160];
        std::snprintf(what, sizeof what, "n=%g: same as the old loop in [-n, 2n) (%ld values, %ld differ)", n, total, diff);
        report(diff == 0, what);

        // 2. bounded where the old loop hangs
        const float inf = std::numeric_limits<float>::infinity();
        const float far[] = {inf, -inf, std::nanf(""), 1e30f, -1e30f, 16777216.0f + n, -16777216.0f - n, FLT_MAX, -FLT_MAX};
        bool ok = true;
        for (float x : far)
        {
            const float a = bjWrap(x, n);
            if (!(a >= 0.0f && a < n)) ok = false;
        }
        std::snprintf(what, sizeof what, "n=%g: inf, NaN, +-1e30, +-(2^24 + n), +-FLT_MAX land in [0, n)", n);
        report(ok, what);

        // 3. far finite values: x mod n
        ok = true;
        const double xs[] = {10.5 * n, -10.25 * n, 1000.75 * n, -333.5 * n};
        for (double xd : xs)
        {
            const float a = bjWrap((float) xd, n);
            double want = std::fmod((double) (float) xd, (double) n);
            if (want < 0) want += n;
            if (std::fabs(a - want) > 1e-3 * n) ok = false;
        }
        std::snprintf(what, sizeof what, "n=%g: far finite values give x mod n", n);
        report(ok, what);
    }
    std::printf("RESULT %s (%d broken)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
