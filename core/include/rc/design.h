// Reluctant Astronaut Acoustics - target curves and correction design (speakers and headphones).
#pragma once
#include "dsp.h"
#include "headphone_data.h"
#include <string>

namespace rc {

// ------------------------------------------------------------------ Profile data
struct ChannelProfile
{
    std::vector<double> fineDb;    // averaged in-room response, fine smoothing (incl. mic cal)
    std::vector<double> coarseDb;  // same, 1/3-octave smoothing (used to decide boosts)
    std::vector<double> excessPhase; // low-frequency excess phase of the main position (rad)
    double delayMs = 0;            // extra delay to apply so both speakers arrive together
    double levelDb = 0;            // gain to apply so both speakers are equally loud
    double fLow = 20;              // lowest usable frequency in this room
};

struct Profile
{
    std::string name, kind = "speakers", created, mic, notes;
    double measuredSampleRate = 48000;
    int positions = 0;
    LogGrid grid = makeGrid();
    std::vector<ChannelProfile> channels; // 0 = left, 1 = right
};

// ------------------------------------------------------------------ Targets
enum class Target { Flat = 0, House, Harman, Translation, HiFiWarm, HarmanOE2018, HarmanOE2018NoBass };

inline const char* targetName (Target t)
{
    switch (t)
    {
        case Target::Flat: return "Flat";
        case Target::House: return "House";
        case Target::Harman: return "Harman (in-room)";
        case Target::Translation: return "Translation";
        case Target::HiFiWarm: return "Hi-Fi Warm";
        case Target::HarmanOE2018: return "Harman OE 2018";
        case Target::HarmanOE2018NoBass: return "Harman OE 2018 (no bass shelf)";
    }
    return "?";
}

// Smooth low shelf in dB: full gain well below fc, half at fc, none well above.
inline double lowShelfDb (double f, double fc, double gainDb) { return gainDb / (1.0 + (f / fc) * (f / fc)); }
inline double highShelfDb (double f, double fc, double gainDb) { return gainDb / (1.0 + (fc / f) * (fc / f)); }
inline double tiltDb (double f, double dbPerOct, double pivot = 1000.0) { return dbPerOct * std::log2 (f / pivot); }

inline double headphoneCurve (const double* data, double f)
{
    using namespace hp;
    if (f <= kFreq[0]) return data[0];
    if (f >= kFreq[kCount - 1]) return data[kCount - 1];
    int lo = 0, hi = kCount - 1;
    while (hi - lo > 1) { const int m = (lo + hi) / 2; (kFreq[m] <= f ? lo : hi) = m; }
    const double t = std::log (f / kFreq[lo]) / std::log (kFreq[hi] / kFreq[lo]);
    return data[lo] * (1 - t) + data[hi] * t;
}

// The Harman over-ear 2018 curve includes a ~6 dB bass shelf around 105 Hz. The "no bass"
// variant removes it (AutoEq provides the same split).
inline double targetDb (Target t, double f)
{
    switch (t)
    {
        case Target::Flat: return 0.0;
        // Classic "house curve": gentle straight downward tilt through the whole range.
        case Target::House: return tiltDb (f, -0.5);
        // Harman-style in-room target (approximation of the preferred in-room response of a
        // neutral speaker): bass shelf of about +4.5 dB, then a gentle downward slope.
        case Target::Harman: return lowShelfDb (f, 110, 4.5) + (f > 200 ? -0.6 * std::log2 (f / 200) : 0.0);
        // "Typical consumer speaker": less deep bass, a little upper-mid forwardness, softer top.
        case Target::Translation:
            return -10.0 * std::log10 (1.0 + std::pow (70.0 / f, 4.0))
                 + 2.0 * std::exp (-0.5 * std::pow (std::log2 (f / 2500.0) / 0.6, 2.0))
                 + highShelfDb (f, 10000, -2.0);
        // Relaxed listening on the hi-fi: warm bass, softly falling treble.
        case Target::HiFiWarm: return lowShelfDb (f, 120, 3.0) + (f > 1000 ? -0.8 * std::log2 (f / 1000) : 0.0);
        case Target::HarmanOE2018: return headphoneCurve (hp::kHarmanOE2018Db, f);
        case Target::HarmanOE2018NoBass: return headphoneCurve (hp::kHarmanOE2018Db, f) - lowShelfDb (f, 105, 6.0);
    }
    return 0.0;
}

// ------------------------------------------------------------------ Design
// One band of the user's own fine-tuning EQ ("tweaks"), laid on top of the suggested
// correction. Bell shape of a standard parametric EQ band.
struct TrimBand
{
    double hz = 1000, gainDb = 0, q = 1.0;
    bool operator== (const TrimBand& o) const { return hz == o.hz && gainDb == o.gainDb && q == o.q; }
};

inline double bellDb (double f, const TrimBand& b)
{
    if (b.gainDb == 0.0) return 0.0;
    const double A = std::pow (10.0, b.gainDb / 40.0), w = f / b.hz, d = (1 - w * w) * (1 - w * w);
    const double num = d + (A * w / b.q) * (A * w / b.q), den = d + (w / (A * b.q)) * (w / (A * b.q));
    return 10.0 * std::log10 (num / den);
}

inline double trimDb (const std::vector<TrimBand>& bands, double f)
{
    double s = 0; for (auto& b : bands) s += bellDb (f, b);
    return s;
}

struct DesignParams
{
    Target target = Target::Flat;
    double bassDb = 0;          // user bass shelf (105 Hz)
    double tiltDbPerOct = 0;    // user tilt around 1 kHz
    double maxBoostDb = 6;      // never boost more than this (room nulls cannot be filled)
    double maxCutDb = 18;
    double transitionHz = 400;  // full correction below, gentle above
    double gentleLimitDb = 3;   // max correction above the transition
    double phaseAmount = 1.0;   // 0..1 share of the low-frequency phase correction
    double maxGroupDelayMs = 30;
    std::vector<TrimBand> trim; // user tweaks, added after the automatic correction
    double amount = 1.0;        // 0..1: how much of the automatic correction is applied (tweaks always apply)
    double lowLimitHz = 0;      // "correct down to": 0 = automatic (the low limit found in the measurement)
};

struct ChannelCorrection
{
    std::vector<double> magDb;  // on the profile grid
    std::vector<double> phase;  // excess-phase correction (rad) on the grid, 0 when not used
    // Share (0..1) of the correction's own minimum phase to keep in linear-phase mode. With 1
    // the bass behaves like the low-latency filter (room-mode ringing is cancelled in time),
    // above ~500 Hz it falls to 0 so mids and treble stay linear phase.
    std::vector<double> phaseWeight;
    double delayMs = 0, levelDb = 0;
};

struct Correction
{
    LogGrid grid;
    std::vector<ChannelCorrection> channels;
    double headroomDb = 0;     // negative pre-gain so boosts never clip
    double loudnessDb = 0;     // average correction 100 Hz - 5 kHz (for level-matched A/B)
};

inline double userCurveDb (const DesignParams& p, double f)
{
    return lowShelfDb (f, 105, p.bassDb) + tiltDb (f, p.tiltDbPerOct);
}

// Smooth step in log-frequency: 1 at/below a, 0 at/above b.
inline double logFade (double f, double a, double b)
{
    if (f <= a) return 1.0;
    if (f >= b) return 0.0;
    const double t = std::log (f / a) / std::log (b / a);
    return 0.5 + 0.5 * std::cos (kPi * t);
}

inline void finaliseCorrection (Correction& c)
{
    double maxDb = -1e9, sum = 0; int n = 0;
    for (auto& ch : c.channels)
        for (size_t i = 0; i < c.grid.size(); ++i)
        {
            maxDb = std::max (maxDb, ch.magDb[i] + ch.levelDb);
            if (c.grid.f[i] >= 100 && c.grid.f[i] <= 5000) { sum += ch.magDb[i] + ch.levelDb; ++n; }
        }
    c.headroomDb = -std::max (0.0, maxDb) - 0.5;
    c.loudnessDb = n ? sum / n : 0.0;
}

inline Correction designSpeakers (const Profile& prof, const DesignParams& p)
{
    Correction out; out.grid = prof.grid;
    const auto& g = prof.grid;
    std::vector<double> T (g.size());
    for (size_t i = 0; i < g.size(); ++i) T[i] = targetDb (p.target, g.f[i]) + userCurveDb (p, g.f[i]);

    // One shared bass phase correction for both speakers (average of their excess phase), so the
    // timing fix never pulls left and right apart in phase - it keeps the stereo image as it is.
    std::vector<double> sharedExcess (g.size(), 0.0);
    int nEx = 0;
    for (auto& ch : prof.channels)
        if (ch.excessPhase.size() == g.size()) { for (size_t i = 0; i < g.size(); ++i) sharedExcess[i] += ch.excessPhase[i]; ++nEx; }
    if (nEx) for (auto& v : sharedExcess) v /= nEx;

    for (auto& ch : prof.channels)
    {
        const double fLow = p.lowLimitHz > 0 ? p.lowLimitHz : ch.fLow;
        std::vector<double> cf (g.size()), cc (g.size());
        for (size_t i = 0; i < g.size(); ++i) { cf[i] = T[i] - ch.fineDb[i]; cc[i] = T[i] - ch.coarseDb[i]; }
        const double off = bandMean (cc, g, 300, 3000);
        for (size_t i = 0; i < g.size(); ++i) { cf[i] -= off; cc[i] -= off; }

        // Cuts follow the fine curve (peaks/modes are fixable); boosts follow the coarse curve
        // so narrow dips from cancellations are not chased.
        std::vector<double> C (g.size());
        for (size_t i = 0; i < g.size(); ++i) C[i] = cf[i] < 0 ? cf[i] : std::min (cf[i], std::max (0.0, cc[i]));

        // Above the transition only broad, gentle correction.
        auto broad = smoothValues (C, g, [] (double) { return 1.0; });
        for (size_t i = 0; i < g.size(); ++i)
        {
            const double f = g.f[i];
            const double lim = f > 12000 ? std::min (2.0, p.gentleLimitDb) : p.gentleLimitDb;
            const double hi = std::clamp (broad[i], -lim, lim);
            const double w = logFade (f, p.transitionHz, p.transitionHz * 2.5);
            C[i] = w * C[i] + (1 - w) * hi;
            C[i] = std::clamp (C[i], -p.maxCutDb, p.maxBoostDb);
            // Do not try to extend the speaker below what it can play in this room.
            C[i] *= 1.0 - logFade (f, fLow * 0.6, fLow);
        }
        C = smoothValues (C, g, [] (double) { return 24.0; });
        for (size_t i = 0; i < g.size(); ++i) C[i] = C[i] * p.amount + trimDb (p.trim, g.f[i]);

        ChannelCorrection cc2; cc2.magDb = C; cc2.delayMs = ch.delayMs; cc2.levelDb = ch.levelDb;
        cc2.phase.assign (g.size(), 0.0);
        cc2.phaseWeight.assign (g.size(), 0.0);
        if (p.phaseAmount > 0)
        {
            for (size_t i = 0; i < g.size(); ++i)
            {
                const double f = g.f[i];
                const double w = logFade (f, 250, 500) * (1.0 - logFade (f, fLow * 0.6, fLow));
                cc2.phaseWeight[i] = w * p.phaseAmount * p.amount;
                if (nEx) cc2.phase[i] = -sharedExcess[i] * w * p.phaseAmount * p.amount;
            }
            // Limit group delay (pre-ringing) of the phase correction.
            double maxGd = 0;
            for (size_t i = 1; i < g.size(); ++i)
            {
                const double dw = 2 * kPi * (g.f[i] - g.f[i - 1]);
                maxGd = std::max (maxGd, std::abs ((cc2.phase[i] - cc2.phase[i - 1]) / dw));
            }
            const double lim = p.maxGroupDelayMs * 1e-3;
            if (maxGd > lim) for (auto& v : cc2.phase) v *= lim / maxGd;
        }
        out.channels.push_back (std::move (cc2));
    }
    finaliseCorrection (out);
    return out;
}

// NDH 30 correction from the published oratory1990 measurement towards the chosen target.
inline Correction designHeadphones (const DesignParams& p, const LogGrid& g = makeGrid())
{
    Correction out; out.grid = g;
    std::vector<double> C (g.size());
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double f = std::clamp (g.f[i], 20.0, 20000.0);
        const Target t = (p.target == Target::HarmanOE2018NoBass) ? p.target : Target::HarmanOE2018;
        C[i] = targetDb (t, f) + userCurveDb (p, f) - headphoneCurve (hp::kNdh30Db, f);
    }
    const double off = bandMean (C, g, 300, 3000);
    for (auto& v : C) v -= off;
    auto fine = smoothValues (C, g, [] (double) { return 6.0; });
    auto broad = smoothValues (C, g, [] (double) { return 2.0; });
    for (size_t i = 0; i < g.size(); ++i)
    {
        const double f = g.f[i];
        const double w = logFade (f, 5000, 9000);
        double v = w * fine[i] + (1 - w) * std::clamp (broad[i], -4.0, 4.0);
        v = std::clamp (v, -p.maxCutDb, p.maxBoostDb);
        v *= 1.0 - logFade (f, 10, 20);
        C[i] = v;
    }
    C = smoothValues (C, g, [] (double) { return 6.0; });
    for (size_t i = 0; i < g.size(); ++i) C[i] = C[i] * p.amount + trimDb (p.trim, g.f[i]);
    for (int k = 0; k < 2; ++k)
    {
        ChannelCorrection ch; ch.magDb = C; ch.phase.assign (g.size(), 0.0); ch.phaseWeight.assign (g.size(), 0.0);
        out.channels.push_back (ch);
    }
    finaliseCorrection (out);
    return out;
}

} // namespace rc
