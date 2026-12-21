#pragma once
#include "Portuguese.h"
#include "MidiHostEngine.h"
#include "SessionState.h"
#include "midi/host/NativeMidiPresetLibrary.h"
#include "midi/learn/RecoveredMidiLearn.hpp"
#include "midi/storage/RecoveredMidiInteger.hpp"
#include "../dsp/timefx/tape/tap/RecoveredGuiTap.hpp"
#include <algorithm>
#include <bitset>
#include <functional>
#include <optional>
#include <cstring>
#include <tuple>
#include <utility>

namespace reloaded::app {
// Own Mac session/GUI policy around separately qualified numeric components.
// All methods run on the message thread. Physical I/O belongs to MidiCapture.
class NativeMidiController {
public:
    using Route=midi::storage::MidiRoute;
    struct ProcessResult {
        midi::DispatchResult dispatch;unsigned parametersChanged=0,presetsChanged=0,tapsChanged=0;
        bool learned=false,editedAfterLastPreset=false;int learnedIndex=-1;juce::String error;
    };
    NativeMidiController(const contracts::ParameterCatalog& metadata,contracts::PresetDocument& source)
        :catalog(metadata),document(source)
    {
        engine.configure(catalog);mappings.copyFromTree(juce::ValueTree("midiMap"));
        midi::learn::resetMidiLearn(learner);
    }
    juce::Result initialize(const juce::File& root,const std::vector<juce::File>& files,
                            const juce::ValueTree& saved={},const std::vector<std::tuple<juce::String,int,int>>& legacy={},
                            const juce::File& activePreset={})
    {
        cancelLearning();
        factoryRoot=root;factoryFiles=files;
        if(saved.isValid()&&(saved.hasProperty("storageVersion")||!saved.hasType("midiState")||!isExactStorageVersionOne(saved.getProperty("version",0)))){
            stateBase=saved.createCopy();preserveUnsupportedState=true;library.configure(root);library.reconcile(files);rebuild();
            return juce::Result::fail(uiText ("MIDI data from another version has been preserved.", "Dados MIDI de outra versão foram preservados."));
        }
        auto result=restoreState(saved);if(result.failed()){
            stateBase=saved.createCopy();preserveUnsupportedState=true;library.configure(root);library.reconcile(files);rebuild();return result;
        }
        if(!saved.isValid()){
            midi::storage::MidiMapDocument original;result=original.copyFromTree(document.tree());
            if(result.wasOk()&&original.hasMap()){
                mappings.copyFromTree(original.mapTree());markForeignPresets();
            }
            for(const auto& binding:legacy){
                const auto* spec=catalog.find(std::get<0>(binding));if(!spec||!spec->midiEnabled)continue;
                Route row;row.type="cc_absolute";row.target=spec->externalID;row.midiChannel=std::get<1>(binding)-1;row.data1=std::get<2>(binding);
                std::uint32_t id=0;if(mappings.nextUnusedRoutingID(1,id).wasOk())mappings.appendRoute(id,row);
            }
        }
        if(activePreset!=juce::File{})loadedFile(activePreset);
        else if(!currentPreset)currentPreset=library.uniqueName(document.getName());
        rebuild();return juce::Result::ok();
    }
    midi::storage::MidiMapDocument& map()noexcept{return mappings;}
    const midi::storage::MidiMapDocument& map()const noexcept{return mappings;}
    midiHost::PresetLibrary& presets()noexcept{return library;}
    const midiHost::PresetLibrary& presets()const noexcept{return library;}
    const MidiHostEngine& router()const noexcept{return engine;}
    bool isLearning()const noexcept{return learner.active;}
    bool isReadOnly()const noexcept{return preserveUnsupportedState;}
    bool isUnresolvedPreset(const Route& row)const{
        const auto* type=midi::storage::findMidiType(row.type);if(!type||type->targetKind!=midi::storage::TargetKind::preset)return false;
        std::uint64_t key=0;const auto* entry=midi::storage::parsePresetTarget(row.target,key)?library.find(key):nullptr;
        return unresolved.count(row.routingID)!=0||!entry||!entry->available;
    }
    juce::String diagnostic(const Route& row)const
    {
        if(isUnresolvedPreset(row))return uiText ("Unknown or unavailable preset. Select the target again.", "Preset não identificado ou indisponível; selecione o destino novamente.");
        const auto& values=engine.routeDiagnostics();return row.listIndex>=0&&static_cast<std::size_t>(row.listIndex)<values.size()?translatedDiagnostic(values[static_cast<std::size_t>(row.listIndex)]):juce::String{};
    }
    static juce::String keyText(std::uint64_t key){juce::int64 signedKey;std::memcpy(&signedKey,&key,8);return juce::String(signedKey);}
    void rebuild(){
        std::set<std::uint32_t> current;for(const auto& row:mappings.routes())current.insert(row.routingID);
        for(auto it=unresolved.begin();it!=unresolved.end();)if(!current.count(*it))it=unresolved.erase(it);else ++it;
        engine.rebuild(mappings,unresolved);
    }
    void routeSaved(int index,bool destinationChosen)
    {
        const auto row=mappings.routeAt(index);if(destinationChosen)unresolved.erase(row.routingID);rebuild();
    }
    juce::Result validateForm(Route row)const
    {
        if(!row.enabled)return juce::Result::ok();row.hasRoutingID=true;row.recognizedDefinition=true;row.diagnostics.clear();
        const auto compiled=midi::storage::compileMidiRoute(row,engine.parameterTargets());
        if(!compiled.compiled)return juce::Result::fail(juce::String::fromUTF8("Confira o modo, o destino e o valor do mapeamento. ")+translatedDiagnostic(compiled.diagnostic));
        if(compiled.targetKind==midi::storage::TargetKind::action&&row.target!="tapTempo"&&row.target!="delayTapTempo")
            return juce::Result::fail(uiText ("Use the preset or previous/next preset modes to change presets.", "Para trocar presets, use os modos de preset ou preset anterior/próximo."));
        if(compiled.targetKind==midi::storage::TargetKind::parameter){
            const auto* target=engine.targetForKey(compiled.routing.route.target);if(!target)return juce::Result::fail(uiText ("MIDI target is missing.", "Destino MIDI ausente."));
            if(row.type.endsWith("_toggle")){float out=0;if(!midi::parameters::applyToggle(target->mapping,0.f,out))return juce::Result::fail(uiText ("Toggle requires an on/off parameter or a choice with two values.", "Alternar exige um parâmetro ligado/desligado ou enum com duas opções."));}
        }
        return juce::Result::ok();
    }
    juce::Result parseEditorValue(const Route& row,juce::String text,juce::var& value)const
    {
        text=text.trim().replaceCharacter(0x2212,'-').replaceCharacter(',','.');
        if(text.equalsIgnoreCase("yes")||text.equalsIgnoreCase("sim"))text="true";if(text.equalsIgnoreCase("no")||text.equalsIgnoreCase(juce::String::fromUTF8("não"))||text.equalsIgnoreCase("nao"))text="false";
        if(text.isEmpty())return juce::Result::fail(uiText ("Enter a mapping value.", "Informe o valor do mapeamento."));
        auto check=row;check.hasRoutingID=true;check.recognizedDefinition=true;check.value=text;check.diagnostics.clear();
        const auto compiled=midi::storage::compileMidiRoute(check,engine.parameterTargets());
        if(!compiled.compiled)return juce::Result::fail(uiText ("Invalid target value. ", "Valor inválido para o destino. ")+translatedDiagnostic(compiled.diagnostic));
        value=text;return juce::Result::ok();
    }
    juce::Result beginLearning(Route row,int editingIndex=-1,std::optional<double> capturedFrom=std::nullopt)
    {
        if(preserveUnsupportedState)return juce::Result::fail(uiText ("MIDI state from another version is preserved. Editing is unavailable.", "Estado MIDI de outra versão preservado; edição indisponível."));
        std::optional<std::uint32_t> routingID;
        bool keepStoredValue = false;
        if (editingIndex >= 0)
        {
            const auto selected = mappings.routeAt(editingIndex);
            const auto rows = mappings.routes();
            if (!selected.hasRoutingID || !selected.recognizedDefinition
                || std::count_if(rows.begin(), rows.end(), [&selected](const auto& item)
                   { return item.hasRoutingID && item.routingID == selected.routingID; }) != 1)
                return juce::Result::fail(uiText("Select a mapping with a unique MIDI ID.", "Selecione um mapeamento com um ID MIDI único."));
            routingID = selected.routingID;
            keepStoredValue = row.value.equalsWithSameType(selected.value);
        }
        row.hasRoutingID=true;row.recognizedDefinition=true;row.diagnostics.clear();
        if(row.type.endsWith("_value")&&row.value.toString().trim().isEmpty()){
            const auto* target=engine.targetForID(row.target);if(target){auto value=document.getValue(target->path);
                if(value.isVoid()){const auto* spec=catalog.find(target->path);value=spec&&spec->hasDeclaredDefault?juce::var(spec->defaultValue):
                    target->mapping.kind==midi::parameters::ParameterKind::boolean?juce::var(false):juce::var{};}row.value=value;}
        }
        else if (row.type.endsWith("_value") && row.value.isString() && !keepStoredValue)
        {
            const auto parsed = parseEditorValue(row, row.value.toString(), row.value);
            if (parsed.failed())
                return parsed;
        }
        auto valid=validateForm(row);if(valid.failed())return valid;
        const auto compiled=midi::storage::compileMidiRoute(row,engine.parameterTargets());if(!compiled.compiled)return juce::Result::fail(uiText ("MIDI Learn target is missing.", "Destino de aprendizado ausente."));
        midi::learn::LearnTarget target;target.target=compiled.routing.route.target;
        using Kind=midi::learn::TargetKind;
        if(compiled.targetKind==midi::storage::TargetKind::parameter){
            const auto* parameter=engine.targetForKey(target.target);target.kind=Kind::parameter;
            if(row.type.endsWith("_value")){target.kind=Kind::parameterValue;target.value=compiled.routing.route.value;}
            else if(row.type.endsWith("_gate"))target.kind=Kind::parameterGate;
            else if(row.type.endsWith("_toggle")||(parameter&&(parameter->mapping.kind==midi::parameters::ParameterKind::boolean
                ||(parameter->mapping.kind==midi::parameters::ParameterKind::enumeration&&parameter->mapping.enumCount==2))))target.kind=Kind::parameterToggle;
        }else if(compiled.targetKind==midi::storage::TargetKind::preset)target.kind=Kind::preset;
        else if(compiled.targetKind==midi::storage::TargetKind::presetStep){target.kind=Kind::presetIncrement;target.increment=compiled.routing.route.increment;}
        else if(compiled.targetKind==midi::storage::TargetKind::action)target.kind=Kind::action;
        cancelLearning();
        midi::learn::resetMidiLearn(learner,learner.options);
        learningTemplate=std::move(row);
        learningRoutingID=routingID;
        learningCapturedFrom=capturedFrom;
        midi::learn::beginMidiLearn(target,learner);
        return juce::Result::ok();
    }
    void cancelLearning()
    {
        cancelledPresses |= learningPresses;
        learningPresses.reset();
        learningRoutingID.reset();
        midi::learn::setMidiLearnActive(false,learner);
    }

