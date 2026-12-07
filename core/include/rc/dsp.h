// Reluctant Astronaut Acoustics - core DSP utilities (FFT, log-frequency grid, smoothing, min-phase).
// Header-only, no JUCE dependency, so it can be unit tested anywhere.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace rc {

using cd = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;
constexpr double kSpeedOfSound = 343.0; // m/s at ~20 C

inline size_t nextPow2 (size_t n) { size_t p = 1; while (p < n) p <<= 1; return p; }

// In-place iterative radix-2 FFT. Size must be a power of two. Inverse is scaled by 1/N.
inline void fft (std::vector<cd>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / (double) len * (inverse ? 1.0 : -1.0);
        const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            cd w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const cd u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if (inverse) for (auto& x : a) x /= (double) n;
}

template <typename T>
inline std::vector<cd> rfftPadded (const std::vector<T>& x, size_t nfft)
{
    std::vector<cd> a (nfft);
    for (size_t i = 0; i < std::min (x.size(), nfft); ++i) a[i] = (double) x[i];
    fft (a, false);
    return a;
}

// Linear convolution via FFT.
inline std::vector<double> convolve (const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.empty() || b.empty()) return {};
    const size_t outLen = a.size() + b.size() - 1, n = nextPow2 (outLen);
    auto A = rfftPadded (a, n), B = rfftPadded (b, n);
    for (size_t i = 0; i < n; ++i) A[i] *= B[i];
    fft (A, true);
    std::vector<double> y (outLen);
    for (size_t i = 0; i < outLen; ++i) y[i] = A[i].real();
    return y;
}

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (g, 1e-12)); }
inline double powToDb (double p)   { return 10.0 * std::log10 (std::max (p, 1e-24)); }

// -------------------------------------------------------------------------------------------
// Log-spaced frequency grid. All profiles, targets and corrections live on this grid, so a
// profile measured at 48 kHz can be turned into filters at any host sample rate.
struct LogGrid
{
    double f0 = 10.0, f1 = 24000.0;
    int pointsPerOctave = 48;
    std::vector<double> f;

    size_t size() const { return f.size(); }
    double octaveOf (double hz) const { return std::log2 (hz / f0); }

    // Linear interpolation in log-frequency; values are held at the ends.
    double interp (const std::vector<double>& v, double hz) const
    {
        if (hz <= f.front()) return v.front();
        if (hz >= f.back()) return v.back();
        const double pos = octaveOf (hz) * pointsPerOctave;
        const size_t i = (size_t) pos;
        const double t = pos - (double) i;
        return v[i] * (1.0 - t) + v[std::min (i + 1, v.size() - 1)] * t;
    }
};

inline LogGrid makeGrid (double f0 = 10.0, double f1 = 24000.0, int ppo = 48)
{
    LogGrid g; g.f0 = f0; g.f1 = f1; g.pointsPerOctave = ppo;
    const int n = (int) std::floor (std::log2 (f1 / f0) * ppo) + 1;
    for (int i = 0; i < n; ++i) g.f.push_back (f0 * std::pow (2.0, (double) i / ppo));
    return g;
}

// Spectrum (nfft bins) -> power on grid. At high frequencies several bins fall inside one grid
// cell and are power-averaged; at low frequencies the nearest bins are interpolated.
inline std::vector<double> spectrumToGridPower (const std::vector<cd>& X, double fs, const LogGrid& g)
{
    const size_t n = X.size(), half = n / 2;
    const double binHz = fs / (double) n;
    const double halfCell = std::pow (2.0, 0.5 / g.pointsPerOctave);
    std::vector<double> out (g.size(), 0.0);
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double fc = g.f[i];
        if (fc >= fs * 0.5) { out[i] = i ? out[i - 1] : 0.0; continue; }
        const size_t lo = (size_t) std::ceil (fc / halfCell / binHz);
        const size_t hi = std::min (half, (size_t) std::floor (fc * halfCell / binHz));
        if (hi >= lo + 1)
        {
            double s = 0; for (size_t k = lo; k <= hi; ++k) s += std::norm (X[k]);
            out[i] = s / (double) (hi - lo + 1);
        }
        else
        {
            const double pos = fc / binHz;
            const size_t k = std::min ((size_t) pos, half - 1);
            const double t = pos - (double) k;
            out[i] = std::norm (X[k]) * (1.0 - t) + std::norm (X[k + 1]) * t;
        }
    }
    return out;
}

// Fractional-octave smoothing on the grid. `fractionAt(hz)` returns N for 1/N octave.
// Power-domain averaging (energy), returned in dB.
template <typename FractionFn>
inline std::vector<double> smoothPowerToDb (const std::vector<double>& power, const LogGrid& g, FractionFn fractionAt)
{
    std::vector<double> out (power.size());
    for (size_t i = 0; i < power.size(); ++i)
    {
        const double frac = std::max (0.5, fractionAt (g.f[i]));
        const int w = std::max (0, (int) std::round (g.pointsPerOctave / frac * 0.5));
        const int a = std::max (0, (int) i - w), b = std::min ((int) power.size() - 1, (int) i + w);
        double s = 0; for (int k = a; k <= b; ++k) s += power[(size_t) k];
        out[i] = powToDb (s / (double) (b - a + 1));
    }
    return out;
}

// Same, but averaging values directly (for dB curves or unwrapped phase).
template <typename FractionFn>
inline std::vector<double> smoothValues (const std::vector<double>& v, const LogGrid& g, FractionFn fractionAt)
{
    std::vector<double> out (v.size());
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double frac = std::max (0.25, fractionAt (g.f[i]));
        const int w = std::max (0, (int) std::round (g.pointsPerOctave / frac * 0.5));
        const int a = std::max (0, (int) i - w), b = std::min ((int) v.size() - 1, (int) i + w);
        double s = 0; for (int k = a; k <= b; ++k) s += v[(size_t) k];
        out[i] = s / (double) (b - a + 1);
    }
    return out;
}

// Mean of a grid curve between two frequencies.
inline double bandMean (const std::vector<double>& v, const LogGrid& g, double lo, double hi)
{
    double s = 0; int n = 0;
    for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) { s += v[i]; ++n; }
    return n ? s / n : 0.0;
}

// Minimum-phase spectrum with the given magnitude (full nfft bins, Hermitian), via the real
// cepstrum. Returns complex spectrum.
inline std::vector<cd> minimumPhaseFromMagnitude (const std::vector<double>& mag)
{
    const size_t n = mag.size();
    std::vector<cd> c (n);
    for (size_t k = 0; k < n; ++k) c[k] = std::log (std::max (mag[k], 1e-9));
    fft (c, true);
    // Fold the cepstrum onto positive quefrencies.
    for (size_t k = 1; k < n / 2; ++k) { c[k] *= 2.0; c[n - k] = 0.0; }
    c[n / 2] = c[n / 2]; // Nyquist term kept as is
    fft (c, false);
    for (auto& z : c) z = std::exp (z);
    return c;
}

inline std::vector<double> unwrap (const std::vector<double>& ph)
{
    std::vector<double> out (ph.size());
    double off = 0;
    for (size_t i = 0; i < ph.size(); ++i)
    {
        if (i)
        {
            const double d = ph[i] - ph[i - 1];
            if (d > kPi) off -= 2 * kPi; else if (d < -kPi) off += 2 * kPi;
        }
        out[i] = ph[i] + off;
    }
    return out;
}

} // namespace rc
