#include "PluginEditor.h"

using juce::Colour;

namespace ui
{
    static const Skin skins[] = {
        { "DARK",
          Colour (0xff1b1e22), Colour (0xff25292e), Colour (0xffaab4be), Colour (0xfff1f5f9), Colour (0xff121417),
          Colour (0xfff1f5f9), Colour (0xff22b5ee), Colour (0xff22b5ee), Colour (0xff0c0e10), Colour (0xff121417),
          Colour (0xffff8f3a), Colour (0xffff5547), Colour (0xffff8f3a), Colour (0xff22b5ee),
          Colour (0xff3a4048), Colour (0xff121417) },
        { "LIGHT",
          Colour (0xffe7ebee), Colour (0xffd8dee3), Colour (0xff46505a), Colour (0xff0f1419), Colour (0xfff8fafb),
          Colour (0xff0f1419), Colour (0xff0879bd), Colour (0xff0879bd), Colour (0xffffffff), Colour (0xffffffff),
          Colour (0xffe2691b), Colour (0xffcf3b2f), Colour (0xffe2691b), Colour (0xff0879bd),
          Colour (0xffffffff), Colour (0xff2b323a) },
    };
    const Skin& skin (int i) { return skins[juce::jlimit (0, numSkins() - 1, i)]; }
    int numSkins() { return (int) (sizeof (skins) / sizeof (skins[0])); }

    juce::Font font (float h, bool bold) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }

    static float spow (float v, float e) { return (v < 0.0f ? -1.0f : 1.0f) * std::pow (std::abs (v), e); }

    juce::Path squircle (juce::Rectangle<float> r, float n)
    {
        juce::Path p;
        const auto c = r.getCentre();
        const float rx = r.getWidth() * 0.5f, ry = r.getHeight() * 0.5f, e = 2.0f / n;
        const int steps = 96;
        for (int i = 0; i < steps; ++i)
        {
            const float t = juce::MathConstants<float>::twoPi * (float) i / (float) steps;
            const float x = c.x + rx * spow (std::cos (t), e), y = c.y + ry * spow (std::sin (t), e);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        p.closeSubPath();
        return p;
    }

    // a: JUCE rotary angle (0 = 12 o'clock, clockwise)
    juce::Path squircleArc (juce::Point<float> c, float rx, float ry, float a0, float a1, float n)
    {
        juce::Path p;
        const float e = 2.0f / n;
        if (a1 < a0) std::swap (a0, a1);
        const int steps = juce::jmax (2, (int) ((a1 - a0) / 0.03f));
        for (int i = 0; i <= steps; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / (float) steps;
            const float x = c.x + rx * spow (std::sin (a), e), y = c.y + ry * spow (-std::cos (a), e);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    }

    void drawWordmark (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> box, Colour c)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (font (40.0f, true), s, 0.0f, 0.0f);
        juce::Path p;
        ga.createPath (p);
        const auto b = p.getBounds();
        if (b.isEmpty()) return;
        p.applyTransform (juce::AffineTransform::translation (-b.getX(), -b.getY())
                              .scaled (box.getWidth() / b.getWidth(), box.getHeight() / b.getHeight())
                              .translated (box.getX(), box.getY()));
        g.setColour (c);
        g.fillPath (p);
        g.strokePath (p, juce::PathStrokeType (1.1f));
    }
}

//==============================================================================
TunaLAF::TunaLAF() { setSkin (0); }

void TunaLAF::setSkin (int s)
{
    skinIdx = juce::jlimit (0, ui::numSkins() - 1, s);
    const auto& k = sk();
    setColour (juce::ComboBox::textColourId, k.strong);
    setColour (juce::ComboBox::backgroundColourId, k.field);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, k.text);
    setColour (juce::PopupMenu::backgroundColourId, k.body);
    setColour (juce::PopupMenu::textColourId, k.strong);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, k.fill);
    setColour (juce::PopupMenu::highlightedTextColourId, k.onFill);
    setColour (juce::TooltipWindow::textColourId, k.strong);
    setColour (juce::Label::textColourId, k.strong);
}

