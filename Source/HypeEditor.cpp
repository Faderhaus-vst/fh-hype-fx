#include "HypeEditor.h"
#include <numeric>

using namespace juce;

namespace sui
{
//==============================================================================
// Farben

Colour accentFor (int page)
{
    static const uint32 c[] { 0xffff4f9a,    // Riser: Pink
                              0xff22c7f0,    // Stutter: Cyan
                              0xffffa62b,    // Tape: Bernstein
                              0xff9b7bff,    // Reverse: Violett
                              0xff22d39a,    // Throw: Minze
                              0xffb5f23a,    // Glitch: Limette
                              0xffff6236 };  // Impact: Orange-Rot
    return Colour (c[jlimit (0, 6, page)]);
}

Pal palette (int page)
{
    Pal p;
    p.dark = ds::isDark();
    p.accent = accentFor (page);
    p.onAccent = Colour (0xff170f1f);
    if (p.dark)
    {
        p.bg = Colour (0xff0f0c15);
        p.header = Colour (0xff15111d);
        p.panel = Colour (0xff1a1523);
        p.panelHi = Colour (0xff251e31);
        p.line = Colour (0xff302840);
        p.text = Colour (0xfff7f2ff);
        p.sub = Colour (0xff9d93b0);
        p.screen = Colour (0xff09070e);
        p.screenLine = Colour (0xff221b2e);
        p.inWave = Colour (0xffd9d0ea);
    }
    else
    {
        p.bg = Colour (0xfffff3e6);
        p.header = Colour (0xfffffaf4);
        p.panel = Colour (0xffffffff);
        p.panelHi = Colour (0xfffbefe3);
        p.line = Colour (0xffead8c6);
        p.text = Colour (0xff23172c);
        p.sub = Colour (0xff7c6c86);
        p.screen = Colour (0xff1d1627);
        p.screenLine = Colour (0xff332942);
        p.inWave = Colour (0xffe4dcf0);
    }
    return p;
}

namespace
{
    FontOptions uiFont (float size, ds::Weight w = ds::Weight::semiBold) { return ds::font (size, w); }

    float textWidth (const String& s, float size, ds::Weight w = ds::Weight::semiBold)
    {
        return GlyphArrangement::getStringWidth (Font (uiFont (size, w)), s);
    }

    /** Akzent als Textfarbe auf hellem Grund (dunkler, damit lesbar). */
    Colour accentInk (const Pal& p) { return p.dark ? p.accent : p.accent.darker (0.55f); }

    void columnPeaks (const hype::Buffer& b, double startSample, double spp, int cols, std::vector<float>& out)
    {
        out.assign ((size_t) jmax (0, cols), 0.0f);
        const int n = b.getNumSamples();
        if (n == 0)
            return;
        for (int x = 0; x < cols; ++x)
        {
            int a = (int) std::floor (startSample + x * spp);
            int e = (int) std::floor (startSample + (x + 1) * spp);
            if (e <= 0 || a >= n)
                continue;
            a = jmax (0, a);
            e = jlimit (a + 1, n, e);
            float pk = 0.0f;
            for (int c = 0; c < b.getNumChannels(); ++c)
                pk = jmax (pk, b.getMagnitude (c, a, e - a));
            out[(size_t) x] = pk;
        }
    }

    Path wavePath (const std::vector<float>& pk, Rectangle<float> area, float gain)
    {
        Path p;
        const float cy = area.getCentreY(), half = area.getHeight() * 0.5f;
        const int cols = (int) pk.size();
        if (cols == 0)
            return p;
        p.startNewSubPath (area.getX(), cy);
        for (int x = 0; x < cols; ++x)
            p.lineTo (area.getX() + (float) x + 0.5f, cy - jmin (1.0f, pk[(size_t) x] * gain) * half - 0.4f);
        for (int x = cols - 1; x >= 0; --x)
            p.lineTo (area.getX() + (float) x + 0.5f, cy + jmin (1.0f, pk[(size_t) x] * gain) * half + 0.4f);
        p.closeSubPath();
        return p;
    }

    /** Faderhaus-Zeichen (fh-kuerzel-20.svg) in einer 20er-Box. */
    Path faderhausMark()
    {
        return Drawable::parseSVGPath (
            "M2.5 8.35C2.5 7.88 2.83 7.3 3.23 7.06L9.38 3.37C9.72 3.17 10.28 3.17 10.62 3.37L16.77 7.06C17.17 7.3 17.5 7.88 17.5 8.35"
            "V14.35C17.5 15.26 16.76 16 15.85 16H4.15C3.24 16 2.5 15.26 2.5 14.35ZM7 10.5C6.45 10.5 6 10.95 6 11.5C6 12.05 6.45 12.5 7 12.5"
            "H13C13.55 12.5 14 12.05 14 11.5C14 10.95 13.55 10.5 13 10.5ZM11 17.25V18.5C11 19.05 10.55 19.5 10 19.5C9.45 19.5 9 19.05 9 18.5"
            "V17.25ZM10 0.5C10.55 0.5 11 0.95 11 1.5V2.02L10.81 1.9C10.37 1.61 9.63 1.61 9.19 1.9L9 2.02V1.5C9 0.95 9.45 0.5 10 0.5Z");
    }

    /** Schriftgröße, bei der der Text in die Breite passt. Verkleinert gleichmäßig statt die Buchstaben
        schmal zu quetschen (gequetschte Glyphen wirken wie eine andere Schrift). */
    float fittingSize (const String& text, float width, float size, ds::Weight w, float minSize)
    {
        while (size > minSize && textWidth (text, size, w) > width)
            size -= 0.5f;
        return size;
    }

    void label (Graphics& g, const String& text, Rectangle<float> r, Colour c, float size = 10.5f,
                Justification j = Justification::centredLeft, ds::Weight w = ds::Weight::bold)
    {
        g.setColour (c);
        g.setFont (uiFont (fittingSize (text, r.getWidth(), size, w, size * 0.7f), w));
        g.drawText (text, r, j, true);
    }

    String upper (const String& key) { return pb::tr (key).toUpperCase(); }

    /** Formsprache aus dem Logo: schräg wie der kursive HYPE-Schriftzug, Ecken 6 px (wie die FX-Plakette). */
    Path slant (Rectangle<float> r, float radius = 6.0f)
    {
        const float s = jmin (r.getHeight() * 0.2f, r.getWidth() * 0.25f);
        Path p;
        p.startNewSubPath (r.getX() + s, r.getY());
        p.lineTo (r.getRight(), r.getY());
        p.lineTo (r.getRight() - s, r.getBottom());
        p.lineTo (r.getX(), r.getBottom());
        p.closeSubPath();
        return p.createPathWithRoundedCorners (jmin (radius, r.getHeight() * 0.35f));
    }
    void fillSlant (Graphics& g, Rectangle<float> r, float radius = 6.0f) { g.fillPath (slant (r, radius)); }
    void strokeSlant (Graphics& g, Rectangle<float> r, float width, float radius = 6.0f) { g.strokePath (slant (r, radius), PathStrokeType (width)); }
}

//==============================================================================
/** Drehregler: dicker Bogen mit Glühen, Wert in der Mitte. */
class HypeLook : public LookAndFeel_V4
{
public:
    explicit HypeLook (const Pal& p) : pal (p) {}

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        const auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.0f);
        const float d = jmin (r.getWidth(), r.getHeight());
        const auto c = r.withSizeKeepingCentre (d, d);
        const float radius = d * 0.5f, thick = 6.0f;
        const float ang = a0 + pos * (a1 - a0);
        const bool active = s.isEnabled();

        // Scheibe
        g.setColour (pal.panelHi);
        g.fillEllipse (c.reduced (thick + 2.0f));
        g.setColour (pal.line);
        g.drawEllipse (c.reduced (thick + 2.0f), 1.0f);

