#include "PluginEditor.h"

using namespace juce;

VerbEditor::VerbEditor (VerbProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    setSize (800, 500);

    auto pct = [] (double v) { return String (roundToInt (v * 100.0)) + "%"; };
    auto one = [] (double v) { return String (v, 1); };

    // fila 1
    addKnob (0, "preDelay",  "PRE-DELAY", [] (double v) { return String (roundToInt (v)) + " ms"; });
    addKnob (1, "size",      "SIZE",      one);
    addKnob (2, "decay",     "DECAY",     [] (double v) { return String (v, 1) + " s"; });
    addKnob (3, "diffusion", "DIFFUSION", one);
    addKnob (4, "damp",      "DAMPING",   one);
    addKnob (5, "lowCut",    "LOW CUT",   [] (double v) { return String (roundToInt (v)) + " Hz"; });
    addKnob (6, "highCut",   "HIGH CUT",  [] (double v) { return String (v / 1000.0, 1) + " kHz"; });
    addKnob (7, "width",     "WIDTH",     pct);
    // fila 2
    addKnob (8,  "mod",      "MOD",       one);
    addKnob (9,  "drive",    "DRIVE",     pct);
    addKnob (10, "mix",      "MIX",       pct);
    addKnob (11, "output",   "OUTPUT",    [] (double v) { return String (v, 1) + " dB"; });

    startTimerHz (30);
}

VerbEditor::~VerbEditor()
{
    setLookAndFeel (nullptr);
}

void VerbEditor::addKnob (int i, const String& id, const String& name, std::function<String (double)> fmt)
{
    auto& k = knobs[(size_t) i];

    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, true, 80, 16);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.setColour (Slider::textBoxTextColourId, vel::text);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.slider.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);

    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    k.slider.textFromValueFunction = std::move (fmt);
    k.slider.updateText();

    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setColour (Label::textColourId, vel::text);
    k.label.setInterceptsMouseClicks (false, false);

    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void VerbEditor::resized()
{
    for (int i = 0; i < 12; ++i)
    {
        const int row = i < 8 ? 0 : 1;
        const int col = i < 8 ? i : i - 4;
        const int x   = 24 + col * 94;
        const int y0  = row == 0 ? 232 : 366;

        knobs[(size_t) i].label.setBounds (x, y0, 94, 14);
        knobs[(size_t) i].slider.setBounds (x, y0 + 14, 94, 92);
    }
}

void VerbEditor::timerCallback()
{
    const float p = proc.wetPeak.load();
    level = jmax (jmin (p, 1.f), level * 0.9f);
    repaint (satCard.toNearestInt());
    repaint (decayCard.toNearestInt());
}

// ------------------------------------------------------------------ dibujo

