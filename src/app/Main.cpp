#include <juce_audio_utils/juce_audio_utils.h>
#include "Runtime.h"
#include "InputRouting.h"
#include "NativeParameterBinding.h"
#include "NativeIRCache.h"
#include "SessionState.h"
#include "UtilitiesPanel.h"
#include "NativeMidiController.h"
#include "MidiMappingsPanel.h"
#include "ProductSurface.h"
#include "Portuguese.h"
#include "../contracts/RecoveredState.h"
#if JUCE_MAC
 #include "MacMicrophonePermission.h"
#endif
#if defined(RELOADED_UI_SMOKE_FLOWS)
 #include "UiSmokeFlow.h"
 #include "PackageSmokeAudio.h"
#endif
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <optional>

#ifndef STANDALONE_SOURCE_ROOT
 #ifdef RELOADED_PROJECT_DIR
  #define STANDALONE_SOURCE_ROOT RELOADED_PROJECT_DIR
 #else
  #define STANDALONE_SOURCE_ROOT "."
 #endif
#endif

namespace reloaded::app
{
using contracts::ParameterCatalog;
using contracts::ParameterSpec;
using contracts::PresetDocument;

static juce::File projectRoot() { return juce::File (STANDALONE_SOURCE_ROOT); }

static bool canAccessAudioInput()
{
   #if JUCE_MAC
    return hasMacMicrophonePermission();
   #else
    return juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio);
   #endif
}

static void requestAudioInputAccess (std::function<void (bool)> completion)
{
   #if JUCE_MAC
    requestMacMicrophonePermission (std::move (completion));
   #else
    juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, std::move (completion));
   #endif
}

static bool isUiSmokeTest()
{
    return juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--ui-smoke");
}

static bool usesSyntheticAudio()
{
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    return isPackageAudioValidation();
   #else
    return false;
   #endif
}

static juce::File uiSmokeDataDirectory()
{
    if (!isUiSmokeTest()) return {};
    const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
    const auto index = args.indexOf ("--ui-smoke-data-dir");
    return index >= 0 && index + 1 < args.size() ? juce::File (args[index + 1]) : juce::File{};
}

static juce::Result validateUiSmokeDataDirectory()
{
    const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
    int count = 0, index = -1;
    for (int i = 0; i < args.size(); ++i)
        if (args[i] == "--ui-smoke-data-dir") { ++count; index = i; }
    if (count == 0) return juce::Result::ok();
    if (count != 1 || !isUiSmokeTest() || index + 1 >= args.size()
        || !juce::File::isAbsolutePath (args[index + 1]))
        return juce::Result::fail ("--ui-smoke-data-dir requires --ui-smoke and one absolute directory.");
    const juce::File directory (args[index + 1]);
    if (!directory.isDirectory() || directory.isSymbolicLink()
        || directory.getChildFile ("user-session.xml").isSymbolicLink())
        return juce::Result::fail ("--ui-smoke-data-dir requires an existing private directory without a linked session.");
    return juce::Result::ok();
}

static bool uiSmokeWriteAllowed (const juce::File& destination)
{
    const auto directory = uiSmokeDataDirectory();
    return directory == juce::File{} || (destination.isAChildOf (directory) && !destination.isSymbolicLink());
}

static juce::File uiPreferenceFile (const juce::String& name)
{
    const auto privateData = uiSmokeDataDirectory();
    return privateData != juce::File{} ? privateData.getChildFile (name)
        : nativeSessionFile (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)).getSiblingFile (name);
}

static void refreshNativeMenu()
{
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
}

static juce::File bundledResources()
{
   #if JUCE_WINDOWS
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile)
               .getSiblingFile ("Resources/reconstruction");
   #else
    const auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                         .getChildFile ("Contents/Resources/reconstruction");
    if (app.isDirectory()) return app;
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory()
               .getParentDirectory().getChildFile ("Resources/reconstruction");
   #endif
}

static juce::File modelDirectory()
{
    const auto bundled = bundledResources().getChildFile ("models");
    return bundled.isDirectory() ? bundled
                                 : projectRoot().getChildFile (".work/windows-analysis/standalone-xml");
}

static juce::File assetDirectory()
{
    const auto bundled = bundledResources().getChildFile ("assets");
    return bundled.isDirectory() ? bundled
                                : projectRoot().getChildFile (".work/standalone-reconstruction/asset-registry/files");
}

static void label (juce::Label& component, juce::String text, float size = 14.0f)
{
    component.setText (text, juce::dontSendNotification);
    component.setFont (uiFont (size, size >= 20.f));
    component.setColour (juce::Label::textColourId, juce::Colour (0xffdfE5eb));
}

class UtilityLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return uiFont (juce::jmin (16.f, height * .58f), true);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (16.f); }
    juce::Font getPopupMenuFont() override { return uiFont (16.9f); }

    int getTabButtonBestWidth (juce::TabBarButton& button, int depth) override
    {
        const auto title = button.getButtonText().trim();
        const auto inkWidth = juce::GlyphArrangement::getStringWidthInt (uiFont (14.f, true), title);
        return juce::jmax (depth * 2, inkWidth + 24);
    }

    void drawTabButton (juce::TabBarButton& button, juce::Graphics& g, bool over, bool down) override
    {
        const auto area = button.getActiveArea();
        const bool selected = button.isFrontTab();
        const auto accent = reloadedChromeLook::accent();
        const auto panel = button.getTabBackgroundColour();
        g.setColour (selected || over ? panel.interpolatedWith (accent, down ? .15f : .08f) : panel);
        g.fillRect (area);

        if (selected)
        {
            g.setColour (accent);
            g.fillRect (area.withTrimmedTop (area.getHeight() - 2).reduced (9, 0));
        }
        if (button.hasKeyboardFocus (false))
        {
            g.setColour (accent.withAlpha (.75f));
            g.drawRoundedRectangle (area.toFloat().reduced (3.f, 4.f), 3.f, 1.f);
        }
        const auto ink = selected ? accent : over ? reloadedChromeLook::text() : reloadedChromeLook::muted();
        g.setColour (ink.withMultipliedAlpha (button.isEnabled() ? 1.f : .55f));
        g.setFont (uiFont (14.f, selected));
        g.drawFittedText (button.getButtonText().trim(), button.getTextArea().reduced (8, 3),
                          juce::Justification::centred, 1, .86f);
    }

    void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent& header,
                                const juce::String& name, int, int width, int height,
                                bool over, bool down, int flags) override
    {
        if (over || down)
            g.fillAll (reloadedChromeLook::accent().withAlpha (down ? .16f : .08f));

        auto area = juce::Rectangle<int> (width, height).reduced (7, 0);
        const bool ascending = (flags & juce::TableHeaderComponent::sortedForwards) != 0;
        const bool descending = (flags & juce::TableHeaderComponent::sortedBackwards) != 0;
        if (ascending || descending)
        {
            const auto centre = area.removeFromRight (12).toFloat().getCentre();
            const float direction = ascending ? -1.f : 1.f;
            juce::Path arrow;
            arrow.addTriangle (centre.x - 3.f, centre.y - direction * 2.f,
                               centre.x + 3.f, centre.y - direction * 2.f,
                               centre.x, centre.y + direction * 2.f);
            g.setColour (reloadedChromeLook::accent());
            g.fillPath (arrow);
        }
        g.setColour (header.findColour (juce::TableHeaderComponent::textColourId));
        g.setFont (uiFont (13.f, true));
        g.drawFittedText (name, area, juce::Justification::centredLeft, 1, .84f);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* box = juce::LookAndFeel_V4::createSliderTextBox (slider);
        box->setFont (readoutFont (13.f));
        return box;
    }
};

class ParameterView final : public juce::Component, private juce::TableListBoxModel
{
public:
    ParameterView (ParameterCatalog& catalogIn, PresetDocument& documentIn)
        : catalog (catalogIn), document (documentIn)
    {
        for (auto* component : std::initializer_list<juce::Component*> {
                 &groups, &search, &table, &selectedName, &detail, &editor, &apply, &learn, &forget })
            addAndMakeVisible (component);
        for (const auto& spec : catalog.parameters()) groupNames.addIfNotAlreadyThere (spec.group);
        groups.onChange = [this] { refilter(); };
        search.onTextChange = [this] { refilter(); };
        table.rowName = [this] (int row)
        {
            if (const auto* spec = parameterAtRow (row))
                return localizedParameterName (spec->name) + "; "
                     + localizedParameterGroup (spec->group) + "; " + spec->path;
            return juce::String{};
        };
        table.setModel (this);
        table.setRowHeight (30);
        table.getHeader().addColumn ({}, 1, 260, 150, 600);
        table.getHeader().addColumn ({}, 2, 140, 70, 400);
        table.getHeader().addColumn ({}, 3, 150, 100, 400);
        table.getHeader().addColumn ("MIDI", 4, 90, 65, 200);
        table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff171e25));
        table.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff34414c));
        table.setOutlineThickness (1);
        label (selectedName, {});
        selectedName.setFont (uiFont (16.f, true));
        label (detail, {}, 13.f);
        detail.setMinimumHorizontalScale (0.6f);
        editor.setFont (readoutFont (14.f));
        apply.onClick = [this] { applyEditor(); };
        editor.onReturnKey = [this] { applyEditor(); };
        learn.onClick = [this] { if (auto* spec = selected()) if (onLearn) onLearn (*spec); };
        forget.onClick = [this] { if (auto* spec = selected()) if (onForget) onForget (*spec); };
        refreshLanguage();
    }

    std::function<void (const ParameterSpec&)> onLearn, onForget;
    std::function<void (const juce::String&)> onStatus, onValidationError;
    std::function<void(const juce::String&)> onEdit;
    std::function<int()> inputModeForDisplay;

    void refreshLanguage()
    {
        const int group = juce::jmax (1, groups.getSelectedId());
        const auto* selection = selected();
        const auto draft = editor.getText();
        const bool hasDraft = draft != displayedEditorValue;
        groups.clear (juce::dontSendNotification);
        groups.addItem (uiText ("All sections", "Todas as seções"), 1);
        for (int i = 0; i < groupNames.size(); ++i)
            groups.addItem (localizedParameterGroup (groupNames[i]), i + 2);
        groups.setSelectedId (group, juce::dontSendNotification);
        groups.setTitle (uiText ("Parameter section", "Seção de parâmetros"));
        search.setTitle (uiText ("Search parameters", "Buscar parâmetros"));
        search.setDescription (uiText ("Filter by name or path", "Filtrar por nome ou caminho"));
        search.setTooltip (uiText ("Type a name or path to filter the table.", "Digite um nome ou caminho para filtrar a tabela."));
        search.setTextToShowWhenEmpty (uiText ("Search name or path", "Buscar nome ou caminho"), juce::Colours::grey);
        search.repaint();
        editor.setTitle (uiText ("Selected parameter value", "Valor do parâmetro selecionado"));
        table.setTitle (uiText ("Preset parameters", "Parâmetros do preset"));
        table.getHeader().setColumnName (1, uiText ("Parameter", "Parâmetro"));
        table.getHeader().setColumnName (2, uiText ("Value", "Valor"));
        table.getHeader().setColumnName (3, uiText ("Range", "Intervalo"));
        apply.setButtonText (uiText ("Apply value", "Aplicar valor"));
        learn.setButtonText (uiText ("Map MIDI", "Mapear MIDI"));
        forget.setButtonText (uiText ("Remove CC", "Remover CC"));
        refilter();
        if (selection != nullptr)
            for (int row = 0; row < static_cast<int> (filtered.size()); ++row)
                if (parameterAtRow (row) == selection)
                {
                    table.selectRow (row);
                    if (hasDraft) editor.setText (draft, false);
                    break;
                }
    }

    void refresh()
    {
        table.updateContent();
        table.repaint();
        updateSelection();
    }

   #if defined(RELOADED_UI_SMOKE_FLOWS)
    juce::Result uiSmokeEdit(const juce::String& path,const juce::String& text)
    {
        if(!isShowing())return juce::Result::fail("Parameter page is hidden");
        groups.setSelectedId(1,juce::sendNotificationSync);
        search.setText(path,false);
        if(search.onTextChange)search.onTextChange();
        for(int row=0;row<int(filtered.size());++row)
            if(const auto* spec=parameterAtRow(row);spec&&spec->path==path){
                table.selectRow(row);
                if(!selected()||selected()->path!=path||!editor.isEnabled()||!apply.isEnabled()||!apply.isShowing())
                    return juce::Result::fail("Parameter editor is unavailable");
                editor.setText(text,false);
                apply.triggerClick();
                return juce::Result::ok();
            }
        return juce::Result::fail("Exact parameter path is absent");
    }
   #endif

    void resized() override
    {
        auto area = getLocalBounds().reduced (14);
        auto filters = area.removeFromTop (30);
        groups.setBounds (filters.removeFromLeft (250));
        filters.removeFromLeft (10);
        search.setBounds (filters);
        area.removeFromTop (12);
        auto controls = area.removeFromBottom (104);
        table.setBounds (area.reduced (0, 4));
        selectedName.setBounds (controls.removeFromTop (26));
        detail.setBounds (controls.removeFromTop (25));
        controls.removeFromTop (5);
        editor.setBounds (controls.removeFromLeft (juce::jmin (240, controls.getWidth() / 3)));
        controls.removeFromLeft (8);
        apply.setBounds (controls.removeFromLeft (120));
        controls.removeFromLeft (12);
        learn.setBounds (controls.removeFromLeft (120));
        controls.removeFromLeft (8);
        forget.setBounds (controls.removeFromLeft (120));
    }

