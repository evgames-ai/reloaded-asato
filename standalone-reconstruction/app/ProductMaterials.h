#pragma once
#include "Portuguese.h"
#include "UiTypography.h"

#include "ProductAppearance.h"
#include "ProductAppearanceLayout.h"
#include <cmath>

namespace reloaded::app::materials
{
inline juce::Colour colour (juce::uint32 argb) { return juce::Colour (argb); }
inline juce::Colour lampColour() { return colour (0xff48d6cf); }
inline juce::Colour orange() { return colour (0xffb96019); }

struct Textures
{
    explicit Textures (const juce::File& assetDirectory)
    {
        auto directory = assetDirectory.getChildFile ("reloaded-materials");
       #if defined(RELOADED_MATERIALS_SOURCE_DIR)
        if (! directory.isDirectory()) directory = juce::File (RELOADED_MATERIALS_SOURCE_DIR);
       #endif
        aluminium = juce::ImageFileFormat::loadFrom (directory.getChildFile ("satin-aluminium-v1.png"));
        const auto atlas = juce::ImageFileFormat::loadFrom (directory.getChildFile ("cabinet-materials-v1.png"));
        if (atlas.isValid() && atlas.getWidth() >= 128 && atlas.getHeight() >= 128)
        {
            const auto w = atlas.getWidth() / 2, h = atlas.getHeight() / 2;
            const auto quadrant = [&] (int x, int y)
            {
                return atlas.getClippedImage (juce::Rectangle<int> { x * w, y * h, w, h }.reduced (10));
            };
            leather = quadrant (0, 0);
            linen = quadrant (1, 0);
            walnut = quadrant (0, 1);
            grille = quadrant (1, 1);
        }

        const auto knobImage = juce::ImageFileFormat::loadFrom (directory.getChildFile ("rotary-machined-v1.png"));
        if (knobImage.isValid())
            rotor = knobImage.rescaled (256, 256, juce::Graphics::highResamplingQuality);

        const auto driver = juce::ImageFileFormat::loadFrom (directory.getChildFile ("speaker-cone-v1.png"));
        if (driver.isValid())
            speaker = driver.rescaled (448, 448, juce::Graphics::highResamplingQuality);
        const auto capsule = juce::ImageFileFormat::loadFrom (directory.getChildFile ("cab-microphone-v1.png"));
        if (capsule.isValid())
        {
            // Keep the transparent border tight so position and distance map to the visible capsule.
            const auto trim = capsule.getBounds().reduced (capsule.getWidth() / 4, capsule.getHeight() / 50);
            const auto width = juce::roundToInt (384.f * float (trim.getWidth()) / float (trim.getHeight()));
            microphone = capsule.getClippedImage (trim).rescaled (juce::jmax (1, width), 384,
                                                                  juce::Graphics::highResamplingQuality);
        }
    }

    juce::Image aluminium, leather, linen, walnut, grille, rotor, speaker, microphone;
};

struct Finish
{
    juce::Colour enclosure, face, rim, fabric;
    float faceGlaze;
};

inline Finish finish (int family)
{
    if (family == 0)
        return { colour (0xffb87581), colour (0xfff0cfc6), colour (0xffeed5c5), colour (0xffd5c3a6), .60f };
    if (family == 1)
        return { colour (0xff633323), colour (0xffddc7a6), colour (0xffb89463), colour (0xff473327), .68f };
    return { colour (0xffeee3ca), colour (0xffc9a564), colour (0xffd7b873), colour (0xff232426), .62f };
}

inline int familyFor (const juce::String& section)
{
    if (section.contains ("clean")) return 0;
    if (section.contains ("crunch")) return 1;
    return 2;
}

inline void gradient (juce::Graphics& g, juce::Rectangle<float> r,
                      juce::Colour top, juce::Colour bottom, float radius)
{
    g.setGradientFill (juce::ColourGradient (top, r.getTopLeft(), bottom, r.getBottomLeft(), false));
    g.fillRoundedRectangle (r, radius);
}

inline void dropShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    for (int spread = 12; spread > 0; --spread)
    {
        const float margin = float (spread);
        g.setColour (colour (0xff192332).withAlpha (.015f + .008f * (1.f - margin / 12.f)));
        g.fillRoundedRectangle (r.expanded (margin).translated (2.f, 9.f), radius + margin);
    }
    g.setColour (colour (0xff111821).withAlpha (.24f));
    g.fillRoundedRectangle (r.translated (0.f, 3.f), radius);
}

