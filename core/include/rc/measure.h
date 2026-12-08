// Reluctant Astronaut Acoustics - measurement: log sweep, deconvolution, impulse analysis, responses.
#pragma once
#include "dsp.h"
#include <array>
#include <numeric>
#include <utility>

namespace rc {

// ------------------------------------------------------------------ Exponential sine sweep
struct Sweep
{
    double fs = 48000, f1 = 15, f2 = 22000, seconds = 6;
    int preSilence = 0;          // samples of silence before the sweep starts
    std::vector<float> signal;   // what is played (pre-silence + sweep + tail silence)
    size_t sweepLength = 0;
};

inline Sweep makeSweep (double fs, double seconds = 6.0, double levelDb = -12.0,
                        double f1 = 15.0, double f2 = 22000.0, double tailSeconds = 2.0)
{
    Sweep s; s.fs = fs; s.seconds = seconds; s.f1 = f1; s.f2 = std::min (f2, fs * 0.47);
    s.preSilence = (int) (0.3 * fs);
    s.sweepLength = (size_t) (seconds * fs);
    const double R = std::log (s.f2 / s.f1), A = dbToGain (levelDb);
    const size_t fadeIn = (size_t) (0.05 * fs), fadeOut = (size_t) (0.01 * fs);
    s.signal.assign ((size_t) s.preSilence + s.sweepLength + (size_t) (tailSeconds * fs), 0.0f);
    for (size_t i = 0; i < s.sweepLength; ++i)
    {
        const double t = (double) i / fs;
        double v = std::sin (2 * kPi * s.f1 * seconds / R * (std::exp (t * R / seconds) - 1.0));
        if (i < fadeIn) v *= 0.5 - 0.5 * std::cos (kPi * (double) i / fadeIn);
        if (i >= s.sweepLength - fadeOut) v *= 0.5 - 0.5 * std::cos (kPi * (double) (s.sweepLength - 1 - i) / fadeOut);
        s.signal[(size_t) s.preSilence + i] = (float) (A * v);
    }
    return s;
}

// Regularised spectral division: IR = Y X* / (|X|^2 + eps(f)). Outside the sweep band the
// regularisation is raised so out-of-band noise is not amplified. Distortion products of the
// exponential sweep land at negative time (end of the buffer) and never reach our windows.
inline std::vector<double> deconvolve (const std::vector<float>& recorded, const Sweep& s)
{
    const size_t n = nextPow2 (recorded.size() + s.signal.size());
    auto X = rfftPadded (s.signal, n), Y = rfftPadded (recorded, n);
    double peak = 0; for (auto& x : X) peak = std::max (peak, std::norm (x));
    const double binHz = s.fs / (double) n;
    for (size_t k = 0; k < n; ++k)
    {
        const double f = (k <= n / 2 ? k : n - k) * binHz;
        const bool inBand = f >= s.f1 * 1.2 && f <= s.f2 * 0.95;
        const double eps = peak * (inBand ? 1e-9 : 1e-1);
        Y[k] = Y[k] * std::conj (X[k]) / (std::norm (X[k]) + eps);
    }
    fft (Y, true);
    // The played signal starts with silence, so remove that offset: time zero = sweep start.
    std::vector<double> ir (n);
    for (size_t i = 0; i < n; ++i) ir[i] = Y[i].real();
    return ir;
}

struct ImpulseInfo
{
    double arrivalSamples = 0; // sub-sample position of the main peak
    size_t peakIndex = 0;
    double peakToNoiseDb = 0;
    bool clipped = false;
};

inline ImpulseInfo analyseImpulse (const std::vector<double>& ir, const std::vector<float>& recorded, double fs)
{
    ImpulseInfo info;
    const size_t search = std::min (ir.size() / 2, (size_t) (1.0 * fs)); // first second only
    size_t p = 0; double pk = 0;
    for (size_t i = 0; i < search; ++i) if (std::abs (ir[i]) > pk) { pk = std::abs (ir[i]); p = i; }
    info.peakIndex = p;
    double frac = 0;
    if (p > 0 && p + 1 < ir.size())
    {
        const double a = std::abs (ir[p - 1]), b = std::abs (ir[p]), c = std::abs (ir[p + 1]);
        const double d = a - 2 * b + c;
        if (std::abs (d) > 1e-15) frac = 0.5 * (a - c) / d;
    }
    info.arrivalSamples = (double) p + std::clamp (frac, -0.5, 0.5);
    // Noise: RMS well after the decay (0.9..1.3 s after peak), clamped to the buffer half.
    const size_t n0 = std::min (ir.size() / 2, p + (size_t) (0.9 * fs));
    const size_t n1 = std::min (ir.size() / 2, p + (size_t) (1.3 * fs));
    double e = 0; for (size_t i = n0; i < n1; ++i) e += ir[i] * ir[i];
    const double noiseRms = n1 > n0 ? std::sqrt (e / (double) (n1 - n0)) : 1e-12;
    info.peakToNoiseDb = gainToDb (pk / std::max (noiseRms, 1e-12));
    float m = 0; for (auto v : recorded) m = std::max (m, std::abs (v));
    info.clipped = m >= 0.99f;
    return info;
}

// Window a segment of the IR: starts `preMs` before the peak (half-Hann fade in) and is
// `lengthMs` long, with a half-Hann fade out over the last 30%.
inline std::vector<double> windowImpulse (const std::vector<double>& ir, size_t peak, double fs, double preMs, double lengthMs)
{
    // The fade-in never starts before the beginning of the buffer: if the peak is early, the
    // window starts at 0 and fades in over the samples that exist.
    const size_t pre = std::min ((size_t) (preMs * 1e-3 * fs), peak), len = (size_t) (lengthMs * 1e-3 * fs);
    const size_t start = peak - pre;
    std::vector<double> seg (len, 0.0);
    const size_t fadeOut = std::max<size_t> (1, (size_t) (len * 0.3));
    for (size_t i = 0; i < len && start + i < ir.size() / 2; ++i)
    {
        double w = 1.0;
        if (i < pre) w = 0.5 - 0.5 * std::cos (kPi * (double) i / (double) pre);
        if (i >= len - fadeOut) w = 0.5 + 0.5 * std::cos (kPi * (double) (i - (len - fadeOut)) / (double) fadeOut);
        seg[i] = ir[start + i] * w;
    }
    return seg;
}

// Frequency-dependent windowed response (power, on grid). Low frequencies see the whole room
// (long window); higher up the window shortens to ~`cycles` periods, so the result follows
// what the ear hears from direct sound plus early reflections rather than the late reverb.
// `includeEarly`: also take in sound that arrives before the main peak (a quarter of each window,
// up to 60 ms). Used when checking a correction, whose linear-phase bass part arrives early.
inline std::vector<double> fdwResponsePower (const std::vector<double>& ir, size_t peak, double fs, const LogGrid& g, double cycles = 15.0,
                                             bool includeEarly = false)
{
    const std::vector<double> lengthsMs { 500, 200, 80, 30, 12, 5 };
    std::vector<std::vector<double>> pw;
    for (double L : lengthsMs)
    {
        const double pre = includeEarly ? std::min (60.0, L * 0.25) : 1.0;
        auto seg = windowImpulse (ir, peak, fs, pre, L + pre);
        const size_t n = nextPow2 (std::max (seg.size(), (size_t) (fs * 0.5)));
        auto X = rfftPadded (seg, n);
        auto p = spectrumToGridPower (X, fs, g);
        // Shorter windows contain less energy of the decay; normalise each window's level at
        // its own valid band against the longest window happens implicitly via interpolation
        // in dB below, which is fine because the direct sound dominates at those frequencies.
        pw.push_back (std::move (p));
    }
    std::vector<double> out (g.size());
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double wantMs = std::clamp (cycles / g.f[i] * 1000.0, lengthsMs.back(), lengthsMs.front());
        size_t j = 0; while (j + 1 < lengthsMs.size() && lengthsMs[j + 1] >= wantMs) ++j;
        if (j + 1 >= lengthsMs.size()) { out[i] = pw.back()[i]; continue; }
        const double a = std::log (lengthsMs[j]), b = std::log (lengthsMs[j + 1]);
        const double t = (std::log (wantMs) - a) / (b - a);
        out[i] = std::pow (10.0, (powToDb (pw[j][i]) * (1 - t) + powToDb (pw[j + 1][i]) * t) / 10.0);
    }
    return out;
}

