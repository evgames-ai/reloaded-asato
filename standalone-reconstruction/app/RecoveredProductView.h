#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../contracts/RecoveredState.h"
#include "Portuguese.h"
#include "PresetSelection.h"
#include "ProductAppearance.h"
#include "ProductAppearanceLayout.h"
#include "ProductMaterials.h"
#include "UiTypography.h"
#include "../dsp/timefx/tape/tap/RecoveredGuiTap.hpp"
#include <cmath>
#include <functional>
#include <map>
#include <utility>

namespace reloaded::app
{
// Both Reloaded finishes share the declarative controls and their state bindings.
class RecoveredProductView final : public juce::Component
{
public:
    RecoveredProductView (const contracts::ParameterCatalog& catalogIn,
                          contracts::PresetDocument& documentIn,
                          juce::File modelDirectoryIn, juce::File assetDirectoryIn)
        : catalog (catalogIn), document (documentIn), modelDirectory (std::move (modelDirectoryIn)),
          assetDirectory (std::move (assetDirectoryIn)), canvas (*this)
    {
        addAndMakeVisible (canvas);
        setSize (1024, 750);
        loadSection ("pedals");
    }

    std::function<void (const juce::String&)> onParameterEdited, onCustomIRRequested;
    std::function<void (const juce::String&, juce::Component&)> onParameterContext;
    bool canResetParameter (const juce::String& path) const;
    bool resetParameterToDefault (const juce::String& path);
    void refreshLanguage();
    std::function<int()> inputModeForDisplay;
    juce::var inputModeValue() const
    {
        const auto saved=document.getValue("selectedMode");
        return saved.isVoid()&&inputModeForDisplay?juce::var(inputModeForDisplay()):saved;
    }

    void setUtilityChromeEnabled(bool enabled)
    {
        if(utilityChrome==enabled)return;utilityChrome=enabled;loadSection(sectionId);
    }
    void setMeterLevels(float input,float output)
    {setMeterLevels(input,input,output,output);}
    void setMeterLevels(float inLeft,float inRight,float outLeft,float outRight){
        inputL=juce::jlimit(0.f,1.f,inLeft);inputR=juce::jlimit(0.f,1.f,inRight);
        outputL=juce::jlimit(0.f,1.f,outLeft);outputR=juce::jlimit(0.f,1.f,outRight);
        inputLevel=juce::jmax(inputL,inputR);outputLevel=juce::jmax(outputL,outputR);
        if(utilityChrome){for(const auto& c:controls)if(c->getName().startsWith("global:"))c->updateTooltip();canvas.repaint();}
    }

    // Message-thread visual telemetry only. No preset write/edit notification.
    // The static indication is used if there is no current audio reading.
    // Turning MOD off extinguishes the light in either case.
    void setModulationMeter(float value,bool available)
    {
        available=available&&std::isfinite(value);
        const auto next=available?value:0.f;
        if(modulationMeterAvailable==available&&modulationMeterValue==next)return;
        const bool availabilityChanged=modulationMeterAvailable!=available;
        modulationMeterAvailable=available;
        modulationMeterValue=next;
        for(const auto& control:controls)if(control->getName()=="modulationLED") {
            if(availabilityChanged)control->updateTooltip();
            control->repaint();
        }
    }

    // Section selection belongs to the surrounding reconstruction UI. It is not
    // a reconstruction of the original application's navigation chrome.
    juce::Result loadSection (const juce::String& section)
    {
        controls.clear();
        unresolved.clear();
        roots.clear();
        styles.clear();
        extraSpecs.clear();
        gaps.clear();
        juce::String rootName, controllerName;
        if (section == "pedals") { rootName = "pedalSectionView"; controllerName = "asatoPedalSectionViewController"; }
        else if (section == "clean") { rootName = "d30AmpView"; controllerName = "cleanAmpViewController"; }
        else if (section == "crunch") { rootName = "starAmpView"; controllerName = "crunchAmpViewController"; }
        else if (section == "lead") { rootName = "vishnuAmpView"; controllerName = "leadAmpViewController"; }
        else if (section == "eq-clean") { rootName = "cleanEQView"; controllerName = "cleanEQViewController"; }
        else if (section == "eq-crunch") { rootName = "crunchEQView"; controllerName = "crunchEQViewController"; }
        else if (section == "eq-lead") { rootName = "leadEQView"; controllerName = "leadEQViewController"; }
        else if (section == "postfx") { rootName = "fxSectionPedalView"; controllerName = "asatoFXSectionViewController"; }
        else if (section == "cab-clean") { rootName = "d30CabView"; controllerName = "cleanAmpCabViewController"; }
        else if (section == "cab-crunch") { rootName = "starCabView"; controllerName = "crunchAmpCabViewController"; }
        else if (section == "cab-lead") { rootName = "vishnuCabView"; controllerName = "leadAmpCabViewController"; }
        else return juce::Result::fail ("Unknown reconstructed section: " + section);
        sectionId = section;
        juce::XmlElement* layoutRoot = nullptr;
        juce::XmlElement* controller = nullptr;
        auto files = modelDirectory.findChildFiles (juce::File::findFiles, false, "*.xml");
        files.sort();
        for (const auto& file : files)
        {
            auto xml = juce::XmlDocument::parse (file);
            if (! xml) continue;
            if (xml->hasTagName (controllerName)) controller = xml.get();
            if (xml->hasTagName ("layout"))
                for (auto* child : xml->getChildIterator())
                    if (child->getStringAttribute ("name") == rootName) layoutRoot = child;
            if (xml->hasTagName ("modelDefinition"))
                if (auto* properties = xml->getChildByName ("properties"))
                    for (auto* property : properties->getChildIterator())
                    {
                        contracts::ParameterSpec spec;
                        spec.name = property->getStringAttribute ("id");
                        spec.type = property->getTagName();
                        spec.defaultValue = property->getStringAttribute ("default");
                        spec.hasDeclaredDefault = property->hasAttribute ("default");
                        spec.hasRange = property->hasAttribute ("min") && property->hasAttribute ("max");
                        spec.minimum = property->getDoubleAttribute ("min");
                        spec.maximum = property->getDoubleAttribute ("max", 1.0);
                        spec.skew = property->getDoubleAttribute ("skew", 1.0);
                        spec.textConversion = property->getStringAttribute ("textConversion");
                        if (const auto* values = property->getChildByName ("enumValues"))
                            for (const auto* item : values->getChildIterator())
                                spec.enumValues.emplace_back (item->getStringAttribute ("value"), item->getStringAttribute ("name"));
                        extraSpecs[spec.name] = spec;
                    }
            roots.push_back (std::move (xml));
        }
        // Base skin first, followed by the application skin that extends it.
        for (int pass = 0; pass < 2; ++pass)
            for (const auto& xml : roots)
                if (xml->hasTagName ("skins") && xml->hasAttribute ("extend") == (pass == 1))
                    for (auto* skin : xml->getChildIterator())
                    {
                        if (auto* styleList = skin->getChildByName ("styles"))
                            for (auto* style : styleList->getChildIterator())
                                if (style->hasAttribute ("name")) styles[style->getStringAttribute ("name")] = style;
                    }
        if (layoutRoot == nullptr || controller == nullptr)
            return juce::Result::fail ("Missing recovered layout/controller: " + rootName);
        if (styleFor (layoutRoot->getStringAttribute ("styleName")) == nullptr)
            unresolved.add ("style:" + layoutRoot->getStringAttribute ("styleName"));
        addLayout (*layoutRoot, *controller);
        if(utilityChrome)addNamedChildLayout("topBarView.xml","topBarViewController.xml");
        if (section.startsWith ("cab-"))
        {
            addNamedChildLayout ("leftCabPanelView.xml", "leftCabPanelViewController.xml");
            addNamedChildLayout ("rightCabPanelView.xml", "rightCabPanelViewController.xml");
            if(utilityChrome){addNamedChildLayout("leftMicView.xml","leftMicViewController.xml");addNamedChildLayout("rightMicView.xml","rightMicViewController.xml");}
            gaps.add ("Microphone placement is calibrated from the native editor; drag geometry and the custom-IR file chooser use this Mac adapter's own policy.");
            gaps.add ("Vector knob default angles, phase-icon composition and menu visual styling require original-runtime comparison.");
        }
        if (section == "postfx")
        {
            gaps.add ("Original filter-meter handling and exact tap-light clock phase across navigation remain unqualified.");
            gaps.add ("Sync-mode visibility and readout formatting are inferred from declarations; no DAW transport is supplied.");
            gaps.add ("Reverb slider height 134px is recovered from an unlabelled fourth bounds token; original parser behavior is unverified.");
        }
        if (section.startsWith ("eq-") || section.startsWith ("cab-") || section == "postfx")
            gaps.add ("Text conversions and inherited styling are partial reconstructions; original formatter/gesture code is not fully recovered.");
        refreshFromDocument();
        resized();
        repaint();
        return unresolved.isEmpty() ? juce::Result::ok()
                                    : juce::Result::fail ("Missing recovered resources: " + unresolved.joinIntoString (", "));
    }

    void refreshFromDocument()
    {
        for (const auto& control : controls) { control->updateTooltip(); control->repaint(); }
        canvas.repaint();
    }

    const juce::StringArray& missingResources() const noexcept { return unresolved; }
    const juce::StringArray& behaviorGaps() const noexcept { return gaps; }
    int recoveredControlCount() const noexcept { return static_cast<int> (controls.size()); }
    juce::String currentSection() const { return sectionId; }

    // Call on the JUCE message thread. This captures only the recovered product
    // section at original 1024x750 design coordinates, without a device/window.
    juce::Image renderSnapshot (float scale = 1.0f)
    {
        return canvas.createComponentSnapshot ({ 0, 0, 1024, 750 }, true, scale);
    }

    void resized() override
    {
        const float scale = juce::jmin (getWidth() / 1024.0f, getHeight() / 750.0f);
        canvas.setBounds (0, 0, 1024, 750);
        canvas.setTransform (juce::AffineTransform::scale (scale).translated (
            (getWidth() - 1024.0f * scale) * 0.5f, (getHeight() - 750.0f * scale) * 0.5f));
    }

private:
    struct Binding
    {
        juce::String kind, path;
        double step = 0.01, radioValue = 0.0;
        int decimals = -1;
        bool readOnly = false;
    };

    class Canvas final : public juce::Component
    {
    public:
        explicit Canvas (RecoveredProductView& ownerIn) : owner (ownerIn) {}
        void paint (juce::Graphics& g) override { owner.paintReloadedSurface (g); }
        void paintOverChildren (juce::Graphics& g) override { owner.paintReloadedCaptions (g); }
    private:
        RecoveredProductView& owner;
    };

