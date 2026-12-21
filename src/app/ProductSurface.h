#pragma once
#include "RecoveredProductView.h"
#include "PresetSelection.h"
#include "UiTypography.h"
#include <array>
#include <map>

namespace reloaded::app {
class LanguageSelector final : public juce::Component
{
    class Choice final : public juce::Button
    {
    public:
        Choice (UiLanguage language, const char* caption, const char* title, bool darkChrome)
            : juce::Button (caption), language (language), darkChrome (darkChrome)
        {
            setTitle (juce::String::fromUTF8 (title));
            setTooltip (getTitle());
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void refreshLanguage()
        {
            repaint();
            if (auto* handler = getAccessibilityHandler())
                handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }

    private:
        const UiLanguage language;
        const bool darkChrome;

        bool selected() const noexcept { return isPortuguese() == (language == UiLanguage::portuguese); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto box = getLocalBounds().toFloat();
            const auto accent = darkChrome ? reloadedChromeLook::accent() : reloadedLook::accent();
            const auto text = darkChrome ? reloadedChromeLook::text() : reloadedLook::text();
            const auto selectedInk = darkChrome ? reloadedChromeLook::base() : reloadedLook::panel();
            const bool active = selected();
            const auto pill = box.reduced (1.f, 0.f);
            if (active)
            {
                g.setColour (down ? accent.darker (.16f) : over ? accent.brighter (.07f) : accent);
                g.fillRoundedRectangle (pill, 5.f);
            }
            else if (over || down)
            {
                g.setColour (accent.withAlpha (down ? .20f : .10f));
                g.fillRoundedRectangle (pill, 5.f);
            }
            if (hasKeyboardFocus (false))
            {
                g.setColour (active ? selectedInk : accent);
                g.drawRoundedRectangle (pill.reduced (2.f), 3.f, 1.25f);
            }
            g.setColour (active ? selectedInk : text);
            g.setFont (uiFont (14.f, active).withExtraKerningFactor (.045f));
            g.drawText (getButtonText(), box, juce::Justification::centred, false);
        }

        class Handler final : public juce::AccessibilityHandler
        {
        public:
            explicit Handler (Choice& button)
                : juce::AccessibilityHandler (button, juce::AccessibilityRole::radioButton,
                    juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press,
                        [&button] { button.triggerClick(); })), choice (button) {}

            juce::AccessibleState getCurrentState() const override
            {
                const auto state = juce::AccessibilityHandler::getCurrentState().withCheckable();
                return choice.selected() ? state.withChecked() : state;
            }

        private:
            Choice& choice;
        };

        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<Handler> (*this);
        }
    };

public:
    explicit LanguageSelector (bool dark = false)
        : darkChrome (dark), english (UiLanguage::english, "EN", "English", dark),
          portuguese (UiLanguage::portuguese, "PT", "Português (Brasil)", dark)
    {
        addAndMakeVisible (english);
        addAndMakeVisible (portuguese);
        english.onClick = [this] { if (onLanguageRequested) onLanguageRequested (UiLanguage::english); };
        portuguese.onClick = [this] { if (onLanguageRequested) onLanguageRequested (UiLanguage::portuguese); };
    }

    std::function<void(UiLanguage)> onLanguageRequested;

   #if defined(RELOADED_UI_SMOKE_FLOWS)
    juce::Button* uiSmokeButton (UiLanguage language) noexcept
    {
        return language == UiLanguage::english ? &english : &portuguese;
    }
   #endif

    void refreshLanguage()
    {
        english.refreshLanguage();
        portuguese.refreshLanguage();
    }

    void resized() override
    {
        auto options = getLocalBounds().reduced (4);
        english.setBounds (options.removeFromLeft (options.getWidth() / 2));
        portuguese.setBounds (options);
    }

    void paint (juce::Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().reduced (1.f);
        g.setColour (darkChrome ? reloadedChromeLook::panel() : reloadedLook::panel());
        g.fillRoundedRectangle (box, 7.f);
        g.setColour (darkChrome ? reloadedChromeLook::line() : reloadedLook::line());
        g.drawRoundedRectangle (box.reduced (.5f), 7.f, 1.f);
    }

private:
    const bool darkChrome;
    Choice english, portuguese;
};

// Native Reloaded composition with the existing preset, session and audio adapters.
class ProductSurface final : public juce::Component {
    static juce::Colour ink(){return reloadedLook::text();}
    class SurfaceButton final : public juce::Button {
    public:
        enum class Glyph { none, back, forward, more, amplifier, cabinet, link };
        explicit SurfaceButton(juce::String name):juce::Button(std::move(name)){setMouseCursor(juce::MouseCursor::PointingHandCursor);}
        std::function<void()> onBypass;
        Glyph glyph = Glyph::none;

