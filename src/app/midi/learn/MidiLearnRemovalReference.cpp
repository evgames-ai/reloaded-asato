#include "RecoveredMidiLearn.hpp"
#include "../../../dsp/ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::midi;
using namespace reloaded::midi::learn;
struct RemovalCase {Routing routing;RemovalRule rule;};
static_assert(sizeof(RemovalCase)==64);
namespace {
#ifdef MIDI_LEARN_REFERENCE_X86
void initializeGroups(){
    static constexpr std::array<std::uint32_t,13> parameters{{1,2,3,4,5,6,10,11,12,13,17,18,19}};
    static constexpr std::array<std::uint32_t,9> cc{{1,2,3,4,5,6,7,8,9}};
    static constexpr std::array<std::uint32_t,7> notes{{10,11,12,13,14,15,16}};
    static constexpr std::array<std::uint32_t,6> pc{{17,18,19,20,21,22}};
    static constexpr std::array<std::uint32_t,3> pairs{{11,4,18}},values{{6,13,19}},increments{{15,8,21}},presets{{14,7,20}},actions{{16,9,22}};
    const auto page=std::uintptr_t(sysconf(_SC_PAGESIZE));const auto first=std::uintptr_t(0x14624fc80)&~(page-1);
    if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Cannot prepare groups");
    const auto set=[](std::uint64_t at,const auto& a){const std::array<const std::uint32_t*,3> v{{a.data(),a.data()+a.size(),a.data()+a.size()}};std::memcpy(reinterpret_cast<void*>(at),v.data(),sizeof v);};
    set(0x14624fce0,parameters);set(0x14624fc80,cc);set(0x14624fcc8,notes);set(0x14624fd88,pc);
    set(0x14624fcb0,pairs);set(0x14624fd70,values);set(0x14624fd28,increments);set(0x14624fd40,presets);set(0x14624fda0,actions);
    if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ))throw std::runtime_error("Cannot finalize groups");
}
bool original(const RemovalCase& c){
    const auto& r=c.rule;
    if(r.kind==RemovalKind::presetKey || r.kind==RemovalKind::actionId){
        if(r.kind==RemovalKind::presetKey && !r.target)return false;
        if(r.kind==RemovalKind::actionId && !static_cast<std::uint32_t>(r.target))return false;
        const std::array<std::uint64_t,2> closure{{0,r.kind==RemovalKind::presetKey?r.target:static_cast<std::uint32_t>(r.target)}};
        using Predicate=bool(__attribute__((ms_abi))*)(const void*,const Routing*);
        return reinterpret_cast<Predicate>(r.kind==RemovalKind::presetKey?0x1421281b0:0x142128280)(closure.data(),&c.routing);
    }
    using Predicate=bool(__attribute__((ms_abi))*)(void*,const Routing*,const std::int32_t*,std::uint32_t,std::uint8_t,std::uint8_t,float,std::int32_t);
    const auto predicate=reinterpret_cast<Predicate>(0x142128a70);
    if(!r.typeMask)return predicate(nullptr,&c.routing,&r.parameter,0,r.channel,r.number,r.value,r.increment);
    for(unsigned type=1;type<32;++type)if((r.typeMask&(1u<<type)) && predicate(nullptr,&c.routing,&r.parameter,type,r.channel,r.number,r.value,r.increment))return true;
    return false;
}
#endif
}
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: MidiLearnRemovalReference PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);if(input.size()%sizeof(RemovalCase))throw std::runtime_error("Bad input size");
#ifdef MIDI_LEARN_REFERENCE_X86
    static constexpr reloaded::oracle::Region regions[]{
        {0x145cdfba0,4,false},{0x14624fc80,0x138,false,true},
        {0x1421281b0,78,true},{0x142128280,107,true},
        {0x142128a70,344,true},{0x142129410,157,true}
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));initializeGroups();
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t at=0;at<input.size();at+=sizeof(RemovalCase)){
        RemovalCase c;std::memcpy(&c,input.data()+at,sizeof c);
#ifdef MIDI_LEARN_REFERENCE_X86
        const std::uint32_t result=original(c);
#else
        const std::uint32_t result=matchesLearnRemoval(c.routing,c.rule);
#endif
        output.write(reinterpret_cast<const char*>(&result),4);
    }
    if(!output)throw std::runtime_error("Output failed");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
