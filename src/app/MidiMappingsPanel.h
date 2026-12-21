#pragma once
#include "Portuguese.h"
#include "UiTypography.h"
#include <tuple>
#include <juce_gui_basics/juce_gui_basics.h>
#include "midi/storage/RecoveredMidiMap.hpp"
#include <functional>
#include <optional>

namespace reloaded::app {
// Native Mac editor for the recovered routing schema. The host supplies target
// names and event delivery; editing the table never opens a MIDI/audio device.
class MidiMappingsPanel final : public juce::Component,private juce::TableListBoxModel {
public:
    using Route=midi::storage::MidiRoute;
    struct Choice {juce::String id,name;};
    explicit MidiMappingsPanel(midi::storage::MidiMapDocument& source):document(source)
    {
        for(auto* c:std::initializer_list<juce::Component*>{&title,&description,&table,&newButton,&removeButton,&importButton,&exportButton,
            &active,&typeLabel,&type,&targetLabel,&target,&channelLabel,&channel,&firstLabel,&first,&secondLabel,&second,
            &valueLabel,&value,&applyButton,&learnButton,&cancelLearnButton,&detail,&monitor})addAndMakeVisible(c);
        label(detail,{},13);label(monitor,{},12);monitor.setFont(readoutFont(12.f));
        label(firstLabel,{});label(secondLabel,{});
        table.setModel(this);table.setRowHeight(29);table.getHeader().addColumn({},1,50,45,75);
        table.getHeader().addColumn({},2,155,110,250);table.getHeader().addColumn({},3,230,120,700);
        table.getHeader().addColumn({},4,55,45,80);table.getHeader().addColumn({},5,60,45,90);
        table.getHeader().addColumn({},6,60,45,90);table.getHeader().addColumn({},7,115,65,220);
        table.getHeader().setStretchToFitActive(true);
        for(const auto& item:midi::storage::midiTypes()){typeIDs.add(item.id);type.addItem(localizedTypeLabel(item.id),typeIDs.size());}
        for(int i=1;i<=16;++i)channel.addItem(juce::String(i),i);
        target.setEditableText(true);
        for(auto* slider:{&first,&second}){slider->setRange(0,127,1);slider->setSliderStyle(juce::Slider::IncDecButtons);slider->setTextBoxStyle(juce::Slider::TextBoxLeft,false,60,26);}
        newButton.onClick=[this]{beginNew();};removeButton.onClick=[this]{removeSelected();};
        importButton.onClick=[this]{if(onImport)onImport();};exportButton.onClick=[this]{if(onExport)onExport();};
        active.onClick=[this]{draftChanged();};
        type.onChange = [this] { applyModeChange(); };
        target.onChange=[this]{draftChanged();};
        channel.onChange=[this]{draftChanged();};
        first.onValueChange=[this]{draftChanged();};second.onValueChange=[this]{draftChanged();};
        value.onTextChange=[this]{draftChanged();};
        applyButton.onClick=[this]{commit();};
        learnButton.onClick = [this]
        {
            if (!onLearnRequested)
                return;
            applyModeChange();
            if (learningDraft && onCancelLearn)
                onCancelLearn();
            auto draft = form();
            if (target.isEnabled() && showingUnresolvedTarget())
                draft.target.clear();
            onLearnRequested(editingIndex, draft);
        };
        cancelLearnButton.onClick=[this]{if(onCancelLearn)onCancelLearn();};
        setLearning(false);
        refresh();beginNew();refreshLanguage();setSize(1000,550);
    }
    std::function<std::vector<Choice>(const juce::String&)> targetsForType;
    std::function<juce::Result(const Route&,const juce::String&,juce::var&)> parseValue;
    std::function<juce::Result(const Route&)> validateRoute;
    std::function<void()> onMappingsChanged,onImport,onExport,onCancelLearn;
    std::function<void(int,bool)> onRouteSaved;
    std::function<bool(const Route&)> unresolvedPreset;
    std::function<juce::String(const Route&)> routeDiagnostic;
    std::function<void(int,const Route&)> onLearnRequested;
    std::function<void(const juce::String&)> onStatus;