void TunaLAF::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto& k = sk();
    const float size = (float) juce::jmin (w, h);
    const juce::Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const float r = size * 0.5f - 3.0f;
    const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float a = a0 + pos * (a1 - a0);
    const float thick = 2.5f;

    g.setColour (k.text.withAlpha (0.22f));
    g.strokePath (ui::squircleArc (c, r, r, a0, a1), juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float from = bip ? (a0 + a1) * 0.5f : a0;
    if (std::abs (a - from) > 0.005f)
    {
        g.setColour (k.arc);
        g.strokePath (ui::squircleArc (c, r, r, from, a), juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float br = r * 0.70f;
    g.setColour (k.body);
    g.fillPath (ui::squircle ({ c.x - br, c.y - br, br * 2.0f, br * 2.0f }));

    const float e = 2.0f / 5.0f;
    auto pt = [&] (float rr) { return juce::Point<float> (c.x + rr * ui::spow (std::sin (a), e), c.y + rr * ui::spow (-std::cos (a), e)); };
    g.setColour (k.mark);
    g.drawLine ({ pt (br * 0.30f), pt (br * 0.92f) }, 2.0f);
}

void TunaLAF::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto& k = sk();
    g.setColour (k.field);
    g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 4.0f);
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    juce::Path p;
    p.startNewSubPath (ax - 3.5f, ay - 1.8f);
    p.lineTo (ax, ay + 1.8f);
    p.lineTo (ax + 3.5f, ay - 1.8f);
    g.setColour (k.text);
    g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void TunaLAF::positionComboBoxText (juce::ComboBox& b, juce::Label& l)
{
    l.setBounds (4, 0, b.getWidth() - 20, b.getHeight());
    l.setFont (getComboBoxFont (b));
    l.setJustificationType (juce::Justification::centredLeft);
}

void TunaLAF::drawPopupMenuBackground (juce::Graphics& g, int, int)
{
    g.fillAll (sk().body);
}

void TunaLAF::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool)
{
    const auto& k = sk();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (b.getToggleState())
    {
        g.setColour ((bool) b.getProperties().getWithDefault ("accent", false) ? k.accent : k.fill);
        g.fillRoundedRectangle (r, 4.0f);
    }
    else
    {
        g.setColour (k.text.withAlpha (over ? 0.6f : 0.35f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }
}

void TunaLAF::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto& k = sk();
    g.setColour (b.getToggleState() ? k.onFill : k.text);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void TunaLAF::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    const auto& k = sk();
    g.setColour (k.body);
    g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 4.0f);
    g.setColour (k.text.withAlpha (0.35f));
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 4.0f, 1.0f);
    g.setColour (k.strong);
    g.setFont (ui::font (11.5f));
    g.drawFittedText (t, 8, 4, w - 16, h - 8, juce::Justification::centredLeft, 4);
}

juce::Rectangle<int> TunaLAF::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> area)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (ui::font (11.5f), t, 0.0f, 0.0f);
    const int tw = juce::jmin (300, (int) ga.getBoundingBox (0, -1, true).getWidth() + 18);
    const int lines = (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth() / 282.0f);
    const int th = 10 + 15 * juce::jmax (1, lines);
    return juce::Rectangle<int> (pos.x > area.getCentreX() ? pos.x - tw - 12 : pos.x + 18,
                                 pos.y > area.getCentreY() ? pos.y - th - 6 : pos.y + 18, tw, th)
               .constrainedWithin (area);
}

//==============================================================================
Knob::Knob (TunaProcessor& p, const char* id, const juce::String& l, bool bip, const juce::String& tip) : label (l)
{
    param = p.apvts.getParameter (id);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("bipolar", bip);
    slider.setTooltip (tip);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void Knob::resized() { slider.setBounds (13, 14, 52, 52); }

void Knob::paint (juce::Graphics& g)
{
    auto* laf = dynamic_cast<TunaLAF*> (&getLookAndFeel());
    if (laf == nullptr) return;
    const auto& k = laf->sk();
    g.setColour (k.text);
    g.setFont (ui::font (10.0f, true));
    g.drawText (label, 0, 0, getWidth(), 13, juce::Justification::centred);
    g.setColour (k.strong);
    g.setFont (ui::font (11.0f));
    g.drawText (param->getCurrentValueAsText(), 0, 68, getWidth(), 14, juce::Justification::centred);
}

//==============================================================================
Segmented::Segmented (TunaProcessor& p, const char* id, juce::StringArray labels, const juce::String& tip)
{
    param = p.apvts.getParameter (id);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setTooltip (tip);
        b->onClick = [this, i]
        {
            if (att != nullptr) att->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (b);
    }
    att = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
    {
        const int idx = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
    });
    att->sendInitialUpdate();
}