inline void rim (juce::Graphics& g, juce::Rectangle<float> r, float radius,
                 juce::Colour highlight, juce::Colour recess, float width)
{
    g.setGradientFill (juce::ColourGradient (highlight, r.getTopLeft(), recess,
                                           r.getBottomLeft(), false));
    g.drawRoundedRectangle (r, radius, width);
}

inline void cover (juce::Graphics& g, const juce::Image& image, juce::Rectangle<float> bounds)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (image, bounds, juce::RectanglePlacement (juce::RectanglePlacement::fillDestination));
}

inline void metal (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> r,
                   juce::Colour glaze, float amount, float radius)
{
    gradient (g, r, glaze.brighter (.17f), glaze.darker (.25f), radius);
    juce::Graphics::ScopedSaveState state (g);
    juce::Path mask;
    mask.addRoundedRectangle (r, radius);
    g.reduceClipRegion (mask);
    if (textures.aluminium.isValid())
    {
        // Anchor the band of reflected light near the top of short faceplates.
        const juce::RectanglePlacement placement (juce::RectanglePlacement::fillDestination
                                                  | juce::RectanglePlacement::yTop);
        const auto source = textures.aluminium.getBounds().toFloat();
        if (r.getWidth() / r.getHeight() > 2.4f)
        {
            const auto required = juce::roundToInt (source.getWidth() * r.getHeight() / r.getWidth());
            const int top = juce::jlimit (0, textures.aluminium.getHeight() - required,
                                        270 - required / 3);
            const auto strip = textures.aluminium.getClippedImage ({ 0, top, int (source.getWidth()), required });
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (strip, r, placement);
        }
        else
            cover (g, textures.aluminium, r);
        g.setColour (glaze.withAlpha (amount));
        g.fillRect (r);
    }
    auto shade = juce::ColourGradient (juce::Colours::white.withAlpha (.11f), r.getTopLeft(),
                                      colour (0xff181717).withAlpha (.16f), r.getBottomLeft(), false);
    shade.addColour (.23, juce::Colours::transparentWhite);
    shade.addColour (.74, juce::Colours::transparentBlack);
    g.setGradientFill (shade);
    g.fillRect (r);
}

inline void coveredMaterial (juce::Graphics& g, juce::Rectangle<float> r, const juce::Image& image,
                             juce::Colour glaze, float amount, float radius, float tileWidth)
{
    gradient (g, r, glaze.brighter (.09f), glaze.darker (.26f), radius);
    juce::Graphics::ScopedSaveState state (g);
    juce::Path mask;
    mask.addRoundedRectangle (r, radius);
    g.reduceClipRegion (mask);
    if (image.isValid())
    {
        const auto tileHeight = tileWidth * float (image.getHeight()) / float (image.getWidth());
        const auto scaleX = tileWidth / float (image.getWidth());
        const auto scaleY = tileHeight / float (image.getHeight());
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        // Mirroring the sample makes adjoining edges meet without hard seams.
        for (int row = 0; r.getY() + float (row) * tileHeight < r.getBottom(); ++row)
            for (int column = 0; r.getX() + float (column) * tileWidth < r.getRight(); ++column)
            {
                const bool flipX = (column % 2) != 0, flipY = (row % 2) != 0;
                const auto x = r.getX() + float (column + (flipX ? 1 : 0)) * tileWidth;
                const auto y = r.getY() + float (row + (flipY ? 1 : 0)) * tileHeight;
                g.drawImageTransformed (image, juce::AffineTransform::scale (flipX ? -scaleX : scaleX,
                                                                            flipY ? -scaleY : scaleY)
                                                           .translated (x, y));
            }
        g.setColour (glaze.withAlpha (amount));
        g.fillRect (r);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (.10f), r.getTopLeft(),
                                            juce::Colours::black.withAlpha (.25f), r.getBottomRight(), false));
    g.fillRect (r);
}

inline void screw (juce::Graphics& g, float x, float y, juce::Colour tint)
{
    const juce::Rectangle<float> r (x - 4.5f, y - 4.5f, 9.f, 9.f);
    gradient (g, r.translated (.3f, .8f), colour (0xff322a22).withAlpha (.48f),
              colour (0xff211915).withAlpha (.50f), 4.5f);
    gradient (g, r.reduced (.75f), tint.brighter (.32f), tint.darker (.75f), 4.f);
    g.setColour (juce::Colours::black.withAlpha (.62f));
    g.drawLine (x - 1.85f, y + 1.f, x + 1.85f, y - 1.f, .9f);
    g.setColour (juce::Colours::white.withAlpha (.35f));
    g.drawLine (x - 1.7f, y + 1.8f, x + 1.9f, y - .1f, .55f);
}

