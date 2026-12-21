#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace reloaded::app
{
namespace reloadedChromeLook
{
inline juce::Colour base() { return juce::Colour (0xff101722); }
inline juce::Colour panel() { return juce::Colour (0xff1a2431); }
inline juce::Colour line() { return juce::Colour (0xff394858); }
inline juce::Colour text() { return juce::Colour (0xffe9edf2); }
inline juce::Colour muted() { return juce::Colour (0xff9caab9); }
inline juce::Colour accent() { return juce::Colour (0xffe7cc9f); }
}

namespace reloadedLook
{
inline juce::Colour base() { return juce::Colour (0xffc8d1ec); }
inline juce::Colour panel() { return juce::Colour (0xffe5e7f0); }
inline juce::Colour line() { return juce::Colour (0xff737f9c); }
inline juce::Colour text() { return juce::Colour (0xff1c2946); }
inline juce::Colour muted() { return juce::Colour (0xff4f5d78); }
inline juce::Colour accent() { return juce::Colour (0xff794732); }

inline void panelFrame (juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& title)
{
    g.setColour (panel());
    g.fillRoundedRectangle (bounds, 8.f);
    g.setColour (line());
    g.drawRoundedRectangle (bounds.reduced (.5f), 8.f, 1.f);
    g.setColour (accent());
    g.fillRect (bounds.getX() + 15.f, bounds.getY() + 14.f, 3.f, 12.f);
    g.setFont (juce::FontOptions (12.f).withStyle ("Bold"));
    g.setColour (text());
    g.drawText (title, bounds.reduced (25.f, 0.f).withY (bounds.getY() + 9.f).withHeight (22.f),
                juce::Justification::centredLeft, false);
}

inline void knob (juce::Graphics& g, juce::Rectangle<float> box, double value, bool over)
{
    const auto diameter = (juce::jmin (box.getWidth(), box.getHeight()) - 6.f) * .86f;
    const auto dial = juce::Rectangle<float> (diameter, diameter).withCentre (box.getCentre());
    const auto radius = diameter * .5f;
    const auto angle = float (-2.35 + 4.7 * juce::jlimit (0., 1., value));
    juce::Path scale;
    scale.addCentredArc (dial.getCentreX(), dial.getCentreY(), radius + 2.f, radius + 2.f, 0.f, -2.35f, 2.35f, true);
    g.setColour (line());
    g.strokePath (scale, juce::PathStrokeType (2.f));
    juce::Path amount;
    amount.addCentredArc (dial.getCentreX(), dial.getCentreY(), radius + 2.f, radius + 2.f, 0.f, -2.35f, angle, true);
    g.setColour (accent().withAlpha (over ? 1.f : .8f));
    g.strokePath (amount, juce::PathStrokeType (2.f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff506071), dial.getTopLeft(),
                                           juce::Colour (0xff202b37), dial.getBottomRight(), false));
    g.fillEllipse (dial.reduced (3.f));
    g.setColour (juce::Colour (0xff778492).withAlpha (over ? .9f : .55f));
    g.drawEllipse (dial.reduced (3.5f), 1.f);
    const auto centre = dial.getCentre();
    const auto tip = centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * (radius * .64f);
    const auto inner = centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * (radius * .2f);
    g.setColour (accent());
    g.drawLine ({ inner, tip }, 2.4f);
}
}
}
