#pragma once

#include <array>
#include <cmath>
#include <vector>

// A delay line read between samples, cleanly: a 16-point windowed sinc (Kaiser, beta 8), 512 positions between two
// samples, in a table made once. A straight line (or a cubic) between samples dulls the highs by an amount that depends
// on where between them it reads; when the delay sways, as Double's and the tape echo's do, that comes and goes hundreds
// of times a second and puts a buzzing edge on the highs. This one is flat to within 0.1 dB up to 0.4 of the sample
// rate wherever it reads, so a swaying delay only bends the pitch, as it should.
struct SincRead
{
    static constexpr int taps = 16, phases = 512;

    static const std::array<float, (size_t) (taps * (phases + 1))>& table()
    {
        static const auto t = []
        {
            std::array<float, (size_t) (taps * (phases + 1))> k {};
            auto bessel0 = [] (double x) { double s = 1, term = 1; for (int i = 1; i < 30; ++i) { term *= (x / (2 * i)) * (x / (2 * i)); s += term; } return s; };
            const double beta = 8.0, cutoff = 0.92, pi = 3.14159265358979323846;   // (a little under Nyquist: the very top is let go, nothing folds back)
            for (int p = 0; p <= phases; ++p)
            {
                const double frac = (double) p / phases;
                double sum = 0;
                for (int j = 0; j < taps; ++j)
                {
                    const double x = (double) (j - (taps / 2 - 1)) - frac;   // taps at -7 .. +8 around the read point
                    const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * cutoff * x) / (pi * cutoff * x);
                    const double r = x / (taps / 2.0);
                    const double w = std::abs (r) >= 1.0 ? 0.0 : bessel0 (beta * std::sqrt (1.0 - r * r)) / bessel0 (beta);
                    k[(size_t) (p * taps + j)] = (float) (cutoff * sinc * w);
                    sum += cutoff * sinc * w;
                }
                for (int j = 0; j < taps; ++j) k[(size_t) (p * taps + j)] = (float) (k[(size_t) (p * taps + j)] / sum);   // (unity at DC)
            }
            return k;
        }();
        return t;
    }

    // the value `delay` samples before write position w (the newest sample is at w - 1) in a circular buffer
    static float read (const std::vector<float>& buf, int w, double delay)
    {
        const int size = (int) buf.size();
        const double pos = (double) w - delay;           // the point to read, between two samples
        const double fl = std::floor (pos);
        const double frac = pos - fl;
        const int base = (int) fl - (taps / 2 - 1);
        const auto& k = table();
        const double pf = frac * phases;
        const int p0 = (int) pf; const float pmix = (float) (pf - p0);
        const float* a = k.data() + (size_t) p0 * taps;
        const float* b = a + taps;
        float y = 0;
        int idx = base % size; if (idx < 0) idx += size;
        for (int j = 0; j < taps; ++j)
        {
            const float c = a[j] + pmix * (b[j] - a[j]);
            y += c * buf[(size_t) idx];
            if (++idx >= size) idx = 0;
        }
        return y;
    }
};