    class Control final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        Control (RecoveredProductView& ownerIn, const juce::XmlElement& view, Binding bindingIn, bool duplicateActionIn = false)
            : owner (ownerIn), binding (std::move (bindingIn)), kind (view.getTagName()),
              name (view.getStringAttribute ("name")), duplicateAction (duplicateActionIn)
        {
            setName (name);
            setWantsKeyboardFocus (false);
            clickable = view.getBoolAttribute ("allowClicks", true) && binding.path.isNotEmpty();
            if(kind=="micView")clickable=true;
            setInterceptsMouseClicks (clickable, true);
            const auto style = owner.resolvedStyle (view.getStringAttribute ("styleName"));
            if (style == nullptr) { owner.unresolved.addIfNotAlreadyThere ("style:" + view.getStringAttribute ("styleName")); return; }
            if (const auto* spec = owner.specFor (binding.path))
                if (! spec->enumValues.empty() && binding.step < 1.0) binding.step = 1.0;
            inverted = view.getBoolAttribute ("invert", false);
            baseLiteral = view.getStringAttribute ("text");
            refreshLocaleText();
            suffix = view.getStringAttribute ("valueSuffix");
            const auto justificationName = style->getStringAttribute ("justification", "centred");
            justification = justificationName == "left" ? juce::Justification::centredLeft
                          : justificationName == "right" ? juce::Justification::centredRight : juce::Justification::centred;
            if (kind == "threeWayImageSwitch")
                horizontal = style->getBoolAttribute ("horizontal", true);
            else if (kind == "imageSlider")
            {
                handleWidth = style->getIntAttribute ("handleWidth", 60);
                handleHeight = style->getIntAttribute ("handleHeight", 60);
                horizontal = style->getBoolAttribute ("horizontal", false);
                positionsOnTrackClick = binding.path.startsWith ("/parameters/fxParameters/reverb:")
                    && style->getBoolAttribute ("dragInHandleArea", false);
            }
            else if (kind == "tapTempoLightButton")
                owner.gaps.addIfNotAlreadyThere ("Exact TAP phase and physical gesture remain unqualified.");
            else if (kind == "pluginParameterTextEditor" || kind == "numberEditor")
            {
                editor = std::make_unique<juce::TextEditor>();
                addAndMakeVisible (*editor);
                editor->setMultiLine (false);
                editor->setIndents (0, 0);
                editor->setBorder ({});
                editor->setJustification (justification);
                editor->setReadOnly (! clickable || binding.readOnly);
                editor->setWantsKeyboardFocus (clickable && ! binding.readOnly);
                editor->setSelectAllWhenFocused (true);
                editor->setScrollbarsShown (false);
                editor->setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
                editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
                editor->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
                // The adapter displays units and localized text. Keep those
                // characters when pasting; commitText validates the whole input.
                editor->setInputRestrictions (64);
                editor->onReturnKey = [this] { commitText(); };
                editor->onEscapeKey = [this] { refreshEditorText(); };
                editor->onFocusLost = [this] { commitText(); };
            }
            else if (kind == "textLabel" || kind == "textButton" || kind == "textIconButton" || kind == "comboBox")
                textHeight = static_cast<float> (style->getDoubleAttribute ("fontHeight", style->getDoubleAttribute ("normalFontHeight", 14.0)));
            if (binding.path.isNotEmpty() && owner.specFor (binding.path) == nullptr)
            {
                // Some meters are deliberately absent from the parameter map;
                // the controller path remains available in the state tree.
                if (kind != "opacityModulatedMeter") owner.gaps.addIfNotAlreadyThere ("parameter:" + binding.path);
            }
            // The native editor is the sole focus target for a text field.
            setWantsKeyboardFocus (isInteractive() && ! duplicateAction && editor == nullptr);
        }

        ~Control() override
        {
            stopTimer();
            if (editor != nullptr)
            {
                editor->onReturnKey = nullptr;
                editor->onEscapeKey = nullptr;
                editor->onFocusLost = nullptr;
            }
        }

        void setReferenceGeometry (juce::Rectangle<int> bounds, bool visible)
        {
            referenceBounds = bounds;
            referenceVisible = visible;
            applyPresentation();
            refreshAppearance();
        }

        void applyPresentation()
        {
            ownPlacement = reloadedPlacement (owner.sectionId, getName(), kind, referenceBounds);
            setBounds (ownPlacement.bounds);
            setVisible (referenceVisible && ownPlacement.visible);
        }

        void refreshLanguage()
        {
            refreshLocaleText();
            applyPresentation();
        }

        void updateTooltip()
        {
            if (kind == "tapTempoLightButton") updateTapLightTimer();
            if (binding.kind == "enumDecrement" || binding.kind == "enumIncrement")
                binding.path = "/parameters/cabParameters:" + juce::String (getName().startsWith ("left:") ? "left" : "right")
                             + "Cab" + juce::String(effectiveCabinetIndex(owner.document)) + "MicType";
            const auto* spec = owner.specFor (binding.path);
            const auto title = accessibleTitle();
            setTitle (title);
            auto tooltip=title + ": " + accessibleValueText();
            if(name=="modulationLED")
            {
                const auto active=owner.document.getValue("/parameters/pedalParameters/mod:modActive").toString();
                tooltip = title + (active != "true" && active != "1" ? uiText (": Off.", ": Desligado.")
                    : owner.modulationMeterAvailable ? uiText (": Live meter.", ": Medidor em tempo real.")
                    : uiText (": Live meter unavailable. Static indicator.", ": Medidor em tempo real indisponível; indicação estática."));
            }
            setTooltip (tooltip);
            if (editor != nullptr)
            {
                editor->setName (title);
                editor->setTitle (title);
                editor->setHelpText (uiText ("Type a value and press Return. Units and decimal commas are accepted.",
                    "Digite o valor e pressione Enter. Unidades e vírgula decimal são aceitas."));
                if (! editor->hasKeyboardFocus (true)) refreshEditorText();
            }
            if (owner.sectionId == "postfx")
            {
                const auto sync = owner.document.getValue ("/parameters/fxParameters/delay:delaySyncMode").toString().getIntValue();
                if (name == "delayTimeKnob" || name == "delayTimeMs") setVisible (sync == 0);
                if (name == "delayNoteKnob" || name == "delayTimeNote") setVisible (sync != 0);
                if (name == "delayTempo") setVisible (sync != 1);
                if (name == "globalDelayTempo") setVisible (sync == 1);
                if (name == "delayScreenDimmer") setVisible (! owner.document.getValue ("/parameters/fxParameters/delay:delayActive").toString().equalsIgnoreCase ("true"));
                if (name == "reverbScreenDimmer") setVisible (! owner.document.getValue ("/parameters/fxParameters/reverb:reverbActive").toString().equalsIgnoreCase ("true"));
            }
            if (owner.sectionId.startsWith ("eq-") && (name.startsWith ("hpfEditor") || name.startsWith ("lpfEditor")))
            {
                const bool off = spec != nullptr && (name.startsWith ("hpf") ? numericValue() <= spec->minimum : numericValue() >= spec->maximum);
                setVisible (name.endsWith ("OffLabel") ? off : ! off);
            }
            if (kind == "comboBox" && name.startsWith ("micCab"))
                setVisible (name == "micCab" + juce::String(effectiveCabinetIndex(owner.document)) + "SelectionComboBox");
            if(name=="roomLevelKnob"||name=="roomLevelEditor"||name=="roomLevelLabel"){
                const auto active=owner.document.getValue(cabPath("RoomActive")).toString();setAlpha(active=="true"||active=="1"?1.f:.3f);
            }
            if(getName().startsWith("global:")){
                const bool stereo=owner.inputModeValue().toString().getIntValue()==1;
                if(name.startsWith("inputMeterBkg")||name.startsWith("outputMeterBkg"))setVisible(name.endsWith("Stereo")==stereo);
                if(kind=="barMeter")setVisible(name.endsWith("Mono")!=stereo);
                if(name.startsWith("inputClip")||name.startsWith("outputClip"))setVisible(meterPeak()>=1.f&&(name.endsWith("Mono")!=stereo));
                const bool gate=name=="gateKnob"||name=="gateEditor";
                const bool doubler=name=="doublerSpreadKnob"||name=="doublerSpreadEditor";
                if(gate||doubler){const auto active=owner.document.getValue(gate?"/parameters:gateActive":"/parameters:doublerActive").toString();setAlpha(active=="true"||active=="1"?1.f:.3f);}
                if(name=="monoButton"||name=="stereoButton")setAlpha((name=="stereoButton")==stereo?1.f:.35f);
            }
            if (! ownPlacement.visible) setVisible (false);
            const auto announcedValue = accessibleValueText();
            if (announcedValue != lastAccessibleValue)
            {
                lastAccessibleValue = announcedValue;
                if (editor == nullptr && isInteractive() && ! duplicateAction)
                    if (auto* handler = getAccessibilityHandler())
                        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
            }
        }

        void resized() override { if (editor != nullptr) editor->setBounds (getLocalBounds()); }

