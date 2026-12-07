// Reluctant Astronaut Acoustics - FIR synthesis from a Correction, at any sample rate.
#pragma once
#include "design.h"

namespace rc {

enum class PhaseMode { Linear = 0, LowLatency = 1 };

struct FilterSet
{
    std::vector<std::vector<float>> taps; // one per channel, all the same length
    int latencySamples = 0;
    double sampleRate = 48000;
};

// FIR length for a mode: ~170 ms gives ~6 Hz resolution, enough for room modes.
inline size_t firLengthFor (double fs) { return nextPow2 ((size_t) (fs * 0.17)); }

inline std::vector<double> gridToBinsDb (const LogGrid& g, const std::vector<double>& v, double fs, size_t nfft)
{
    std::vector<double> out (nfft / 2 + 1);
    for (size_t k = 0; k <= nfft / 2; ++k) out[k] = g.interp (v, std::max (g.f0, k * fs / (double) nfft));
    return out;
}

inline FilterSet synthesise (const Correction& c, double fs, PhaseMode mode, double extraGainDb = 0.0)
{
    FilterSet fsOut; fsOut.sampleRate = fs;
    const size_t N = firLengthFor (fs);
    double maxDelay = 0;
    for (auto& ch : c.channels) maxDelay = std::max (maxDelay, ch.delayMs * 1e-3 * fs);
    const size_t L = N + (size_t) std::ceil (maxDelay) + 1;

    for (auto& ch : c.channels)
    {
        const double gain = dbToGain (ch.levelDb + c.headroomDb + extraGainDb);
        const double delay = ch.delayMs * 1e-3 * fs;
        std::vector<float> h (L, 0.0f);
        if (mode == PhaseMode::Linear)
        {
            const size_t nfft = nextPow2 (L * 2);
            const auto magDb = gridToBinsDb (c.grid, ch.magDb, fs, nfft);
            const auto ph = gridToBinsDb (c.grid, ch.phase, fs, nfft);
            const auto wt = ch.phaseWeight.empty() ? std::vector<double> (nfft / 2 + 1, 0.0) : gridToBinsDb (c.grid, ch.phaseWeight, fs, nfft);
            // Minimum phase of the magnitude correction, kept (weighted) in the bass.
            std::vector<double> minPh (nfft / 2 + 1, 0.0);
            if (std::any_of (wt.begin(), wt.end(), [] (double v) { return v > 0; }))
            {
                std::vector<double> mag (nfft);
                for (size_t k = 0; k <= nfft / 2; ++k) { mag[k] = dbToGain (magDb[k]); if (k > 0 && k < nfft / 2) mag[nfft - k] = mag[k]; }
                auto Hm = minimumPhaseFromMagnitude (mag);
                for (size_t k = 0; k <= nfft / 2; ++k) minPh[k] = std::arg (Hm[k]);
                minPh = unwrap (minPh);
            }
            const double D = (double) (N / 2) + delay; // centre of the filter
            std::vector<cd> H (nfft);
            for (size_t k = 0; k <= nfft / 2; ++k)
            {
                const double f = k * fs / (double) nfft;
                const double phi = (k == 0 || k == nfft / 2) ? 0.0 : ph[k] + wt[k] * minPh[k] - 2 * kPi * f * D / fs;
                H[k] = std::polar (dbToGain (magDb[k]), phi);
                if (k > 0 && k < nfft / 2) H[nfft - k] = std::conj (H[k]);
            }
            if (nfft / 2 > 0) H[nfft / 2] = std::abs (H[nfft / 2]) * std::cos (2 * kPi * 0.5 * D);
            fft (H, true);
            // Tukey taper keeps the ends clean without smearing the bass resolution.
            const double taper = 0.15 * L;
            for (size_t i = 0; i < L; ++i)
            {
                double w = 1.0;
                if (i < taper) w = 0.5 - 0.5 * std::cos (kPi * i / taper);
                else if (i > L - taper) w = 0.5 - 0.5 * std::cos (kPi * (L - i) / taper);
                h[i] = (float) (H[i].real() * w * gain);
            }
            fsOut.latencySamples = (int) (N / 2);
        }
        else
        {
            const size_t nfft = N * 4;
            const auto magDb = gridToBinsDb (c.grid, ch.magDb, fs, nfft);
            std::vector<double> mag (nfft);
            for (size_t k = 0; k <= nfft / 2; ++k) { mag[k] = dbToGain (magDb[k]); if (k > 0 && k < nfft / 2) mag[nfft - k] = mag[k]; }
            auto H = minimumPhaseFromMagnitude (mag);
            fft (H, true);
            const size_t shift = (size_t) std::lround (delay);
            const size_t fade = N / 5;
            for (size_t i = 0; i < N && i + shift < L; ++i)
            {
                double w = i >= N - fade ? 0.5 + 0.5 * std::cos (kPi * (double) (i - (N - fade)) / fade) : 1.0;
                h[i + shift] = (float) (H[i].real() * w * gain);
            }
            fsOut.latencySamples = 0;
        }
        fsOut.taps.push_back (std::move (h));
    }
    return fsOut;
}

// Magnitude response (dB) of an FIR at given frequencies - used by tests and the UI.
inline std::vector<double> firResponseDb (const std::vector<float>& h, double fs, const std::vector<double>& freqs)
{
    const size_t n = nextPow2 (std::max<size_t> (h.size() * 2, 65536));
    auto H = rfftPadded (h, n);
    std::vector<double> out;
    for (double f : freqs)
    {
        const double pos = f / (fs / n); const size_t k = (size_t) pos; const double t = pos - k;
        out.push_back (gainToDb (std::abs (H[k]) * (1 - t) + std::abs (H[k + 1]) * t));
    }
    return out;
}

} // namespace rc