inline void chassis (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> r,
                     juce::Colour body, juce::Colour panel, float panelGlaze, bool leather)
{
    dropShadow (g, r, 12.f);
    if (leather)
        coveredMaterial (g, r, textures.leather, body, .39f, 12.f, 295.f);
    else
        metal (g, textures, r, body, .80f, 12.f);
    rim (g, r.reduced (1.3f), 11.f, juce::Colours::white.withAlpha (.61f),
         body.darker (.85f).withAlpha (.9f), 1.3f);
    const auto face = r.reduced (9.f);
    gradient (g, face.expanded (1.45f), body.darker (.75f), body.darker (1.2f), 7.5f);
    metal (g, textures, face, panel, panelGlaze, 6.f);
    rim (g, face.reduced (.7f), 5.7f, juce::Colours::white.withAlpha (.46f),
         colour (0xff151719).withAlpha (.48f), .9f);
    const auto hardware = panel.interpolatedWith (colour (0xffe0cbb0), .30f);
    for (const auto x : { face.getX() + 8.5f, face.getRight() - 8.5f })
        for (const auto y : { face.getY() + 8.5f, face.getBottom() - 8.5f })
            screw (g, x, y, hardware);
}

inline void title (juce::Graphics& g, const juce::String& name, juce::Rectangle<int> bounds,
                   bool light = false, float fontHeight = 13.f)
{
    g.setColour (light ? colour (0xfffbebd9) : colour (0xff252a30));
    g.setFont (faceplateFont (fontHeight + 1.5f).withExtraKerningFactor (.082f));
    g.drawFittedText (name, bounds, juce::Justification::centredLeft, 1, .9f);
}

inline void cloth (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> r, int family)
{
    const auto f = finish (family);
    coveredMaterial (g, r, family == 0 ? textures.linen : textures.grille,
                     f.fabric, family == 2 ? .34f : .13f, 5.f, 305.f);
    rim (g, r.reduced (.5f), 5.f, colour (0xff332319).withAlpha (.48f),
         colour (0xfff0d5a6).withAlpha (.31f), 1.f);
}

inline void wood (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> r, int tint)
{
    const juce::Colour tones[] { colour (0xff4e3b36), colour (0xff42281e), colour (0xffa06342),
                                 colour (0xff665748) };
    const auto choice = juce::jlimit (0, 3, tint);
    auto veneer = textures.walnut;
    if (veneer.isValid())
    {
        const auto dimensions = veneer.getBounds();
        veneer = veneer.getClippedImage (dimensions.withY (choice * dimensions.getHeight() / 10)
                                                   .withHeight (dimensions.getHeight() * 7 / 10));
    }
    coveredMaterial (g, r, veneer, tones[choice], .45f, 3.f, 238.f);
    rim (g, r.reduced (.55f), 3.f, colour (0xff1d1610).withAlpha (.62f),
         colour (0xffeed9b7).withAlpha (.43f), 1.f);
}

inline void badge (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> r, juce::Colour trim)
{
    dropShadow (g, r, 4.f);
    metal (g, textures, r, trim.interpolatedWith (colour (0xffeddec6), .6f), .63f, 4.f);
    rim (g, r.reduced (1.f), 3.f, juce::Colours::white.withAlpha (.86f),
         trim.darker (.8f), 1.1f);
    for (const auto x : { r.getX() + 10.f, r.getRight() - 10.f })
        screw (g, x, r.getCentreY(), trim);
    g.setColour (colour (0xff282823));
    g.setFont (faceplateFont (16.5f).withExtraKerningFactor (.065f));
    g.drawFittedText ("RELOADED", r.reduced (18.f, 5.f).toNearestInt(),
                      juce::Justification::centred, 1, .9f);
}

inline void lamp (juce::Graphics& g, juce::Rectangle<float> box, float amount)
{
    const auto on = juce::jlimit (0.f, 1.f, amount);
    const auto bulb = box.reduced (1.f);
    g.setColour (colour (0xff223236));
    g.fillEllipse (box);
    g.setColour (colour (0xff154448));
    g.fillEllipse (bulb);
    if (on > 0.f)
    {
        g.setColour (lampColour().withAlpha (on * .15f));
        g.fillEllipse (box.expanded (1.5f));
        g.setGradientFill (juce::ColourGradient (colour (0xffd8fffc).withAlpha (on), bulb.getTopLeft(),
                                               lampColour().darker (.1f).withAlpha (on),
                                               bulb.getBottomRight(), false));
        g.fillEllipse (bulb.reduced (.6f));
    }
}

