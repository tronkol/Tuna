#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

namespace ID
{
    inline constexpr const char* retune    = "retune";
    inline constexpr const char* humanize  = "humanize";
    inline constexpr const char* flex      = "flex";
    inline constexpr const char* natvib    = "natvib";
    inline constexpr const char* formant   = "formant";
    inline constexpr const char* amount    = "amount";
    inline constexpr const char* transpose = "transpose";
    inline constexpr const char* detune    = "detune";
    inline constexpr const char* tracking  = "tracking";
    inline constexpr const char* preserve  = "preserve";
    inline constexpr const char* output    = "output";
    inline constexpr const char* vibShape  = "vibshape";
    inline constexpr const char* vibRate   = "vibrate";
    inline constexpr const char* vibDepth  = "vibdepth";
    inline constexpr const char* vibDelay  = "vibdelay";
    inline constexpr const char* vibOnset  = "vibonset";
    inline constexpr const char* vibVar    = "vibvar";
    inline constexpr const char* range     = "range";
    inline constexpr const char* latency   = "latency";
    inline constexpr const char* midi      = "midi";
    inline juce::String note (int i) { return "note" + juce::String (i); }
}

namespace scales
{
    struct Scale { const char* name; uint16_t mask; }; // bit i = semitone i above the key
    inline const std::vector<Scale>& list()
    {
        static const std::vector<Scale> s {
            { "CHROMATIC",  0xFFF },
            { "MAJOR",      0b101010110101 },
            { "MINOR",      0b010110101101 },
            { "HARM MINOR", 0b100110101101 },
            { "MEL MINOR",  0b101010101101 },
            { "DORIAN",     0b011010101101 },
            { "PHRYGIAN",   0b010110101011 },
            { "LYDIAN",     0b101011010101 },
            { "MIXOLYDIAN", 0b011010110101 },
            { "LOCRIAN",    0b010101101011 },
            { "MAJ PENTA",  0b001010010101 },
            { "MIN PENTA",  0b010010101001 },
            { "BLUES",      0b010011101001 },
            { "WHOLE TONE", 0b010101010101 },
        };
        return s;
    }
    inline const char* keyName (int k)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return n[((k % 12) + 12) % 12];
    }
}

class TunaProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    TunaProcessor();
    ~TunaProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TUNA"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // UI helpers (message thread)
    void applyScale (int key, int scale);
    int getKey() const   { return (int) apvts.state.getProperty ("key", 0); }
    int getScale() const { return (int) apvts.state.getProperty ("scale", 0); }
    int noteState (int pc) const { return (int) apvts.getRawParameterValue (ID::note (pc))->load(); }
    void setNoteState (int pc, int st);

    tuna::DisplaySink sink;
    std::atomic<uint16_t> midiHeldMask { 0 };
    std::atomic<float> lastIn { -1.0f }, lastTarget { -1.0f }, lastOutP { -1.0f };
    std::atomic<float> effDelayMs { 0.0f };
    std::atomic<float> inLevel { 0.0f };
    double getSr() const { return sr; }

private:
    void handleAsyncUpdate() override;
    tuna::Controls readControls();

public:
    tuna::VoiceEngine engine;
private:
    double sr = 48000.0;
    int curRange = -1;
    bool curLow = false;
    std::array<int, 128> held {};
    juce::SmoothedValue<float> outGain;

    std::atomic<float>* p[32] {};
    std::array<std::atomic<float>*, 12> pNotes {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunaProcessor)
};
