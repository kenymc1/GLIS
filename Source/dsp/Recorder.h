#pragma once
// GLIS - the drag-out recorder.
// Keeps the last half minute of what GLIS plays, and notes where each pattern starts and ends, so the
// screen can hand your DAW the last whole pattern you heard as an audio file.
// The audio thread calls write(); prepare() and grab() run on other threads (never at the same time as write()
// for prepare(), which the host only calls while audio is stopped).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

namespace glis
{
class Recorder
{
public:
    static constexpr double kSeconds = 30.0;
    static constexpr float kAudible = 1.0e-4f;   // about -80 dB: quieter than this counts as silence
    static constexpr int kSegments = 16;

    /** What a drag hands out. Empty when nothing audible has played yet. */
    struct Take
    {
        std::vector<float> left, right;
        double sampleRate = 44100.0, bpm = 120.0;
        int bars = 1, numerator = 4, denominator = 4;
        bool wholePattern = false;   // true: exactly one pattern, from its first beat; false: the last stretch of sound
        bool empty() const { return left.empty(); }
        int length() const { return (int) left.size(); }
    };

    void prepare (double sampleRate, int latencySamples)
    {
        std::lock_guard<std::mutex> lock (mutex);
        sr = sampleRate;
        latency = std::max (0, latencySamples);
        const auto want = (size_t) std::ceil (kSeconds * sampleRate);
        if (left.size() != want)
        {
            left.assign (want, 0.0f);
            right.assign (want, 0.0f);
        }
        written.store (0);
        segCount.store (0);
        segStart = -1;
        segPeak = 0.0f;
        segPlayed = false;
        lastAudible.store (-1);
    }

    /** One block of output. startAt: the sample in this block where a new pattern began (-1 for none).
        jumped: the song position jumped at the block's start, so a pattern in progress is broken.
        playing: the song is playing (not stopped, not the plugin's own clock). */
    void write (const float* l, const float* r, int n, int startAt, bool jumped,
                double bpm, int bars, int numerator, int denominator, bool playing = true) noexcept
    {
        const auto cap = (std::int64_t) left.size();
        if (cap == 0 || n <= 0) return;
        if (r == nullptr) r = l;
        curBpm.store (bpm); curBars.store (bars); curNum.store (numerator); curDen.store (denominator);
        const std::int64_t w0 = written.load (std::memory_order_relaxed);
        if (jumped) { segStart = -1; segPeak = 0.0f; }

        std::int64_t audible = -1;
        for (int i = 0; i < n; ++i)
        {
            if (i == startAt)
            {
                const std::int64_t at = w0 + i;
                const bool played = segPlayed && (playing || i == 0);   // samples before i in this block belong to it
                if (segStart >= 0 && at > segStart) pushSegment (segStart, at, segPeak, played, bpm, bars, numerator, denominator);
                segStart = at;
                segPeak = 0.0f;
                segPlayed = playing;
            }
            const auto k = (size_t) ((w0 + i) % cap);
            left[k] = l[i];
            right[k] = r[i];
            const float pk = std::max (std::abs (l[i]), std::abs (r[i]));
            if (pk > segPeak) segPeak = pk;
            if (pk > kAudible) audible = w0 + i;
        }
        if (! playing && startAt < 0) segPlayed = false;
        if (audible >= 0) lastAudible.store (audible, std::memory_order_relaxed);
        written.store (w0 + n, std::memory_order_release);
    }

