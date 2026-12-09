// Reluctant Astronaut Acoustics - checking a correction with real measurements:
// sweeps played through the correction filters, compared with sweeps without it.
#pragma once
#include "measure.h"
#include "design.h"

namespace rc {

// Sweep played through one channel's correction filter (same length as the original, the
// sweep's silent tail leaves room for the filter's own delay and ringing).
inline std::vector<float> filterSweep (const Sweep& s, const std::vector<float>& taps)
{
    std::vector<double> x (s.signal.begin(), s.signal.end()), h (taps.begin(), taps.end());
    auto y = convolve (x, h);
    std::vector<float> out (s.signal.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = (float) y[i];
    return out;
}

// Largest echo arriving 2-100 ms BEFORE the main peak, relative to the peak (dB).
// This is pre-ringing; below about -40 dB it is not audible.
inline double preRingingDb (const std::vector<double>& ir, size_t peak, double fs)
{
    const size_t a = peak > (size_t) (0.1 * fs) ? peak - (size_t) (0.1 * fs) : 0;
    const size_t b = peak > (size_t) (0.002 * fs) ? peak - (size_t) (0.002 * fs) : 0;
    double m = 0; for (size_t i = a; i < b; ++i) m = std::max (m, std::abs (ir[i]));
    return gainToDb (m / std::max (1e-12, std::abs (ir[peak])));
}

// Group delay (ms) on the grid between 20 Hz and 1 kHz, relative to the 1-2 kHz average, so it
// shows how late the bass arrives compared with the mids. 1/6-octave smoothing. 0 above 1 kHz.
inline std::vector<double> groupDelayMs (const std::vector<double>& ir, size_t peak, double fs, const LogGrid& g)
{
    auto seg = windowImpulse (ir, peak, fs, 5.0, 500.0);
    const size_t n = nextPow2 (std::max ((size_t) (fs * 2), seg.size() * 2));
    auto H = rfftPadded (seg, n);
    const double bin = fs / (double) n;
    const size_t maxK = (size_t) (2500.0 / bin);
    std::vector<double> ph (maxK);
    for (size_t k = 0; k < maxK; ++k) ph[k] = std::arg (H[k]);
    ph = unwrap (ph);
    auto gdAt = [&] (double f)   // averaged over a 1/6-octave band
    {
        const size_t a = std::max<size_t> (1, (size_t) (f * std::pow (2.0, -1.0 / 12) / bin));
        const size_t b = std::min (maxK - 1, std::max (a + 1, (size_t) (f * std::pow (2.0, 1.0 / 12) / bin)));
        return -(ph[b] - ph[a]) / (2 * kPi * (double) (b - a) * bin) * 1000.0;
    };
    double ref = 0; int nr = 0;
    for (double f = 1000; f <= 2000; f *= 1.1) { ref += gdAt (f); ++nr; }
    ref /= nr;
    std::vector<double> out (g.size(), 0.0);
    for (size_t i = 0; i < g.size(); ++i)
        if (g.f[i] >= 20 && g.f[i] <= 1000) out[i] = gdAt (g.f[i]) - ref;
    return out;
}

// Phase difference left minus right (degrees), 1/6-octave smoothed, on the grid up to 1 kHz.
// Both impulses must share the same time reference (same interface clock, same latency).
inline std::vector<double> lrPhaseDifferenceDeg (const std::vector<double>& l, size_t pl, const std::vector<double>& r, size_t pr,
                                                 double fs, const LogGrid& g)
{
    const size_t start = std::min (pl, pr);
    auto cut = [&] (const std::vector<double>& ir)
    {
        std::vector<double> seg ((size_t) (fs * 0.5), 0.0);
        const size_t s0 = start > (size_t) (0.005 * fs) ? start - (size_t) (0.005 * fs) : 0;
        for (size_t i = 0; i < seg.size() && s0 + i < ir.size() / 2; ++i)
        {
            const double t = (double) i / (double) seg.size();
            seg[i] = ir[s0 + i] * (t > 0.7 ? 0.5 + 0.5 * std::cos (kPi * (t - 0.7) / 0.3) : 1.0);
        }
        return seg;
    };
    const size_t n = nextPow2 ((size_t) (fs * 2));
    auto L = rfftPadded (cut (l), n), R = rfftPadded (cut (r), n);
    const double bin = fs / (double) n;
    std::vector<double> out (g.size(), 0.0);
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double f = g.f[i];
        if (f < 20 || f > 1000) continue;
        const size_t a = std::max<size_t> (1, (size_t) (f * std::pow (2.0, -1.0 / 12) / bin));
        const size_t b = std::max (a, (size_t) (f * std::pow (2.0, 1.0 / 12) / bin));
        cd sum (0, 0);
        for (size_t k = a; k <= b; ++k) sum += L[k] * std::conj (R[k]) / (std::abs (L[k]) * std::abs (R[k]) + 1e-20);
        out[i] = std::arg (sum) * 180.0 / kPi;
    }
    return out;
}

// RMS deviation (dB) of a response from a target between two frequencies, after matching their
// levels over 300 Hz - 3 kHz.
inline double deviationFromTarget (const std::vector<double>& db, const std::vector<double>& target, const LogGrid& g, double lo, double hi)
{
    std::vector<double> d (g.size());
    for (size_t i = 0; i < g.size(); ++i) d[i] = db[i] - target[i];
    const double ref = bandMean (d, g, 300, 3000);
    double s = 0; int n = 0;
    for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) { s += (d[i] - ref) * (d[i] - ref); ++n; }
    return n ? std::sqrt (s / n) : 0.0;
}

