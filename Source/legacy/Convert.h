#pragma once
// GLIS - turns a set or preset made with GLIS 0.1 to 0.5 into 0.6's painted blocks.
// The old time lane (its points or nodes, and the FAST, SLOW, STOP and REVERSE lanes) is played through once,
// 1/32 note at a time: where it ran backwards becomes a REVERSE block, where it came to a halt (and the slowing
// before it) a STOP block, and where it ran slow a HALF block. Faster than normal has no effect in 0.6, so it is
// left out. Chop steps become REPEAT (RPT and GATE), SHUFFLE (SKIP) and GLITCH (GLCH) blocks, and the pad rows
// become blocks on their effects' rows. The pads' HOLD lengths set the new effects' lengths.
// Pure C++ with no JUCE, so the tests can check it on its own.
#include <cctype>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "LaneNodes.h"
#include "../dsp/Blocks.h"

namespace glis::legacy
{
using Values = std::map<std::string, float>;

struct Converted
{
    Blocks blocks;
    std::vector<std::pair<std::string, float>> params;   // new settings the old set implies
};

/** A set or preset from before 0.6: it has the time lane, chop steps or pad rows. */
inline bool isOld (const Values& v)
{
    return v.count ("lane_01") > 0 || v.count ("nodes") > 0 || v.count ("chop_01") > 0 || v.count ("pr_0_0") > 0;
}

/** Parameters only GLIS 0.1 to 0.5 had (they are dropped once a set is converted). */
inline bool isLegacyId (const std::string& id)
{
    auto starts = [&id] (const char* pre) { return id.rfind (pre, 0) == 0; };
    if (starts ("lane_") || starts ("chop_") || starts ("nt_") || starts ("nu_") || starts ("nb_") || starts ("pr_")
        || starts ("hold_") || starts ("mv_")) return true;
    // the FAST, SLOW, STOP and REVERSE lanes: fast_n, fast_t01 .. (careful: 0.6 has stop_len, rev_tail and so on)
    for (const std::string pre : { "fast", "slow", "stop", "rev" })
    {
        if (id == pre + "_n") return true;
        if (id.size() == pre.size() + 4 && id.rfind (pre + "_", 0) == 0)
        {
            const char w = id[pre.size() + 1];
            if ((w == 't' || w == 'u' || w == 'b') && std::isdigit ((unsigned char) id[pre.size() + 2]) && std::isdigit ((unsigned char) id[pre.size() + 3]))
                return true;
        }
    }
    return id == "nodes" || id == "glide" || id == "move_key" || id == "grid";
}

namespace detail
{
inline float get (const Values& v, const char* id, float def)
{
    const auto it = v.find (id);
    return it != v.end() ? it->second : def;
}
inline int geti (const Values& v, const char* id, int def) { return (int) std::lround (get (v, id, (float) def)); }

inline float pointsSpeedAt (const std::array<float, kNumPoints>& lane, bool glide, double phase)
{
    phase -= std::floor (phase);
    const double x = phase * kNumPoints;
    const int i = std::clamp ((int) x, 0, kNumPoints - 1);
    const float s0 = laneToSpeed (lane[(size_t) i]);
    if (! glide) return s0;
    const float s1 = laneToSpeed (lane[(size_t) ((i + 1) % kNumPoints)]);
    return s0 + (s1 - s0) * (float) (x - i);
}

inline float fxFactor (int lane, float u)
{
    u = std::clamp (u, 0.0f, 1.0f);
    switch (lane)
    {
        case 0:  return 1.0f + u;
        case 1:  return 1.0f - 0.75f * u;
        case 2:  return 1.0f - u;
        default: return 1.0f - 2.0f * u;
    }
}

/** The index of the list entry nearest to q (in quarter notes). */
inline int nearest (const std::vector<std::string>& list, double q, double barQ = 4.0)
{
    int best = 0;
    double err = 1.0e9;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const double d = std::abs (std::log2 (std::max (1.0e-6, noteQ (list[(size_t) i], barQ)) / std::max (1.0e-6, q)));
        if (d < err) { err = d; best = i; }
    }
    return best;
}
} // namespace detail