        void setBypassed (bool bypass)
        {
            if (bypassed == bypass) return;
            bypassed = bypass;
            repaint();
            if (auto* handler = getAccessibilityHandler())
                handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }

        void mouseDown (const juce::MouseEvent& event) override
        {
            bypassPress = onBypass && event.mods.isPopupMenu();
            if (! bypassPress) juce::Button::mouseDown (event);
        }

        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (! bypassPress) juce::Button::mouseDrag (event);
        }

        void mouseUp (const juce::MouseEvent& event) override
        {
            if (! bypassPress)
            {
                juce::Button::mouseUp (event);
                return;
            }
            bypassPress = false;
            bypassOnClick (event);
        }

        void mouseDoubleClick (const juce::MouseEvent& event) override
        {
            if (event.getNumberOfClicks() == 2 && event.mods.isLeftButtonDown() && ! event.mods.isPopupMenu())
                bypassOnClick (event);
        }
        void setSelectionState(bool value,bool checkable=false){
            const bool changed=selected!=value||selectionIsCheckable!=checkable||!hasSelection;
            selected=value;selectionIsCheckable=checkable;hasSelection=true;
            if(changed){repaint();if(auto* handler=getAccessibilityHandler())handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);}
        }
        void paintButton(juce::Graphics& g,bool over,bool down)override{
            const auto box=getLocalBounds().toFloat();
            g.setOpacity(isEnabled()?1.f:.35f);
            const auto shade = down ? .15f : over ? .085f : selected ? .067f : 0.f;
            g.setColour (reloadedLook::text().withAlpha (shade));
            g.fillRoundedRectangle (box.reduced (1.f), 7.f);
            g.setColour (selected || over ? reloadedLook::text() : reloadedLook::muted());
            if(navigation){
                const auto cx=box.getCentreX(),cy=box.getCentreY()-5.5f;
                if(symbol==0){g.drawRoundedRectangle(cx-9.f,cy-10.f,18.f,22.f,3.f,1.5f);g.drawEllipse(cx-2.f,cy+4.f,4.f,4.f,1.f);}
                else if(symbol==1){g.drawRoundedRectangle(cx-13.f,cy-7.f,26.f,15.f,2.f,1.5f);g.drawHorizontalLine(juce::roundToInt(cy+1.f),cx-10.f,cx+10.f);}
                else if(symbol==2){g.drawRoundedRectangle(cx-11.f,cy-12.f,22.f,26.f,2.f,1.5f);g.drawEllipse(cx-7.f,cy-5.f,14.f,14.f,1.5f);}
                else if(symbol==3){for(int i=0;i<3;++i){const auto x=cx+(i-1)*8.f;g.drawVerticalLine(juce::roundToInt(x),cy-11.f,cy+11.f);g.fillRoundedRectangle(x-2.5f,cy+(i==1?-6.f:3.f),5.f,4.f,1.f);}}
                else{juce::Path wave;wave.startNewSubPath(cx-13.f,cy);wave.cubicTo(cx-7.f,cy-18.f,cx-5.f,cy+18.f,cx+1.f,cy);wave.cubicTo(cx+7.f,cy-18.f,cx+9.f,cy+18.f,cx+15.f,cy);g.strokePath(wave,juce::PathStrokeType(1.5f));}
                g.setFont (uiFont (12.5f, true).withExtraKerningFactor (.025f));
                g.drawFittedText (ownCaption, box.withTop (box.getBottom() - 17.f).toNearestInt(), juce::Justification::centred, 1, .9f);
            }
            else if (glyph == Glyph::amplifier)
                materials::ampGlyph (g, box.getCentre().translated (0.f, -.8f), symbol);
            else if (glyph == Glyph::cabinet)
                materials::cabinetGlyph (g, box.getCentre().translated (0.f, -.8f), symbol);
            else if (glyph == Glyph::link)
                materials::linkGlyph (g, box.getCentre().translated (0.f, -.8f));
            else if (glyph != Glyph::none)
            {
                const auto centre = box.getCentre();
                g.setColour (isMouseOver() ? reloadedLook::text() : reloadedLook::muted());
                if (glyph == Glyph::more)
                {
                    for (float y : { -4.f, 0.f, 4.f })
                        g.fillEllipse (centre.x - 1.f, centre.y + y - 1.f, 2.f, 2.f);
                }
                else
                {
                    const auto direction = glyph == Glyph::forward ? 1.f : -1.f;
                    const auto tip = centre.x + 5.f * direction;
                    juce::Path arrow;
                    arrow.startNewSubPath (tip - 4.f * direction, centre.y - 4.f);
                    arrow.lineTo (tip, centre.y);
                    arrow.lineTo (tip - 4.f * direction, centre.y + 4.f);
                    arrow.startNewSubPath (centre.x - 5.f * direction, centre.y);
                    arrow.lineTo (tip, centre.y);
                    g.strokePath (arrow, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
            }
            else
            {
                g.setFont (uiFont (13.f, true).withExtraKerningFactor (.035f));
                g.drawFittedText (ownCaption, box.reduced (1.f).toNearestInt(), juce::Justification::centred, 1, .85f);
            }
            if (bypassed)
            {
                const auto centre = box.getCentre().translated (0.f, -5.f);
                g.setColour (reloadedLook::accent());
                g.drawLine (centre.x - 14.f, centre.y + 11.f, centre.x + 14.f, centre.y - 11.f, 2.f);
            }
            if (selected)
            {
                g.setColour (reloadedLook::accent());
                g.fillRoundedRectangle (box.getCentreX() - 5.f, box.getBottom() - 2.5f, 10.f, 2.f, 1.f);
            }
            if (hasKeyboardFocus (true))
            {
                g.setColour (reloadedLook::line());
                g.drawRoundedRectangle (box.reduced (1.25f), 6.f, 1.f);
            }
        }
        void focusGained(FocusChangeType cause)override{juce::Button::focusGained(cause);repaint();}
        void focusLost(FocusChangeType cause)override{juce::Button::focusLost(cause);repaint();}
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler()override{return std::make_unique<Handler>(*this);}
        bool navigation=false;int symbol=0;juce::String ownCaption;
    private:
        class Handler final:public juce::AccessibilityHandler{
            class Value final:public juce::AccessibilityTextValueInterface{
            public:explicit Value(SurfaceButton& b):button(b){}
                bool isReadOnly()const override{return true;}
                juce::String getCurrentValueAsString()const override{
                    if (! button.hasSelection) return {};
                    if (button.selectionIsCheckable)
                        return button.selected ? uiText ("Linked", "Vinculados") : uiText ("Independent", "Independentes");
                    const auto selection = button.selected ? uiText ("Selected", "Selecionado") : uiText ("Not selected", "Não selecionado");
                    return button.bypassed ? selection + uiText (" · Bypassed", " · Em bypass") : selection;
                }
                void setValueAsString(const juce::String&)override{}
            private:SurfaceButton& button;
            };
            static juce::AccessibilityActions actionsFor(SurfaceButton& b){
                auto actions=juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,[&b]{if(b.isEnabled())b.triggerClick();});
                if(b.selectionIsCheckable)actions.addAction(juce::AccessibilityActionType::toggle,[&b]{if(b.isEnabled())b.triggerClick();});
                return actions;
            }
        public:explicit Handler(SurfaceButton& b):juce::AccessibilityHandler(b,juce::AccessibilityRole::button,actionsFor(b),Interfaces{std::make_unique<Value>(b)}),button(b){}
            juce::String getTitle()const override{return button.getName();}
            juce::String getHelp()const override{return button.getTooltip();}
            juce::AccessibleState getCurrentState()const override{
                auto state=juce::AccessibilityHandler::getCurrentState();
                if(button.hasSelection){
                    state=button.selectionIsCheckable?state.withCheckable():state.withSelectable();
                    if(button.selected)state=button.selectionIsCheckable?state.withChecked():state.withSelected();
                }
                return state;
            }
        private:SurfaceButton& button;
        };
        bool selected=false,hasSelection=false,selectionIsCheckable=false;
        bool bypassed=false,bypassPress=false;

        void bypassOnClick (const juce::MouseEvent& event)
        {
            if (onBypass && isEnabled() && getLocalBounds().toFloat().contains (event.position)
                && ! event.mouseWasDraggedSinceMouseDown())
                onBypass();
        }
    };
    class PresetField final : public juce::ComboBox
    {
    public:
        void displayUnlistedName (const juce::String& title)
        {
            setSelectedId (0, juce::dontSendNotification);
            if (displayLabel != nullptr) displayLabel->setText (title, juce::dontSendNotification);
            repaint();
        }

        juce::Component::SafePointer<juce::Label> displayLabel;
    };

    class SurfaceTheme final : public juce::LookAndFeel_V4 {
    public:
        SurfaceTheme()
        {
            setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xfef3f5fc));
            setColour (juce::PopupMenu::textColourId, reloadedLook::text());
            setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffdce4f6));
            setColour (juce::PopupMenu::highlightedTextColourId, reloadedLook::text());
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (17.5f, true); }
        juce::Font getPopupMenuFont() override { return uiFont (15.f); }
        int getPopupMenuBorderSize() override { return 6; }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            if (auto* field = dynamic_cast<PresetField*> (&box)) field->displayLabel = &label;
            label.setBounds (15, 0, box.getWidth() - 58, box.getHeight());
            label.setFont (getComboBoxFont (box));
            label.setMinimumHorizontalScale (1.f);
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool down, int, int, int, int,
                           juce::ComboBox& box) override
        {
            const auto bounds = box.getLocalBounds().toFloat().reduced (1.f, 2.f);
            const bool active = box.isPopupActive() || down;
            const bool focused = box.hasKeyboardFocus (true);
            g.setColour (reloadedLook::text().withAlpha (active ? .05f : .12f));
            g.fillRoundedRectangle (bounds.translated (0.f, 1.5f), 9.f);
            materials::gradient (g, bounds, juce::Colour (active ? 0xffe3e9f7 : 0xfff3f5fd),
                                 juce::Colour (box.isMouseOver() ? 0xffecf1fc : 0xffe7ecf9), 9.f);
            g.setColour (reloadedLook::line().withAlpha (focused || active ? .82f : .26f));
            g.drawRoundedRectangle (bounds.reduced (.5f), 8.5f, focused ? 1.4f : 1.f);

            const auto x = float (width - 22), y = float (height) * .5f;
            g.setColour (reloadedLook::line().withAlpha (.23f));
            g.fillRect (x - 18.f, y - 10.f, 1.f, 20.f);
            g.setColour (reloadedLook::text());
            drawChevron (g, x, y, active);
        }

        juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label) override
        {
            box.repaint();
            return juce::LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label)
                .withStandardItemHeight (31)
                .withTargetScreenArea (box.getScreenBounds().translated (0, 3));
        }

        void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
        {
            const juce::Rectangle<float> bounds (.5f, .5f, float (width) - 1.f, float (height) - 1.f);
            g.setColour (findColour (juce::PopupMenu::backgroundColourId));
            g.fillRoundedRectangle (bounds, 8.f);
            g.setColour (reloadedLook::line().withAlpha (.32f));
            g.drawRoundedRectangle (bounds, 8.f, .9f);
        }

        void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator,
                                bool enabled, bool highlighted, bool ticked, bool submenu,
                                const juce::String& text, const juce::String&, const juce::Drawable*,
                                const juce::Colour*) override
        {
            if (separator)
            {
                g.setColour (reloadedLook::line().withAlpha (.26f));
                g.fillRect (area.reduced (10, 0).withHeight (1).withCentre (area.getCentre()));
                return;
            }

            if (enabled && highlighted)
            {
                g.setColour (findColour (juce::PopupMenu::highlightedBackgroundColourId));
                g.fillRoundedRectangle (area.toFloat().reduced (1.f, 1.5f), 5.f);
            }
            g.setColour (enabled ? reloadedLook::text() : reloadedLook::muted());
            g.setFont (ticked ? uiFont (15.f, true) : getPopupMenuFont());
            g.drawFittedText (text, area.withTrimmedLeft (26).withTrimmedRight (23),
                              juce::Justification::centredLeft, 1, 1.f);
            const auto y = float (area.getCentreY());
            if (ticked)
            {
                const auto x = float (area.getX()) + 9.f;
                juce::Path check;
                check.startNewSubPath (x, y);
                check.lineTo (x + 3.f, y + 3.f);
                check.lineTo (x + 8.f, y - 3.f);
                g.strokePath (check, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            if (submenu)
            {
                const auto x = float (area.getRight()) - 12.f;
                juce::Path arrow;
                arrow.startNewSubPath (x - 1.5f, y - 3.5f);
                arrow.lineTo (x + 2.f, y);
                arrow.lineTo (x - 1.5f, y + 3.5f);
                g.strokePath (arrow, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        void drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour&,bool over,bool down)override{
            const auto bounds = b.getLocalBounds().toFloat().reduced (1.f);
            const auto colour = b.findColour (juce::TextButton::textColourOffId);
            if (over || down)
            {
                g.setColour (colour.withAlpha (down ? .14f : .08f));
                g.fillRoundedRectangle (bounds, 6.f);
            }
            if (b.hasKeyboardFocus (true))
            {
                g.setColour (colour.withAlpha (.65f));
                g.drawRoundedRectangle (bounds, 6.f, 1.f);
            }
        }
        void drawButtonText(juce::Graphics& g,juce::TextButton& b,bool,bool)override{
            g.setColour (b.findColour (juce::TextButton::textColourOffId).withAlpha (b.isEnabled() ? 1.f : .43f));
            const bool small = b.getProperties().getWithDefault ("small", false);
            g.setFont (uiFont (small ? 12.75f : 13.f, true).withExtraKerningFactor (.036f));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, .9f);
        }

    private:
        static void drawChevron (juce::Graphics& g, float x, float y, bool up)
        {
            const auto dy = up ? -2.5f : 2.5f;
            juce::Path mark;
            mark.startNewSubPath (x - 5.f, y - dy);
            mark.lineTo (x, y + dy);
            mark.lineTo (x + 5.f, y - dy);
            g.strokePath (mark, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };
    class Stage final : public juce::Component
    {
        const juce::Image badge = juce::ImageFileFormat::loadFrom (
            ReloadedInterfaceData::ndpspreloadediconv1_png,
            ReloadedInterfaceData::ndpspreloadediconv1_pngSize)
                .rescaled (192, 192, juce::Graphics::highResamplingQuality);

        void paint (juce::Graphics& g) override { g.fillAll (reloadedLook::base()); }

        void paintOverChildren (juce::Graphics& g) override
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (badge, { 23.f, 17.f, 42.f, 42.f });
            g.setColour (reloadedLook::text());
            g.setFont (faceplateFont (26.f).withExtraKerningFactor (.07f));
            g.drawText ("ASATO", 77, 17, 146, 42, juce::Justification::centredLeft, false);
            g.setColour (reloadedLook::line().withAlpha (.27f));
            g.fillRect (466.f, 85.f, 1.f, 15.f);
        }
    };
    class Footer final : public juce::Component {
    public:
        static juce::Colour tone() { return juce::Colour (0xff10141f); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (tone());
            g.setColour (reloadedChromeLook::line().withAlpha (.64f));
            g.fillRect (0, 0, getWidth(), 1);
        }
    };
    struct PresetFolder
    {
        void add (const juce::String& path, int id)
        {
            if (! path.containsChar ('/'))
            {
                items.emplace_back (id, path);
                return;
            }
            folders[path.upToFirstOccurrenceOf ("/", false, false)]
                .add (path.fromFirstOccurrenceOf ("/", false, false), id);
        }

        void addTo (juce::PopupMenu& menu) const
        {
            for (const auto& [id, title] : items) menu.addItem (id, title);
            for (const auto& [title, folder] : folders)
            {
                juce::PopupMenu entries;
                folder.addTo (entries);
                menu.addSubMenu (title == "Artists" ? uiText ("Artists", "Artistas") : title, entries);
            }
        }

        std::vector<std::pair<int, juce::String>> items;
        std::map<juce::String, PresetFolder> folders;
    };
public:
    ProductSurface(const contracts::ParameterCatalog& catalog,contracts::PresetDocument& source,const juce::File& models,const juce::File& assets)
        :view(catalog,source,models,assets),state(source),previous(""),next(""),more(""),link("")
    {
        stage.setLookAndFeel(&theme);addAndMakeVisible(stage);stage.addAndMakeVisible(view);view.setBounds(0,0,1024,750);view.setUtilityChromeEnabled(true);
        stage.addAndMakeVisible(footer);footer.setBounds(0,750,1024,32);
        for (int i = 0; i < 5; ++i)
        {
            nav[std::size_t(i)] = std::make_unique<SurfaceButton> (juce::String{});
            auto& button = *nav[std::size_t(i)];
            button.navigation = true;
            // The reference displayed Pedals, Amp and Effects during the press.
            button.setTriggeredOnMouseDown (i == 0 || i == 1 || i == 4);
            button.symbol = i;
            stage.addAndMakeVisible (button);
            button.setBounds (373 + 56 * i, 12, 54, 54);
            button.onClick = [this, i] { navigate (i); };
            button.onBypass = [this, i]
            {
                const auto section = static_cast<ProductSection> (i);
                editSelection (sectionActivityPath (section), ! isSectionActive (state, section));
            };
        }
        const char* amps[]{"D30 · Clean","Star · Crunch","Vishnu · Lead"};
        for(int i=0;i<3;++i){amp[std::size_t(i)]=std::make_unique<SurfaceButton>(juce::String::fromUTF8(amps[i]));cab[std::size_t(i)]=std::make_unique<SurfaceButton>(juce::String{});
            auto& a=*amp[std::size_t(i)];auto& c=*cab[std::size_t(i)];stage.addAndMakeVisible(a);stage.addAndMakeVisible(c);
            a.glyph = SurfaceButton::Glyph::amplifier;
            c.glyph = SurfaceButton::Glyph::cabinet;
            a.symbol = c.symbol = i;
            a.onClick=[this,i]{editSelection("selectedAmp",i);};c.onClick=[this,i]{editSelection("selectedCab",i);};
            a.setTooltip(juce::String::fromUTF8(amps[i]));}
        stage.addAndMakeVisible(link);link.setBounds(391,701,28,28);link.onClick=[this]{editSelection("ampCabLinkedState",ampCabIsLinked(state));};
        stage.addAndMakeVisible (preset);
        preset.setLookAndFeel (&theme);
        preset.setName ("Preset");
        preset.setColour (juce::ComboBox::textColourId, ink());
        preset.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        preset.setBounds (435, 110, 325, 46);
        preset.onChange=[this]{if(onPresetSelected&&preset.getSelectedId()>0)onPresetSelected(preset.getSelectedId()-1);};
        for(auto* b:{&previous,&next,&more})stage.addAndMakeVisible(b);
        previous.glyph = SurfaceButton::Glyph::back;
        next.glyph = SurfaceButton::Glyph::forward;
        more.glyph = SurfaceButton::Glyph::more;
        link.glyph = SurfaceButton::Glyph::link;
        previous.setBounds (435, 80, 28, 24);
        next.setBounds (470, 80, 28, 24);
        more.setBounds (735, 80, 25, 24);
        previous.onClick=[this]{if(onPresetStep)onPresetStep(-1);};next.onClick=[this]{if(onPresetStep)onPresetStep(1);};more.onClick=[this]{showMore();};
        makeAction(open,536,80,57,[this]{if(onOpenPreset)onOpenPreset();});
        makeAction(saveSession,595,80,67,[this]{if(onSaveSession)onSaveSession();});
        makeAction(exportPreset,665,80,67,[this]{if(onExportPreset)onExportPreset();});
        const int toolTabs[]{2,3,4,1};int x=14;
        for(int i=0;i<4;++i){tools[std::size_t(i)]=std::make_unique<juce::TextButton>();auto& b=*tools[std::size_t(i)];footer.addAndMakeVisible(b);b.setColour(juce::TextButton::textColourOffId,juce::Colour(0xffccd0d8));b.setBounds(x,0,i==3?116:76,32);x+=i==3?116:76;b.onClick=[this,tab=toolTabs[i]]{if(onToolRequested)onToolRequested(tab);};}
        stage.addAndMakeVisible(languageSelector);
        languageSelector.setBounds(916,20,86,36);
        languageSelector.onLanguageRequested = [this] (UiLanguage language) {
            if (onLanguageRequested) onLanguageRequested (language);
        };
        refreshLanguage();
        refreshSelections();setSize(1024,782);
    }
    void placeListeningControls (juce::Button& listen, juce::Label& caption, juce::Slider& level)
    {
        if (listen.getParentComponent() != &footer)
        {
            footer.addAndMakeVisible (listen);
            footer.addAndMakeVisible (caption);
            footer.addAndMakeVisible (level);
        }
        listen.setBounds (625, 3, 123, 26);
        caption.setBounds (765, 3, 108, 26);
        level.setBounds (877, 3, 133, 26);
    }
    ~ProductSurface()override{preset.setLookAndFeel(nullptr);stage.setLookAndFeel(nullptr);}
    std::function<void(const juce::String&)> onStatus;
    std::function<void()> onOpenPreset,onExportPreset,onSaveSession;
    std::function<void(int)> onPresetSelected,onPresetStep,onToolRequested;
    std::function<void(UiLanguage)> onLanguageRequested;
    RecoveredProductView view;
    void setPresetChoices (const juce::StringArray& paths)
    {
        presetFolders = {};
        for (int i = 0; i < paths.size(); ++i) presetFolders.add (paths[i], i + 1);
        rebuildPresetMenu();
    }

    void setPresetLabel (const juce::String& name, bool dirty, int catalogId = 0)
    {
        if (catalogId > 0 && ! dirty)
        {
            preset.setSelectedId (catalogId, juce::dontSendNotification);
            if (preset.getText() == name) return;
        }
        preset.displayUnlistedName ((dirty ? "* " : "") + name);
    }
    void selectSection(int id){family=id==1?0:id<=4?1:id<=7?3:id==8?4:2;refreshSelections();}
    void navigate(int selected){family=juce::jlimit(0,4,selected);refreshSelections();}
    int selectedFamily()const noexcept{return family;}
    void refreshLanguage()
    {
        const juce::StringArray names { uiText ("Pedals", "Pedais"), uiText ("Amplifier", "Amplificador"),
            uiText ("Cabinet", "Gabinete"), uiText ("Equalizer", "Equalizador"), uiText ("Delay and Reverb", "Delay e reverb") };
        const juce::StringArray navCaptions { uiText ("PEDALS", "PEDAIS"), "AMP", "CAB", "EQ", "FX" };
        for (std::size_t i = 0; i < nav.size(); ++i)
        {
            const auto index = static_cast<int> (i);
            nav[i]->setName (names[index]);
            nav[i]->setTooltip (names[index] + uiText (" · Right-click or double-click to toggle bypass.",
                " · Clique com o botão direito ou duas vezes para alternar o bypass."));
            nav[i]->ownCaption = navCaptions[index];
        }
        for (std::size_t i = 0; i < cab.size(); ++i)
        {
            cab[i]->setName (uiText ("Cabinet ", "Gabinete ") + juce::String (i + 1));
            cab[i]->setTooltip (uiText ("Select cabinet ", "Selecionar gabinete ") + juce::String (i + 1));
        }
        previous.setName (uiText ("Previous preset", "Preset anterior"));
        next.setName (uiText ("Next preset", "Próximo preset"));
        more.setName (uiText ("More actions", "Mais ações"));
        link.setName (uiText ("Link amp and cabinet", "Vincular amp e gabinete"));
        refreshLinkTooltip();
        preset.setTitle (uiText ("Current preset", "Preset atual"));
        preset.setTextWhenNoChoicesAvailable (uiText ("No presets available", "Nenhum preset disponível"));
        rebuildPresetMenu();
        open.setButtonText (uiText ("OPEN", "ABRIR"));
        saveSession.setButtonText (uiText ("SESSION", "SESSÃO"));
        exportPreset.setButtonText (uiText ("SAVE…", "SALVAR…"));
        saveSession.setTooltip (uiText ("Save current session", "Salvar sessão atual"));
        exportPreset.setTooltip (uiText ("Export current preset", "Exportar preset atual"));
        const juce::StringArray toolNames { uiText ("TUNER", "AFINADOR"), "MIDI",
            uiText ("AUDIO", "ÁUDIO"), uiText ("PARAMETERS", "PARÂMETROS") };
        for (std::size_t i = 0; i < tools.size(); ++i)
        {
            tools[i]->setButtonText (toolNames[static_cast<int> (i)]);
            tools[i]->setName (toolNames[static_cast<int> (i)]);
            tools[i]->setTitle (toolNames[static_cast<int> (i)]);
        }
        languageSelector.refreshLanguage();
        view.refreshLanguage();
        stage.repaint();
    }
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    // Test builds expose the existing widgets, so their normal callbacks run.
    juce::Button* uiSmokeButton(const juce::String& action,int index=0) noexcept {
        if(action=="family"&&juce::isPositiveAndBelow(index,5))return nav[std::size_t(index)].get();
        if(action=="amp"&&juce::isPositiveAndBelow(index,3))return amp[std::size_t(index)].get();
        if(action=="tool"&&juce::isPositiveAndBelow(index,4))return tools[std::size_t(index)].get();
        if(action=="previous")return &previous;
        if(action=="next")return &next;
        if(action=="session")return &saveSession;
        if(action=="language")return languageSelector.uiSmokeButton(index==0?UiLanguage::english:UiLanguage::portuguese);
        return nullptr;
    }
   #endif
    void refreshSelections(){
        const int selected=juce::jlimit(0,2,state.getValue("selectedAmp").toString().getIntValue());const int selectedCab=effectiveCabinetIndex(state);const bool linked=ampCabIsLinked(state);
        const juce::StringArray ampIDs{"clean","crunch","lead"};const auto section=family==0?juce::String("pedals"):family==1?ampIDs[selected]:family==2?"cab-"+ampIDs[selected]:family==3?"eq-"+ampIDs[selected]:juce::String("postfx");
        if(view.currentSection()!=section){const auto result=view.loadSection(section);if(result.failed()&&onStatus)onStatus(result.getErrorMessage());}
        for (std::size_t i = 0; i < nav.size(); ++i)
        {
            nav[i]->setSelectionState (static_cast<int> (i) == family);
            nav[i]->setBypassed (! isSectionActive (state, static_cast<ProductSection> (i)));
        }
        for(int i=0;i<3;++i){auto& a=*amp[std::size_t(i)];auto& c=*cab[std::size_t(i)];
            a.setBounds (linked ? juce::Rectangle<int> (424 + i * 60, 693, 56, 41)
                                : juce::Rectangle<int> (424 + i * 60, 687, 56, 27));
            a.setSelectionState(i==selected);c.setSelectionState(i==selectedCab);
            c.setVisible (! linked);
            c.setBounds (424 + i * 60, 715, 56, 27);
        }
        link.setSelectionState(linked,true);refreshLinkTooltip();
        view.refreshFromDocument();
    }
    juce::Image renderSnapshot(float scale=1.f){return stage.createComponentSnapshot({0,0,1024,782},true,scale);}
    void paint (juce::Graphics& g) override
    {
        const auto scale = stageScale();
        if (scale <= 0.f) return;
        const auto top = (getHeight() - 782.f * scale) * .5f;
        const auto bottom = top + 750.f * scale;
        g.fillAll (Footer::tone());
        g.setGradientFill (materials::backdrop (top, bottom));
        g.fillRect (getLocalBounds().toFloat().withBottom (bottom));
    }

    void resized() override
    {
        const auto scale = stageScale();
        stage.setBounds (0, 0, 1024, 782);
        stage.setTransform (juce::AffineTransform::scale (scale).translated (
            (getWidth() - 1024.f * scale) * .5f, (getHeight() - 782.f * scale) * .5f));
    }
private:
    float stageScale() const { return juce::jmin (getWidth() / 1024.f, getHeight() / 782.f); }
    contracts::PresetDocument& state;SurfaceTheme theme;Stage stage;Footer footer;
    std::array<std::unique_ptr<SurfaceButton>,5> nav;std::array<std::unique_ptr<SurfaceButton>,3> amp,cab;
    SurfaceButton previous,next,more,link;PresetField preset;juce::TextButton open,saveSession,exportPreset;
    PresetFolder presetFolders;
    LanguageSelector languageSelector;
    std::array<std::unique_ptr<juce::TextButton>,4> tools;int family=1;
    void makeAction(juce::TextButton& button,int x,int y,int width,std::function<void()> action){button.setColour(juce::TextButton::textColourOffId,ink());button.getProperties().set("small",true);button.onClick=std::move(action);stage.addAndMakeVisible(button);button.setBounds(x,y,width,24);}

    void rebuildPresetMenu()
    {
        const auto selected = preset.getSelectedId();
        const auto visibleName = preset.getText();
        preset.clear (juce::dontSendNotification);
        presetFolders.addTo (*preset.getRootMenu());
        if (selected > 0)
            preset.setSelectedId (selected, juce::dontSendNotification);
        else
            preset.displayUnlistedName (visibleName);
    }
    void refreshLinkTooltip(){
        link.setTooltip (ampCabIsLinked (state) ? uiText ("Amp and cabinet linked", "Amp e gabinete vinculados")
                                              : uiText ("Independent amp and cabinet", "Amp e gabinete independentes"));
    }
    void editSelection(const juce::String& path,const juce::var& value){const auto result=state.setValue(path,value);if(result.failed()){if(onStatus)onStatus(result.getErrorMessage());return;}refreshSelections();if(view.onParameterEdited)view.onParameterEdited(path);}
    void showMore(){juce::PopupMenu menu;menu.setLookAndFeel (&theme);menu.addItem(1,uiText("Open preset…","Abrir preset…"));menu.addItem(2,uiText("Export preset…","Exportar preset…"));menu.addItem(3,uiText("Save session","Salvar sessão"));menu.addSeparator();menu.addItem(4,uiText("Audio and MIDI","Áudio e MIDI"));menu.addItem(5,uiText("Parameters","Parâmetros"));menu.addItem(6,uiText("Technical coverage","Cobertura técnica"));juce::Component::SafePointer<ProductSurface> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&more).withStandardItemHeight(31),[safe](int choice){if(!safe)return;if(choice==1&&safe->onOpenPreset)safe->onOpenPreset();if(choice==2&&safe->onExportPreset)safe->onExportPreset();if(choice==3&&safe->onSaveSession)safe->onSaveSession();if(safe->onToolRequested&&choice>=4)safe->onToolRequested(choice==4?4:choice==5?1:5);});}
};
}