inline void knob (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> box,
                  double value, bool hovered, int style)
{
    const auto size = juce::jmin (box.getWidth(), box.getHeight()) * .76f;
    if (size <= 0.f) return;
    const auto dial = juce::Rectangle<float> (size, size).withCentre (box.getCentre());
    const auto centre = dial.getCentre();
    const auto radius = size * .5f;
    const auto level = juce::jlimit (0., 1., value);
    const auto angle = float (-2.35 + 4.7 * level);
    if (style == 0)
    {
        const auto orbit = radius + 3.4f;
        const auto stroke = juce::PathStrokeType (2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, orbit, orbit, 0.f, -2.35f, 2.35f, true);
        g.setColour (reloadedLook::line().withAlpha (.35f));
        g.strokePath (track, stroke);
        if (level > .001)
        {
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, orbit, orbit, 0.f, -2.35f, angle, true);
            g.setColour (reloadedLook::text().withAlpha (.78f));
            g.strokePath (arc, stroke);
        }
        g.setColour (reloadedLook::text().withAlpha (.11f));
        g.fillEllipse (dial.translated (0.f, 1.5f));
        g.setGradientFill (juce::ColourGradient (colour (hovered ? 0xfff6f8fe : 0xffeef2fe), dial.getTopLeft(),
                                                colour (0xffd5def1), dial.getBottomRight(), false));
        g.fillEllipse (dial);
        g.setColour (reloadedLook::line().withAlpha (.24f));
        g.drawEllipse (dial.reduced (.5f), 1.f);
        const juce::Point<float> direction (std::sin (angle), -std::cos (angle));
        g.setColour (reloadedLook::text());
        g.drawLine ({ centre + direction * (radius * .22f), centre + direction * (radius * .83f) }, 1.65f);
        return;
    }
    g.setColour ((style == 3 ? colour (0xffeee6d8) : colour (0xff302d2c)).withAlpha (.63f));
    const float tickLength = juce::jmin (6.f, box.getWidth() * .11f);
    for (int i = 0; i <= 20; ++i)
    {
        const float a = -2.35f + 4.7f * float (i) / 20.f;
        const juce::Point<float> unit (std::sin (a), -std::cos (a));
        const auto end = radius + tickLength * (i % 5 == 0 ? 1.f : .73f);
        g.drawLine ({ centre + unit * (radius + 2.f), centre + unit * end }, i % 5 == 0 ? 1.f : .65f);
    }

    g.setColour (juce::Colours::black.withAlpha (.20f));
    g.fillEllipse (dial.expanded (1.2f).translated (.7f, 2.3f));
    g.setColour (juce::Colours::black.withAlpha (.34f));
    g.fillEllipse (dial.translated (.3f, 1.1f));
    if (textures.rotor.isValid())
    {
        g.setOpacity (1.f);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (textures.rotor, dial.expanded (size * .041f));
    }
    else
        gradient (g, dial, colour (0xff6c6458), colour (0xff131617), radius);

    if (style == 1 || style == 4)
    {
        const auto top = style == 1 ? colour (0xff97b6a6) : colour (0xffe8a254);
        const auto bottom = style == 1 ? colour (0xff416760) : colour (0xff924822);
        const auto inset = dial.reduced (size * .14f);
        constexpr auto opacity = .68f;
        g.setGradientFill (juce::ColourGradient (top.withAlpha (opacity), inset.getTopLeft(),
                                                bottom.withAlpha (opacity - .10f), inset.getBottomRight(), false));
        g.fillEllipse (inset);
    }

    const juce::Point<float> unit (std::sin (angle), -std::cos (angle));
    const juce::Line<float> index (centre + unit * (radius * .31f), centre + unit * (radius * .76f));
    g.setColour (juce::Colours::black.withAlpha (.53f));
    g.drawLine (juce::Line<float> (index.getStart().translated (.35f, .5f), index.getEnd().translated (.35f, .5f)), 2.45f);
    g.setColour (style == 4 ? colour (0xff231f1e) : colour (0xfff6e9d2));
    g.drawLine (index, 2.f);
    if (hovered)
    {
        g.setColour (colour (0xffc58459).withAlpha (.87f));
        g.drawEllipse (dial.expanded (1.1f), 1.1f);
    }
}