void Segmented::resized()
{
    const int n = buttons.size();
    const int gap = 3;
    const int bw = (getWidth() - gap * (n - 1)) / juce::jmax (1, n);
    for (int i = 0; i < n; ++i) buttons[i]->setBounds (i * (bw + gap), 0, bw, getHeight());
}

//==============================================================================
void PitchDisplay::pull()
{
    auto& s = proc.sink;
    const int ready = s.fifo.getNumReady();
    if (ready > 0)
    {
        auto r = s.fifo.read (ready);
        for (int i = 0; i < r.blockSize1; ++i) pts.push_back (s.buf[(size_t) (r.startIndex1 + i)]);
        for (int i = 0; i < r.blockSize2; ++i) pts.push_back (s.buf[(size_t) (r.startIndex2 + i)]);
    }
    if (pts.empty()) return;
    const double sr = proc.getSr();
    const int64_t keep = (int64_t) (sr * 5.0);
    const int64_t tl = pts.back().time;
    size_t cut = 0;
    while (cut < pts.size() && pts[cut].time < tl - keep) ++cut;
    if (pts.back().time < pts.front().time) { pts.clear(); return; } // engine reset
    if (cut > 0) pts.erase (pts.begin(), pts.begin() + (long) cut);

    // follow the singer: centre on recent voiced pitch
    double sum = 0.0; int cnt = 0;
    for (auto it = pts.rbegin(); it != pts.rend() && cnt < 400; ++it)
        if (it->voiced && it->time > tl - (int64_t) (sr * 1.5)) { sum += it->in; ++cnt; }
    if (cnt > 0)
    {
        const double m = sum / cnt;
        if (! hasCentre) { centre = m; hasCentre = true; }
        else if (std::abs (m - centre) > 4.0) centre += (m - centre) * 0.2;
        else centre += (m - centre) * 0.03;
    }
}

