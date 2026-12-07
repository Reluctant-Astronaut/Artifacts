// Reluctant Astronaut Acoustics - profile files (JSON) shared by the plugin and the app.
#pragma once
#include <juce_core/juce_core.h>
#include <rc/analysis.h>
#include <optional>

namespace obp {

inline juce::File profilesDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                   .getChildFile ("Application Support")
#endif
                   .getChildFile ("Reluctant Astronaut").getChildFile ("Acoustics").getChildFile ("Profiles");
    dir.createDirectory();
    return dir;
}

inline juce::var toVar (const std::vector<double>& v)
{
    juce::Array<juce::var> a;
    a.ensureStorageAllocated ((int) v.size());
    for (double x : v) a.add (std::round (x * 1000.0) / 1000.0);
    return a;
}

inline std::vector<double> fromVar (const juce::var& v)
{
    std::vector<double> out;
    if (auto* a = v.getArray()) for (auto& x : *a) out.push_back ((double) x);
    return out;
}

inline juce::String profileToJson (const rc::Profile& p, const juce::var& extra = {})
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "obp-room-profile-1");
    o->setProperty ("name", juce::String (p.name));
    o->setProperty ("kind", juce::String (p.kind));
    o->setProperty ("created", juce::String (p.created));
    o->setProperty ("mic", juce::String (p.mic));
    o->setProperty ("notes", juce::String (p.notes));
    o->setProperty ("measuredSampleRate", p.measuredSampleRate);
    o->setProperty ("positions", p.positions);
    auto* g = new juce::DynamicObject();
    g->setProperty ("f0", p.grid.f0); g->setProperty ("f1", p.grid.f1); g->setProperty ("pointsPerOctave", p.grid.pointsPerOctave);
    o->setProperty ("grid", juce::var (g));
    juce::Array<juce::var> chans;
    const char* names[] = { "Left", "Right" };
    for (size_t i = 0; i < p.channels.size(); ++i)
    {
        auto& c = p.channels[i];
        auto* co = new juce::DynamicObject();
        co->setProperty ("name", names[std::min<size_t> (i, 1)]);
        co->setProperty ("fineDb", toVar (c.fineDb));
        co->setProperty ("coarseDb", toVar (c.coarseDb));
        co->setProperty ("excessPhase", toVar (c.excessPhase));
        co->setProperty ("delayMs", c.delayMs);
        co->setProperty ("levelDb", c.levelDb);
        co->setProperty ("fLow", c.fLow);
        chans.add (juce::var (co));
    }
    o->setProperty ("channels", chans);
    if (! extra.isVoid()) o->setProperty ("setup", extra);
    return juce::JSON::toString (juce::var (o), false);
}

inline std::optional<rc::Profile> profileFromJson (const juce::String& text)
{
    auto v = juce::JSON::parse (text);
    if (v.getProperty ("format", "") != juce::var ("obp-room-profile-1")) return std::nullopt;
    rc::Profile p;
    p.name = v["name"].toString().toStdString();
    p.kind = v["kind"].toString().toStdString();
    p.created = v["created"].toString().toStdString();
    p.mic = v["mic"].toString().toStdString();
    p.notes = v["notes"].toString().toStdString();
    p.measuredSampleRate = v["measuredSampleRate"];
    p.positions = v["positions"];
    auto g = v["grid"];
    p.grid = rc::makeGrid ((double) g["f0"], (double) g["f1"], (int) g["pointsPerOctave"]);
    if (auto* a = v["channels"].getArray())
        for (auto& c : *a)
        {
            rc::ChannelProfile cp;
            cp.fineDb = fromVar (c["fineDb"]); cp.coarseDb = fromVar (c["coarseDb"]);
            cp.excessPhase = fromVar (c["excessPhase"]);
            cp.delayMs = c["delayMs"]; cp.levelDb = c["levelDb"]; cp.fLow = c["fLow"];
            if (cp.fineDb.size() != p.grid.size() || cp.coarseDb.size() != p.grid.size()) return std::nullopt;
            if (cp.excessPhase.size() != p.grid.size()) cp.excessPhase.assign (p.grid.size(), 0.0);
            p.channels.push_back (std::move (cp));
        }
    if (p.channels.size() != 2) return std::nullopt;
    return p;
}

inline std::optional<rc::Profile> loadProfile (const juce::File& f)
{
    if (! f.existsAsFile()) return std::nullopt;
    return profileFromJson (f.loadFileAsString());
}

inline juce::Array<juce::File> listProfiles()
{
    auto files = profilesDirectory().findChildFiles (juce::File::findFiles, false, "*.json");
    files.sort();
    return files;
}

inline juce::File fileForNewProfile (const juce::String& name)
{
    return profilesDirectory().getNonexistentChildFile (juce::File::createLegalFileName (name), ".json", false);
}

// REW / miniDSP style calibration text: "Hz dB [phase]" per line, comments with * or ".
inline rc::MicCalibration parseMicCalibration (const juce::String& text)
{
    rc::MicCalibration cal;
    for (auto line : juce::StringArray::fromLines (text))
    {
        line = line.trim();
        if (line.isEmpty() || line.startsWithChar ('*') || line.startsWithChar ('"') || ! juce::CharacterFunctions::isDigit (line[0])) continue;
        auto t = juce::StringArray::fromTokens (line.replaceCharacters (",;\t", "   "), " ", "");
        t.removeEmptyStrings();
        if (t.size() >= 2) cal.points.push_back ({ t[0].getDoubleValue(), t[1].getDoubleValue() });
    }
    std::sort (cal.points.begin(), cal.points.end());
    return cal;
}

} // namespace obp
