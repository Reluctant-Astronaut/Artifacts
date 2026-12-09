// Reluctant Astronaut Acoustics - turning raw sweep recordings into a Profile; room predictions.
#pragma once
#include "measure.h"
#include "design.h"
#include <cstdio>
#include <string>

namespace rc {

// One sweep recording for one speaker at one microphone position.
struct Take
{
    std::vector<double> ir;
    ImpulseInfo info;
    double weight = 1.0;
    bool isMainPosition = false;
};

// Processes one take into its FDW power response (call right after each sweep, so the large
// impulse can be dropped and only the grid data kept).
inline PositionCapture captureFromTake (const Take& t, double fs, const LogGrid& g)
{
    PositionCapture c; c.weight = t.weight;
    c.powerOnGrid = fdwResponsePower (t.ir, t.info.peakIndex, fs, g);
    return c;
}

struct ChannelTakes
{
    std::vector<PositionCapture> captures;
    std::vector<double> mainExcessPhase; // from the main (listening) position
    double mainArrivalMs = 0;
};

inline Profile buildProfile (const std::string& name, std::vector<ChannelTakes> chans, double fs,
                             const MicCalibration& mic, const LogGrid& g = makeGrid())
{
    Profile p; p.name = name; p.grid = g; p.measuredSampleRate = fs;
    p.positions = chans.empty() ? 0 : (int) chans.front().captures.size();
    std::vector<double> levels;
    for (auto& ct : chans)
    {
        ChannelProfile cp;
        auto pw = averagePower (ct.captures);
        for (size_t i = 0; i < g.size(); ++i) pw[i] *= std::pow (10.0, -mic.at (g.f[i]) / 10.0);
        cp.fineDb = smoothPowerToDb (pw, g, fineFraction);
        cp.coarseDb = smoothPowerToDb (pw, g, coarseFraction);
        cp.excessPhase = ct.mainExcessPhase;
        cp.fLow = estimateLowLimit (cp.coarseDb, g);
        levels.push_back (bandMean (cp.fineDb, g, 500, 2000));
        p.channels.push_back (std::move (cp));
    }
    // Time and level alignment: delay the earlier speaker, turn down the louder one.
    double latest = -1e9, quietest = 1e9;
    for (auto& ct : chans) latest = std::max (latest, ct.mainArrivalMs);
    for (double l : levels) quietest = std::min (quietest, l);
    for (size_t c = 0; c < chans.size(); ++c)
    {
        p.channels[c].delayMs = latest - chans[c].mainArrivalMs;
        p.channels[c].levelDb = quietest - levels[c];
    }
    return p;
}

// ------------------------------------------------------------------ Room predictions
// Defaults = One Bright Pearl Studio, KRK V4 mixing position (measured 2026-12-07).
struct RoomGeometry
{
    double lengthM = 7.5, widthM = 2.8, heightLowM = 1.9, heightHighM = 2.3; // desk neck 2.8 m wide, sloped ceiling
    double speakerSpacingM = 1.30, speakerToFrontWallM = 1.06, tweeterHeightM = 1.17, earHeightM = 1.17;
    double listeningDistanceM = 0.90, speakerToSideWallM = 0.68; // 59 cm from cabinet side + half cabinet width
    double earToBackWallM = 6.0;
    double toeInDeg = 15;   // how far each speaker is angled inwards
};

// Philips GL124 hi-fi listening (same chair, also ~2.5 m further back).
inline RoomGeometry hifiGeometry()
{
    RoomGeometry r; r.tweeterHeightM = 1.23; r.listeningDistanceM = 1.60; return r;
}

struct Prediction { double hz; std::string what; };

inline std::vector<Prediction> predictRoom (const RoomGeometry& r)
{
    std::vector<Prediction> out;
    const double c = kSpeedOfSound;
    const double h = 0.5 * (r.heightLowM + r.heightHighM);
    auto axial = [&] (double d, const char* axis)
    {
        if (d <= 0) return;
        for (int n = 1; n <= 4; ++n)
        {
            const double f = n * c / (2 * d);
            if (f > 300) break;
            char buf[96]; std::snprintf (buf, sizeof buf, "%s mode %d (%.1f m)", axis, n, d);
            out.push_back ({ f, buf });
        }
    };
    axial (r.lengthM, "Length");
    axial (r.widthM, "Width");
    axial (h, "Height (avg, sloped ceiling)");
    if (r.speakerToFrontWallM > 0)
        out.push_back ({ c / (4 * r.speakerToFrontWallM), "Front-wall cancellation (speaker to wall behind it)" });
    if (r.speakerToSideWallM > 0)
        out.push_back ({ c / (4 * r.speakerToSideWallM), "Side-wall/bookshelf cancellation" });
    if (r.earToBackWallM > 0)
        out.push_back ({ c / (4 * r.earToBackWallM), "Back-wall cancellation at the listening position" });
    if (r.tweeterHeightM > 0 && r.earHeightM > 0 && r.listeningDistanceM > 0)
    {
        const double direct = std::hypot (r.listeningDistanceM, r.tweeterHeightM - r.earHeightM);
        const double floorPath = std::hypot (r.listeningDistanceM, r.tweeterHeightM + r.earHeightM);
        out.push_back ({ c / (2 * (floorPath - direct)), "Floor bounce dip" });
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.hz < b.hz; });
    return out;
}