void PitchDisplay::paint (juce::Graphics& g)
{
    auto* laf = dynamic_cast<TunaLAF*> (&getLookAndFeel());
    if (laf == nullptr) return;
    const auto& k = laf->sk();
    const auto b = getLocalBounds().toFloat();
    g.setColour (k.body);
    g.fillRoundedRectangle (b, 5.0f);

    const float w = b.getWidth(), h = b.getHeight();
    const float meterH = 16.0f;
    const float ph = h - meterH;
    const double span = 15.0;
    const double top = centre + span * 0.5;
    auto yOf = [&] (double m) { return (float) ((top - m) / span * ph); };

    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (0, 0, (int) w, (int) ph));
    // note lanes
    for (int m = (int) std::floor (top - span) - 1; m <= (int) std::ceil (top) + 1; ++m)
    {
        const int pc = ((m % 12) + 12) % 12;
        const int st = proc.noteState (pc);
        const float y = yOf (m);
        const float laneH = (float) (ph / span);
        if (st == 0)
        {
            g.setColour (k.text.withAlpha (0.045f));
            g.fillRect (0.0f, y - laneH * 0.5f, w, laneH);
        }
        g.setColour (k.text.withAlpha (pc == 0 ? 0.16f : 0.07f));
        g.drawHorizontalLine (juce::roundToInt (y), 0.0f, w);
        g.setColour (k.text.withAlpha (st == 1 ? 0.25f : 0.6f));
        g.setFont (ui::font (8.5f, pc == 0));
        juce::String nm = scales::keyName (pc);
        if (pc == 0) nm << (m / 12 - 1);
        if (st == 2) nm << "*";
        g.drawText (nm, 4, (int) (y - 6.0f), 30, 12, juce::Justification::centredLeft);
    }

    if (! pts.empty())
    {
        const double sr = proc.getSr();
        const double win = sr * 4.0;
        const double tR = (double) pts.back().time;
        const float x0 = 30.0f;
        auto xOf = [&] (int64_t t) { return x0 + (float) (((double) t - (tR - win)) / win) * (w - x0 - 4.0f); };
        const int64_t gap = (int64_t) (sr * 0.03);

        for (int pass = 0; pass < 2; ++pass)
        {
            juce::Path path;
            bool open = false;
            int64_t lastT = 0;
            float lastX = -10.0f, lastY = 0.0f;
            for (auto& p : pts)
            {
                if (p.time < (int64_t) (tR - win)) continue;
                if (! p.voiced) { open = false; continue; }
                const float x = xOf (p.time);
                const float y = yOf (pass == 0 ? p.in : p.out);
                if (open && (p.time - lastT > gap || std::abs (y - lastY) > (float) (ph / span) * 2.5f)) open = false;
                if (! open) { path.startNewSubPath (x, y); open = true; lastX = x; }
                else if (x - lastX >= 0.7f) { path.lineTo (x, y); lastX = x; }
                lastT = p.time;
                lastY = y;
            }
            g.setColour (pass == 0 ? k.pIn.withAlpha (0.85f) : k.pOut);
            g.strokePath (path, juce::PathStrokeType (pass == 0 ? 1.3f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    g.restoreState();

    // readout
    const float tr = std::round (proc.apvts.getRawParameterValue (ID::transpose)->load());
    const float tgt = proc.lastTarget.load(), in = proc.lastIn.load(), outP = proc.lastOutP.load();
    const bool voiced = in > 0.0f;
    juce::String note = "--", cents;
    if (voiced && tgt > 0.0f)
    {
        const int t = juce::roundToInt (tgt);
        note = juce::String (scales::keyName (t)) + juce::String (t / 12 - 1);
        const int cc = juce::roundToInt ((in + tr - tgt) * 100.0f);
        cents = (cc > 0 ? "+" : "") + juce::String (cc) + " c";
    }
    g.setColour (k.strong);
    g.setFont (ui::font (20.0f, true));
    g.drawText (note, (int) w - 70, 6, 62, 22, juce::Justification::right);
    g.setColour (k.text);
    g.setFont (ui::font (10.0f, true));
    g.drawText (cents, (int) w - 130, 12, 56, 14, juce::Justification::right);
    g.setFont (ui::font (9.5f, true));
    g.setColour (k.pIn);
    g.drawText ("IN", (int) w - 70, 29, 28, 11, juce::Justification::right);
    g.setColour (k.pOut);
    g.drawText ("OUT", (int) w - 40, 29, 32, 11, juce::Justification::right);

    // correction meter: shift applied by the tuner (transpose excluded), +-100 cents
    const float my = h - meterH + 5.0f, mw = w - 16.0f, mx = 8.0f;
    g.setColour (k.text.withAlpha (0.18f));
    g.fillRoundedRectangle (mx, my, mw, 6.0f, 3.0f);
    if (voiced && outP > 0.0f)
    {
        const float corr = juce::jlimit (-100.0f, 100.0f, (outP - in - tr) * 100.0f);
        const float cx = mx + mw * 0.5f, ex = cx + corr / 100.0f * mw * 0.5f;
        g.setColour (k.arc);
        g.fillRoundedRectangle (juce::jmin (cx, ex), my, std::abs (ex - cx) + 1.0f, 6.0f, 3.0f);
    }
    g.setColour (k.text.withAlpha (0.6f));
    g.fillRect (mx + mw * 0.5f - 0.5f, my - 2.0f, 1.0f, 10.0f);
}

//==============================================================================
juce::Rectangle<float> Keyboard::keyRect (int pc) const
{
    static const int whiteIdx[] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
    static const float blackPos[] = { 0, 1.0f, 0, 2.0f, 0, 0, 4.0f, 0, 5.0f, 0, 6.0f, 0 };
    const float ww = (float) getWidth() / 7.0f, hh = (float) getHeight();
    if (! isBlack (pc)) return { whiteIdx[pc] * ww + 1.0f, 0.0f, ww - 2.0f, hh };
    const float bw = ww * 0.58f;
    return { blackPos[pc] * ww - bw * 0.5f, 0.0f, bw, hh * 0.58f };
}

int Keyboard::hit (juce::Point<float> p) const
{
    for (int pc = 0; pc < 12; ++pc) if (isBlack (pc) && keyRect (pc).contains (p)) return pc;
    for (int pc = 0; pc < 12; ++pc) if (! isBlack (pc) && keyRect (pc).contains (p)) return pc;
    return -1;
}

void Keyboard::mouseDown (const juce::MouseEvent& e)
{
    const int pc = hit (e.position);
    if (pc < 0) return;
    const int st = proc.noteState (pc);
    const bool alt = e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown();
    int ns = alt ? (st == 2 ? 0 : 2) : (st == 0 ? 1 : 0);
    proc.setNoteState (pc, ns);
    repaint();
}

void Keyboard::paint (juce::Graphics& g)
{
    auto* laf = dynamic_cast<TunaLAF*> (&getLookAndFeel());
    if (laf == nullptr) return;
    const auto& k = laf->sk();
    const bool midi = proc.apvts.getRawParameterValue (ID::midi)->load() > 0.5f;
    const uint16_t held = proc.midiHeldMask.load();
    const float tgt = proc.lastTarget.load(), in = proc.lastIn.load();
    const int tpc = tgt > 0.0f ? ((juce::roundToInt (tgt) % 12) + 12) % 12 : -1;
    const int ipc = in > 0.0f ? ((juce::roundToInt (in) % 12) + 12) % 12 : -1;

    for (int pass = 0; pass < 2; ++pass)
        for (int pc = 0; pc < 12; ++pc)
        {
            if (isBlack (pc) != (pass == 1)) continue;
            const auto r = keyRect (pc);
            int st = proc.noteState (pc);
            if (midi && held != 0) st = ((held >> pc) & 1) ? 0 : 1;
            const bool black = isBlack (pc);
            Colour base = black ? k.keyB : k.keyW;
            if (st == 1) base = base.interpolatedWith (k.bg, 0.6f);
            g.setColour (base);
            g.fillRoundedRectangle (r, 4.0f);
            if (black) { g.setColour (k.bg); g.drawRoundedRectangle (r, 4.0f, 1.5f); }
            if (pc == tpc)
            {
                g.setColour (k.arc.withAlpha (0.28f));
                g.fillRoundedRectangle (r, 4.0f);
            }

            const Colour ink = black ? (k.keyB.getPerceivedBrightness() > 0.5f ? k.bg : k.strong)
                                     : (k.keyW.getPerceivedBrightness() > 0.5f ? k.mark.interpolatedWith (k.bg, 0.0f) : k.strong);
            const float dotS = 9.0f;
            const auto dot = juce::Rectangle<float> (r.getCentreX() - dotS * 0.5f, r.getBottom() - (black ? 14.0f : 30.0f), dotS, dotS);
            if (st == 0)
            {
                g.setColour (pc == tpc ? k.accent : k.arc);
                g.fillPath (ui::squircle (dot));
            }
            else if (st == 2)
            {
                g.setColour (k.accent);
                g.strokePath (ui::squircle (dot.reduced (0.5f)), juce::PathStrokeType (1.4f));
            }
            if (pc == ipc)
            {
                g.setColour (k.pIn);
                g.fillRoundedRectangle (r.getX() + 6.0f, 4.0f, r.getWidth() - 12.0f, 3.0f, 1.5f);
            }
            if (! black)
            {
                g.setColour (ink.withAlpha (st == 1 ? 0.35f : 0.85f));
                g.setFont (ui::font (10.0f, true));
                juce::String t = scales::keyName (pc);
                if (st == 2) t << " BYP";
                g.drawText (t, r.withTrimmedTop (r.getHeight() - 17.0f).toNearestInt(), juce::Justification::centred);
            }
        }
}

//==============================================================================
AdvancedPanel::AdvancedPanel (TunaProcessor& p)
    : transpose (p, ID::transpose, "TRANSPOSE", true, "Shift the whole voice up or down in semitones (formants follow the PRESERVE setting)."),
      detune (p, ID::detune, "DETUNE", true, "Moves the reference grid in cents (A = 440 Hz at 0)."),
      tracking (p, ID::tracking, "TRACKING", false, "Pitch detector tolerance. Lower = stricter (clean, dry voices); higher = more forgiving (breathy, noisy, reverb)."),
      output (p, ID::output, "OUTPUT", true, "Output gain."),
      rate (p, ID::vibRate, "RATE", false, "Created vibrato rate."),
      depth (p, ID::vibDepth, "DEPTH", false, "Created vibrato depth in cents. 0 = off."),
      delay (p, ID::vibDelay, "DELAY", false, "Time after the note starts before the vibrato begins."),
      onset (p, ID::vibOnset, "ONSET", false, "Fade-in time of the created vibrato."),
      var (p, ID::vibVar, "VARIATION", false, "Random variation of rate and depth, cycle by cycle."),
      shape (p, ID::vibShape, { "SINE", "TRI", "SAW", "SQR" }, "Created vibrato shape.")
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &transpose, &detune, &tracking, &output, &rate, &depth, &delay, &onset, &var,
                     &preserve, &shape, &close })
        addAndMakeVisible (c);
    preserve.setClickingTogglesState (true);
    preserve.setTooltip ("On: the vocal tract stays put while the pitch moves (natural). Off: formants follow the pitch (chipmunk / monster).");
    preserveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ID::preserve, preserve);
    close.setTooltip ("Close");
}