        // Spur
        Path track;
        track.addCentredArc (c.getCentreX(), c.getCentreY(), radius - thick * 0.5f, radius - thick * 0.5f, 0.0f, a0, a1, true);
        g.setColour (pal.line);
        g.strokePath (track, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

        // Wertbogen (bipolar ab der Null)
        float from = a0;
        if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
            from = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
        Path arc;
        arc.addCentredArc (c.getCentreX(), c.getCentreY(), radius - thick * 0.5f, radius - thick * 0.5f, 0.0f,
                           jmin (from, ang), jmax (from, ang), true);
        const auto acc = active ? pal.accent : pal.sub;
        g.setColour (acc.withAlpha (0.25f));
        g.strokePath (arc, PathStrokeType (thick + 6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (acc);
        g.strokePath (arc, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

        // Punkt am Ende
        const Point<float> tip (c.getCentreX() + (radius - thick * 0.5f) * std::sin (ang),
                                c.getCentreY() - (radius - thick * 0.5f) * std::cos (ang));
        g.setColour (pal.dark ? Colours::white : pal.text);
        g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (tip));

        // Wert: Zahl groß, Einheit (ms, Hz, kHz, %, dB ...) klein darunter, nie schmal gequetscht
        const auto text = s.getTextFromValue (s.getValue()).trim();
        const int split = text.lastIndexOfChar (' ');
        const auto number = split > 0 ? text.substring (0, split).trim() : text;
        const auto unit = split > 0 ? text.substring (split + 1).trim() : String();
        const auto inner = c.reduced (thick + 4.0f);
        const float numSize = fittingSize (number, inner.getWidth(), 15.0f, ds::Weight::bold, 10.0f);
        if (unit.isEmpty())
        {
            label (g, number, inner, pal.text, numSize, Justification::centred, ds::Weight::bold);
        }
        else
        {
            const float unitSize = 10.5f, gap = 0.0f;
            const float block = numSize + gap + unitSize + 2.0f;
            auto col = inner.withSizeKeepingCentre (inner.getWidth(), block).translated (0.0f, 1.0f);
            label (g, number, col.removeFromTop (numSize + 1.0f), pal.text, numSize, Justification::centred, ds::Weight::bold);
            col.removeFromTop (gap);
            label (g, unit, col, pal.dark ? pal.sub.brighter (0.25f) : pal.sub, unitSize, Justification::centredTop,
                   ds::Weight::bold);
        }
    }

    const Pal& pal;
};

//==============================================================================
class KnobCell : public Component
{
public:
    KnobCell (HypeProcessor& p, const String& id, const Pal& pl, HypeLook& look) : pal (pl), labelKey ("lbl." + id)
    {
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (MathConstants<float>::pi * 1.22f, MathConstants<float>::pi * 2.78f, true);
        slider.setMouseDragSensitivity (240);
        slider.setLookAndFeel (&look);
        addAndMakeVisible (slider);
        attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.params, id, slider);
        if (auto* rp = p.params.getParameter (id))
            slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
        pb::setTooltipKey (slider, "tip.knob");
    }

    ~KnobCell() override { slider.setLookAndFeel (nullptr); }

    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (22)); }

    void paint (Graphics& g) override
    {
        label (g, upper (labelKey), getLocalBounds().removeFromBottom (20).toFloat(), pal.sub, 10.0f, Justification::centred);
    }

    static constexpr int width = 84, height = 108;

private:
    const Pal& pal;
    String labelKey;
    Slider slider;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** Segment-Wahl für Auswahl-Parameter (und An/Aus als einzelne Pille). */
class Chips : public Component
{
public:
    Chips (HypeProcessor& p, const String& paramId, const Pal& pl, const String& labelKeyIn = {})
        : pal (pl), labelKey (labelKeyIn.isNotEmpty() ? labelKeyIn : "lbl." + paramId)
    {
        param = p.params.getParameter (paramId);
        jassert (param != nullptr);
        if (auto* choice = dynamic_cast<AudioParameterChoice*> (param))
            keys = choice->choices;
        else
            isToggle = true;
        attachment = std::make_unique<ParameterAttachment> (*param, [this] (float v) { value = roundToInt (v); repaint(); });
        attachment->sendInitialUpdate();
    }

    int preferredWidth() const
    {
        if (isToggle)
            return (int) jmax (textWidth (upper (labelKey), 10.0f, ds::Weight::bold), 76.0f);
        float w = 0.0f;
        for (auto& k : keys)
            w += segWidth (k);
        return (int) jmax (w + 6.0f, textWidth (upper (labelKey), 10.0f, ds::Weight::bold));
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        label (g, upper (labelKey), r.removeFromTop (16.0f), pal.sub, 10.0f);
        r.removeFromTop (4.0f);
        const auto box = r.withHeight (jmin (r.getHeight(), 30.0f));

        if (isToggle)
        {
            const bool on = value != 0;
            g.setColour (on ? pal.accent : pal.panelHi);
            fillSlant (g, box);
            g.setColour (on ? pal.accent : pal.line);
            strokeSlant (g, box.reduced (0.5f), 1.0f);
            const auto knob = Rectangle<float> (box.getHeight() - 8.0f, box.getHeight() - 8.0f)
                                  .withCentre ({ on ? box.getRight() - box.getHeight() * 0.5f : box.getX() + box.getHeight() * 0.5f, box.getCentreY() });
            g.setColour (on ? pal.onAccent : pal.sub);
            fillSlant (g, knob);
            const auto textArea = on ? box.withTrimmedRight (box.getHeight()).withTrimmedLeft (8.0f)
                                     : box.withTrimmedLeft (box.getHeight()).withTrimmedRight (8.0f);
            label (g, pb::tr (on ? "lbl.on" : "lbl.off"), textArea, on ? pal.onAccent : pal.sub, 11.5f, Justification::centred,
                   ds::Weight::extraBold);
            return;
        }

        g.setColour (pal.panelHi);
        fillSlant (g, box);
        g.setColour (pal.line);
        strokeSlant (g, box.reduced (0.5f), 1.0f);

        segs.clear();
        float x = box.getX() + 3.0f;
        const float total = std::accumulate (keys.begin(), keys.end(), 0.0f, [this] (float a, const String& k) { return a + segWidth (k); });
        const float scale = total > 0.0f ? (box.getWidth() - 6.0f) / total : 1.0f;
        for (int i = 0; i < keys.size(); ++i)
        {
            const float w = segWidth (keys[i]) * scale;
            const auto seg = Rectangle<float> (x, box.getY() + 3.0f, w, box.getHeight() - 6.0f);
            segs.push_back (seg);
            const bool sel = i == value;
            if (sel)
            {
                g.setColour (pal.accent.withAlpha (0.3f));
                fillSlant (g, seg.expanded (1.5f));
                g.setColour (pal.accent);
                fillSlant (g, seg);
            }
            label (g, pb::tr (keys[i]), seg, sel ? pal.onAccent : pal.text, 11.5f, Justification::centred,
                   sel ? ds::Weight::extraBold : ds::Weight::semiBold);
            x += w;
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (isToggle)
        {
            attachment->setValueAsCompleteGesture (value != 0 ? 0.0f : 1.0f);
            return;
        }
        for (size_t i = 0; i < segs.size(); ++i)
            if (segs[i].expanded (1.0f, 4.0f).contains (e.position))
                attachment->setValueAsCompleteGesture ((float) i);
    }

private:
    float segWidth (const String& key) const { return textWidth (pb::tr (key), 11.5f, ds::Weight::extraBold) + 14.0f; }

    const Pal& pal;
    String labelKey;
    RangedAudioParameter* param = nullptr;
    StringArray keys;
    bool isToggle = false;
    int value = 0;
    std::vector<Rectangle<float>> segs;
    std::unique_ptr<ParameterAttachment> attachment;
};

//==============================================================================
/** Große Knöpfe mit eigener Zeichnung je Art. */
class BigButton : public Button
{
public:
    enum Kind { grab, rec, play, loop, dice, gear, bypass, tab };

    BigButton (Kind k, const Pal& p, std::function<int()> stateFn = {}) : Button ({}), kind (k), pal (p), state (std::move (stateFn))
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    int page = 0;   // nur Reiter