// Placement advice in plain words.
inline std::vector<std::string> placementAdvice (const RoomGeometry& r)
{
    std::vector<std::string> tips;
    char b[400];
    if (r.speakerSpacingM > 0 && r.listeningDistanceM > 0)
    {
        const double ratio = r.listeningDistanceM / r.speakerSpacingM;
        std::snprintf (b, sizeof b, "Ear-to-tweeter distance / speaker spacing = %.2f (equilateral triangle = 1.00)", ratio);
        tips.push_back (b);
        if (ratio > 1.15) tips.push_back ("You sit far back for this spacing: move closer or widen the speakers a little.");
        if (ratio < 0.85) tips.push_back ("Speakers are wide for this distance: the phantom centre may be weak.");
    }
    if (r.tweeterHeightM > 0 && r.earHeightM > 0 && std::abs (r.tweeterHeightM - r.earHeightM) > 0.1)
    {
        std::snprintf (b, sizeof b, "Tweeters are %.0f cm %s your ears: tilt the speakers towards your ears.",
                       std::abs (r.tweeterHeightM - r.earHeightM) * 100, r.tweeterHeightM > r.earHeightM ? "above" : "below");
        tips.push_back (b);
    }
    if (r.speakerSpacingM > 0 && r.listeningDistanceM > r.speakerSpacingM * 0.5)
    {
        // Toe-in that points the tweeters straight at the listening position.
        const double aimDeg = std::asin (r.speakerSpacingM * 0.5 / r.listeningDistanceM) * 180.0 / kPi;
        const double off = aimDeg - r.toeInDeg;
        if (std::abs (off) <= 5)
            std::snprintf (b, sizeof b, "Toe-in %.0f degrees: the tweeters point at your head (about %.0f degrees would be exact).", r.toeInDeg, aimDeg);
        else if (off > 0)
            std::snprintf (b, sizeof b, "Toe-in %.0f degrees: the tweeters point %.0f degrees past your ears (aiming at your head would be about %.0f degrees). "
                                        "Off-axis, the treble above about 8 kHz falls a little - you can see it in the measurement.", r.toeInDeg, off, aimDeg);
        else
            std::snprintf (b, sizeof b, "Toe-in %.0f degrees: the tweeters cross in front of your head (about %.0f degrees would aim at it).", r.toeInDeg, aimDeg);
        tips.push_back (b);
    }
    if (r.speakerToFrontWallM > 0)
    {
        std::snprintf (b, sizeof b, "Front-wall distance %.2f m gives a cancellation near %.0f Hz. EQ cannot fill it; "
                                    "absorption behind the speakers or a different distance can.",
                       r.speakerToFrontWallM, kSpeedOfSound / (4 * r.speakerToFrontWallM));
        tips.push_back (b);
    }
    return tips;
}

} // namespace rc