void AdvancedPanel::resized()
{
    int x = 14;
    for (auto* k : { &transpose, &detune, &tracking, &output }) { k->setBounds (x, 24, 78, 84); x += 78; }
    preserve.setBounds (352, 52, 150, 24);
    shape.setBounds (14, 168, 176, 22);
    x = 220;
    for (auto* k : { &rate, &depth, &delay, &onset, &var }) { k->setBounds (x, 136, 78, 84); x += 78; }
    close.setBounds (getWidth() - 34, 6, 22, 20);
}

void AdvancedPanel::paint (juce::Graphics& g)
{
    auto* laf = dynamic_cast<TunaLAF*> (&getLookAndFeel());
    if (laf == nullptr) return;
    const auto& k = laf->sk();
    g.fillAll (k.bg);
    g.setColour (k.text);
    g.setFont (ui::font (11.5f, true));
    g.drawText ("TUNING", 14, 6, 120, 14, juce::Justification::left);
    g.drawText ("VIBRATO", 14, 118, 120, 14, juce::Justification::left);
    g.setColour (k.text.withAlpha (0.12f));
    g.fillRect (14, 112, getWidth() - 28, 1);
    g.setColour (k.text.withAlpha (0.7f));
    g.setFont (ui::font (10.0f));
    g.drawFittedText ("Pitch moves, the throat stays: keeps the voice natural on every correction and transpose.",
                      352, 80, 270, 26, juce::Justification::topLeft, 2);
    g.drawText ("SHAPE", 14, 150, 60, 14, juce::Justification::left);
}