private:
    class ParameterTable final : public juce::TableListBox
    {
    public:
        std::function<juce::String (int)> rowName;

    private:
        // TableListBox's internal ListBoxModel supplies the AX row title.
        juce::String getNameForRow (int row) override
        {
            return rowName ? rowName (row) : juce::String{};
        }
    };

    class ParameterCell final : public juce::Component
    {
    public:
        explicit ParameterCell (ParameterView& viewIn) : view (viewIn)
        {
            setInterceptsMouseClicks (false, false);
            setWantsKeyboardFocus (false);
        }

        void update (int rowIn, int columnIn, bool selectedIn)
        {
            row = rowIn;
            column = columnIn;
            isSelected = selectedIn;
            const auto title = accessibleTitle();
            if (title != getTitle())
            {
                setTitle (title);
                if (auto* handler = getAccessibilityHandler())
                    handler->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            view.paintCell (g, row, column, getWidth(), getHeight(), isSelected);
        }

    private:
        ParameterView& view;
        int row = -1, column = 0;
        bool isSelected = false;

        juce::String accessibleTitle() const
        {
            if (const auto* spec = view.parameterAtRow (row))
                return view.table.getHeader().getColumnName (column) + ": " + view.cellText (*spec, column);
            return {};
        }

        class CellInterface final : public juce::AccessibilityCellInterface
        {
        public:
            explicit CellInterface (ParameterView& viewIn) : view (viewIn) {}
            int getDisclosureLevel() const override { return 0; }
            const juce::AccessibilityHandler* getTableHandler() const override
            {
                return view.table.getAccessibilityHandler();
            }
        private:
            ParameterView& view;
        };

        class Handler final : public juce::AccessibilityHandler
        {
        public:
            explicit Handler (ParameterCell& cellIn)
                : juce::AccessibilityHandler (cellIn, juce::AccessibilityRole::cell, {},
                                               { std::make_unique<CellInterface> (cellIn.view) }),
                  cell (cellIn) {}

            juce::String getTitle() const override { return cell.accessibleTitle(); }
            juce::String getDescription() const override
            {
                if (const auto* spec = cell.view.parameterAtRow (cell.row))
                    return localizedParameterName (spec->name) + "; " + spec->path;
                return {};
            }
        private:
            ParameterCell& cell;
        };

        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<Handler> (*this);
        }
    };

    ParameterCatalog& catalog;
    PresetDocument& document;
    std::vector<std::size_t> filtered;
    juce::ComboBox groups;
    juce::StringArray groupNames;
    juce::TextEditor search, editor;
    ParameterTable table;
    juce::Label selectedName, detail;
    juce::TextButton apply, learn, forget;
    juce::String displayedEditorValue;

    int getNumRows() override { return static_cast<int> (filtered.size()); }

    const ParameterSpec* parameterAtRow (int row) const
    {
        return juce::isPositiveAndBelow (row, static_cast<int> (filtered.size()))
                   ? &catalog.parameters()[filtered[static_cast<std::size_t> (row)]] : nullptr;
    }

    const ParameterSpec* selected() const
    {
        const int index = table.getSelectedRow();
        return juce::isPositiveAndBelow (index, static_cast<int> (filtered.size()))
                   ? &catalog.parameters()[filtered[static_cast<std::size_t> (index)]] : nullptr;
    }

    juce::String value (const ParameterSpec& spec) const
    {
        auto current = document.getValue (spec.path);
        if(current.isVoid()&&spec.path=="/:selectedMode"&&inputModeForDisplay)return juce::String(inputModeForDisplay());
        const auto raw=current.isVoid()?spec.defaultValue:current.toString();
        if(spec.type.containsIgnoreCase("bool")&&spec.enumValues.empty()) {
            const auto text=raw.trim();
            if(text.equalsIgnoreCase("true")||text.equalsIgnoreCase("yes")||text.equalsIgnoreCase("sim")||text=="1")return uiText ("Yes", "Sim");
            if(text.equalsIgnoreCase("false")||text.equalsIgnoreCase("no")||text.equalsIgnoreCase("nao")
                ||text.equalsIgnoreCase(juce::String::fromUTF8("não"))||text=="0")
                return uiText ("No", "Não");
        }
        return raw;
    }

    void refilter()
    {
        filtered.clear();
        const auto query = search.getText().trim();
        for (std::size_t i = 0; i < catalog.parameters().size(); ++i)
        {
            const auto& spec = catalog.parameters()[i];
            if (groups.getSelectedId() > 1 && spec.group != groupNames[groups.getSelectedId()-2]) continue;
            if (query.isNotEmpty() && ! localizedParameterName(spec.name).containsIgnoreCase(query)
                                   && ! spec.name.containsIgnoreCase (query)
                                   && ! spec.path.containsIgnoreCase (query)) continue;
            filtered.push_back (i);
        }
        table.deselectAllRows();
        table.updateContent();
        table.repaint();
        updateSelection();
    }

    void paintRowBackground (juce::Graphics& g, int row, int width, int height, bool isSelected) override
    {
        g.fillAll (isSelected ? juce::Colour (0xff294238)
                             : row % 2 == 0 ? juce::Colour (0xff1c242c) : juce::Colour (0xff171e25));
        juce::ignoreUnused (width, height);
    }

    juce::String cellText (const ParameterSpec& spec, int column) const
    {
        juce::String text;
        if (column == 1) text = spec.name.isNotEmpty() ? localizedParameterName(spec.name) : spec.path;
        if (column == 2) text = value (spec);
        if (column == 3) text = spec.hasRange ? juce::String (spec.minimum) + juce::String::fromUTF8 (" … ") + juce::String (spec.maximum)
                                             : ! spec.enumValues.empty() ? uiText ("Choices", "Enumeração") : juce::String::fromUTF8 ("—");
        if (column == 4) text = spec.midiEnabled ? uiText ("Available", "Permitido") : uiText ("Disabled", "Desativado");
        return text;
    }

    juce::Component* refreshComponentForCell (int row, int column, bool isSelected,
                                               juce::Component* existing) override
    {
        if (parameterAtRow (row) == nullptr)
        {
            delete existing;
            return nullptr;
        }
        auto* cell = dynamic_cast<ParameterCell*> (existing);
        if (cell == nullptr)
        {
            delete existing;
            cell = new ParameterCell (*this);
        }
        cell->update (row, column, isSelected);
        return cell;
    }

    void paintCell (juce::Graphics& g, int row, int column, int width, int height, bool) override
    {
        const auto* spec = parameterAtRow (row);
        if (spec == nullptr) return;
        g.setColour (juce::Colour (0xffdfE5eb));
        g.setFont (column == 2 || column == 3 ? readoutFont (13.f) : uiFont (13.f));
        g.drawText (cellText (*spec, column), 8, 0, width - 12, height, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int) override { updateSelection(); }

    void updateSelection()
    {
        const auto* spec = selected();
        const bool editable = spec != nullptr && ! spec->path.startsWith ("/preset:");
        const bool wasReadOnly = editor.isReadOnly();
        editor.setEnabled (editable);
        if (wasReadOnly != editor.isReadOnly())
            editor.invalidateAccessibilityHandler();
        apply.setEnabled (editable);
        learn.setEnabled (editable && spec->midiEnabled && (spec->hasRange || ! spec->enumValues.empty()
                                                               || spec->type.containsIgnoreCase ("bool")));
        forget.setEnabled (editable);
        if (spec == nullptr)
        {
            selectedName.setText (uiText ("Select a parameter", "Selecione um parâmetro"), juce::dontSendNotification);
            selectedName.setTooltip ({});
            detail.setText (uiText ("Select a control to edit the preset and native signal path.", "Selecione um controle para editar o preset e a prévia nativa."), juce::dontSendNotification);
            editor.clear();
            displayedEditorValue.clear();
            editor.setDescription (uiText ("Select a parameter in the table.", "Selecione um parâmetro na tabela."));
            editor.setTooltip (uiText ("Select a parameter in the table.", "Selecione um parâmetro na tabela."));
            return;
        }
        selectedName.setText (localizedParameterName(spec->name), juce::dontSendNotification);
        selectedName.setTooltip (spec->path);
        juce::String metadata;
        if (! spec->enumValues.empty())
        {
            metadata = uiText ("Allowed values: ", "Valores permitidos: ");
            for (const auto& item : spec->enumValues) metadata += item.first + " ";
        }
        else if (spec->type.containsIgnoreCase("bool")) metadata=uiText ("Choose Yes or No.", "Escolha Sim ou Não.");
        else if (spec->hasRange) {
            metadata=uiText ("Range: ", "Intervalo: ")+juce::String(spec->minimum)+uiText (" to ", " a ")+juce::String(spec->maximum);
            if(spec->step>0.)metadata+=uiText (" · Step: ", " · Passo: ")+juce::String(spec->step);
        }
        else metadata=uiText ("Preset value.", "Valor do preset.");
        detail.setText (metadata.trim(), juce::dontSendNotification);
        editor.setDescription (localizedParameterName (spec->name) + "; " + spec->path);
        editor.setTooltip (metadata.trim());
        displayedEditorValue = value (*spec);
        editor.setText (displayedEditorValue, false);
    }

    void applyEditor()
    {
        const auto* spec = selected();
        if (spec == nullptr) return;
        const auto text = editor.getText().trim();
        juce::var parsed = text;
        juce::String error;
        if (! spec->enumValues.empty())
        {
            bool found = false;
            for (const auto& item : spec->enumValues) if (text == item.first) found = true;
            if (! found) error = uiText ("Use one of the listed values.", "Use um dos valores da enumeração.");
        }
        else if (spec->type.containsIgnoreCase ("bool"))
        {
            if (text.equalsIgnoreCase("true") || text.equalsIgnoreCase("yes") || text.equalsIgnoreCase("sim") || text == "1") parsed = true;
            else if (text.equalsIgnoreCase("false") || text.equalsIgnoreCase("no") || text.equalsIgnoreCase("nao")
                     || text.equalsIgnoreCase(juce::String::fromUTF8("não")) || text == "0") parsed = false;
            else error = uiText ("Use yes/no or 1/0.", "Use sim/não ou 1/0.");
        }
        else if (spec->hasRange)
        {
            char* end = nullptr;
            const auto numericText=text.replaceCharacter(',','.');
            const auto number = std::strtod (numericText.toRawUTF8(), &end);
            if (numericText.isEmpty() || end == numericText.toRawUTF8() || *end != '\0' || ! std::isfinite (number))
                error = uiText ("Enter a finite number.", "Informe um número finito.");
            else if (number < spec->minimum || number > spec->maximum)
                error = "Valor fora do intervalo declarado.";
            else if (spec->type.containsIgnoreCase ("int"))
            {
                if (std::floor (number) != number) error = uiText ("This parameter requires a whole number.", "Este parâmetro exige um inteiro.");
                else parsed = static_cast<juce::int64> (number);
            }
            else parsed = number;
        }
        if (error.isNotEmpty()) { if (onValidationError) onValidationError (error); return; }
        const auto result = document.setValue (spec->path, parsed);
        if (result.failed()) { if (onStatus) onStatus (localizedStateError (result.getErrorMessage())); return; }
        table.updateContent();
        table.repaint();
        if (onEdit) onEdit(spec->path);
        if (onStatus) onStatus (uiText ("Updated parameter: ", "Estado atualizado: ") + localizedParameterName(spec->name));
    }
};

static const juce::StringArray& recoveredSectionIds()
{
    static const juce::StringArray ids { "pedals", "clean", "crunch", "lead",
        "eq-clean", "eq-crunch", "eq-lead", "postfx", "cab-clean", "cab-crunch", "cab-lead" };
    return ids;
}

class PageTabs final : public juce::TabbedComponent
{
public:
    PageTabs():juce::TabbedComponent(juce::TabbedButtonBar::TabsAtTop){}
    std::function<void()> onPageChanged;
    void currentTabChanged(int,const juce::String&) override {if(onPageChanged)onPageChanged();}
};

