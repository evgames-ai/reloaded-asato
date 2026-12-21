#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Portuguese.h"

namespace reloaded::app
{
namespace cabinetLayout
{
inline const juce::Rectangle<int> amplifier { 270, 227, 484, 158 };
inline const juce::Rectangle<int> enclosure { 234, 404, 556, 270 };

inline juce::Rectangle<int> channel (bool left)
{
    return { left ? 26 : 810, 227, 188, 447 };
}

inline juce::Rectangle<int> microphone (bool left)
{
    return { left ? 250 : 526, 419, 248, 230 };
}
}

// Only presentation geometry lives here. The existing Control objects retain
// their parameter binding, formatter, input handlers, timers and editor text.
struct AppearancePlacement
{
    juce::Rectangle<int> bounds, captionBounds;
    juce::String caption, buttonText;
    bool visible = true;
};

inline AppearancePlacement reloadedPlacement (const juce::String& section,
    const juce::String& name, const juce::String& kind, juce::Rectangle<int> reference)
{
    AppearancePlacement p { reference, {}, {}, {}, true };
    if (name.startsWith ("global:"))
    {
        // ProductSurface supplies the preset field and its toolbar.
        p.visible = name != "global:presetBarContainerView";
        return p;
    }
    if (kind == "image" || kind == "drawableImage" || kind == "view") p.visible = false;
    const auto place = [&] (int x, int y, int w, int h) { p.bounds = { x, y, w, h }; };
    const auto dial = [&] (int cx, int y, int size, const juce::String& caption = {})
    {
        place (cx - size / 2, y, size, size);
        p.captionBounds = { cx - 48, y + size + 2, 96, 23 };
        p.caption = caption;
    };
    const auto button = [&] (int x, int y, int w, const juce::String& text)
    { place (x, y, w, 28); p.buttonText = text; };

    if (section == "pedals")
    {
        if (name == "modModeSwitch") p.visible = false; // Three labelled radio targets remain.
        const juce::StringArray choices { "modTremoloModeButton", "modChorusModeButton", "modVibratoModeButton" };
        const auto i = choices.indexOf (name);
        if (i >= 0) place (803, 366 + i * 32, 166, 27);
        const juce::StringArray leds { "compLED", "drive1LED", "drive2LED", "modulationLED" };
        const auto led = leds.indexOf (name);
        if (led >= 0) place (126 + led * 253, 481, 12, 12);
        if (kind == "rotaryFilmStripKnob")
            p.captionBounds = { reference.getCentreX() - 49, reference.getBottom() + 2, 98, 25 };
        return p;
    }

    const bool cabinet = section.startsWith ("cab-");
    if (cabinet && (name.startsWith ("left:") || name.startsWith ("right:")))
    {
        const bool left = name.startsWith ("left:");
        const int x = cabinetLayout::channel (left).getX();
        const auto local = name.fromFirstOccurrenceOf (":", false, false);
        if (kind == "textLabel" || local == "smallRoomSwitch") p.visible = false;
        if (local.startsWith ("micCab") && kind == "comboBox") place (x + 35, 287, 118, 30);
        if (local == "previousMicButton") place (x + 10, 287, 22, 30);
        if (local == "nextMicButton") place (x + 156, 287, 22, 30);
        if (local == "cabActiveSwitch") button (x + 125, 247, 53, "MIC");
        if (kind == "micView") p.bounds = cabinetLayout::microphone (left);
        if (local == "positionKnob") dial (x + 54, 340, 56, uiText ("Position", "Posição"));
        if (local == "distanceKnob") dial (x + 134, 340, 56, uiText ("Distance", "Distância"));
        if (local == "positionEditor") place (x + 18, 418, 72, 22);
        if (local == "distanceEditor") place (x + 98, 418, 72, 22);
        if (local == "micLevelKnob") dial (x + 54, 448, 52, uiText ("Mic level", "Nível do mic"));
        if (local == "panKnob") dial (x + 134, 448, 52, "Pan");
        if (local == "micLevelEditor") place (x + 18, 522, 72, 22);
        if (local == "panEditor") place (x + 98, 522, 72, 22);
        if (local == "roomSwitch") button (x + 10, 564, 85, uiText ("ROOM", "SALA"));
        if (local == "cabPhaseButton") button (x + 102, 564, 76, uiText ("PHASE", "FASE"));
        if (local == "roomLevelKnob")
        {
            dial (x + 71, 606, 44, uiText ("Room send", "Envio da sala"));
            p.captionBounds = { x + 96, 600, 84, 17 };
        }
        if (local == "roomLevelEditor") place (x + 101, 620, 70, 24);
        if (! p.captionBounds.isEmpty() && local != "roomLevelKnob")
            p.captionBounds = p.captionBounds.withSizeKeepingCentre (80, p.captionBounds.getHeight());
        return p;
    }

    if (cabinet || section == "clean" || section == "crunch" || section == "lead")
    {
        const auto model = cabinet ? section.substring (4) : section;
        const juce::StringArray knobs = model == "clean"
            ? juce::StringArray { "volumeKnob", "bassKnob", "cutKnob", "masterKnob", "outputKnob" }
            : juce::StringArray { "gainKnob", "bassKnob", "midKnob", "trebleKnob", "presenceKnob", "masterKnob", "outputKnob" };
        const int i = knobs.indexOf (name);
        if (i >= 0)
        {
            const int count = knobs.size();
            const int first = cabinet ? (count == 5 ? 324 : 314) : count == 5 ? 260 : 182;
            const int step = cabinet ? (count == 5 ? 94 : 66) : (count == 5 ? 126 : 110);
            dial (first + step * i, cabinet ? 286 : 313, cabinet ? 44 : 84);
            if (cabinet) p.captionBounds = p.captionBounds.withSizeKeepingCentre (step - 2, 22);
        }
        if (name == "modeSwitch") p.visible = false;
        const juce::StringArray modes { "normalModeButton", "thickModeButton", "thickerModeButton" };
        const auto mode = modes.indexOf (name);
        if (mode >= 0) place (cabinet ? 391 + mode * 82 : 74 + mode * 101,
                             cabinet ? 352 : 438, cabinet ? 78 : 101, cabinet ? 24 : 28);
        if (name == "activeSwitch") button (cabinet ? 661 : 844, cabinet ? 245 : 438,
                                            cabinet ? 76 : 102, "AMP");
        if (name == "activeLed" || name == "brightLed" || name == "shiftLed") p.visible = false;
        if (name == "brightSwitch") button (cabinet ? 382 : 72, cabinet ? 350 : 438,
                                            cabinet ? 112 : 140, uiText ("BRIGHT", "BRILHO"));
        if (name == "shiftSwitch") button (cabinet ? 506 : 224, cabinet ? 350 : 438,
                                           140, uiText ("SHIFT", "DESLOCAMENTO"));
        return p;
    }

    if (section.startsWith ("eq-"))
    {
        if (name == "activeSwitch") button (862, 254, 112, "EQ");
        if (name == "activeLed") p.visible = false;
        if (name == "hpfKnob") dial (182, 349, 74, uiText ("High-pass", "Passa-altas"));
        if (name == "lpfKnob") dial (842, 349, 74, uiText ("Low-pass", "Passa-baixas"));
        if (name.startsWith ("hpfEditor")) place (122, 311, 120, 26);
        if (name.startsWith ("lpfEditor")) place (782, 311, 120, 26);
        if (kind == "imageSlider") p.captionBounds = { reference.getCentreX() - 30, 503, 60, 20 };
        // The inherited EQ already has explicit values/frequency labels.
        return p;
    }

    if (section == "postfx")
    {
        if (name == "delaySyncSwitch" || name == "appDawLabel"
            || name == "mixMeter" || name == "preDelayMeter" || name == "decayMeter") p.visible = false;
        const juce::StringArray modes { "freeModeButton", "hostModeButton", "tapModeButton" };
        const auto mode = modes.indexOf (name);
        if (mode >= 0) place (50 + mode * 100, 296, 92, 26);
        if (name == "delayVUMeter") place (446, 300, 132, 16);
        if (name == "delayTimeMs" || name == "delayTimeNote") place (50, 337, 140, 25);
        if (name == "delayTempo" || name == "globalDelayTempo") place (216, 337, 124, 25);
        if (name == "delayTapButton") button (446, 335, 132, "TAP");
        const juce::StringArray knobs { "delayTimeKnob", "delayFeedbackKnob", "delayMixKnob",
            "delayTapeDriveKnob", "delayTapeModKnob", "delayWidthKnob", "delayBassKnob", "delayTrebleKnob", "delayActiveHeadsSwitch" };
        const juce::StringArray titles { uiText ("Time", "Tempo"), uiText ("Feedback", "Realimentação"), uiText ("Mix", "Mistura"),
            uiText ("Tape drive", "Saturação"), uiText ("Tape mod", "Modulação da fita"), uiText ("Width", "Largura"),
            uiText ("Bass", "Graves"), uiText ("Treble", "Agudos"), uiText ("Heads", "Cabeças") };
        const auto i = knobs.indexOf (name);
        if (i >= 0) dial (96 + (i % 3) * 176, 383 + (i / 3) * 95, 62, titles[i]);
        if (name == "delayNoteKnob") dial (96, 383, 62, uiText ("Note", "Figura"));
        for (int head = 1; head <= 3; ++head)
            if (name == "activeHeadsLed" + juce::String (head)) place (510, 575 + (head - 1) * 24, 10, 10);
        if (name == "delayActive") button (466, 254, 112, "DELAY");
        if (name == "delayActiveLed" || name == "reverbActiveLed") p.visible = false;
        if (name == "reverbActive") button (862, 254, 112, "REVERB");
        if (name == "plateHallLabel") place (650, 296, 142, 30);
        if (name == "reverbTypeSwitch") button (814, 297, 160, uiText ("SWITCH TYPE", "ALTERNAR TIPO"));
        const juce::StringArray sliders { "reverbPreDelaySlider", "reverbDecaySlider", "reverbLcfSlider", "reverbHcfSlider", "reverbMixSlider" };
        const juce::StringArray captions { uiText ("Pre-delay", "Pré-atraso"), uiText ("Decay", "Decaimento"),
            uiText ("Low cut", "Corte\ngrave"), uiText ("High cut", "Corte\nagudo"), uiText ("Mix", "Mistura") };
        const auto slider = sliders.indexOf (name);
        if (slider >= 0)
        {
            place (658 + slider * 66, 366, 42, 188);
            p.captionBounds = { 650 + slider * 66, 560, 58, 34 };
            p.caption = captions[slider];
        }
        const juce::StringArray editors { "reverPreDelayEditor", "reverDecayEditor", "reverbLcfEditor", "reverbHcfEditor", "reverbMixEditor" };
        const auto editor = editors.indexOf (name);
        if (editor >= 0) place (644 + editor * 66, 603, 70, 23);
        if (name == "filterMeter") place (652, 648, 318, 6);
    }
    return p;
}
}
