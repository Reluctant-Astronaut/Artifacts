#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

// The Bloom's reverb: a larger, smoother space than the EMT, the word thrown into it. What made the first one
// metallic was too few echoes too evenly spaced (eight lines): a voice heard its comb. This one is dense from the
// start: six diffusers on the way in, sixteen lines of unrelated lengths, each with a diffuser of its own inside the
// loop (so every pass smears again), and each line's length wandering slowly at random, never in step with another.
// Its highs die sooner than its body, as in a room. Mono in, stereo out.
class ThrowHall
{
public:
    void prepare (double sampleRate, float maxSize = 1.5f)
    {
        sr = sampleRate;
        const double k = sr / 1000.0;
        for (size_t i = 0; i < inDiff.size(); ++i) inDiff[i].setSize ((int) std::lround (inDiffMs[i] * k));
        juce::Random rng (11);
        for (size_t i = 0; i < N; ++i)
        {
            lines[i].buf.assign ((size_t) std::lround (lineMs[i] * k * maxSize) + 96, 0.0f);
            lines[i].w = 0; lines[i].lp = 0.0f;
            loopDiff[i].setSize ((int) std::lround (loopDiffMs[i] * k));
            walk[i] = { rng.nextFloat() * 2.0f - 1.0f, rng.nextFloat() * 2.0f - 1.0f, 0.0f };
        }
        walkCoef = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 0.6 / sr));
        walkHold = (int) (sr * 0.35);
        walkCount = 0;
        noise = juce::Random (5);
        size = -1.0f;
        setSize (1.0f);
        setParameters (3.0f, 0.0f);
    }

    void reset()
    {
        for (auto& d : inDiff) d.clear();
        for (auto& d : loopDiff) d.clear();
        for (auto& l : lines) { std::fill (l.buf.begin(), l.buf.end(), 0.0f); l.lp = 0.0f; }
    }

    // Size 0.6 .. 1.5: the lengths of the lines (a larger room: later, sparser first reflections, a slower build)
    void setSize (float s)
    {
        if (std::abs (s - size) < 0.005f) return;
        size = s;
        for (size_t i = 0; i < N; ++i)
            len[i] = juce::jlimit (8.0f, (float) lines[i].buf.size() - 64.0f, (float) (lineMs[i] * sr / 1000.0 * size));
        updateGains();
    }

    // decay: RT60 in seconds; tone -1 (dark) .. +1 (bright): how fast the highs die against the body
    void setParameters (float decaySeconds, float tone)
    {
        if (std::abs (decaySeconds - rt) < 1.0e-4f && std::abs (tone - toneNow) < 1.0e-4f) return;
        rt = juce::jlimit (0.3f, 30.0f, decaySeconds);
        toneNow = tone;
        // the damping in each line: a gentle low-pass (5 kHz) mixed in, more of it when dark
        dampCoef = (float) std::exp (-juce::MathConstants<double>::twoPi * 5000.0 / sr);
        hfShare = juce::jlimit (0.03f, 0.9f, 0.16f - 0.13f * tone + (tone < 0.0f ? -0.35f * tone : 0.0f));
        updateGains();
    }

    void process (const float* in, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            // each line's wander: a new random target every ~0.35 s, glided to (no two lines in step)
            if (++walkCount >= walkHold)
            {
                walkCount = 0;
                for (auto& wk : walk) wk.target = noise.nextFloat() * 2.0f - 1.0f;
            }
            float x = in[i];
            for (auto& d : inDiff) x = d.process (x, 0.68f);

            std::array<float, N> y {};
            for (size_t l = 0; l < N; ++l)
            {
                auto& wk = walk[l];
                wk.now += walkCoef * (wk.target - wk.now);
                const float d = len[l] + depth * wk.now;
                auto& line = lines[l];
                const int sz = (int) line.buf.size();
                double pos = (double) line.w - (double) d;
                if (pos < 0) pos += sz;
                int i0 = (int) pos; const float f = (float) (pos - i0);
                if (i0 >= sz) i0 -= sz;   // (never one past the end)
                const int i1 = i0 + 1 >= sz ? 0 : i0 + 1;
                float v = line.buf[(size_t) i0] + f * (line.buf[(size_t) i1] - line.buf[(size_t) i0]);
                v *= gain[l];
                line.lp = v + dampCoef * (line.lp - v);
                v = v + hfShare * (line.lp - v);
                y[l] = loopDiff[l].process (v, 0.5f);   // (smears every pass: no echo comes back the same)
            }
            // out: two different blends of the lines
            float l = 0, r = 0;
            for (size_t k = 0; k < N; ++k) { l += y[k] * outSignL[k]; r += y[k] * outSignR[k]; }
            outL[i] = l * 0.55f; outR[i] = r * 0.55f;
            // feedback through a Householder matrix (every line feeds every other), with the input
            float sum = 0; for (float v : y) sum += v;
            const float h = sum * (2.0f / (float) N);
            for (size_t k = 0; k < N; ++k)
            {
                auto& line = lines[k];
                line.buf[(size_t) line.w] = (y[k] - h) + x * inSign[k] * 0.35f;
                if (++line.w >= (int) line.buf.size()) line.w = 0;
            }
        }
    }

