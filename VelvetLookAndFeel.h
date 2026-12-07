#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace vel
{
    const juce::Colour bg          { 0xffe4e2df };
    const juce::Colour well        { 0xffdad8d4 };
    const juce::Colour text        { 0xff8f8b86 };
    const juce::Colour accent      { 0xff6b6963 };
    const juce::Colour warm        { 0xffd19a62 };
    const juce::Colour shadowDark  { 0xffbdb9b4 };
    const juce::Colour shadowLight { 0xfffdfcfb };
}

class VelvetLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VelvetLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, vel::bg);
    }

    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.0f)); }

    // Perilla "hundida": un pozo (sombra arriba-izq, luz abajo-der) con una tapa cóncava adentro.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        auto r = juce::Rectangle<float> (d, d).withCentre (b.getCentre());

        // pozo
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc2bfba), r.getX(), r.getY(),
                                                 juce::Colour (0xfffbfaf8), r.getRight(), r.getBottom(), false));
        g.fillEllipse (r);

        // tapa cóncava (mismo sentido de gradiente que el pozo = se ve hundida)
        auto c = r.reduced (d * 0.12f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd2cfcb), c.getX(), c.getY(),
                                                 juce::Colour (0xffeae8e5), c.getRight(), c.getBottom(), false));
        g.fillEllipse (c);

        // arco de valor dentro del pozo
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float rr    = d * 0.5f - d * 0.06f;
        const float cx    = r.getCentreX(), cy = r.getCentreY();

        juce::Path track, val;
        track.addCentredArc (cx, cy, rr, rr, 0.f, startAngle, endAngle, true);
        val.addCentredArc   (cx, cy, rr, rr, 0.f, startAngle, angle, true);

        const juce::PathStrokeType st (2.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (juce::Colour (0x26000000));
        g.strokePath (track, st);
        g.setColour (vel::warm);
        g.strokePath (val, st);

        // indicador
        const float ir = c.getWidth() * 0.5f;
        const float x1 = cx + std::sin (angle) * ir * 0.45f, y1 = cy - std::cos (angle) * ir * 0.45f;
        const float x2 = cx + std::sin (angle) * ir * 0.85f, y2 = cy - std::cos (angle) * ir * 0.85f;
        g.setColour (vel::accent);
        g.drawLine (x1, y1, x2, y2, 2.2f);
    }
};
