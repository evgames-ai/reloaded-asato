#include "MidiMappingsPanel.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace
{
using Panel = reloaded::app::MidiMappingsPanel;
using Document = reloaded::midi::storage::MidiMapDocument;
using Route = reloaded::midi::storage::MidiRoute;
juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }

// Dispatches only this test process's JUCE/CF messages, without showing a peer
// window or injecting input into the user's app. TextEditor onTextChange is
// asynchronous even when setText is the local test action.
void pump()
{
#if JUCE_MAC
    for (int i = 0; i < 5; ++i) CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.001, true);
#elif JUCE_MODAL_LOOPS_PERMITTED
    juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
#else
    throw std::runtime_error ("This component test needs the Mac run loop or JUCE modal-loop support");
#endif
}

template<class T>
T& named (juce::Component& parent, const juce::String& name)
{
    for (auto* child : parent.getChildren())
        if (auto* control = dynamic_cast<T*> (child); control != nullptr && control->getName() == name) return *control;
    throw std::runtime_error (("Missing real control: " + name).toStdString());
}

juce::Button& button (juce::Component& parent, const juce::String& text)
{
    for (auto* child : parent.getChildren())
        if (auto* control = dynamic_cast<juce::Button*> (child); control != nullptr && control->getButtonText() == text) return *control;
    throw std::runtime_error (("Missing real button: " + text).toStdString());
}

juce::TableListBox& table (juce::Component& parent)
{
    for (auto* child : parent.getChildren()) if (auto* control = dynamic_cast<juce::TableListBox*> (child)) return *control;
    throw std::runtime_error ("Missing real routing table");
}

void click (juce::Button& control)
{
    if (! control.isEnabled()) throw std::runtime_error (("Cannot click disabled button: " + control.getButtonText()).toStdString());
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    const auto point = control.getLocalBounds().toFloat().getCentre();
    const juce::MouseEvent event (source, point, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
        1, 0, 0, 0, 0, &control, &control, now, point, now, 1, false);
    static_cast<juce::Component&> (control).mouseDown (event);
    static_cast<juce::Component&> (control).mouseUp (event);
    pump();
}

void selectType (Panel& panel, const juce::String& id)
{
    const auto& types = reloaded::midi::storage::midiTypes();
    for (std::size_t i = 0; i < types.size(); ++i)
        if (types[i].id == id)
        {
            named<juce::ComboBox> (panel, "Modo MIDI").setSelectedId (int (i) + 1, juce::sendNotificationSync);
            pump();
            return;
        }
    throw std::runtime_error ("Unknown test MIDI mode");
}

juce::String kind (const juce::var& value)
{
    if (value.isInt()) return "int"; if (value.isInt64()) return "int64"; if (value.isBool()) return "bool";
    if (value.isDouble()) return "double"; if (value.isString()) return "string"; if (value.isBinaryData()) return "binary";
    if (value.isArray()) return "array"; if (value.isVoid()) return "void"; return "other";
}

bool sameVariant (const juce::var& a, const juce::var& b)
{
    juce::MemoryOutputStream first, second;
    a.writeToStream (first); b.writeToStream (second);
    return first.getMemoryBlock() == second.getMemoryBlock();
}

