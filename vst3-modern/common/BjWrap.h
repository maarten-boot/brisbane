/*
 * Brisbane G18 (Plan P7.10, Spec S-V8): bounded phase wrap.
 *
 * The port's oscillators wrapped table positions with
 *     while (x >= n) x -= n;   while (x < 0) x += n;
 * At inf, or beyond 2^24 where x - n == x in float, such a loop never ends
 * and freezes the audio thread (found in AKS, P4.2). bjWrap() returns x in
 * [0, n) in bounded time; a non-finite x becomes 0.
 *
 * Bit-identical to the loops in normal use: inside [0, n) x is returned
 * as is, and one period out (the usual case) it does the loop's single
 * subtraction or addition. Only farther out does it use floor().
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#pragma once

#include <cmath>

inline float bjWrap(float x, float n)
{
    if (x >= 0.0f && x < n)
    {
        return x;
    }
    if (x >= n && x < n + n)
    {
        x -= n;
    }
    else if (x < 0.0f && x >= -n)
    {
        x += n;
    }
    else if (std::isfinite(x))
    {
        x -= n * std::floor(x / n);
    }
    else
    {
        return 0.0f;
    }
    // rounding (x just below 0 plus n, or the floor() path) can land on n
    return (x >= 0.0f && x < n) ? x : 0.0f;
}