void VerbEditor::drawInset (Graphics& g, Rectangle<float> r, float radius) const
{
    g.setColour (vel::well);
    g.fillRoundedRectangle (r, radius);

    g.setGradientFill (ColourGradient (vel::shadowDark, r.getX(), r.getY(),
                                       vel::shadowLight, r.getRight(), r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (1.f), radius, 2.f);
}

// Curva de caída: cuánto tarda en apagarse la cola en graves, medios y agudos.
void VerbEditor::drawDecay (Graphics& g, Rectangle<float> r) const
{
    const auto p = proc.readVerb();
    const float T = p.decay;
    const float scale = 0.4f + 0.16f * p.size;
    const float loopsPerSec = 44100.f / (VerbCore::meanBaseSamples44k() * scale);
    const float fc = 16000.f * std::pow (1500.f / 16000.f, p.damp / 10.f);
    const float a  = std::exp (-6.2831853f * jmin (fc, 19800.f) / 44100.f);

    auto rt60 = [&] (float f)
    {
        const float w = 6.2831853f * f / 44100.f;
        const float h2 = ((1.f - a) * (1.f - a)) / (1.f - 2.f * a * std::cos (w) + a * a);
        const float lossDb = -10.f * std::log10 (jmax (h2, 1.0e-6f));
        return 60.f / (60.f / T + loopsPerSec * lossDb);
    };

    const float tLow = rt60 (100.f), tMid = rt60 (1000.f), tHigh = rt60 (8000.f);
    const float pre  = p.preMs * 0.001f;
    const float tMax = pre + tLow * 1.12f;

    auto plot = r.withTrimmedTop (4.f).withTrimmedBottom (18.f).withTrimmedLeft (30.f);
    auto xOf = [&] (float t) { return plot.getX() + plot.getWidth() * (t / tMax); };
    auto yOf = [&] (float db) { return plot.getY() + plot.getHeight() * (-db / 60.f); };

    g.setFont (Font (FontOptions (10.f)));
    for (float db : { 0.f, -20.f, -40.f, -60.f })
    {
        g.setColour (Colour (db == 0.f ? 0x33000000 : 0x18000000));
        g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
        g.setColour (vel::text.withAlpha (0.8f));
        g.drawText (String ((int) db), Rectangle<float> (r.getX(), yOf (db) - 6.f, 26.f, 12.f), Justification::right);
    }

    g.setColour (vel::text.withAlpha (0.8f));
    g.drawText ("0", Rectangle<float> (plot.getX() - 10.f, r.getBottom() - 14.f, 20.f, 12.f), Justification::centred);
    g.drawText (String (tMax, 1) + " s", Rectangle<float> (plot.getRight() - 40.f, r.getBottom() - 14.f, 40.f, 12.f), Justification::right);

    // marca del pre-delay
    if (pre > 0.f)
    {
        g.setColour (Colour (0x22000000));
        g.drawVerticalLine ((int) xOf (pre), plot.getY(), plot.getBottom());
    }

    auto line = [&] (float rt, Colour c, float w)
    {
        Path ln;
        ln.startNewSubPath (xOf (pre), yOf (0.f));
        ln.lineTo (xOf (pre + rt), yOf (-60.f));
        g.setColour (c);
        g.strokePath (ln, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
        return ln;
    };

    // relleno suave bajo la caída de graves
    Path fill;
    fill.startNewSubPath (xOf (pre), yOf (0.f));
    fill.lineTo (xOf (pre + tLow), yOf (-60.f));
    fill.lineTo (xOf (pre), yOf (-60.f));
    fill.closeSubPath();
    g.setColour (vel::warm.withAlpha (0.12f));
    g.fillPath (fill);

    line (tHigh, vel::warm, 1.8f);
    line (tMid,  vel::accent.withAlpha (0.55f), 1.6f);
    line (tLow,  vel::accent, 1.8f);

    // leyenda
    auto lg = Rectangle<float> (plot.getRight() - 120.f, plot.getY() + 4.f, 116.f, 13.f);
    auto legend = [&] (const String& s, float t, Colour c)
    {
        g.setColour (c);
        g.fillEllipse (lg.getX(), lg.getCentreY() - 3.f, 6.f, 6.f);
        g.setColour (vel::text);
        g.drawText (s + "  " + String (t, 1) + " s", lg.withTrimmedLeft (12.f), Justification::left);
        lg.translate (0.f, 13.f);
    };
    legend ("LOW",  tLow,  vel::accent);
    legend ("MID",  tMid,  vel::accent.withAlpha (0.55f));
    legend ("HIGH", tHigh, vel::warm);
}

// Curva de transferencia de la saturación de la cola, con un punto vivo.
void VerbEditor::drawSat (Graphics& g, Rectangle<float> r) const
{
    const float side = jmin (r.getWidth(), r.getHeight() - 14.f);
    auto sq = Rectangle<float> (side, side).withCentre (r.getCentre().translated (0.f, -6.f));

    Shaper sh;
    sh.set (proc.apvts.getRawParameterValue ("drive")->load());

    auto px = [&] (float x) { return sq.getX() + x * sq.getWidth(); };
    auto py = [&] (float y) { return sq.getBottom() - jlimit (0.f, 1.f, y) * sq.getHeight(); };

    g.setColour (Colour (0x22000000));
    g.drawRect (sq, 1.f);
    const float dashes[] = { 3.f, 3.f };
    g.drawDashedLine (Line<float> (px (0), py (0), px (1), py (1)), dashes, 2, 1.f);

    Path curve;
    for (int i = 0; i <= 100; ++i)
    {
        const float x = (float) i / 100.f;
        const float y = sh (x);
        if (i == 0) curve.startNewSubPath (px (x), py (y)); else curve.lineTo (px (x), py (y));
    }
    g.setColour (vel::accent);
    g.strokePath (curve, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

    const float lx = px (level), ly = py (sh (level));
    g.setColour (vel::warm.withAlpha (0.35f));
    g.drawVerticalLine ((int) lx, ly, sq.getBottom());
    g.setColour (vel::warm);
    g.fillEllipse (lx - 4.f, ly - 4.f, 8.f, 8.f);

    g.setColour (vel::text.withAlpha (0.8f));
    g.setFont (Font (FontOptions (10.f)));
    g.drawText ("IN", Rectangle<float> (sq.getX(), r.getBottom() - 12, sq.getWidth(), 12), Justification::centred);
    g.drawText ("OUT", Rectangle<float> (r.getX() - 4.f, sq.getY() - 2.f, 30.f, 12), Justification::left);
}

void VerbEditor::paint (Graphics& g)
{
    g.fillAll (vel::bg);

    drawInset (g, decayCard);
    drawInset (g, satCard);
    drawDecay (g, decayCard.reduced (12.f));
    drawSat (g, satCard.reduced (14.f));

    auto caption = [&] (const String& t, int col0, int cols, int y)
    {
        g.setColour (vel::text.withAlpha (0.65f));
        g.setFont (Font (FontOptions (10.f)));
        g.drawText (t, 24 + col0 * 94, y, cols * 94, 14, Justification::centred);
    };

    caption ("SPACE",     0, 4, 212);
    caption ("TONE",      4, 3, 212);
    caption ("STEREO",    7, 1, 212);
    caption ("CHARACTER", 4, 2, 346);
    caption ("MASTER",    6, 2, 346);

    g.setColour (vel::text.withAlpha (0.55f));
    g.setFont (Font (FontOptions (34.f)));
    g.drawText ("velvet", 24, 384, 300, 40, Justification::left);
    g.setFont (Font (FontOptions (11.f)));
    g.drawText ("reverb  /  warm analog room", 26, 424, 300, 16, Justification::left);
}