        void focusGained (FocusChangeType) override { repaint(); }
        void focusLost (FocusChangeType) override { repaint(); }
        void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }
        void paintOverChildren (juce::Graphics& g) override
        {
            if (! isInteractive() || ! hasKeyboardFocus (true)) return;
            const auto box = getLocalBounds().toFloat().reduced (1.0f);
            if (getName().startsWith ("global:"))
            {
                g.setColour (reloadedLook::text().withAlpha (.68f));
                g.drawRoundedRectangle (box, 4.5f, 1.1f);
                return;
            }
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (box, 3.0f, 3.0f);
            g.setColour (reloadedLook::accent());
            g.drawRoundedRectangle (box, 3.0f, 1.5f);
        }

        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            if (editor != nullptr || ! isInteractive() || duplicateAction) return createIgnoredAccessibilityHandler (*this);
            return std::make_unique<ControlAccessibilityHandler> (*this);
        }

        void paint (juce::Graphics& g) override { paintReloaded (g); }

        void refreshAppearance()
        {
            if (editor != nullptr)
            {
                const bool global = getName().startsWith ("global:");
                const auto ink = ownTextColour();
                const auto font = global ? uiFont (15.f, true)
                    : owner.sectionId == "postfx" ? effectDisplayFont (16.f) : uiFont (14.f, true);
                editor->setColour (juce::TextEditor::textColourId, ink);
                editor->applyColourToAllText (ink);
                editor->setFont (font);
                editor->applyFontToAllText (font);
                editor->setJustification (global ? justification : juce::Justification::centred);
                editor->setColour (juce::TextEditor::highlightColourId, reloadedLook::accent().withAlpha (.35f));
                editor->setColour (juce::TextEditor::highlightedTextColourId, ink);
            }
            repaint();
        }

        void paintReloadedCaption (juce::Graphics& g) const
        {
            if (! isVisible() || duplicateAction || ownPlacement.captionBounds.isEmpty()) return;
            const auto* spec = owner.specFor (binding.path);
            if (spec == nullptr && ownPlacement.caption.isEmpty()) return;
            auto title = ownPlacement.caption.isNotEmpty() ? ownPlacement.caption : localizedParameterName (spec->name);
            if (ownPlacement.caption.isEmpty())
              for (const auto& prefix : juce::StringArray { "Compressor ", "Drive 1 ", "Drive 2 ",
                     juce::String::fromUTF8 ("Modulação "), "D30 EQ ", "Star EQ ", "Vishnu EQ ",
                     "D30 ", "Star ", "Vishnu ", "Eco ", "Echo ", "Mod ", "Reverb " })
                if (title.startsWithIgnoreCase (prefix)) { title = title.substring (prefix.length()); break; }
            if (title.startsWith (juce::String::fromUTF8 ("· "))) title = title.substring (2);
            if (title.isNotEmpty()) title = title.substring (0, 1).toUpperCase() + title.substring (1);
            const bool amp = owner.sectionId == "clean" || owner.sectionId == "crunch" || owner.sectionId == "lead";
            g.setColour (darkReverbFinish() ? materials::colour (0xfff1eadf) : materials::colour (0xff252b35));
            const bool reverbColumn = darkReverbFinish() && kind == "imageSlider";
            const auto height = juce::jlimit (12.f, 15.f, float (ownPlacement.captionBounds.getHeight()) - 1.f);
            if (amp)
            {
                title = title.toUpperCase();
                g.setFont (faceplateFont (12.8f).withExtraKerningFactor (.055f));
            }
            else
            {
                g.setFont (uiFont (reverbColumn ? 14.f : height, true));
            }
            g.drawFittedText (title, ownPlacement.captionBounds,
                reverbColumn ? juce::Justification::centred : juce::Justification::centredTop, 2, .84f);
        }

        void mouseDown (const juce::MouseEvent& event) override
        {
            if (! clickable || binding.readOnly || ! isEnabled()) return;
            if (event.mods.isPopupMenu())
            {
                if (owner.onParameterContext) owner.onParameterContext (binding.path, *this);
                return;
            }
            if (getWantsKeyboardFocus() && getPeer() != nullptr) grabKeyboardFocus();
            pressed = true;
            if (positionsOnTrackClick)
                positionFaderOnTrackClick (horizontal ? event.position.x : event.position.y);
            dragStartValue = proportion();
            dragStartParameterValue = value();
            movedDuringDrag = false;
            lastDragDisplacement = dragAnchor = {};
            fineDragActive = fineDragUsed = optionDrag (event.mods);
            if(kind=="micView"){dragMicPosition=owner.document.getValue(cabPath("CabPosition")).toString().getDoubleValue();dragMicDistance=owner.document.getValue(cabPath("CabDistance")).toString().getDoubleValue();}
            repaint();
            if (isDelayTap())
                tapAt (event.eventTime.toMilliseconds());
            if (kind == "comboBox")
                showChoices();
            if (kind == "threeWayImageSwitch")
            {
                const auto fraction = horizontal ? event.position.x / getWidth() : 1.0f - event.position.y / getHeight();
                setNumeric (juce::jlimit (0, 2, static_cast<int> (fraction * 3.0f)));
            }
        }

        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (! clickable || binding.readOnly || ! isEnabled()) return;
            if(kind=="micView"){
                const auto p=juce::jlimit(0.,1.,dragMicPosition+(name=="leftMicView"?-1.:1.)*event.getDistanceFromDragStartX()/90.);
                const auto d=juce::jlimit(0.,1.,dragMicDistance+event.getDistanceFromDragStartY()/70.);
                owner.document.setValue(cabPath("CabPosition"),p);owner.document.setValue(cabPath("CabDistance"),d);owner.refreshFromDocument();
                if(owner.onParameterEdited)owner.onParameterEdited(cabPath("CabPosition"));return;
            }
            if (! pressed) return;
            const auto pointerDisplacement = event.position - event.mouseDownPosition;
            const auto fine = optionDrag (event.mods);
            if (fine != fineDragActive)
            {
                dragAnchor = lastDragDisplacement;
                dragStartValue = proportion();
                dragStartParameterValue = value();
                movedDuringDrag = false;
                fineDragActive = fine;
                fineDragUsed = true;
            }
            lastDragDisplacement = pointerDisplacement;
            const auto displacement = pointerDisplacement - dragAnchor;
            constexpr double fineScale = 240.0 / 1600.0;
            if (kind == "imageSlider")
            {
                const auto travel = juce::jmax (1, horizontal ? getWidth() - handleWidth : getHeight() - handleHeight);
                const auto offset = horizontal ? displacement.x : -displacement.y;
                const auto delta = fine ? offset * fineScale : static_cast<double> (juce::roundToInt (offset));
                dragByProportion ((inverted ? -delta : delta) / travel, positionsOnTrackClick || fineDragUsed, ! fine);
                return;
            }
            if (kind != "rotaryFilmStripKnob" && kind != "pluginKnob" && kind != "numberEditor") return;
            if ((name == "modSpeedKnob" || name == "modIntensityKnob") && (fine || ! event.mods.isAnyModifierKeyDown()))
            {
                if (fine)
                {
                    dragByProportion ((displacement.y - displacement.x) / 250.0 * fineScale, true, false);
                    return;
                }
                // Prepared Asato MOD snapshots use a 250-point normalized
                // travel. Keep the fractional points and both float roundings.
                const auto delta = (displacement.x - displacement.y) / 250.0f;
                const auto start = static_cast<float> (dragStartValue);
                const auto next = juce::jlimit (0.0f, 1.0f, start - delta);
                if (static_cast<float> (proportion()) != next)
                    setProportion (next == start ? dragStartValue : static_cast<double> (next), false);
                return;
            }
            const auto delta = fine ? displacement.y : static_cast<double> (juce::roundToInt (displacement.y));
            const auto sensitivity = fine || event.mods.isShiftDown() ? 1600.0 : 240.0;
            dragByProportion (-delta / sensitivity, true, ! fine);
        }

        void mouseUp (const juce::MouseEvent& event) override
        {
            const bool wasPressed = pressed;
            pressed = false;
            repaint();
            if (isDelayTap()) return;
            if (! wasPressed || event.mods.isPopupMenu() || event.mouseWasDraggedSinceMouseDown()) return;
            activate();
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            if (! isInteractive() || ! std::isfinite (wheel.deltaY) || wheel.deltaY == 0.0f || (kind != "rotaryFilmStripKnob" && kind != "threeWayImageSwitch"
                && kind != "imageSlider" && kind != "pluginKnob" && kind != "numberEditor")) return;
            if (const auto* spec = owner.specFor (binding.path))
                if (spec->hasRange && spec->maximum > spec->minimum && spec->enumValues.empty()
                    && ! spec->type.containsIgnoreCase ("int") && ! isBoolean())
                {
                    // Fractional wheel motion is independent of the declared
                    // keyboard interval. Preserve the current preset residue.
                    setProportion (proportion() + static_cast<double> (wheel.deltaY) * 0.15, false);
                    return;
                }
            setNumeric (numericValue() + (wheel.deltaY >= 0.0f ? binding.step : -binding.step));
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            resetToDeclaredDefault();
        }

        bool matchesEditableParameter (const juce::String& path) const
        {
            return binding.path == path && isInteractive();
        }

        bool canResetToDeclaredDefault() const
        {
            const auto* spec = owner.specFor (binding.path);
            return isInteractive() && spec != nullptr && spec->hasDeclaredDefault;
        }

        bool resetToDeclaredDefault()
        {
            if (! canResetToDeclaredDefault()) return false;
            return setValue (owner.specFor (binding.path)->defaultValue);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (! isInteractive() || editor != nullptr || duplicateAction) return false;
            if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
            {
                if (kind == "comboBox") { showChoices(); return true; }
                if (isPressControl()) { activate(); return true; }
            }
            if (key.getKeyCode() == juce::KeyPress::F10Key && key.getModifiers().isShiftDown())
            { if (owner.onParameterContext) owner.onParameterContext (binding.path, *this); return true; }
            const auto range = accessibleRange();
            if (! range.isValid()) return false;
            if (key == juce::KeyPress::homeKey) { setNumeric (range.getMinimumValue()); return true; }
            if (key == juce::KeyPress::endKey) { setNumeric (range.getMaximumValue()); return true; }
            // Relative steps retain fractional preset values. The observed
            // MOD controls use the same interval with Shift; leave command
            // shortcuts to their existing application/system handlers.
            const auto modifiers = key.getModifiers();
            const bool arrowModifiers = ! modifiers.isCtrlDown() && ! modifiers.isAltDown() && ! modifiers.isCommandDown();
            const auto code = key.getKeyCode();
            if (arrowModifiers && (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey))
            { setNumeric (numericValue() + range.getInterval(), false); return true; }
            if (arrowModifiers && (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey))
            { setNumeric (numericValue() - range.getInterval(), false); return true; }
            return false;
        }

    private:
        bool isInteractive() const
        {
            return clickable && ! binding.readOnly && isEnabled() && binding.path.isNotEmpty()
                && kind != "textLabel" && kind != "image" && kind != "drawableImage" && kind != "view"
                && kind != "barMeter" && kind != "parameterValueMeter" && kind != "opacityModulatedMeter";
        }
        bool isToggleControl() const
        {
            return binding.kind == "buttonOnOffControl" || binding.kind == "momentaryButtonOnOffControl";
        }
        bool isPressControl() const
        {
            return isToggleControl() || binding.kind == "buttonRadioControl" || binding.kind == "tapTempoControl"
                || binding.kind == "enumDecrement" || binding.kind == "enumIncrement";
        }
        bool isDelayTap() const
        {
            return binding.kind == "tapTempoControl" && name == "delayTapButton";
        }
        bool isBoolean() const
        {
            const auto* spec = owner.specFor (binding.path);
            return spec != nullptr && spec->type.containsIgnoreCase ("bool");
        }
        bool isEqCutoff() const
        {
            return owner.sectionId.startsWith ("eq-") && (name.startsWith ("hpf") || name.startsWith ("lpf"));
        }
        bool isCleanLowPass() const
        {
            return binding.path == "/parameters/eqParameters/cleanEQ:cleanEQLpf";
        }
        bool isRadioControl() const { return binding.kind == "buttonRadioControl"; }
        bool isRadioChecked() const { return numericValue() == binding.radioValue; }
        static bool enumValueMatches (const juce::String& declared, const juce::String& stored)
        {
            if (declared == stored) return true;
            // Presets store model values as strings. A radio/slider writes a
            // double, so JUCE serialises a declared "2" as "2.0". Compare fully
            // parsed finite numbers exactly; unrelated strings must not become 0.
            const auto parse = [] (const juce::String& text, double& number)
            {
                const auto trimmed = text.trim();
                const auto* start = trimmed.toRawUTF8();
                char* end = nullptr;
                number = std::strtod (start, &end);
                return end != start && *end == '\0' && std::isfinite (number);
            };
            double a = 0.0, b = 0.0;
            return parse (declared, a) && parse (stored, b) && a == b;
        }
        juce::String radioChoice() const
        {
            if (const auto* spec = owner.specFor (binding.path))
                for (const auto& item : spec->enumValues)
                    if (enumValueMatches (item.first, juce::String (binding.radioValue)))
                        return localizedParameterChoice (item.second);
            if (literal.isNotEmpty()) return localizedParameterChoice (literal);
            return uiText ("Option ", "Opção ") + juce::String (juce::roundToInt (binding.radioValue) + 1);
        }
        juce::String accessibleTitle() const
        {
            if (binding.path == "/:selectedMode")
                return name == "monoButton" ? uiText ("Mono input", "Entrada mono") : uiText ("Stereo input", "Entrada estéreo");
            auto result = owner.specFor (binding.path) != nullptr
                ? localizedParameterName (owner.specFor (binding.path)->name) : name;
            if (isRadioControl()) result += ": " + radioChoice();
            if (binding.kind == "enumDecrement") result = uiText ("Previous microphone: ", "Microfone anterior: ") + result;
            if (binding.kind == "enumIncrement") result = uiText ("Next microphone: ", "Próximo microfone: ") + result;
            if (binding.kind == "tapTempoControl") result = uiText ("Tap tempo: ", "Marcar tempo: ") + result;
            return result;
        }
        juce::String accessibleValueText() const
        {
            if (isRadioControl()) return isRadioChecked() ? uiText ("Selected", "Selecionado") : uiText ("Not selected", "Não selecionado");
            if (isBoolean()) return booleanValue() ? uiText ("On", "Ativado") : uiText ("Off", "Desativado");
            if (binding.path == "/:selectedMode") return numericValue() == 0.0 ? "Mono" : uiText ("Stereo", "Estéreo");
            if (const auto* spec = owner.specFor (binding.path))
                for (const auto& item : spec->enumValues)
                    if (enumValueMatches (item.first, value().toString())) return localizedParameterChoice (item.second);
            if (isEqCutoff())
                if (const auto* spec = owner.specFor (binding.path))
                    if (name.startsWith ("hpf") ? numericValue() <= spec->minimum : numericValue() >= spec->maximum)
                        return uiText ("Off", "Desligado");
            // A button's printed label (e.g. TAP) is its action, not its value.
            return literal.isNotEmpty() ? value().toString() : displayText();
        }
        using AccessibleRange = juce::AccessibilityValueInterface::AccessibleValueRange;
        AccessibleRange accessibleRange() const
        {
            if (isBoolean() || binding.path == "/:selectedMode") return { { 0.0, 1.0 }, 1.0 };
            if (const auto* spec = owner.specFor (binding.path))
            {
                if (spec->enumValues.size() > 1) return { { 0.0, double (spec->enumValues.size() - 1) }, 1.0 };
                if (spec->hasRange && spec->maximum > spec->minimum) return { { spec->minimum, spec->maximum }, binding.step };
            }
            return {};
        }
        void showChoices()
        {
            if (! isInteractive()) return;
            juce::PopupMenu menu;
            if (const auto* spec = owner.specFor (binding.path))
                for (std::size_t i = 0; i < spec->enumValues.size(); ++i)
                    menu.addItem (int (i + 1), spec->enumValues[i].second == "Custom IR"
                        ? uiText ("Custom IR (.wav)…", "IR próprio (.wav)…") : localizedParameterChoice (spec->enumValues[i].second),
                        spec->enumValues[i].second != "Custom IR" || bool (owner.onCustomIRRequested), numericValue() == double (i));
            juce::Component::SafePointer<Control> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int result)
            {
                if (safe == nullptr || result <= 0) return;
                if (result == 11 && safe->binding.path.endsWith ("MicType") && safe->owner.onCustomIRRequested)
                    safe->owner.onCustomIRRequested (safe->binding.path);
                else safe->setNumeric (result - 1);
            });
        }
        void activate()
        {
            if (! isInteractive()) return;
            if (binding.kind == "buttonRadioControl") setNumeric (binding.radioValue);
            else if (binding.kind == "enumDecrement" || binding.kind == "enumIncrement")
                setNumeric (numericValue() + (binding.kind == "enumIncrement" ? 1.0 : -1.0));
            else if (binding.kind == "tapTempoControl") tapAt (juce::Time::currentTimeMillis());
            else if (isToggleControl())
            {
                const auto* spec = owner.specFor (binding.path);
                if (binding.path=="/:selectedMode"||(spec != nullptr && ! spec->enumValues.empty())) setNumeric (numericValue() == 0.0 ? 1.0 : 0.0);
                else setValue (juce::var (! booleanValue()));
            }
        }

        void tapAt (std::int64_t eventMilliseconds)
        {
            if (const auto* spec = owner.specFor (binding.path); spec != nullptr && spec->hasRange)
            {
                tapState.minimumBpm = static_cast<float> (spec->minimum);
                tapState.maximumBpm = static_cast<float> (spec->maximum);
            }
            const auto event = dsp::timefx::tape::tap::tapGuiAtMilliseconds (tapState, eventMilliseconds);
            // Tap tempo publishes the estimator's float value directly.
            if (event.publish) setValue (static_cast<double> (event.beatsPerMinute));
        }

        class ControlAccessibilityHandler final : public juce::AccessibilityHandler
        {
            class Value final : public juce::AccessibilityValueInterface
            {
            public:
                explicit Value (Control& c) : control (c) {}
                bool isReadOnly() const override { return ! control.isInteractive() || control.isRadioControl(); }
                double getCurrentValue() const override { return control.isRadioControl() ? (control.isRadioChecked() ? 1.0 : 0.0) : control.numericValue(); }
                juce::String getCurrentValueAsString() const override { return control.accessibleValueText(); }
                void setValue (double number) override { if (! isReadOnly()) control.setNumeric (number); }
                void setValueAsString (const juce::String& text) override { if (! isReadOnly()) control.applyText (text); }
                AccessibleValueRange getRange() const override { return control.isRadioControl() ? AccessibleValueRange{} : control.accessibleRange(); }
            private:
                Control& control;
            };
            static juce::AccessibilityActions actionsFor (Control& c)
            {
                auto actions = juce::AccessibilityActions().addAction (juce::AccessibilityActionType::focus,
                    [&c] { if (c.isInteractive() && c.getPeer() != nullptr) c.grabKeyboardFocus(); });
                if (c.isPressControl())
                    actions.addAction (juce::AccessibilityActionType::press, [&c] { c.activate(); });
                if (c.isToggleControl())
                    actions.addAction (juce::AccessibilityActionType::toggle, [&c] { c.activate(); });
                if (c.kind == "comboBox")
                {
                    actions.addAction (juce::AccessibilityActionType::press, [&c] { c.showChoices(); });
                    actions.addAction (juce::AccessibilityActionType::showMenu, [&c] { c.showChoices(); });
                }
                else
                    actions.addAction (juce::AccessibilityActionType::showMenu,
                        [&c] { if (c.isInteractive() && c.owner.onParameterContext) c.owner.onParameterContext (c.binding.path, c); });
                return actions;
            }
            static juce::AccessibilityRole roleFor (const Control& c)
            {
                if (c.kind == "comboBox") return juce::AccessibilityRole::comboBox;
                if (c.binding.kind == "buttonRadioControl") return juce::AccessibilityRole::radioButton;
                if (c.isToggleControl()) return juce::AccessibilityRole::toggleButton;
                return c.isPressControl() ? juce::AccessibilityRole::button : juce::AccessibilityRole::slider;
            }
        public:
            explicit ControlAccessibilityHandler (Control& c)
                : juce::AccessibilityHandler (c, roleFor (c), actionsFor (c), Interfaces { std::make_unique<Value> (c) }), control (c) {}
            juce::String getTitle() const override { return control.accessibleTitle(); }
            juce::String getHelp() const override
            {
                if (control.isRadioControl())
                    return uiText ("Press Space or Return to select ", "Pressione Espaço ou Enter para selecionar ") + control.accessibleTitle() + ".";
                return control.kind == "comboBox" ? uiText ("Press Space or Return to choose the microphone. Use the arrow keys to change the selection.", "Pressione Espaço ou Enter para escolher o microfone. Use as setas para mudar a seleção.")
                    : control.isPressControl() ? uiText ("Press Space or Return to activate.", "Pressione Espaço ou Enter para acionar.")
                    : uiText ("Use the arrow keys to adjust, Home for minimum and End for maximum. Shift+F10 opens MIDI actions.", "Use as setas para ajustar, Home para o mínimo e End para o máximo. Shift+F10 abre as ações MIDI.");
            }
            juce::AccessibleState getCurrentState() const override
            {
                auto state = juce::AccessibilityHandler::getCurrentState();
                if (control.isToggleControl() || control.binding.kind == "buttonRadioControl")
                {
                    state = state.withCheckable();
                    const bool checked = control.binding.kind == "buttonRadioControl"
                        ? control.numericValue() == control.binding.radioValue
                        : control.isBoolean() ? control.booleanValue() : control.numericValue() != 0.0;
                    if (checked) state = state.withChecked();
                }
                return state;
            }
        private:
            Control& control;
        };

        void updateTapLightTimer (bool completingPulse = false)
        {
            const auto bpm = static_cast<float> (numericValue());
            // The declared public domain is 40..240 BPM. Keep malformed state
            // away from float-to-int conversion; this is a visual timer only.
            if (! std::isfinite (bpm) || bpm < 40.0f || bpm > 240.0f)
            {
                stopTimer();
                tapLightOn = false;
                return;
            }
            // Original GUI 1418e8440 uses these three float operations, then
            // rounds the positive half-beat to an integer timer interval.
            const auto halfBeat = ((60.0f / bpm) * 0.5f) * 1000.0f;
            const auto interval = static_cast<int> (std::round (halfBeat));
            // Let the pending half-beat finish. Adopt the new interval as
            // that edge is delivered, instead of restarting from the BPM edit.
            if (! isTimerRunning() || (completingPulse && getTimerInterval() != interval))
                startTimer (interval);
        }

        void timerCallback() override
        {
            updateTapLightTimer (true);
            if (isTimerRunning()) tapLightOn = ! tapLightOn;
            repaint();
        }

        RecoveredProductView& owner;
        Binding binding;
        juce::String kind, name;
        juce::String baseLiteral, literal, suffix, presentedText, lastAccessibleValue;
        std::unique_ptr<juce::TextEditor> editor;
        float textHeight = 14.f;
        juce::Rectangle<int> referenceBounds;
        bool referenceVisible = true;
        AppearancePlacement ownPlacement;
        juce::Justification justification { juce::Justification::centred };
        int handleWidth = 60, handleHeight = 60;
        bool duplicateAction = false;
        bool horizontal = true, pressed = false, clickable = false, inverted = false;
        bool tapLightOn = false;
        double dragStartValue = 0.0;
        juce::var dragStartParameterValue;
        juce::Point<float> lastDragDisplacement, dragAnchor;
        bool fineDragActive = false, fineDragUsed = false;
        bool movedDuringDrag = false, positionsOnTrackClick = false;
        float meterPeak()const noexcept{return name.startsWith("input")?(name.endsWith("L")?owner.inputL:name.endsWith("R")?owner.inputR:owner.inputLevel):(name.endsWith("L")?owner.outputL:name.endsWith("R")?owner.outputR:owner.outputLevel);}
        double dragMicPosition=0.,dragMicDistance=0.;
        juce::String cabPath(const juce::String& property)const{return "/parameters/cabParameters:"+juce::String(getName().startsWith("left:")||name=="leftMicView"?"left":"right")+property;}
        dsp::timefx::tape::tap::GuiTapState tapState;

        void refreshLocaleText()
        {
            literal = baseLiteral;
            if (! owner.utilityChrome) return;
            if (name == "inputLabel") literal = uiText ("INPUT", "ENTRADA");
            else if (name == "outputLabel") literal = uiText ("OUTPUT", "SAÍDA");
            else if (name == "transposeLabel") literal = uiText ("PITCH", "TRANSPOR");
            else if (name == "stereoLabel") literal = uiText ("MODE", "MODO");
            else if (name == "stereoButton") literal = uiText ("Stereo", "Estéreo");
            else if (isPortuguese())
            {
                const std::pair<const char*, const char*> labels[] {
                    { "POSITION", "POSIÇÃO" }, { "DISTANCE", "DISTÂNCIA" }, { "MIC LEVEL", "NÍVEL MIC" },
                    { "ROOM SEND", "AMBIÊNCIA" }, { "LEVEL", "NÍVEL" }, { "PHASE", "FASE" }, { "OFF", "DESLIGADO" }
                };
                for (const auto& entry : labels)
                    if (literal == entry.first) { literal = juce::String::fromUTF8 (entry.second); break; }
            }
        }

        bool darkReverbFinish() const
        {
            return owner.sectionId == "postfx" && (name.startsWith ("rever") || name == "plateHallLabel" || name == "filterMeter");
        }
        juce::Colour ownInk() const
        { return darkReverbFinish() ? materials::colour (0xfff1eee4) : reloadedLook::text(); }
        juce::Colour ownAccent() const
        { return owner.sectionId == "postfx" && ! getName().startsWith ("global:") ? materials::orange() : reloadedLook::accent(); }
        juce::Colour ownTextColour() const
        {
            const bool display = name == "delayTimeMs" || name == "delayTimeNote" || name == "delayTempo"
                              || name == "globalDelayTempo" || (darkReverbFinish() && editor != nullptr);
            return display ? materials::colour (0xffdfebd1) : ownInk();
        }

        void paintReloaded (juce::Graphics& g)
        {
            const auto b = getLocalBounds().toFloat();
            const bool global = getName().startsWith ("global:");
            if (global && (name.startsWith ("inputClip") || name.startsWith ("outputClip")))
            { g.setColour (reloadedLook::accent()); g.fillRect (b); return; }
            if (kind == "pluginParameterTextEditor" || kind == "numberEditor" || kind == "image" || kind == "drawableImage") return;
            if (ownPlacement.buttonText.isNotEmpty())
            {
                const bool on = kind == "tapTempoLightButton" ? pressed || tapLightOn : isRadioControl() ? isRadioChecked() : booleanValue();
                const bool effectPower = name == "delayActive" || name == "reverbActive" || kind == "tapTempoLightButton";
                const auto metal = effectPower && on ? materials::orange().brighter (.2f)
                    : darkReverbFinish() ? materials::colour (0xff5e6260) : materials::colour (0xffe2d8bf);
                if (effectPower)
                {
                    materials::gradient (g, b.reduced (.5f), metal.brighter (.20f), metal.darker (.13f), 4.f);
                    g.setColour (on || isMouseOverOrDragging() ? ownAccent() : ownInk().withAlpha (.35f));
                    g.drawRoundedRectangle (b.reduced (.5f), 4.f, 1.f);
                }
                else
                {
                    const auto inset = b.reduced (1.f, 1.5f);
                    g.setColour (ownInk().withAlpha (pressed ? .20f : .16f));
                    g.fillRoundedRectangle (inset.translated (0.f, 1.f), 5.f);
                    materials::gradient (g, inset, metal.brighter (pressed ? .025f : .16f),
                                         metal.darker (isMouseOverOrDragging() ? .08f : .14f), 5.f);
                    materials::rim (g, inset.reduced (.5f), 4.5f, juce::Colours::white.withAlpha (.55f),
                                    ownInk().withAlpha (.46f), .8f);
                }
                materials::lamp (g, { b.getRight() - 16.f, b.getCentreY() - 4.f, 8.f, 8.f }, on ? 1.f : 0.f);
                g.setColour (effectPower && on ? reloadedLook::text() : ownInk());
                g.setFont (faceplateFont (13.5f));
                g.drawFittedText (ownPlacement.buttonText, b.reduced (7.f, 2.f).withTrimmedRight (13.f).toNearestInt(),
                                  juce::Justification::centred, 1, .8f);
                return;
            }
            if (name == "delayVUMeter")
            {
                g.setColour (materials::colour (0xff253529)); g.fillRoundedRectangle (b, 2.f);
                g.setColour (materials::orange()); g.fillRoundedRectangle (b.reduced (2.f).withWidth (float ((b.getWidth() - 4.f) * proportion())), 1.f);
                g.setColour (reloadedLook::line()); g.drawRoundedRectangle (b.reduced (.5f), 2.f, 1.f); return;
            }
            if (kind == "rotaryFilmStripKnob" || kind == "pluginKnob")
            {
                const int style = global ? 0 : owner.sectionId == "pedals" ? 1
                    : name == "delayBassKnob" || name == "delayTrebleKnob" ? 4 : darkReverbFinish() ? 3 : 2;
                materials::knob (g, owner.materialTextures(), b, proportion(), isMouseOverOrDragging(), style); return;
            }
            if (kind == "view")
            {
                g.setColour (global ? reloadedLook::line().withAlpha (.26f) : reloadedLook::panel());
                g.fillRect (b);
                return;
            }
            if (kind == "micView")
            {
                const bool left = name == "leftMicView";
                const auto position = juce::jlimit (0., 1., owner.document.getValue (cabPath ("CabPosition")).toString().getDoubleValue());
                const auto distance = juce::jlimit (0., 1., owner.document.getValue (cabPath ("CabDistance")).toString().getDoubleValue());
                const auto centre = b.getCentre().translated (float ((left ? 1. : -1.) * (.5 - position) * 90.),
                                                               float ((distance - .5) * 70.));
                const auto active = owner.document.getValue (cabPath ("CabActive")).toString();
                const float opacity = active == "false" || active == "0" ? .32f : 1.f;
                const float length = 87.f - float (distance) * 13.f;
                const auto capsule = juce::Rectangle<float> (length * .27f, length).withCentre (centre);
                const auto rotation = juce::AffineTransform::rotation (left ? .63f : -.63f, centre.x, centre.y);
                const auto plug = capsule.getBottomLeft().translated (capsule.getWidth() * .5f, -2.f).transformedBy (rotation);
                juce::Path cable;
                cable.startNewSubPath (plug);
                cable.cubicTo (plug.x + (left ? -13.f : 13.f), plug.y + 18.f,
                               plug.x + (left ? -21.f : 21.f), plug.y + 27.f,
                               plug.x + (left ? -42.f : 42.f), b.getBottom() + 1.f);
                g.setColour (materials::colour (0xff1a2029).withAlpha (.84f * opacity));
                g.strokePath (cable, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));

                juce::Graphics::ScopedSaveState state (g);
                g.addTransform (rotation);
                g.setColour (juce::Colours::black.withAlpha (.25f * opacity));
                g.fillRoundedRectangle (capsule.translated (2.f, 4.f), 6.f);
                const auto& microphone = owner.materialTextures().microphone;
                if (microphone.isValid())
                {
                    g.setOpacity (opacity);
                    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                    g.drawImage (microphone, capsule);
                }
                else
                    materials::gradient (g, capsule, materials::colour (0xffd9d4c4).withAlpha (opacity),
                                         materials::colour (0xff3a423e).withAlpha (opacity), 5.f);
                return;
            }
            if (kind == "imageSlider")
            {
                const auto ratio = inverted ? 1. - proportion() : proportion();
                const float hw = juce::jmin (float (handleWidth), b.getWidth() - 6.f);
                const float hh = juce::jmin (float (handleHeight), b.getHeight() - 4.f);
                const float x = horizontal ? float (ratio * (b.getWidth() - hw)) : (b.getWidth() - hw) * .5f;
                const float y = horizontal ? (b.getHeight() - hh) * .5f : float ((1. - ratio) * (b.getHeight() - hh));
                const auto slot = horizontal
                    ? juce::Rectangle<float> (hw * .5f, b.getCentreY() - 2.8f,
                                              juce::jmax (1.f, b.getWidth() - hw), 5.6f)
                    : juce::Rectangle<float> (b.getCentreX() - 2.8f, hh * .5f, 5.6f,
                                              juce::jmax (1.f, b.getHeight() - hh));
                materials::gradient (g, slot, materials::colour (0xff22282b),
                                     materials::colour (0xff080b0f), 2.4f);
                materials::rim (g, slot.reduced (.65f), 1.75f,
                                juce::Colours::black.withAlpha (.58f),
                                juce::Colours::white.withAlpha (.43f), .8f);
                auto thumb = juce::Rectangle<float> (x, y, hw, hh).reduced (1.f, hh * .21f);
                if (! horizontal)
                    thumb = thumb.withSizeKeepingCentre (juce::jmin (thumb.getWidth(), 29.f), thumb.getHeight());
                const auto tint = name == "reverbLcfSlider" || name == "reverbHcfSlider"
                                      ? materials::colour (0xffcc7b37) : materials::colour (0xffd9d4c0);
                g.setColour (juce::Colours::black.withAlpha (.32f));
                g.fillRoundedRectangle (thumb.translated (.7f, 2.f).expanded (.6f), 3.f);
                materials::metal (g, owner.materialTextures(), thumb, tint, .72f, 3.f);
                materials::rim (g, thumb.reduced (.6f), 2.4f, juce::Colours::white.withAlpha (.67f),
                                tint.darker (.66f).withAlpha (.9f), .9f);
                g.setColour (materials::colour (0xff4a433b));
                if (horizontal) g.drawVerticalLine (juce::roundToInt (thumb.getCentreX()), thumb.getY() + 2.f, thumb.getBottom() - 2.f);
                else g.drawHorizontalLine (juce::roundToInt (thumb.getCentreY()), thumb.getX() + 2.f, thumb.getRight() - 2.f);
                return;
            }
            if (kind == "barMeter" || kind == "parameterValueMeter")
            {
                g.setColour (darkReverbFinish() ? materials::colour (0xff263329) : reloadedLook::panel()); g.fillRect (b);
                g.setColour ((darkReverbFinish() ? materials::colour (0xffc9d4bd) : ownAccent()).withAlpha (.75f));
                if (kind == "barMeter")
                {
                    const auto peak = meterPeak();
                    const float amount = peak > 0.f ? juce::jlimit (0.f, 1.f, (20.f * std::log10 (peak) + 60.f) / 60.f) : 0.f;
                    g.fillRect (b.withTop (b.getBottom() - amount * b.getHeight()));
                }
                else if (name == "filterMeter")
                {
                    const auto low = owner.document.getValue ("/parameters/fxParameters/reverb:reverbLowCut").toString().getDoubleValue();
                    const auto high = owner.document.getValue ("/parameters/fxParameters/reverb:reverbHighCut").toString().getDoubleValue();
                    const auto a = juce::jlimit (0., 1., std::log (juce::jmax (20., low) / 20.) / std::log (250.));
                    const auto z = juce::jlimit (a, 1., std::log (juce::jmax (20., high) / 20.) / std::log (250.));
                    g.fillRect (juce::Rectangle<float> (float (a * getWidth()), 1.f, float ((z - a) * getWidth()), float (getHeight() - 2)));
                }
                else if (binding.path.isNotEmpty()) g.fillRect (b.reduced (1.f).withWidth (float (juce::jmax (0, getWidth() - 2) * proportion())));
                g.setColour (reloadedLook::line()); g.drawRect (b, 1.f);
                return;
            }
            if (kind == "pluginSwitch" || kind == "drawableSwitch")
            {
                const bool vertical = b.getHeight() > b.getWidth();
                const auto pill = global && vertical ? b.reduced (2.f, 1.5f) : b.reduced (1.f);
                const bool on = booleanValue();
                const auto radius = juce::jmin (pill.getWidth(), pill.getHeight()) * .5f;
                if (global)
                {
                    g.setColour (on && ! vertical ? reloadedLook::text() : juce::Colour (0xffe3e9f8));
                    g.fillRoundedRectangle (pill, radius);
                    g.setColour (reloadedLook::text().withAlpha (on && ! vertical ? .67f : .37f));
                    g.drawRoundedRectangle (pill.reduced (.5f), radius - .5f, 1.f);
                }
                else
                {
                    g.setColour (on ? reloadedLook::accent().withAlpha (.7f) : reloadedLook::line());
                    g.fillRoundedRectangle (pill, radius);
                }
                const float size = juce::jmin (pill.getWidth(), pill.getHeight()) - 4.f;
                g.setColour (on && (! global || ! vertical) ? reloadedLook::base() : reloadedLook::text());
                const float x = vertical ? pill.getCentreX() - size * .5f : on ? pill.getRight() - size - 2.f : pill.getX() + 2.f;
                const float y = vertical ? on ? pill.getY() + 2.f : pill.getBottom() - size - 2.f : pill.getCentreY() - size * .5f;
                g.fillEllipse (x, y, size, size);
                return;
            }
            if (kind == "opacityModulatedMeter" || name.startsWith ("activeHeadsLed"))
            {
                double brightness = numericValue();
                if (name == "modulationLED")
                {
                    if (owner.modulationMeterAvailable) brightness = owner.modulationMeterValue;
                    const auto active = owner.document.getValue ("/parameters/pedalParameters/mod:modActive").toString();
                    if (active != "true" && active != "1") brightness = 0.;
                }
                else if (name.startsWith ("activeHeadsLed"))
                {
                    constexpr int mask[] { 4, 1, 2, 3 };
                    const int mode = juce::jlimit (0, 3, owner.document.getValue ("/parameters/fxParameters/delay:delayModeSelector").toString().getIntValue());
                    brightness = (mask[mode] & (1 << (name.getTrailingIntValue() - 1))) != 0 ? 1. : 0.;
                }
                materials::lamp (g, b, float (juce::jlimit (0., 1., brightness))); return;
            }
            if (kind == "threeWayImageSwitch")
            {
                const auto selected = juce::jlimit (0, 2, int (std::lround (numericValue())));
                for (int i = 0; i < 3; ++i)
                {
                    g.setColour (i == selected ? reloadedLook::accent() : reloadedLook::line());
                    const auto centre = horizontal ? juce::Point<float> (b.getWidth() * float (i * 2 + 1) / 6.f, b.getCentreY())
                                                   : juce::Point<float> (b.getCentreX(), b.getHeight() * float (5 - i * 2) / 6.f);
                    g.fillEllipse (centre.x - 3.f, centre.y - 3.f, 6.f, 6.f);
                }
                return;
            }
            if (kind == "tapTempoLightButton" || kind == "imageButton" || kind == "drawableButton")
            {
                const bool on = kind == "tapTempoLightButton" ? pressed || tapLightOn : booleanValue();
                if (kind == "imageButton" && name.endsWithIgnoreCase ("LED"))
                {
                    materials::lamp (g, b, on ? 1.f : 0.f); return;
                }
                if (owner.sectionId == "pedals" && name.endsWith ("ActiveSwitch"))
                { materials::stomp (g, owner.materialTextures(), b, on); return; }
                g.setColour (reloadedLook::base()); g.fillRoundedRectangle (b.reduced (1.f), 4.f);
                g.setColour (on ? reloadedLook::accent() : reloadedLook::line());
                g.drawRoundedRectangle (b.reduced (1.f), 4.f, 1.f);
                if (name.containsIgnoreCase ("previous") || name.containsIgnoreCase ("next"))
                {
                    g.setFont (uiFont (16.f));
                    g.drawText (name.containsIgnoreCase ("previous") ? "<" : ">", b, juce::Justification::centred, false);
                }
                else
                {
                    const float radius = juce::jmin (b.getWidth(), b.getHeight()) * .23f;
                    const auto centre = b.getCentre().translated (0.f, -8.f);
                    g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2.f, radius * 2.f, 2.f);
                    g.drawLine (centre.x, centre.y - radius - 4.f, centre.x, centre.y - radius * .25f, 2.5f);
                    if (b.getHeight() > 60.f)
                    {
                        g.setColour (on ? reloadedLook::accent() : reloadedLook::muted());
                        g.setFont (faceplateFont (12.f));
                        g.drawText (on ? uiText ("ON", "ATIVADO") : uiText ("OFF", "DESLIGADO"),
                            b.withY (b.getBottom() - 23.f).withHeight (17.f), juce::Justification::centred, false);
                    }
                }
                return;
            }
            if (kind == "textLabel" || kind == "textButton" || kind == "textIconButton" || kind == "comboBox")
            {
                const bool button = kind != "textLabel";
                const bool selected = isRadioControl() ? numericValue() == binding.radioValue : isBoolean() && booleanValue();
                const bool ampMode = name == "normalModeButton" || name == "thickModeButton" || name == "thickerModeButton";
                const bool over = isMouseOverOrDragging();
                if (ampMode)
                {
                    const auto inset = b.reduced (1.5f, 1.5f);
                    if (selected)
                    {
                        materials::gradient (g, inset, materials::colour (0xffeee2cb), materials::colour (0xffd4bc99), 4.f);
                        materials::rim (g, inset.reduced (.4f), 3.6f, juce::Colours::white.withAlpha (.68f),
                                        materials::colour (0xff493425).withAlpha (.46f), .75f);
                    }
                    else if (over)
                    {
                        g.setColour (ownInk().withAlpha (.08f));
                        g.fillRoundedRectangle (inset, 4.f);
                    }
                }
                else if (global && button)
                {
                    if (over)
                    {
                        g.setColour (ownInk().withAlpha (.08f));
                        g.fillRoundedRectangle (b.reduced (.5f), 5.f);
                    }
                }
                else if (kind == "comboBox")
                {
                    materials::gradient (g, b.reduced (.5f), juce::Colour (0xfff6f7fa), juce::Colour (0xffe2e6ee), 6.f);
                    g.setColour (ownInk().withAlpha (over ? .58f : .28f));
                    g.drawRoundedRectangle (b.reduced (.5f), 6.f, 1.f);
                }
                else if (button)
                {
                    g.setColour (selected ? ownAccent().withAlpha (.18f) : ownInk().withAlpha (.04f));
                    g.fillRoundedRectangle (b.reduced (.5f), 4.f);
                    g.setColour (over || selected ? ownAccent() : ownInk().withAlpha (.4f));
                    g.drawRoundedRectangle (b.reduced (.5f), 4.f, 1.f);
                }
                auto text = displayText();
                if (isRadioControl())
                    if (const auto* spec = owner.specFor (binding.path))
                        for (const auto& option : spec->enumValues)
                            if (enumValueMatches (option.first, juce::String (binding.radioValue)))
                                text = option.second == "Thicker" && b.getWidth() < 90.f && isPortuguese()
                                    ? juce::String ("Mais corpo") : localizedParameterChoice (option.second);
                if (kind == "textButton" && literal.isEmpty() && ! isRadioControl()) return;
                g.setColour (! global && selected && ! ampMode ? ownAccent() : ownInk());
                const auto height = global ? juce::jlimit (13.2f, 14.4f, textHeight) : 14.f;
                const bool caps = text == text.toUpperCase();
                auto font = ! global && kind == "textLabel" && caps ? faceplateFont (height)
                                                                    : uiFont (height, global || selected || kind == "textLabel");
                if (caps && global) font = font.withExtraKerningFactor (.028f);
                g.setFont (font);
                auto textBox = b.reduced (kind == "comboBox" ? 9.f : 1.f, 0.f);
                if (kind == "comboBox") textBox.removeFromRight (15.f);
                g.drawFittedText (text, textBox.toNearestInt(), justification, 1, .65f);
                if (kind == "comboBox")
                {
                    const auto x = b.getRight() - 10.f, y = b.getCentreY();
                    g.drawLine (x - 3.f, y - 1.5f, x, y + 1.5f, 1.f); g.drawLine (x, y + 1.5f, x + 3.f, y - 1.5f, 1.f);
                }
            }
        }

        juce::String displayText() const
        {
            if (literal.isNotEmpty()) return literal;
            const auto* spec = owner.specFor (binding.path);
            if (spec == nullptr) return value().toString();
            if (name.endsWith ("OffLabel") && isEqCutoff()
                && (name.startsWith ("hpf") ? numericValue() <= spec->minimum : numericValue() >= spec->maximum)) return uiText ("Off", "Desligado");
            for (const auto& item : spec->enumValues)
                if (enumValueMatches (item.first, value().toString()))
                {
                    const auto translated = localizedParameterChoice (item.second);
                    if (name != "plateHallLabel") return translated;
                    if (item.second == "Hall") return uiText ("HALL", "SALÃO");
                    return translated.toUpperCase();
                }
            const auto number = numericValue();
            if(getName().startsWith("global:")){
                if(name=="inputEditor"||name=="outputEditor"||name=="gateEditor")return juce::String(number,1)+" dB";
                if(name=="transposeEditor")return juce::String(juce::roundToInt(number))+" st";
                if(name=="doublerSpreadEditor")return juce::String(number,2)+" ms";
            }
            if (spec->textConversion == "percentage")
                return juce::String (juce::roundToInt (number * 100.0))
                     + (binding.path == "/parameters/pedalParameters/mod:modIntensity" ? " %" : "%");
            if (spec->textConversion == "pan") return number == 0.0 ? juce::String ("C") : juce::String (juce::roundToInt(std::abs(number))) + (number < 0 ? " L" : " R");
            if (spec->textConversion == "3decimals") return juce::String (number, 3);
            // Match the measured rate readout. Preset storage uses numericValue().
            if (spec->textConversion == "rate" && std::isfinite (number))
                return juce::String (static_cast<float> (number), 2) + " Hz";
            if (spec->textConversion == "seconds") return juce::String (number, 2) + " s";
            if (spec->textConversion == "levelDecibels")
            {
                auto level = juce::String (number, 1);
                if (binding.path == "/parameters/cabParameters:leftCabMicLevel"
                    || binding.path == "/parameters/cabParameters:rightCabMicLevel")
                {
                    if (level == "-0.0") level = "0.0";
                    else if (number > 0.0 && level != "0.0") level = "+" + level;
                }
                return level + " dB";
            }
            if (isCleanLowPass())
            {
                const auto decimals = number < 10000.0 ? 2 : 1;
                const auto hertzPerDigit = decimals == 2 ? 10.0 : 100.0;
                const auto rounded = std::round (number / hertzPerDigit) * hertzPerDigit;
                return juce::String (rounded / 1000.0, decimals) + " kHz";
            }
            if (spec->textConversion.startsWith ("frequency")) return spec->textConversion=="frequency1deckHz"&&number>=1000?juce::String(number/1000.,1)+" kHz":juce::String(juce::roundToInt(number))+" Hz";
            if (suffix.isNotEmpty()) return (binding.decimals>0?juce::String(number,binding.decimals):juce::String(juce::roundToInt(number)))+suffix;
            if (spec->textConversion == "ms") return juce::String (juce::roundToInt(number)) + " ms";
            return binding.decimals>0?juce::String(number,binding.decimals):binding.decimals==0?juce::String(juce::roundToInt(number)):value().toString();
        }

        void commitText()
        {
            if (editor == nullptr || editor->isReadOnly()) return;
            const auto text = editor->getText().trim();
            // Unchanged, rounded presentation must never rewrite the model's
            // higher precision value or mark the preset dirty on focus loss.
            if (text != presentedText.trim()) applyText (text);
            refreshEditorText();
        }

        void refreshEditorText()
        {
            if (editor == nullptr) return;
            presentedText = displayText();
            editor->setText (presentedText, false);
        }

        bool applyText (juce::String text)
        {
            if (! isInteractive()) return false;
            text = text.trim();
            const auto* spec = owner.specFor (binding.path);
            if (spec == nullptr || text.isEmpty()) return false;
            for (const auto& item : spec->enumValues)
                if (item.first.equalsIgnoreCase (text) || enumValueMatches (item.first, text) || item.second.equalsIgnoreCase (text)
                    || localizedParameterChoice (item.second).equalsIgnoreCase (text)) { setValue (item.first); return true; }
            const auto lower = text.toLowerCase();
            if (isBoolean())
            {
                if (lower == "true" || lower == "1" || lower == "ativado" || lower == "ligado") { setValue (true); return true; }
                if (lower == "false" || lower == "0" || lower == "desativado" || lower == "desligado" || lower == "off") { setValue (false); return true; }
                return false;
            }
            if (isEqCutoff() && (lower == "off" || lower == "desligado" || lower == "desativado"))
            { setNumeric (name.startsWith ("hpf") ? spec->minimum : spec->maximum, false); return true; }
            if (spec->textConversion == "pan" && (lower == "c" || lower == "centro")) { setNumeric (0.0, false); return true; }
            const auto numberText = text.replaceCharacter (',', '.');
            const auto* start = numberText.toRawUTF8();
            char* end = nullptr;
            auto number = std::strtod (start, &end);
            if (end == start || ! std::isfinite (number)) return false;
            const auto unit = juce::String::fromUTF8 (end).trim().toLowerCase();
            if (spec->textConversion == "pan")
            {
                if (unit == "l" || unit == "esq" || unit == "esquerda") number = -std::abs (number);
                else if (unit == "r" || unit == "dir" || unit == "direita") number = std::abs (number);
                else if (unit.isNotEmpty()) return false;
            }
            else if (spec->textConversion.startsWith ("frequency"))
            {
                const bool inCleanLowPassKilohertzRange = unit.isEmpty() && isCleanLowPass()
                    && number >= spec->minimum / 1000.0 && number <= spec->maximum / 1000.0;
                if (unit == "khz" || inCleanLowPassKilohertzRange) number *= 1000.0;
                else if (unit.isNotEmpty() && unit != "hz") return false;
            }
            else if (spec->textConversion == "percentage")
            {
                if (unit == "%") number /= 100.0;
                else if (unit.isNotEmpty()) return false;
            }
            else if (unit.isNotEmpty())
            {
                const auto expected = spec->textConversion == "rate" ? juce::String ("hz")
                    : spec->textConversion == "seconds" ? juce::String ("s")
                    : spec->textConversion == "levelDecibels" || (getName().startsWith ("global:") && (name == "inputEditor" || name == "outputEditor" || name == "gateEditor")) ? juce::String ("db")
                    : spec->textConversion == "ms" || name == "doublerSpreadEditor" ? juce::String ("ms")
                    : name == "transposeEditor" ? juce::String ("st") : suffix.trim().toLowerCase();
                if (unit != expected) return false;
            }
            // Direct text retains entered precision; mouse/arrow increments
            // keep their separate declarative incrementStep policy.
            setNumeric (number, false);
            return true;
        }

        juce::var value() const
        {
            auto v = binding.path=="/:selectedMode"?owner.inputModeValue():owner.document.getValue (binding.path);
            if (v.isVoid()) if (const auto* spec = owner.specFor (binding.path)) return spec->defaultValue;
            return v;
        }
        double numericValue() const { return isBoolean() ? (booleanValue() ? 1.0 : 0.0) : value().toString().getDoubleValue(); }
        bool booleanValue() const { const auto v = value().toString(); return v == "true" || v == "1"; }
        double proportion() const
        {
            if (const auto* spec = owner.specFor (binding.path))
            {
                if (spec->hasRange && spec->maximum > spec->minimum)
                    return std::pow(juce::jlimit(0.0,1.0,(numericValue()-spec->minimum)/(spec->maximum-spec->minimum)),spec->skew>0?spec->skew:1.0);
                if (spec->enumValues.size() > 1) return juce::jlimit (0.0, 1.0, numericValue() / (spec->enumValues.size() - 1));
            }
            return juce::jlimit (0.0, 1.0, numericValue());
        }
        void positionFaderOnTrackClick (float position)
        {
            const auto handle = horizontal ? handleWidth : handleHeight;
            const auto travel = juce::jmax (1, (horizontal ? getWidth() : getHeight()) - handle);
            const auto halfHandle = handle * 0.5;
            const auto increasesWithPosition = horizontal != inverted;
            const auto currentPosition = increasesWithPosition ? proportion() : 1.0 - proportion();
            const auto centre = halfHandle + currentPosition * travel;
            if (std::abs (position - centre) <= halfHandle)
                return; // Keep the grab offset when pressing the existing thumb.
            const auto point = juce::jlimit (0.0, 1.0, (position - halfHandle) / travel);
            setProportion (static_cast<float> (increasesWithPosition ? point : 1.0 - point), false);
        }

        static bool optionDrag (juce::ModifierKeys modifiers)
        {
           #if JUCE_MAC
            return modifiers.isAltDown();
           #else
            juce::ignoreUnused (modifiers);
            return false;
           #endif
        }

        void dragByProportion (double delta, bool preserveOrigin, bool snap)
        {
            if (delta == 0.0 && preserveOrigin)
            {
                if (movedDuringDrag && ! value().equalsWithSameType (dragStartParameterValue))
                    setValue (dragStartParameterValue);
                movedDuringDrag = false;
                return;
            }
            movedDuringDrag = true;
            setProportion (dragStartValue + delta, snap);
        }

        void setProportion (double ratio, bool snapIncrement = true)
        {
            if (const auto* spec = owner.specFor (binding.path))
            {
                if (spec->hasRange) { setNumeric(spec->minimum+std::pow(juce::jlimit(0.0,1.0,ratio),spec->skew>0?1.0/spec->skew:1.0)*(spec->maximum-spec->minimum),snapIncrement);return; }
                if (spec->enumValues.size() > 1) setNumeric (juce::jlimit (0.0, 1.0, ratio) * (spec->enumValues.size() - 1), snapIncrement);
            }
        }
        void setNumeric (double number, bool snapIncrement = true)
        {
            if (! isInteractive() || ! std::isfinite (number)) return;
            if (isBoolean()) { setValue (number >= 0.5); return; }
            if (const auto* spec = owner.specFor (binding.path))
            {
                if (spec->hasRange) number = juce::jlimit (spec->minimum, spec->maximum, number);
                if (! spec->enumValues.empty()) number = juce::jlimit (0.0, static_cast<double> (spec->enumValues.size() - 1), std::round (number));
                if (spec->type.containsIgnoreCase ("int") || ! spec->enumValues.empty()) number = std::round (number);
                if (snapIncrement && binding.step > 0.0)
                {
                    // At half-steps, use the modulation rate's engine precision.
                    const auto stepValue = spec->textConversion == "rate"
                        ? static_cast<double> (static_cast<float> (number)) : number;
                    number = std::round (stepValue / binding.step) * binding.step;
                }
                if (spec->hasRange) number = juce::jlimit (spec->minimum, spec->maximum, number);
            }
            setValue (number);
        }
        bool setValue (const juce::var& newValue)
        {
            if (! isInteractive()) return false;
            if (owner.document.setValue (binding.path, newValue).failed()) return false;
            owner.refreshFromDocument();
            if (owner.onParameterEdited) owner.onParameterEdited (binding.path);
            return true;
        }
    };

    const contracts::ParameterCatalog& catalog;
    contracts::PresetDocument& document;
    juce::File modelDirectory, assetDirectory;
    Canvas canvas;
    juce::String sectionId;
    juce::StringArray unresolved, gaps;
    std::vector<std::unique_ptr<juce::XmlElement>> roots;
    std::map<juce::String, juce::XmlElement*> styles;
    std::map<juce::String, contracts::ParameterSpec> extraSpecs;
    std::vector<std::unique_ptr<Control>> controls;
    std::unique_ptr<materials::Textures> ownTextures;
    juce::Image ownMaterialBackground, previousMaterialBackground;
    juce::String ownMaterialKey, previousMaterialKey;
    bool utilityChrome=false;
    bool modulationMeterAvailable=false;
    float modulationMeterValue=0.f;
    float inputLevel=0.f,outputLevel=0.f,inputL=0.f,inputR=0.f,outputL=0.f,outputR=0.f;

    const materials::Textures& materialTextures()
    {
        if (! ownTextures) ownTextures = std::make_unique<materials::Textures> (assetDirectory);
        return *ownTextures;
    }

    void paintReloadedSurface (juce::Graphics& g)
    {
        const auto cabinet = effectiveCabinetIndex (document);
        const auto key = sectionId + ":" + juce::String (cabinet) + (isPortuguese() ? ":pt" : ":en");
        if (! ownMaterialBackground.isValid() || ownMaterialKey != key)
        {
            // Keep the previously visited surface ready for a return trip.
            std::swap (ownMaterialBackground, previousMaterialBackground);
            std::swap (ownMaterialKey, previousMaterialKey);
            if (! ownMaterialBackground.isValid() || ownMaterialKey != key)
            {
                ownMaterialBackground = materials::background (materialTextures(), sectionId, cabinet);
                ownMaterialKey = key;
            }
        }
        g.drawImage (ownMaterialBackground, juce::Rectangle<float> (0.f, 0.f, 1024.f, 750.f));
    }

    void paintReloadedCaptions (juce::Graphics& g)
    {
        for (const auto& control : controls) control->paintReloadedCaption (g);
    }

    const juce::XmlElement* styleFor (const juce::String& name) const
    {
        const auto found = styles.find (name);
        return found != styles.end() ? found->second : nullptr;
    }

    std::unique_ptr<juce::XmlElement> resolvedStyle (const juce::String& name, int depth = 0) const
    {
        const auto* direct = styleFor (name);
        if (direct == nullptr || depth > 16) return {};
        auto resolved = direct->hasAttribute ("extend") ? resolvedStyle (direct->getStringAttribute ("extend"), depth + 1)
                                                        : std::unique_ptr<juce::XmlElement> {};
        if (resolved == nullptr) resolved = std::make_unique<juce::XmlElement> (direct->getTagName());
        for (int i = 0; i < direct->getNumAttributes(); ++i)
            resolved->setAttribute (direct->getAttributeName (i), direct->getAttributeValue (i));
        return resolved;
    }

    const contracts::ParameterSpec* specFor (const juce::String& path) const
    {
        if (const auto* exact = catalog.find (path)) return exact;
        const auto id = path.fromLastOccurrenceOf (":", false, false);
        const auto extra = extraSpecs.find (id);
        return extra != extraSpecs.end() ? &extra->second : nullptr;
    }

    void addLayout (const juce::XmlElement& layout, const juce::XmlElement& controller,
                    juce::Point<int> offset = {}, const juce::String& prefix = {})
    {
        const auto modelPath = controller.getStringAttribute ("attachedModelPath");
        std::map<juce::String, Binding> bindings;
        if (auto* list = controller.getChildByName ("controls"))
            for (auto* control : list->getChildIterator())
            {
                if (! control->hasAttribute ("widget")) continue;
                Binding binding;
                binding.kind = control->getTagName();
                binding.path = control->getStringAttribute ("property");
                if (binding.path.isEmpty() && control->hasTagName ("midiLearnControl"))
                    binding.path = control->getStringAttribute ("parameterId");
                if (binding.path.isEmpty()) continue;
                if (! binding.path.startsWithChar ('/') && modelPath.isNotEmpty()) binding.path = modelPath + ":" + binding.path;
                binding.step = control->getDoubleAttribute ("incrementStep", 0.01);
                binding.radioValue = control->getDoubleAttribute ("radioValue");
                binding.readOnly = control->getBoolAttribute ("readonly", false);
                binding.decimals = control->getIntAttribute ("numDecimals", -1);
                bindings[control->getStringAttribute ("widget")] = binding;
            }
        if (auto* subviews = layout.getChildByName ("subviews"))
        {
            const auto bounds = parseBounds (layout.getStringAttribute ("bounds"));
            const juce::Point<int> parentSize { bounds.getWidth(), bounds.getHeight() };
            for (auto* view : subviews->getChildIterator()) addSubview (*view, bindings, offset, parentSize, prefix);
        }
    }

    void addSubview (const juce::XmlElement& view, const std::map<juce::String, Binding>& bindings,
                     juce::Point<int> offset, juce::Point<int> parentSize, const juce::String& prefix,
                     const Binding* parentBinding = nullptr)
    {
        if(prefix=="global:"&&view.hasTagName("sectionButton"))return;
        const auto name = view.getStringAttribute ("name");
        auto binding = bindings.count (name) ? bindings.at (name) : Binding {};
        if (sectionId == "postfx" && name == "plateHallLabel")
            binding.path = "/parameters/fxParameters/reverb:reverbMode";
        if (sectionId == "postfx" && (name == "mixMeter" || name == "preDelayMeter" || name == "decayMeter"))
        {
            binding.path = "/parameters/fxParameters/reverb:" + juce::String (
                name == "mixMeter" ? "reverbMix" : name == "preDelayMeter" ? "reverbPreDelay" : "reverbDecay");
            gaps.addIfNotAlreadyThere ("Reverb screen meter bindings are inferred by widget names; their native handler is unverified.");
        }
        if (prefix.isNotEmpty() && (name == "previousMicButton" || name == "nextMicButton"))
        {
            binding.path = "/parameters/cabParameters:" + prefix.dropLastCharacters (1) + "Cab"
                         + juce::String(effectiveCabinetIndex(document)) + "MicType";
            binding.kind = name == "previousMicButton" ? "enumDecrement" : "enumIncrement";
            binding.step = 1.0;
            gaps.addIfNotAlreadyThere ("Microphone menu/arrow bindings use declared enum state; original chooseMic/setMicFromArrow handlers are unverified.");
        }
        if (sectionId.startsWith ("eq-") && name.endsWith ("EditorOffLabel"))
        {
            const auto editorName = name.dropLastCharacters (8);
            if (bindings.count (editorName)) binding = bindings.at (editorName);
        }
        // Flattened artwork retains both mouse hit regions of a composite
        // toggle. Expose its labelled parent once to keyboard/AX clients.
        const bool duplicateAction = parentBinding != nullptr && binding.path.isNotEmpty()
            && binding.path == parentBinding->path && binding.kind == parentBinding->kind
            && (binding.kind == "buttonOnOffControl" || binding.kind == "momentaryButtonOnOffControl");
        auto widget = std::make_unique<Control> (*this, view, binding, duplicateAction);
        auto bounds = parseBounds (view.getStringAttribute ("bounds"), parentSize).translated (offset.x, offset.y);
        canvas.addAndMakeVisible (*widget);
        widget->setName (prefix + name);
        widget->setReferenceGeometry (bounds, view.getBoolAttribute ("visible", true));
        controls.push_back (std::move (widget));
        if (auto* subviews = view.getChildByName ("subviews"))
            for (auto* child : subviews->getChildIterator())
                addSubview (*child, bindings, bounds.getPosition(), juce::Point<int> (bounds.getWidth(), bounds.getHeight()), prefix, &binding);
    }

    void addNamedChildLayout (const juce::String& layoutName, const juce::String& controllerName)
    {
        auto layout = juce::XmlDocument::parse (assetDirectory.getChildFile (layoutName));
        auto controller = juce::XmlDocument::parse (assetDirectory.getChildFile (controllerName));
        if (layout == nullptr || controller == nullptr || layout->getFirstChildElement() == nullptr)
        { unresolved.add (layoutName + "/" + controllerName); return; }
        const auto* root = layout->getFirstChildElement();
        const auto bounds = parseBounds (root->getStringAttribute ("bounds"));
        addLayout (*root, *controller, bounds.getPosition(), layoutName=="topBarView.xml"?"global:":layoutName.startsWith ("left") ? "left:" : "right:");
        roots.push_back (std::move (layout));
        roots.push_back (std::move (controller));
    }

    static juce::Rectangle<int> parseBounds (const juce::String& text, juce::Point<int> parent = { 1024, 750 })
    {
        std::map<juce::String, double> values;
        int tokenIndex = 0;
        for (const auto& token : juce::StringArray::fromTokens (text, ",", ""))
        {
            // Post-FX reverb slider XML omits "h:" on its fourth token. Retain
            // that raw value as a positional height; this recovery is explicit.
            const auto key = token.containsChar (':') ? token.upToFirstOccurrenceOf (":", false, false).trim()
                                                       : tokenIndex == 3 ? juce::String ("h") : juce::String {};
            const auto value = token.containsChar (':') ? token.fromFirstOccurrenceOf (":", false, false).trim() : token.trim();
            const auto extent = (key == "y" || key == "ry" || key == "my" || key == "h") ? parent.y : parent.x;
            values[key] = value.getDoubleValue() * (value.containsChar ('%') ? extent / 100.0 : 1.0);
            ++tokenIndex;
        }
        return { static_cast<int> (std::lround (values.count ("mx") ? values["mx"] - values["w"] * 0.5 : values.count ("rx") ? values["rx"] : values["x"])),
                 static_cast<int> (std::lround (values.count ("my") ? values["my"] - values["h"] * 0.5 : values.count ("ry") ? values["ry"] : values["y"])),
                 static_cast<int> (std::lround (values["w"])), static_cast<int> (std::lround (values["h"])) };
    }
};

inline void RecoveredProductView::refreshLanguage()
{
    for (const auto& control : controls) control->refreshLanguage();
    refreshFromDocument();
}

inline bool RecoveredProductView::canResetParameter (const juce::String& path) const
{
    for (const auto& control : controls)
        if (control->matchesEditableParameter (path) && control->canResetToDeclaredDefault()) return true;
    return false;
}

inline bool RecoveredProductView::resetParameterToDefault (const juce::String& path)
{
    for (const auto& control : controls)
        if (control->matchesEditableParameter (path) && control->resetToDeclaredDefault()) return true;
    return false;
}
}