class MainComponent final : public juce::Component, private juce::Timer
{
public:
    MainComponent()
    {
        setSize (1120, 924);
        setOpaque (true);
        const auto result = catalog.load (modelDirectory());
        if (result.failed()) lastStatus = localizedStateError (result.getErrorMessage());
        const auto presetResult = document.createDefaults (catalog);
        if (presetResult.failed()) lastStatus = localizedStateError (presetResult.getErrorMessage());
        const auto defaultFile = presetRoot().getChildFile ("Default.xml");
        if (defaultFile.existsAsFile())
        {
            const auto load = document.load (defaultFile);
            if (load.failed()) lastStatus = localizedStateError (load.getErrorMessage());
        }
        const auto launchArguments = juce::JUCEApplicationBase::getCommandLineParameterArray();
        const auto presetArgument = launchArguments.indexOf ("--preset");
        juce::File explicitPreset;
        juce::String explicitPresetError;
        if (presetArgument >= 0 && presetArgument + 1 < launchArguments.size())
        {
            const auto load = document.load (juce::File (launchArguments[presetArgument + 1]));
            if (load.failed()) explicitPresetError = load.getErrorMessage();
            else explicitPreset=juce::File(launchArguments[presetArgument+1]);
        }
        else if(presetArgument>=0)
            explicitPresetError=uiText ("Pass a preset path after --preset.", "Informe o caminho de um preset após --preset.");

        midiController=std::make_unique<NativeMidiController>(catalog,document);
        parameters = std::make_unique<ParameterView> (catalog, document);
        parameters->inputModeForDisplay=[this]{return audio.routing.load()==KernelAudio::Routing::stereoDual?1:0;};
        parameters->onStatus = [this] (const juce::String& text) { setStatus (text); };
        parameters->onValidationError = [this] (const juce::String& text)
        {
            // A delayed editor callback must not publish a page-local error elsewhere.
            if (tabs.getCurrentTabIndex() != 1) return;
            setStatus (text);
            parameterValidationStatusActive = true;
        };
        parameters->onEdit = [this](const juce::String& path)
        {
            syncInputMode(path);
            dirty = true;
            if (product != nullptr) product->view.refreshFromDocument();
            refreshPresetName();
        };
        parameters->onLearn = [this] (const ParameterSpec& spec)
        {
            midiMappings->editTarget(spec.externalID);tabs.setCurrentTabIndex(3);
            startMidiLearning(midiMappings->form());
        };
        parameters->onForget = [this] (const ParameterSpec& spec)
        {
            midiController->cancelLearning();
            for(int i=midiController->map().numRoutes();--i>=0;){const auto row=midiController->map().routeAt(i);const auto* type=midi::storage::findMidiType(row.type);
                if(type&&type->targetKind==midi::storage::TargetKind::parameter&&row.target==spec.externalID)midiController->map().removeRouteAt(i);}
            midiController->rebuild();midiMappings->beginNew();midiMappings->refresh();
            setStatus (uiText ("Mapping removed: ", "Vínculo removido: ") + localizedParameterName(spec.name));
        };
        product = std::make_unique<ProductSurface> (catalog, document, modelDirectory(), assetDirectory());
        configureAppearanceChrome();
        setLookAndFeel (&reloadedChrome);
        product->onLanguageRequested = [this] (UiLanguage language) { chooseLanguage (language); };
        utilityLanguageSelector.onLanguageRequested = product->onLanguageRequested;
        product->view.inputModeForDisplay=parameters->inputModeForDisplay;
        product->onStatus = [this] (const juce::String& text) { setStatus (text); };
        product->view.onParameterEdited = [this] (const juce::String& path)
        {
            syncInputMode(path);
            dirty = true;
            parameters->refresh();
            refreshPresetName();
        };
        product->view.onCustomIRRequested=[this](const juce::String& path){chooseCustomIR(path);};
        product->view.onParameterContext=[this](const juce::String& path,juce::Component& source){showParameterContext(path,source);};
        utilities=std::make_unique<UtilitiesPanel>(document);
        utilities->onStatus=[this](const juce::String& text){setStatus(text);};
        utilities->onParameterEdited=[this](const juce::String&){
            dirty=true;parameters->refresh();product->view.refreshFromDocument();refreshPresetName();
        };
        utilities->onTap=[this]{tapGlobalTempo();};
        utilitiesViewport.setViewedComponent(utilities.get(),false);
        utilitiesViewport.setScrollBarsShown(true,false);
        midiMappings=std::make_unique<MidiMappingsPanel>(midiController->map());
        midiMappings->targetsForType=[this](const juce::String& type){return midiTargets(type);};
        midiMappings->parseValue=[this](const auto& row,const auto& text,auto& value){return midiController->parseEditorValue(row,text,value);};
        midiMappings->validateRoute=[this](const auto& row){return midiController->validateForm(row);};
        midiMappings->onMappingsChanged=[this]{midiController->rebuild();midiMappings->refresh();};
        midiMappings->onRouteSaved=[this](int index,bool chosen){midiController->routeSaved(index,chosen);};
        midiMappings->unresolvedPreset=[this](const auto& row){return midiController->isUnresolvedPreset(row);};
        midiMappings->routeDiagnostic=[this](const auto& row){return midiController->diagnostic(row);};
        midiMappings->onStatus=[this](const auto& text){setStatus(text);};
        midiMappings->onLearnRequested=[this](int index,const auto& row){startMidiLearning(row,index);};
        midiMappings->onCancelLearn=[this]{midiController->cancelLearning();midiMappings->setLearning(false);};
        midiMappings->onImport=[this]{chooseMidiMappings(false);};midiMappings->onExport=[this]{chooseMidiMappings(true);};
        midiMappingsViewport.setViewedComponent(midiMappings.get(),false);midiMappingsViewport.setScrollBarsShown(true,false);
        midiController->onLoadPreset=[this](const midiHost::Entry& entry){return loadPreset(entry.file);};
        const auto sectionArgument = launchArguments.indexOf ("--section");
        if (sectionArgument >= 0 && sectionArgument + 1 < launchArguments.size())
        {
            const auto selected = recoveredSectionIds().indexOf (launchArguments[sectionArgument + 1]);
            if (selected >= 0) product->selectSection (selected + 1);
        }

        for (auto* component : std::initializer_list<juce::Component*> {
                 &title, &subtitle, &presetName, &presets, &openPreset, &savePreset,
                 &saveSessionButton, &backToProduct, &utilityLanguageSelector, &tabs, &status, &engineMode,
                 &listenToggle, &testGain, &gainName })
            addAndMakeVisible (component);
       #if JUCE_WINDOWS
        label (title, uiText ("Standalone for Windows", "Standalone para Windows"), 24.0f);
       #else
        label (title, uiText ("Standalone for Mac", "Standalone · reconstrução Mac"), 24.0f);
       #endif
        label (subtitle, uiText ("Native amps, pedals, cabinets, effects, tuner and metronome.", "Amps, pedais, gabinetes e efeitos nativos, com afinador e metrônomo."), 14.0f);
        label (presetName, {});
        label (gainName, {});
        deviceSettingsPage.addAndMakeVisible (meter);
        label (meter, {}, 13.0f);
        meter.setJustificationType (juce::Justification::centredLeft);
        label (status, {}, 12.0f);
        status.setVisible (false);
        engineMode.setLookAndFeel (&reloadedChrome);
        testGain.setLookAndFeel (&reloadedChrome);
        listenToggle.setLookAndFeel (&reloadedChrome);
        listenToggle.setColour (juce::TextButton::buttonColourId, reloadedChromeLook::accent());
        listenToggle.setColour (juce::TextButton::textColourOffId, reloadedChromeLook::base());
        listenToggle.setColour (juce::TextButton::buttonOnColourId, reloadedChromeLook::panel().brighter (.12f));
        listenToggle.setColour (juce::TextButton::textColourOnId, reloadedChromeLook::text());
        listenToggle.onClick = [this] { toggleListening(); };
        presets.setTextWhenNothingSelected (uiText ("Factory presets", "Presets extraídos"));
        presets.setTitle ("Preset atual");
        auto files = presetRoot().findChildFiles (juce::File::findFiles, true, "*.xml");
        files.sort();
        for (const auto& file : files)
        {
            presetFiles.push_back (file);
            presets.addItem (file.getRelativePathFrom (presetRoot()).dropLastCharacters (4),
                             static_cast<int> (presetFiles.size()));
        }
        juce::StringArray presetChoices;
        for(const auto& file:presetFiles)presetChoices.add(file.getRelativePathFrom(presetRoot()).dropLastCharacters(4));
        product->setPresetChoices(presetChoices);
        product->onPresetSelected=[this](int index){if(juce::isPositiveAndBelow(index,int(presetFiles.size())))loadPreset(presetFiles[std::size_t(index)]);};
        product->onPresetStep=[this](int step){
            if(presetFiles.empty())return;
            int current=presets.getSelectedId()-1;
            if(current<0)for(std::size_t i=0;i<presetFiles.size();++i)if(presetFiles[i].getFileNameWithoutExtension()==document.getName()){current=int(i);break;}
            const int count=int(presetFiles.size());
            presets.setSelectedId((current<0?(step>0?0:count-1):(current+step+count)%count)+1,juce::sendNotificationSync);
        };
        product->onOpenPreset=[this]{choosePreset(false);};product->onExportPreset=[this]{choosePreset(true);};
        product->onSaveSession=[this]{saveSession();};product->onToolRequested=[this](int page){tabs.setCurrentTabIndex(page);};
        backToProduct.onClick=[this]{tabs.setCurrentTabIndex(0);};
        presets.onChange = [this]
        {
            const auto index = presets.getSelectedId() - 1;
            if (juce::isPositiveAndBelow (index, static_cast<int> (presetFiles.size())))
                loadPreset (presetFiles[static_cast<std::size_t> (index)]);
        };
        openPreset.onClick = [this] { choosePreset (false); };
        savePreset.onClick = [this] { choosePreset (true); };
        saveSessionButton.onClick = [this] { saveSession(); };
        engineMode.onChange = [this]
        {
            audio.enabled.store (false, std::memory_order_release);
            audio.invalidateModulationMeter();
            product->view.setModulationMeter(0.f,false);
            const auto id=engineMode.getSelectedId();
            audio.mode.store (id>=3?KernelAudio::Mode::nativePath:KernelAudio::Mode::gainTest);
            if (id >= 3 && static_cast<int> (audio.routing.load()) != id - 3)
            {
                const auto result=setInputRouting(document,audio,static_cast<KernelAudio::Routing>(id-3));
                if (result.failed())
                {
                    engineMode.setSelectedId (1, juce::dontSendNotification);
                    refreshListeningButton();
                    setStatus (localizedStateError (result.getErrorMessage()));
                    return;
                }
                dirty=true;parameters->refresh();product->view.refreshFromDocument();
            }
            gainName.setText (id!=2?uiText ("Listening level", "Nível de escuta"):uiText ("Test gain", "Ganho do teste"),juce::dontSendNotification);
            testGain.setTitle (gainName.getText());
            publishNativeParameters();
            audio.enabled.store (id>=2,std::memory_order_release);
            audio.invalidateModulationMeter();
            refreshListeningButton();
            if (id==1) setStatus ({});
            else if (id==2) setStatus (uiText ("Isolated gain test active.", "Teste isolado de ganho ativo."));
            else updateNativeStatus();
        };
        testGain.setRange (-60.0, 0.0, 0.1);
        testGain.setValue (juce::Decibels::gainToDecibels (audio.gain.load()), juce::dontSendNotification);
        testGain.setTextValueSuffix (" dB");
        testGain.setSliderStyle (juce::Slider::LinearHorizontal);
        testGain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 68, 22);
        testGain.onValueChange = [this]
        {
            audio.gain.store (juce::Decibels::decibelsToGain (static_cast<float> (testGain.getValue())));
        };

        label(deviceFreeSelector,{},16.0f);
        deviceFreeSelector.setJustificationType(juce::Justification::centred);
        coverage.setMultiLine (true);
        coverage.setReadOnly (true);
        coverage.setScrollbarsShown (true);
        const auto names = tabLabels();
        juce::Component* pages[] { product.get(), parameters.get(), &utilitiesViewport, &midiMappingsViewport,
            isUiSmokeTest() && ! usesSyntheticAudio()
                ? static_cast<juce::Component*> (&deviceFreeSelector) : &deviceSettingsPage, &coverage };
        for (int i = 0; i < names.size(); ++i)
            tabs.addTab (names[i], reloadedChromeLook::panel(), pages[i], false);
        tabs.setOutline(0);tabs.setIndent(0);
        tabs.onPageChanged=[this]{
            if (parameterValidationStatusActive && tabs.getCurrentTabIndex() != 1)
                setStatus ({});
            resized();
        };
        refreshLanguageChrome();
        refreshMidiMonitor();
        restoreSession(explicitPreset!=juce::File{});
        if(explicitPresetError.isNotEmpty())
            lastStatus=uiText ("Could not open the requested preset: ", "Não foi possível abrir o preset solicitado: ")+localizedStateError(explicitPresetError);
        std::vector<std::tuple<juce::String,int,int>> legacy;
        for(const auto& binding:bindings)legacy.emplace_back(binding.target,binding.channel,binding.controller);
        const auto midiResult=midiController->initialize(presetRoot(),presetFiles,restoredMidiState,legacy,explicitPreset);
        if(midiResult.failed())lastStatus=midiResult.getErrorMessage();
        midiMappings->setEnabled(!midiController->isReadOnly());
        midiMappings->refresh();midiMappings->beginNew();
        midi.setEventCallback([this]{drainMidiEvents();});
        if (!isUiSmokeTest() || usesSyntheticAudio())
            devices.addAudioCallback (&audio);
        if (!isUiSmokeTest())
        {
            devices.addMidiInputDeviceCallback ({}, &midi);
            midiDeviceChanges = juce::MidiDeviceListConnection::make([this] { reconnectMidiInputs(); });
        }
        refreshPresetName();
        setStatus (lastStatus);
        resized();
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        if(uiSmokeFlowMode().isNotEmpty())createUiSmokeFlow();
       #endif
        startTimerHz (15);
        modulationVisualTimer.start();
    }

    ~MainComponent() override
    {
        modulationVisualTimer.stop();
        stopTimer();
        midiDeviceChanges.reset();
        audio.enabled.store (false);
        if (!isUiSmokeTest()) devices.removeMidiInputDeviceCallback ({}, &midi);
        midi.stopNotifications();
        if (!isUiSmokeTest() || usesSyntheticAudio()) devices.removeAudioCallback (&audio);
        saveSession (false);
        if (!isUiSmokeTest() || usesSyntheticAudio()) devices.closeAudioDevice();
        tabs.clearTabs();
        engineMode.setLookAndFeel (nullptr);
        listenToggle.setLookAndFeel (nullptr);
        testGain.setLookAndFeel (nullptr);
        setLookAndFeel(nullptr);
    }

    void paint (juce::Graphics& g) override
    { g.fillAll (reloadedChromeLook::base()); }

    void resized() override
    {
        const bool mainPage=tabs.getCurrentTabIndex()==0;
        for(auto* c:std::initializer_list<juce::Component*>{&title,&subtitle})c->setVisible(false);
        for(auto* c:std::initializer_list<juce::Component*>{&presetName,&presets,&openPreset,&savePreset,&saveSessionButton,&backToProduct,&utilityLanguageSelector})c->setVisible(!mainPage);
        tabs.setTabBarDepth(mainPage?0:32);
        auto area=getLocalBounds();
        status.setBounds (status.isVisible() ? area.removeFromBottom (34).reduced (14, 2) : juce::Rectangle<int>{});
        const bool audioPage = tabs.getCurrentTabIndex() == 4;
        engineMode.setVisible (audioPage);
        if (mainPage)
            product->placeListeningControls (listenToggle, gainName, testGain);
        if(!mainPage){
            if (listenToggle.getParentComponent() != this)
            {
                addAndMakeVisible (listenToggle);
                addAndMakeVisible (gainName);
                addAndMakeVisible (testGain);
            }
            auto monitoring = area.removeFromBottom (36).reduced (14, 4);
            if (audioPage)
                engineMode.setBounds (monitoring.removeFromLeft (268));
            testGain.setBounds (monitoring.removeFromRight (152));
            monitoring.removeFromRight (4);
            gainName.setBounds (monitoring.removeFromRight (108));
            monitoring.removeFromRight (12);
            listenToggle.setBounds (monitoring.removeFromRight (123));
            auto actions=area.removeFromTop(42).reduced(10,5);
            backToProduct.setBounds(actions.removeFromLeft(132));actions.removeFromLeft(10);
            utilityLanguageSelector.setBounds(actions.removeFromRight(86));actions.removeFromRight(8);
            saveSessionButton.setBounds(actions.removeFromRight(112));actions.removeFromRight(6);
            savePreset.setBounds(actions.removeFromRight(120));actions.removeFromRight(6);
            openPreset.setBounds(actions.removeFromRight(106));actions.removeFromRight(8);
            presets.setBounds(actions);presetName.setBounds(area.removeFromTop(28).reduced(12,0));
        }
        tabs.setBounds(area);
        layoutAudioSettings();
        if(utilities!=nullptr)utilities->setSize(juce::jmax(740,utilitiesViewport.getWidth()-16),410);
        if (midiMappings != nullptr)
            midiMappings->setSize (juce::jmax (740, midiMappingsViewport.getWidth() - 16),
                                   juce::jmax (464, midiMappingsViewport.getHeight()));
    }

