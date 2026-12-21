#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <ReloadedInterfaceData.h>

namespace reloaded::app
{
inline juce::Font uiFont (float height, bool emphasis = false)
{
    using namespace ReloadedInterfaceData;
    static const auto regular = juce::Typeface::createSystemTypefaceFor (IBMPlexSansRegular_ttf, IBMPlexSansRegular_ttfSize);
    static const auto medium = juce::Typeface::createSystemTypefaceFor (IBMPlexSansMedium_ttf, IBMPlexSansMedium_ttfSize);
    return juce::Font (juce::FontOptions (emphasis ? medium : regular).withHeight (height));
}

inline juce::Font faceplateFont (float height)
{
    using namespace ReloadedInterfaceData;
    static const auto face = juce::Typeface::createSystemTypefaceFor (MontserratSemiBold_ttf, MontserratSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withHeight (height));
}

inline juce::Font effectDisplayFont (float height)
{
    using namespace ReloadedInterfaceData;
    static const auto face = juce::Typeface::createSystemTypefaceFor (Baloo2Medium_ttf, Baloo2Medium_ttfSize);
    return juce::Font (juce::FontOptions (face).withHeight (height));
}

inline juce::Font readoutFont (float height)
{
   #if JUCE_MAC
    return juce::Font (juce::FontOptions ("Menlo", "Regular", height));
   #else
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
   #endif
}
}