    void paintButton (Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const int st = state ? state() : 0;
        const float press = down ? 0.97f : 1.0f;
        r = r.withSizeKeepingCentre (r.getWidth() * press, r.getHeight() * press);

        switch (kind)
        {
            case grab:
            {
                g.setColour (pal.accent.withAlpha (over ? 0.45f : 0.3f));
                fillSlant (g, r.expanded (2.0f));
                g.setColour (pal.accent);
                fillSlant (g, r);
                // Symbol: Pfeil in eine Schale
                const auto ic = Rectangle<float> (16.0f, 16.0f).withCentre ({ r.getX() + 22.0f, r.getCentreY() });
                Path p;
                p.startNewSubPath (ic.getCentreX(), ic.getY());
                p.lineTo (ic.getCentreX(), ic.getY() + 10.0f);
                p.startNewSubPath (ic.getCentreX() - 4.5f, ic.getY() + 5.5f);
                p.lineTo (ic.getCentreX(), ic.getY() + 10.0f);
                p.lineTo (ic.getCentreX() + 4.5f, ic.getY() + 5.5f);
                p.startNewSubPath (ic.getX(), ic.getY() + 10.0f);
                p.lineTo (ic.getX(), ic.getBottom());
                p.lineTo (ic.getRight(), ic.getBottom());
                p.lineTo (ic.getRight(), ic.getY() + 10.0f);
                g.setColour (pal.onAccent);
                g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
                label (g, upper ("btn.grab"), r.withTrimmedLeft (36.0f).withTrimmedRight (10.0f), pal.onAccent, 14.0f,
                       Justification::centred, ds::Weight::extraBold);
                break;
            }
            case rec:
            {
                const bool armed = st != 0;
                const float pulse = armed ? 0.6f + 0.4f * std::sin ((float) Time::getMillisecondCounter() * 0.008f) : 0.0f;
                const auto red = Colour (0xffff3b5c);
                g.setColour (armed ? red.withAlpha (0.25f + 0.25f * pulse) : (over ? pal.panelHi.brighter (0.05f) : pal.panelHi));
                fillSlant (g, r);
                g.setColour (armed ? red : pal.line);
                strokeSlant (g, r.reduced (0.75f), 1.5f);
                const auto dot = Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 20.0f, r.getCentreY() });
                g.setColour (red.withAlpha (armed ? 1.0f : 0.85f));
                fillSlant (g, dot);
                label (g, upper ("btn.rec"), r.withTrimmedLeft (30.0f).withTrimmedRight (8.0f), armed ? pal.text : pal.text, 13.0f,
                       Justification::centred, ds::Weight::extraBold);
                break;
            }
            case play:
            {
                const bool playing = st == 1, waiting = st == 2;
                const auto c = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())).reduced (3.0f);
                g.setColour (pal.accent.withAlpha (playing ? 0.45f : (over ? 0.35f : 0.22f)));
                fillSlant (g, c.expanded (3.0f));
                g.setColour (pal.accent);
                fillSlant (g, c);
                if (waiting)
                {
                    const float a = 0.5f + 0.5f * std::sin ((float) Time::getMillisecondCounter() * 0.012f);
                    g.setColour (pal.onAccent.withAlpha (0.35f + 0.5f * a));
                    strokeSlant (g, c.reduced (5.0f), 2.0f);
                }
                g.setColour (pal.onAccent);
                if (playing || waiting)
                    fillSlant (g, Rectangle<float> (c.getWidth() * 0.3f, c.getWidth() * 0.3f).withCentre (c.getCentre()));
                else
                {
                    Path tri;
                    const float s = c.getWidth() * 0.34f;
                    tri.addTriangle (c.getCentreX() - s * 0.38f, c.getCentreY() - s * 0.55f,
                                     c.getCentreX() - s * 0.38f, c.getCentreY() + s * 0.55f,
                                     c.getCentreX() + s * 0.62f, c.getCentreY());
                    g.fillPath (tri, AffineTransform());
                }
                break;
            }
            case loop:
            {
                const bool on = st != 0;
                g.setColour (on ? pal.accent.withAlpha (0.18f) : pal.panelHi);
                fillSlant (g, r);
                g.setColour (on ? pal.accent : pal.line);
                strokeSlant (g, r.reduced (0.75f), 1.5f);
                const auto ic = Rectangle<float> (18.0f, 12.0f).withCentre ({ r.getX() + 22.0f, r.getCentreY() });
                Path p;
                p.addRoundedRectangle (ic, 5.0f);
                g.setColour (on ? accentInk (pal) : pal.sub);
                g.strokePath (p, PathStrokeType (2.0f));
                Path head;
                head.addTriangle (ic.getCentreX() + 1.0f, ic.getY() - 3.5f, ic.getCentreX() + 1.0f, ic.getY() + 3.5f, ic.getCentreX() + 6.0f, ic.getY());
                g.fillPath (head);
                label (g, upper ("lbl.loop"), r.withTrimmedLeft (36.0f).withTrimmedRight (8.0f), on ? accentInk (pal) : pal.sub, 12.5f,
                       Justification::centred, ds::Weight::extraBold);
                break;
            }
            case dice:
            {
                g.setColour (over ? pal.accent.withAlpha (0.22f) : pal.panelHi);
                fillSlant (g, r);
                g.setColour (pal.accent);
                strokeSlant (g, r.reduced (0.75f), 1.5f);
                const auto die = Rectangle<float> (26.0f, 26.0f).withCentre ({ r.getCentreX(), r.getY() + (r.getHeight() - 18.0f) * 0.5f });
                fillSlant (g, die);
                g.setColour (pal.onAccent);
                const float s = 4.5f;
                for (auto pt : { Point<float> (0.3f, 0.3f), Point<float> (0.7f, 0.3f), Point<float> (0.5f, 0.5f),
                                 Point<float> (0.3f, 0.7f), Point<float> (0.7f, 0.7f) })
                    g.fillEllipse (Rectangle<float> (s, s).withCentre ({ die.getX() + die.getWidth() * pt.x, die.getY() + die.getHeight() * pt.y }));
                label (g, upper ("btn.dice"), r.withTop (r.getBottom() - 22.0f).withTrimmedBottom (6.0f), accentInk (pal), 10.5f,
                       Justification::centred, ds::Weight::extraBold);
                break;
            }
            case gear:
            {
                g.setColour (over ? pal.panelHi : pal.panel);
                fillSlant (g, r);
                g.setColour (pal.line);
                strokeSlant (g, r.reduced (0.5f), 1.0f);
                const auto c = r.getCentre();
                Path cog;
                for (int i = 0; i < 8; ++i)
                {
                    const float a = (float) i / 8.0f * MathConstants<float>::twoPi;
                    cog.addRectangle (-1.8f, -8.5f, 3.6f, 4.0f);
                    cog.applyTransform (AffineTransform::rotation (MathConstants<float>::twoPi / 8.0f));
                    juce::ignoreUnused (a);
                }
                cog.addEllipse (-6.0f, -6.0f, 12.0f, 12.0f);
                g.setColour (pal.sub);
                g.fillPath (cog, AffineTransform::translation (c));
                g.setColour (over ? pal.panelHi : pal.panel);
                g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (c));
                break;
            }
            case bypass:
            {
                const bool off = st != 0;   // Bypass an
                const auto c = off ? pal.sub : pal.accent;
                g.setColour (off ? pal.panel : pal.accent.withAlpha (0.16f));
                fillSlant (g, r);
                g.setColour (off ? pal.line : pal.accent);
                strokeSlant (g, r.reduced (0.5f), 1.0f);
                const auto ctr = r.getCentre();
                Path p;
                p.addCentredArc (ctr.x, ctr.y, 7.0f, 7.0f, 0.0f, 0.65f, MathConstants<float>::twoPi - 0.65f, true);
                p.startNewSubPath (ctr.x, ctr.y - 9.0f);
                p.lineTo (ctr.x, ctr.y - 2.0f);
                g.setColour (off ? c : accentInk (pal));
                g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
                break;
            }
            case tab:
            {
                const bool sel = st == page;
                const auto acc = accentFor (page);
                const auto ink = pal.dark ? acc : acc.darker (0.55f);
                if (sel)
                {
                    g.setColour (acc.withAlpha (0.3f));
                    fillSlant (g, r.expanded (2.0f));
                    g.setColour (acc);
                    fillSlant (g, r);
                }
                else if (over)
                {
                    g.setColour (pal.panelHi);
                    fillSlant (g, r);
                }
                g.setColour (sel ? pal.onAccent : acc);
                fillSlant (g, Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getX() + 15.0f, r.getCentreY() }));
                label (g, pb::tr (HypeProcessor::pageKeys()[page]), r.withTrimmedLeft (24.0f).withTrimmedRight (10.0f),
                       sel ? pal.onAccent : (over ? ink : pal.text), 13.5f, Justification::centred,
                       sel ? ds::Weight::extraBold : ds::Weight::bold);
                break;
            }
        }
    }

private:
    Kind kind;
    const Pal& pal;
    std::function<int()> state;
};

//==============================================================================
/** Ziehgriff: Ergebnis als WAV in die DAW ziehen (Klick zeigt die Datei). */
class DragPill : public Component
{
public:
    DragPill (HypeProcessor& p, const Pal& pl) : proc (p), pal (pl)
    {
        setMouseCursor (MouseCursor::DraggingHandCursor);
        pb::setTooltipKey (*this, "tip.drag");
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const auto res = proc.getResult();
        const bool ready = res != nullptr && res->exportAudio.getNumSamples() > 1;
        const bool over = isMouseOver();

        g.setColour (ready ? pal.accent.withAlpha (over ? 0.24f : 0.14f) : pal.panelHi);
        // Fläche und Rahmen haben dieselbe schräge Form (sonst ragt die Fläche aus dem Rahmen)
        const Path border = slant (r.reduced (1.0f), 8.0f);
        g.fillPath (border);
        const float dashes[] { 7.0f, 5.0f };
        Path dashed;
        PathStrokeType (2.0f).createDashedStroke (dashed, border, dashes, 2);
        g.setColour (ready ? pal.accent : pal.line);
        g.fillPath (dashed);

        // Griff-Punkte
        const auto grip = Rectangle<float> (14.0f, 22.0f).withCentre ({ r.getX() + 24.0f, r.getCentreY() });
        g.setColour (ready ? accentInk (pal) : pal.sub);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (grip.getX() + col * 8.0f, grip.getY() + row * 8.0f, 4.5f, 4.5f);

        auto text = r.withTrimmedLeft (44.0f).withTrimmedRight (r.getHeight() * 0.2f + 14.0f);   // Platz für die schräge rechte Kante
        if (! ready)
        {
            label (g, pb::tr ("drag.empty"), text, pal.sub, 12.5f, Justification::centredLeft, ds::Weight::bold);
            return;
        }
        label (g, upper ("drag.title"), text.removeFromTop (text.getHeight() * 0.56f).withTrimmedTop (4.0f), pal.dark ? pal.text : pal.text,
               15.0f, Justification::bottomLeft, ds::Weight::extraBold);
        const double secs = res->exportAudio.getNumSamples() / res->sampleRate;
        const double bars = res->exportAudio.getNumSamples() / (res->sampleRate * 60.0 / res->bpm * jmax (1, proc.getClipTiming().beatsPerBar));
        label (g, pb::tr ("drag.sub", String (bars, 2), String (secs, 1), String (roundToInt (res->bpm))),
               text.withTrimmedBottom (4.0f), pal.sub, 11.0f, Justification::topLeft, ds::Weight::semiBold);
    }

