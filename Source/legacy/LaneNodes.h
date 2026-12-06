#pragma once
// GLIS - the time lane as nodes (added in 0.4).
// A node sits at a place in the pattern (0..1) with a speed (a lane height, see laneToSpeed). With MOTION on
// GLIDE the speed slides from each node to the next, bent by that node's BEND; on STEP it holds until the
// next node. The last node runs on into the first one, because the pattern loops.
// Sets and presets from before 0.4 have no nodes: they keep playing their 32 points exactly as before.
#include <algorithm>
#include <array>
#include <cmath>
#include "OldIds.h"

namespace glis::legacy
{
struct LaneNodes
{
    int n = 0;                                  // 0 = no nodes: the 32 points play (sets made before 0.4)
    std::array<float, kMaxNodes> t {}, u {}, b {};

    void clear() noexcept { n = 0; }
    bool add (float time, float height, float bend = 0.0f) noexcept
    {
        if (n >= kMaxNodes) return false;
        t[(size_t) n] = time; u[(size_t) n] = height; b[(size_t) n] = bend; ++n;
        return true;
    }
    void remove (int i) noexcept
    {
        if (i < 0 || i >= n) return;
        for (int k = i; k < n - 1; ++k) { t[(size_t) k] = t[(size_t) k + 1]; u[(size_t) k] = u[(size_t) k + 1]; b[(size_t) k] = b[(size_t) k + 1]; }
        --n;
    }
    /** Keeps every node inside the pattern, in time order, two never on the same spot. */
    void tidy() noexcept
    {
        n = std::clamp (n, 0, kMaxNodes);
        for (int i = 0; i < n; ++i)
        {
            float x = t[(size_t) i];
            if (! std::isfinite (x)) x = 0.0f;
            x -= std::floor (x);
            t[(size_t) i] = std::clamp (x, 0.0f, 1.0f - 1.0e-6f);
            u[(size_t) i] = std::clamp (std::isfinite (u[(size_t) i]) ? u[(size_t) i] : kLaneNormal, 0.0f, 1.0f);
            b[(size_t) i] = std::clamp (std::isfinite (b[(size_t) i]) ? b[(size_t) i] : 0.0f, -1.0f, 1.0f);
        }
        for (int i = 1; i < n; ++i)   // insertion sort: at most 64, and almost always sorted already
            for (int k = i; k > 0 && t[(size_t) k] < t[(size_t) k - 1]; --k)
            {
                std::swap (t[(size_t) k], t[(size_t) k - 1]);
                std::swap (u[(size_t) k], u[(size_t) k - 1]);
                std::swap (b[(size_t) k], b[(size_t) k - 1]);
            }
        for (int i = n - 1; i > 0; --i)
            if (t[(size_t) i] - t[(size_t) i - 1] < 1.0e-5f) remove (i);
    }
};

/** How far along a bent segment the speed has moved (0..1), for a BEND from -1 to 1. Above 0 it starts
    gently and lands hard (like a tape stop), below 0 it moves fast first and settles in. */
inline float bendCurve (float f, float bend) noexcept
{
    f = std::clamp (f, 0.0f, 1.0f);
    if (std::abs (bend) < 1.0e-4f) return f;
    const float e = std::exp2 (3.0f * std::abs (bend));
    return bend > 0.0f ? std::pow (f, e) : 1.0f - std::pow (1.0f - f, e);
}

/** The node a moment in the pattern (0..1) belongs to: the last one at or before it, or the last of all
    (running on from the pattern before) when the moment comes before the first node. */
inline int nodeAt (const LaneNodes& L, double phase) noexcept
{
    if (L.n <= 0) return -1;
    if (phase < (double) L.t[0]) return L.n - 1;
    int lo = 0, hi = L.n - 1;
    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;
        if ((double) L.t[(size_t) mid] <= phase) lo = mid; else hi = mid - 1;
    }
    return lo;
}

/** The speed of the node lane at a point in the pattern (phase 0..1), exactly as the engine plays it. */
inline float nodeSpeedAt (const LaneNodes& L, bool glide, double phase) noexcept
{
    if (L.n <= 0) return 1.0f;
    phase -= std::floor (phase);
    const int k = nodeAt (L, phase);
    const float s0 = laneToSpeed (L.u[(size_t) k]);
    if (! glide || L.n == 1) return s0;
    double tk = L.t[(size_t) k];
    const int nx = k + 1 < L.n ? k + 1 : 0;
    double tn = (double) L.t[(size_t) nx];
    if (phase < tk) tk -= 1.0;                  // before the first node: running on from the last node of the pattern before
    else if (nx == 0) tn += 1.0;                // after the last node: heading for the first node of the next pattern
    const double span = tn - tk;
    if (span <= 1.0e-9) return s0;
    const float s1 = laneToSpeed (L.u[(size_t) nx]);
    const float f = bendCurve ((float) ((phase - tk) / span), L.b[(size_t) k]);
    return s0 + (s1 - s0) * f;
}

/** The height of a node lane at a point (0..1), sliding from node to node like the speed does: for the FAST,
    SLOW, STOP and REVERSE lanes (0.5). No nodes is 0, which does nothing. */