//==============================================================================
TunaContent::TunaContent (TunaProcessor& p, TunaLAF& l)
    : proc (p), laf (l),
      retune (p, ID::retune, "RETUNE", false, "How fast the pitch is pulled to the target note. 0 = instant (the classic hard-tune effect)."),
      humanize (p, ID::humanize, "HUMANIZE", false, "Slows the retune on sustained notes only: short notes stay tight, long notes keep their life."),
      flex (p, ID::flex, "FLEX-TUNE", false, "0 = always correct. Higher = only notes sung close to the target get corrected, the rest is left as performed."),
      natvib (p, ID::natvib, "NAT VIB", true, "Scales the singer's own vibrato: -100 removes it, +100 doubles it."),
      formant (p, ID::formant, "FORMANT", true, "Moves the formants (throat size) without touching the pitch."),
      amount (p, ID::amount, "AMOUNT", false, "How much of the correction is applied (pitch domain, no phasing)."),
      display (p), keyboard (p),
      latency (p, ID::latency, { "HQ", "LOW" }, "HQ: centred look-ahead analysis, best transitions, latency compensated by the DAW (for mixing). LOW: causal, for recording/live: the voice is delayed only by about two periods of the sung note."),
      adv (p)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &retune, &humanize, &flex, &natvib, &formant, &amount, &display, &keyboard,
                     &keyBox, &scaleBox, &skinBox, &rangeBox, &advBtn, &midiBtn, &latency })
        addAndMakeVisible (c);
    addChildComponent (adv);

    for (int i = 0; i < 12; ++i) keyBox.addItem (scales::keyName (i), i + 1);
    for (int i = 0; i < (int) scales::list().size(); ++i) scaleBox.addItem (scales::list()[(size_t) i].name, i + 1);
    scaleBox.addItem ("CUSTOM", 100);
    scaleBox.setItemEnabled (100, false);
    keyBox.setSelectedId (proc.getKey() + 1, juce::dontSendNotification);
    syncScaleBox();
    keyBox.onChange = [this] { const int s = scaleBox.getSelectedId() == 100 ? proc.getScale() : scaleBox.getSelectedId() - 1;
                               proc.applyScale (keyBox.getSelectedId() - 1, s); keyboard.repaint(); };
    scaleBox.onChange = [this] { if (scaleBox.getSelectedId() != 100) { proc.applyScale (keyBox.getSelectedId() - 1, scaleBox.getSelectedId() - 1); keyboard.repaint(); } };
    keyBox.setTooltip ("Key");
    scaleBox.setTooltip ("Scale: writes the keyboard below. Edit the keyboard by hand and it becomes CUSTOM.");

    for (int i = 0; i < ui::numSkins(); ++i) skinBox.addItem (ui::skin (i).name, i + 1);
    skinBox.setSelectedId (laf.getSkin() + 1, juce::dontSendNotification);
    skinBox.onChange = [this] { if (onSkin) onSkin (skinBox.getSelectedId() - 1); };
    skinBox.setTooltip ("Skin (remembered for every new instance)");

    for (auto& r : tuna::ranges()) rangeBox.addItem (r.name, rangeBox.getNumItems() + 1);
    rangeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ID::range, rangeBox);
    rangeBox.setTooltip ("Input type: narrows the detector to the voice range. Higher ranges = less latency and fewer octave errors.");

    midiBtn.setClickingTogglesState (true);
    midiAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ID::midi, midiBtn);
    midiBtn.setTooltip ("MIDI target notes: notes held on the plugin's MIDI input replace the keyboard.");

    advBtn.setClickingTogglesState (true);
    advBtn.getProperties().set ("accent", true);
    advBtn.onClick = [this] { showAdvanced (advBtn.getToggleState()); };
    advBtn.setTooltip ("Advanced: transpose, detune, tracking, output, preserve formants, created vibrato");
    adv.close.onClick = [this] { showAdvanced (false); };

    keyboard.setTooltip ("Click: note on / off.  Right-click (or alt-click): bypass, that note is left uncorrected.");
    display.setTooltip ("Orange: detected pitch.  Blue: corrected pitch.  Bar: correction applied (+-100 cents).");
}

