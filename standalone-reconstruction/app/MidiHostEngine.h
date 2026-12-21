#pragma once
#include "../contracts/RecoveredState.h"
#include "midi/storage/CompileMidiRoute.hpp"
#include <cstdlib>
#include <cmath>
#include <set>

namespace reloaded::app {
// Message-thread adapter. Core routing and parameter arithmetic are recovered;
// this class owns the Mac target table and defers host side effects until the
// complete command batch has been copied out of the router.
class MidiHostEngine {
public:
    using Target=midi::storage::MidiParameterTarget;
    struct HostCommand {midi::Command command;bool unresolvedPreset=false;};
    struct Batch {midi::DispatchResult result;std::vector<HostCommand> commands;bool overflow=false;};
    void configure(const contracts::ParameterCatalog& catalog)
    {
        targets.clear();defaults.clear();
        for(const auto& spec:catalog.parameters())if(spec.midiEnabled){
            midi::parameters::ParameterMapping mapping;
            using Kind=midi::parameters::ParameterKind;
            mapping.minimum=static_cast<float>(spec.minimum);mapping.maximum=static_cast<float>(spec.maximum);
            mapping.step=static_cast<float>(spec.step);mapping.skew=static_cast<float>(spec.skew);
            if(spec.type=="doubleProperty")mapping.kind=Kind::continuous;
            else if(spec.type=="intProperty")mapping.kind=Kind::integer;
            else if(spec.type=="boolProperty")mapping.kind=Kind::boolean;
            else if(spec.type=="enumProperty"){
                mapping.kind=Kind::enumeration;mapping.enumCount=static_cast<std::uint32_t>(spec.enumValues.size());
                for(std::size_t i=0;i<spec.enumValues.size();++i)if(spec.enumValues[i].first!=juce::String(static_cast<int>(i)))mapping.kind=Kind::unsupported;
            }
            targets.push_back({spec.externalID,spec.path,static_cast<std::uint32_t>(targets.size()),mapping});
            // Session-only values can be absent in a preset. The declared
            // model default applies; the source metronome bool has a misspelled
            // default and its qualified numeric constructor starts stopped.
            defaults.push_back(spec.hasDeclaredDefault?juce::var(spec.defaultValue):
                mapping.kind==Kind::boolean?juce::var(false):juce::var{});
        }
    }
    const std::vector<Target>& parameterTargets()const noexcept{return targets;}
    const Target* targetForID(const juce::String& id)const noexcept
    {for(const auto& target:targets)if(target.id==id)return &target;return nullptr;}
    const Target* targetForKey(std::uint64_t key)const noexcept
    {return key<targets.size()?&targets[static_cast<std::size_t>(key)]:nullptr;}
    void rebuild(const midi::storage::MidiMapDocument& map,const std::set<std::uint32_t>& unresolvedPresetRoutes={})
    {
        routes.clear();presetBindings.clear();diagnostics.clear();const auto rows=map.routes();routes.reserve(rows.size());diagnostics.resize(rows.size());
        std::set<std::uint32_t> duplicateIDs,seen;
        for(const auto& row:rows)if(row.hasRoutingID&&!seen.insert(row.routingID).second)duplicateIDs.insert(row.routingID);
        for(std::size_t i=0;i<rows.size();++i){
            auto compiled=midi::storage::compileMidiRoute(rows[i],targets);
            if(duplicateIDs.count(rows[i].routingID)){
                diagnostics[i]=juce::String::fromUTF8("ID repetido: corrija o mapeamento antes de ativá-lo.");continue;
            }
            if(!compiled.compiled){diagnostics[i]=compiled.diagnostic;continue;}
            if(compiled.targetKind==midi::storage::TargetKind::preset){
                const bool unresolved=unresolvedPresetRoutes.count(rows[i].routingID)!=0;
                presetBindings.push_back({compiled.routing.route.target,unresolved});
                // A private host ticket keeps equal decimal IDs from foreign
                // and local catalogs distinguishable. Source strings are not
                // rewritten, and the original64bits are restored after dispatch.
                compiled.routing.route.target=presetBindings.size();
                if(unresolved)diagnostics[i]=juce::String::fromUTF8("Preset não identificado; selecione o destino novamente.");
            }
            routes.push_back(compiled.routing);
        }
    }
    const std::vector<juce::String>& routeDiagnostics()const noexcept{return diagnostics;}
    std::size_t compiledRoutes()const noexcept{return routes.size();}
    Batch dispatch(const std::uint8_t* bytes,std::size_t size,bool learnedMessage=false)const
    {
        Batch batch;batch.commands.reserve(routes.size());midi::DispatchOptions options;options.learnedMessage=learnedMessage;
        batch.result=midi::dispatchMidiMessage(routes.data(),routes.size(),bytes,size,options,
            [](void* context,const midi::Command& command)noexcept{
                auto& out=*static_cast<Batch*>(context);
                if(out.commands.size()<out.commands.capacity())out.commands.push_back({command,false});else out.overflow=true;
            },&batch);
        for(auto& entry:batch.commands)if(entry.command.type==midi::CommandType::preset){
            const auto ticket=entry.command.target;
            if(ticket==0||ticket>presetBindings.size()){entry.unresolvedPreset=true;continue;}
            const auto& binding=presetBindings[static_cast<std::size_t>(ticket-1)];
            entry.command.target=binding.key;entry.unresolvedPreset=binding.unresolved;
        }
        return batch;
    }
    juce::Result applyParameter(const midi::Command& command,contracts::PresetDocument& document,bool* changed=nullptr)const
    {
        if(changed)*changed=false;
        const auto* target=targetForKey(command.target);
        if(target==nullptr)return juce::Result::fail(juce::String::fromUTF8("Destino MIDI não encontrado."));
        float output=0.f,current=0.f;bool accepted=false;
        if(command.type==midi::CommandType::setNormalizedValue)
            accepted=midi::parameters::applyNormalized(target->mapping,command.value,output);
        else {
            auto value=document.getValue(target->path);if(value.isVoid())value=defaults[static_cast<std::size_t>(command.target)];
            if(!readNumber(value,current))return juce::Result::fail(juce::String::fromUTF8("Valor atual inválido para MIDI."));
            if(command.type==midi::CommandType::increment)accepted=midi::parameters::applyIncrement(target->mapping,current,command.increment,output);
            else if(command.type==midi::CommandType::toggle)accepted=midi::parameters::applyToggle(target->mapping,current,output);
        }
        if(!accepted)return juce::Result::fail(juce::String::fromUTF8("Este parâmetro não aceita o comando MIDI selecionado."));
        auto previous=document.getValue(target->path);if(previous.isVoid())previous=defaults[static_cast<std::size_t>(command.target)];
        double previousNumber=0.;if(readDouble(previous,previousNumber)&&previousNumber==double(output))return juce::Result::ok();
        if(changed)*changed=true;
        using Kind=midi::parameters::ParameterKind;
        if(target->mapping.kind==Kind::boolean)return document.setValue(target->path,output!=0.f);
        if(target->mapping.kind==Kind::integer||target->mapping.kind==Kind::enumeration)
            return document.setValue(target->path,static_cast<juce::int64>(output));
        return document.setValue(target->path,static_cast<double>(output));
    }
    static bool readNumber(const juce::var& value,float& output)
    {
        double number=0.;if(!readDouble(value,number))return false;output=static_cast<float>(number);return std::isfinite(output);
    }
    static bool readDouble(const juce::var& value,double& output)
    {
        if(value.isVoid())return false;const auto text=value.toString().trim();
        if(text.equalsIgnoreCase("true")){output=1.;return true;}if(text.equalsIgnoreCase("false")){output=0.;return true;}
        const auto* begin=text.toRawUTF8();char* end=nullptr;const double number=std::strtod(begin,&end);
        if(end==begin||*end!=0||!std::isfinite(number))return false;
        output=number;return true;
    }
private:
    std::vector<Target> targets;
    std::vector<juce::var> defaults;
    std::vector<midi::Routing> routes;
    struct PresetBinding {std::uint64_t key;bool unresolved;};
    std::vector<PresetBinding> presetBindings;
    std::vector<juce::String> diagnostics;
};
}