// Low-frequency excess phase (the part of the phase response that is not explained by the
// magnitude: room modes that ring late, port delay, reflections). Returned on the grid,
// unwrapped, with bulk delay removed, smoothed. The correction is the negative of this.
inline std::vector<double> lowFrequencyExcessPhase (const std::vector<double>& ir, size_t peak, double fs, const LogGrid& g)
{
    const double preMs = 2.0;
    auto seg = windowImpulse (ir, peak, fs, preMs, 300.0);
    const size_t n = nextPow2 (std::max ((size_t) (fs * 2), seg.size() * 2));
    auto H = rfftPadded (seg, n);
    std::vector<double> mag (n);
    for (size_t k = 0; k < n; ++k) mag[k] = std::abs (H[k]);
    auto Hmin = minimumPhaseFromMagnitude (mag);
    const size_t maxBin = std::min (n / 2, (size_t) (3000.0 / (fs / n)));
    std::vector<double> ph (maxBin), phMin (maxBin);
    for (size_t k = 0; k < maxBin; ++k) { ph[k] = std::arg (H[k]); phMin[k] = std::arg (Hmin[k]); }
    ph = unwrap (ph); phMin = unwrap (phMin);
    const double binHz = fs / (double) n;
    // Least-squares line (phase vs f) over 500..1500 Hz = bulk delay of the direct sound.
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int cnt = 0;
    for (size_t k = 0; k < maxBin; ++k)
    {
        const double f = k * binHz; if (f < 500 || f > 1500) continue;
        const double y = ph[k] - phMin[k];
        sx += f; sy += y; sxx += f * f; sxy += f * y; ++cnt;
    }
    const double slope = cnt > 1 ? (cnt * sxy - sx * sy) / (cnt * sxx - sx * sx) : 0.0;
    const double icpt = cnt > 1 ? (sy - slope * sx) / cnt : 0.0;
    const double icptWrap = std::round (icpt / (2 * kPi)) * 2 * kPi;
    std::vector<double> out (g.size(), 0.0);
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double f = g.f[i];
        if (f > 3000.0 * 0.95) { out[i] = 0; continue; }
        const double pos = f / binHz; size_t k = (size_t) pos; const double t = pos - k;
        if (k + 1 >= maxBin) { out[i] = 0; continue; }
        const double ex0 = ph[k] - phMin[k], ex1 = ph[k + 1] - phMin[k + 1];
        out[i] = (ex0 * (1 - t) + ex1 * t) - slope * f - icptWrap;
    }
    return smoothValues (out, g, [] (double) { return 3.0; });
}