private:
    void layoutAudioSettings()
    {
        auto area = deviceSettingsPage.getLocalBounds().reduced (12, 4);
        meter.setBounds (area.removeFromBottom (66).reduced (12, 3));
        if (selector != nullptr) selector->setBounds (area);
    }

    void refreshListeningButton()
    {
        const bool listening = audio.enabled.load (std::memory_order_acquire);
        const auto caption = listening ? uiText ("Mute", "Silenciar") : uiText ("Play", "Tocar");
        listenToggle.setButtonText (caption);
        listenToggle.setTitle (caption);
        listenToggle.setToggleState (listening, juce::dontSendNotification);
        listenToggle.setTooltip (listening ? uiText ("Mute guitar monitoring", "Silenciar a escuta da guitarra")
                                            : uiText ("Start guitar monitoring", "Começar a ouvir a guitarra"));
    }

    void showListeningSetup (const juce::String& message)
    {
        tabs.setCurrentTabIndex (4);
        setStatus (message);
    }

    void startListening (bool permissionGranted = false)
    {
        const auto selectDevices = uiText ("Connect your interface and choose an input and output here.",
                                           "Conecte sua interface e escolha a entrada e a saída aqui.");
        if (isUiSmokeTest() && ! usesSyntheticAudio())
        {
            showListeningSetup (selectDevices);
            return;
        }
        const auto* device = devices.getCurrentAudioDevice();
        auto setup = devices.getAudioDeviceSetup();
        if (device == nullptr || device->getActiveOutputChannels().isZero()
            || (device->getActiveInputChannels().isZero() && setup.inputDeviceName.isNotEmpty()))
        {
            showListeningSetup (selectDevices);
            return;
        }
        if (! permissionGranted && ! usesSyntheticAudio() && ! canAccessAudioInput())
        {
            listenToggle.setEnabled (false);
            juce::Component::SafePointer<MainComponent> safe (this);
            requestAudioInputAccess ([safe] (bool granted)
            {
                if (safe == nullptr) return;
                safe->listenToggle.setEnabled (true);
                if (granted) safe->startListening (true);
                else safe->showListeningSetup (uiText ("Allow microphone access in System Settings before playing.",
                                                       "Permita o acesso ao microfone nos Ajustes do Sistema para tocar."));
            });
            return;
        }
        if (device->getActiveInputChannels().isZero())
        {
            auto* type = devices.getCurrentDeviceTypeObject();
            const auto inputNames = type != nullptr ? type->getDeviceNames (true) : juce::StringArray{};
            const auto pairedInput = inputNames.indexOf (setup.outputDeviceName);
            const auto input = pairedInput >= 0 ? pairedInput : type != nullptr ? type->getDefaultDeviceIndex (true) : -1;
            if (! juce::isPositiveAndBelow (input, inputNames.size()))
            {
                showListeningSetup (selectDevices);
                return;
            }
            const auto existing = setup;
            setup.inputDeviceName = inputNames[input];
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();
            setup.inputChannels.setBit (0);
            const auto error = devices.setAudioDeviceSetup (setup, true);
            device = devices.getCurrentAudioDevice();
            if (error.isNotEmpty() || device == nullptr || device->getActiveInputChannels().isZero()
                || device->getActiveOutputChannels().isZero())
            {
                if (error.isNotEmpty()) juce::Logger::writeToLog ("Audio input: " + error);
                const auto restoreError = devices.setAudioDeviceSetup (existing, true);
                if (restoreError.isNotEmpty()) juce::Logger::writeToLog ("Audio restore: " + restoreError);
                showListeningSetup (error.isEmpty() ? selectDevices
                    : uiText ("Could not open the default input. Choose another input here.",
                              "Não foi possível abrir a entrada padrão. Escolha outra entrada aqui."));
                return;
            }
        }
        const auto mode = 3 + static_cast<int> (audio.routing.load());
        if (engineMode.getSelectedId() == mode)
            engineMode.onChange();
        else
            engineMode.setSelectedId (mode, juce::sendNotificationSync);
    }

    void toggleListening()
    {
        if (audio.enabled.load (std::memory_order_acquire))
            engineMode.setSelectedId (1, juce::sendNotificationSync);
        else
            startListening();
    }

    // Keep Main's existing15Hz/66ms parameter/MIDI/DSP publication untouched.
    // This separate message-thread timer only consumes visual audio snapshots.
    class ModulationVisualTimer final : private juce::Timer {
    public:
        explicit ModulationVisualTimer(MainComponent& main):owner(main){}
        void start(){startTimer(16);}
        void stop(){stopTimer();}
    private:
        void timerCallback() override{owner.updateModulationMeter();}
        MainComponent& owner;
    };
    UtilityLookAndFeel reloadedChrome;
    ParameterCatalog catalog;
    PresetDocument document;
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    PackageSmokeDeviceManager devices { usesSyntheticAudio() };
   #else
    juce::AudioDeviceManager devices;
   #endif
    KernelAudio audio;
    NativeIRCache impulseCache;
    MidiCapture midi;
    juce::Array<juce::MidiDeviceInfo> midiInputsToReconnect;
    juce::MidiDeviceListConnection midiDeviceChanges;
    std::unique_ptr<NativeMidiController> midiController;
    std::unique_ptr<MidiMappingsPanel> midiMappings;
    juce::Viewport midiMappingsViewport;
    juce::ValueTree restoredMidiState;
    std::unique_ptr<ParameterView> parameters;
    std::unique_ptr<ProductSurface> product;
    std::unique_ptr<UtilitiesPanel> utilities;
    juce::Viewport utilitiesViewport;
    juce::Component deviceSettingsPage;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Label deviceFreeSelector;
    PageTabs tabs;
    juce::TextEditor coverage;
    juce::Label title, subtitle, presetName, gainName, meter, status;
    juce::ComboBox presets, engineMode;
    juce::TextButton openPreset, savePreset, saveSessionButton, backToProduct, listenToggle;
    LanguageSelector utilityLanguageSelector { true };
    juce::Slider testGain;
    std::vector<juce::File> presetFiles;
    std::vector<MidiBinding> bindings;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lastStatus, lastNativeSignature;
    std::optional<MidiEvent> lastMidiEvent;
    std::uint32_t requestedMissingActiveStages=0;
    dsp::tuner::TunerSnapshot lastTunerReading;
    NativeModulationMeterFrame lastModulationMeterFrame;
    ModulationVisualTimer modulationVisualTimer{*this};
    dsp::timefx::tape::tap::GuiTapState globalTap;
    bool dirty = false;
    bool parameterValidationStatusActive = false;
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    std::unique_ptr<UiSmokeFlow> smokeFlow;
    float syntheticSmokePeak = 0.0f;
   #endif

    static juce::File presetRoot()
    {
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        if(uiSmokeFlowMode().isNotEmpty()&&!useBundledSmokePresets())return uiSmokeDataDirectory().getChildFile("presets");
       #endif
        const auto bundled = bundledResources().getChildFile ("presets");
        return bundled.isDirectory() ? bundled : projectRoot().getChildFile (
            ".work/windows-installer/full-carved/commonappdata/Neural DSP/Archetype Mateus Asato");
    }

    void configureAppearanceChrome()
    {
        const auto colour=[this](int id,juce::Colour value){reloadedChrome.setColour(id,value);};
        colour(juce::ResizableWindow::backgroundColourId,reloadedChromeLook::base());
        colour(juce::Label::textColourId,reloadedChromeLook::text());
        colour(juce::Slider::backgroundColourId,reloadedChromeLook::line());
        colour(juce::Slider::trackColourId,reloadedChromeLook::accent().withAlpha(.7f));
        colour(juce::Slider::thumbColourId,reloadedChromeLook::accent());
        colour(juce::Slider::textBoxTextColourId,reloadedChromeLook::text());
        colour(juce::Slider::textBoxBackgroundColourId,reloadedChromeLook::base());
        colour(juce::Slider::textBoxOutlineColourId,reloadedChromeLook::line());
        colour(juce::ComboBox::backgroundColourId,reloadedChromeLook::panel());
        colour(juce::ComboBox::textColourId,reloadedChromeLook::text());
        colour(juce::ComboBox::outlineColourId,reloadedChromeLook::line());
        colour(juce::ComboBox::buttonColourId,reloadedChromeLook::panel());
        colour(juce::ComboBox::arrowColourId,reloadedChromeLook::accent());
        colour(juce::TextButton::buttonColourId,reloadedChromeLook::panel());
        colour(juce::TextButton::buttonOnColourId,reloadedChromeLook::accent().withAlpha(.2f));
        colour(juce::TextButton::textColourOffId,reloadedChromeLook::text());
        colour(juce::TextButton::textColourOnId,reloadedChromeLook::accent());
        colour(juce::ToggleButton::textColourId,reloadedChromeLook::text());
        colour(juce::ToggleButton::tickColourId,reloadedChromeLook::accent());
        colour(juce::TextEditor::backgroundColourId,reloadedChromeLook::base());
        colour(juce::TextEditor::textColourId,reloadedChromeLook::text());
        colour(juce::TextEditor::highlightColourId,reloadedChromeLook::accent().withAlpha(.3f));
        colour(juce::TextEditor::focusedOutlineColourId,reloadedChromeLook::accent());
        colour(juce::PopupMenu::backgroundColourId,reloadedChromeLook::panel());
        colour(juce::PopupMenu::textColourId,reloadedChromeLook::text());
        colour(juce::PopupMenu::highlightedBackgroundColourId,reloadedChromeLook::accent());
        colour(juce::PopupMenu::highlightedTextColourId,reloadedChromeLook::base());
        colour(juce::TabbedButtonBar::tabOutlineColourId,reloadedChromeLook::line());
        colour(juce::TabbedButtonBar::tabTextColourId,reloadedChromeLook::muted());
        colour(juce::TabbedButtonBar::frontTextColourId,reloadedChromeLook::accent());
        colour(juce::TableHeaderComponent::backgroundColourId,reloadedChromeLook::panel().brighter(.12f));
        colour(juce::TableHeaderComponent::outlineColourId,reloadedChromeLook::line());
        colour(juce::TableHeaderComponent::textColourId,reloadedChromeLook::text());
    }

    static juce::StringArray tabLabels()
    {
        return {
            uiText ("Instrument", "Interface"), uiText ("Parameters", "Parâmetros"),
            uiText ("Tuner and metronome", "Afinador e metrônomo"), uiText ("MIDI mappings", "Mapeamentos MIDI"),
            uiText ("Audio and MIDI", "Áudio e MIDI"), uiText ("Coverage", "Cobertura")
        };
    }

    void refreshLanguageChrome()
    {
        backToProduct.setButtonText (uiText ("Back to Asato", "Voltar ao Asato"));
        openPreset.setButtonText (uiText ("Open preset", "Abrir preset"));
        savePreset.setButtonText (uiText ("Export preset", "Exportar preset"));
        saveSessionButton.setButtonText (uiText ("Save session", "Salvar sessão"));
        utilityLanguageSelector.refreshLanguage();
        const auto names = tabLabels();
        for (int i = 0; i < names.size(); ++i) tabs.setTabName (i, names[i]);
        const int mode = juce::jmax (1, engineMode.getSelectedId());
        engineMode.clear (juce::dontSendNotification);
        engineMode.addItem (uiText ("Muted output", "Saída muda"), 1);
        engineMode.addItem (uiText ("Gain test", "Teste de ganho recuperado"), 2);
        engineMode.addItem (uiText ("Native signal · channel 1", "Prévia nativa · canal 1"), 3);
        engineMode.addItem (uiText ("Native signal · channel 2", "Prévia nativa · canal 2"), 4);
        engineMode.addItem (uiText ("Native signal · stereo", "Prévia nativa · estéreo"), 5);
        engineMode.addItem (uiText ("Native signal · summed", "Prévia nativa · somado"), 6);
        engineMode.setSelectedId (mode, juce::dontSendNotification);
        engineMode.setTitle (uiText ("Listening mode", "Modo de escuta"));
        refreshListeningButton();
        meter.setTitle (uiText ("Device and signal details", "Detalhes do dispositivo e do sinal"));
        gainName.setText (mode == 2 ? uiText ("Test gain", "Ganho do teste")
                                    : uiText ("Listening level", "Nível de escuta"), juce::dontSendNotification);
        testGain.setTitle (gainName.getText());
        deviceFreeSelector.setText (uiText (
            "Interface inspection\n\nAudio and MIDI settings are available in a normal launch.\nDevices stay closed for this inspection.",
            "Inspeção da interface\n\nA configuração de áudio e MIDI fica disponível na abertura normal do app.\nEsta inspeção mantém os dispositivos fechados."),
            juce::dontSendNotification);
       #if JUCE_WINDOWS
        coverage.setText (uiText (
            "Reloaded Standalone for Windows x64\n\n"
            "Presets, native DSP, custom WAV impulse responses and session recall. "
            "Choose your devices in Audio and MIDI when needed. See the release notes for Windows validation.",
            "Reloaded Standalone para Windows x64\n\n"
            "Presets, DSP nativo, impulsos WAV próprios e restauração de sessão. "
            "Quando precisar, escolha os dispositivos em Áudio e MIDI. Consulte as notas da versão para a validação no Windows."),
            false);
       #else
        coverage.setText (uiText (
            "Reloaded Standalone for Apple Silicon\n\n"
            "Presets, parameter editing and session recall. Native pedals, amplifiers, cabinets, EQ, delay and reverb. "
            "Import a WAV impulse response from a microphone menu.\n\n"
            "Continuous controllers, notes and program changes can be mapped from MIDI. Mappings are saved with the session and can be exported.\n\n"
            "The app opens with its output muted. Set up the devices and choose a listening mode to play. "
            "The listening level is independent of the preset. The tuner reads the input while output is muted.\n\n"
            "See the release notes for the archived audio comparisons. Testing with a physical guitar, audio interface and MIDI controller remains pending.",
            "Reloaded Standalone para Apple Silicon\n\n"
            "Presets, edição de parâmetros e restauração de sessão. Pedais, amplificadores, gabinetes, EQ, delay e reverb nativos. "
            "Importe um impulso WAV no menu do microfone.\n\n"
            "Controles contínuos, notas e trocas de programa aceitam mapeamento MIDI. Os mapeamentos ficam na sessão e podem ser exportados.\n\n"
            "O app abre com a saída muda. Configure os dispositivos e escolha um modo de escuta para tocar. "
            "O nível de escuta é independente do preset. O afinador analisa a entrada com a saída muda.\n\n"
            "Consulte as notas da versão para saber quais casos de áudio foram comparados. O ensaio físico com guitarra, interface de áudio e MIDI fica pendente."),
            false);
       #endif
        coverage.applyFontToAllText (uiFont (15.f));
        if (! isUiSmokeTest() || usesSyntheticAudio())
        {
            // JUCE snapshots the translated labels when it creates this view.
            // Keep the existing AudioDeviceManager and its active stream.
            selector = std::make_unique<juce::AudioDeviceSelectorComponent> (devices, 0, 2, 0, 2, true, false, true, false);
            deviceSettingsPage.addAndMakeVisible (*selector);
            layoutAudioSettings();
        }
    }

    void chooseLanguage (UiLanguage language)
    {
        if (isPortuguese() == (language == UiLanguage::portuguese)) return;
        setUiLanguage (language);
        refreshNativeMenu();
        product->refreshLanguage();
        parameters->refreshLanguage();
        utilities->refreshLanguage();
        utilities->showTuner (lastTunerReading, devices.getCurrentAudioDevice() != nullptr);
        midiMappings->refreshLanguage();
        refreshMidiMonitor();
        refreshLanguageChrome();
        refreshPresetChrome();
        if (isLegacySessionMigrationError (lastStatus)) setStatus (lastStatus);
        else if (engineMode.getSelectedId() >= 3) updateNativeStatus();
        else if (engineMode.getSelectedId() == 2) setStatus (uiText ("Isolated gain test active.", "Teste isolado de ganho ativo."));
        else setStatus ({});
        if (! isUiSmokeTest() || uiSmokeDataDirectory() != juce::File{})
        {
            const auto saved = saveUiLanguage (uiPreferenceFile ("ui-language.xml"), language);
            if (saved.failed()) setStatus (saved.getErrorMessage());
        }
    }

    static juce::File sessionFile()
    {
        const auto inspectionDirectory = uiSmokeDataDirectory();
        if (inspectionDirectory != juce::File{}) return inspectionDirectory.getChildFile ("user-session.xml");
        const auto current=nativeSessionFile(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory));
        const auto legacy=projectRoot().getChildFile(".work/standalone-reconstruction/app/user-session.xml");
        // Inspection skips the normal on-disk migration. Keep the existing
        // editing session available until the normal launch migrates it.
        if(isUiSmokeTest()&&!current.exists()&&legacy.existsAsFile())return legacy;
        return current;
    }

    void setStatus (const juce::String& text)
    {
        parameterValidationStatusActive = false;
        lastStatus = text;
        status.setText (isLegacySessionMigrationError (text) ? localizedStateError (text) : text,
                        juce::dontSendNotification);
        status.setTooltip (status.getText());
        const bool visible = status.getText().isNotEmpty();
        if (status.isVisible() != visible)
        {
            status.setVisible (visible);
            if (tabs.getNumTabs() != 0) resized();
        }
    }

    void tapGlobalTempo()
    {
        const auto now=static_cast<std::int64_t>(juce::Time::getMillisecondCounterHiRes());
        const auto event=dsp::timefx::tape::tap::tapGuiAtMilliseconds(globalTap,now);
        if(!event.publish){setStatus(uiText ("Tap received. Keep tapping in time.", "Tap recebido. Continue no ritmo."));return;}
        const auto result=document.setValue("/parameters:tapTempoBpm",static_cast<double>(event.beatsPerMinute));
        if(result.failed()){setStatus(localizedStateError(result.getErrorMessage()));return;}
        dirty=true;parameters->refresh();product->view.refreshFromDocument();refreshPresetName();
        setStatus(uiText ("Tempo: ", "Andamento: ")+juce::String(event.beatsPerMinute,1)+" BPM");
    }

    void syncInputMode(const juce::String& path)
    {
        if(path!="/:selectedMode"&&path!="selectedMode")return;
        const auto result=applyDocumentInputRouting(document,audio);
        if(result.failed()){setStatus(localizedStateError(result.getErrorMessage()));return;}
        if(engineMode.getSelectedId()>=3)engineMode.setSelectedId(static_cast<int>(audio.routing.load())+3,juce::dontSendNotification);
    }

    void refreshPresetName()
    {
        if (product != nullptr)
        {
            product->refreshSelections();
            product->setPresetLabel (document.getName(), dirty, presets.getSelectedId());
        }
        if(utilities!=nullptr)utilities->refreshFromDocument();
        refreshPresetChrome();
        publishNativeParameters();
    }

    void refreshPresetChrome()
    {
        // A restored or imported preset need not belong to the factory list.
        // Keep its name visible in the tools without selecting a different file.
        presets.setTextWhenNothingSelected (document.getName());
        presets.setTitle (uiText ("Current preset: ", "Preset atual: ")+document.getName());
        presetName.setText (document.getName() + (dirty ? uiText (" · edited", " · editado") : "")
                             + uiText ("   |   Controls linked to the native signal path", "   |   Controles vinculados à prévia nativa"), juce::dontSendNotification);
    }

    void publishNativeParameters()
    {
        juce::Component::SafePointer<MainComponent> safe(this);
        impulseCache.refreshAsync(document,[safe]{if(safe!=nullptr){
            safe->publishNativeParameters();
            const auto error=safe->impulseCache.activeError(nativeParametersFromPreset(safe->document));
            if(error.isNotEmpty())safe->setStatus(error);
            else if(safe->engineMode.getSelectedId()<3)
                safe->setStatus(uiText("Impulse responses updated.", "Respostas de impulso atualizadas."));
            else safe->updateNativeStatus();
        }});
        auto parameters=nativeParametersFromPreset(document);impulseCache.populate(parameters);
        requestedMissingActiveStages=parameters.missingActiveStages;
        audio.controls.publish(parameters);
    }

    void updateNativeStatus()
    {
        if (engineMode.getSelectedId()<3) return;
        if(requestedMissingActiveStages&missingRoom) {
            setStatus(uiText ("Cabinet Room is unavailable in this preview.", "A ambiência do gabinete ainda não está disponível nesta prévia."));
            return;
        }
        auto* device=devices.getCurrentAudioDevice();
        if (device==nullptr) {
            setStatus(uiText ("Native signal selected. Set up inputs and outputs in Audio and MIDI.", "Prévia selecionada. Configure entrada e saída na aba Áudio e MIDI."));
            return;
        }
        const double rate=device->getCurrentSampleRate();
        if (rate!=32000.0&&rate!=44100.0&&rate!=48000.0&&rate!=88200.0&&rate!=96000.0&&rate!=176400.0&&rate!=192000.0) {
            setStatus(uiText ("Select 32, 44.1, 48, 88.2, 96, 176.4 or 192 kHz in Audio and MIDI.", "Selecione 32; 44,1; 48; 88,2; 96; 176,4 ou 192 kHz na aba Áudio e MIDI."));
            return;
        }
        if (!audio.nativePathSupported.load()) {
            setStatus(uiText ("This configuration is outside the validated processing range.", "Configuração fora do domínio de processamento validado."));
            return;
        }
        const auto irError=impulseCache.activeError(nativeParametersFromPreset(document));
        if(irError.isNotEmpty()){setStatus(irError);return;}
        const auto missing=missingNativeStagesText(audio.missingActiveStages.load(), isPortuguese());
        setStatus(missing.isEmpty()?juce::String{}
            :uiText ("Native processing active. Unavailable stages: ", "Prévia ativa. Estágios ainda fora da cadeia: ")+missing);
    }

    juce::Result loadPreset (const juce::File& file)
    {
        const auto result = document.load (file);
        if (result.failed()) { setStatus (localizedStateError (result.getErrorMessage())); return result; }
        syncInputMode("selectedMode");
        const auto chosen=std::find(presetFiles.begin(),presetFiles.end(),file);
        presets.setSelectedId(chosen==presetFiles.end()?0:int(chosen-presetFiles.begin())+1,juce::dontSendNotification);
        if(midiController)midiController->loadedFile(file);
        if(midiMappings)midiMappings->refreshDestinations();
        dirty = false;
        parameters->refresh();
        product->view.refreshFromDocument();
        refreshPresetName();
        // Publication above precedes the recovery ticket. A rejected stream
        // can prepare this newly loaded preset on its own audio callback.
        audio.requestRecoveryForPresetLoad();
        setStatus (uiText ("Loaded preset: ", "Preset importado: ") + file.getFileName());
        return juce::Result::ok();
    }

    void choosePreset (bool save)
    {
        chooser = std::make_unique<juce::FileChooser> (
            save ? uiText ("Export preset", "Exportar preset recuperado") : uiText ("Open preset", "Abrir preset"), save ? sessionFile().getSiblingFile ("Recovered.xml") : presetRoot(), "*.xml");
        const auto flags = save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                               | juce::FileBrowserComponent::warnAboutOverwriting
                                : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<MainComponent> safe (this);
        chooser->launchAsync (flags, [safe, save] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            if (save)
            {
                if (!uiSmokeWriteAllowed (fc.getResult())) return;
                const auto result = safe->document.save (fc.getResult());
                safe->setStatus (result.wasOk() ? uiText ("Exported preset: ", "Preset exportado: ") + fc.getResult().getFileName() : localizedStateError (result.getErrorMessage()));
            }
            else safe->loadPreset (fc.getResult());
        });
    }

    void chooseCustomIR(const juce::String& microphoneProperty)
    {
        if(!microphoneProperty.endsWith("MicType"))return;
        chooser=std::make_unique<juce::FileChooser>(uiText ("Import custom IR", "Importar IR próprio"),juce::File(),"*.wav");
        juce::Component::SafePointer<MainComponent> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
            [safe,microphoneProperty](const juce::FileChooser& selection){
                if(safe==nullptr||selection.getResult()==juce::File())return;
                const auto fileProperty=microphoneProperty.dropLastCharacters(7)+"ChosenIRFilePath";
                auto result=safe->document.setValue(fileProperty,selection.getResult().getFullPathName());
                if(result.wasOk())result=safe->document.setValue(microphoneProperty,10);
                if(result.failed()){safe->setStatus(localizedStateError(result.getErrorMessage()));return;}
                safe->impulseCache.invalidateFile (fileProperty);
                safe->dirty=true;safe->parameters->refresh();safe->product->view.refreshFromDocument();
                safe->refreshPresetName();safe->setStatus(uiText ("Preparing custom IR…", "Preparando IR próprio…"));
            });
    }

    void restoreSession(bool explicitPresetLoaded)
    {
        if(!isUiSmokeTest())
        {
            const auto migration=migrateLegacySession(projectRoot().getChildFile(".work/standalone-reconstruction/app/user-session.xml"),sessionFile());
            if(migration.failed())lastStatus=migration.getErrorMessage();
        }
        juce::ValueTree saved;
        if (const auto xml = juce::XmlDocument::parse (sessionFile()))
            if (xml->hasTagName ("reloadedStandaloneSession")) saved = juce::ValueTree::fromXml (*xml);
        if (sessionFile().existsAsFile() && ! supportedSession (saved))
            lastStatus = uiText ("Invalid or unsupported session. The original file was kept.", "Sessão inválida ou de outra versão; arquivo original preservado.");
        if (supportedSession(saved))
        {
            juce::MemoryBlock bytes;
            if (!explicitPresetLoaded
                && bytes.fromBase64Encoding (saved.getProperty ("presetData").toString()))
            {
                const auto result = document.loadData (bytes.getData(), bytes.getSize());
                if (result.failed()) lastStatus = uiText ("Session: ", "Sessão: ") + localizedStateError (result.getErrorMessage());
            }
            bindings = bindingsFromTree (saved.getChildWithName ("midiBindings"));
            restoredMidiState=midiStateFromSession(saved);
        }
        auto audioXml = juce::XmlDocument::parse (supportedSession(saved)?saved.getProperty ("audioDeviceXml").toString():juce::String());
        // Devices are restored, while sound always remains explicitly disabled.
        audio.enabled.store (false);
        if (supportedSession (saved))
            audio.routing.store(static_cast<KernelAudio::Routing>(inputRoutingFromSession(saved,static_cast<int>(audio.routing.load()))));
        syncInputMode("selectedMode");
        if (! isUiSmokeTest())
        {
            const auto error = restoreAudioDevices (devices, audioXml.get());
            if (error.isNotEmpty()) lastStatus = uiText ("Audio: ", "Áudio: ") + error;
        }
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        else if (usesSyntheticAudio())
        {
            juce::AudioDeviceManager::AudioDeviceSetup setup;
            setup.inputDeviceName = PackageSmokeDevice::deviceName;
            setup.outputDeviceName = PackageSmokeDevice::deviceName;
            setup.sampleRate = PackageSmokeDevice::sampleRate;
            setup.bufferSize = PackageSmokeDevice::blockSize;
            const auto error = devices.initialise (1, 2, nullptr, false, {}, &setup);
            if (error.isNotEmpty()) lastStatus = error;
        }
       #endif
        else if (lastStatus.isEmpty())
            lastStatus = uiText ("Visual inspection. Audio devices are closed.", "Inspeção visual: nenhum dispositivo de áudio aberto.");
        if (parameters != nullptr) parameters->refresh();
        if (product != nullptr) product->view.refreshFromDocument();
    }

    void reconnectMidiInputs()
    {
        const auto available = juce::MidiInput::getAvailableDevices();
        const auto isPresent = [&available] (const juce::String& identifier)
        {
            return std::any_of(available.begin(), available.end(), [&identifier] (const auto& input)
            {
                return input.identifier == identifier;
            });
        };

        // A disposed CoreMIDI port can still have an enabled entry in the device manager.
        if (const auto setup = devices.createStateXml())
        {
            for (const auto* input : setup->getChildWithTagNameIterator("MIDIINPUT"))
            {
                const auto identifier = input->getStringAttribute("identifier");
                if (identifier.isEmpty() || isPresent(identifier) || ! devices.isMidiInputDeviceEnabled(identifier))
                    continue;
                midiInputsToReconnect.addIfNotAlreadyThere({input->getStringAttribute("name"), identifier});
                devices.setMidiInputDeviceEnabled(identifier, false);
            }
        }

        for (int i = midiInputsToReconnect.size(); --i >= 0;)
        {
            const auto& identifier = midiInputsToReconnect.getReference(i).identifier;
            if (! isPresent(identifier))
                continue;
            devices.setMidiInputDeviceEnabled(identifier, true);
            if (devices.isMidiInputDeviceEnabled(identifier))
                midiInputsToReconnect.remove(i);
        }
    }

    void saveSession (bool showResult = true)
    {
        if (isUiSmokeTest()&&!showResult) return;
        juce::ValueTree previous;
        if(sessionFile().existsAsFile())
        {
            const auto xml=juce::XmlDocument::parse(sessionFile());
            if(xml!=nullptr)previous=juce::ValueTree::fromXml(*xml);
            if(!supportedSession(previous))
            {
                if(showResult)setStatus(uiText ("Invalid or unsupported existing session. The file was kept.", "Sessão existente inválida ou de outra versão; arquivo preservado."));
                return;
            }
        }
        auto audioXml=isUiSmokeTest()?std::unique_ptr<juce::XmlElement>():devices.createStateXml();
        if (audioXml != nullptr)
        {
            preserveDisconnectedMidiInputs(*audioXml, previous.getProperty("audioDeviceXml").toString(),
                                           juce::MidiInput::getAvailableDevices());
            for (const auto& device : midiInputsToReconnect)
            {
                juce::XmlElement input("MIDIINPUT");
                input.setAttribute("identifier", device.identifier);
                input.setAttribute("name", device.name);
                appendMidiInputIfMissing(*audioXml, input);
            }
        }
        const auto legacy=previous.getChildWithName("midiBindings");
        const auto saved=updatedSession(previous,document.toBytes(),legacy.isValid()?legacy:bindingsToTree(bindings),audioXml.get(),midiController->stateForSave(),static_cast<int>(audio.routing.load()));
        const auto directory = sessionFile().getParentDirectory().createDirectory();
        juce::TemporaryFile temporary(sessionFile());
        const bool ok = directory.wasOk()&&saved.isValid()
            &&saved.createXml()->writeTo(temporary.getFile())&&temporary.overwriteTargetFileWithTemporary();
        if(!ok)juce::Logger::writeToLog("SESSION save failed: "+sessionFile().getFullPathName());
        if (showResult) setStatus (ok ? uiText ("Session saved.", "Sessão salva.") : uiText ("Could not save the session.", "Não foi possível salvar a sessão."));
    }

    std::vector<MidiMappingsPanel::Choice> midiTargets(const juce::String& type)const
    {
        std::vector<MidiMappingsPanel::Choice> choices;const auto* spec=midi::storage::findMidiType(type);if(!spec)return choices;
        if(spec->targetKind==midi::storage::TargetKind::parameter){
            for(const auto& target:midiController->router().parameterTargets()){
                if(!midi::parameters::isValidMapping(target.mapping))continue;
                if(type.endsWith("_toggle")){float out=0;if(!midi::parameters::applyToggle(target.mapping,0.f,out))continue;}
                if(const auto* parameter=catalog.find(target.path))choices.push_back({target.id,localizedParameterGroup(parameter->group)+" / "+localizedParameterName(parameter->name)});
            }
        }else if(spec->targetKind==midi::storage::TargetKind::preset){
            for(const auto& entry:midiController->presets().entries())if(entry.available){
                auto label=entry.label;unsigned same=0;for(const auto& other:midiController->presets().entries())if(other.available&&other.label==entry.label)++same;
                if(same>1)label+=" / "+entry.file.getRelativePathFrom(presetRoot());choices.push_back({NativeMidiController::keyText(entry.key),label});
            }
        }else if(spec->targetKind==midi::storage::TargetKind::action){
            choices.push_back({"tapTempo",uiText ("Global tap tempo", "Tap global")});choices.push_back({"delayTapTempo",uiText ("Delay tap tempo", "Tap do delay")});
        }
        return choices;
    }

    bool canLearnParameter (const juce::String& path) const
    {
        const auto* spec = catalog.find (path);
        if (spec == nullptr || midiController == nullptr || midiController->isReadOnly()) return false;
        for (const auto& choice : midiTargets ("cc_absolute"))
            if (choice.id == spec->externalID) return true;
        return false;
    }

    void performParameterContextAction (const juce::String& path, int action)
    {
        const auto* spec = catalog.find (path);
        if (action == 1)
        {
            if (product->view.resetParameterToDefault (path))
                setStatus (uiText ("Restored default: ", "Padrão restaurado: ")
                           + localizedParameterName (spec != nullptr ? spec->name : path));
        }
        else if (action == 2 && spec != nullptr && canLearnParameter (path))
        {
            midiMappings->editTarget (spec->externalID);
            tabs.setCurrentTabIndex (3);
            startMidiLearning (midiMappings->form());
        }
        else if (action == 3 && spec != nullptr)
        {
            // Navigating to an existing map does not edit a route or cancel learning.
            tabs.setCurrentTabIndex (3);
            for (int i = 0; i < midiController->map().numRoutes(); ++i)
            {
                const auto row = midiController->map().routeAt (i);
                const auto* type = midi::storage::findMidiType (row.type);
                if (type != nullptr && type->targetKind == midi::storage::TargetKind::parameter
                    && row.target == spec->externalID)
                {
                    midiMappings->selectRoute (i);
                    return;
                }
            }
            setStatus (uiText ("No MIDI mapping for ", "Nenhum mapeamento MIDI para ")
                       + localizedParameterName (spec->name) + ".");
        }
    }

    void showParameterContext (const juce::String& path, juce::Component& source)
    {
        juce::PopupMenu menu;
        menu.addItem (1, uiText ("Reset parameter", "Restaurar padrão"), product->view.canResetParameter (path));
        menu.addSeparator();
        menu.addItem (2, uiText ("Learn MIDI", "Aprender MIDI"), canLearnParameter (path));
        menu.addItem (3, uiText ("Show MIDI mappings", "Mostrar mapeamentos MIDI"), catalog.find (path) != nullptr);
        juce::Component::SafePointer<MainComponent> safe (this);
        // The requesting control is also the anchor for keyboard and AX actions.
        // A stale mouse position must not place their menu elsewhere on screen.
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&source),
                            [safe, path] (int action)
        {
            if (safe != nullptr && action != 0) safe->performParameterContextAction (path, action);
        });
    }

    void startMidiLearning(const midi::storage::MidiRoute& row,int editingIndex=-1)
    {
        const auto result=midiController->beginLearning(row,editingIndex,juce::Time::getMillisecondCounterHiRes());
        midiMappings->setLearning(result.wasOk());
        setStatus(result.wasOk()?uiText ("MIDI Learn is active. Move a controller or press the buttons. Cancel to stop learning.", "Aprendendo MIDI: mova o controle ou pressione os botões. Cancelar encerra a coleta."):result.getErrorMessage());
    }

    void chooseMidiMappings(bool save)
    {
        chooser=std::make_unique<juce::FileChooser>(save?uiText ("Export MIDI mappings", "Exportar mapeamentos MIDI"):uiText ("Import MIDI mappings", "Importar mapeamentos MIDI"),
            sessionFile().getSiblingFile("Mapeamentos.midimap"),"*.midimap;*.xml");
        const auto flags=save?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting:
            juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<MainComponent> safe(this);
        chooser->launchAsync(flags,[safe,save](const juce::FileChooser& selection){
            if(safe==nullptr||selection.getResult()==juce::File())return;const auto file=selection.getResult();
            if(save){if(!uiSmokeWriteAllowed(file))return;const auto bytes=safe->midiController->exportMappings();const auto ok=file.replaceWithData(bytes.getData(),bytes.getSize());
                safe->setStatus(ok?uiText ("MIDI mappings exported.", "Mapeamentos MIDI exportados."):uiText ("Could not export MIDI mappings.", "Não foi possível exportar os mapeamentos."));}
            else {
                juce::MemoryBlock bytes;if(file.getSize()>16*1024*1024||!file.loadFileAsData(bytes)){safe->setStatus(uiText ("Could not read the MIDI file (16 MiB limit).", "Não foi possível ler o arquivo MIDI (máximo 16 MiB)."));return;}
                const auto result=safe->midiController->importMappings(bytes.getData(),bytes.getSize());
                if(result.wasOk()){safe->midiMappings->beginNew();safe->midiMappings->refresh();}
                safe->setStatus(result.wasOk()?uiText ("Mappings imported. Assign a target to any unknown preset IDs.", "Mapeamentos importados. IDs de presets externos precisam de um destino conhecido."):result.getErrorMessage());
            }
        });
    }

    juce::String midiEventText() const
    {
        if (! lastMidiEvent) return uiText ("No MIDI received", "Nenhum MIDI recebido");
        return lastMidiEvent->describe (isPortuguese());
    }

    void refreshMidiMonitor()
    {
        midiMappings->setMonitor (midiEventText() + (lastMidiEvent
            ? uiText ("   · Dropped: ", "   · Descartados: ") + juce::String (midi.dropped.load()) : juce::String{}));
    }

    bool handleMidi(const MidiEvent& event)
    {
        lastMidiEvent = event;
        const auto result=midiController->process(event.bytes.data(),event.byteCount,event.captureMilliseconds);
        if(result.presetsChanged)dirty=result.editedAfterLastPreset;
        else if(result.parametersChanged||result.tapsChanged)dirty=true;
        if(result.learned){midiMappings->refresh();midiMappings->selectRoute(result.learnedIndex);setStatus(uiText ("MIDI mapping learned.", "Mapeamento MIDI aprendido."));}
        midiMappings->setLearning(midiController->isLearning());
        if(result.error.isNotEmpty())setStatus(localizedStateError(result.error,true));
        return result.presetsChanged||result.parametersChanged||result.tapsChanged;
    }

    void drainMidiEvents()
    {
        const auto events=midi.drain();bool changed=false;
        for(const auto& event:events)changed=handleMidi(event)||changed;
        if(!events.empty())refreshMidiMonitor();
        if(changed){publishNativeParameters();parameters->refresh();product->view.refreshFromDocument();refreshPresetName();}
    }

   #if defined(RELOADED_UI_SMOKE_FLOWS)
    juce::String uiSmokeMidiTarget() const
    {
        const auto* parameter=catalog.find("/parameters:inputGain");
        if(!parameter||!parameter->midiEnabled||parameter->externalID.isEmpty())return {};
        for(const auto& choice:midiTargets("cc_absolute"))if(choice.id==parameter->externalID)return choice.id;
        return {}; // Do not invent a parameter ID or fall back to another target.
    }
    juce::Result uiSmokeExpectMidiRoute(int count,int index,int controller,int channelNumber,
                                       std::uint32_t expectedID=0)
    {
        const auto target=uiSmokeMidiTarget();const auto data=uiSmokeDataDirectory();
        if(!isUiSmokeTest()||data==juce::File{}||!sessionFile().isAChildOf(data)
           ||midiController->isReadOnly()||midiController->isLearning()||target.isEmpty()
           ||midiController->map().numRoutes()!=count||index<0||index>=count)
            return juce::Result::fail("Private MIDI route precondition/count differs");
        const auto row=midiController->map().routeAt(index);
        if(!row.hasRoutingID||row.routingID==0||!row.enabled||row.type!="cc_absolute"||row.target!=target
           ||row.data1!=controller||row.midiChannel!=channelNumber-1||row.data2!=0
           ||!row.value.toString().isEmpty()||(expectedID!=0&&row.routingID!=expectedID))
            return juce::Result::fail("MIDI route ID/type/target/CC/channel differs");
        return midiController->validateForm(row);
    }
    void addPackageAudioSmokeChecks (const juce::File& data)
    {
        const auto ok = [] { return juce::Result::ok(); };
        const auto savedPreset = data.getChildFile ("expected-package-preset.state");
        if (uiSmokeFlowMode() == "package-restore")
        {
            smokeFlow->add ("restore", ok, [this, savedPreset]
            {
                contracts::PresetDocument expected;
                const auto loaded = expected.load (savedPreset);
                if (loaded.failed()) return loaded;
                return UiSmokeFlow::expect (isPortuguese() && !audio.enabled.load() && !midiController->isReadOnly()
                    && document.tree().isEquivalentTo (expected.tree()),
                    "The saved language or preset did not restore with monitoring muted");
            });
            return;
        }

        const auto defaultName = document.getName();
        smokeFlow->add ("bundled-default", ok, [this]
        {
            return UiSmokeFlow::expect (document.getName() == "Default" && !isPortuguese()
                && presetFiles.size() == 219u && presetRoot() == bundledResources().getChildFile ("presets")
                && !midiController->isReadOnly() && midiController->presets().entries().size() == presetFiles.size(),
                "The packaged Default preset, writable MIDI catalog, 219 presets and English must be available");
        });
        smokeFlow->add ("devices", [this] { return UiSmokeFlow::click (product->uiSmokeButton ("tool", 2)); },
            [this]
            {
                const auto setup = devices.getAudioDeviceSetup();
                return UiSmokeFlow::expect (tabs.getCurrentTabIndex() == 4 && selector != nullptr
                    && setup.inputDeviceName == PackageSmokeDevice::deviceName
                    && setup.outputDeviceName == PackageSmokeDevice::deviceName,
                    "Audio and MIDI did not show the selected synthetic device");
            });
        smokeFlow->add ("back-to-instrument", [this] { return UiSmokeFlow::click (&backToProduct); },
            [this] { return UiSmokeFlow::expect (tabs.getCurrentTabIndex() == 0, "Instrument page did not return"); },
            false);
        smokeFlow->add ("play", [this] { return UiSmokeFlow::click (&listenToggle); }, [this]
        {
            auto* device = dynamic_cast<PackageSmokeDevice*> (devices.getCurrentAudioDevice());
            syntheticSmokePeak = device->measureOutput();
            return UiSmokeFlow::expect (audio.enabled.load() && audio.nativePathSupported.load()
                && audio.nonFiniteOutputSamples.load() == 0 && std::isfinite (syntheticSmokePeak)
                && syntheticSmokePeak > 0.0f && syntheticSmokePeak <= 1.0f,
                "Play did not render finite, audible synthetic input through the monitoring callback");
        });
        smokeFlow->add ("mute", [this] { return UiSmokeFlow::click (&listenToggle); }, [this]
        {
            auto* device = dynamic_cast<PackageSmokeDevice*> (devices.getCurrentAudioDevice());
            syntheticSmokePeak = device->measureOutput();
            return UiSmokeFlow::expect (!audio.enabled.load() && syntheticSmokePeak == 0.0f,
                "Mute did not silence the monitoring callback");
        });
        smokeFlow->add ("preset-at-150-percent", [this]
        {
            juce::Desktop::getInstance().setGlobalScaleFactor (1.5f);
            return UiSmokeFlow::click (product->uiSmokeButton ("next"));
        }, [this, defaultName]
        {
            const auto* next = product->uiSmokeButton ("next");
            return UiSmokeFlow::expect (document.getName() != defaultName && next != nullptr
                && juce::Desktop::getInstance().getGlobalScaleFactor() == 1.5f
                && product->getLocalBounds().contains (product->getLocalArea (next, next->getLocalBounds())),
                "Preset navigation or the next button layout failed at 150% client scale");
        });
        smokeFlow->add ("portuguese", [this]
        {
            juce::Desktop::getInstance().setGlobalScaleFactor (1.0f);
            return UiSmokeFlow::click (product->uiSmokeButton ("language", 1));
        }, [] { return UiSmokeFlow::expect (isPortuguese(), "The PT language button did not take effect"); });
        smokeFlow->add ("save-session", [this] { return UiSmokeFlow::click (product->uiSmokeButton ("session")); },
            [this, savedPreset]
            {
                if (!sessionFile().existsAsFile() || savedPreset.exists() || savedPreset.isSymbolicLink())
                    return juce::Result::fail ("The isolated session could not be saved");
                return document.save (savedPreset);
            }, false);
    }

    void createUiSmokeFlow()
    {
        const auto data=uiSmokeDataDirectory();
        smokeFlow=std::make_unique<UiSmokeFlow>(data,uiSmokeFlowMode(),[this]{
            auto* state=new juce::DynamicObject();
            state->setProperty("page",tabs.getCurrentTabIndex());
            state->setProperty("section",product->view.currentSection());
            state->setProperty("preset",document.getName());
            state->setProperty("selectedAmp",document.getValue("selectedAmp"));
            state->setProperty("inputGain",document.getValue("/parameters:inputGain"));
            state->setProperty("reverbMode",document.getValue("/parameters/fxParameters/reverb:reverbMode"));
            state->setProperty("status",status.getText());
            state->setProperty("parameter_validation_status",parameterValidationStatusActive);
            state->setProperty("dirty",dirty);
            state->setProperty("device_open",devices.getCurrentAudioDevice()!=nullptr);
            state->setProperty("audio_enabled",audio.enabled.load());
            if (usesSyntheticAudio())
            {
                state->setProperty ("synthetic_audio_peak", syntheticSmokePeak);
                state->setProperty ("monitor_sample_rate", PackageSmokeDevice::sampleRate);
                state->setProperty ("monitor_block_size", PackageSmokeDevice::blockSize);
                state->setProperty ("client_scale", juce::Desktop::getInstance().getGlobalScaleFactor());
            }
            state->setProperty("midi_route_count",midiController->map().numRoutes());
            state->setProperty("midi_read_only",midiController->isReadOnly());
            state->setProperty("midi_learning",midiController->isLearning());
            state->setProperty("midi_editor",midiMappings->uiSmokeState());
            juce::MemoryOutputStream midiBytes;midiController->stateForSave().writeToStream(midiBytes);
            state->setProperty("midi_state_base64",midiBytes.getMemoryBlock().toBase64Encoding());
            return juce::var(state);
        });
        const auto ok=[]{return juce::Result::ok();};
        auto page=[this](int expected){return UiSmokeFlow::expect(tabs.getCurrentTabIndex()==expected,"Unexpected page");};
        auto section=[this](const juce::String& expected){
            return UiSmokeFlow::expect(tabs.getCurrentTabIndex()==0&&product->view.currentSection()==expected,"Unexpected section: "+product->view.currentSection());
        };
        if (isPackageAudioValidation())
        {
            addPackageAudioSmokeChecks (data);
            return;
        }
        if(isPackagePreview()){
            const juce::StringArray amps{"clean","crunch","lead"};
            const auto amp=amps[juce::jlimit(0,2,document.getValue("selectedAmp").toString().getIntValue())];
            smokeFlow->add("amplifier",[this]{return UiSmokeFlow::click(product->uiSmokeButton("family",1));},
                [this,section,amp]{
                    if(presetFiles.size()!=219u||presetRoot()!=bundledResources().getChildFile("presets")
                        ||document.getName()!="Default"||midiController->isReadOnly())
                        return juce::Result::fail("Package preview did not load the bundled Default preset and library");
                    return section(amp);
                });
            smokeFlow->add("cabinet",[this]{return UiSmokeFlow::click(product->uiSmokeButton("family",2));},
                [section,amp]{return section("cab-"+amp);});
            return;
        }
        if(uiSmokeFlowMode()=="restore"){
            smokeFlow->add("restored-session",ok,[this,data,section]{
                const auto presetFile=data.getChildFile("expected-preset.bin"),midiFile=data.getChildFile("expected-midi.bin");
                if(!presetFile.existsAsFile()||presetFile.isSymbolicLink()||!midiFile.existsAsFile()||midiFile.isSymbolicLink())
                    return juce::Result::fail("Expected-state file missing or linked");
                contracts::PresetDocument expected;
                auto result=expected.load(presetFile);if(result.failed())return result;
                if(!document.tree().isEquivalentTo(expected.tree()))return juce::Result::fail("Preset differs after fresh-process session restore");
                juce::MemoryBlock bytes;
                if(!midiFile.loadFileAsData(bytes))return juce::Result::fail("Expected MIDI state missing");
                const auto midiState=juce::ValueTree::readFromData(bytes.getData(),bytes.getSize());
                if(!midiState.isValid()||!midiController->stateForSave().isEquivalentTo(midiState))
                    return juce::Result::fail("MIDI session state differs after fresh process");
                auto midiCheck=uiSmokeExpectMidiRoute(1,0,22,2);if(midiCheck.failed())return midiCheck;
                const juce::StringArray amps{"clean","crunch","lead"};
                return section(amps[juce::jlimit(0,2,document.getValue("selectedAmp").toString().getIntValue())]);
            });
            smokeFlow->add("restored-midi-page",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",1));},
                [this,page]{return page(3).failed()?page(3):uiSmokeExpectMidiRoute(1,0,22,2);});
            smokeFlow->add("restored-midi-selected",[this]{return midiMappings->uiSmokeSelectRoute(0);},[this]{
                auto result=uiSmokeExpectMidiRoute(1,0,22,2);if(result.failed())return result;
                return midiMappings->uiSmokeVerifyForm(1,0);
            });
            smokeFlow->add("back-from-restored-midi",[this]{return UiSmokeFlow::click(&backToProduct);},[page]{return page(0);},false);
            smokeFlow->add("restored-parameters",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",3));},
                [this,page]{return UiSmokeFlow::expect(page(1).wasOk()&&document.getValue("/parameters:inputGain").toString().getDoubleValue()==1.5,"Edited value was not restored");});
            return;
        }
        smokeFlow->add("start",ok,[this]{
            return UiSmokeFlow::expect(document.getName()=="000 Teste A"&&tabs.getCurrentTabIndex()==0
                && &getLookAndFeel()==&reloadedChrome,"Unexpected starting preset, page or Reloaded appearance");
        });
        smokeFlow->add("next-preset",[this]{return UiSmokeFlow::click(product->uiSmokeButton("next"));},
            [this]{return UiSmokeFlow::expect(document.getName()=="001 Teste B"&&document.getValue("selectedAmp").toString().getIntValue()==1,"Next preset callback failed");});
        smokeFlow->add("previous-preset",[this]{return UiSmokeFlow::click(product->uiSmokeButton("previous"));},
            [this]{return UiSmokeFlow::expect(document.getName()=="000 Teste A"&&document.getValue("selectedAmp").toString().getIntValue()==0,"Previous preset callback failed");},false);
        const auto addSection=[this,section](const juce::String& name,const juce::String& action,int index){
            smokeFlow->add(name,[this,action,index]{return UiSmokeFlow::click(product->uiSmokeButton(action,index));},
                [section,name]{return section(name);});
        };
        addSection("pedals","family",0);
        addSection("clean","family",1);
        addSection("crunch","amp",1);
        addSection("lead","amp",2);
        addSection("eq-lead","family",3);
        addSection("eq-clean","amp",0);
        addSection("eq-crunch","amp",1);
        addSection("cab-crunch","family",2);
        addSection("cab-clean","amp",0);
        addSection("cab-lead","amp",2);
        addSection("postfx","family",4);
        smokeFlow->add("parameters",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",3));},[this,page]{
            return UiSmokeFlow::expect(page(1).wasOk()&&!parameterValidationStatusActive
                &&status.getText()=="Preset importado: 000 Teste A.xml",
                "Preset import diagnostic changed during navigation");
        });
        const auto modeKey=[this](const juce::String& label){
            if(const auto* spec=catalog.find("/parameters/fxParameters/reverb:reverbMode"))
                for(const auto& item:spec->enumValues)if(item.second.equalsIgnoreCase(label))return item.first;
            return juce::String{};
        };
        const auto hallKey=modeKey("Hall"),plateKey=modeKey("Plate");
        smokeFlow->add("select-hall",[this,hallKey]{
            if(hallKey.isEmpty())return juce::Result::fail("Hall choice is absent from the catalog");
            return parameters->uiSmokeEdit("/parameters/fxParameters/reverb:reverbMode",hallKey);
        },[this,hallKey]{return UiSmokeFlow::expect(document.getValue("/parameters/fxParameters/reverb:reverbMode").toString()==hallKey,"Hall edit failed");},false);
        smokeFlow->add("back-for-hall",[this]{return UiSmokeFlow::click(&backToProduct);},[page]{return page(0);},false);
        smokeFlow->add("postfx-hall",[this]{return UiSmokeFlow::click(product->uiSmokeButton("family",4));},
            [this,section,hallKey]{return UiSmokeFlow::expect(section("postfx").wasOk()&&document.getValue("/parameters/fxParameters/reverb:reverbMode").toString()==hallKey,"Hall view state differs");});
        smokeFlow->add("return-from-hall",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",3));},[page]{return page(1);},false);
        smokeFlow->add("restore-plate",[this,plateKey]{
            if(plateKey.isEmpty())return juce::Result::fail("Plate choice is absent from the catalog");
            return parameters->uiSmokeEdit("/parameters/fxParameters/reverb:reverbMode",plateKey);
        },[this,plateKey]{return UiSmokeFlow::expect(document.getValue("/parameters/fxParameters/reverb:reverbMode").toString()==plateKey,"Plate edit failed");},false);
        smokeFlow->add("edit-decimal-comma",[this]{return parameters->uiSmokeEdit("/parameters:inputGain","1,5");},
            [this]{return UiSmokeFlow::expect(dirty&&document.getValue("/parameters:inputGain").toString().getDoubleValue()==1.5,"Decimal-comma edit failed");});
        auto invalidBaseline=std::make_shared<juce::ValueTree>();
        smokeFlow->add("reject-nonfinite",[this,invalidBaseline]{*invalidBaseline=document.tree().createCopy();return parameters->uiSmokeEdit("/parameters:inputGain","nan");},
            [this,page,invalidBaseline]{return UiSmokeFlow::expect(page(1).wasOk()&&parameterValidationStatusActive
                &&document.tree().isEquivalentTo(*invalidBaseline)
                &&status.getText()==uiText ("Enter a finite number.", "Informe um número finito."),
                "Invalid value was accepted or page-local diagnostic missing");});
        const auto back=[this,page](const juce::String& name){
            smokeFlow->add(name,[this]{return UiSmokeFlow::click(&backToProduct);},[page]{return page(0);},false);
        };
        smokeFlow->add("back-from-parameters",[this]{return UiSmokeFlow::click(&backToProduct);},[this,page,invalidBaseline]{
            return UiSmokeFlow::expect(page(0).wasOk()&&!parameterValidationStatusActive&&status.getText().isEmpty()
                &&document.tree().isEquivalentTo(*invalidBaseline),
                "Parameter validation diagnostic leaked after leaving Parameters or state changed");
        },false);
        smokeFlow->add("utilities",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",0));},[this,page,invalidBaseline]{
            return UiSmokeFlow::expect(page(2).wasOk()&&!parameterValidationStatusActive&&status.getText().isEmpty()
                &&document.tree().isEquivalentTo(*invalidBaseline),
                "Parameter validation diagnostic reached Utilities or state changed");
        });
        back("back-from-utilities");
        smokeFlow->add("midi",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",1));},[this,page]{
            if(page(3).failed())return page(3);
            if(midiController->isReadOnly()||midiController->isLearning()||midiController->map().numRoutes()!=0||uiSmokeMidiTarget().isEmpty())
                return juce::Result::fail("MIDI exercise requires an empty private map and the existing input-gain target");
            return midiMappings->uiSmokeVerifyForm(0,-1);
        });
        const auto midiIDs=std::make_shared<std::pair<std::uint32_t,std::uint32_t>>(0u,0u);
        const auto fillMidi=[this](int controller,int channelNumber){
            auto result=midiMappings->uiSmokeSetFields("cc_absolute",uiSmokeMidiTarget(),channelNumber,controller);
            return result.failed()?result:UiSmokeFlow::click(midiMappings->uiSmokeButton("apply"));
        };
        const auto selectedMidi=[this](int count,int row,int controller,int channelNumber,std::uint32_t id){
            auto result=uiSmokeExpectMidiRoute(count,row,controller,channelNumber,id);if(result.failed())return result;
            result=midiMappings->uiSmokeVerifyForm(count,row);if(result.failed())return result;
            return UiSmokeFlow::expect(status.getText()=="Mapeamento salvo.","MIDI save diagnostic is missing");
        };
        smokeFlow->add("midi-add-first",[fillMidi]{return fillMidi(20,1);},[this,midiIDs,selectedMidi]{
            auto result=selectedMidi(1,0,20,1,0);if(result.wasOk())midiIDs->first=midiController->map().routeAt(0).routingID;return result;
        });
        smokeFlow->add("midi-new-second",[this]{return UiSmokeFlow::click(midiMappings->uiSmokeButton("new"));},[this,midiIDs]{
            auto result=uiSmokeExpectMidiRoute(1,0,20,1,midiIDs->first);if(result.failed())return result;
            return midiMappings->uiSmokeVerifyForm(1,-1);
        });
        smokeFlow->add("midi-add-second",[fillMidi]{return fillMidi(21,1);},[this,midiIDs,selectedMidi]{
            auto result=selectedMidi(2,1,21,1,0);if(result.failed())return result;
            result=uiSmokeExpectMidiRoute(2,0,20,1,midiIDs->first);if(result.failed())return result;
            midiIDs->second=midiController->map().routeAt(1).routingID;
            return UiSmokeFlow::expect(midiIDs->first!=midiIDs->second,"MIDI routing IDs collided");
        });
        smokeFlow->add("midi-select-first",[this]{return midiMappings->uiSmokeSelectRoute(0);},[this,midiIDs,selectedMidi]{
            auto result=selectedMidi(2,0,20,1,midiIDs->first);if(result.failed())return result;
            return uiSmokeExpectMidiRoute(2,1,21,1,midiIDs->second);
        });
        smokeFlow->add("midi-edit-first",[fillMidi]{return fillMidi(22,2);},[this,midiIDs,selectedMidi]{
            auto result=selectedMidi(2,0,22,2,midiIDs->first);if(result.failed())return result;
            return uiSmokeExpectMidiRoute(2,1,21,1,midiIDs->second);
        });
        smokeFlow->add("midi-select-second",[this]{return midiMappings->uiSmokeSelectRoute(1);},[this,midiIDs,selectedMidi]{
            auto result=selectedMidi(2,1,21,1,midiIDs->second);if(result.failed())return result;
            return uiSmokeExpectMidiRoute(2,0,22,2,midiIDs->first);
        });
        smokeFlow->add("midi-remove-second",[this]{return UiSmokeFlow::click(midiMappings->uiSmokeButton("remove"));},[this,midiIDs]{
            auto result=uiSmokeExpectMidiRoute(1,0,22,2,midiIDs->first);if(result.failed())return result;
            result=midiMappings->uiSmokeVerifyForm(1,-1);if(result.failed())return result;
            return UiSmokeFlow::expect(status.getText()=="Mapeamento removido.","MIDI remove diagnostic is missing");
        });
        smokeFlow->add("back-from-midi",[this]{return UiSmokeFlow::click(&backToProduct);},[this,page]{
            return UiSmokeFlow::expect(page(0).wasOk()&&!parameterValidationStatusActive
                &&status.getText()=="Mapeamento removido.","MIDI diagnostic changed during navigation");
        },false);
        smokeFlow->add("device-free-audio",[this]{return UiSmokeFlow::click(product->uiSmokeButton("tool",2));},[this,page]{
            return UiSmokeFlow::expect(page(4).wasOk()&&!parameterValidationStatusActive
                &&status.getText()=="Mapeamento removido.","MIDI diagnostic changed on the settings page");
        });
        smokeFlow->add("coverage",[this]{return UiSmokeFlow::click(tabs.getTabbedButtonBar().getTabButton(5));},[page]{return page(5);});
        back("back-from-coverage");
        smokeFlow->add("save-session",[this]{return UiSmokeFlow::click(product->uiSmokeButton("session"));},[this]{
            const auto xml=juce::XmlDocument::parse(sessionFile());
            if(!xml||status.getText()!=uiText ("Session saved.", "Sessão salva."))return juce::Result::fail("Real Save Session callback failed");
            const auto saved=juce::ValueTree::fromXml(*xml);juce::MemoryBlock bytes;
            auto midiCheck=uiSmokeExpectMidiRoute(1,0,22,2);if(midiCheck.failed())return midiCheck;
            if(!midiStateFromSession(saved).isEquivalentTo(midiController->stateForSave()))
                return juce::Result::fail("Saved session MIDI state differs from the edited non-empty map");
            if(!supportedSession(saved)||!bytes.fromBase64Encoding(saved.getProperty("presetData").toString()))return juce::Result::fail("Saved session payload missing");
            contracts::PresetDocument restored;const auto result=restored.loadData(bytes.getData(),bytes.getSize());
            return UiSmokeFlow::expect(result.wasOk()&&document.tree().isEquivalentTo(restored.tree()),"Saved preset differs from edited document");
        });
        smokeFlow->add("save-expectations",[this,data]{
            const auto preset=data.getChildFile("expected-preset.bin"),midiFile=data.getChildFile("expected-midi.bin");
            if(preset.exists()||midiFile.exists()||preset.isSymbolicLink()||midiFile.isSymbolicLink())return juce::Result::fail("Expected-state files already exist");
            auto result=document.save(preset);if(result.failed())return result;
            juce::MemoryOutputStream stream;midiController->stateForSave().writeToStream(stream);
            return UiSmokeFlow::expect(midiFile.replaceWithData(stream.getData(),stream.getDataSize()),"Cannot save expected MIDI state");
        },ok,false);
    }
   #endif

    void updateModulationMeter()
    {
        NativeModulationMeterFrame frame;
        if(audio.modulationReadings.consume(frame))lastModulationMeterFrame=frame;
        const bool nativeRunning=audio.enabled.load(std::memory_order_acquire)
            &&audio.mode.load(std::memory_order_relaxed)==KernelAudio::Mode::nativePath
            &&devices.getCurrentAudioDevice()!=nullptr;
        float value=0.f;
        const auto& snapshot=lastModulationMeterFrame.snapshot;
        bool available=nativeRunning&&audio.modulationMeterFrameCurrent(lastModulationMeterFrame)
            &&snapshot.available==1u;
        if(available) {
            if(snapshot.requestedModel==0u)value=snapshot.tremoloLevel;
            else available=snapshot.requestedModel==1u
                &&dsp::mod::mac::sampleMacModChorusMeter(snapshot.phase,snapshot.shape,value);
        }
        // A stop or reset can invalidate the copy while it is being evaluated.
        available=available&&audio.modulationMeterFrameCurrent(lastModulationMeterFrame);
        if(product!=nullptr)product->view.setModulationMeter(value,available);
    }

    void timerCallback() override
    {
        drainMidiEvents();
        if (engineMode.getSelectedId() > 1 && ! audio.enabled.load (std::memory_order_acquire))
            engineMode.setSelectedId (1, juce::sendNotificationSync);
        publishNativeParameters();
        auto* device = devices.getCurrentAudioDevice();
        product->view.setMeterLevels(audio.inputPeakLeft.load(),audio.inputPeakRight.load(),audio.outputPeakLeft.load(),audio.outputPeakRight.load());
        dsp::tuner::TunerSnapshot reading;
        if(audio.tunerReadings.consume(reading))lastTunerReading=reading;
        if(utilities!=nullptr){utilities->showTuner(lastTunerReading,device!=nullptr);utilities->showMetronomeStep(audio.metronomeStep.load());}
        const auto description = device != nullptr ? device->getName() + juce::String::fromUTF8 (" · ")
                                 + juce::String (device->getCurrentSampleRate(), 0) + juce::String::fromUTF8 (" Hz · ")
                                 + juce::String (device->getCurrentBufferSizeSamples()) + uiText (" samples", " amostras") : uiText ("No audio device", "Sem dispositivo de áudio");
        meter.setText (description + uiText ("\nInput ", "\nEntrada ") + juce::String (audio.inputPeak.load(), 3)
                      + uiText (" · Output ", " · Saída ") + juce::String (audio.outputPeak.load(), 3) + "\n" + midiEventText(),
                       juce::dontSendNotification);
        const auto nativeSignature=juce::String(requestedMissingActiveStages)+":"
                                  +juce::String(audio.nativePathSupported.load()?1:0)+":"+description;
        if (nativeSignature!=lastNativeSignature) {lastNativeSignature=nativeSignature;updateNativeStatus();}
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        if (smokeFlow)
        {
            const auto safe = usesSyntheticAudio() ? dynamic_cast<PackageSmokeDevice*> (device) != nullptr
                : !audio.enabled.load() && device == nullptr && engineMode.getSelectedId() == 1;
            smokeFlow->advance (*this, safe);
        }
       #endif
    }
};

