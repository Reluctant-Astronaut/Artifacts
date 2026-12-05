#pragma once
#include <array>

// The settings of Duality that belong to a track (and are shared between Cubase's instances when it is an ARA extension):
// the plate, and the words' Echo, Space (once called Throw), Double and EQ. Their order is the order they are saved in; new ones go at the end.
namespace DualityParams
{
    inline constexpr int numShared = 38;
    inline const char* const sharedIDs[numShared] {
        "pdecay", "pdamp", "ppre", "plowcut", "phighcut", "pduck", "perspective", "width", "mix", "output",
        "esync", "etime", "enote", "efb", "etype", "etone", "eamt",
        "tfreeze", "tdecay", "tpre", "tsize", "ttone", "tamt",
        "dtime", "ddetune", "dvoices", "dspread", "damt",
        "qlowg", "qlowf", "qmidg", "qmidf", "qhighg", "qhighf", "qmidq", "qpreset", "dfade", "espace" };
    enum Index { pdecay, pdamp, ppre, plowcut, phighcut, pduck, perspective, width, mix, output,
                 esync, etime, enote, efb, etype, etone, eamt,
                 tfreeze, tdecay, tpre, tsize, ttone, tamt,
                 dtime, ddetune, dvoices, dspread, damt,
                 qlowg, qlowf, qmidg, qmidf, qhighg, qhighf, qmidq, qpreset, dfade, espace };

    // the Focus keys' effects, as bits of a word's effects
    enum Effect { throwFx = 0, echoFx = 1, eqFx = 2, doubleFx = 3 };   // (2 was Swell for a day: an EQ from now on)

    // each word's own settings for its effects (the Words knobs edit the selected words'): which settings, in what order
    inline constexpr int numEcho = 8, numThrow = 6, numDouble = 6, numEq = 8;
    // (Spacing, last: a word from before it had one reads 0 there, "Same" - its repeats spaced as its Time, as they were)
    inline constexpr Index echoSet[numEcho]   { esync, etime, enote, efb, etype, etone, eamt, espace };
    // Spacing: the time between the repeats after the first, as a part of Time (Time: how long after the word the first comes)
    inline constexpr int numSpacings = 8;
    inline constexpr float spacingRatio[numSpacings] { 1.0f, 0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 0.75f, 1.5f, 2.0f };
    inline constexpr Index throwSet[numThrow] { tfreeze, tdecay, tpre, tsize, ttone, tamt };
    inline constexpr Index doubleSet[numDouble] { dtime, ddetune, dvoices, dspread, damt, dfade };
    inline constexpr Index eqSet[numEq] { qlowg, qlowf, qmidg, qmidf, qhighg, qhighf, qmidq, qpreset };
    // EQ's presets: a starting point for the three bands (low shelf, mid bell, high shelf) - in eqSet order. The
    // middle band is broad in all of them (Q about 1 or under): musical curves, never a narrow honk
    struct EqPreset { const char* name; float v[numEq]; };
    inline constexpr EqPreset eqPresets[] {
        { "Clean",         {   0.0f, 120.0f, 0.0f, 1000.0f,   0.0f, 8000.0f, 0.7f, 0 } },
        { "Phone",         { -18.0f, 450.0f, 6.0f, 1700.0f, -18.0f, 3200.0f, 0.9f, 1 } },
        { "Radio",         { -12.0f, 250.0f, 4.0f, 1800.0f, -10.0f, 4500.0f, 0.7f, 2 } },
        { "Megaphone",     { -18.0f, 600.0f, 9.0f, 1500.0f, -18.0f, 3500.0f, 1.1f, 3 } },
        { "Walkie-talkie", { -18.0f, 700.0f, 8.0f, 2000.0f, -18.0f, 2800.0f, 1.2f, 4 } },
        { "Lo-fi",         {  -6.0f, 200.0f, -3.0f, 1000.0f, -14.0f, 3000.0f, 0.6f, 5 } } };
    inline constexpr int numEqPresets = 6;
    // Space's, Echo's and Double's built-in presets (each in its own set's order); EQ's are eqPresets
    struct EffectPreset { const char* name; float v[8]; };
    inline constexpr EffectPreset spacePresets[] {
        { "Short room", { 0, 1.2f, 5.0f, 0.7f, 0.2f, 0.5f } },
        { "Big hall",   { 0, 4.5f, 20.0f, 1.3f, 0.0f, 0.5f } },
        { "Endless",    { 1, 12.0f, 30.0f, 1.4f, -0.2f, 0.5f } },
        { "Dark wash",  { 0, 6.0f, 40.0f, 1.4f, -0.7f, 0.55f } } };
    inline constexpr EffectPreset echoPresets[] {
        { "Slap",           { 1, 120.0f, 2, 0.10f, 0, 0.0f, 0.5f } },
        { "Quarter tape",   { 1, 500.0f, 8, 0.35f, 0, -0.3f, 0.5f } },
        { "Long ping-pong", { 1, 750.0f, 9, 0.50f, 1, -0.2f, 0.5f } },
        { "Late, then quick", { 1, 500.0f, 8, 0.45f, 2, -0.2f, 0.5f, 3 } },
        { "Dub throw",      { 1, 1000.0f, 10, 0.65f, 0, -0.6f, 0.55f } } };
    inline constexpr EffectPreset doublePresets[] {
        { "Tight",             { 15.0f, 8.0f, 1, 0.5f, 0.55f, 0.2f } },
        { "One behind",        { 40.0f, 10.0f, 0, 0.55f, 0.6f, 0.3f } },
        { "Second singer",     { 90.0f, 15.0f, 1, 0.75f, 0.6f, 0.4f } },
        { "Past the speakers", { 35.0f, 15.0f, 1, 1.0f, 0.6f, 0.3f } } };
    inline constexpr int voices = 4;   // words whose tails overlap each ring in a voice of their own, up to this many at once

    // the settings a word starts with in a project from before words had their own (the parameters' defaults)
    inline std::array<float, 8> defaultEchoSettings()  { return { 1.0f, 375.0f, 5.0f, 0.35f, 0.0f, -0.3f, 0.5f, 0.0f }; }
    inline std::array<float, 8> defaultThrowSettings() { return { 0.0f, 4.5f, 20.0f, 1.3f, 0.0f, 0.5f, 0.0f, 0.0f }; }
    inline std::array<float, 8> defaultDoubleSettings() { return { 25.0f, 12.0f, 1.0f, 0.6f, 0.6f, 0.3f, 0.0f, 0.0f }; }

    // echo times in note values (Sync): name and length in quarter notes
    inline const char* const noteNames[] { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1/1" };
    inline constexpr double noteQuarters[] { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0 };
    inline constexpr int numNotes = 13;
}
