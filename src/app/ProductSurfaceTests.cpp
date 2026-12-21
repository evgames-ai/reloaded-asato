#include "ProductSurface.h"
#include "NativeParameterBinding.h"
#include "UtilitiesPanel.h"
#include <iostream>
#include <stdexcept>

using reloaded::app::ProductSurface;
using reloaded::contracts::ParameterCatalog;
using reloaded::contracts::PresetDocument;

static void require(bool value,const juce::String& message){if(!value)throw std::runtime_error(message.toStdString());}
class CapturedUiLog final:public juce::Logger{
public:
    CapturedUiLog():previous(juce::Logger::getCurrentLogger()){juce::Logger::setCurrentLogger(this);}
    ~CapturedUiLog()override{juce::Logger::setCurrentLogger(previous);}
    juce::StringArray messages;
private:
    juce::Logger* previous;
    void logMessage(const juce::String& message)override{messages.add(message);}
};
static void testPortugueseStateErrors(const juce::File& privateOutput){
    CapturedUiLog log;
    const auto unknown=juce::String::fromUTF8("Future diagnostic: /tmp/preset-ação.xml");
    const auto fallback=reloaded::app::localizedStateError(unknown);
    require(!fallback.contains(unknown)&&fallback.contains(juce::String::fromUTF8("Não foi possível"))
        &&log.messages[log.messages.size()-1].endsWith(unknown),"Unknown source diagnostic was exposed untranslated or lost from the log");
    const auto other=juce::String::fromUTF8("Preset MIDI não está disponível.");
    require(reloaded::app::localizedStateError(other,true)==other
        &&reloaded::app::localizedStateError("Cannot write preset",true)==juce::String::fromUTF8("Não foi possível gravar o preset."),
        "Mixed MIDI UI sink lost its existing Portuguese message or failed to translate a state error");
    const auto logged=log.messages.size();
    require(reloaded::app::localizedStateError({}).isEmpty()&&log.messages.size()==logged,"Empty diagnostic generated an error or log entry");
    PresetDocument unloaded;
    const auto failedRead=unloaded.load(privateOutput.getNonexistentChildFile("missing-preset", ".xml"));
    require(failedRead.failed()&&failedRead.getErrorMessage()=="Cannot read preset (maximum 16 MiB)","Contract diagnostic changed before UI translation");
    const auto original=failedRead.getErrorMessage();
    const auto displayed=reloaded::app::localizedStateError(original);
    require(displayed.contains("16 MiB")&&!displayed.contains("Cannot")&&failedRead.getErrorMessage()==original
        &&log.messages[log.messages.size()-1]=="STATE UI error: "+original,
        "UI translation lost the useful size limit, raw log or original contract result");
}
static juce::Component* find(juce::Component& root,const juce::String& name){
    if(root.getName()==name)return &root;
    for(auto* child:root.getChildren())if(auto* result=find(*child,name))return result;
    return nullptr;
}
static void click(juce::Component& control){
    const auto now=juce::Time::getCurrentTime();const auto centre=control.getLocalBounds().getCentre().toFloat();
    const juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),centre,
        juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,&control,&control,now,centre,now,1,false);
    control.mouseEnter(event);control.mouseDown(event);
    control.mouseUp(event.withNewPosition(centre));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
}
int main(int argc,char** argv){
    if(argc!=5){std::cerr<<"Expected models assets default-preset-or-visual-states output\n";return 2;}
    try{
        juce::ScopedJuceInitialiser_GUI init;
        const auto bodyFace = reloaded::app::uiFont (15.f).getTypefacePtr();
        const auto controlFace = reloaded::app::uiFont (15.f, true).getTypefacePtr();
        const auto plateFace = reloaded::app::faceplateFont (14.f).getTypefacePtr();
        const auto effectsFace = reloaded::app::effectDisplayFont (16.f).getTypefacePtr();
        require (bodyFace->getName().startsWith ("IBM Plex Sans")
                 && controlFace->getName().startsWith ("IBM Plex Sans") && controlFace != bodyFace,
                 "The bundled IBM Plex Sans text and control faces must resolve independently");
        require (plateFace->getName().startsWith ("Montserrat") && effectsFace->getName().startsWith ("Baloo 2"),
                 "The bundled faceplate or effect display face did not resolve");
        reloaded::app::useBrazilianPortuguese();
        const auto cwd=juce::File::getCurrentWorkingDirectory();
        const auto models=cwd.getChildFile(argv[1]),assets=cwd.getChildFile(argv[2]),fixtures=cwd.getChildFile(argv[3]),out=cwd.getChildFile(argv[4]);
        const auto useArchivedStates = fixtures.isDirectory();
        const auto bundledDefault = useArchivedStates ? models.getSiblingFile("presets").getChildFile("Default.xml") : fixtures;
        const auto factoryDefault = useArchivedStates && ! bundledDefault.existsAsFile()
            ? models.getParentDirectory().getParentDirectory().getChildFile(
                "windows-installer/full-carved/commonappdata/Neural DSP/Archetype Mateus Asato/Default.xml")
            : bundledDefault;
        require(out.createDirectory().wasOk(),"Cannot create evidence folder");
        testPortugueseStateErrors(out);
        ParameterCatalog catalog;require(catalog.load(models).wasOk(),"Cannot load catalog");
        PresetDocument state;
        auto loadVisualState = [&] (const juce::String& name) {
            const auto preset = useArchivedStates ? fixtures.getChildFile(name + ".preset.xml") : factoryDefault;
            require(state.load(preset).wasOk(), "Cannot load visual preset " + name);
            if (useArchivedStates)
                return;
            const auto model = name.endsWith("-clean") ? 0 : name.endsWith("-lead") ? 2 : 1;
            require(state.setValue("selectedMode", 0).wasOk()
                    && state.setValue("selectedAmp", model).wasOk()
                    && state.setValue("selectedCab", model).wasOk(), "Cannot select visual fixture models");
        };
        loadVisualState("reference-default");
        ProductSurface surface(catalog,state,models,assets);
        surface.setPresetChoices({"Default","Clean"});surface.setPresetLabel("Default",false);
        auto widget=[&](const juce::String& name)->juce::Component&{auto* c=find(surface,name);require(c!=nullptr,"Missing widget: "+name);return *c;};
        auto save=[&](const juce::String& name){
            auto stream=out.getChildFile(name+".png").createOutputStream();require(stream!=nullptr,"Cannot write PNG");stream->setPosition(0);
            const auto image=surface.renderSnapshot();require(image.getWidth()==1024&&image.getHeight()==782,"Surface geometry changed");
            require(stream->truncate().wasOk()&&juce::PNGImageFormat().writeImageToStream(image,*stream),"PNG write failed");
        };
        int edits=0;surface.view.onParameterEdited=[&](const auto&){++edits;};
        const auto original=state.tree().createCopy();
        save("reloaded-start");
        for(const auto& name:juce::StringArray{"Pedais","Amplificador","Gabinete","Equalizador","Delay e reverb"})click(widget(name));
        require(surface.selectedFamily()==4&&state.tree().isEquivalentTo(original)&&edits==0,"Navigation changed preset state or missed click");
        click(widget("Amplificador"));click(widget(juce::String::fromUTF8("D30 · Clean")));
        require(surface.view.currentSection()=="clean"&&state.getValue("selectedAmp").toString()=="0"&&edits==1,"Amp selector did not publish selectedAmp");
        for (const auto& name : juce::StringArray {"Pedais", "Amplificador", "Delay e reverb"})
        {
            const auto* button = dynamic_cast<const juce::Button*> (&widget (name));
            require (button != nullptr && button->getTriggeredOnMouseDown(),
                     "Reference navigation must activate during the press: " + name);
        }
        auto ampNavAX=widget("Amplificador").createAccessibilityHandler();
        auto pedalNavAX=widget("Pedais").createAccessibilityHandler();
        require(ampNavAX->getTitle()=="Amplificador"&&ampNavAX->getCurrentState().isSelectable()&&ampNavAX->getCurrentState().isSelected()
            &&!pedalNavAX->getCurrentState().isSelected(),"AX navigation did not expose the selected page");
        require(pedalNavAX->getActions().invoke(juce::AccessibilityActionType::press),"AX navigation press missing");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
        require(surface.selectedFamily()==0&&pedalNavAX->getCurrentState().isSelected()&&!ampNavAX->getCurrentState().isSelected(),"AX navigation action did not update the page and selection");
        {
            const auto saved = state.toBytes();
            const auto savedEdits = edits;
            const juce::StringArray names { "Pedais", "Amplificador", "Gabinete", "Equalizador", "Delay e reverb" };
            const std::array paths {
                "/parameters/pedalParameters:sectionActive", "/parameters/ampParameters:sectionActive",
                "/parameters/cabParameters:sectionActive", "/parameters/eqParameters:sectionActive",
                "/parameters/fxParameters:sectionActive",
            };
            for (const auto* path : paths)
                require (state.setValue (path, true).wasOk(), "Cannot seed active sections");
            const auto active = state.toBytes();
            const auto flags = [&]
            {
                const auto bound = reloaded::app::nativeParametersFromPreset (state);
                return std::array { bound.pedalsEnabled, bound.ampEnabled, bound.cabinetEnabled,
                                    ! bound.equalizer.bypassed, bound.postEffectsEnabled };
            };
            const auto allActive = flags();
            require (allActive == std::array { true, true, true, true, true }, "Section fixture was not active");

            for (std::size_t i = 0; i < paths.size(); ++i)
            {
                const auto selected = static_cast<int> ((i + 1) % paths.size());
                surface.navigate (selected);
                auto& button = widget (names[static_cast<int> (i)]);
                auto ax = button.createAccessibilityHandler();
                auto* value = ax->getValueInterface();
                require (value != nullptr && ! value->getCurrentValueAsString().contains ("bypass"),
                         "The active tab was marked as bypassed");
                const auto centre = button.getLocalBounds().getCentre().toFloat();
                const auto mouse = [&] (int modifiers, int count, bool dragged)
                {
                    const auto now = juce::Time::getCurrentTime();
                    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), centre,
                        juce::ModifierKeys (modifiers), 1.f, 0.f, 0.f, 0.f, 0.f, &button, &button,
                        now, centre, now, count, dragged);
                };
                const auto right = mouse (juce::ModifierKeys::rightButtonModifier, 1, false);
                const auto beforeEdit = edits;
                button.mouseDown (right);
                require (state.toBytes() == active && surface.selectedFamily() == selected,
                         "Right-click changed the state before release");
                button.mouseUp (right);
                PresetDocument expected;
                require (expected.loadData (active.getData(), active.getSize()).wasOk()
                             && expected.setValue (paths[i], false).wasOk(), "Cannot derive section bypass fixture");
                auto expectedFlags = allActive;
                expectedFlags[i] = false;
                require (state.toBytes() == expected.toBytes() && flags() == expectedFlags
                             && edits == beforeEdit + 1 && surface.selectedFamily() == selected
                             && value->getCurrentValueAsString().contains ("Em bypass"),
                         "Right-click did not bypass exactly one section or moved the page");

                button.mouseDoubleClick (mouse (juce::ModifierKeys::rightButtonModifier, 2, false));
                require (edits == beforeEdit + 1, "A secondary double-click toggled a third time");
                const auto dragged = mouse (juce::ModifierKeys::rightButtonModifier, 1, true);
                button.mouseDown (right);
                button.mouseDrag (dragged);
                button.mouseUp (dragged);
                require (state.toBytes() == expected.toBytes() && edits == beforeEdit + 1,
                         "A secondary drag toggled the section");
                button.mouseDoubleClick (mouse (juce::ModifierKeys::leftButtonModifier, 2, false));
                require (state.toBytes() == active && flags() == allActive && edits == beforeEdit + 2
                             && ! value->getCurrentValueAsString().contains ("bypass"),
                         "Primary double-click did not restore the exact section state");
            }
            require (state.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore section test preset");
            edits = savedEdits;
            surface.navigate (0);
        }
        click(widget("Amplificador"));
        auto selectedAmpAX=widget(juce::String::fromUTF8("D30 · Clean")).createAccessibilityHandler();
        require(selectedAmpAX->getCurrentState().isSelected()&&selectedAmpAX->getValueInterface()->getCurrentValueAsString()=="Selecionado","AX amp selection missing");
        click(widget("Vincular amp e gabinete"));
        require(!reloaded::app::ampCabIsLinked(state),"Link selector polarity changed");
        auto linkAX=widget("Vincular amp e gabinete").createAccessibilityHandler();
        require(linkAX->getCurrentState().isCheckable()&&!linkAX->getCurrentState().isChecked()
            &&linkAX->getValueInterface()->getCurrentValueAsString()=="Independentes","AX link checked state has wrong polarity");
        require(linkAX->getActions().invoke(juce::AccessibilityActionType::toggle),"AX link toggle missing");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
        require(reloaded::app::ampCabIsLinked(state)&&linkAX->getCurrentState().isChecked(),"AX link toggle did not publish model state");
        click(widget("Vincular amp e gabinete"));
        click(widget("Gabinete 3"));click(widget("Gabinete"));
        require(surface.view.currentSection()=="cab-clean"&&reloaded::app::effectiveCabinetIndex(state)==2,"Unlinked cabinet changed the displayed amp head");
        const auto leftTarget = widget ("left:leftMicView").getBounds();
        const auto rightTarget = widget ("right:rightMicView").getBounds();
        require (reloaded::app::cabinetLayout::enclosure.contains (leftTarget)
                 && reloaded::app::cabinetLayout::enclosure.contains (rightTarget)
                 && ! leftTarget.intersects (rightTarget) && leftTarget.getY() == rightTarget.getY()
                 && leftTarget.getCentreX() + rightTarget.getCentreX() == 1024,
                 "Microphone targets must share the central cabinet and remain symmetric");
        const auto leftDial = widget ("left:positionKnob").getBounds();
        const auto rightDial = widget ("right:positionKnob").getBounds();
        require (leftDial.translated (784, 0) == rightDial
                 && leftDial.getRight() < leftTarget.getX() && rightDial.getX() > rightTarget.getRight(),
                 "The two microphone control columns must align outside the cabinet");
        surface.setPresetLabel("Default",true);save("mixed-unlinked");
        auto& input=widget("global:inputKnob");
        const auto gain=state.getValue("/parameters:inputGain").toString().getDoubleValue();
        require(input.keyPressed(juce::KeyPress(juce::KeyPress::upKey)),"Input knob keyboard handler missing");
        require(std::abs(state.getValue("/parameters:inputGain").toString().getDoubleValue()-gain-.1)<1.e-10,"Header input gain bound to wrong state/step");
        click(widget("global:stereoSwitch"));require(state.getValue("selectedMode").toString().getIntValue()==1,"Stereo switch did not update selectedMode");
        surface.view.setMeterLevels(1.f,.1f,.25f,.5f);
        require(widget("global:inputClipL").isVisible()&&!widget("global:inputClipR").isVisible(),"Stereo clip indicators lost channel independence");
        surface.view.setMeterLevels(0.f,0.f,0.f,0.f);
        auto& text=dynamic_cast<juce::TextEditor&>(*widget("global:inputEditor").getChildComponent(0));
        auto textAX=text.createAccessibilityHandler();
        require(!widget("global:inputEditor").getWantsKeyboardFocus()&&text.getWantsKeyboardFocus()
            &&textAX->getRole()==juce::AccessibilityRole::editableText&&textAX->getTitle()=="Ganho de entrada",
            "Text field has a duplicate Tab stop or lacks its Portuguese AX name");
        textAX.reset();
        auto gateAX=widget("global:gateSwitch").createAccessibilityHandler();
        auto smallGateAX=widget("global:smallGateSwitch").createAccessibilityHandler();
        require(widget("global:gateSwitch").getWantsKeyboardFocus()&&!widget("global:smallGateSwitch").getWantsKeyboardFocus()
            &&gateAX->getRole()==juce::AccessibilityRole::toggleButton&&smallGateAX->getRole()==juce::AccessibilityRole::ignored,
            "Composite Gate button exposed a duplicate Tab/AX action");
        gateAX.reset();smallGateAX.reset();
        auto monoAX=widget("global:monoButton").createAccessibilityHandler();
        auto stereoAX=widget("global:stereoButton").createAccessibilityHandler();
        require(monoAX->getTitle()=="Entrada mono"&&stereoAX->getTitle()==juce::String::fromUTF8("Entrada estéreo")
            &&monoAX->getHelp().contains(monoAX->getTitle())&&stereoAX->getHelp().contains(stereoAX->getTitle()),
            "Input mode radio names or per-option help lost their distinction");
        monoAX.reset();stereoAX.reset();
        text.setText("-6,5 dB");text.onReturnKey();
        require(std::abs(state.getValue("/parameters:inputGain").toString().getDoubleValue()+6.5)<1.e-10,"Portuguese decimal entry failed");
        int chosen=-1,step=0,tool=-1;surface.onPresetSelected=[&](int i){chosen=i;};surface.onPresetStep=[&](int i){step=i;};surface.onToolRequested=[&](int i){tool=i;};
        auto& combo=dynamic_cast<juce::ComboBox&>(widget("Preset"));
        surface.setPresetChoices ({"Default", "Artists/First/Clean", "Artists/Second/Clean", "Mateus Asato/Long preset"});
        juce::PopupMenu::MenuItemIterator folders (*combo.getRootMenu());
        require (folders.next() && folders.getItem().text == "Default" && folders.getItem().itemID == 1
                 && folders.next() && folders.getItem().text == "Artistas" && folders.getItem().subMenu != nullptr,
                 "Grouped preset menu lost the factory folders or their labels");
        require (combo.getNumItems() == 4 && combo.getItemId (1) == 2 && combo.getItemId (2) == 3,
                 "Folding the preset paths changed two identical preset names' catalogue IDs");
        surface.setPresetLabel ("Clean", false, 3);
        require (combo.getSelectedId() == 3 && combo.getText() == "Clean" && chosen == -1,
                 "Displaying a loaded factory preset picked a different file");
        surface.setPresetLabel ("Clean", false);
        require (combo.getSelectedId() == 0 && combo.getText() == "Clean" && chosen == -1,
                 "An imported preset was matched to a factory entry with the same name");
        combo.setSelectedId (2, juce::sendNotificationSync);
        auto presetAX=combo.createAccessibilityHandler();
        require(presetAX!=nullptr&&presetAX->getTitle()=="Preset atual","Preset selector has no accessible title");
        click(widget(juce::String::fromUTF8("Próximo preset")));click(widget("MIDI"));
        require(chosen==1&&step==1&&tool==3,"Preset or footer adapter callback failed");
        juce::Array<juce::var> rows;
        const juce::StringArray names{"pedals","amp-clean","amp-crunch","amp-lead","eq-clean","eq-crunch","eq-lead","cab-clean","cab-crunch","cab-lead","postfx"};
        for(const auto& name:names){
            loadVisualState(name);
            const auto before=state.tree().createCopy();
            surface.navigate(name=="pedals"?0:name.startsWith("amp-")?1:name.startsWith("cab-")?2:name.startsWith("eq-")?3:4);
            surface.setPresetLabel("Default",true);
            require(surface.view.missingResources().isEmpty(),surface.view.missingResources().joinIntoString(", "));
            require(state.tree().isEquivalentTo(before),"Navigation modified the fixture state");
            const auto presetBytes=state.toBytes();const auto previousEdits=edits;
            const auto firstImage=surface.renderSnapshot();
            struct Geometry { juce::Component* control;juce::Rectangle<int> bounds;bool visible; };
            std::vector<Geometry> geometry;
            auto* canvas=surface.view.getChildComponent(0);require(canvas!=nullptr,"Missing product canvas");
            for(auto* control:canvas->getChildren())geometry.push_back({control,control->getBounds(),control->isVisible()});
            save(name+"-reloaded");
            for(auto* control:canvas->getChildren())
                if(control->isVisible()&&!control->getName().startsWith("global:"))
                    require(juce::Rectangle<int>(26,244,972,450).contains(control->getBounds()),
                        "Own control extends outside the workspace: "+name+":"+control->getName());
            require(state.toBytes()==presetBytes&&edits==previousEdits&&canvas->getNumChildComponents()==int(geometry.size()),
                "Rendering changed the preset or control collection: "+name);
            for(const auto& item:geometry)
                require(item.control->getParentComponent()==canvas&&item.control->getBounds()==item.bounds&&item.control->isVisible()==item.visible,
                    "Rendering moved or hid a control: "+name+":"+item.control->getName());
            const auto repeatedImage=surface.renderSnapshot();
            bool samePixels=true;
            for(int y=0;y<firstImage.getHeight();++y)
                for(int x=0;x<firstImage.getWidth();++x)
                    samePixels=samePixels&&firstImage.getPixelAt(x,y)==repeatedImage.getPixelAt(x,y);
            require(samePixels,"Reloaded pixels changed between renders: "+name);
            auto* row=new juce::DynamicObject();row->setProperty("state",name);row->setProperty("section",surface.view.currentSection());row->setProperty("widgets",surface.view.recoveredControlCount());row->setProperty("missing_resources",surface.view.missingResources().joinIntoString(","));rows.add(juce::var(row));
        }
        auto editorText=[&](const juce::String& name){return dynamic_cast<juce::TextEditor&>(*widget(name).getChildComponent(0)).getText();};
        require(editorText("reverbMixEditor")=="29%","Reverb mix readout: "+editorText("reverbMixEditor"));
        require(editorText("reverPreDelayEditor")=="25 ms","Reverb pre-delay readout: "+editorText("reverPreDelayEditor"));
        require(editorText("reverDecayEditor")=="1.92 s"&&editorText("reverbHcfEditor")=="4.0 kHz","Reverb readout precision/units changed");
        const auto highCutPath=juce::String("/parameters/fxParameters/reverb:reverbHighCut");
        auto numberAt=[&](const juce::String& path){return state.getValue(path).toString().getDoubleValue();};
        auto entry=[&](const juce::String& name)->juce::TextEditor&{return dynamic_cast<juce::TextEditor&>(*widget(name).getChildComponent(0));};
        auto enter=[&](const juce::String& name,const juce::String& value){
            auto& field=entry(name);field.setText({});field.insertTextAtCaret(value);
            require(field.getText()==value,"Input filter discarded units or localized text: "+value);field.onReturnKey();
        };
        auto untouchedFocus=[&](const juce::String& name,const juce::String& expected){
            surface.view.refreshFromDocument();require(entry(name).getText()==expected,"Unexpected presentation for "+name+": "+entry(name).getText());
            const auto bytes=state.toBytes();const int previousEdits=edits;
            entry(name).onFocusLost();
            require(state.toBytes()==bytes&&edits==previousEdits,"Unedited formatted text mutated the preset or dirty state: "+name);
        };
        state.setValue(highCutPath,2499.95);untouchedFocus("reverbHcfEditor","2.5 kHz");
        require(entry("reverbHcfEditor").isReadOnly()&&!entry("reverbHcfEditor").getWantsKeyboardFocus(),"Source readout unexpectedly became editable");
        const auto readoutBefore=state.toBytes();entry("reverbHcfEditor").setText("3.0 kHz");entry("reverbHcfEditor").onReturnKey();
        require(state.toBytes()==readoutBefore,"Readonly readout accepted an edit");
        auto highCutAX=widget("reverbHcfSlider").createAccessibilityHandler();
        highCutAX->getValueInterface()->setValueAsString("2.5 kHz");require(numberAt(highCutPath)==2500.0,"AX kHz input was interpreted as Hz");
        highCutAX->getValueInterface()->setValueAsString("2,6 kHz");require(numberAt(highCutPath)==2600.0,"Localized AX kHz input failed");
        highCutAX->getValueInterface()->setValueAsString("999 kHz");require(numberAt(highCutPath)==5000.0,"Frequency upper limit missing");
        highCutAX->getValueInterface()->setValueAsString("-1 Hz");require(numberAt(highCutPath)==800.0,"Frequency lower limit missing");
        const auto beforeInvalid=state.toBytes();const auto editsBeforeInvalid=edits;
        highCutAX->getValueInterface()->setValueAsString("2.5 rubbish");
        require(state.toBytes()==beforeInvalid&&edits==editsBeforeInvalid&&entry("reverbHcfEditor").getText()=="800 Hz","Invalid trailing text was accepted or not restored");
        highCutAX.reset();

        surface.navigate(2);
        const auto panPath=juce::String("/parameters/cabParameters:leftCabPan");
        state.setValue(panPath,-20.123);untouchedFocus("left:panEditor","20 L");
        state.setValue(panPath,20.0);surface.view.refreshFromDocument();
        enter("left:panEditor","20 L");require(numberAt(panPath)==-20.0,"Left pan lost its sign");
        enter("left:panEditor","20 R");require(numberAt(panPath)==20.0,"Right pan lost its sign");
        enter("left:panEditor","C");require(numberAt(panPath)==0.0,"Centered pan did not parse");
        enter("left:panEditor","99 L");require(numberAt(panPath)==-50.0,"Left pan limit missing");
        enter("left:panEditor","99 R");require(numberAt(panPath)==50.0,"Right pan limit missing");
        state.setValue("/parameters/cabParameters:leftCabPosition",0.501);untouchedFocus("left:positionEditor","0.501");
        enter("left:positionEditor","0.502");require(numberAt("/parameters/cabParameters:leftCabPosition")==0.502,"Text entry was rounded to a knob's unrelated increment");

        state.setValue("selectedAmp",0);surface.navigate(3);
        const auto hpfPath=juce::String("/parameters/eqParameters/cleanEQ:cleanEQHpf");
        const auto lpfPath=juce::String("/parameters/eqParameters/cleanEQ:cleanEQLpf");
        state.setValue(hpfPath,20.0);untouchedFocus("hpfEditorOffLabel","Desligado");
        enter("hpfEditorOffLabel","100 Hz");require(numberAt(hpfPath)==100.0&&widget("hpfEditor").isVisible(),"OFF readout could not enable the high-pass filter");
        enter("hpfEditor","Desligado");require(numberAt(hpfPath)==20.0&&widget("hpfEditorOffLabel").isVisible(),"Localized high-pass OFF input failed");
        state.setValue(lpfPath,20000.0);untouchedFocus("lpfEditorOffLabel","Desligado");
        enter("lpfEditorOffLabel","2.5 kHz");require(numberAt(lpfPath)==2500.0,"Low-pass text did not accept kHz");
        const auto beforeBadText=state.toBytes();const auto editsBeforeBadText=edits;
        enter("lpfEditor","2.5 rubbish");
        require(state.toBytes()==beforeBadText&&edits==editsBeforeBadText&&entry("lpfEditor").getText()=="2.50 kHz",
                "Invalid text edit was accepted or not restored");
        enter("lpfEditor","999 kHz");require(numberAt(lpfPath)==20000.0,"EQ text upper limit missing");
        enter("lpfEditorOffLabel","-1 Hz");require(numberAt(lpfPath)==1000.0,"EQ text lower limit missing");
        enter("lpfEditor","OFF");require(numberAt(lpfPath)==20000.0&&widget("lpfEditorOffLabel").isVisible(),"Low-pass OFF chose the wrong endpoint");
        auto* cutoffKnob=find(surface,"hpfKnob");require(cutoffKnob!=nullptr,"Missing high-pass knob");
        auto cutoffAX=cutoffKnob->createAccessibilityHandler();
        require(cutoffAX->getValueInterface()->getCurrentValueAsString()=="Desligado","AX filter OFF is not localized");
        cutoffAX->getValueInterface()->setValueAsString("250 Hz");require(numberAt(hpfPath)==250.0,"AX formatted setter did not reach the filter");
        cutoffAX->getValueInterface()->setValueAsString("desligado");require(numberAt(hpfPath)==20.0,"AX localized OFF setter failed");
        cutoffAX.reset();
        surface.setSize(900,700);require(surface.renderSnapshot().getWidth()==1024,"Resize altered source coordinates");
        {
            juce::TextButton listen;
            juce::Label caption;
            juce::Slider level;
            surface.placeListeningControls (listen, caption, level);
            const auto* footer = listen.getParentComponent();
            require (footer != nullptr
                     && footer == caption.getParentComponent() && footer == level.getParentComponent()
                     && footer->getLocalBounds().contains (listen.getBounds())
                     && footer->getLocalBounds().contains (caption.getBounds())
                     && footer->getLocalBounds().contains (level.getBounds())
                     && listen.getRight() < caption.getX() && caption.getRight() < level.getX(),
                     "Listening controls must fit the same footer without overlapping");
        }
        PresetDocument factoryRouting;
        require(factoryRouting.load(factoryDefault).wasOk()
            &&factoryRouting.getValue("selectedMode").isVoid(),"Factory routing display fixture");
        const auto uneditedFactory=factoryRouting.toBytes();
        ProductSurface routingSurface(catalog,factoryRouting,models,assets);
        routingSurface.view.inputModeForDisplay=[]{return 1;};
        routingSurface.view.refreshFromDocument();routingSurface.view.setMeterLevels(1.f,.1f,.25f,.5f);
        auto* stereoClip=find(routingSurface,"global:inputClipL");
        require(routingSurface.view.inputModeValue().toString()=="1"&&stereoClip!=nullptr&&stereoClip->isVisible(),
            "Omitted preset routing did not display the host stereo mode");
        require(factoryRouting.toBytes()==uneditedFactory,"Displaying host routing rewrote factory preset");
        auto* stereoSwitch=find(routingSurface,"global:stereoSwitch");require(stereoSwitch!=nullptr,"Missing factory stereo switch");
        click(*stereoSwitch);
        require(!factoryRouting.getValue("selectedMode").isVoid()&&factoryRouting.getValue("selectedMode").toString().getIntValue()==0,
            "Stereo toggle ignored effective host mode: "+factoryRouting.getValue("selectedMode").toString());
        // Omitted factory values must cycle from what the musician sees.
        // The first beat displays Forte (2), so its first click selects Extra (3).
        const juce::String firstStepPath="/parameters/metronomeParameters:metronomeStep1State";
        require(factoryRouting.getValue(firstStepPath).isVoid(),"Factory metronome fallback fixture changed");
        reloaded::app::UtilitiesPanel utilities(factoryRouting);
        const auto beforeUtilityRefresh=factoryRouting.toBytes();utilities.refreshFromDocument();
        require(factoryRouting.toBytes()==beforeUtilityRefresh,"Utility fallback display rewrote the preset");
        juce::TextButton* firstBeat=nullptr;
        for(auto* child:utilities.getChildren())if(child->getTitle().startsWith("Tempo 1:"))firstBeat=dynamic_cast<juce::TextButton*>(child);
        require(firstBeat!=nullptr&&firstBeat->getButtonText().contains("Forte"),"Missing displayed first-beat accent");
        for(int expected:{3,0,1,2}){
            click(*firstBeat);
            require(static_cast<int>(factoryRouting.getValue(firstStepPath))==expected,"Metronome beat did not cycle from its displayed state");
        }
        auto* report=new juce::DynamicObject();report->setProperty("passed",true);report->setProperty("reference_states",rows);
        report->setProperty ("preset_fixture_source", useArchivedStates ? "archived-directory" : "bundled-default");
        report->setProperty("omitted_metronome_beat_cycles_from_displayed_accent",true);
        report->setProperty("navigation_preserves_document",true);report->setProperty("mixed_amp_cab_selection",true);
        report->setProperty("header_parameter_keyboard_and_text",true);report->setProperty("preset_and_tool_actions",true);
        report->setProperty("omitted_routing_displays_host_mode_without_preset_edit",true);
        report->setProperty("accessibility_names_selection_and_actions",true);
        report->setProperty("formatted_text_roundtrip_no_focus_mutation",true);
        report->setProperty("formatted_text_units_pan_off_limits_and_rejection",true);
        report->setProperty("portuguese_state_error_ui_boundary_and_original_log",true);
        report->setProperty("input_mode_radio_accessible_names_preserved",true);
        report->setProperty("reloaded_layouts",11);
        report->setProperty("mirrored_cabinet_and_single_monitoring_footer",true);
        report->setProperty("reloaded_render_preserves_pixels_geometry_visibility_and_preset",true);
        report->setProperty("own_visible_controls_within_workspace",true);
        report->setProperty("accessibility_test_scope","Direct JUCE handlers and real control callbacks, no native window or OS VoiceOver session.");
        report->setProperty("scope","Native composition and real control events; screenshots evaluated separately; no original DSP equivalence claim.");
        const auto json=juce::JSON::toString(juce::var(report),true);require(out.getChildFile("product-surface-tests.json").replaceWithText(json),"Cannot write report");std::cout<<json<<'\n';
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
