#pragma once
// GLIS - the SEQUENCER's painted blocks (0.6).
// Each of the eleven effect rows is a strip of 512 cells, one 1/32 note each (16 bars of 4/4). A cell is either
// empty or part of a block. A second strip marks the first cell of every block, so two blocks side by side stay
// two blocks (each starts its effect again). A row can also be muted.
// Blocks are saved as text: "row:start:length" items with spaces between them, then "m<mask>" for the mutes.
#include <array>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <string>
#include <sstream>
#include <vector>
#include "../ParamDefs.h"

namespace glis
{
struct Blocks
{
    static constexpr int kWords = kCells / 64;
    using Row = std::array<uint64_t, kWords>;
    std::array<Row, kNumFx> on {}, start {};
    uint16_t muted = 0;

    static bool bit (const Row& r, int c) noexcept { return c >= 0 && c < kCells && ((r[(size_t) (c >> 6)] >> (c & 63)) & 1u) != 0; }
    static void setBit (Row& r, int c, bool v) noexcept
    {
        if (c < 0 || c >= kCells) return;
        const uint64_t m = (uint64_t) 1 << (c & 63);
        if (v) r[(size_t) (c >> 6)] |= m; else r[(size_t) (c >> 6)] &= ~m;
    }

    bool isOn (int row, int c) const noexcept { return row >= 0 && row < kNumFx && bit (on[(size_t) row], c); }
    bool isStart (int row, int c) const noexcept { return row >= 0 && row < kNumFx && bit (start[(size_t) row], c); }
    bool isMuted (int row) const noexcept { return row >= 0 && row < kNumFx && ((muted >> row) & 1) != 0; }
    void setMuted (int row, bool m) noexcept
    {
        if (row < 0 || row >= kNumFx) return;
        if (m) muted = (uint16_t) (muted | (1u << row)); else muted = (uint16_t) (muted & ~(1u << row));
    }

    bool rowEmpty (int row) const noexcept
    {
        for (auto w : on[(size_t) row]) if (w != 0) return false;
        return true;
    }
    bool empty() const noexcept
    {
        for (int r = 0; r < kNumFx; ++r) if (! rowEmpty (r)) return false;
        return true;
    }
    void clear() noexcept { for (auto& r : on) r.fill (0); for (auto& r : start) r.fill (0); muted = 0; }
    void clearRow (int row) noexcept { if (row >= 0 && row < kNumFx) { on[(size_t) row].fill (0); start[(size_t) row].fill (0); } }

    /** The block cell c belongs to: its first cell and its length. False when the cell is empty. */
    bool blockAt (int row, int c, int& first, int& len) const noexcept
    {
        if (! isOn (row, c)) return false;
        int s = c;
        while (s > 0 && ! isStart (row, s) && isOn (row, s - 1)) --s;
        int e = c + 1;
        while (e < kCells && isOn (row, e) && ! isStart (row, e)) ++e;
        first = s; len = e - s;
        return true;
    }

    /** Clears cells [from, from+len), keeping what's left of any block it cut through as a block of its own. */
    void eraseRange (int row, int from, int len) noexcept
    {
        if (row < 0 || row >= kNumFx || len <= 0) return;
        from = std::clamp (from, 0, kCells);
        const int to = std::clamp (from + len, 0, kCells);
        auto& o = on[(size_t) row];
        auto& s = start[(size_t) row];
        for (int c = from; c < to; ++c) { setBit (o, c, false); setBit (s, c, false); }
        if (to < kCells && bit (o, to)) setBit (s, to, true);   // the tail of a block it cut starts a block of its own
    }

    /** Paints a block. Whatever it overlaps is replaced. */
    void addBlock (int row, int from, int len) noexcept
    {
        if (row < 0 || row >= kNumFx) return;
        from = std::clamp (from, 0, kCells - 1);
        len = std::clamp (len, 1, kCells - from);
        eraseRange (row, from, len);
        for (int c = from; c < from + len; ++c) setBit (on[(size_t) row], c, true);
        setBit (start[(size_t) row], from, true);
    }

    /** Adds a recorded block on top of what's there (REC in ADD): it joins any block it touches inside its span,
        and a block it starts inside keeps going. */
    void mergeBlock (int row, int from, int len) noexcept
    {
        if (row < 0 || row >= kNumFx) return;
        from = std::clamp (from, 0, kCells - 1);
        len = std::clamp (len, 1, kCells - from);
        const bool inside = isOn (row, from);
        for (int c = from; c < from + len; ++c)
        {
            setBit (on[(size_t) row], c, true);
            if (c > from) setBit (start[(size_t) row], c, false);
        }
        if (! inside) setBit (start[(size_t) row], from, true);
    }

    /** Takes one recorded take back out: every cell the take changed (before -> after) goes back to how it was
        before, and everything else stays as it is now, so painting done since then is kept. */
    static Blocks revert (const Blocks& now, const Blocks& before, const Blocks& after) noexcept
    {
        Blocks r = now;
        for (size_t row = 0; row < (size_t) kNumFx; ++row)
            for (size_t w = 0; w < (size_t) kWords; ++w)
            {
                const uint64_t mask = (before.on[row][w] ^ after.on[row][w]) | (before.start[row][w] ^ after.start[row][w]);
                r.on[row][w] = (now.on[row][w] & ~mask) | (before.on[row][w] & mask);
                r.start[row][w] = ((now.start[row][w] & ~mask) | (before.start[row][w] & mask)) & r.on[row][w];
            }
        // a block whose first cell went back to empty starts again at its next cell
        for (int row = 0; row < kNumFx; ++row)
            for (int c = 0; c < kCells; ++c)
                if (r.isOn (row, c) && (c == 0 || ! r.isOn (row, c - 1)))
                    setBit (r.start[(size_t) row], c, true);
        return r;
    }

    /** Every block on a row, as (first cell, length). */
    std::vector<std::pair<int, int>> blocksOf (int row) const
    {
        std::vector<std::pair<int, int>> v;
        for (int c = 0; c < kCells;)
        {
            int f = 0, l = 0;
            if (blockAt (row, c, f, l)) { v.push_back ({ f, l }); c = f + l; }
            else ++c;
        }
        return v;
    }

    int blockCount() const
    {
        int n = 0;
        for (int r = 0; r < kNumFx; ++r) n += (int) blocksOf (r).size();
        return n;
    }

    std::string toString() const
    {
        std::string s;
        for (int r = 0; r < kNumFx; ++r)
            for (auto [f, l] : blocksOf (r))
                s += (s.empty() ? "" : " ") + std::to_string (r) + ":" + std::to_string (f) + ":" + std::to_string (l);
        if (muted != 0) s += (s.empty() ? "m" : " m") + std::to_string ((int) muted);
        return s;
    }

    static Blocks fromString (const std::string& text)
    {
        Blocks b;
        std::istringstream in (text);
        std::string item;
        while (in >> item)
        {
            if (item[0] == 'm') { try { b.muted = (uint16_t) (std::stoi (item.substr (1)) & 0x7ff); } catch (...) {} continue; }
            int r = 0, f = 0, l = 0;
            if (std::sscanf (item.c_str(), "%d:%d:%d", &r, &f, &l) == 3 && r >= 0 && r < kNumFx && l > 0 && f >= 0 && f < kCells)
                b.addBlock (r, f, l);
        }
        return b;
    }

    bool operator== (const Blocks& o) const noexcept { return on == o.on && start == o.start && muted == o.muted; }
    bool operator!= (const Blocks& o) const noexcept { return ! (*this == o); }
};
} // namespace glis