inline void stomp (juce::Graphics& g, const Textures& textures, juce::Rectangle<float> b, bool on)
{
    const auto centre = b.getCentre().translated (0.f, -5.f);
    const float radius = juce::jmin (b.getWidth(), b.getHeight()) * .22f;
    juce::Path nut;
    for (int i = 0; i < 6; ++i)
    {
        const auto a = float (i * juce::MathConstants<double>::twoPi / 6.);
        const auto point = centre + juce::Point<float> (std::cos (a), std::sin (a)) * (radius + 5.f);
        if (i == 0) nut.startNewSubPath (point); else nut.lineTo (point);
    }
    nut.closeSubPath();
    g.setColour (colour (0xff18120f).withAlpha (.53f));
    g.fillPath (nut, juce::AffineTransform::translation (.9f, 2.1f));
    g.setGradientFill (juce::ColourGradient (colour (0xffe8cf9c), b.getTopLeft(),
                                            colour (0xff65503c), b.getBottomRight(), false));
    g.fillPath (nut);
    const auto washer = juce::Rectangle<float> (radius * 2.f, radius * 2.f).withCentre (centre);
    metal (g, textures, washer, colour (0xffb89864), .60f, radius);
    g.setColour (colour (0xff3f3128));
    g.drawEllipse (washer.reduced (.4f), 1.f);
    const auto cap = washer.reduced (radius * .235f);
    metal (g, textures, cap, colour (0xff577975), .81f, radius);
    g.setColour (colour (0xfff4e1bc).withAlpha (.65f));
    g.drawEllipse (cap, .85f);
    g.setColour (colour (0xfff2e5ce));
    g.setFont (faceplateFont (10.5f));
    g.drawText (on ? uiText ("ON", "ATIVADO") : uiText ("OFF", "DESLIGADO"), b.withY (b.getBottom() - 20.f).withHeight (16.f),
                juce::Justification::centred, false);
}

inline void ampHandle (juce::Graphics& g, juce::Colour body, juce::Colour rimColour)
{
    juce::Path arch;
    arch.startNewSubPath (448.f, 245.f);
    arch.cubicTo (465.f, 209.f, 559.f, 209.f, 576.f, 245.f);
    const auto stroke = [] (float width)
    {
        return juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    };
    g.setColour (colour (0xff1c2029).withAlpha (.19f));
    g.strokePath (arch, stroke (10.f), juce::AffineTransform::translation (1.3f, 3.f));
    g.setColour (body.darker (.99f));
    g.strokePath (arch, stroke (8.f));
    g.setColour (body.brighter (.22f).withAlpha (.76f));
    g.strokePath (arch, stroke (2.25f), juce::AffineTransform::translation (0.f, -2.f));
    for (const auto x : { 446.f, 578.f })
    {
        gradient (g, { x - 11.f, 237.f, 22.f, 9.f }, rimColour.brighter (.52f),
                  rimColour.darker (.48f), 3.3f);
        screw (g, x, 241.f, rimColour);
    }
}

inline void ampSurface (juce::Graphics& g, const Textures& textures, int family)
{
    const auto f = finish (family);
    ampHandle (g, f.enclosure, f.rim);
    const juce::Rectangle<float> caseBounds (26.f, 244.f, 972.f, 438.f);
    dropShadow (g, caseBounds, 15.f);
    if (family == 1)
        coveredMaterial (g, caseBounds, textures.leather, f.enclosure, .49f, 15.f, 193.f);
    else
        metal (g, textures, caseBounds, f.enclosure, .77f, 15.f);
    rim (g, caseBounds.reduced (1.6f), 13.f, f.rim.brighter (.55f).withAlpha (.79f),
         f.enclosure.darker (.8f), 2.f);
    rim (g, caseBounds.reduced (7.f), 10.f, colour (0xff62412a).withAlpha (.38f),
         f.rim.withAlpha (.56f), .85f);

    const juce::Rectangle<float> face (58.f, 288.f, 908.f, 185.f);
    gradient (g, face.expanded (2.1f), f.enclosure.darker (.98f), f.rim.darker (.32f), 7.5f);
    metal (g, textures, face, f.face, f.faceGlaze, 5.5f);
    auto faceLight = juce::ColourGradient (colour (0xff3c2b25).withAlpha (.25f), face.getTopLeft(),
                                           colour (0xff2d221d).withAlpha (.14f), face.getBottomLeft(), false);
    faceLight.addColour (.14, juce::Colours::transparentBlack);
    faceLight.addColour (.43, colour (0xfffff4df).withAlpha (.10f));
    faceLight.addColour (.73, juce::Colours::transparentBlack);
    g.setGradientFill (faceLight);
    g.fillRoundedRectangle (face, 5.5f);
    rim (g, face.reduced (.8f), 4.8f, juce::Colours::white.withAlpha (.38f),
         colour (0xff271f1b).withAlpha (.58f), 1.05f);
    for (const auto x : { 69.f, 955.f })
        for (const auto y : { 299.f, 463.f })
            screw (g, x, y, f.rim);
    if (family == 1)
    {
        const juce::Rectangle<float> modes (73.f, 437.f, 306.f, 30.f);
        gradient (g, modes, colour (0xffa58d70).withAlpha (.55f), colour (0xffe1c9a7).withAlpha (.58f), 5.5f);
        rim (g, modes.reduced (.5f), 5.f, colour (0xff716044).withAlpha (.43f),
             juce::Colours::white.withAlpha (.47f), .85f);
    }

    const juce::Rectangle<float> grille (58.f, 495.f, 908.f, 157.f);
    gradient (g, grille.expanded (3.f), f.enclosure.darker (.75f), f.rim, 8.f);
    cloth (g, textures, grille, family);
    rim (g, grille.expanded (1.1f), 6.f, f.rim.darker (.28f), f.rim.brighter (.35f), 1.8f);
    badge (g, textures, { 446.f, 549.f, 132.f, 49.f }, f.rim);
    const auto name = family == 0 ? "D30" : family == 1 ? "STAR" : "VISHNU";
    title (g, juce::String ("RELOADED / ") + name, { 57, 253, 600, 29 }, family == 1, 14.f);
    for (const auto x : { 91.f, 871.f })
        gradient (g, { x, 676.f, 60.f, 15.f }, colour (0xff453c35), colour (0xff15191d), 4.8f);
}