    void mouseEnter (const MouseEvent&) override { repaint(); }
    void mouseExit (const MouseEvent&) override  { repaint(); }
    void mouseDown (const MouseEvent&) override  { dragging = false; }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6)
            return;
        dragging = true;
        const auto file = proc.exportResult();
        if (file.existsAsFile())
            DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (! dragging && e.getDistanceFromDragStart() < 6)
        {
            const auto file = proc.exportResult();
            if (file.existsAsFile())
                file.revealToUser();
        }
        dragging = false;
    }

private:
    HypeProcessor& proc;
    const Pal& pal;
    bool dragging = false;
};

//==============================================================================
/** Quellleiste: Status, Live-Eingang, Einfang-Länge, GRAB, REC. */
class SourceStrip : public Component
{
public:
    SourceStrip (HypeProcessor& p, const Pal& pl)
        : proc (p), pal (pl), bars (p, "capBars", pl, "lbl.capBars"),
          grabBtn (BigButton::grab, pl), recBtn (BigButton::rec, pl, [&p] { return p.getArmState(); })
    {
        addAndMakeVisible (bars);
        addAndMakeVisible (grabBtn);
        addAndMakeVisible (recBtn);
        grabBtn.onClick = [this] { proc.captureLast(); };
        recBtn.onClick = [this] { proc.toggleArm(); };
        pb::setTooltipKey (grabBtn, "tip.grab");
        pb::setTooltipKey (recBtn, "tip.rec");
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        recBtn.setBounds (r.removeFromRight (92).withSizeKeepingCentre (92, 40));
        r.removeFromRight (8);
        grabBtn.setBounds (r.removeFromRight (112).withSizeKeepingCentre (112, 40));
        r.removeFromRight (14);
        bars.setBounds (r.removeFromRight (bars.preferredWidth()).withSizeKeepingCentre (bars.preferredWidth(), 52));
        r.removeFromRight (14);
        info = r.removeFromLeft (220).toFloat();
        r.removeFromLeft (10);
        scope = r.toFloat();
    }

    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (pal.panel);
        g.fillRoundedRectangle (b, 16.0f);
        g.setColour (pal.line);
        g.drawRoundedRectangle (b.reduced (0.5f), 16.0f, 1.0f);

        // Status
        auto i = info;
        label (g, upper ("lbl.source"), i.removeFromTop (22.0f).withTrimmedTop (4.0f), accentInk (pal), 11.0f);
        String status;
        const int arm = proc.getArmState();
        if (arm == 1)
            status = pb::tr ("status.armWait");
        else if (arm == 2)
            status = pb::tr ("status.rec", roundToInt (proc.getArmProgress() * 100.0f));
        else if (proc.hasClip())
        {
            const auto& t = proc.getClipTiming();
            status = pb::tr ("status.clip", String (proc.getClip().getNumSamples() / t.bar(), 1), String (roundToInt (t.bpm)));
        }
        else
            status = pb::tr ("status.empty");
        label (g, status, i.removeFromTop (22.0f), pal.text, 14.0f, Justification::centredLeft, ds::Weight::bold);
        label (g, pb::tr ("status.host", String (roundToInt (proc.getHostBpm())), proc.getHostBeatsPerBar()),
               i.removeFromTop (18.0f), pal.sub, 11.0f, Justification::centredLeft, ds::Weight::semiBold);

        // Live-Eingang: letzte Sekunden als Säulen
        g.setColour (pal.panelHi);
        g.fillRoundedRectangle (scope, 10.0f);
        const int cols = jmax (1, (int) (scope.getWidth() / 3.0f));
        const double secondsShown = 6.0;
        const int blocks = (int) (secondsShown * proc.getProcessingSampleRate() / HypeProcessor::overviewHop);
        proc.getInputOverview (peaks, blocks);
        const auto inner = scope.reduced (8.0f, 8.0f);
        if (! peaks.empty())
        {
            const float per = (float) peaks.size() / (float) cols;
            for (int x = 0; x < cols; ++x)
            {
                const int a = (int) (x * per), e = jmax (a + 1, (int) ((x + 1) * per));
                float pk = 0.0f;
                for (int k = a; k < e && k < (int) peaks.size(); ++k)
                    pk = jmax (pk, peaks[(size_t) k]);
                const float db = Decibels::gainToDecibels (pk, -60.0f);
                const float h = jmax (1.5f, (db + 60.0f) / 60.0f * inner.getHeight());
                const float age = (float) x / (float) cols;
                g.setColour (pal.accent.withAlpha (0.25f + 0.75f * age));
                g.fillRoundedRectangle (inner.getX() + x * (inner.getWidth() / cols), inner.getCentreY() - h * 0.5f,
                                        jmax (1.0f, inner.getWidth() / cols - 1.0f), h, 1.0f);
            }
        }
        label (g, upper ("lbl.live"), scope.reduced (10.0f, 6.0f).removeFromTop (14.0f), pal.sub, 9.5f);
    }

private:
    HypeProcessor& proc;
    const Pal& pal;
    Chips bars;
    BigButton grabBtn, recBtn;
    Rectangle<float> info, scope;
    std::vector<float> peaks;
};

//==============================================================================
/** Große Anzeige: oben der eingefangene Clip (IN), unten das Ergebnis (OUT) mit Glühen. */
class Display : public Component
{
public:
    Display (HypeProcessor& p, const Pal& pl) : proc (p), pal (pl)
    {
        pb::setTooltipKey (*this, "tip.display");
    }

    void invalidate() { cacheKey = {}; repaint(); }

    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const auto res = proc.getResult();
        const int page = proc.getPage();
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();

        const String key = String (res != nullptr ? res->version : -1) + "/" + String (proc.getClipVersion()) + "/"
                         + String (proc.getSelection().start) + "-" + String (proc.getSelection().end) + "/" + String (page) + "/"
                         + String ((int) pal.dark) + "/" + String (getWidth()) + "x" + String (getHeight()) + "@" + String (scale, 2)
                         + pb::i18n::code (pb::i18n::current());
        if (key != cacheKey || cache.isNull())
        {
            cacheKey = key;
            cache = Image (Image::ARGB, jmax (1, roundToInt (b.getWidth() * scale)), jmax (1, roundToInt (b.getHeight() * scale)), true);
            Graphics cg (cache);
            cg.addTransform (AffineTransform::scale (scale));
            paintStatic (cg, res, page);
        }
        g.drawImageTransformed (cache, AffineTransform::scale (1.0f / scale));
        paintOverlay (g, res, page);
        paintPlayhead (g, res, page);
    }

    // IN:  Klick wählt ein Wort, Ziehen zieht eine Auswahl auf. Stutter: den Slice-Kasten ziehen verschiebt ihn
    //      (rastet im Stutter-Raster, mit Alt frei).
    // OUT: Klick spielt ab dort, Ziehen wählt den Bereich zum Vorhören, Doppelklick = wieder alles.
    //      Glitch: einen markierten Glitch auf einen anderen Slice ziehen.
    void mouseDown (const MouseEvent& e) override
    {
        mode = none;
        dragMoved = false;
        const auto res = proc.getResult();
        const int page = proc.getPage();
        if (canSelect() && inLane.contains (e.position))
        {
            dragStart = clipSampleAt (e.position.x);
            if (page == HypeProcessor::stutter && sliceRect().expanded (4.0f, 0.0f).contains (e.position))
            {
                mode = moveSlice;
                grabOffset = dragStart - proc.getSelection().start;
            }
            else
                mode = selectIn;
            return;
        }
        if (res == nullptr || res->audio.getNumSamples() < 2 || ! outLane.contains (e.position))
            return;
        if (page == HypeProcessor::glitch && res->markB > 0)
        {
            const int slot = (int) (resultSampleAt (e.position.x) / res->markB);
            for (int s : res->markers)
                if (s / res->markB == slot)
                {
                    mode = moveGlitch;
                    glitchFrom = glitchTo = slot;
                    return;
                }
        }
        mode = playOut;
        dragStart = resultSampleAt (e.position.x);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (mode == none || e.getDistanceFromDragStart() < 4)
            return;
        dragMoved = true;
        if (mode == selectIn)
        {
            const int a = hype::snapToOnset (proc.getClip(), proc.getClipTiming().sampleRate, dragStart);
            const int s = clipSampleAt (e.position.x);
            proc.setSelection ({ jmin (a, s), jmax (a, s) });
        }
        else if (mode == moveSlice)
        {
            const auto sel = proc.getSelection();
            int start = clipSampleAt (e.position.x) - grabOffset;
            if (! e.mods.isAltDown())
            {
                const double grid = jmax (16.0, hype::rateBeats ((int) proc.param ("stRate")) * proc.getClipTiming().beat());
                start = (int) std::lround (std::round (start / grid) * grid);
            }
            start = jlimit (0, jmax (0, proc.getClip().getNumSamples() - 1), start);
            proc.setSelection ({ start, start + jmax (1, sel.end - sel.start) });
        }
        else if (mode == moveGlitch)
        {
            const auto res = proc.getResult();
            if (res != nullptr && res->markB > 0)
                glitchTo = jlimit (0, jmax (0, res->slices - 1), (int) (resultSampleAt (e.position.x) / res->markB));
        }
        else if (mode == playOut)
        {
            const int s = resultSampleAt (e.position.x);
            proc.setPlayRange (jmin (dragStart, s), jmax (dragStart, s));
        }
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        if (mode == moveGlitch && dragMoved && glitchTo != glitchFrom)
            proc.moveGlitch (glitchFrom, glitchTo);
        else if (mode == selectIn && ! dragMoved)
        {
            // Klick: Wort unter dem Mauszeiger (oder Einsatz in der Nähe + ein Schlag)
            const int s = dragStart;
            bool found = false;
            for (const auto& w : proc.getWords())
                if (s >= w.start - 400 && s < w.end)
                {
                    proc.setSelection (w);
                    found = true;
                    break;
                }
            if (! found)
            {
                const int a = hype::snapToOnset (proc.getClip(), proc.getClipTiming().sampleRate, s);
                proc.setSelection ({ a, a + proc.getClipTiming().samples (1.0) });
            }
        }
        else if (mode == playOut && ! dragMoved)
        {
            // Klick: ab hier vorhören (bis zum Ende bzw. bis zum Ende des gewählten Bereichs, wenn der Klick drin liegt)
            const int to = proc.getPlayTo();
            proc.setPlayRange (dragStart, to >= 0 && dragStart < to ? to : -1);
            proc.setPreviewPlaying (true);
        }
        mode = none;
        repaint();
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (outLane.contains (e.position))
        {
            proc.setPlayRange (0, -1);
            if (proc.getPage() == HypeProcessor::glitch)
                proc.resetGlitchMoves();
            repaint();
        }
    }