struct MockHost
{
    static constexpr const char* foreignKey = "-8453422233412345678";
    int changed = 0, imports = 0, exports = 0, cancellations = 0, learns = 0, parseCalls = 0;
    int learnedIndex = -2, savedIndex = -2;
    bool learning = false, targetSaved = false;
    Route learned;
    juce::String status;
    void attach (Panel& panel)
    {
        panel.targetsForType = [] (const juce::String& type)
        {
            const auto* spec = reloaded::midi::storage::findMidiType (type);
            if (spec == nullptr) return std::vector<Panel::Choice>{};
            using K = reloaded::midi::storage::TargetKind;
            if (spec->targetKind == K::preset) return std::vector<Panel::Choice>{{"42",utf8("Fábrica — Limpo")},{"-9223372036854775808","Alpha"}};
            if (spec->targetKind == K::action) return std::vector<Panel::Choice>{{"tapTempo","Tap tempo"},{"presetIncrement",utf8("Próximo preset")}};
            if (spec->targetKind == K::presetStep) return std::vector<Panel::Choice>{};
            return std::vector<Panel::Choice>{{"inputGain","Ganho de entrada"},{"drive1Gain","Drive 1981"},{"gateActive","Gate ativo"}};
        };
        panel.parseValue = [this] (const Route& row, const juce::String& text, juce::var& output)
        {
            ++parseCalls;
            if (text == "invalid") return juce::Result::fail (utf8("Valor inválido para este teste."));
            output = row.type.endsWith ("preset_inc") ? juce::var (text.getIntValue()) : juce::var (text.getDoubleValue());
            return juce::Result::ok();
        };
        panel.validateRoute = [] (const Route& row)
        {
            const auto* spec = reloaded::midi::storage::findMidiType (row.type);
            if (spec == nullptr || row.midiChannel < 0 || row.midiChannel > 15) return juce::Result::fail ("Invalid test route");
            if (row.type.endsWith("dec_inc") && (row.data2 < 0 || row.data2 > 127))
                return juce::Result::fail ("Invalid paired MIDI number");
            if (spec->targetKind != reloaded::midi::storage::TargetKind::presetStep && row.target.isEmpty())
                return juce::Result::fail ("Choose a test target");
            return juce::Result::ok();
        };
        panel.onMappingsChanged = [this] {++changed;};
        panel.onImport = [this] {++imports;}; panel.onExport = [this] {++exports;};
        panel.onCancelLearn = [this,&panel] {++cancellations;learning=false;panel.setLearning(false);};
        panel.onLearnRequested = [this,&panel] (int index, const Route& row)
        {++learns;learning=true;learnedIndex=index;learned=row;panel.setLearning(true);};
        panel.onRouteSaved = [this] (int index, bool reassociate) {savedIndex=index;targetSaved=reassociate;};
        panel.unresolvedPreset = [] (const Route& row) {return row.type.endsWith("_preset") && row.target == foreignKey;};
        panel.routeDiagnostic = [] (const Route& row) {return row.target == foreignKey ? utf8("Preset estrangeiro não identificado") : juce::String{};};
        panel.onStatus = [this] (const juce::String& text) {status=text;};
        panel.beginNew(); pump();
    }
};

void fixture (Document& document, const juce::var& value, const juce::String& type = "cc_value",
              const juce::String& target = "inputGain", int data2 = 127)
{
    juce::ValueTree map ("midiMap"); map.appendChild (juce::ValueTree ("subModels"), nullptr);
    juce::ValueTree list ("listElements"), row ("_0");
    row.setProperty ("_xml_", "midiRoutingModel.xml", nullptr);
    row.setProperty ("routingID", juce::int64 (0xfedcba98u), nullptr);
    row.setProperty ("enabled", "true", nullptr); row.setProperty ("type", type, nullptr); row.setProperty ("target", target, nullptr);
    row.setProperty ("midiChannel", "15", nullptr); row.setProperty ("data1", "74", nullptr); row.setProperty ("data2", data2, nullptr);
    row.setProperty ("value", value, nullptr); row.setProperty ("futureFlag", juce::int64 (0x123456789abcdefll), nullptr);
    juce::ValueTree future ("futureRouteNode"); const unsigned char data[]{0,255,42,0};
    future.setProperty ("bytes", juce::var (data,sizeof data), nullptr); row.appendChild (future,nullptr);
    list.appendChild (row,nullptr); map.appendChild (list,nullptr);
    const auto result=document.copyFromTree(map);
    if(result.failed())throw std::runtime_error(result.getErrorMessage().toStdString());
}
} // namespace

