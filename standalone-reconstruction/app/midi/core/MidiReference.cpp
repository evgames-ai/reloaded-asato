#include "MidiCase.hpp"
#include "../../../dsp/ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::midi;
using namespace reloaded::midi::reference;
namespace {
#ifdef MIDI_REFERENCE_X86
struct Listener {std::array<void*,13>* vtable;Output* output;};
void __attribute__((ms_abi)) onValue(Listener* l,const std::uint32_t* target,float value){Command c;c.target=*target;c.value=value;collect(l->output,c);}
void __attribute__((ms_abi)) onIncrement(Listener* l,const std::uint32_t* target,std::int32_t amount){Command c;c.type=CommandType::increment;c.target=*target;c.increment=amount;collect(l->output,c);}
void __attribute__((ms_abi)) onToggle(Listener* l,const std::uint32_t* target){Command c;c.type=CommandType::toggle;c.target=*target;collect(l->output,c);}
void __attribute__((ms_abi)) onPreset(Listener* l,const std::uint64_t* key){Command c;c.type=CommandType::preset;c.target=*key;collect(l->output,c);}
void __attribute__((ms_abi)) onPresetIncrement(Listener* l,std::int32_t amount){Command c;c.type=CommandType::presetIncrement;c.increment=amount;collect(l->output,c);}
bool __attribute__((ms_abi)) onAction(Listener* l,std::uint32_t target){Command c;c.type=CommandType::action;c.target=target;collect(l->output,c);return true;}

void initializeTypeGroups(){
    // Literal values and order from reviewed initializers, not execution of
    // their allocator/TLS/startup paths. Only caller-owned BSS fixtures change.
    static constexpr std::array<std::uint32_t,13> parameters{{1,2,3,4,5,6,10,11,12,13,17,18,19}};
    static constexpr std::array<std::uint32_t,3> presets{{14,7,20}},actions{{16,9,22}};
    const auto page=std::uintptr_t(sysconf(_SC_PAGESIZE));
    const auto first=std::uintptr_t(0x14624fcb0)&~(page-1);
    const auto end=(std::uintptr_t(0x14624fdb8)+page-1)&~(page-1);
    if(mprotect(reinterpret_cast<void*>(first),end-first,PROT_READ|PROT_WRITE))throw std::runtime_error("Cannot prepare owned type-group fixture");
    const auto set=[](std::uint64_t at,const auto& values){
        const std::array<const std::uint32_t*,3> vector{{values.data(),values.data()+values.size(),values.data()+values.size()}};
        std::memcpy(reinterpret_cast<void*>(at),vector.data(),sizeof vector);
    };
    set(0x14624fce0,parameters);set(0x14624fd40,presets);set(0x14624fda0,actions);
    if(mprotect(reinterpret_cast<void*>(first),end-first,PROT_READ))throw std::runtime_error("Cannot finalize type-group fixture");
}

Output original(Case& packet){
    Output output;
    std::array<void*,13> vtable{};
    vtable[2]=reinterpret_cast<void*>(&onValue);vtable[3]=reinterpret_cast<void*>(&onIncrement);
    vtable[4]=reinterpret_cast<void*>(&onToggle);vtable[5]=reinterpret_cast<void*>(&onPreset);
    vtable[6]=reinterpret_cast<void*>(&onPresetIncrement);vtable[7]=reinterpret_cast<void*>(&onAction);
    Listener listener{&vtable,&output};Listener* listenerPointer=&listener;
    alignas(16)std::array<std::uint8_t,0x48> router{};
    std::array<std::uint8_t,0x60> learner{};
    learner[0x59]=packet.continueAfterHandled;
    // Only the original learner's inactive 37-byte path is mapped. All timed
    // learning/allocating paths are unavailable to this arithmetic harness.
    if(learner[8])throw std::runtime_error("Active learner is outside this oracle");
    const auto put=[&](std::size_t at,const auto& value){std::memcpy(router.data()+at,&value,sizeof value);};
    const std::array<Listener**,3> listeners{{&listenerPointer,&listenerPointer+1,&listenerPointer+1}};
    std::memcpy(router.data(),listeners.data(),sizeof listeners);
    const auto learnerPointer=learner.data();put(0x18,learnerPointer);router[0x40]=packet.threshold;
    std::array<std::uintptr_t,4> vector{{reinterpret_cast<std::uintptr_t>(router.data()),reinterpret_cast<std::uintptr_t>(packet.routes.data()),reinterpret_cast<std::uintptr_t>(packet.routes.data()+packet.routeCount),reinterpret_cast<std::uintptr_t>(packet.routes.data()+packet.routeCount)}};
    const auto vectorPointer=vector.data();put(0x20,vectorPointer);
    using Dispatch=bool(__attribute__((ms_abi))*)(void*,const std::uint8_t*,std::uint32_t);
    const auto dispatch=reinterpret_cast<Dispatch>(0x14212ac60);
    const auto* bytes=packet.nullBytes?nullptr:packet.bytes.data();
    output.handled=dispatch(router.data(),bytes,packet.byteCount);
    if(!packet.continueAfterHandled)output.matchedRoutes=output.handled;
    else{
        Output discard;listener.output=&discard;
        for(unsigned i=0;i<packet.routeCount;++i){
            discard=Output{};
            vector[1]=reinterpret_cast<std::uintptr_t>(&packet.routes[i]);vector[2]=vector[1]+sizeof(Routing);vector[3]=vector[2];
            output.matchedRoutes+=dispatch(router.data(),bytes,packet.byteCount);
        }
    }
    return output;
}
#endif
}

int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: MidiReference PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);
    if(input.size()%sizeof(Case))throw std::runtime_error("Bad corpus size");
#ifdef MIDI_REFERENCE_X86
    static constexpr reloaded::oracle::Region regions[]{
        // Tables share text pages: finalize R tables before RX function ranges.
        {0x14212a31c,36,false},{0x14212a650,28,false},{0x14212afb0,24,false},
        {0x145cdf824,4,false},{0x145cdfba0,4,false},
        {0x14624fcb0,0x108,false,true},
        {0x142125dd0,63,true},{0x142125e20,60,true},
        {0x142127d80,92,true},{0x142127df0,68,true},{0x142127e40,79,true},
        {0x142127ea0,77,true},{0x142127f00,103,true},{0x142127f70,103,true},
        {0x14212a0a0,633,true},{0x14212a430,544,true},{0x14212ac60,848,true},
        {0x14214d760,37,true}
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));initializeTypeGroups();
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t at=0;at<input.size();at+=sizeof(Case)){
        Case packet;std::memcpy(&packet,input.data()+at,sizeof packet);
        if(packet.routeCount>maximumRoutes||packet.byteCount>packet.bytes.size())throw std::runtime_error("Corpus bounds refused");
        const auto before=packet;
#ifdef MIDI_REFERENCE_X86
        auto output=original(packet);
#else
        Output output;
        DispatchOptions options;options.ccThreshold=packet.threshold;options.continueAfterHandled=packet.continueAfterHandled;
        const auto result=dispatchMidiMessage(packet.routes.data(),packet.routeCount,packet.nullBytes?nullptr:packet.bytes.data(),packet.byteCount,options,&collect,&output);
        output.handled=result.handled;output.matchedRoutes=static_cast<std::uint32_t>(result.matchedRoutes);
        if(output.commandCount!=result.commandCount)throw std::runtime_error("Portable collection count mismatch");
#endif
        output.mutatedInputs=std::memcmp(&packet,&before,sizeof packet)!=0;
        out.write(reinterpret_cast<const char*>(&output),sizeof output);
    }
    if(!out)throw std::runtime_error("Output failed");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
