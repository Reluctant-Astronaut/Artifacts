#pragma once

#include "ThrowHall.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Swell: the reversed reverb that rises into a word and peaks as it is sung. The classic trick (turn the word around,
// put a reverb on it, turn the result around again), done for each word ahead of time: Duality knows where every word
// starts and can read the recording before it plays, so the swell is rendered once and laid in front of its word.
//   the opening of the word (Source seconds of it) is turned around and fed to a smooth hall; the hall's whole tail is
//   turned around again: it begins quietly Length seconds before the word, grows, and meets the word where it starts,
//   then hands over to the word itself going into the same hall forwards, which carries on under the word and lets go
//   with it.
namespace DualitySwell
{
    struct Settings
    {
        float length = 1.5f;   // seconds the swell rises before the word
        float source = 0.35f;  // seconds of the word's opening that feed it
        float size = 1.2f;     // the hall's size (0.6 .. 1.4)
        float tone = 0.0f;     // -1 dark .. +1 bright
    };

    struct Rendered
    {
        std::vector<float> l, r;
        int wordAt = 0;        // the sample of l/r where the word starts
        double rate = 48000.0; // its sample rate (the recording's)
    };

    inline Rendered render (const float* word, int wordLen, double sr, const Settings& s)
    {
        Rendered out;
        const int S = juce::jlimit (16, juce::jmax (16, wordLen), (int) (s.source * sr));
        const int tail = (int) (juce::jlimit (0.2f, 6.0f, s.length) * sr);
        const int N = S + tail;
        // the word's opening, softened at its ends, a little high-passed (a swell of lows is mud), turned around
        std::vector<float> in ((size_t) N, 0.0f);
        const int fadeIn = (int) (0.005 * sr), fadeOut = juce::jmin (S / 2, (int) (0.06 * sr));
        float hp = 0.0f; const float hc = 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * 180.0 / sr);
        for (int i = 0; i < S; ++i)
        {
            float x = i < wordLen ? word[i] : 0.0f;
            hp += hc * (x - hp); x -= hp;
            float g = 1.0f;
            if (i < fadeIn) g = (float) i / (float) fadeIn;
            if (i > S - fadeOut) g *= (float) (S - i) / (float) fadeOut;
            in[(size_t) (S - 1 - i)] = x * g;
        }
        ThrowHall hall;
        hall.prepare (sr, 1.5f);
        hall.setSize (juce::jlimit (0.6f, 1.4f, s.size));
        hall.setParameters (juce::jlimit (0.5f, 12.0f, s.length * 1.6f), s.tone);
        std::vector<float> yl ((size_t) N), yr ((size_t) N);
        hall.process (in.data(), yl.data(), yr.data(), N);
        // turned around again: the dry opening would sit at N - S, where the word starts
        out.l.assign (yl.rbegin(), yl.rend());
        out.r.assign (yr.rbegin(), yr.rend());
        out.wordAt = N - S;
        // its start faded in (the far end of the tail is all but silent already)
        const int startFade = juce::jmin (out.wordAt, (int) (0.25 * sr));
        for (int i = 0; i < startFade; ++i) { const float g = (float) i / (float) startFade; out.l[(size_t) i] *= g; out.r[(size_t) i] *= g; }
        // and it does not stop where the word starts: the word itself, forwards, goes on into the same hall, so the swell
        // carries on under the word (as long as the word, at most 1.5 s) and lets go with it
        const int H = juce::jlimit (S, juce::jmax (S, wordLen), (int) (1.5 * sr));
        const int rel = (int) (0.6 * sr);
        std::vector<float> fin ((size_t) (H + rel), 0.0f);
        hp = 0.0f;
        for (int i = 0; i < H && i < wordLen; ++i)
        {
            float x = word[i]; hp += hc * (x - hp); x -= hp;
            fin[(size_t) i] = x * (i < fadeIn ? (float) i / (float) fadeIn : 1.0f);
        }
        ThrowHall fwd;
        fwd.prepare (sr, 1.5f);
        fwd.setSize (juce::jlimit (0.6f, 1.4f, s.size));
        fwd.setParameters (juce::jlimit (0.5f, 12.0f, s.length * 1.6f), s.tone);
        std::vector<float> fl (fin.size()), fr (fin.size());
        fwd.process (fin.data(), fl.data(), fr.data(), (int) fin.size());
        // (as loud as the reversed part where they meet)
        double eRev = 1e-12, eFwd = 1e-12;
        const int meet = (int) (0.15 * sr);
        for (int i = 0; i < meet; ++i)
        {
            const int a = out.wordAt - meet + i; if (a >= 0) eRev += (double) out.l[(size_t) a] * out.l[(size_t) a] + (double) out.r[(size_t) a] * out.r[(size_t) a];
            const int b = juce::jmin ((int) fl.size() - 1, (int) (0.1 * sr) + i); eFwd += (double) fl[(size_t) b] * fl[(size_t) b] + (double) fr[(size_t) b] * fr[(size_t) b];
        }
        const float fwdGain = 0.6f * (float) std::sqrt (eRev / eFwd);   // (a little under: the word itself is there too)
        const int total = out.wordAt + (int) fin.size();
        out.l.resize ((size_t) total, 0.0f); out.r.resize ((size_t) total, 0.0f);
        const int xf = juce::jmax (1, juce::jmin (S, (int) (0.25 * sr)));   // the reversed part hands over to the forward one
        for (int i = 0; i < total - out.wordAt; ++i)
        {
            const size_t o = (size_t) (out.wordAt + i);
            const float t = juce::jmin (1.0f, (float) i / (float) xf);
            const float gRev = std::cos (t * juce::MathConstants<float>::halfPi), gFwd = std::sin (t * juce::MathConstants<float>::halfPi);
            // the forward part fades out over the last part of the word and the release after it
            const float u = juce::jlimit (0.0f, 1.0f, (float) (i - (H - rel / 2)) / (float) rel);
            const float gEnd = 0.5f + 0.5f * std::cos (u * juce::MathConstants<float>::pi);
            out.l[o] = out.l[o] * gRev + fl[(size_t) i] * gFwd * gEnd * fwdGain;
            out.r[o] = out.r[o] * gRev + fr[(size_t) i] * gFwd * gEnd * fwdGain;
        }
        // level: its loudest moment as loud as the word's opening
        double ew = 1e-12, es = 1e-12;
        for (int i = 0; i < S && i < wordLen; ++i) ew += (double) word[i] * word[i];
        const int win = (int) (0.1 * sr);
        double best = 0, run = 0;
        for (int i = 0; i < N; ++i)
        {
            run += (double) out.l[(size_t) i] * out.l[(size_t) i] + (double) out.r[(size_t) i] * out.r[(size_t) i];
            if (i >= win) run -= (double) out.l[(size_t) (i - win)] * out.l[(size_t) (i - win)] + (double) out.r[(size_t) (i - win)] * out.r[(size_t) (i - win)];
            best = std::max (best, run);
        }
        es = best / (2.0 * win);
        const float k = (float) std::sqrt ((ew / S) / std::max (es, 1e-12));
        for (auto& v : out.l) v *= k;
        for (auto& v : out.r) v *= k;
        return out;
    }
}
