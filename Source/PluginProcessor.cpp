#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    enum P { pRetune, pHuman, pFlex, pNatVib, pFormant, pAmount, pTranspose, pDetune, pTracking, pPreserve, pOutput,
             pVibShape, pVibRate, pVibDepth, pVibDelay, pVibOnset, pVibVar, pRange, pLatency, pMidi, pCount };

    const char* ids[] = { ID::retune, ID::humanize, ID::flex, ID::natvib, ID::formant, ID::amount, ID::transpose,
                          ID::detune, ID::tracking, ID::preserve, ID::output, ID::vibShape, ID::vibRate, ID::vibDepth,
                          ID::vibDelay, ID::vibOnset, ID::vibVar, ID::range, ID::latency, ID::midi };

    using APF = juce::AudioParameterFloat;
    using Attr = juce::AudioParameterFloatAttributes;

    std::unique_ptr<APF> fp (const char* id, const char* name, juce::NormalisableRange<float> r, float def,
                             std::function<juce::String (float, int)> txt)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, r, def, Attr().withStringFromValueFunction (std::move (txt)));
    }

    juce::String sgn (float v, int dec) { return (v > 0.0f ? "+" : "") + juce::String (v, dec); }
}

juce::AudioProcessorValueTreeState::ParameterLayout TunaProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto ms  = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; };
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; };

    juce::NormalisableRange<float> retune (0.0f, 400.0f, 0.1f);
    retune.setSkewForCentre (40.0f);
    l.add (fp (ID::retune,   "Retune Speed", retune, 20.0f, ms));
    l.add (fp (ID::humanize, "Humanize", { 0.0f, 100.0f, 0.1f }, 0.0f, pct));
    l.add (fp (ID::flex,     "Flex-Tune", { 0.0f, 100.0f, 0.1f }, 0.0f, pct));
    l.add (fp (ID::natvib,   "Natural Vibrato", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return sgn ((float) juce::roundToInt (v), 0); }));
    l.add (fp (ID::formant,  "Formant", { -12.0f, 12.0f, 0.01f }, 0.0f, [] (float v, int) { return sgn (v, 1) + " st"; }));
    l.add (fp (ID::amount,   "Amount", { 0.0f, 100.0f, 0.1f }, 100.0f, pct));
    l.add (fp (ID::transpose,"Transpose", { -24.0f, 24.0f, 1.0f }, 0.0f, [] (float v, int) { return sgn ((float) juce::roundToInt (v), 0) + " st"; }));
    l.add (fp (ID::detune,   "Detune", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return sgn ((float) juce::roundToInt (v), 0) + " c"; }));
    l.add (fp (ID::tracking, "Tracking", { 0.0f, 100.0f, 0.1f }, 50.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ID::preserve, 1 }, "Preserve Formants", true));
    l.add (fp (ID::output,   "Output", { -12.0f, 12.0f, 0.01f }, 0.0f, [] (float v, int) { return sgn (v, 1) + " dB"; }));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ID::vibShape, 1 }, "Vibrato Shape",
                                                         juce::StringArray { "SINE", "TRI", "SAW", "SQR" }, 0));
    juce::NormalisableRange<float> rate (0.1f, 10.0f, 0.01f);
    rate.setSkewForCentre (4.0f);
    l.add (fp (ID::vibRate,  "Vibrato Rate", rate, 5.5f, [] (float v, int) { return juce::String (v, 2) + " Hz"; }));
    l.add (fp (ID::vibDepth, "Vibrato Depth", { 0.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " c"; }));
    l.add (fp (ID::vibDelay, "Vibrato Delay", { 0.0f, 1500.0f, 1.0f }, 250.0f, ms));
    l.add (fp (ID::vibOnset, "Vibrato Onset", { 0.0f, 1500.0f, 1.0f }, 200.0f, ms));
    l.add (fp (ID::vibVar,   "Vibrato Variation", { 0.0f, 100.0f, 0.1f }, 10.0f, pct));

    juce::StringArray rn;
    for (auto& r : tuna::ranges()) rn.add (r.name);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ID::range, 1 }, "Input Range", rn, 1));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ID::latency, 1 }, "Latency Mode",
                                                         juce::StringArray { "HQ", "LOW" }, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ID::midi, 1 }, "MIDI Target Notes", false));

    for (int i = 0; i < 12; ++i)
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ID::note (i), 1 },
                                                             juce::String ("Note ") + scales::keyName (i),
                                                             juce::StringArray { "ON", "OFF", "BYPASS" }, 0));
    return l;
}

