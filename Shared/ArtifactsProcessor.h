#pragma once
#include <array>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

// What the Duality editor shows about the loaded impulse response
struct IRInfo
{
    bool loaded = false;
    juce::String name { "Built-in" }, length { "--" }, rate { "--" }, format { "--" };
    std::vector<float> peaks;   // a coarse envelope for the little waveform, 0..1
};

// What the Duality editor's Words window shows when Duality is an ARA extension on a vocal event
struct WordsView
{
    bool ara = false;                 // bound to an event (otherwise the window shows its demo line)
    struct Word { juce::String text; double t0 = 0, t1 = 0; float confidence = 1.0f; bool selected = false, editing = false; int id = -1; int effects = 0;
                  std::array<float, 8> echoSet {}, throwSet {}, doubleSet {}, eqSet {}; };   // (Duality: the word's own effect settings)
    std::vector<Word> words;          // the event's words, at their times in the event (seconds)
    float progress = -1.0f;           // transcribing: 0..1 (the words come in as they are heard); -1 when not
    juce::String status;              // instead of the word count: what the listening is doing, or what went wrong
    double echoSeconds = 0.25, throwSeconds = 4.0;   // the effects' times now, to draw their tails
    double bpm = 120.0;                // the song's tempo (Duality: a word's echo in note values)
    juce::String track, clip;         // the track's and the event's names
    std::vector<float> peaks;         // the event's waveform, one peak per 10 ms, 0..1 (empty while it is read)
    double length = 0.0;              // seconds
    double playhead = -1.0;           // seconds into the event (-1: not inside it)
    bool playing = false;
};

// What Mettā's spectrum window shows: the sound's spectrum, the smooth shape it is held to, and what is taken away,
// on a log frequency axis from 20 Hz to 20 kHz (dB; all the same length)
struct SpectrumView
{
    std::vector<float> in, shape, cut;
    float smoothDb = 0.0f, deessDb = 0.0f;   // what is taken away now: the harsh peaks (the deepest), the S's
    bool learning = false, learned = false, live = false;
};

// What the Words window asks of the vocal's words (ids are WordsView::Word::id)
struct WordsAction
{
    enum Kind { select, edit, remove, transcribe, lyrics, locate, effect, settings, retime, paste, selectLike } kind = select;
    // paste: values = { effects, then 4 x 8 settings (Space, Echo, EQ, Double) } onto the selected words; selectLike: first = the word   // retime: first = the word, values = { start, end } (seconds into the event)
    int first = -1, last = -1;        // select: the range (-1: none); edit: first; remove: the range; effect: first = which, last = on (1) / off (0)
    juce::String text;                // edit: the new text ("" removes the word); lyrics: the lyrics
    double time = 0.0;                // locate: seconds into the event
    std::vector<float> values;        // effect (on) / settings: the effect's settings for the words (settings: first = which effect)
};

// The common face of all four Artifacts plugins: the parameter tree, and the numbers the shared
// editor reads (meters, gain reduction, lamps). Each plugin fills in what it has.
class ArtifactsProcessor : public juce::AudioProcessor
{
public:
    ArtifactsProcessor (const BusesProperties& buses, juce::AudioProcessorValueTreeState::ParameterLayout layout, const juce::Identifier& stateName)
        : AudioProcessor (buses), apvts (*this, nullptr, stateName, std::move (layout)) {}

    // Mean square of the last block, per channel
    float getMeterLevel (int ch) const   { return meterOut[ch & 1].load(); }
    float getInputLevel (int ch) const   { return meterIn[ch & 1].load(); }
    // Gain reduction in dB (positive numbers), for the Console's GR meter
    float getGainReduction() const       { return grDb.load(); }
    // How hard the valve is working right now, 0..1 (for the glowing lamp)
    float getValveHeat() const           { return valveHeat.load(); }
    // Highest absolute output sample of the last block (for the clip lamp)
    float getPeak() const                { return peakOut.load(); }
    // Duality: the loaded impulse response, and a way to load another (message thread)
    virtual IRInfo getIRInfo() const { return {}; }
    virtual juce::String loadIR (const juce::File&) { return "No impulse responses here"; }
    // Samadhi: one stage's gain reduction (dB; 0 fast, 1 slow), and whether it is working (not bypassed, a stage in)
    virtual float getStageReduction (int) const { return grDb.load(); }
    virtual bool isEngaged() const { return true; }
    // Mettā: the spectrum window's picture (message thread; false if there is nothing new)
    virtual bool getSpectrumView (SpectrumView&) { return false; }
    // Anemoia: the delay time actually in use, in ms
    virtual float getDelayMs() const { return 0.0f; }
    virtual int irPresetCount() const { return 0; }
    virtual juce::String irPresetName (int) const { return {}; }
    virtual void loadIRPreset (int) {}
    // Duality: the vocal event it is bound to (ARA), for the Words window (message thread)
    virtual WordsView getWordsView() { return {}; }
    virtual void wordsAction (const WordsAction&) {}

    juce::AudioProcessorValueTreeState apvts;

protected:
    std::atomic<float> meterOut[2] { 0.0f, 0.0f }, meterIn[2] { 0.0f, 0.0f };
    std::atomic<float> grDb { 0.0f }, valveHeat { 0.0f }, peakOut { 0.0f };
};