// ------------------------------------------------------------------ Multi-position averaging
struct PositionCapture
{
    std::vector<double> powerOnGrid; // FDW response
    double weight = 1.0;
};

inline std::vector<double> averagePower (const std::vector<PositionCapture>& caps)
{
    if (caps.empty()) return {};
    std::vector<double> out (caps.front().powerOnGrid.size(), 0.0);
    double wsum = 0;
    for (auto& c : caps)
    {
        for (size_t i = 0; i < out.size(); ++i) out[i] += c.weight * c.powerOnGrid[i];
        wsum += c.weight;
    }
    for (auto& v : out) v /= wsum;
    return out;
}

// Microphone calibration: list of (Hz, dB deviation of the mic). Subtracted from responses.
struct MicCalibration
{
    std::vector<std::pair<double, double>> points;
    double at (double hz) const
    {
        if (points.empty()) return 0.0;
        if (hz <= points.front().first) return points.front().second;
        if (hz >= points.back().first) return points.back().second;
        auto it = std::lower_bound (points.begin(), points.end(), hz, [] (auto& p, double v) { return p.first < v; });
        auto a = *(it - 1), b = *it;
        const double t = std::log (hz / a.first) / std::log (b.first / a.first);
        return a.second * (1 - t) + b.second * t;
    }
};

// Variable smoothing used for the "fine" curve: 1/12 oct in the bass, 1/6 in the mids,
// 1/3 octave in the treble (roughly how hearing resolves detail).
inline double fineFraction (double hz) { return hz < 500 ? 12.0 : hz < 2000 ? 6.0 : 3.0; }
inline double coarseFraction (double hz) { return hz < 2000 ? 3.0 : 2.0; }

// Lowest usable frequency of the speaker in the room: first point below 200 Hz (scanning
// down) where the coarse response is 6 dB under the 200 Hz - 2 kHz average.
inline double estimateLowLimit (const std::vector<double>& coarseDb, const LogGrid& g)
{
    // One-octave smoothing fills narrow room dips (e.g. the front-wall cancellation), and the
    // response must stay low for half an octave below, so a dip is not mistaken for roll-off.
    const auto s = smoothValues (coarseDb, g, [] (double) { return 1.0; });
    const double ref = bandMean (s, g, 200, 2000);
    const int halfOct = g.pointsPerOctave / 2;
    for (int i = (int) g.size() - 1; i >= 0; --i)
    {
        if (g.f[(size_t) i] > 200) continue;
        bool stays = true;
        for (int k = i; k >= std::max (0, i - halfOct); --k) if (s[(size_t) k] >= ref - 6.0) { stays = false; break; }
        if (stays) return std::max (g.f[(size_t) i], 20.0);
    }
    return 20.0;
}

} // namespace rc
