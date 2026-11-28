#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace ui
{
    struct Skin
    {
        const char* name;
        juce::Colour bg, band, text, strong, body, mark, arc, fill, onFill, field, accent, hot, pIn, pOut, keyW, keyB;
    };
    const Skin& skin (int i);
    int numSkins();
    juce::Font font (float h, bool bold = false);
    juce::Path squircle (juce::Rectangle<float> r, float n = 5.0f);
    juce::Path squircleArc (juce::Point<float> c, float rx, float ry, float a0, float a1, float n = 5.0f);
    void drawWordmark (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Colour);
}

class TunaLAF : public juce::LookAndFeel_V4
{
public:
    TunaLAF();
    void setSkin (int s);
    int getSkin() const { return skinIdx; }
    const ui::Skin& sk() const { return ui::skin (skinIdx); }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::font (12.0f); }
    juce::Font getPopupMenuFont() override { return ui::font (12.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return ui::font (10.5f, true); }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;

private:
    int skinIdx = 0;
};

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (TunaProcessor&, const char* paramId, const juce::String& label, bool bipolar, const juce::String& tip);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
private:
    juce::String label;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Segmented : public juce::Component
{
public:
    Segmented (TunaProcessor&, const char* paramId, juce::StringArray labels, const juce::String& tip);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> buttons;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> att;
};

class PitchDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PitchDisplay (TunaProcessor& p) : proc (p) {}
    void pull();
    void paint (juce::Graphics&) override;
private:
    TunaProcessor& proc;
    std::vector<tuna::PitchPoint> pts;
    double centre = 60.0;
    bool hasCentre = false;
};

class Keyboard : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Keyboard (TunaProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    int hit (juce::Point<float>) const;
    juce::Rectangle<float> keyRect (int pc) const;
    static bool isBlack (int pc) { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    TunaProcessor& proc;
};

class AdvancedPanel : public juce::Component
{
public:
    explicit AdvancedPanel (TunaProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::TextButton close { "X" };
private:
    Knob transpose, detune, tracking, output, rate, depth, delay, onset, var;
    juce::TextButton preserve { "PRESERVE FORMANTS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> preserveAtt;
    Segmented shape;
};

//==============================================================================
class TunaContent : public juce::Component
{
public:
    static constexpr int W = 640, H = 340;
    TunaContent (TunaProcessor&, TunaLAF&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    std::function<void (int)> onSkin;
    AdvancedPanel& getAdvanced() { return adv; }
    void showAdvanced (bool);
    juce::ComboBox skinBox;
private:
    void syncScaleBox();
    TunaProcessor& proc;
    TunaLAF& laf;
    Knob retune, humanize, flex, natvib, formant, amount;
    PitchDisplay display;
    Keyboard keyboard;
    juce::ComboBox keyBox, scaleBox, rangeBox;
    juce::TextButton advBtn { "ADV" }, midiBtn { "MIDI" };
    Segmented latency;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rangeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiAtt;
    AdvancedPanel adv;
    float delayShown = 0.0f;
    bool voicedLight = false;
};

class TunaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TunaEditor (TunaProcessor&);
    ~TunaEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    void tickForRender() { content.tick(); }
    TunaContent& getContent() { return content; }
    void setSkin (int s);
private:
    void timerCallback() override { content.tick(); }
    static juce::PropertiesFile& settings();
    TunaProcessor& proc;
    TunaLAF laf;
    TunaContent content;
    juce::TooltipWindow tips { this, 600 };
};