inline float nodeValueAt (const LaneNodes& L, bool glide, double phase) noexcept
{
    if (L.n <= 0) return 0.0f;
    phase -= std::floor (phase);
    const int k = nodeAt (L, phase);
    const float v0 = L.u[(size_t) k];
    if (! glide || L.n == 1) return v0;
    double tk = L.t[(size_t) k];
    const int nx = k + 1 < L.n ? k + 1 : 0;
    double tn = (double) L.t[(size_t) nx];
    if (phase < tk) tk -= 1.0;
    else if (nx == 0) tn += 1.0;
    const double span = tn - tk;
    if (span <= 1.0e-9) return v0;
    const float f = bendCurve ((float) ((phase - tk) / span), L.b[(size_t) k]);
    return v0 + (L.u[(size_t) nx] - v0) * f;
}

namespace nodefit
{
/** Speed of point i of a looping run of speeds (i may be past the end). */
inline float speedOf (const float* s, int count, int i) noexcept { return s[((i % count) + count) % count]; }

/** The bend (from a small set) that best fits the speeds between points i and j, and how far off it is. */
inline float bestBend (const float* s, int count, int i, int j, bool allowBend, float& err) noexcept
{
    const float a = speedOf (s, count, i), z = speedOf (s, count, j);
    float best = 0.0f;
    err = 1.0e9f;
    const int steps = allowBend ? 40 : 0;
    for (int q = -steps; q <= steps; q += 1)
    {
        const float bend = steps > 0 ? (float) q / (float) steps : 0.0f;
        float worst = 0.0f;
        // checked at every point and half way between points, against the straight slides the 32 points played
        for (int m = 2 * i + 1; m < 2 * j; ++m)
        {
            const int k = m / 2;
            const float want = (m % 2 == 0) ? speedOf (s, count, k) : 0.5f * (speedOf (s, count, k) + speedOf (s, count, k + 1));
            const float f = bendCurve ((float) (0.5 * m - i) / (float) (j - i), bend);
            worst = std::max (worst, std::abs (a + (z - a) * f - want));
            if (worst > err) break;
        }
        if (worst < err - 1.0e-7f || (std::abs (worst - err) <= 1.0e-7f && std::abs (bend) < std::abs (best))) { err = worst; best = bend; }
    }
    return best;
}
} // namespace nodefit


/** Turns 32 lane speeds (one per 1/32 of the pattern, the way the lane worked before 0.4) into as few nodes as
    play them. tolerance 0 keeps the sound exactly; a little tolerance lets curved runs become one bent segment. */
inline LaneNodes nodesFromSpeeds (const std::array<float, kNumPoints>& speeds, bool glide, float tolerance) noexcept
{
    LaneNodes L;
    std::array<float, kNumPoints> clamped {};
    for (int i = 0; i < kNumPoints; ++i) clamped[(size_t) i] = std::clamp (speeds[(size_t) i], -1.0f, 2.0f);   // the lane's range, as before 0.4
    const float* s = clamped.data();
    const int N = kNumPoints;
    const float tol = std::max (tolerance, 1.0e-5f);
    if (! glide)
    {
        // STEP: a node wherever the speed changes
        for (int i = 0; i < N; ++i)
            if (i == 0 || std::abs (s[i] - s[i - 1]) > tol) L.add ((float) i / (float) N, speedToLane (s[i]));
        return L;
    }
    // GLIDE: from each node, reach as far as one straight (or, with tolerance, bent) segment still plays it
    int i = 0;
    while (i < N)
    {
        int bestJ = i + 1;
        float bestBendHere = 0.0f;
        for (int j = i + 2; j <= N; ++j)
        {
            float err = 0.0f;
            const float bend = nodefit::bestBend (s, N, i, j, tolerance > 0.0f, err);
            if (err > tol) break;
            bestJ = j; bestBendHere = bend;
        }
        L.add ((float) i / (float) N, speedToLane (s[i]), bestBendHere);
        i = bestJ;
    }
    return L;
}

/** The same, from lane heights (the 32 points' parameter values). */
inline LaneNodes nodesFromPoints (const std::array<float, kNumPoints>& heights, bool glide, float tolerance) noexcept
{
    std::array<float, kNumPoints> s {};
    for (int i = 0; i < kNumPoints; ++i) s[(size_t) i] = laneToSpeed (heights[(size_t) i]);
    return nodesFromSpeeds (s, glide, tolerance);
}

/** The lane played back to front. */
inline LaneNodes flipNodes (const LaneNodes& L, bool glide) noexcept
{
    LaneNodes out;
    for (int k = 0; k < L.n; ++k)
    {
        const int nx = (k + 1) % L.n;
        if (glide) out.add (1.0f - L.t[(size_t) nx], L.u[(size_t) nx], -L.b[(size_t) k]);
        else out.add (L.n == 1 ? 0.0f : 1.0f - L.t[(size_t) nx], L.u[(size_t) k]);
    }
    // a node that lands on 1.0 is the start of the next pattern
    for (int k = 0; k < out.n; ++k) if (out.t[(size_t) k] >= 1.0f) out.t[(size_t) k] = 0.0f;
    out.tidy();
    return out;
}
} // namespace glis::legacy