void TunaContent::showAdvanced (bool s)
{
    adv.setVisible (s);
    advBtn.setToggleState (s, juce::dontSendNotification);
    if (s) adv.toFront (false);
}

void TunaContent::syncScaleBox()
{
    const int key = proc.getKey(), sc = proc.getScale();
    const auto& s = scales::list()[(size_t) juce::jlimit (0, (int) scales::list().size() - 1, sc)];
    bool match = true;
    for (int pc = 0; pc < 12; ++pc)
    {
        const int rel = ((pc - key) % 12 + 12) % 12;
        const int want = ((s.mask >> rel) & 1) ? 0 : 1;
        if (proc.noteState (pc) != want) { match = false; break; }
    }
    const int id = match ? sc + 1 : 100;
    if (scaleBox.getSelectedId() != id) scaleBox.setSelectedId (id, juce::dontSendNotification);
    if (keyBox.getSelectedId() != key + 1) keyBox.setSelectedId (key + 1, juce::dontSendNotification);
}

void TunaContent::resized()
{
    const int top = 9;
    skinBox.setBounds (W - 14 - 72, top, 72, 18);
    advBtn.setBounds (W - 14 - 72 - 6 - 44, top, 44, 18);
    scaleBox.setBounds (W - 14 - 72 - 6 - 44 - 6 - 118, top, 118, 18);
    keyBox.setBounds (W - 14 - 72 - 6 - 44 - 6 - 118 - 6 - 52, top, 52, 18);

    int x = 14;
    int i = 0;
    for (auto* k : { &retune, &humanize, &flex, &natvib, &formant, &amount })
    {
        k->setBounds (14 + (i % 3) * 78, 44 + (i / 3) * 84, 78, 84);
        ++i;
    }
    juce::ignoreUnused (x);
    display.setBounds (262, 44, W - 262 - 14, 168);
    keyboard.setBounds (14, 220, W - 28, 82);

    const int fy = H - 30 + 6;
    rangeBox.setBounds (58, fy, 112, 18);
    latency.setBounds (240, fy, 80, 18);
    midiBtn.setBounds (330, fy, 44, 18);
    adv.setBounds (0, 36, W, H - 36 - 30);
}