    void refresh()
    {
        rows=document.routes();table.updateContent();table.repaint();
        if(routeDiagnostic)for(auto& row:rows){const auto message=routeDiagnostic(row);row.diagnostics.clear();if(message.isNotEmpty())row.diagnostics.add(message);}
        if(editingIndex>=static_cast<int>(rows.size()))beginNew();
    }
    void setMonitor(const juce::String& text){monitor.setText(text,juce::dontSendNotification);}
    void setLearning(bool learning)
    {
        if (!learning)
            learningDraft.reset();
        else if (!learningDraft)
            learningDraft = visibleDraft();
        learnButton.setButtonText(learning ? uiText("Waiting for an event…","Aguardando evento...")
                                           : uiText("Learn event","Aprender evento"));
        cancelLearnButton.setEnabled(learning);
    }
    void refreshLanguage()
    {
        label(title,uiText("MIDI mappings","Mapeamentos MIDI"),21);
        label(description,uiText("Choose an event, target and channel. Enable inputs in Audio and MIDI.",
            "Escolha o evento, o destino e o canal. As entradas são habilitadas na aba Áudio e MIDI."),13);
        label(typeLabel,uiText("Mode","Modo"));
        label(targetLabel,uiText("Target","Destino"));
        label(channelLabel,uiText("Channel","Canal"));
        label(valueLabel,uiText("Value","Valor"));
        const juce::StringArray headings { uiText("Active","Ativo"),typeLabel.getText(),targetLabel.getText(),
            channelLabel.getText(),uiText("No. 1","Nº 1"),uiText("No. 2","Nº 2"),valueLabel.getText() };
        for (int i = 0; i < headings.size(); ++i)
            table.getHeader().setColumnName(i + 1, headings[i]);
        newButton.setButtonText(uiText("New","Novo"));
        removeButton.setButtonText(uiText("Remove","Remover"));
        importButton.setButtonText(uiText("Import MIDI","Importar MIDI"));
        exportButton.setButtonText(uiText("Export MIDI","Exportar MIDI"));
        active.setButtonText(headings[0]);
        applyButton.setButtonText(editingIndex < 0 ? uiText("Add","Adicionar") : uiText("Apply changes","Aplicar alterações"));
        cancelLearnButton.setButtonText(uiText("Cancel learning","Cancelar aprendizado"));
        setLearning(cancelLearnButton.isEnabled());
        target.setTextWhenNothingSelected(uiText("Select a target","Selecione um destino"));
        type.setName(uiText("MIDI mode","Modo MIDI"));
        target.setName(uiText("MIDI target","Destino MIDI"));
        channel.setName(uiText("MIDI channel","Canal MIDI"));
        first.setName(uiText("MIDI number 1","Número MIDI 1"));
        second.setName(uiText("MIDI number 2","Número MIDI 2"));
        value.setName(uiText("MIDI value","Valor MIDI"));
        for(auto* c:std::initializer_list<juce::Component*>{&type,&target,&channel,&first,&second,&value})
            c->setTitle(c->getName());

        const int selected = type.getSelectedId();
        for (int i = 0; i < typeIDs.size(); ++i)
            type.changeItemText(i + 1, localizedTypeLabel(typeIDs[i]));
        if (selected > 0) type.setSelectedId(selected,juce::dontSendNotification);
        const bool relabelUnresolved = showingUnresolvedTarget();
        refreshDestinations();
        refreshFieldLabels();
        refresh();
        if(editingIndex < 0)
            detail.setText(uiText("New mapping","Novo mapeamento"),juce::dontSendNotification);
        else
        {
            const auto& row = rows[static_cast<std::size_t>(editingIndex)];
            if (relabelUnresolved && unresolvedPreset && unresolvedPreset(row))
                showUnresolvedTarget(row);
            showRouteDetails(row);
        }
    }
    void refreshDestinations(){const auto was=populating;populating=true;refreshTargets();populating=was;}
    void editTarget(const juce::String& targetID)
    {
        beginNew();target.setSelectedId(0,juce::dontSendNotification);target.setText(nameForTarget(targetID),juce::dontSendNotification);draftTargetID=targetID;
    }
    void selectRoute(int index)
    {
        refresh();if(index<0||index>=static_cast<int>(rows.size()))return;
        table.selectRow(index);showRow(index);
    }
    void beginNew()
    {
        if(onCancelLearn)onCancelLearn();table.deselectAllRows();editingIndex=-1;draftTargetID={};unresolvedTargetLabel={};populating=true;
        active.setToggleState(true,juce::dontSendNotification);type.setSelectedId(1,juce::dontSendNotification);
        channel.setSelectedId(1,juce::dontSendNotification);first.setValue(0,juce::dontSendNotification);second.setValue(0,juce::dontSendNotification);
        value.setText({},false);target.setText({},juce::dontSendNotification);populating=false;refreshTargets();refreshFields();
        shownValue = value.getText();
        detail.setText(uiText("New mapping","Novo mapeamento"),juce::dontSendNotification);
        removeButton.setEnabled(false);applyButton.setButtonText(uiText("Add","Adicionar"));
    }
    Route form() const
    {
        Route row;row.enabled=active.getToggleState();row.type=selectedType();row.midiChannel=channel.getSelectedId()-1;
        row.data1=juce::roundToInt(first.getValue());row.data2=juce::roundToInt(second.getValue());row.value=value.getText();
        const auto text = targetText();
        const int selected = text == target.getText() ? target.getSelectedId() - 1 : -1;
        if (juce::isPositiveAndBelow(selected, static_cast<int>(targetChoices.size())))
            row.target = targetChoices[static_cast<std::size_t>(selected)].id;
        else
            row.target = draftTargetID.isNotEmpty() && (text == nameForTarget(draftTargetID) || showingUnresolvedTarget())
                       ? draftTargetID : text.trim();

        if (juce::isPositiveAndBelow(editingIndex, static_cast<int>(rows.size())))
        {
            const auto& stored = rows[static_cast<std::size_t>(editingIndex)];
            if (!target.isEnabled()) row.target = stored.target;
            if (!second.isEnabled() && row.type == stored.type) row.data2 = stored.data2;
            if (!hasValueDraft()) row.value = stored.value;
        }
        return row;
    }
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    // Internal message-thread checks only; normal launches expose no hook.
    juce::Button* uiSmokeButton(const juce::String& action)
    {
        if(!uiSmokeAllowed())return nullptr;
        if(action=="new")return &newButton;
        if(action=="apply")return &applyButton;
        if(action=="remove")return &removeButton;
        return nullptr; // No learn, import/export or event-injection hook.
    }
    juce::Result uiSmokeSetFields(const juce::String& typeID,const juce::String& targetID,
                                  int channelNumber,int controller)
    {
        if(!uiSmokeAllowed()||!isShowing()||!isEnabled()
           ||channelNumber<1||channelNumber>16||controller<0||controller>127)
            return juce::Result::fail("MIDI smoke editor is unavailable or the draft is invalid");
        const int mode=typeIDs.indexOf(typeID);
        const auto choices=targetsForType?targetsForType(typeID):std::vector<Choice>{};
        bool present=false;for(const auto& choice:choices)present=present||choice.id==targetID;
        if(mode<0||!present)return juce::Result::fail("Existing MIDI type/target is unavailable");
        type.setSelectedId(mode+1,juce::sendNotificationSync);
        int destination=0;for(std::size_t i=0;i<targetChoices.size();++i)
            if(targetChoices[i].id==targetID)destination=static_cast<int>(i)+1;
        if(destination==0)return juce::Result::fail("MIDI target choices did not refresh");
        target.setSelectedId(destination,juce::sendNotificationSync);
        channel.setSelectedId(channelNumber,juce::sendNotificationSync);
        first.setValue(controller,juce::sendNotificationSync);
        return juce::Result::ok();
    }
    juce::Result uiSmokeSelectRoute(int index)
    {
        if(!uiSmokeAllowed()||!isShowing()||!isEnabled()||index<0||index>=document.numRoutes())
            return juce::Result::fail("MIDI smoke selection is unavailable");
        selectRoute(index); // The same table/form selection path as the UI.
        return juce::Result::ok();
    }
    juce::Result uiSmokeVerifyForm(int expectedRows,int selected) const
    {
        if(!uiSmokeAllowed()||!isShowing()||!table.isShowing()||!isEnabled()
           ||static_cast<int>(rows.size())!=expectedRows||table.getSelectedRow()!=selected||editingIndex!=selected)
            return juce::Result::fail("MIDI visible row count or selection differs");
        if(selected<0)
            return !removeButton.isEnabled()&&applyButton.getButtonText()=="Adicionar"
                &&detail.getText()=="Novo mapeamento"?juce::Result::ok():juce::Result::fail("MIDI new-row form differs");
        if(selected>=static_cast<int>(rows.size()))return juce::Result::fail("MIDI selected row is absent");
        const auto& row=rows[static_cast<std::size_t>(selected)];const auto draft=form();
        const bool matches=draft.enabled==row.enabled&&draft.type==row.type&&draft.target==row.target
            &&draft.midiChannel==row.midiChannel&&draft.data1==row.data1&&draft.data2==row.data2
            &&draft.value.toString()==row.value.toString()&&target.getText()==nameForTarget(row.target)
            &&removeButton.isEnabled()&&applyButton.getButtonText()==juce::String::fromUTF8("Aplicar alterações");
        return matches?juce::Result::ok():juce::Result::fail("MIDI selected row and visible form differ");
    }
    juce::var uiSmokeState() const
    {
        if(!uiSmokeAllowed())return {};
        auto* state=new juce::DynamicObject();
        state->setProperty("showing",isShowing());state->setProperty("row_count",static_cast<int>(rows.size()));
        state->setProperty("selected_row",table.getSelectedRow());state->setProperty("editing_row",editingIndex);
        state->setProperty("type_label",type.getText());state->setProperty("target_label",target.getText());
        state->setProperty("channel",channel.getSelectedId());state->setProperty("controller",juce::roundToInt(first.getValue()));
        state->setProperty("apply_label",applyButton.getButtonText());state->setProperty("remove_enabled",removeButton.isEnabled());
        state->setProperty("detail",detail.getText());juce::Array<juce::var> visible;
        for(const auto& row:rows){auto* item=new juce::DynamicObject();
            item->setProperty("routing_id",static_cast<juce::int64>(row.routingID));item->setProperty("enabled",row.enabled);
            item->setProperty("type",row.type);item->setProperty("type_label",localizedTypeLabel(row.type));
            item->setProperty("target",row.target);item->setProperty("target_label",nameForTarget(row.target));
            item->setProperty("channel",row.midiChannel+1);item->setProperty("controller",row.data1);
            item->setProperty("data2",row.data2);item->setProperty("value",row.value);visible.add(juce::var(item));}
        state->setProperty("rows",visible);return juce::var(state);
    }
   #endif
    void resized() override
    {
        auto area=getLocalBounds().reduced(16,10);title.setBounds(area.removeFromTop(26));description.setBounds(area.removeFromTop(23));area.removeFromTop(6);
        auto buttons=area.removeFromTop(29);newButton.setBounds(buttons.removeFromLeft(78));buttons.removeFromLeft(8);removeButton.setBounds(buttons.removeFromLeft(90));
        exportButton.setBounds(buttons.removeFromRight(125));buttons.removeFromRight(8);importButton.setBounds(buttons.removeFromRight(125));area.removeFromTop(7);
        monitor.setBounds(area.removeFromBottom(25));detail.setBounds(area.removeFromBottom(25));
        auto actions=area.removeFromBottom(30);applyButton.setBounds(actions.removeFromRight(155));actions.removeFromRight(8);
        cancelLearnButton.setBounds(actions.removeFromRight(170));actions.removeFromRight(8);learnButton.setBounds(actions.removeFromRight(155));
        area.removeFromBottom(6);auto row=area.removeFromBottom(32);
        channelLabel.setBounds(row.removeFromLeft(56));channel.setBounds(row.removeFromLeft(70));row.removeFromLeft(12);
        firstLabel.setBounds(row.removeFromLeft(68));first.setBounds(row.removeFromLeft(100));row.removeFromLeft(12);
        secondLabel.setBounds(row.removeFromLeft(68));second.setBounds(row.removeFromLeft(100));row.removeFromLeft(12);
        valueLabel.setBounds(row.removeFromLeft(45));value.setBounds(row);
        area.removeFromBottom(5);row=area.removeFromBottom(32);active.setBounds(row.removeFromLeft(80));typeLabel.setBounds(row.removeFromLeft(42));
        type.setBounds(row.removeFromLeft(200));row.removeFromLeft(12);targetLabel.setBounds(row.removeFromLeft(58));target.setBounds(row);
        area.removeFromBottom(8);table.setBounds(area);
    }
    static juce::String localizedTypeLabel(const juce::String& id)
    {
        const auto prefix=messageName(id);
        const auto suffix=id.fromFirstOccurrenceOf("_",false,false);
        const std::tuple<const char*,const char*,const char*> names[] {
            {"absolute"," absolute"," absoluto"}, {"relative"," relative"," relativo"},
            {"toggle"," toggle"," alternar"}, {"dec_inc"," decrement/increment"," diminuir/aumentar"},
            {"gate"," momentary"," momentâneo"}, {"value"," set value"," definir valor"},
            {"preset"," preset"," preset"}, {"preset_inc"," previous/next preset"," preset anterior/próximo"},
            {"action"," action"," ação"}
        };
        for (const auto& [key,en,pt] : names)
            if (suffix == key) return prefix + uiText(en,pt);
        return id;
    }
private:
    static juce::String messageName(const juce::String& id)
    {
        return id.startsWith("cc_") ? juce::String("CC")
            : id.startsWith("note_") ? uiText("Note","Nota") : uiText("Program","Programa");
    }
   #if defined(RELOADED_UI_SMOKE_FLOWS)
    static bool uiSmokeAllowed()
    {
        // Main validates the unique mode/private directory before Window creation.
        const auto args=juce::JUCEApplicationBase::getCommandLineParameterArray();
        return args.contains("--ui-smoke")&&args.contains("--ui-smoke-flow")&&args.contains("--ui-smoke-data-dir");
    }
   #endif
    class MappingValueEditor final : public juce::TextEditor
    {
        void enablementChanged() override
        {
            juce::TextEditor::enablementChanged();
            // JUCE captures the editor role when it creates the accessibility handler.
            invalidateAccessibilityHandler();
        }
    };

