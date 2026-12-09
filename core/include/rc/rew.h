// Reluctant Astronaut Acoustics - Room EQ Wizard (REW) files, as a second opinion:
//  - frequency-response exports ("Export measurement as text": Freq(Hz) SPL(dB) [Phase])
//  - EQ filter settings ("Export filter settings as text": Filter 1: ON PK Fc 63.0 Hz Gain -5.0 dB Q 4.0)
#pragma once
#include "measure.h"
#include "design.h"
#include <sstream>
#include <string>

namespace rc {

struct RewResponse { std::vector<double> hz, db; };

inline bool startsWithNumber (const std::string& s)
{
    for (char c : s) { if (c == ' ' || c == '\t') continue; return (c >= '0' && c <= '9') || c == '.'; }
    return false;
}

// Reads REW's text export. Comment/header lines (starting with * or text) are skipped.
inline RewResponse parseRewResponse (const std::string& text)
{
    RewResponse r;
    std::istringstream in (text);
    std::string line;
    while (std::getline (in, line))
    {
        if (! startsWithNumber (line)) continue;
        for (auto& c : line) if (c == ',' || c == ';' || c == '\t') c = ' ';
        std::istringstream ls (line);
        double f = 0, db = 0;
        if (ls >> f >> db && f > 0) { r.hz.push_back (f); r.db.push_back (db); }
    }
    return r;
}

inline double rewInterp (const RewResponse& r, double f)
{
    if (r.hz.empty()) return 0;
    if (f <= r.hz.front()) return r.db.front();
    if (f >= r.hz.back()) return r.db.back();
    auto it = std::lower_bound (r.hz.begin(), r.hz.end(), f);
    const size_t i = (size_t) (it - r.hz.begin());
    const double t = std::log (f / r.hz[i - 1]) / std::log (r.hz[i] / r.hz[i - 1]);
    return r.db[i - 1] * (1 - t) + r.db[i] * t;
}

// A channel of a profile made from a REW measurement. REW has already applied its own mic
// calibration. No phase data is used (bass phase correction stays off for REW profiles).
inline ChannelProfile channelFromRew (const RewResponse& r, const LogGrid& g)
{
    ChannelProfile c;
    std::vector<double> pw (g.size());
    for (size_t i = 0; i < g.size(); ++i) pw[i] = std::pow (10.0, rewInterp (r, g.f[i]) / 10.0);
    c.fineDb = smoothPowerToDb (pw, g, fineFraction);
    c.coarseDb = smoothPowerToDb (pw, g, coarseFraction);
    c.excessPhase.assign (g.size(), 0.0);
    c.fLow = std::max (estimateLowLimit (c.coarseDb, g), r.hz.empty() ? 20.0 : r.hz.front());
    return c;
}

inline Profile profileFromRew (const std::string& name, const RewResponse& left, const RewResponse& right, const LogGrid& g = makeGrid())
{
    Profile p; p.name = name; p.grid = g; p.mic = "Measured in REW"; p.notes = "Imported from Room EQ Wizard";
    p.channels.push_back (channelFromRew (left, g));
    p.channels.push_back (channelFromRew (right, g));
    const double l = bandMean (p.channels[0].fineDb, g, 500, 2000), r = bandMean (p.channels[1].fineDb, g, 500, 2000);
    const double q = std::min (l, r);
    p.channels[0].levelDb = q - l; p.channels[1].levelDb = q - r;
    return p;
}

// ------------------------------------------------------------------ REW EQ filters
struct RewFilter
{
    std::string type;  // PK, LS, HS, LSC, HSC, LP, HP, NO ...
    double fc = 1000, gainDb = 0, q = 0.7071;
    bool operator== (const RewFilter& o) const { return type == o.type && fc == o.fc && gainDb == o.gainDb && q == o.q; }
};

// Reads REW's "filter settings" text: one filter per line, only those switched ON.
inline std::vector<RewFilter> parseRewFilters (const std::string& text)
{
    std::vector<RewFilter> out;
    std::istringstream in (text);
    std::string line;
    while (std::getline (in, line))
    {
        if (line.find ("Filter") == std::string::npos) continue;
        std::istringstream ls (line);
        std::vector<std::string> t; std::string w;
        while (ls >> w) t.push_back (w);
        size_t i = 0;
        while (i < t.size() && t[i] != "ON" && t[i] != "OFF") ++i;
        if (i + 1 >= t.size() || t[i] != "ON") continue;
        RewFilter f; f.type = t[i + 1];
        if (f.type == "None") continue;
        bool haveFc = false;
        for (size_t k = i + 2; k + 1 < t.size(); ++k)
        {
            if (t[k] == "Fc") { f.fc = std::atof (t[k + 1].c_str()); haveFc = true; }
            else if (t[k] == "Gain") f.gainDb = std::atof (t[k + 1].c_str());
            else if (t[k] == "Q") f.q = std::atof (t[k + 1].c_str());
        }
        if (haveFc && f.fc > 0 && f.q > 0) out.push_back (f);
    }
    return out;
}

// Magnitude (dB) of one filter at frequency f: RBJ biquads evaluated at 48 kHz, as REW uses.
inline double rewFilterDb (const RewFilter& flt, double f, double fs = 48000.0)
{
    if (f >= fs * 0.5) f = fs * 0.499;
    const double A = std::pow (10.0, flt.gainDb / 40.0), w0 = 2 * kPi * flt.fc / fs, cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2 * flt.q);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    const std::string& t = flt.type;
    if (t == "PK" || t == "PEQ" || t == "Modal")
    { b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; }
    else if (t == "LS" || t == "LSC" || t == "LSQ")
    {
        const double s = 2 * std::sqrt (A) * alpha;
        b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
        a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
    }
    else if (t == "HS" || t == "HSC" || t == "HSQ")
    {
        const double s = 2 * std::sqrt (A) * alpha;
        b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
        a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
    }
    else if (t == "LP" || t == "LPQ") { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; }
    else if (t == "HP" || t == "HPQ") { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; }
    else if (t == "NO") { b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; }
    else return 0.0; // all-pass and unknown types do not change the magnitude
    const cd z = std::polar (1.0, -2 * kPi * f / fs);
    const cd num = b0 + b1 * z + b2 * z * z, den = a0 + a1 * z + a2 * z * z;
    return gainToDb (std::abs (num / den));
}

inline double rewEqDb (const std::vector<RewFilter>& fl, double f)
{
    double s = 0; for (auto& x : fl) s += rewFilterDb (x, f);
    return s;
}

// A Correction from REW's EQ (left and right filter sets), with the user's bass/tilt, tweaks and
// amount on top. Linear-phase or minimum-phase is decided when the filters are synthesised.
inline Correction designFromRewEq (const std::vector<RewFilter>& left, const std::vector<RewFilter>& right, const DesignParams& p,
                                   const LogGrid& g = makeGrid())
{
    Correction out; out.grid = g;
    for (auto* fl : { &left, &right })
    {
        ChannelCorrection ch;
        ch.magDb.resize (g.size());
        for (size_t i = 0; i < g.size(); ++i)
            ch.magDb[i] = rewEqDb (*fl, g.f[i]) * p.amount + userCurveDb (p, g.f[i]) + trimDb (p.trim, g.f[i]);
        ch.phase.assign (g.size(), 0.0); ch.phaseWeight.assign (g.size(), 0.0);
        out.channels.push_back (std::move (ch));
    }
    finaliseCorrection (out);
    return out;
}

} // namespace rc