// Spread (standard deviation, ms) of the group delay between two frequencies.
inline double spreadMs (const std::vector<double>& gd, const LogGrid& g, double lo, double hi)
{
    double m = 0; int n = 0;
    for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) { m += gd[i]; ++n; }
    if (! n) return 0; m /= n;
    double s = 0; for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) s += (gd[i] - m) * (gd[i] - m);
    return std::sqrt (s / n);
}

// Median of |value| between two frequencies.
inline double medianAbs (const std::vector<double>& v, const LogGrid& g, double lo, double hi)
{
    std::vector<double> a;
    for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) a.push_back (std::abs (v[i]));
    if (a.empty()) return 0;
    std::nth_element (a.begin(), a.begin() + (long) a.size() / 2, a.end());
    return a[a.size() / 2];
}

} // namespace rc

namespace rc {

// How well two measurements of the same speakers agree (e.g. ours and REW's), after matching
// their levels over 300 Hz - 3 kHz. RMS differences in dB, averaged over left and right.
struct MatchResult { double bass = 0, mids = 0, treble = 0, overall = 0; int grade = 0; };

inline const char* matchGradeName (int g)
{
    const char* n[] = { "No match", "Poor match", "Moderate match", "Good match", "Great match", "Perfect match" };
    return n[std::clamp (g, 0, 5)];
}

inline MatchResult compareProfiles (const Profile& a, const Profile& b)
{
    MatchResult m;
    const auto& g = a.grid;
    if (b.grid.size() != g.size() || a.channels.size() < 2 || b.channels.size() < 2) return m;
    auto rms = [&] (const std::vector<double>& x, const std::vector<double>& y, double lo, double hi)
    {
        std::vector<double> d (g.size());
        for (size_t i = 0; i < g.size(); ++i) d[i] = x[i] - y[i];
        const double ref = bandMean (d, g, 300, 3000);
        double s = 0; int n = 0;
        for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) { s += (d[i] - ref) * (d[i] - ref); ++n; }
        return n ? std::sqrt (s / n) : 0.0;
    };
    // Below the speakers' low limit both measurements are mostly noise and room roll-off, and above
    // 12 kHz the two microphones differ more than the room does, so those ends are left out.
    const double lo = std::max (30.0, std::min (a.channels[0].fLow, b.channels[0].fLow) * 0.8);
    for (size_t c = 0; c < 2; ++c)
    {
        const auto& x = a.channels[c].coarseDb; const auto& y = b.channels[c].coarseDb;
        m.bass += 0.5 * rms (x, y, lo, 300);
        m.mids += 0.5 * rms (x, y, 300, 3000);
        m.treble += 0.5 * rms (x, y, 3000, 12000);
        m.overall += 0.5 * rms (x, y, lo, 12000);
    }
    m.grade = m.overall <= 0.75 ? 5 : m.overall <= 1.5 ? 4 : m.overall <= 2.5 ? 3 : m.overall <= 4.0 ? 2 : m.overall <= 6.0 ? 1 : 0;
    return m;
}

} // namespace rc