    midi::storage::MidiMapDocument& document;
    std::vector<Route> rows;std::vector<Choice> targetChoices;juce::StringArray typeIDs;
    juce::Label title,description,typeLabel,targetLabel,channelLabel,firstLabel,secondLabel,valueLabel,detail,monitor;
    juce::TableListBox table;
    juce::TextButton newButton,removeButton,importButton,exportButton,applyButton,learnButton,cancelLearnButton;
    juce::ToggleButton active;juce::ComboBox type,target,channel;juce::Slider first,second;
    MappingValueEditor value;
    int editingIndex=-1;
    bool populating=false;
    juce::String draftTargetID, shownValue, unresolvedTargetLabel;
    std::optional<Route> learningDraft;
    int appliedMode = 0;
    static void label(juce::Label& label,const juce::String& text,float size=14.f)
    {label.setText(text,juce::dontSendNotification);label.setFont(uiFont(size,size>=20.f));label.setColour(juce::Label::textColourId,juce::Colour(0xffdfe5eb));}
    juce::String selectedType()const {const int index=type.getSelectedId()-1;return juce::isPositiveAndBelow(index,typeIDs.size())?typeIDs[index]:type.getText();}
    juce::String nameForTarget(const juce::String& id)const {for(const auto& c:targetChoices)if(c.id==id)return c.name;return id;}
    bool hasValueDraft() const { return value.isEnabled() && value.getText() != shownValue; }
    juce::String targetText() const
    {
        for (const auto* child : target.getChildren())
            if (const auto* field = dynamic_cast<const juce::Label*>(child))
                if (const auto* editor = field->getCurrentTextEditor())
                    return editor->getText();
        return target.getText();
    }
    bool showingUnresolvedTarget() const
    {
        return unresolvedTargetLabel.isNotEmpty() && target.getSelectedId() == 0 && targetText() == unresolvedTargetLabel;
    }
    void refreshTargets()
    {
        const bool keepUnresolved = showingUnresolvedTarget();
        const auto old=form().target;targetChoices=targetsForType?targetsForType(selectedType()):std::vector<Choice>{};
        target.clear(juce::dontSendNotification);for(std::size_t i=0;i<targetChoices.size();++i)target.addItem(targetChoices[i].name,static_cast<int>(i)+1);
        draftTargetID=old;
        if (keepUnresolved)
        {
            target.setText(unresolvedTargetLabel,juce::dontSendNotification);
            return;
        }
        int found=0;for(std::size_t i=0;i<targetChoices.size();++i)if(targetChoices[i].id==old)found=static_cast<int>(i)+1;
        if(found)target.setSelectedId(found,juce::dontSendNotification);else target.setText(old,juce::dontSendNotification);
    }
    void applyModeChange()
    {
        const auto mode = type.getSelectedId();
        if (populating || mode <= 0 || mode == appliedMode)
            return;

        // An explicit mode change clears the unused second byte.
        if (!selectedType().endsWith("dec_inc"))
            second.setValue(0, juce::dontSendNotification);
        refreshTargets();
        refreshFields();
        draftChanged();
    }

