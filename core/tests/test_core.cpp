// Core tests: simulate the OBP room (modes, front-wall and desk reflections, a small speaker),
// run the full measure -> profile -> design -> FIR chain and check that it actually helps.
#include "rc/analysis.h"
#include "rc/fir.h"
#include "rc/verify.h"
#include "rc/rew.h"
#include <cstdio>
#include <random>
#include <array>
#include <cstdlib>

using namespace rc;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } \
                              else { std::printf ("ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

// 2nd-order Butterworth high-pass (the small speaker's bass roll-off), run on an impulse.
static std::vector<double> speakerImpulse (double fs, size_t n)
{
    const double fc = 55, w0 = 2 * kPi * fc / fs, cw = std::cos (w0), al = std::sin (w0) / (2 * 0.707);
    const double b0 = (1 + cw) / 2, b1 = -(1 + cw), b2 = (1 + cw) / 2, a0 = 1 + al, a1 = -2 * cw, a2 = 1 - al;
    std::vector<double> y (n); double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = i == 0 ? 1.0 : 0.0;
        const double v = (b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = x1; x1 = x; y2 = y1; y1 = v; y[i] = v;
    }
    return y;
}

static std::vector<double> roomImpulse (double fs, double extraDelayMs, double gainDb, std::mt19937& rng, bool jitter)
{
    std::uniform_real_distribution<double> u (-1, 1);
    const size_t n = (size_t) (fs * 0.8);
    std::vector<double> room (n, 0.0);
    auto put = [&] (double ms, double g) { const double s = ms * 1e-3 * fs; const size_t i = (size_t) s; const double t = s - i;
                                           room[i] += g * (1 - t); room[i + 1] += g * t; };
    const double base = 5.0 + 3.5 + extraDelayMs;       // interface latency + 1.2 m flight + offset
    put (base, 1.0);
    put (base + 0.8 + (jitter ? 0.15 * u (rng) : 0), 0.3);   // desk bounce
    put (base + 4.66 + (jitter ? 0.2 * u (rng) : 0), 0.55);  // wall behind speakers, 0.8 m
    put (base + 9.0 + (jitter ? 0.3 * u (rng) : 0), 0.35);   // side wall / bookshelf
    // Room modes for 7.0 x 3.5 x ~2.1 m, ringing after the direct sound.
    // { Hz, peak gain relative to the direct sound, decay time constant s }
    const double modes[][3] = { { 24.5, 2.0, 0.30 }, { 49.0, 3.0, 0.28 }, { 49.0, 1.5, 0.25 },
                                { 73.5, 1.8, 0.22 }, { 81.7, 2.2, 0.25 }, { 98.0, 1.5, 0.18 } };
    for (auto& m : modes)
    {
        const double a = 2.0 * m[1] / (m[2] * fs) * (jitter ? 1.0 + 0.35 * u (rng) : 1.0);
        for (size_t i = (size_t) (base * 1e-3 * fs); i < n; ++i)
        {
            const double t = i / fs - base * 1e-3;
            room[i] += a * std::exp (-t / m[2]) * std::sin (2 * kPi * m[0] * t);
        }
    }
    auto sp = speakerImpulse (fs, 4096);
    auto ir = convolve (room, sp);
    ir.resize (n);
    for (auto& v : ir) v *= dbToGain (gainDb);
    return ir;
}

static std::vector<float> playThroughRoom (const Sweep& s, const std::vector<double>& ir, std::mt19937& rng)
{
    std::vector<double> x (s.signal.begin(), s.signal.end());
    auto y = convolve (x, ir);
    y.resize (s.signal.size());
    std::normal_distribution<double> noise (0.0, dbToGain (-85));
    std::vector<float> out (y.size());
    for (size_t i = 0; i < y.size(); ++i) out[i] = (float) (y[i] + noise (rng));
    return out;
}

static double deviation (const std::vector<double>& db, const LogGrid& g, double lo, double hi, const std::vector<double>& target)
{
    std::vector<double> d (g.size()); for (size_t i = 0; i < g.size(); ++i) d[i] = db[i] - target[i];
    const double ref = bandMean (d, g, 300, 3000);
    double s = 0; int n = 0;
    for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= lo && g.f[i] <= hi) { s += (d[i] - ref) * (d[i] - ref); ++n; }
    return std::sqrt (s / n);
}

int main()
{
    const double fs = 48000;
    std::mt19937 rng (7);
    const auto g = makeGrid();

    // --- 1. Sweep + deconvolution recovers a known impulse.
    {
        auto s = makeSweep (fs, 3.0);
        std::vector<double> known (2000, 0.0); known[500] = 0.5; known[900] = -0.2;
        auto rec = playThroughRoom (s, known, rng);
        auto ir = deconvolve (rec, s);
        auto info = analyseImpulse (ir, rec, fs);
        CHECK (std::abs (info.arrivalSamples - 500) < 0.6, "deconvolution finds the impulse at sample %.2f (expected 500)", info.arrivalSamples);
        // The result is band-limited to the sweep (15 Hz - 21 kHz), so check the ratio.
        CHECK (std::abs (ir[900] / ir[500] + 0.4) < 0.02, "deconvolved amplitude ratio %.3f (expected -0.4)", ir[900] / ir[500]);
        CHECK (info.peakToNoiseDb > 50, "peak-to-noise %.1f dB", info.peakToNoiseDb);
    }

    // --- 2. Full chain on the simulated room.
    auto sweep = makeSweep (fs, 4.0);
    const double rightDelayMs = 0.40, rightGainDb = -1.5;
    std::vector<ChannelTakes> chans (2);
    std::vector<std::vector<double>> mainIr (2);
    for (int pos = 0; pos < 9; ++pos)
        for (int ch = 0; ch < 2; ++ch)
        {
            auto ir = roomImpulse (fs, ch ? rightDelayMs : 0.0, ch ? rightGainDb : 0.0, rng, pos != 0);
            auto rec = playThroughRoom (sweep, ir, rng);
            Take t; t.ir = deconvolve (rec, sweep); t.info = analyseImpulse (t.ir, rec, fs);
            t.weight = pos == 0 ? 2.0 : 1.0; t.isMainPosition = pos == 0;
            chans[ch].captures.push_back (captureFromTake (t, fs, g));
            if (pos == 0)
            {
                chans[ch].mainExcessPhase = lowFrequencyExcessPhase (t.ir, t.info.peakIndex, fs, g);
                chans[ch].mainArrivalMs = t.info.arrivalSamples / fs * 1000.0;
                mainIr[ch] = ir;
            }
        }
    MicCalibration flatMic;
    auto prof = buildProfile ("Test KRK", chans, fs, flatMic, g);
    CHECK (std::abs (prof.channels[0].delayMs - rightDelayMs) < 0.05 && prof.channels[1].delayMs < 0.05,
           "time alignment: L +%.3f ms, R +%.3f ms (expected L +%.2f)", prof.channels[0].delayMs, prof.channels[1].delayMs, rightDelayMs);
    CHECK (std::abs (prof.channels[0].levelDb - rightGainDb) < 0.3 && std::abs (prof.channels[1].levelDb) < 0.01,
           "level alignment: L %.2f dB, R %.2f dB (expected L %.1f)", prof.channels[0].levelDb, prof.channels[1].levelDb, rightGainDb);
    CHECK (prof.channels[0].fLow > 25 && prof.channels[0].fLow < 65, "speaker low limit in the room detected at %.1f Hz (55 Hz high-pass + room gain)", prof.channels[0].fLow);

    for (auto mode : { PhaseMode::Linear, PhaseMode::LowLatency })
    {
        DesignParams dp; dp.target = Target::Flat; if (getenv("NOPHASE")) dp.phaseAmount = 0;
        auto corr = designSpeakers (prof, dp);
        auto filters = synthesise (corr, fs, mode);
        for (int ch = 0; ch < 2; ++ch)
        {
            std::vector<double> h (filters.taps[ch].begin(), filters.taps[ch].end());
            auto corrected = convolve (mainIr[ch], h);
            // Steady-state response of the whole impulse (no window, so linear-phase pre-ringing counts).
            auto steady = [&] (const std::vector<double>& v) { auto X = rfftPadded (v, nextPow2 (v.size())); return smoothPowerToDb (spectrumToGridPower (X, fs, g), g, [] (double) { return 6.0; }); };
            auto before = steady (mainIr[ch]);
            auto after  = steady (corrected);
            std::vector<double> T (g.size(), 0.0);
            const double fl = prof.channels[ch].fLow;
            const double d0 = deviation (before, g, fl, 400, T), d1 = deviation (after, g, fl, 400, T);
            CHECK (d1 < d0 * 0.6, "%s ch%d: bass deviation %.2f dB -> %.2f dB (fLow..400 Hz)",
                   mode == PhaseMode::Linear ? "linear" : "low-latency", ch, d0, d1);
            const double m0 = deviation (before, g, 400, 10000, T), m1 = deviation (after, g, 400, 10000, T);
            CHECK (m1 <= m0 + 0.3, "%s ch%d: mid/treble deviation %.2f -> %.2f dB (gentle, not worse)",
                   mode == PhaseMode::Linear ? "linear" : "low-latency", ch, m0, m1);
        }
        // FIR magnitude matches the designed correction.
        std::vector<double> fq; for (double f = 40; f < 15000; f *= 1.3) fq.push_back (f);
        auto resp = firResponseDb (filters.taps[1], fs, fq);
        double worst = 0;
        double worstHz = 0;
        for (size_t i = 0; i < fq.size(); ++i)
        {
            const double e = std::abs (resp[i] - (g.interp (corr.channels[1].magDb, fq[i]) + corr.headroomDb + corr.channels[1].levelDb));
            if (e > worst) { worst = e; worstHz = fq[i]; }
        }
        std::printf ("      (largest FIR error at %.0f Hz)\n", worstHz);
        double worstHi = 0;
        for (size_t i = 0; i < fq.size(); ++i) if (fq[i] > 120)
            worstHi = std::max (worstHi, std::abs (resp[i] - (g.interp (corr.channels[1].magDb, fq[i]) + corr.headroomDb + corr.channels[1].levelDb)));
        CHECK (worst < 1.5 && worstHi < 0.5, "%s FIR matches design: within %.2f dB overall, %.2f dB above 120 Hz", mode == PhaseMode::Linear ? "linear" : "low-latency", worst, worstHi);
        double peak = -100; for (double f = 20; f < 20000; f *= 1.05) peak = std::max (peak, firResponseDb (filters.taps[0], fs, { f })[0]);
        CHECK (peak < 0.3, "headroom: max filter gain %.2f dB (no clipping from boosts)", peak);
        if (mode == PhaseMode::Linear) CHECK (filters.latencySamples == 4096, "linear-phase latency %d samples at 48 kHz (%.0f ms)", filters.latencySamples, filters.latencySamples / fs * 1000);
    }

    // --- 2b. Phase correction makes the bass arrive more together in time (flatter group delay).
    {
        auto gdSpread = [&] (const std::vector<double>& ir)
        {
            const size_t n = nextPow2 (ir.size() * 2);
            auto X = rfftPadded (ir, n);
            const double bin = fs / n;
            std::vector<double> ph; for (size_t k = 0; k * bin < 400; ++k) ph.push_back (std::arg (X[k]));
            ph = unwrap (ph);
            // Group delay averaged over 1/6-octave bands from 40 to 250 Hz.
            std::vector<double> gd;
            for (double f = 40; f < 250; f *= std::pow (2.0, 1.0 / 6))
            {
                const size_t a = (size_t) (f / bin), b = (size_t) (f * std::pow (2.0, 1.0 / 6) / bin);
                gd.push_back (-(ph[b] - ph[a]) / (2 * kPi * (b - a) * bin) * 1000.0);
            }
            double m = 0; for (double v : gd) m += v; m /= gd.size();
            double s2 = 0; for (double v : gd) s2 += (v - m) * (v - m);
            return std::sqrt (s2 / gd.size());
        };
        DesignParams withPhase, noPhase; noPhase.phaseAmount = 0;
        auto a = synthesise (designSpeakers (prof, noPhase), fs, PhaseMode::Linear);
        auto b = synthesise (designSpeakers (prof, withPhase), fs, PhaseMode::Linear);
        std::vector<double> ha (a.taps[0].begin(), a.taps[0].end()), hb (b.taps[0].begin(), b.taps[0].end());
        const double s0 = gdSpread (mainIr[0]), s1 = gdSpread (convolve (mainIr[0], ha)), s2 = gdSpread (convolve (mainIr[0], hb));
        CHECK (s2 < s1 * 0.8, "bass group-delay spread 40-250 Hz: room %.2f ms, magnitude-only %.2f ms, with phase correction %.2f ms", s0, s1, s2);
    }

    // --- 2c. The Check measurement: sweeps through the correction, analysed like the app does.
    {
        auto corr = designSpeakers (prof, {});
        auto fset = synthesise (corr, fs, PhaseMode::Linear);
        std::array<std::vector<double>, 2> irB, irA; std::array<size_t, 2> pB {}, pA {};
        for (int c = 0; c < 2; ++c)
        {
            auto recB = playThroughRoom (sweep, mainIr[(size_t) c], rng);
            rc::Sweep filtered = sweep; filtered.signal = filterSweep (sweep, fset.taps[(size_t) c]);
            auto recA = playThroughRoom (filtered, mainIr[(size_t) c], rng);
            irB[(size_t) c] = deconvolve (recB, sweep); pB[(size_t) c] = analyseImpulse (irB[(size_t) c], recB, fs).peakIndex;
            irA[(size_t) c] = deconvolve (recA, sweep); pA[(size_t) c] = analyseImpulse (irA[(size_t) c], recA, fs).peakIndex;
        }
        std::vector<double> T (g.size(), 0.0);
        double devB = 0, devA = 0;
        for (int c = 0; c < 2; ++c)
        {
            auto b = smoothPowerToDb (fdwResponsePower (irB[(size_t) c], pB[(size_t) c], fs, g, 15.0, true), g, fineFraction);
            auto a = smoothPowerToDb (fdwResponsePower (irA[(size_t) c], pA[(size_t) c], fs, g, 15.0, true), g, fineFraction);
            devB += deviationFromTarget (b, T, g, prof.channels[(size_t) c].fLow, 400) / 2;
            devA += deviationFromTarget (a, T, g, prof.channels[(size_t) c].fLow, 400) / 2;
        }
        CHECK (devA < devB * 0.7, "check: bass deviation measured through the correction %.2f -> %.2f dB", devB, devA);
        const double pr = std::max (preRingingDb (irA[0], pA[0], fs), preRingingDb (irA[1], pA[1], fs));
        CHECK (pr < -35, "check: pre-ringing measured through the correction %.0f dB", pr);
        const double phB = medianAbs (lrPhaseDifferenceDeg (irB[0], pB[0], irB[1], pB[1], fs, g), g, 40, 300);
        const double phA = medianAbs (lrPhaseDifferenceDeg (irA[0], pA[0], irA[1], pA[1], fs, g), g, 40, 300);
        CHECK (phA < phB, "check: L-R phase difference 40-300 Hz %.0f -> %.0f degrees", phB, phA);
        const double sB = spreadMs (groupDelayMs (irB[0], pB[0], fs, g), g, 40, 300), sA = spreadMs (groupDelayMs (irA[0], pA[0], fs, g), g, 40, 300);
        CHECK (sA < sB, "check: bass timing spread 40-300 Hz %.2f -> %.2f ms", sB, sA);
    }

    // --- 3. Every target designs without blowing up, and 96 kHz works.
    for (int t = 0; t <= (int) Target::HiFiWarm; ++t)
    {
        DesignParams dp; dp.target = (Target) t; dp.bassDb = 1.5; dp.tiltDbPerOct = -0.3;
        auto c = designSpeakers (prof, dp);
        double mx = -1e9, mn = 1e9; for (double v : c.channels[0].magDb) { mx = std::max (mx, v); mn = std::min (mn, v); }
        CHECK (mx <= dp.maxBoostDb + 1e-9 && mn >= -dp.maxCutDb - 1e-9, "target %-18s correction range %.1f..%.1f dB", targetName ((Target) t), mn, mx);
    }
    {
        auto f96 = synthesise (designSpeakers (prof, {}), 96000, PhaseMode::Linear);
        CHECK (f96.taps[0].size() >= 16384 && f96.latencySamples == 8192, "96 kHz filters: %zu taps, latency %d", f96.taps[0].size(), f96.latencySamples);
    }

    // --- 4. Headphones: NDH 30 -> Harman OE 2018.
    {
        DesignParams dp; dp.target = Target::HarmanOE2018;
        auto c = designHeadphones (dp, g);
        const double at1k = g.interp (c.channels[0].magDb, 1000);
        double mx = -1e9; for (double v : c.channels[0].magDb) mx = std::max (mx, v);
        CHECK (std::abs (at1k) < 2.0 && mx <= 6.0 + 1e-9, "NDH 30 correction: %.2f dB at 1 kHz, max boost %.1f dB", at1k, mx);
        std::printf ("      NDH 30 -> Harman OE 2018 at 30/100/1k/3k/6k/10k Hz: ");
        for (double f : { 30.0, 100.0, 1000.0, 3000.0, 6000.0, 10000.0 }) std::printf ("%+.1f ", g.interp (c.channels[0].magDb, f));
        std::printf ("dB\n");
    }

    // --- 4b. User tweaks (trim EQ) land on top of the correction exactly.
    {
        DesignParams a, b; b.trim = { { 200, 2.0, 1.0 }, { 3000, -1.5, 2.0 } };
        auto ca = designSpeakers (prof, a), cb = designSpeakers (prof, b);
        const double d200 = g.interp (cb.channels[0].magDb, 200) - g.interp (ca.channels[0].magDb, 200);
        const double d3k = g.interp (cb.channels[0].magDb, 3000) - g.interp (ca.channels[0].magDb, 3000);
        const double d1k = g.interp (cb.channels[0].magDb, 800) - g.interp (ca.channels[0].magDb, 800);
        CHECK (std::abs (d200 - 2.0) < 0.1 && std::abs (d3k + 1.5) < 0.1 && std::abs (d1k) < 0.4,
               "tweaks: %+.2f dB at 200 Hz, %+.2f dB at 3 kHz, %+.2f dB in between", d200, d3k, d1k);
        CHECK (cb.headroomDb <= ca.headroomDb, "headroom follows tweaks (%.1f -> %.1f dB)", ca.headroomDb, cb.headroomDb);
    }

    // --- 4c. Correction amount scales the automatic part.
    {
        DesignParams full, half; half.amount = 0.5;
        auto a = designSpeakers (prof, full), b = designSpeakers (prof, half);
        double worst = 0;
        for (size_t i = 0; i < g.size(); ++i) worst = std::max (worst, std::abs (b.channels[0].magDb[i] - 0.5 * a.channels[0].magDb[i]));
        CHECK (worst < 1e-9, "correction amount 50%% halves the correction (max error %.2g dB)", worst);
    }

    // --- 4d. "Correct down to" extends the correction below the detected low limit.
    {
        DesignParams autoP, down; down.lowLimitHz = prof.channels[0].fLow * 0.5;
        auto a = designSpeakers (prof, autoP), b = designSpeakers (prof, down);
        const double f = prof.channels[0].fLow * 0.58;
        CHECK (std::abs (g.interp (a.channels[0].magDb, f)) < 0.05 && std::abs (g.interp (b.channels[0].magDb, f)) > 0.3,
               "correct down to %.0f Hz: at %.0f Hz %.2f dB (auto) -> %.2f dB", down.lowLimitHz, f, g.interp (a.channels[0].magDb, f), g.interp (b.channels[0].magDb, f));
    }

    // --- 4e. REW files: measurement export and EQ filter settings.
    {
        const std::string meas = "* Measurement data measured by REW V5.40\n* Source: ECM8000\nFreq(Hz) SPL(dB) Phase(degrees)\n"
                                 "20.000, 60.0, 0\n100.000, 80.0, 0\n135.000, 89.0, 0\n1000.000, 80.0, 0\n10000.000, 79.0, 0\n20000.000, 70.0, 0\n";
        auto r = parseRewResponse (meas);
        CHECK (r.hz.size() == 6 && std::abs (rewInterp (r, 1000) - 80) < 1e-9, "REW measurement export read: %zu points", r.hz.size());
        auto rp = profileFromRew ("REW test", r, r, g);
        CHECK (rp.channels.size() == 2 && std::abs (g.interp (rp.channels[0].fineDb, 1000) - 80) < 1.5, "REW profile: %.1f dB at 1 kHz", g.interp (rp.channels[0].fineDb, 1000));
        const std::string eq = "Filter Settings file\n\nRoom EQ V5.40\nEqualiser: Generic\n\n"
                               "Filter  1: ON  PK       Fc   135.0 Hz  Gain  -8.00 dB  Q  4.000\n"
                               "Filter  2: ON  LS       Fc    80.0 Hz  Gain   3.00 dB  Q  0.707\n"
                               "Filter  3: OFF PK       Fc   500.0 Hz  Gain   4.00 dB  Q  2.000\n"
                               "Filter  4: ON  None\n";
        auto fl = parseRewFilters (eq);
        CHECK (fl.size() == 2, "REW filter settings read: %zu filters switched on", fl.size());
        const double pk = rewFilterDb (fl[0], 135), ls = rewFilterDb (fl[1], 20);
        CHECK (std::abs (pk + 8) < 0.05 && std::abs (ls - 3) < 0.2, "REW filters: PK %.2f dB at 135 Hz, LS %.2f dB at 20 Hz", pk, ls);
        auto c = designFromRewEq (fl, fl, {}, g);
        CHECK (std::abs (g.interp (c.channels[0].magDb, 135) - rewEqDb (fl, 135)) < 0.3 && c.headroomDb < 0, "REW EQ as correction (%.2f dB at 135 Hz, headroom %.1f dB)",
               g.interp (c.channels[0].magDb, 135), c.headroomDb);
    }

    // --- 4f. Match grade between two measurements of the same speakers.
    {
        auto same = compareProfiles (prof, prof);
        Profile shifted = prof;
        for (auto& c : shifted.channels) for (size_t i = 0; i < g.size(); ++i)
            { const double d = 4.0 * std::exp (-0.5 * std::pow (std::log2 (g.f[i] / 120.0) / 0.3, 2.0)); c.coarseDb[i] += d; c.fineDb[i] += d; }
        auto diff = compareProfiles (prof, shifted);
        CHECK (same.grade == 5 && diff.grade < 5 && diff.bass > diff.mids, "match grade: identical = %s, +4 dB bass bump = %s (bass %.1f, mids %.1f dB)",
               matchGradeName (same.grade), matchGradeName (diff.grade), diff.bass, diff.mids);
    }

    // --- 4g. Bass phase correction is shared by both speakers (keeps their phase match).
    {
        Profile p2 = prof;
        for (size_t i = 0; i < g.size(); ++i) p2.channels[1].excessPhase[i] += 0.8 * std::sin (g.f[i] / 40.0);
        auto c = designSpeakers (p2, {});
        double worst = 0;
        for (size_t i = 0; i < g.size(); ++i) worst = std::max (worst, std::abs (c.channels[0].phase[i] - c.channels[1].phase[i]));
        CHECK (worst < 1e-12, "bass phase correction is identical for left and right (max difference %.1g rad)", worst);
    }

    // --- 5. Room predictions for the studio.
    {
        RoomGeometry r; r.speakerToFrontWallM = 0.8;
        auto p = predictRoom (r);
        bool sbir = false; for (auto& x : p) if (std::abs (x.hz - 107.2) < 1 && x.what.find ("Front-wall") != std::string::npos) sbir = true;
        CHECK (sbir, "front-wall cancellation predicted at ~107 Hz for 0.8 m");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