    /** The last whole pattern that had sound in it (one your song played through first, so an echo tail after you stop
        doesn't win); if none, the last pattern-length stretch that ended in sound. */
    Take grab() const
    {
        std::lock_guard<std::mutex> lock (mutex);
        Take t;
        t.sampleRate = sr;
        const auto cap = (std::int64_t) left.size();
        if (cap == 0) return t;
        const std::int64_t w = written.load (std::memory_order_acquire);
        const std::int64_t margin = (std::int64_t) (sr * 1.0);   // room for the audio thread to keep writing while we copy
        const std::int64_t oldest = std::max<std::int64_t> (0, w - cap + margin);

        // newest whole pattern with sound in it: first one the song played all the way through, then any
        const int c = segCount.load (std::memory_order_acquire);
        for (int pass = 0; pass < 2; ++pass)
            for (int k = c - 1; k >= std::max (0, c - kSegments + 1); --k)
            {
                const auto& s = segs[(size_t) (k % kSegments)];
                const std::int64_t a = s.start.load() + latency, b = s.end.load() + latency;
                const bool played = s.played.load();
                if (segCount.load (std::memory_order_acquire) - k >= kSegments) break;   // overwritten while we looked
                if ((pass == 0 && ! played) || s.peak.load() <= kAudible || a < oldest || b > w || b <= a) continue;
                if (copy (t, a, b, cap))
                {
                    t.bpm = s.bpm.load(); t.bars = s.bars.load(); t.numerator = s.num.load(); t.denominator = s.den.load();
                    t.wholePattern = true;
                    return t;
                }
            }

        // otherwise the last pattern's worth of sound, ending where the sound ended
        const std::int64_t end = lastAudible.load() + 1;
        if (end <= 0 || end <= oldest) return t;
        t.bpm = curBpm.load(); t.bars = curBars.load(); t.numerator = curNum.load(); t.denominator = curDen.load();
        const double beats = t.bars * 4.0 * t.numerator / std::max (1, t.denominator);
        const auto len = (std::int64_t) std::llround (beats * 60.0 / std::max (1.0, t.bpm) * sr);
        const std::int64_t start = std::max (oldest, end - len);
        copy (t, start, std::min (end + (std::int64_t) (0.05 * sr), w), cap);   // a little after, so the last hit isn't cut
        return t;
    }

    std::int64_t samplesWritten() const { return written.load(); }

private:
    struct Segment
    {
        std::atomic<std::int64_t> start { 0 }, end { 0 };
        std::atomic<float> peak { 0.0f };
        std::atomic<bool> played { false };
        std::atomic<double> bpm { 120.0 };
        std::atomic<int> bars { 1 }, num { 4 }, den { 4 };
    };

    void pushSegment (std::int64_t a, std::int64_t b, float peak, bool played, double bpm, int bars, int num, int den) noexcept
    {
        const int c = segCount.load (std::memory_order_relaxed);
        auto& s = segs[(size_t) (c % kSegments)];
        s.start.store (a); s.end.store (b); s.peak.store (peak); s.played.store (played);
        s.bpm.store (bpm); s.bars.store (bars); s.num.store (num); s.den.store (den);
        segCount.store (c + 1, std::memory_order_release);
    }

    bool copy (Take& t, std::int64_t a, std::int64_t b, std::int64_t cap) const
    {
        if (b <= a) return false;
        t.left.resize ((size_t) (b - a));
        t.right.resize ((size_t) (b - a));
        for (std::int64_t i = a; i < b; ++i)
        {
            const auto k = (size_t) (i % cap);
            t.left[(size_t) (i - a)] = left[k];
            t.right[(size_t) (i - a)] = right[k];
        }
        // if the audio thread lapped us while we copied, the start of the copy is no good
        if (written.load (std::memory_order_acquire) - cap > a) { t.left.clear(); t.right.clear(); return false; }
        return true;
    }

    mutable std::mutex mutex;
    double sr = 44100.0;
    int latency = 0;
    std::vector<float> left, right;
    std::atomic<std::int64_t> written { 0 }, lastAudible { -1 };
    std::atomic<double> curBpm { 120.0 };
    std::atomic<int> curBars { 1 }, curNum { 4 }, curDen { 4 };
    std::array<Segment, kSegments> segs;
    std::atomic<int> segCount { 0 };

    // audio thread only
    std::int64_t segStart = -1;
    float segPeak = 0.0f;
    bool segPlayed = false;
};
} // namespace glis