TunaProcessor::TunaProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TUNA", createLayout())
{
    for (int i = 0; i < pCount; ++i) p[i] = apvts.getRawParameterValue (ids[i]);
    for (int i = 0; i < 12; ++i) pNotes[(size_t) i] = apvts.getRawParameterValue (ID::note (i));
    apvts.state.setProperty ("key", 0, nullptr);
    apvts.state.setProperty ("scale", 0, nullptr);
}

bool TunaProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void TunaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    curRange = (int) p[pRange]->load();
    curLow = p[pLatency]->load() > 0.5f;
    engine.prepare (sr, samplesPerBlock);
    engine.configure (curRange, curLow);
    setLatencySamples (engine.latency());
    outGain.reset (sr, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p[pOutput]->load()));
    held.fill (0);
}

tuna::Controls TunaProcessor::readControls()
{
    tuna::Controls c;
    c.retuneMs = p[pRetune]->load();
    c.humanize = p[pHuman]->load();
    c.flex = p[pFlex]->load();
    c.natVib = p[pNatVib]->load();
    c.formantSt = p[pFormant]->load();
    c.amount = p[pAmount]->load() / 100.0f;
    c.transpose = std::round (p[pTranspose]->load());
    c.detuneCents = p[pDetune]->load();
    c.tracking = p[pTracking]->load();
    c.preserve = p[pPreserve]->load() > 0.5f;
    c.vibShape = (int) p[pVibShape]->load();
    c.vibRate = p[pVibRate]->load();
    c.vibDepth = p[pVibDepth]->load();
    c.vibDelayMs = p[pVibDelay]->load();
    c.vibOnsetMs = p[pVibOnset]->load();
    c.vibVar = p[pVibVar]->load();
    for (int i = 0; i < 12; ++i) c.noteState[(size_t) i] = (int) pNotes[(size_t) i]->load();
    c.midiOn = p[pMidi]->load() > 0.5f;
    return c;
}

void TunaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    for (int ch = inCh; ch < outCh; ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, n);

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) ++held[(size_t) msg.getNoteNumber()];
        else if (msg.isNoteOff()) held[(size_t) msg.getNoteNumber()] = std::max (0, held[(size_t) msg.getNoteNumber()] - 1);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) held.fill (0);
    }
    uint16_t mask = 0;
    for (int i = 0; i < 128; ++i) if (held[(size_t) i] > 0) mask = (uint16_t) (mask | (1 << (i % 12)));
    midiHeldMask.store (mask);

    const int range = (int) p[pRange]->load();
    const bool low = p[pLatency]->load() > 0.5f;
    if (range != curRange || low != curLow)
    {
        curRange = range; curLow = low;
        engine.configure (range, low);
        triggerAsyncUpdate();
    }

    auto c = readControls();
    c.midiMask = mask;

    float lvl = 0.0f;
    for (int ch = 0; ch < std::min (2, outCh); ++ch) lvl = std::max (lvl, buffer.getMagnitude (ch, 0, n));
    inLevel.store (lvl);

    engine.process (buffer.getArrayOfWritePointers(), std::min (2, outCh), n, c, &sink);

    outGain.setTargetValue (juce::Decibels::decibelsToGain (p[pOutput]->load()));
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        for (int ch = 0; ch < std::min (2, outCh); ++ch) buffer.getWritePointer (ch)[i] *= g;
    }

    const auto o = engine.lastOut();
    lastIn.store (o.inMidi);
    lastTarget.store (o.target);
    lastOutP.store (o.outMidi);
    effDelayMs.store ((float) (engine.effectiveDelaySamples() * 1000.0 / sr));
}

void TunaProcessor::handleAsyncUpdate()
{
    setLatencySamples (engine.latency());
    updateHostDisplay (ChangeDetails().withLatencyChanged (true));
}

void TunaProcessor::applyScale (int key, int scale)
{
    const auto& s = scales::list()[(size_t) juce::jlimit (0, (int) scales::list().size() - 1, scale)];
    for (int pc = 0; pc < 12; ++pc)
    {
        const int rel = ((pc - key) % 12 + 12) % 12;
        setNoteState (pc, ((s.mask >> rel) & 1) ? 0 : 1);
    }
    apvts.state.setProperty ("key", key, nullptr);
    apvts.state.setProperty ("scale", scale, nullptr);
}

void TunaProcessor::setNoteState (int pc, int st)
{
    if (auto* prm = apvts.getParameter (ID::note (pc)))
    {
        const float v = prm->convertTo0to1 ((float) st);
        if (std::abs (prm->getValue() - v) > 1.0e-6f)
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (v);
            prm->endChangeGesture();
        }
    }
}

void TunaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TunaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TunaProcessor(); }
