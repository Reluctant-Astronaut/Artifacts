#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

// EQ: three bands on a word's effects (its echoes, its Space, its Double), never on the sung word itself.
// A low shelf, a bell in the middle and a high shelf; its presets (DualityShared.h) are only starting points for them:
// Phone is the lows and highs taken away and a narrow, pushed middle. Stereo; settings in DualityParams::eqSet order.
class WordEq
{
public:
    void set (const std::array<float, 8>& s, double sampleRate)
    {
        if (s == now && sampleRate == sr) return;
        now = s; sr = sampleRate;
        shelf (bands[0], false, s[1], s[0]);
        bell  (bands[1], s[3], s[2], juce::jlimit (0.3f, 6.0f, s[6] > 0.0f ? s[6] : 0.7f));
        shelf (bands[2], true, s[5], s[4]);
    }
    void reset() { for (auto& b : bands) for (auto& z : b.z) z = {}; }
    float process (int ch, float x)
    {
        double v = x;   // (in double: a low shelf at 40 Hz is a filter whose poles sit close to the edge)
        for (auto& b : bands)
        {
            auto& z = b.z[(size_t) ch];
            const double y = b.b0 * v + z[0];
            z[0] = b.b1 * v - b.a1 * y + z[1];
            z[1] = b.b2 * v - b.a2 * y;
            v = y;
        }
        return (float) v;
    }

private:
    struct Band { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; std::array<std::array<double, 2>, 2> z {}; };
    std::array<Band, 3> bands;
    std::array<float, 8> now { -1000.0f };
    double sr = 0;

    void norm (Band& b, double b0, double b1, double b2, double a0, double a1, double a2)
    {
        b.b0 = b0 / a0; b.b1 = b1 / a0; b.b2 = b2 / a0; b.a1 = a1 / a0; b.a2 = a2 / a0;
    }
    // (the Audio EQ Cookbook's filters)
    void shelf (Band& b, bool high, float hz, float db)
    {
        const double A = std::pow (10.0, juce::jlimit (-24.0f, 18.0f, db) / 40.0);
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, (double) hz) / sr;
        const double c = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0);   // (slope 1)
        const double r = 2.0 * std::sqrt (A) * al;
        if (high) norm (b, A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r),
                           (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
        else      norm (b, A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r),
                           (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
    }
    void bell (Band& b, float hz, float db, float q)
    {
        const double A = std::pow (10.0, juce::jlimit (-24.0f, 18.0f, db) / 40.0);
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, (double) hz) / sr;
        const double al = std::sin (w) / (2.0 * q), c = std::cos (w);
        norm (b, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
};