private:
    static constexpr size_t N = 16;
    // (unrelated lengths, ms at Size 1: no two lines share a period, nor a simple ratio)
    static constexpr double lineMs[N] { 31.7, 37.1, 41.9, 47.3, 53.9, 59.3, 64.7, 71.3,
                                        78.1, 84.7, 91.9, 99.1, 107.3, 115.9, 124.1, 133.7 };
    static constexpr double loopDiffMs[N] { 3.1, 4.3, 2.7, 5.9, 3.7, 6.7, 4.9, 2.3, 5.3, 3.3, 7.1, 4.1, 2.9, 6.1, 3.9, 5.1 };
    static constexpr double inDiffMs[6] { 4.71, 6.37, 8.93, 12.07, 17.3, 23.9 };
    static constexpr float inSign[N]   { 1, -1, 1, -1, 1, -1, 1, -1, -1, 1, -1, 1, -1, 1, -1, 1 };
    static constexpr float outSignL[N] { 1, 1, -1, -1, 1, 1, -1, -1, 1, -1, 1, -1, 1, -1, 1, -1 };
    static constexpr float outSignR[N] { 1, -1, 1, -1, -1, 1, -1, 1, -1, -1, 1, 1, 1, 1, -1, -1 };

    void updateGains()
    {
        // (each line's own loop length, its diffuser included)
        for (size_t i = 0; i < N; ++i)
            gain[i] = (float) std::pow (10.0, -3.0 * ((double) len[i] + loopDiffMs[i] * sr / 1000.0) / (sr * (double) rt));
    }

    struct AP
    {
        std::vector<float> buf; int w = 0;
        void setSize (int n) { buf.assign ((size_t) juce::jmax (2, n), 0.0f); w = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
        float process (float x, float g)
        {
            const float d = buf[(size_t) w];
            const float v = x + g * d;
            buf[(size_t) w] = v;
            if (++w >= (int) buf.size()) w = 0;
            return d - g * v;
        }
    };
    struct Line { std::vector<float> buf; int w = 0; float lp = 0; };
    struct Walk { float target = 0, now = 0, unused = 0; };
    std::array<Line, N> lines;
    std::array<AP, N> loopDiff;
    std::array<AP, 6> inDiff;
    std::array<float, N> len {}, gain {};
    std::array<Walk, N> walk {};
    juce::Random noise;
    double sr = 48000.0;
    float size = 1.0f, rt = 3.0f, toneNow = 0.0f, dampCoef = 0.5f, hfShare = 0.16f, walkCoef = 0.001f;
    int walkHold = 16000, walkCount = 0;
    const float depth = 9.0f;      // samples the lines wander
};