private:
    enum Mode { none, selectIn, moveSlice, moveGlitch, playOut };

    int resultSampleAt (float x) const
    {
        const auto res = proc.getResult();
        const int len = res != nullptr ? res->audio.getNumSamples() : 1;
        const double t = (x - outLane.getX()) / jmax (1.0f, outLane.getWidth()) * timeline;
        return jlimit (0, jmax (0, len - 1), (int) t);
    }

    Rectangle<float> sliceRect() const
    {
        const auto sel = proc.getSelection();
        const double rate = hype::rateBeats ((int) proc.param ("stRate")) * proc.getClipTiming().beat();
        return { xAt (inOffset + sel.start), inLane.getY(), jmax (2.0f, (float) (rate / timeline) * outLane.getWidth()), inLane.getHeight() };
    }

    /** Nicht zwischengespeichert: Vorhör-Bereich, gezogener Glitch. */
    void paintOverlay (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page)
    {
        if (res == nullptr || res->audio.getNumSamples() < 2 || outLane.isEmpty())
            return;
        const int len = res->audio.getNumSamples();
        if (proc.hasPlayRange())
        {
            const int from = jlimit (0, len - 1, proc.getPlayFrom());
            const int to = proc.getPlayTo() < 0 ? len : jlimit (from + 1, len, proc.getPlayTo());
            const float x0 = xAt (from), x1 = xAt (to);
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillRect (Rectangle<float> (outLane.getX(), outLane.getY(), x0 - outLane.getX(), outLane.getHeight()));
            g.fillRect (Rectangle<float> (x1, outLane.getY(), outLane.getRight() - x1, outLane.getHeight()));
            g.setColour (Colours::white.withAlpha (0.9f));
            g.fillRect (x0 - 1.0f, outLane.getY(), 2.0f, outLane.getHeight());
            if (proc.getPlayTo() >= 0)
                g.fillRect (x1 - 1.0f, outLane.getY(), 2.0f, outLane.getHeight());
            chip (g, upper ("lbl.preview"), x0 + 6.0f, outLane.getBottom() - 24.0f, Colours::white, pal.onAccent);
        }
        if (page == HypeProcessor::glitch && mode == moveGlitch && dragMoved && res->markB > 0)
        {
            const float a = xAt ((double) glitchFrom * res->markB), b = xAt ((double) glitchTo * res->markB);
            const float w = jmax (2.0f, xAt (res->markB) - xAt (0));
            g.setColour (Colours::white.withAlpha (0.25f));
            g.fillRect (Rectangle<float> (a, outLane.getY(), w, outLane.getHeight()));
            g.setColour (Colours::white);
            g.drawRect (Rectangle<float> (b, outLane.getY(), w, outLane.getHeight()), 2.0f);
        }
    }

    bool canSelect() const { return proc.hasClip() && proc.getPage() != HypeProcessor::impact; }

    int clipSampleAt (float x) const
    {
        const double t = (x - outLane.getX()) / jmax (1.0f, outLane.getWidth()) * timeline;
        return jlimit (0, jmax (0, proc.getClip().getNumSamples() - 1), (int) (t - inOffset));
    }

    float xAt (double sample) const { return outLane.getX() + (float) (sample / timeline) * outLane.getWidth(); }

    void layoutLanes (int page)
    {
        const auto area = getLocalBounds().toFloat().reduced (14.0f, 12.0f);
        if (page == HypeProcessor::impact)
        {
            inLane = {};
            outLane = area;
        }
        else
        {
            inLane = area.withHeight (78.0f);
            outLane = area.withTrimmedTop (90.0f);
        }
    }

    void paintStatic (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page)
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (pal.screen);
        g.fillRoundedRectangle (b, 18.0f);
        g.setGradientFill (ColourGradient (pal.accent.withAlpha (0.10f), b.getCentreX(), b.getBottom(),
                                           pal.accent.withAlpha (0.0f), b.getCentreX(), b.getY() + b.getHeight() * 0.3f, false));
        g.fillRoundedRectangle (b, 18.0f);
        g.setColour (pal.screenLine);
        g.drawRoundedRectangle (b.reduced (0.5f), 18.0f, 1.0f);

        layoutLanes (page);
        const auto& clip = proc.getClip();
        const bool hasOut = res != nullptr && res->audio.getNumSamples() > 1;

        if (! proc.hasClip() && page != HypeProcessor::impact)
        {
            paintEmpty (g, b);
            return;
        }

        inOffset = hasOut ? res->inOffset : 0;
        timeline = jmax (1.0, (double) (hasOut ? res->audio.getNumSamples() : 1), (double) (inOffset + clip.getNumSamples()));
        const double sr = hasOut ? res->sampleRate : proc.getClipTiming().sampleRate;
        const double bpm = hasOut ? res->bpm : proc.getClipTiming().bpm;
        const double beat = sr * 60.0 / bpm;
        const int bpb = jmax (1, page == HypeProcessor::impact ? proc.getHostBeatsPerBar() : proc.getClipTiming().beatsPerBar);

        // Lanes
        for (auto lane : { inLane, outLane })
            if (! lane.isEmpty())
            {
                g.setColour (Colours::white.withAlpha (0.025f));
                g.fillRoundedRectangle (lane, 10.0f);
            }

        // Raster: Schläge fein, Takte deutlich
        const float beatPx = (float) (beat / timeline) * outLane.getWidth();
        for (int k = 0; ; ++k)
        {
            const double s = k * beat;
            if (s > timeline) break;
            const bool bar = k % bpb == 0;
            if (! bar && beatPx < 7.0f) continue;
            const float x = xAt (s);
            g.setColour (Colours::white.withAlpha (bar ? 0.12f : 0.045f));
            for (auto lane : { inLane, outLane })
                if (! lane.isEmpty())
                    g.fillRect (x, lane.getY(), 1.0f, lane.getHeight());
            if (bar)
                label (g, String (k / bpb + 1), { x + 4.0f, outLane.getBottom() - 16.0f, 30.0f, 14.0f }, Colours::white.withAlpha (0.3f), 9.5f);
        }

        // IN
        if (! inLane.isEmpty())
        {
            const float clipPeak = jmax (1.0e-4f, clip.getMagnitude (0, clip.getNumSamples()));
            const int cols = (int) inLane.getWidth();
            columnPeaks (clip, -inOffset * 1.0, timeline / cols, cols, peaks);
            // Auswahl
            if (page == HypeProcessor::stutter || page == HypeProcessor::reverse || page == HypeProcessor::throwFx
                || page == HypeProcessor::glitch || page == HypeProcessor::tape || page == HypeProcessor::riser)
                paintSelection (g, res, page);
            const auto wave = wavePath (peaks, inLane.reduced (0.0f, 8.0f), 0.95f / clipPeak);
            g.setColour (pal.inWave.withAlpha (0.55f));
            g.fillPath (wave);
            // Wort-Anfänge
            g.setColour (Colours::white.withAlpha (0.35f));
            for (const auto& w : proc.getWords())
            {
                const float x = xAt (inOffset + w.start);
                g.fillRect (x - 0.5f, inLane.getBottom() - 7.0f, 1.0f, 5.0f);
            }
            chip (g, upper ("lbl.in"), inLane.getX() + 8.0f, inLane.getY() + 7.0f, Colours::white.withAlpha (0.14f), Colours::white.withAlpha (0.8f));
        }

        // OUT
        if (hasOut)
        {
            paintOutMarkers (g, res, page, beat);
            const auto& a = res->audio;
            const int cols = (int) outLane.getWidth();
            const float outPeak = jmax (1.0e-4f, a.getMagnitude (0, a.getNumSamples()));
            columnPeaks (a, 0.0, timeline / cols, cols, peaks);
            const auto wave = wavePath (peaks, outLane.reduced (0.0f, 10.0f), 0.95f / outPeak);
            DropShadow (pal.accent.withAlpha (0.9f), 18, {}).drawForPath (g, wave);
            g.setGradientFill (ColourGradient (pal.accent.brighter (0.5f), outLane.getCentreX(), outLane.getCentreY(),
                                               pal.accent.darker (0.15f), outLane.getCentreX(), outLane.getY(), true));
            g.fillPath (wave);
            g.setColour (pal.accent.brighter (0.8f).withAlpha (0.9f));
            g.strokePath (wave, PathStrokeType (0.8f));
            paintOutLabels (g, res, page);
        }
        chip (g, upper ("lbl.out"), outLane.getX() + 8.0f, outLane.getY() + 7.0f, pal.accent, pal.onAccent);
    }

    void paintSelection (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page)
    {
        Rectangle<float> r;
        String text;
        if (page == HypeProcessor::stutter)
        {
            const auto sel = proc.getSelection();
            const double rate = hype::rateBeats ((int) proc.param ("stRate")) * proc.getClipTiming().beat();
            r = { xAt (inOffset + sel.start), inLane.getY(), jmax (2.0f, (float) (rate / timeline) * outLane.getWidth()), inLane.getHeight() };
            text = upper ("lbl.slice");
        }
        else if (page == HypeProcessor::throwFx && res != nullptr && res->markA >= 0)
        {
            r = { xAt (res->markA), inLane.getY(), jmax (2.0f, xAt (res->markB) - xAt (res->markA)), inLane.getHeight() };
            text = upper ("lbl.throw");
        }
        else if (page == HypeProcessor::reverse && (int) proc.param ("rvMode") == 1)
        {
            const auto sel = proc.getSelection();
            r = { xAt (inOffset + sel.start), inLane.getY(), jmax (2.0f, xAt (sel.end) - xAt (sel.start)), inLane.getHeight() };
            text = upper ("lbl.selection");
        }
        else
            return;

        g.setColour (pal.accent.withAlpha (0.2f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (pal.accent);
        g.fillRoundedRectangle (r.withWidth (3.0f), 1.5f);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        label (g, text, { r.getX() + 7.0f, r.getBottom() - 18.0f, 120.0f, 14.0f }, pal.accent.brighter (0.3f), 9.5f);
    }

    void paintOutMarkers (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page, double beat)
    {
        juce::ignoreUnused (beat);
        auto band = [&] (double a, double b, float alpha)
        {
            g.setColour (pal.accent.withAlpha (alpha));
            g.fillRect (Rectangle<float> (xAt (a), outLane.getY(), jmax (1.0f, xAt (b) - xAt (a)), outLane.getHeight()));
        };

        switch (page)
        {
            case HypeProcessor::riser:
                if (res->markA >= 0) band (res->markA, res->markB, 0.07f);
                break;
            case HypeProcessor::tape:
                if (res->markA >= 0) band (res->markA, res->markB, 0.08f);
                if (res->markers.size() == 2) band (res->markers[0], res->markers[1], 0.08f);
                break;
            case HypeProcessor::throwFx:
                band (proc.getClip().getNumSamples(), res->audio.getNumSamples(), 0.06f);
                if (res->markA >= 0) band (res->markA, res->markB, 0.1f);
                break;
            case HypeProcessor::glitch:
                for (int s : res->markers)
                    band (s, s + res->markB, 0.13f);
                break;
            case HypeProcessor::reverse:
                if (res->markA >= 0) band (res->markA, res->markB, 0.1f);
                break;
            default:
                break;
        }
    }

    void paintOutLabels (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page)
    {
        if (page == HypeProcessor::riser && res->markB >= 0)
        {
            const float x = xAt (res->markB);
            Path line;
            line.startNewSubPath (x, outLane.getY() + 4.0f);
            line.lineTo (x, outLane.getBottom() - 4.0f);
            Path dashed;
            const float d[] { 4.0f, 4.0f };
            PathStrokeType (1.5f).createDashedStroke (dashed, line, d, 2);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.fillPath (dashed);
            chip (g, upper ("lbl.phrase"), x + 6.0f, outLane.getY() + 7.0f, Colours::white, pal.onAccent);
        }
        if (page == HypeProcessor::stutter)
        {
            int k = 1;
            for (int s : res->markers)
            {
                const float x = xAt (s);
                Path tri;
                tri.addTriangle (x - 5.0f, outLane.getY() + 2.0f, x + 5.0f, outLane.getY() + 2.0f, x, outLane.getY() + 9.0f);
                g.setColour (Colours::white);
                g.fillPath (tri);
                if (res->markers.size() <= 16)
                    label (g, String (k), { x - 10.0f, outLane.getY() + 9.0f, 20.0f, 12.0f }, Colours::white.withAlpha (0.7f), 9.0f,
                           Justification::centred);
                ++k;
            }
        }
    }

    void paintPlayhead (Graphics& g, const std::shared_ptr<const HypeProcessor::Result>& res, int page)
    {
        const int pos = proc.getPreviewPosition();
        if (pos < 0 || res == nullptr || res->audio.getNumSamples() < 2 || timeline <= 1.0)
            return;
        juce::ignoreUnused (page);
        const float x = xAt (pos);
        const auto top = inLane.isEmpty() ? outLane.getY() : inLane.getY();
        g.setColour (Colours::white.withAlpha (0.25f));
        g.fillRect (x - 3.0f, top, 6.0f, outLane.getBottom() - top);
        g.setColour (Colours::white);
        g.fillRect (x - 0.75f, top, 1.5f, outLane.getBottom() - top);
    }

    void paintEmpty (Graphics& g, Rectangle<float> b)
    {
        auto r = b.reduced (28.0f, 22.0f);
        Path border;
        border.addRoundedRectangle (r, 14.0f);
        Path dashed;
        const float d[] { 8.0f, 6.0f };
        PathStrokeType (1.5f).createDashedStroke (dashed, border, d, 2);
        g.setColour (pal.accent.withAlpha (0.5f));
        g.fillPath (dashed);

        // kleine Wellen-Grafik
        const auto c = Point<float> (r.getCentreX(), r.getCentreY() - 34.0f);
        Path w;
        for (int i = 0; i < 9; ++i)
        {
            const float h = 8.0f + 22.0f * std::abs (std::sin ((float) i * 0.9f));
            w.addRoundedRectangle (c.x - 54.0f + i * 12.0f, c.y - h * 0.5f, 6.0f, h, 3.0f);
        }
        DropShadow (pal.accent.withAlpha (0.8f), 14, {}).drawForPath (g, w);
        g.setColour (pal.accent);
        g.fillPath (w);

        label (g, pb::tr ("empty.title"), r.withTrimmedTop (r.getHeight() * 0.5f).removeFromTop (32.0f), Colours::white, 22.0f,
               Justification::centred, ds::Weight::extraBold);
        label (g, pb::tr ("empty.sub"), r.withTrimmedTop (r.getHeight() * 0.5f + 34.0f).removeFromTop (22.0f), Colours::white.withAlpha (0.6f),
               13.0f, Justification::centred, ds::Weight::semiBold);
    }

    static void chip (Graphics& g, const String& text, float x, float y, Colour bg, Colour fg)
    {
        const float w = textWidth (text, 9.5f, ds::Weight::extraBold) + 14.0f;
        const Rectangle<float> r (x, y, w, 17.0f);
        g.setColour (bg);
        fillSlant (g, r);
        label (g, text, r, fg, 9.5f, Justification::centred, ds::Weight::extraBold);
    }

    HypeProcessor& proc;
    const Pal& pal;
    String cacheKey;
    Image cache;
    Rectangle<float> inLane, outLane;
    double timeline = 1.0;
    int inOffset = 0;
    std::vector<float> peaks;
    int dragStart = -1;
    bool dragMoved = false;
    Mode mode = none;
    int grabOffset = 0, glitchFrom = 0, glitchTo = 0;
};

//==============================================================================
/** Gesamte Oberfläche in Grundgröße; der Editor skaliert sie. */
class Root : public Component
{
public:
    explicit Root (HypeProcessor& p)
        : proc (p), pal (palette (p.getPage())), look (pal), source (p, pal), display (p, pal),
          playBtn (BigButton::play, pal, [&p] { return p.isPreviewPlaying() ? (p.isPreviewWaiting() ? 2 : 1) : 0; }),
          loopBtn (BigButton::loop, pal, [&p] { return p.param ("loop") > 0.5f ? 1 : 0; }),
          gearBtn (BigButton::gear, pal),
          bypassBtn (BigButton::bypass, pal, [&p] { return p.param ("bypass") > 0.5f ? 1 : 0; }),
          dragPill (p, pal)
    {
        setSize (HypeEditor::baseW, HypeEditor::baseH);
        setOpaque (true);

        for (int i = 0; i < HypeProcessor::numPages; ++i)
        {
            auto* t = tabs.add (new BigButton (BigButton::tab, pal, [&p] { return p.getPage(); }));
            t->page = i;
            t->onClick = [this, i] { proc.setPage (i); };
            addAndMakeVisible (t);
        }
        addAndMakeVisible (source);
        addAndMakeVisible (display);
        addAndMakeVisible (playBtn);
        addAndMakeVisible (loopBtn);
        addAndMakeVisible (gearBtn);
        addAndMakeVisible (bypassBtn);
        addAndMakeVisible (dragPill);

        playBtn.onClick = [this] { proc.setPreviewPlaying (! proc.isPreviewPlaying()); };
        loopBtn.onClick = [this] { toggleParam ("loop"); };
        bypassBtn.onClick = [this] { toggleParam ("bypass"); };
        gearBtn.onClick = [this] { pb::showLanguageMenu (gearBtn); };
        pb::setTooltipKey (playBtn, "tip.play");
        pb::setTooltipKey (loopBtn, "tip.loop");
        pb::setTooltipKey (gearBtn, "tip.gear");
        pb::setTooltipKey (bypassBtn, "tip.bypass");

        lastPage = proc.getPage();
        buildControls();
        layout();
    }

    void refresh()
    {
        const int page = proc.getPage();
        const bool dark = ds::isDark();
        if (page != lastPage || dark != pal.dark)
        {
            lastPage = page;
            pal = palette (page);
            buildControls();
            layout();
            display.invalidate();
            repaint();
        }
        const auto res = proc.getResult();
        const int version = res != nullptr ? res->version : -1;
        if (version != lastVersion)
        {
            lastVersion = version;
            display.repaint();
            dragPill.repaint();
        }
        const int pos = proc.getPreviewPosition();
        if (pos != lastPos || proc.isPreviewPlaying())
        {
            lastPos = pos;
            display.repaint();
            playBtn.repaint();
        }
        const bool extrasOn = extrasToggleId.isEmpty() || proc.param (extrasToggleId) > 0.5f;
        for (auto* c : xChips) c->setAlpha (extrasOn ? 1.0f : 0.4f);
        for (auto* k : xKnobs) k->setAlpha (extrasOn ? 1.0f : 0.4f);
        source.repaint();
        loopBtn.repaint();
        bypassBtn.repaint();
    }

    void themeChanged()
    {
        pal = palette (proc.getPage());
        display.invalidate();
        repaint();
    }

    void paint (Graphics& g) override
    {
        g.fillAll (pal.bg);

        // Kopf
        auto head = getLocalBounds().toFloat().removeFromTop (60.0f);
        g.setColour (pal.header);
        g.fillRect (head);
        g.setColour (pal.line);
        g.fillRect (head.removeFromBottom (1.0f));

        // Faderhaus-Zeichen in der Kachel (Tinte), Akzent-Zeichen
        const Rectangle<float> badge (20.0f, 12.0f, 36.0f, 36.0f);
        g.setColour (pal.accent.withAlpha (0.25f));
        fillSlant (g, badge.expanded (2.0f));
        g.setColour (pal.dark ? Colour (0xff251d31) : Colour (0xff23172c));
        fillSlant (g, badge);
        auto mark = faderhausMark();
        mark.applyTransform (AffineTransform::scale (24.0f / 20.0f).translated (badge.getCentreX() - 12.0f, badge.getCentreY() - 12.0f));
        g.setColour (pal.accent);
        g.fillPath (mark);

        // Titel: HYPE (schräg, fett) + FX-Plakette
        {
            Graphics::ScopedSaveState s (g);
            g.addTransform (AffineTransform::shear (-0.16f, 0.0f).translated (0.16f * 30.0f, 0.0f));
            g.setColour (pal.text);
            g.setFont (uiFont (27.0f, ds::Weight::extraBold));
            g.drawText ("HYPE", Rectangle<float> (66.0f, 13.0f, 120.0f, 34.0f), Justification::centredLeft);
        }
        const float tw = textWidth ("HYPE", 27.0f, ds::Weight::extraBold);
        const Rectangle<float> fx (68.0f + tw + 4.0f, 19.0f, 30.0f, 22.0f);
        g.setColour (pal.accent);
        fillSlant (g, fx);
        label (g, "FX", fx, pal.onAccent, 12.5f, Justification::centred, ds::Weight::extraBold);

        // Bereichsrahmen Regler + Transport
        for (auto r : { controlsArea, transportArea, extrasArea })
        {
            g.setColour (pal.panel);
            g.fillRoundedRectangle (r, 16.0f);
            g.setColour (pal.line);
            g.drawRoundedRectangle (r.reduced (0.5f), 16.0f, 1.0f);
        }

        // Reiter-Überschrift im Reglerbereich
        label (g, upper (HypeProcessor::pageKeys()[lastPage]), { controlsArea.getX() + 18.0f, controlsArea.getY() + 10.0f, 200.0f, 18.0f },
               accentInk (pal), 12.0f, Justification::centredLeft, ds::Weight::extraBold);
        label (g, pb::tr ("hint." + HypeProcessor::pageKeys()[lastPage].fromFirstOccurrenceOf (".", false, false)),
               { controlsArea.getX() + 18.0f + textWidth (upper (HypeProcessor::pageKeys()[lastPage]), 12.0f, ds::Weight::extraBold) + 12.0f,
                 controlsArea.getY() + 10.0f, controlsArea.getWidth() - 200.0f, 18.0f },
               pal.sub, 11.5f, Justification::centredLeft, ds::Weight::semiBold);

        // Extras: Titel und Hinweis
        label (g, upper ("lbl.extras"), { extrasArea.getX() + 18.0f, extrasArea.getY() + 10.0f, 120.0f, 18.0f },
               accentInk (pal), 12.0f, Justification::centredLeft, ds::Weight::extraBold);
        label (g, pb::tr ("hint.extras"), { extrasArea.getX() + 18.0f, extrasArea.getBottom() - 30.0f, 128.0f, 30.0f },
               pal.sub, 10.0f, Justification::topLeft, ds::Weight::semiBold);

        // Transport: Status
        String status = proc.isHostPlaying() ? pb::tr ("status.synced") : pb::tr ("status.free");
        label (g, status, { transportArea.getX() + 102.0f, transportArea.getY() + 58.0f, transportArea.getWidth() - 112.0f, 30.0f },
               pal.sub, 10.5f, Justification::topLeft, ds::Weight::semiBold);

        if (proc.param ("bypass") > 0.5f)
            label (g, upper ("lbl.bypassed"), { 760.0f, 20.0f, 134.0f, 20.0f }, pal.sub, 11.0f, Justification::centredRight);
    }

private:
    void toggleParam (const String& id)
    {
        if (auto* rp = proc.params.getParameter (id))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getValue() > 0.5f ? 0.0f : 1.0f);
            rp->endChangeGesture();
        }
    }

    struct Spec { StringArray chips, knobs; bool dice = false; String seed; };
    struct Extras { String toggle; StringArray chips, knobs; };

    static Extras extrasFor (int page)
    {
        switch (page)
        {
            case HypeProcessor::riser:   return { "rsFx", { "rsGap" }, { "rsWiden", "rsPump" } };
            case HypeProcessor::stutter: return { "stFx", { "stPan", "stFilt", "stMono" }, { "stPanW", "stFiltEnd", "stRes" } };
            case HypeProcessor::tape:    return { "tpFx", {}, { "tpWobble", "tpNarrow" } };
            case HypeProcessor::reverse: return { "rvFx", {}, { "rvRise", "rvWidth" } };
            case HypeProcessor::throwFx: return { "thFx", { "thPing" }, { "thWidth", "thDirt" } };
            case HypeProcessor::glitch:  return { "glFx", {}, { "glCrush", "glFilter", "glPan" } };
            default:                      return { "imFx", {}, { "imDecay", "imSub", "imWidth" } };
        }
    }

    static Spec specFor (int page)
    {
        switch (page)
        {
            case HypeProcessor::riser:   return { { "rsLen", "rsTremRate", "rsPhrase" },
                                                   { "rsGrab", "rsPre", "rsSize", "rsTone", "rsSweep", "rsPitch", "rsTrem", "rsLevel" } };
            case HypeProcessor::stutter: return { { "stRate", "stMode" }, { "stRepeats", "stRamp", "stPitch", "stGate", "stFade", "stGain", "stDry" } };
            case HypeProcessor::tape:    return { { "tpMode", "tpLen" }, { "tpCurve", "tpDarken", "tpCrunch" } };
            case HypeProcessor::reverse: return { { "rvMode" }, { "rvVerb", "rvSize", "rvFade", "rvMix" } };
            case HypeProcessor::throwFx: return { { "thType", "thTarget", "thTime", "thTail" },
                                                   { "thFeedback", "thSize", "thLowCut", "thHighCut", "thAmount" } };
            case HypeProcessor::glitch:  return { { "glGrid" }, { "glChaos", "glReverse", "glRepeat", "glPitch", "glSeed" }, true, "glSeed" };
            default:                      return { { "imType", "imLen" }, { "imTune", "imChar", "imTone", "imSpace", "imSeed" }, true, "imSeed" };
        }
    }

    void buildControls()
    {
        chips.clear();
        knobs.clear();
        dice.reset();
        xChips.clear();
        xKnobs.clear();
        const auto ex = extrasFor (lastPage);
        extrasToggleId = ex.toggle;
        xToggle = std::make_unique<Chips> (proc, ex.toggle, pal);
        addAndMakeVisible (*xToggle);
        for (auto& id : ex.chips)
            addAndMakeVisible (xChips.add (new Chips (proc, id, pal)));
        for (auto& id : ex.knobs)
            addAndMakeVisible (xKnobs.add (new KnobCell (proc, id, pal, look)));
        const auto spec = specFor (lastPage);
        for (auto& id : spec.chips)
            addAndMakeVisible (chips.add (new Chips (proc, id, pal)));
        for (auto& id : spec.knobs)
            addAndMakeVisible (knobs.add (new KnobCell (proc, id, pal, look)));
        if (spec.dice)
        {
            dice = std::make_unique<BigButton> (BigButton::dice, pal);
            const auto seedId = spec.seed;
            dice->onClick = [this, seedId]
            {
                if (auto* rp = proc.params.getParameter (seedId))
                {
                    rp->beginChangeGesture();
                    rp->setValueNotifyingHost (rp->convertTo0to1 ((float) Random::getSystemRandom().nextInt ({ 1, 1000 })));
                    rp->endChangeGesture();
                }
            };
            pb::setTooltipKey (*dice, "tip.dice");
            addAndMakeVisible (*dice);
        }
        pb::applyLanguage (*this);
    }

    void layout()
    {
        // Kopf: Reiter
        float x = 196.0f;
        for (auto* t : tabs)
        {
            const float w = textWidth (pb::tr (HypeProcessor::pageKeys()[t->page]), 13.5f, ds::Weight::extraBold) + 40.0f;
            t->setBounds (Rectangle<float> (x, 14.0f, w, 32.0f).toNearestInt());
            x += w + 4.0f;
        }
        gearBtn.setBounds (904, 14, 34, 32);
        bypassBtn.setBounds (944, 14, 36, 32);

        source.setBounds (20, 70, 960, 86);
        display.setBounds (20, 166, 960, 270);

        controlsArea = { 20.0f, 448.0f, 730.0f, 176.0f };
        transportArea = { 760.0f, 448.0f, 220.0f, 176.0f };

        // Wahlfelder oben, Regler unten
        float cx = controlsArea.getX() + 18.0f;
        for (auto* c : chips)
        {
            const int w = c->preferredWidth();
            c->setBounds (Rectangle<float> (cx, controlsArea.getY() + 32.0f, (float) w, 50.0f).toNearestInt());
            cx += (float) w + 12.0f;
        }
        const bool hasChips = ! chips.isEmpty();
        const float ky = hasChips ? controlsArea.getY() + 88.0f : controlsArea.getY() + 40.0f;
        const int count = knobs.size() + (dice != nullptr ? 1 : 0);
        const float avail = controlsArea.getWidth() - 24.0f;
        const float kw = jmin ((float) KnobCell::width, avail / (float) jmax (1, count));
        const float kh = hasChips ? controlsArea.getBottom() - ky - 4.0f : (float) KnobCell::height;
        float kx = controlsArea.getX() + 12.0f;
        for (auto* k : knobs)
        {
            k->setBounds (Rectangle<float> (kx, ky, kw, kh).toNearestInt());
            kx += kw;
        }
        if (dice != nullptr)
            dice->setBounds (Rectangle<float> (kx + 6.0f, ky + 4.0f, kw - 12.0f, kh - 14.0f).toNearestInt());

        // Extras: Schalter links, dann Wahlfelder und Regler
        extrasArea = { 20.0f, 634.0f, 960.0f, 112.0f };
        if (xToggle != nullptr)
            xToggle->setBounds (Rectangle<float> (extrasArea.getX() + 18.0f, extrasArea.getY() + 30.0f, 90.0f, 50.0f).toNearestInt());
        float ex = extrasArea.getX() + 160.0f;
        for (auto* c : xChips)
        {
            const int w = c->preferredWidth();
            c->setBounds (Rectangle<float> (ex, extrasArea.getY() + 30.0f, (float) w, 50.0f).toNearestInt());
            ex += (float) w + 14.0f;
        }
        ex += 6.0f;
        for (auto* k : xKnobs)
        {
            k->setBounds (Rectangle<float> (ex, extrasArea.getY() + 16.0f, 78.0f, 88.0f).toNearestInt());
            ex += 78.0f;
        }

        // Transport
        playBtn.setBounds (Rectangle<float> (transportArea.getX() + 16.0f, transportArea.getY() + 14.0f, 76.0f, 76.0f).toNearestInt());
        loopBtn.setBounds (Rectangle<float> (transportArea.getX() + 102.0f, transportArea.getY() + 20.0f, 104.0f, 32.0f).toNearestInt());
        dragPill.setBounds (Rectangle<float> (transportArea.getX() + 12.0f, transportArea.getY() + 100.0f, transportArea.getWidth() - 24.0f, 64.0f).toNearestInt());
    }

    HypeProcessor& proc;
    Pal pal;
    HypeLook look;
    SourceStrip source;
    Display display;
    OwnedArray<BigButton> tabs;
    BigButton playBtn, loopBtn, gearBtn, bypassBtn;
    DragPill dragPill;
    OwnedArray<Chips> chips;
    OwnedArray<KnobCell> knobs;
    std::unique_ptr<BigButton> dice;
    std::unique_ptr<Chips> xToggle;
    OwnedArray<Chips> xChips;
    OwnedArray<KnobCell> xKnobs;
    String extrasToggleId;
    Rectangle<float> controlsArea, transportArea, extrasArea;
    int lastPage = -1, lastVersion = -2, lastPos = -2;

