#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

// Double: a second take of the word, sung again beside it. Each double is the word through a short delay that never
// stays put: its timing wanders (a singer is never exactly on the first take) and its length sways slowly, which moves
// the pitch a few cents up and down (a second take is never exactly in tune with the first). One double sits to one
// side; two sit one each side, each wandering on its own. Mono in, stereo out (added).
class DualityDouble
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& t : takes)
        {
            t.buf.assign ((size_t) (sr * 0.25) + 8, 0.0f);
            t.w = 0; t.lp = 0;
        }
        takes[0].phase = 0.0; takes[1].phase = 0.37;
        takes[0].rate = 0.31; takes[1].rate = 0.43;   // (the sways never in step)
        rng = juce::Random (19);
        for (auto& t : takes) t.walk = t.walkT = rng.nextFloat() * 2.0f - 1.0f;
    }

    // timingMs: how late the double is (5..60 ms; it wanders about that); cents: how far its pitch sways;
    // two: one double or two; spread 0..1: how far to the side(s)
    void process (const float* in, float* outL, float* outR, int n, float timingMs, float cents, bool two, float spread, float gain)
    {
        const double base = juce::jlimit (3.0, 120.0, (double) timingMs) * 0.001 * sr;
        // a sway of the delay by depth samples at rate Hz bends the pitch by up to depth * 2 pi rate / sr (as a ratio)
        const float wc = 1.0f - std::exp (-1.0f / (1.2f * (float) sr));   // (slow: a fast wander would bend the pitch)
        const float lpC = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 9000.0f / (float) sr);
        const int count = two ? 2 : 1;
        for (int k = 0; k < count; ++k)
        {
            auto& t = takes[(size_t) k];
            const double depth = (std::pow (2.0, juce::jlimit (0.0f, 50.0f, cents) / 1200.0) - 1.0) * sr / (juce::MathConstants<double>::twoPi * t.rate);
            // where it sits: one double to the right of centre; two, one each side
            // Spread: the first three quarters take a double from the middle to the edge; the last quarter takes it past
            // the speaker (a little of it, turned upside down, on the other side: the ear hears it beyond the edge)
            const float sp = juce::jlimit (0.0f, 1.0f, spread);
            const float pan = 0.5f + (k == 0 ? (two ? -0.5f : 0.5f) : 0.5f) * juce::jmin (1.0f, sp / 0.75f);
            const float beyond = 0.3f * juce::jmax (0.0f, (sp - 0.75f) / 0.25f);
            const bool leftSide = pan < 0.5f;
            float gl = std::cos (pan * juce::MathConstants<float>::halfPi), gr = std::sin (pan * juce::MathConstants<float>::halfPi);
            if (leftSide) gr -= beyond * gl; else gl -= beyond * gr;
            const int sz = (int) t.buf.size();
            for (int i = 0; i < n; ++i)
            {
                if (++t.walkCount > (int) (sr * 0.5)) { t.walkCount = 0; t.walkT = rng.nextFloat() * 2.0f - 1.0f; }
                t.walk += wc * (t.walkT - t.walk);
                t.phase += t.rate / sr; if (t.phase >= 1.0) t.phase -= 1.0;
                const double d = juce::jlimit (2.0, (double) sz - 4.0,
                                               base * (1.0 + 0.15 * t.walk) + depth * std::sin (juce::MathConstants<double>::twoPi * t.phase));
                t.buf[(size_t) t.w] = in[i];
                double pos = (double) t.w - d; if (pos < 0) pos += sz;
                int i0 = (int) pos; if (i0 >= sz) i0 -= sz;   // (never one past the end)
                const float f = (float) (pos - std::floor (pos)); const int i1 = i0 + 1 >= sz ? 0 : i0 + 1;
                float y = t.buf[(size_t) i0] + f * (t.buf[(size_t) i1] - t.buf[(size_t) i0]);
                if (++t.w >= sz) t.w = 0;
                t.lp += lpC * (y - t.lp); y = t.lp;   // (a second take a touch softer)
                outL[i] += y * gl * gain; outR[i] += y * gr * gain;
            }
        }
        // the take not in use keeps listening, so it is ready when Voices is turned to two
        if (count == 1)
        {
            auto& t = takes[1]; const int sz = (int) t.buf.size();
            for (int i = 0; i < n; ++i) { t.buf[(size_t) t.w] = in[i]; if (++t.w >= sz) t.w = 0; }
        }
    }

    void reset() { for (auto& t : takes) { std::fill (t.buf.begin(), t.buf.end(), 0.0f); t.lp = 0; } }

private:
    struct Take { std::vector<float> buf; int w = 0; double phase = 0, rate = 0.3; float walk = 0, walkT = 0, lp = 0; int walkCount = 0; };
    std::array<Take, 2> takes;
    juce::Random rng;
    double sr = 48000.0;
};