inline Converted convert (const Values& v)
{
    using namespace detail;
    Converted out;
    auto set = [&out] (const char* id, float val)
    {
        for (auto& [k, x] : out.params) if (k == id) { x = val; return; }
        out.params.push_back ({ id, val });
    };
    constexpr double barQ = 4.0;   // old sets are read in 4/4
    const int bars = lengthBars (geti (v, "pattern", 1), geti (v, "long_len", 0));
    const double patternQ = bars * barQ;
    const int cells = std::min (kCells, (int) std::lround (patternQ / kCellQ));

    // ---- the time lane, a 1/32 note at a time
    const bool glide = get (v, "glide", 1.0f) > 0.5f;
    const float depth = get (v, "speed", 100.0f) * 0.01f;
    LaneNodes nodes;
    nodes.n = std::clamp (geti (v, "nodes", 0), 0, kMaxNodes);
    for (int k = 0; k < nodes.n; ++k)
    {
        nodes.t[(size_t) k] = get (v, nodeId ('t', k).c_str(), 0.0f);
        nodes.u[(size_t) k] = get (v, nodeId ('u', k).c_str(), kLaneNormal);
        nodes.b[(size_t) k] = get (v, nodeId ('b', k).c_str(), 0.0f);
    }
    nodes.tidy();
    std::array<float, kNumPoints> points {};
    for (int k = 0; k < kNumPoints; ++k) points[(size_t) k] = get (v, laneId (k).c_str(), kLaneNormal);
    std::array<LaneNodes, kNumFxLanes> fx {};
    for (int L = 0; L < kNumFxLanes; ++L)
    {
        auto& f = fx[(size_t) L];
        f.n = std::clamp (geti (v, fxLaneId (L, 'n', 0).c_str(), 0), 0, kFxNodes);
        for (int k = 0; k < f.n; ++k)
        {
            f.t[(size_t) k] = get (v, fxLaneId (L, 't', k).c_str(), 0.0f);
            f.u[(size_t) k] = get (v, fxLaneId (L, 'u', k).c_str(), 0.0f);
            f.b[(size_t) k] = get (v, fxLaneId (L, 'b', k).c_str(), 0.0f);
        }
        f.tidy();
    }
    std::vector<float> speed ((size_t) cells, 1.0f);
    for (int c = 0; c < cells; ++c)
    {
        const double phase = ((double) c + 0.5) / (double) cells;
        float s = nodes.n > 0 ? nodeSpeedAt (nodes, glide, phase) : pointsSpeedAt (points, glide, phase);
        for (int L = 0; L < kNumFxLanes; ++L)
            if (fx[(size_t) L].n > 0) s *= fxFactor (L, nodeValueAt (fx[(size_t) L], glide, phase));
        speed[(size_t) c] = 1.0f + depth * (s - 1.0f);
    }
    // 0 none, 1 STOP, 2 HALF, 3 REVERSE
    std::vector<int> kind ((size_t) cells, 0);
    for (int c = 0; c < cells; ++c)
    {
        const float s = speed[(size_t) c];
        kind[(size_t) c] = s < -0.3f ? 3 : (std::abs (s) < 0.15f ? 1 : (s >= 0.15f && s < 0.85f ? 2 : 0));
    }
    // a gliding lane passes through a halt on its way into or out of backwards: that blip isn't a STOP
    for (int c = 0; c < cells;)
    {
        int e = c;
        while (e < cells && kind[(size_t) e] == kind[(size_t) c]) ++e;
        if (kind[(size_t) c] == 1 && e - c <= 2 && ((c > 0 && kind[(size_t) c - 1] == 3) || (e < cells && kind[(size_t) e] == 3)))
            for (int k = c; k < e; ++k) kind[(size_t) k] = 0;
        c = e;
    }
    // the slowing that leads into a stop is part of the STOP
    double longestFall = 0.0;
    for (int c = 0; c < cells; ++c)
    {
        if (kind[(size_t) c] != 1 || (c > 0 && kind[(size_t) c - 1] == 1)) continue;
        int b = c;
        while (b > 0 && kind[(size_t) b - 1] != 1 && kind[(size_t) b - 1] != 3 && speed[(size_t) b - 1] < 0.97f
               && speed[(size_t) b - 1] > speed[(size_t) b] - 1.0e-4f)
            --b;
        for (int k = b; k < c; ++k) kind[(size_t) k] = 1;
        longestFall = std::max (longestFall, (double) (c - b) * kCellQ);
    }
    double longestRev = 0.0, halfSum = 0.0;
    int halfCells = 0;
    for (int c = 0; c < cells;)
    {
        const int k = kind[(size_t) c];
        int e = c;
        while (e < cells && kind[(size_t) e] == k) ++e;
        if (k != 0)
        {
            const int row = k == 1 ? fxStop : (k == 2 ? fxHalf : fxRev);
            out.blocks.addBlock (row, c, e - c);
            if (k == 3) longestRev = std::max (longestRev, (e - c) * kCellQ);
            if (k == 2) for (int x = c; x < e; ++x) { halfSum += speed[(size_t) x]; ++halfCells; }
        }
        c = e;
    }

    // ---- the pads' HOLD lengths
    {
        const int hb = geti (v, "hold_brake", 0);
        set ("stop_len", (float) nearest (times::stopLen, hb > 0 ? holdQ (hb, barQ) : (longestFall > 0.0 ? longestFall : 1.0)));
        const int hs = geti (v, "hold_spin", 0);
        if (hs > 0) set ("spin_len", (float) nearest (times::spinLen, holdQ (hs, barQ)));
        const int hr = geti (v, "hold_repeat", 0);
        set ("rep_slice", (float) nearest (times::repSlice, hr > 0 ? holdQ (hr, barQ) : 0.5));
        const int hv = geti (v, "hold_reverse", 0);
        set ("rev_slice", (float) nearest (times::revSlice, longestRev > 0.0 ? std::min (barQ, longestRev) : (hv > 0 ? holdQ (hv, barQ) : barQ)));
        if (halfCells > 0)
        {
            const double avg = halfSum / halfCells;
            set ("half_speed", avg > 0.42 ? 0.0f : (avg > 0.29 ? 1.0f : 2.0f));
        }
        set ("stop_start", 0.0f);   // the old lane sped back up on its own
    }

    // ---- chop steps
    {
        const int grid = geti (v, "grid", 0);
        const double stepQ = grid == 1 ? 1.0 : (grid == 2 ? 0.5 : (grid == 3 ? 0.25 : patternQ / kNumSteps));
        const int stepCells = std::max (1, (int) std::lround (stepQ / kCellQ));
        const int chopLen = geti (v, "chop_len", 0) == 1 ? kMaxSteps : kNumSteps;
        const int steps = std::max (1, (int) std::ceil (patternQ / stepQ - 1.0e-6));
        int rpt = 0, gate = 0, skip = 0;
        for (int i = 0; i < steps; ++i)
        {
            const int k = geti (v, chopId (i % chopLen).c_str(), 0);
            const int at = i * stepCells;
            if (k == chopNone || at >= cells) continue;
            const int len = std::min (stepCells, cells - at);
            const int row = (k == chopRepeat || k == chopGate) ? fxRepeat : (k == chopSkip ? fxShuffle : fxGlitch);
            out.blocks.addBlock (row, at, len);
            rpt += k == chopRepeat ? 1 : 0; gate += k == chopGate ? 1 : 0; skip += k == chopSkip ? 1 : 0;
        }
        set ("seq_grid", (float) (grid == 1 ? 0 : (grid == 2 ? 1 : 2)));
        if (rpt + gate > 0) set ("rep_slice", (float) nearest (times::repSlice, stepQ));
        if (gate > rpt) set ("rep_gate", 5.0f);   // a GATE step was silence: a blip, then nothing
        if (skip > 0) { set ("shf_slice", (float) nearest (times::shfSlice, stepQ)); set ("shf_skip", 60.0f); set ("shf_amount", 30.0f); }
    }

    // ---- pad rows (1/8 steps)
    {
        static const int rowOf[] = { fxSpin, fxStop, fxHalf, fxRepeat, fxRev, fxGlitch };
        const int steps = std::min (kPadRowSteps, cells / 4);
        for (int m = 0; m < kNumMoves; ++m)
        {
            auto lit = [&] (int i)
            {
                const int w = geti (v, padRowId (m, i >> 4).c_str(), 0);
                return ((w >> (i & 15)) & 1) != 0;
            };
            const bool on = get (v, padRowOnId (m).c_str(), 1.0f) > 0.5f;
            const int row = rowOf[m];
            const bool rowHadBlocks = ! out.blocks.rowEmpty (row);
            bool any = false;
            for (int i = 0; i < steps;)
            {
                if (! lit (i)) { ++i; continue; }
                int j = i;
                while (j < steps && lit (j)) ++j;
                if (on || ! rowHadBlocks) { out.blocks.addBlock (row, i * 4, (j - i) * 4); any = true; }
                i = j;
            }
            if (any && ! on) out.blocks.setMuted (row, true);
        }
    }

    // settings that weren't there before 0.3 and 0.5 keep how those sets played
    if (v.count ("catch_up") == 0) set ("catch_up", 0.0f);
    if (v.count ("gl_mode") == 0) set ("gl_mode", 0.0f);
    return out;
}
} // namespace glis::legacy