void TunaContent::paint (juce::Graphics& g)
{
    const auto& k = laf.sk();
    g.fillAll (k.bg);
    g.setColour (k.band);
    g.fillRect (0, 0, W, 36);
    g.fillRect (0, H - 30, W, 30);

    ui::drawWordmark (g, "TUNA", { 14.0f, 9.0f, 74.0f, 18.0f }, k.strong);
    g.setColour (k.text);
    g.setFont (ui::font (10.0f, true));
    g.drawText ("PITCH CORRECTION", 98, 9, 120, 18, juce::Justification::left);

    g.drawText ("RANGE", 14, H - 24, 40, 18, juce::Justification::left);
    g.drawText ("LATENCY", 182, H - 24, 54, 18, juce::Justification::left);

    g.setColour (k.strong);
    g.setFont (ui::font (11.0f, true));
    g.drawText ("DELAY " + juce::String (delayShown, 1) + " ms", W - 150, H - 24, 118, 18, juce::Justification::right);
    auto led = juce::Rectangle<float> ((float) W - 26.0f, (float) H - 19.5f, 9.0f, 9.0f);
    g.setColour (voicedLight ? k.arc : k.text.withAlpha (0.3f));
    g.fillPath (ui::squircle (led));
}

void TunaContent::tick()
{
    display.pull();
    display.repaint();
    keyboard.repaint();
    syncScaleBox();
    const float d = proc.effDelayMs.load();
    const bool v = proc.lastIn.load() > 0.0f && proc.inLevel.load() > 0.001f;
    if (std::abs (d - delayShown) > 0.05f || v != voicedLight)
    {
        delayShown = d; voicedLight = v;
        repaint (W - 160, H - 30, 160, 30);
    }
}

//==============================================================================
juce::PropertiesFile& TunaEditor::settings()
{
    static juce::PropertiesFile f ([]
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "TUNA";
        o.folderName = "TUNA";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }());
    return f;
}

TunaEditor::TunaEditor (TunaProcessor& p) : AudioProcessorEditor (p), proc (p), content (p, laf)
{
    laf.setSkin (settings().getIntValue ("skin", 0));
    content.skinBox.setSelectedId (laf.getSkin() + 1, juce::dontSendNotification);
    setLookAndFeel (&laf);
    tips.setLookAndFeel (&laf);
    content.onSkin = [this] (int s) { setSkin (s); };
    addAndMakeVisible (content);
    content.setBounds (0, 0, TunaContent::W, TunaContent::H);

    const double sc = juce::jlimit (0.75, 2.0, settings().getDoubleValue ("scale", 1.0));
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) TunaContent::W / TunaContent::H);
        c->setSizeLimits ((int) (TunaContent::W * 0.75), (int) (TunaContent::H * 0.75), TunaContent::W * 2, TunaContent::H * 2);
    }
    setSize ((int) (TunaContent::W * sc), (int) (TunaContent::H * sc));
    startTimerHz (40);
}

TunaEditor::~TunaEditor()
{
    tips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void TunaEditor::setSkin (int s)
{
    laf.setSkin (s);
    settings().setValue ("skin", laf.getSkin());
    settings().saveIfNeeded();
    content.skinBox.setSelectedId (laf.getSkin() + 1, juce::dontSendNotification);
    sendLookAndFeelChange();
    content.repaint();
    content.getAdvanced().repaint();
}

void TunaEditor::resized()
{
    const float s = (float) getWidth() / (float) TunaContent::W;
    content.setTransform (juce::AffineTransform::scale (s));
    if (std::abs (s - 1.0f) > 0.001f || settings().containsKey ("scale"))
    {
        settings().setValue ("scale", (double) s);
        settings().saveIfNeeded();
    }
}

juce::AudioProcessorEditor* TunaProcessor::createEditor() { return new TunaEditor (*this); }
