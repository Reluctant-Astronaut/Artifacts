#pragma once

#include "ThrowHall.h"
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

// Motion, Echo's third type: a cloud of echoes that blooms out of the word and widens the space around it.
// One delay line with eight taps at musical distances (a half, three quarters, one, one and a half ... four times the
// echo time). Nothing about a tap stays put: its level swells and fades at random (so the pattern of echoes keeps
// changing: now on the beat, now off it), it drifts across the stereo field (later echoes wander wider), its colour
// slowly opens and closes, and how much of it goes into a soft room around it changes too. What is fed back is smeared
// a little more on every pass, so the echoes start clear and close to the word and melt into a shimmer.
// The pitch never changes (the taps' times barely move: a slow sub-millisecond drift, for life, not for tune).
// Mono in, stereo out.
class MotionEcho
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.assign ((size_t) (sr * 8.5) + 8, 0.0f);
        w = 0;
        const int diffLen[4] { 113, 337, 523, 797 };   // (at 48 kHz)
        for (int i = 0; i < 4; ++i) diff[(size_t) i].setSize ((int) std::lround (diffLen[i] * sr / 48000.0));
        hall.prepare (sr, 1.2f);
        hall.setSize (0.9f);
        rng = juce::Random (7);
        for (auto& t : taps)
        {
            t = Tap {};
            t.g = t.gT = rng.nextFloat();
            t.pan = t.panT = rng.nextFloat();
            t.lpT = t.lp = rng.nextFloat();
            t.hpT = t.hp = rng.nextFloat();
            t.drift = t.driftT = rng.nextFloat() * 2.0f - 1.0f;
            t.next = (int) (rng.nextFloat() * sr);
        }
        roomNow = roomT = 0.4f;
        glide = coefHz (1.2f); slow = coefHz (0.35f);
    }

    // seconds: the echo time; length 0..1: how long the cloud lasts; tone -1 (dark) .. +1 (bright)
    void set (double seconds, float length, float tone)
    {
        T = juce::jlimit (0.04, 2.0, seconds) * sr;
        len = juce::jlimit (0.0f, 1.0f, length);
        toneNow = juce::jlimit (-1.0f, 1.0f, tone);
        hall.setParameters (2.5f + 4.0f * len, toneNow * 0.5f - 0.2f);
    }

    // adds into outL/outR
    void process (const float* in, float* outL, float* outR, int n, float gain)
    {
        const int sz = (int) line.size();
        const float fbAmt = 0.42f + 0.45f * len;                 // what goes round again
        const float decay = 0.55f + 0.4f * len;                 // later taps quieter (per echo time)
        std::array<float, 8> base {};
        for (size_t k = 0; k < taps.size(); ++k) base[k] = std::pow (decay, 0.6f * ((float) mult[k] - 0.5f));
        float norm = 0; for (float b : base) norm += b;
        const float lpLo = 1800.0f * std::pow (2.0f, toneNow * 1.2f), lpHi = 11000.0f * std::pow (2.0f, juce::jmin (0.0f, toneNow) * 1.5f);
        const float hpLo = 120.0f * std::pow (2.0f, juce::jmax (0.0f, toneNow) * 2.0f), hpHi = 700.0f * std::pow (2.0f, toneNow);
        std::array<float, 8> lpC {}, hpC {};

        for (int i = 0; i < n; ++i)
        {
            // every 32 samples: new aims now and then, and the filters' coefficients
            if ((tick++ & 31) == 0)
            {
                for (size_t k = 0; k < taps.size(); ++k)
                {
                    auto& t = taps[k];
                    if ((t.next -= 32) <= 0)
                    {
                        // a tap's next state: often gone, sometimes strong (so only a few speak at once)
                        const float r = rng.nextFloat();
                        t.gT = r < 0.35f ? 0.0f : r < 0.8f ? 0.3f + 0.4f * rng.nextFloat() : 0.8f + 0.2f * rng.nextFloat();
                        const float width = 0.35f + 0.65f * (float) k / 7.0f;   // later echoes wander wider
                        t.panT = 0.5f + (rng.nextFloat() - 0.5f) * width;
                        t.lpT = rng.nextFloat(); t.hpT = rng.nextFloat();
                        t.driftT = rng.nextFloat() * 2.0f - 1.0f;
                        t.next = (int) (T * (0.75 + 2.0 * rng.nextDouble()));
                    }
                    lpC[k] = coefHz (lpLo * std::pow (lpHi / lpLo, t.lp));
                    hpC[k] = coefHz (hpLo * std::pow (hpHi / hpLo, t.hp));
                }
                if ((roomNext -= 32) <= 0) { roomT = 0.3f + 0.6f * rng.nextFloat(); roomNext = (int) (sr * (0.8 + 1.6 * rng.nextDouble())); }
            }
            roomNow += slow * (roomT - roomNow);

            float sumL = 0, sumR = 0, mono = 0;
            for (size_t k = 0; k < taps.size(); ++k)
            {
                auto& t = taps[k];
                t.g += glide * (t.gT - t.g);
                t.pan += slow * (t.panT - t.pan);
                t.lp += slow * (t.lpT - t.lp); t.hp += slow * (t.hpT - t.hp);
                t.drift += slow * (t.driftT - t.drift);
                const double d = juce::jlimit (2.0, (double) sz - 4.0, T * mult[k] + t.drift * 0.0006 * sr);
                double pos = (double) w - d; if (pos < 0) pos += sz;
                const int i0 = (int) pos; const float f = (float) (pos - i0); const int i1 = i0 + 1 >= sz ? 0 : i0 + 1;
                float y = line[(size_t) i0] + f * (line[(size_t) i1] - line[(size_t) i0]);
                t.lpS += lpC[k] * (y - t.lpS); y = t.lpS;
                t.hpS += hpC[k] * (y - t.hpS); y -= t.hpS;
                y *= base[k] * t.g;
                mono += y;
                const float a = t.pan * juce::MathConstants<float>::halfPi;
                sumL += y * std::cos (a); sumR += y * std::sin (a);
            }
            // round again, a little more smeared each time
            float fb = mono * fbAmt / juce::jmax (1.0f, norm * 0.5f);
            for (auto& ap : diff) fb = ap.process (fb, 0.55f);
            line[(size_t) w] = in[i] + std::tanh (fb);
            if (++w >= sz) w = 0;

            hallIn = mono * roomNow;
            float hl = 0, hr = 0;
            hall.process (&hallIn, &hl, &hr, 1);
            outL[i] += (sumL * 1.6f + hl * 1.3f) * gain;
            outR[i] += (sumR * 1.6f + hr * 1.3f) * gain;
        }
    }