inline void ampGlyph (juce::Graphics& g, juce::Point<float> centre, int model)
{
    juce::Path shape;
    if (model == 0)
    {
        shape.startNewSubPath (-13.f, 2.f);
        shape.cubicTo (-8.f, 2.f, -8.f, -8.f, -3.f, -8.f);
        shape.cubicTo (2.f, -8.f, 2.f, 8.f, 7.f, 8.f);
        shape.cubicTo (10.f, 8.f, 11.f, 4.f, 13.f, 2.f);
    }
    else if (model == 1)
    {
        shape.startNewSubPath (-13.f, 5.f);
        shape.lineTo (-7.f, 5.f);
        shape.lineTo (-7.f, -7.f);
        shape.lineTo (0.f, -7.f);
        shape.lineTo (0.f, 7.f);
        shape.lineTo (7.f, 7.f);
        shape.lineTo (7.f, -3.f);
        shape.lineTo (13.f, -3.f);
    }
    else
    {
        shape.startNewSubPath (4.f, -11.f);
        shape.lineTo (-8.f, 1.f);
        shape.lineTo (-1.f, 1.f);
        shape.lineTo (-4.f, 11.f);
        shape.lineTo (8.f, -2.f);
        shape.lineTo (1.f, -2.f);
        shape.closeSubPath();
    }
    shape.applyTransform (juce::AffineTransform::translation (centre.x, centre.y));
    g.strokePath (shape, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

inline void cabinetGlyph (juce::Graphics& g, juce::Point<float> centre, int model)
{
    const auto shell = juce::Rectangle<float> (26.f, 16.f).withCentre (centre);
    g.drawRoundedRectangle (shell, 3.f, 1.5f);
    const float radius = model == 1 ? 3.8f : 3.1f;
    for (float offset : { -5.75f, 5.75f })
    {
        const float x = centre.x + offset;
        const float y = centre.y + (model == 2 ? 1.35f : 0.f);
        g.drawEllipse (x - radius, y - radius, radius * 2.f, radius * 2.f, 1.3f);
        if (model == 1) g.fillEllipse (x - 1.f, y - 1.f, 2.f, 2.f);
        if (model == 2) g.drawLine (x - 2.f, y - 5.25f, x + 2.f, y - 5.25f, 1.f);
    }
}

inline void linkGlyph (juce::Graphics& g, juce::Point<float> centre)
{
    const auto box = juce::Rectangle<float> (11.f, 6.f);
    juce::Path links;
    links.addRoundedRectangle (box.withCentre ({ -4.f, 0.f }), 3.f);
    links.addRoundedRectangle (box.withCentre ({ 4.f, 0.f }), 3.f);
    links.applyTransform (juce::AffineTransform::rotation (-.6f).translated (centre.x, centre.y));
    g.strokePath (links, juce::PathStrokeType (1.4f));
}

inline void pedalSurface (juce::Graphics& g, const Textures& textures)
{
    const juce::Colour cases[] { colour (0xffd6cbbf), colour (0xffcebb94), colour (0xffc68d76),
                                 colour (0xff9a9b7a) };
    const juce::StringArray labels { "COMPRESSOR", "DRIVE I", "DRIVE II", uiText ("MODULATION", "MODULAÇÃO") };
    for (int i = 0; i < 4; ++i)
    {
        const float x = 26.f + 253.f * float (i);
        const juce::Rectangle<float> box (x, 244.f, 201.f, 433.f);
        chassis (g, textures, box, cases[i].darker (.35f), cases[i], .61f, false);
        wood (g, textures, { x + 14.f, 477.f, 173.f, 180.f }, i);
        title (g, labels[i], { int (x) + 24, 253, 155, 21 }, false, 12.8f);
        for (const auto side : { x - 7.5f, x + 197.5f })
        {
            const juce::Rectangle<float> jack (side, 448.f, 11.f, 27.f);
            metal (g, textures, jack, colour (0xffb19a6a), .70f, 2.5f);
            rim (g, jack.reduced (.45f), 2.5f, colour (0xfff5daad), colour (0xff53402a), .8f);
        }
        g.setColour (colour (0xfff2e6d3).withAlpha (.87f));
        g.setFont (faceplateFont (10.f));
        g.drawText ("NR", juce::Rectangle<float> (x + 26.f, 634.f, 149.f, 14.f),
                    juce::Justification::centred, false);
    }
}

inline void cabinetSurface (juce::Graphics& g, const Textures& textures, int family, int selected)
{
    const auto cabinet = finish (selected);
    const auto amp = finish (family);
    for (const bool left : { true, false })
    {
        const auto channel = cabinetLayout::channel (left);
        const auto panel = channel.toFloat();
        gradient (g, panel, colour (0xffe0e6f1), colour (0xffc5cfe0), 13.f);
        g.setColour (colour (0xff939fba).withAlpha (.56f));
        g.drawRoundedRectangle (panel.reduced (.5f), 13.f, 1.f);
        title (g, left ? uiText ("LEFT MIC", "MIC ESQUERDO") : uiText ("RIGHT MIC", "MIC DIREITO"),
               { channel.getX() + 12, 246, 108, 29 }, false, 11.f);
        g.setColour (colour (0xff8b98b3).withAlpha (.48f));
        g.drawHorizontalLine (331, panel.getX() + 12.f, panel.getRight() - 12.f);
        g.drawHorizontalLine (554, panel.getX() + 12.f, panel.getRight() - 12.f);
    }

    const auto amplifier = cabinetLayout::amplifier.toFloat();
    juce::Path handle;
    handle.startNewSubPath (459.f, 232.f);
    handle.cubicTo (466.f, 208.f, 558.f, 208.f, 565.f, 232.f);
    g.setColour (amp.enclosure.darker (.60f));
    g.strokePath (handle, juce::PathStrokeType (7.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (amp.rim.withAlpha (.65f));
    g.strokePath (handle, juce::PathStrokeType (2.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    chassis (g, textures, amplifier, amp.enclosure, amp.face, amp.faceGlaze, family == 1);
    const juce::StringArray names { "D30", "STAR", "VISHNU" };
    title (g, "RELOADED / " + names[family], { 294, 244, 350, 30 }, family == 1, 14.f);
    g.setColour (amp.rim.darker (.52f).withAlpha (.42f));
    g.drawHorizontalLine (280, 292.f, 731.f);

    const auto enclosure = cabinetLayout::enclosure.toFloat();
    chassis (g, textures, enclosure, cabinet.enclosure, cabinet.face, cabinet.faceGlaze, selected == 1);
    const auto grille = enclosure.reduced (13.f, 13.f);
    cloth (g, textures, grille, selected);
    rim (g, grille, 7.f, cabinet.rim.brighter (.27f), cabinet.enclosure.darker (.72f), 1.8f);
    for (const bool left : { true, false })
    {
        const auto centre = cabinetLayout::microphone (left).getCentre().toFloat();
        const auto speaker = juce::Rectangle<float> (195.f, 195.f).withCentre (centre);
        auto surround = speaker.expanded (10.f);
        g.setColour (juce::Colours::black.withAlpha (.40f));
        g.fillEllipse (surround.translated (.5f, 3.f));
        g.setGradientFill (juce::ColourGradient (cabinet.rim.brighter (.16f), surround.getTopLeft(),
                                                 cabinet.rim.darker (.73f), surround.getBottomRight(), false));
        g.fillEllipse (surround);
        if (textures.speaker.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (textures.speaker, speaker);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (colour (0xff1a1b20), speaker.getCentre(),
                                                     colour (0xff514943), speaker.getBottomRight(), true));
            g.fillEllipse (speaker);
        }
        for (const auto offset : { juce::Point<float> {-72.f, -72.f}, { 72.f, -72.f },
                                   {-72.f, 72.f}, { 72.f, 72.f} })
            screw (g, centre.x + offset.x, centre.y + offset.y, cabinet.rim);
    }
    const juce::Rectangle<float> nameplate (468.f, 642.f, 88.f, 18.f);
    gradient (g, nameplate, cabinet.rim.brighter (.30f), cabinet.rim, 3.f);
    g.setFont (faceplateFont (10.5f).withExtraKerningFactor (.075f));
    g.setColour (colour (0xff242629));
    g.drawText ("CAB / " + names[selected], nameplate, juce::Justification::centred, false);
}

inline void equalizerSurface (juce::Graphics& g, const Textures& textures, int family)
{
    const auto f = finish (family);
    const auto panel = family == 0 ? colour (0xffe4b6b0)
                     : family == 1 ? colour (0xffc7a268) : colour (0xffe7dfcc);
    chassis (g, textures, { 26.f, 244.f, 972.f, 318.f }, f.enclosure, panel, .60f, false);
    const auto name = family == 0 ? "D30" : family == 1 ? "STAR" : "VISHNU";
    title (g, juce::String ("NR / EQ / ") + name, { 54, 252, 500, 28 });
    for (const auto x : { 109.f, 855.f })
        gradient (g, { x, 554.f, 62.f, 14.f }, colour (0xff49423b), colour (0xff1d1f25), 4.f);
}

inline void effectsSurface (juce::Graphics& g, const Textures& textures)
{
    chassis (g, textures, { 26.f, 244.f, 580.f, 433.f }, colour (0xff737678),
             colour (0xffbfc1be), .20f, false);
    chassis (g, textures, { 624.f, 244.f, 374.f, 433.f }, colour (0xff616268),
             colour (0xff34373b), .79f, false);
    for (const auto x : { 27.f, 591.f, 625.f, 983.f })
    {
        wood (g, textures, { x, 253.f, 13.f, 414.f }, 0);
        screw (g, x + 6.f, 267.f, colour (0xffbda78a));
        screw (g, x + 6.f, 653.f, colour (0xffbda78a));
    }
    title (g, "NR / ECHO", { 52, 250, 300, 29 }, false, 15.f);
    title (g, "NR / REVERB", { 651, 250, 200, 29 }, true, 15.f);
    gradient (g, { 43.f, 326.f, 307.f, 42.f }, colour (0xff121b18), colour (0xff293b2e), 5.f);
    g.setFont (faceplateFont (11.5f).withExtraKerningFactor (.08f));
    g.setColour (colour (0xffc6d2be));
    g.drawText (uiText ("TIME / NOTE", "TEMPO / FIGURA"), 50, 327, 140, 12, juce::Justification::centred);
    g.drawText ("BPM", 216, 327, 124, 12, juce::Justification::centred);
    g.setColour (colour (0xff252925));
    g.drawText ("VU", 418, 300, 22, 16, juce::Justification::centredLeft);
    gradient (g, { 642.f, 596.f, 334.f, 35.f }, colour (0xff101b16), colour (0xff293930), 4.f);
    g.setColour (colour (0xffefe3ce).withAlpha (.68f));
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 17; ++j)
            g.drawHorizontalLine (374 + j * 10, 649.f + float (i) * 66.f,
                                  649.f + float (i) * 66.f + (j % 4 == 0 ? 6.f : 3.5f));
}

inline juce::ColourGradient backdrop (float top, float bottom)
{
    return { colour (0xffd4dbef), 0.f, top, colour (0xffafbcd9), 0.f, bottom, false };
}

inline juce::Image background (const Textures& textures, const juce::String& section, int selectedCabinet)
{
    constexpr int scale = 2;
    juce::Image image (juce::Image::RGB, 1024 * scale, 750 * scale, true);
    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale (float (scale)));
    g.setGradientFill (backdrop (0.f, 750.f));
    g.fillRect (0.f, 0.f, 1024.f, 750.f);
    if (section == "pedals")
        pedalSurface (g, textures);
    else if (section.startsWith ("cab-"))
        cabinetSurface (g, textures, familyFor (section), selectedCabinet);
    else if (section == "postfx")
        effectsSurface (g, textures);
    else if (section.startsWith ("eq-"))
        equalizerSurface (g, textures, familyFor (section));
    else
        ampSurface (g, textures, familyFor (section));
    return image;
}
}