public:
    void relayout() { layout(); repaint(); }
};
}

//==============================================================================
HypeEditor::HypeEditor (HypeProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    // Vorschaubilder: HYPE_SNAPSHOT=<Reiter> lädt einen Demo-Clip und wählt den Reiter
    const auto snap = SystemStats::getEnvironmentVariable ("HYPE_SNAPSHOT", {});
    if (snap.isNotEmpty())
    {
        processor.setPage (snap.getIntValue());
        if (! processor.hasClip() && snap.getIntValue() != HypeProcessor::impact)
            processor.loadDemoClip();
    }
    processor.renderNow();

    setLookAndFeel (&lookAndFeel);
    root = std::make_unique<sui::Root> (processor);
    addAndMakeVisible (*root);

    setResizable (true, true);
    setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);

    ds::Theme::get().addChangeListener (this);
    startTimerHz (30);
}

HypeEditor::~HypeEditor()
{
    stopTimer();
    ds::Theme::get().removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void HypeEditor::paint (Graphics& g)
{
    g.fillAll (sui::palette (processor.getPage()).bg);
}

void HypeEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    root->setTransform (AffineTransform::scale (scale));
    root->setBounds (0, 0, baseW, baseH);
}

bool HypeEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;
    return false;
}

void HypeEditor::filesDropped (const StringArray& files, int, int)
{
    for (auto& f : files)
        if (processor.loadFile (File (f)))
            break;
}

void HypeEditor::timerCallback()
{
    root->refresh();
}

void HypeEditor::changeListenerCallback (ChangeBroadcaster*)
{
    root->themeChanged();
}

void HypeEditor::languageChanged()
{
    pb::applyLanguage (*this);
    root->relayout();
}