    void refreshFields()
    {
        appliedMode = type.getSelectedId();
        const auto id=selectedType();const auto* spec=midi::storage::findMidiType(id);
        const bool hasSecond=id.endsWith("dec_inc");second.setEnabled(hasSecond);
        const bool hasValue=id.endsWith("_value")||id.endsWith("preset_inc");value.setEnabled(hasValue);
        if(editingIndex<0&&id.endsWith("preset_inc")&&value.getText().isEmpty())value.setText("1",false);
        refreshFieldLabels();
        target.setEnabled(spec==nullptr||spec->targetKind!=midi::storage::TargetKind::presetStep);
        secondLabel.setAlpha(hasSecond?1.f:.45f);valueLabel.setAlpha(hasValue?1.f:.45f);
    }
    void refreshFieldLabels()
    {
        const auto name = messageName(selectedType());
        firstLabel.setText(name+(selectedType().endsWith("dec_inc")?" -":""),juce::dontSendNotification);
        secondLabel.setText(name+" +",juce::dontSendNotification);
    }
    static juce::String unresolvedName(const Route& row)
    {
        return uiText("Unidentified preset (ID ","Preset não identificado (ID ")+row.target+")";
    }
    void showUnresolvedTarget(const Route& row)
    {
        draftTargetID = row.target;
        unresolvedTargetLabel = unresolvedName(row);
        target.setSelectedId(0,juce::dontSendNotification);
        target.setText(unresolvedTargetLabel,juce::dontSendNotification);
    }
    void showRouteDetails(const Route& row)
    {
        detail.setText("ID "+juce::String(static_cast<juce::int64>(row.routingID))
            +(row.diagnostics.isEmpty()?juce::String():juce::String::fromUTF8(" · ")+row.diagnostics.joinIntoString("; ")),juce::dontSendNotification);
    }
    void showRow(int index)
    {
        if(index<0||index>=static_cast<int>(rows.size()))return;if(onCancelLearn)onCancelLearn();editingIndex=index;unresolvedTargetLabel={};const auto& row=rows[static_cast<std::size_t>(index)];
        populating=true;active.setToggleState(row.enabled,juce::dontSendNotification);const int id=typeIDs.indexOf(row.type)+1;
        type.setSelectedId(id,juce::dontSendNotification);if(id==0)type.setText(row.type,juce::dontSendNotification);
        draftTargetID=row.target;target.setText(row.target,juce::dontSendNotification);refreshTargets();
        if(unresolvedPreset&&unresolvedPreset(row))showUnresolvedTarget(row);
        channel.setSelectedId(row.midiChannel+1,juce::dontSendNotification);first.setValue(row.data1,juce::dontSendNotification);second.setValue(row.data2,juce::dontSendNotification);
        value.setText(row.value.toString(),false);shownValue=value.getText();populating=false;refreshFields();applyButton.setButtonText(uiText("Apply changes","Aplicar alterações"));removeButton.setEnabled(true);
        showRouteDetails(row);
    }
    void commit()
    {
        applyModeChange();
        auto row=form();
        const bool editedValue = hasValueDraft();
        juce::var converted=row.value;
        if((editingIndex<0||editedValue)&&value.isEnabled()&&parseValue){const auto result=parseValue(row,value.getText(),converted);if(result.failed()){status(result.getErrorMessage());return;}}
        row.value=converted;if(validateRoute){const auto result=validateRoute(row);if(result.failed()){status(result.getErrorMessage());return;}}
        juce::Result result=juce::Result::ok();int selected=editingIndex;
        bool destinationChosen = editingIndex < 0;
        if(editingIndex<0){if(document.numRoutes()>=100){status(uiText("The limit of 100 MIDI mappings has been reached.","Limite de 100 mapeamentos MIDI atingido."));return;}
            std::uint32_t id=0;result=document.nextUnusedRoutingID(1,id);if(result.wasOk())result=document.appendRoute(id,row);selected=document.numRoutes()-1;}
        else {
            const auto before=document.routeAt(editingIndex);juce::NamedValueSet patch;
            destinationChosen = target.isEnabled() && !showingUnresolvedTarget()
                && (row.target != before.target || unresolvedTargetLabel.isNotEmpty());
            if(before.enabled!=row.enabled)patch.set("enabled",row.enabled);if(before.type!=row.type)patch.set("type",row.type);
            if(before.target!=row.target)patch.set("target",row.target);if(before.midiChannel!=row.midiChannel)patch.set("midiChannel",row.midiChannel);
            if(before.data1!=row.data1)patch.set("data1",row.data1);if(before.data2!=row.data2)patch.set("data2",row.data2);
            if(editedValue)patch.set("value",row.value);result=document.patchRouteAt(editingIndex,patch);
        }
        if(result.failed()){status(result.getErrorMessage());return;}
        if(onRouteSaved)onRouteSaved(selected,destinationChosen);
        refresh();if(onMappingsChanged)onMappingsChanged();selectRoute(selected);status(uiText("Mapping saved.","Mapeamento salvo."));
    }
    static bool sameDraft(const Route& left, const Route& right)
    {
        return left.enabled == right.enabled && left.type == right.type && left.target == right.target
            && left.midiChannel == right.midiChannel && left.data1 == right.data1 && left.data2 == right.data2
            && left.value.equalsWithSameType(right.value);
    }