private:
    static constexpr double mult[8] { 0.5, 0.75, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0 };
    struct Tap { float g = 0, gT = 0, pan = 0.5f, panT = 0.5f, lp = 0.5f, lpT = 0.5f, hp = 0.5f, hpT = 0.5f,
                 drift = 0, driftT = 0, lpS = 0, hpS = 0; int next = 0; };
    struct AP
    {
        std::vector<float> buf; int p = 0;
        void setSize (int n) { buf.assign ((size_t) juce::jmax (2, n), 0.0f); p = 0; }
        float process (float x, float g)
        {
            const float d = buf[(size_t) p]; const float v = x + g * d;
            buf[(size_t) p] = v; if (++p >= (int) buf.size()) p = 0;
            return d - g * v;
        }
    };
    float coefHz (float hz) const { return 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * hz / sr); }

    std::vector<float> line; int w = 0;
    std::array<Tap, 8> taps {};
    std::array<AP, 4> diff;
    ThrowHall hall;
    juce::Random rng;
    double sr = 48000.0, T = 18000.0;
    float len = 0.5f, toneNow = 0.0f, roomNow = 0.4f, roomT = 0.4f, glide = 0.001f, slow = 0.001f, hallIn = 0;
    int roomNext = 0; unsigned tick = 0;
};