    std::function<juce::Result(const midiHost::Entry&)> onLoadPreset;
    void loadedFile(const juce::File& file)
    {std::uint64_t key=0;if(library.addFile(file,key).wasOk())currentPreset=key;}
    ProcessResult process(const std::uint8_t* bytes,std::size_t size,double milliseconds)
    {
        ProcessResult result;
        if(!std::isfinite(milliseconds)||milliseconds<0.||milliseconds>=double(INT64_MAX)/48.)return result;
        const auto ticks=static_cast<std::int64_t>(milliseconds*48.);
        const bool capturedBeforeLearn = learner.active && learningCapturedFrom && milliseconds < *learningCapturedFrom;
        const bool cancelledRelease = updateLearningPresses(bytes,size,capturedBeforeLearn);
        const auto learned = capturedBeforeLearn || cancelledRelease ? midi::learn::LearnResult{}
                                                                  : midi::learn::processMidiLearn(bytes,size,ticks,learner);
        if(learned.complete){
            learningPresses.reset();
            const auto saved=commitLearned(learned,result.learnedIndex);
            if(saved.failed())result.error=saved.getErrorMessage();else result.learned=true;
        }
        const auto batch=engine.dispatch(bytes,size,learned.consumed);result.dispatch=batch.result;
        if(batch.overflow)result.error=juce::String::fromUTF8("Lote MIDI excedeu o limite de comandos.");
        for(const auto& item:batch.commands){const auto& command=item.command;juce::Result outcome=juce::Result::ok();
            if(command.type==midi::CommandType::setNormalizedValue||command.type==midi::CommandType::increment||command.type==midi::CommandType::toggle){
                bool changed=false;outcome=engine.applyParameter(command,document,&changed);if(outcome.wasOk()&&changed){++result.parametersChanged;result.editedAfterLastPreset=true;}
            }else if(command.type==midi::CommandType::preset){
                outcome=item.unresolvedPreset?juce::Result::fail(uiText ("Unknown MIDI preset. Select the target again.", "Preset MIDI não identificado. Escolha o destino novamente.")):loadPreset(command.target);
                if(outcome.wasOk()){++result.presetsChanged;result.editedAfterLastPreset=false;}
            }else if(command.type==midi::CommandType::presetIncrement){
                const auto next=library.stepped(currentPreset,command.increment);if(next&&(!currentPreset||*next!=*currentPreset)){
                    outcome=loadPreset(*next);if(outcome.wasOk()){++result.presetsChanged;result.editedAfterLastPreset=false;}
                }
            }else if(command.type==midi::CommandType::action){
                const auto action=midi::storage::originalActionName(static_cast<std::uint32_t>(command.target));
                // Original action-list subscribers were not established. The
                // native editor exposes only these two explicit Mac tap sinks.
                auto* tap=action=="tapTempo"?&globalTap:action=="delayTapTempo"?&delayTap:nullptr;
                if(tap){const auto event=dsp::timefx::tape::tap::tapGuiAtMilliseconds(*tap,static_cast<std::int64_t>(milliseconds));
                    if(event.publish){outcome=document.setValue(action=="tapTempo"?"/parameters:tapTempoBpm":"/parameters/fxParameters/delay:delayTempo",double(event.beatsPerMinute));if(outcome.wasOk()){++result.tapsChanged;result.editedAfterLastPreset=true;}}}
            }
            if(outcome.failed())result.error=outcome.getErrorMessage();
        }
        return result;
    }
    juce::ValueTree stateForSave()const
    {
        if(preserveUnsupportedState)return stateBase.createCopy();
        auto state=stateBase.isValid()?stateBase.createCopy():juce::ValueTree("midiState");state.setProperty("version",1,nullptr);
        for(int i=state.getNumChildren();--i>=0;)if(state.getChild(i).hasType("midiMap")||state.getChild(i).hasType("midiPresetCatalog")||state.getChild(i).hasType("unresolvedPresets"))state.removeChild(i,nullptr);
        state.appendChild(mappings.mapTree(),nullptr);state.appendChild(library.toTree(),nullptr);
        juce::ValueTree pending("unresolvedPresets");for(const auto id:unresolved){juce::ValueTree row("route");row.setProperty("id",juce::int64(id),nullptr);pending.appendChild(row,nullptr);}state.appendChild(pending,nullptr);
        if(currentPreset)state.setProperty("currentPresetKey",keyText(*currentPreset),nullptr);else state.removeProperty("currentPresetKey",nullptr);
        return state;
    }
    juce::MemoryBlock exportMappings()const
    {
        juce::ValueTree package("reloadedMidiMappings");package.setProperty("version",1,nullptr);package.appendChild(stateForSave(),nullptr);
        juce::MemoryOutputStream stream;package.writeToStream(stream);return stream.getMemoryBlock();
    }
    juce::Result importMappings(const void* data,std::size_t size)
    {
        if(!contracts::ValueTreePreflight(data,size).valid())return juce::Result::fail(uiText ("Invalid or incomplete MIDI mappings file.", "Arquivo de mapeamentos MIDI inválido ou truncado."));
        const auto tree=juce::ValueTree::readFromData(data,size);
        if(tree.hasType("reloadedMidiMappings")){
            if(!isExactStorageVersionOne(tree.getProperty("version",0)))return juce::Result::fail(uiText ("Unsupported MIDI mappings version.", "Versão de mapeamentos não suportada."));
            if(!tree.getChildWithName("midiState").isValid())return juce::Result::fail(juce::String::fromUTF8("Arquivo MIDI sem estado de mapeamentos."));
            const auto* selected=currentPreset?library.find(*currentPreset):nullptr;
            const auto selectedFile=selected?selected->file:juce::File{};
            const auto result=restoreState(tree.getChildWithName("midiState"));
            if(result.wasOk()){
                cancelLearning();
                currentPreset=selectedFile!=juce::File{}?library.keyForFile(selectedFile):library.uniqueName(document.getName());
            }
            return result;
        }
        midi::storage::MidiMapDocument imported;const auto result=imported.copyFromTree(tree);if(result.failed())return result;
        if(!imported.hasMap())return juce::Result::fail(uiText ("The file contains no MIDI mappings.", "O arquivo não contém mapeamentos MIDI."));
        mappings.copyFromTree(imported.mapTree());cancelLearning();markForeignPresets();preserveUnsupportedState=false;rebuild();return juce::Result::ok();
    }
private:
    static juce::String translatedDiagnostic(const juce::String& message)
    {
        if(message.isEmpty())return {};
        if(message.contains("externalID"))return uiText ("Parameter target is missing or ambiguous.", "Destino de parâmetro ausente ou ambíguo.");
        if(message.contains("routingID"))return uiText ("Mapping ID is missing or invalid.", "ID de mapeamento ausente ou inválido.");
        if(message.contains("routing type"))return uiText ("Unrecognized MIDI mode.", "Modo MIDI não reconhecido.");
        if(message.contains("definition"))return uiText ("Unrecognized mapping definition.", "Definição de mapeamento não reconhecida.");
        if(message.contains("range")||message.contains("byte"))return uiText ("MIDI channel or number is out of range.", "Canal ou número MIDI fora do intervalo.");
        if(message.contains("model value")||message.contains("normalized"))return uiText ("Value is incompatible with this parameter.", "Valor incompatível com o parâmetro.");
        if(message.contains("Preset target"))return uiText ("Select an available preset.", "Selecione um preset disponível.");
        if(message.contains("Preset increment"))return uiText ("The preset step requires a 32-bit integer.", "O passo de preset exige um número inteiro de 32 bits.");
        if(message.contains("action target"))return uiText ("Unrecognized MIDI action.", "Ação MIDI não reconhecida.");
        return message;
    }
    const contracts::ParameterCatalog& catalog;contracts::PresetDocument& document;
    MidiHostEngine engine;midi::storage::MidiMapDocument mappings;midiHost::PresetLibrary library;
    juce::File factoryRoot;std::vector<juce::File> factoryFiles;juce::ValueTree stateBase;
    std::set<std::uint32_t> unresolved;std::optional<std::uint64_t> currentPreset;bool preserveUnsupportedState=false;
    midi::learn::LearnState learner;Route learningTemplate;
    std::optional<std::uint32_t> learningRoutingID;
    std::optional<double> learningCapturedFrom;
    static constexpr unsigned keysPerMessageFamily = 16 * 128;
    std::bitset<2 * keysPerMessageFamily> learningPresses, cancelledPresses;
    dsp::timefx::tape::tap::GuiTapState globalTap,delayTap;
    bool updateLearningPresses(const std::uint8_t* bytes,std::size_t size,bool capturedBeforeLearn)
    {
        if (!bytes || size != 3 || bytes[1] >= 128 || bytes[2] >= 128)
            return false;
        const unsigned family = bytes[0] & 0xf0;
        if (family != 0x80 && family != 0x90 && family != 0xb0)
            return false;
        const auto key = (bytes[0] & 15) * 128u + bytes[1] + (family == 0xb0 ? keysPerMessageFamily : 0u);
        const bool released = family == 0x80 || bytes[2] == 0;
        if (capturedBeforeLearn)
        {
            if (!learningPresses.test(key))
                cancelledPresses.set(key,!released);
            return false;
        }
        const bool cancelledRelease = released && cancelledPresses.test(key);
        cancelledPresses.reset(key);
        if (learner.active)
            learningPresses.set(key,!released);
        // The live router still receives every release, including this one.
        return cancelledRelease;
    }
    void markForeignPresets(){unresolved.clear();for(const auto& row:mappings.routes()){const auto* type=midi::storage::findMidiType(row.type);if(type&&type->targetKind==midi::storage::TargetKind::preset&&row.hasRoutingID)unresolved.insert(row.routingID);}}
    juce::Result restoreState(const juce::ValueTree& state)
    {
        // SessionState has already decoded supported envelopes. A surviving
        // marker is opaque, even if other fields resemble a valid legacy state.
        if(state.isValid()&&(state.hasProperty("storageVersion")||!state.hasType("midiState")||!isExactStorageVersionOne(state.getProperty("version",0))))return juce::Result::fail(uiText ("MIDI state is from another version.", "Estado MIDI de outra versão."));
        midiHost::PresetLibrary nextLibrary;auto result=nextLibrary.configure(factoryRoot,state.getChildWithName("midiPresetCatalog"));if(result.failed())return result;
        result=nextLibrary.reconcile(factoryFiles);if(result.failed())return result;
        midi::storage::MidiMapDocument nextMap;const auto map=state.isValid()?state.getChildWithName("midiMap"):juce::ValueTree("midiMap");
        if(!map.isValid())return juce::Result::fail(uiText ("MIDI state has no mappings list.", "Estado MIDI sem lista de mapeamentos."));result=nextMap.copyFromTree(map);if(result.failed())return result;
        std::set<std::uint32_t> nextUnresolved;for(const auto& child:state.getChildWithName("unresolvedPresets")){
            const auto value=child.getProperty("id").toString();std::uint64_t id=0;if(!midi::storage::parsePresetTarget(value,id)||id>UINT32_MAX)return juce::Result::fail(uiText ("Invalid unresolved MIDI ID.", "ID MIDI pendente inválido."));nextUnresolved.insert(static_cast<std::uint32_t>(id));}
        std::optional<std::uint64_t> nextCurrent;std::uint64_t key=0;if(midi::storage::parsePresetTarget(state.getProperty("currentPresetKey").toString(),key)&&nextLibrary.find(key))nextCurrent=key;
        library=std::move(nextLibrary);mappings.copyFromTree(nextMap.mapTree());unresolved=std::move(nextUnresolved);currentPreset=nextCurrent;stateBase=state.createCopy();preserveUnsupportedState=false;rebuild();return juce::Result::ok();
    }
    juce::Result loadPreset(std::uint64_t key)
    {
        const auto* found=library.find(key);if(!found||!found->available)return juce::Result::fail(uiText ("MIDI preset is unavailable.", "Preset MIDI não está disponível."));
        const auto entry=*found;const auto result=onLoadPreset?onLoadPreset(entry):document.load(entry.file);if(result.wasOk())currentPreset=key;return result;
    }
    juce::Result commitLearned(const midi::learn::LearnResult& result,int& index)
    {
        const auto editID = std::exchange(learningRoutingID,std::nullopt);
        midi::storage::MidiMapDocument next;auto status=next.copyFromTree(mappings.mapTree());if(status.failed())return status;
        int editedIndex = -1;
        for(int i=next.numRoutes();--i>=0;){
            const auto row=next.routeAt(i);
            if (editID && row.hasRoutingID && row.routingID == *editID)
            {
                editedIndex = i;
                continue;
            }
            const auto compiled=midi::storage::compileMidiRoute(row,engine.parameterTargets());if(!compiled.compiled)continue;
            bool remove=false;for(unsigned n=0;n<result.removalCount;++n)remove=remove||midi::learn::matchesLearnRemoval(compiled.routing,result.removals[n]);
            if(remove){status=next.removeRouteAt(i);if(status.failed())return status;if(i<editedIndex)--editedIndex;}}
        Route row=learningTemplate;const auto ordinal=static_cast<unsigned>(result.candidate.type);
        if(ordinal==0||ordinal>midi::storage::midiTypes().size())return juce::Result::fail(uiText ("Learned MIDI type is outside the supported schema.", "Tipo MIDI aprendido fora do esquema."));
        row.type=midi::storage::midiTypes()[ordinal-1].id;row.midiChannel=result.candidate.channel;
        // Source model setter validates both intProperty bytes in[0,127].
        // Classifier sentinel255 therefore becomes127 when persisting a new
        // learned row. Raw imported rows are preserved by the storage layer.
        row.data1=int(midi::storage::clampOriginalMidiInteger(result.candidate.data1,0,127));
        row.data2=int(midi::storage::clampOriginalMidiInteger(result.candidate.data2,0,127));
        if(!editID && row.type.endsWith("preset_inc"))row.value=result.candidate.increment;
        std::uint32_t id=0;
        if (editID)
        {
            id = *editID;
            const auto before = next.routeAt(editedIndex);
            juce::NamedValueSet fields;
            if (row.enabled != before.enabled) fields.set("enabled",row.enabled);
            if (row.type != before.type) fields.set("type",row.type);
            if (row.target != before.target) fields.set("target",row.target);
            if (row.midiChannel != before.midiChannel) fields.set("midiChannel",row.midiChannel);
            if (row.data1 != before.data1) fields.set("data1",row.data1);
            if (result.candidate.data2 == 255 && before.data2 == 255 && midi::storage::isValidMidiData2(row.type,255))
                row.data2 = before.data2;
            if (row.data2 != before.data2) fields.set("data2",row.data2);
            if (!row.value.equalsWithSameType(before.value)) fields.set("value",row.value);
            status = next.patchRoute(id,fields);
        }
        else
        {
            if (next.numRoutes()>=100)
                return juce::Result::fail(uiText("The limit of 100 MIDI mappings has been reached.","Limite de 100 mapeamentos MIDI atingido."));
            status=next.nextUnusedRoutingID(1,id);
            if(status.wasOk())status=next.appendRoute(id,row);
            editedIndex=next.numRoutes()-1;
        }
        if(status.failed())return status;
        status=mappings.copyFromTree(next.mapTree());if(status.failed())return status;unresolved.erase(id);index=editedIndex;rebuild();return juce::Result::ok();
    }
};
}