    Route visibleDraft() const
    {
        auto draft = form();
        draft.value = value.getText();
        return draft;
    }

    void draftChanged()
    {
        if (populating)
            return;
        // A notification queued before Learn can describe the draft already accepted.
        if (onCancelLearn && (!learningDraft || !sameDraft(*learningDraft, visibleDraft())))
            onCancelLearn();
    }
    void removeSelected()
    {
        if(editingIndex<0)return;const auto result=document.removeRouteAt(editingIndex);if(result.failed()){status(result.getErrorMessage());return;}
        beginNew();refresh();if(onMappingsChanged)onMappingsChanged();status(uiText("Mapping removed.","Mapeamento removido."));
    }
    void status(const juce::String& text){if(onStatus)onStatus(text);}
    int getNumRows()override{return static_cast<int>(rows.size());}
    void paintRowBackground(juce::Graphics& g,int row,int width,int height,bool selected)override
    {g.fillAll(selected?juce::Colour(0xff355160):juce::Colour(row%2?0xff202c33:0xff26343d));}
    void paintCell(juce::Graphics& g,int index,int column,int width,int height,bool)override
    {
        if(index<0||index>=static_cast<int>(rows.size()))return;const auto& row=rows[static_cast<std::size_t>(index)];juce::String text;
        if(column==1)text=row.enabled?uiText("Yes","Sim"):uiText("No","Não");else if(column==2)text=localizedTypeLabel(row.type);
        else if(column==3){if(unresolvedPreset&&unresolvedPreset(row))text=unresolvedName(row);
            else{const auto choices=targetsForType?targetsForType(row.type):std::vector<Choice>{};text=row.target;for(const auto& c:choices)if(c.id==row.target){text=c.name;break;}}}
        else if(column==4)text=juce::String(row.midiChannel+1);else if(column==5)text=juce::String(row.data1);else if(column==6)text=juce::String(row.data2);else text=row.value.toString();
        g.setColour(row.enabled?juce::Colour(0xffdfe5eb):juce::Colour(0xff87959d));g.setFont(column>=4?readoutFont(13.f):uiFont(13.f));g.drawFittedText(text,4,0,width-8,height,juce::Justification::centredLeft,1);
    }
    void selectedRowsChanged(int index)override{if(index>=0)showRow(index);}
};
}