int main (int argc, char** argv)
{
    if (argc != 2) {std::cerr << "Usage: MidiMappingsPanelTests output-directory\n";return 2;}
    unsigned checks = 0;
    const auto output = juce::File::getCurrentWorkingDirectory().getChildFile (utf8 (argv[1]));
    const auto require = [&] (bool pass, const juce::String& message)
    {++checks;if(!pass)throw std::runtime_error(message.toStdString());};
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
        reloaded::app::useBrazilianPortuguese();
        require (output.createDirectory().wasOk(), "Create private panel evidence directory");
        const auto snapshot = [&] (Panel& panel, const juce::String& name)
        {
            pump();
            juce::Image image (juce::Image::ARGB,panel.getWidth(),panel.getHeight(),true);
            juce::Graphics graphics(image);graphics.fillAll(juce::Colour(0xff18242c));panel.paintEntireComponent(graphics,true);
            const auto stream=output.getChildFile(name+".png").createOutputStream();
            require(stream!=nullptr&&stream->truncate().wasOk()&&juce::PNGImageFormat().writeImageToStream(image,*stream),"Write local panel snapshot");
        };
        Document document;juce::ValueTree empty("midiMap");empty.appendChild(juce::ValueTree("subModels"),nullptr);
        require(document.copyFromTree(empty).wasOk(),"Initialize routing document");
        Panel panel(document);MockHost host;host.attach(panel);panel.setSize(1060,590);panel.setVisible(true);
        auto& mode=named<juce::ComboBox>(panel,"Modo MIDI");auto& target=named<juce::ComboBox>(panel,"Destino MIDI");
        auto& channel=named<juce::ComboBox>(panel,"Canal MIDI");auto& first=named<juce::Slider>(panel,utf8("Número MIDI 1"));
        auto& second=named<juce::Slider>(panel,utf8("Número MIDI 2"));auto& value=named<juce::TextEditor>(panel,"Valor MIDI");
        auto& apply=button(panel,"Adicionar");
        const char* labels[]{"CC absoluto","CC relativo","CC alternar","CC diminuir/aumentar","CC momentâneo","CC definir valor","CC preset","CC preset anterior/próximo","CC ação",
            "Nota alternar","Nota diminuir/aumentar","Nota momentâneo","Nota definir valor","Nota preset","Nota preset anterior/próximo","Nota ação",
            "Programa alternar","Programa diminuir/aumentar","Programa definir valor","Programa preset","Programa preset anterior/próximo","Programa ação"};
        const auto& types=reloaded::midi::storage::midiTypes();
        require(mode.getNumItems()==22&&types.size()==22,"Original 22 mode choices missing");
        for(int i=0;i<22;++i)
        {
            require(mode.getItemText(i)==utf8(labels[i]),"Portuguese label mismatch: "+types[std::size_t(i)].id);
            mode.setSelectedId(i+1,juce::sendNotificationSync);pump();
            const auto& id=types[std::size_t(i)].id;
            require(panel.form().type==id,"Real combo did not select original type ID");
            require(second.isEnabled()==id.endsWith("dec_inc"),"Second-number control enabled for wrong mode");
            require(value.isEnabled()==(id.endsWith("_value")||id.endsWith("preset_inc")),"Value control enabled for wrong mode");
            require(target.isEnabled()==(types[std::size_t(i)].targetKind!=reloaded::midi::storage::TargetKind::presetStep),"Target enablement mismatch");
        }
        require(channel.getNumItems()==16&&channel.getItemText(0)=="1"&&channel.getItemText(15)=="16","Visible channel range is not 1..16");
        require(table(panel).getHeader().getColumnName(5)==utf8("Nº 1")&&table(panel).getHeader().getColumnName(6)==utf8("Nº 2"),"Table accents are not UTF8");
        click(button(panel,"Novo"));selectType(panel,"cc_value");target.setSelectedId(1,juce::sendNotificationSync);
        channel.setSelectedId(16,juce::sendNotificationSync);first.setValue(74,juce::sendNotificationSync);value.setText("0.375",true);pump();
        require(panel.form().target=="inputGain"&&panel.form().midiChannel==15,"Visible target/channel did not preserve original IDs");
        snapshot(panel,"01-new-value-route");click(apply);
        require(document.numRoutes()==1&&document.routeAt(0).value.isDouble()&&double(document.routeAt(0).value)==.375,"Real Add button did not parse/store value");
        require(document.routeAt(0).data1==74&&document.routeAt(0).midiChannel==15&&host.changed==1&&host.savedIndex==0&&host.targetSaved,"Add did not notify host or preserve selected fields");
        const auto routingID=document.routeAt(0).routingID;
        channel.setSelectedId(1,juce::sendNotificationSync);target.setSelectedId(2,juce::sendNotificationSync);click(apply);
        require(document.routeAt(0).routingID==routingID&&document.routeAt(0).target=="drive1Gain"&&document.routeAt(0).midiChannel==0,"Edit changed ID or lost target/channel");
        require(host.changed==2&&host.targetSaved,"Target edit did not notify reassociation");
        click(button(panel,"Aprender evento"));
        require(host.learning&&host.learns==1&&host.learnedIndex==0&&host.learned.target=="drive1Gain","Learn did not receive selected route/form");
        const auto beforeLanguage = document.toBytes();
        const auto beforeLanguageForm = panel.form();
        const auto cancellationsBeforeLanguage = host.cancellations;
        reloaded::app::setUiLanguage (reloaded::app::UiLanguage::english);
        panel.refreshLanguage();
        pump();
        require(mode.getText()=="CC set value"&&table(panel).getHeader().getColumnName(3)=="Target",
                "Language switch did not update MIDI mode and column captions");
        require(document.toBytes()==beforeLanguage&&panel.form().type==beforeLanguageForm.type
            &&panel.form().target==beforeLanguageForm.target&&panel.form().value==beforeLanguageForm.value
            &&host.learning&&host.cancellations==cancellationsBeforeLanguage&&button(panel,"Cancel learning").isEnabled(),
            "Language switch changed the MIDI map, draft, or active learn operation");
        reloaded::app::useBrazilianPortuguese();
        panel.refreshLanguage();
        pump();
        require(document.toBytes()==beforeLanguage&&mode.getText()=="CC definir valor"&&host.learning,
                "Switching back did not preserve the selected mapping and learn operation");
        const auto cancels=host.cancellations;channel.setSelectedId(2,juce::sendNotificationSync);pump();
        require(!host.learning&&host.cancellations>cancels&&!button(panel,"Cancelar aprendizado").isEnabled(),"Editing channel did not cancel learning");
        click(button(panel,"Aprender evento"));value.setText("0.5",true);pump();
        require(!host.learning,"Editing text value did not cancel learning");
        click(button(panel,"Aprender evento"));click(button(panel,"Cancelar aprendizado"));require(!host.learning,"Cancel learning button did not call host");
        const auto editCancelsLearn = [&] (const std::function<void()>& edit, const char* description)
        {
            click(button(panel,"Aprender evento"));const auto before=host.cancellations;edit();pump();
            require(!host.learning&&host.cancellations>before,description);
        };
        editCancelsLearn([&]{target.setSelectedId(3,juce::sendNotificationSync);},"Editing target did not cancel learning");
        editCancelsLearn([&]{first.setValue(75,juce::sendNotificationSync);},"Editing first number did not cancel learning");
        editCancelsLearn([&]{selectType(panel,"cc_dec_inc");},"Editing mode did not cancel learning");
        editCancelsLearn([&]{second.setValue(127,juce::sendNotificationSync);},"Editing second number did not cancel learning");
        editCancelsLearn([&]{click(button(panel,"Ativo"));},"Editing enabled state did not cancel learning");
        editCancelsLearn([&]{click(button(panel,"Novo"));},"New-route button did not cancel learning");
        table(panel).selectRow(0);pump();
        click(button(panel,"Importar MIDI"));click(button(panel,"Exportar MIDI"));require(host.imports==1&&host.exports==1,"Import/export buttons did not call host");
        snapshot(panel,"02-editing-route");
        value.setText("invalid",true);pump();const auto unchanged=document.toBytes();click(apply);
        require(document.toBytes()==unchanged&&host.status==utf8("Valor inválido para este teste."),"Invalid parsed value changed stored data");
        click(button(panel,"Remover"));require(document.numRoutes()==0&&host.changed==3&&apply.getButtonText()=="Adicionar","Remove did not clear selection/state");

        juce::Array<juce::var> variants {juce::var(37),juce::var(juce::int64(0x123456789abc)),juce::var(true),juce::var(.375),juce::var("000.375")};
        const unsigned char opaque[]{0,255,42};variants.add(juce::var(opaque,sizeof opaque));
        juce::Array<juce::var> nested {juce::var(1),juce::var("future")};variants.add(juce::var(nested));variants.add(juce::var{});
        juce::Array<juce::var> testedKinds;
        for(const auto& originalValue:variants)
        {
            Document preserved;fixture(preserved,originalValue);
            Panel editing(preserved);MockHost owner;owner.attach(editing);editing.setVisible(true);table(editing).selectRow(0);pump();
            const auto before=preserved.routeAt(0).raw;
            auto& editChannel=named<juce::ComboBox>(editing,"Canal MIDI");editChannel.setSelectedId(3,juce::sendNotificationSync);pump();
            click(button(editing,utf8("Aplicar alterações")));
            const auto after=preserved.routeAt(0).raw;
            require(preserved.routeAt(0).midiChannel==2&&after.getProperty("midiChannel").isString(),"Editing channel lost original field kind");
            require(sameVariant(after.getProperty("value"),before.getProperty("value")),"Unedited value variant changed: "+kind(originalValue));
            require(after.getProperty("futureFlag").isInt64()&&sameVariant(after.getProperty("futureFlag"),before.getProperty("futureFlag"))
                &&after.getChildWithName("futureRouteNode").isEquivalentTo(before.getChildWithName("futureRouteNode")),"Unknown route metadata lost: "+kind(originalValue));
            require(owner.parseCalls==0&&!owner.targetSaved,"Unrelated edit reparsed value or reassociated target");testedKinds.add(kind(originalValue));
        }
        Document foreign;fixture(foreign,juce::var(juce::int64(123)),"cc_preset",MockHost::foreignKey,255);
        Panel imported(foreign);MockHost importedHost;importedHost.attach(imported);imported.setVisible(true);table(imported).selectRow(0);pump();
        auto& foreignTarget=named<juce::ComboBox>(imported,"Destino MIDI");
        require(foreignTarget.getText().contains(utf8("Preset não identificado"))&&foreignTarget.getSelectedId()==0,"Foreign preset ID is not visibly unresolved");
        snapshot(imported,"03-unresolved-foreign-preset");
        named<juce::ComboBox>(imported,"Canal MIDI").setSelectedId(5,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).target==MockHost::foreignKey&&!importedHost.targetSaved,"Unrelated edit silently reassociated foreign preset ID");
        require(foreign.routeAt(0).data2==255&&foreign.routeAt(0).raw.getProperty("value").isInt64(),"Unrelated foreign-row edit lost sentinel or variant kind");
        foreignTarget.setSelectedId(1,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).target=="42"&&importedHost.targetSaved,"Explicit preset choice did not request reassociation");
        selectType(imported,"cc_relative");foreignTarget.setSelectedId(1,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).type=="cc_relative"&&foreign.routeAt(0).data2==0,"Explicit single-message mode change retained learned sentinel255");
        Document paired;fixture(paired,juce::var(0),"cc_toggle","gateActive",255);
        Panel pairedPanel(paired);MockHost pairedHost;pairedHost.attach(pairedPanel);pairedPanel.setVisible(true);table(pairedPanel).selectRow(0);pump();
        selectType(pairedPanel,"cc_dec_inc");click(button(pairedPanel,utf8("Aplicar alterações")));
        require(paired.routeAt(0).type=="cc_dec_inc"&&paired.routeAt(0).data2>=0&&paired.routeAt(0).data2<=127,
            "Explicit paired-mode change shows a valid second number but commits stale learned sentinel255");
        imported.editTarget("gateActive");require(imported.form().target=="gateActive","Context target ID changed to display name");
        selectType(imported,"pc_action");auto& actionTarget=named<juce::ComboBox>(imported,"Destino MIDI");actionTarget.setSelectedId(1,juce::sendNotificationSync);
        require(imported.form().target=="tapTempo","Action display label replaced original action ID");
        selectType(imported,"note_preset_inc");require(!actionTarget.isEnabled()&&named<juce::TextEditor>(imported,"Valor MIDI").getText()=="1","Preset increment default/target state");
        juce::DynamicObject::Ptr report=new juce::DynamicObject();report->setProperty("passed",true);report->setProperty("checks",int(checks));
        report->setProperty("portuguese_mode_labels",22);report->setProperty("preserved_value_variants",testedKinds);
        report->setProperty("language_switch_preserved_midi_form_and_learning",true);
        report->setProperty("real_controls","ComboBox, Slider, TextEditor, TableListBox selection and Button mouseDown/mouseUp");
        report->setProperty("screenshots",juce::Array<juce::var>{"01-new-value-route.png","02-editing-route.png","03-unresolved-foreign-preset.png"});
        report->setProperty("audio_or_midi_devices_opened",false);report->setProperty("native_peer_window_shown",false);
        const auto json=juce::JSON::toString(juce::var(report.get()),true);
        require(output.getChildFile("result.json").replaceWithText(json+"\n"),"Write panel test report");std::cout<<json<<'\n';
    }
    catch(const std::exception& error)
    {
        juce::DynamicObject::Ptr report=new juce::DynamicObject();report->setProperty("passed",false);report->setProperty("checks_before_failure",int(checks));report->setProperty("failure",utf8(error.what()));
        const auto json=juce::JSON::toString(juce::var(report.get()),true);output.getChildFile("result.json").replaceWithText(json+"\n");std::cerr<<json<<'\n';return 1;
    }
}