class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Reloaded Standalone"; }
    const juce::String getApplicationVersion() override { return RELOADED_APP_VERSION; }
    // Inspection needs its own window instead of forwarding --ui-smoke to an
    // existing normal instance. Its device and session guards apply locally.
    bool moreThanOneInstanceAllowed() override
    {
        return isUiSmokeTest()
            || juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--ui-smoke-data-dir")
            || juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--ui-smoke-flow");
    }
    void initialise (const juce::String&) override
    {
        auto inspection = validateUiSmokeDataDirectory();
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        if(inspection.wasOk())inspection=validateUiSmokeFlowOptions(isUiSmokeTest(),uiSmokeDataDirectory());
        if(inspection.wasOk()&&uiSmokeFlowMode().isNotEmpty()&&!useBundledSmokePresets()){
            ParameterCatalog flowCatalog;
            inspection=flowCatalog.load(modelDirectory());
            if(inspection.wasOk())
                inspection=prepareUiSmokeFlowPresets(flowCatalog,uiSmokeDataDirectory(),uiSmokeFlowMode());
        }
       #else
        if(inspection.wasOk()&&juce::JUCEApplicationBase::getCommandLineParameterArray().contains("--ui-smoke-flow"))
            inspection=juce::Result::fail("Internal UI flows are disabled in this build.");
       #endif
        if (inspection.failed())
        {
            std::fputs (inspection.getErrorMessage().toRawUTF8(), stderr);
            std::fputc ('\n', stderr);
            setApplicationReturnValue (2);
            quit();
            return;
        }
        auto language = loadUiLanguage (uiPreferenceFile ("ui-language.xml"));
       #if defined(RELOADED_UI_SMOKE_FLOWS)
        // The existing scenario has Portuguese assertions. Normal launches
        // and the native bilingual test use the persisted preference.
        if (uiSmokeFlowMode().isNotEmpty() && !useBundledSmokePresets()) language = UiLanguage::portuguese;
       #endif
        setUiLanguage (language);
        refreshNativeMenu();
        window = std::make_unique<Window> (*this);
    }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String&) override { if (window != nullptr) window->toFront (true); }

private:
    class Window final : public juce::DocumentWindow
    {
    public:
        explicit Window (Application& ownerIn)
            : DocumentWindow (juce::String::fromUTF8 ("Reloaded · Asato"), juce::Colour (0xff10171d), allButtons), owner (ownerIn)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (900, 730, 1800, 1400);
            auto width = getWidth(), height = getHeight();
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto area = display->userArea.reduced (16);
                width = juce::jlimit (900, width, area.getWidth());
                height = juce::jlimit (730, height, area.getHeight() - 28);
            }
            centreWithSize (width, height);
            setVisible (true);
        }
        void closeButtonPressed() override { owner.systemRequestedQuit(); }
    private:
        Application& owner;
    };
    std::unique_ptr<Window> window;
};
}

START_JUCE_APPLICATION (reloaded::app::Application)
