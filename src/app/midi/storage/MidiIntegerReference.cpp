#include "RecoveredMidiInteger.hpp"
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#ifdef MIDI_INTEGER_REFERENCE_X86
#include "../../../dsp/ReviewedPeImage.hpp"
#endif

namespace {
using Integer=std::int64_t;
struct Range { std::uintptr_t operations=0; Integer minimum,maximum; };
struct Variant { std::uintptr_t operations; Integer integer; };
struct Observation { Integer integer; std::uint64_t operations; std::uint32_t destroyed,accepted; };
static_assert(sizeof(Range)==24&&sizeof(Variant)==16&&sizeof(Observation)==24);
constexpr std::uint64_t sourceInt64Operations=0x145c808c0ull;
std::uint32_t random(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
Integer randomInteger(std::uint32_t& s){const std::uint64_t bits=(std::uint64_t(random(s))<<32)|random(s);Integer result;std::memcpy(&result,&bits,sizeof(result));return result;}
#ifdef MIDI_INTEGER_REFERENCE_X86
std::uint32_t destroyed=0;
Integer __attribute__((ms_abi)) int64Value(const Integer* integer) { return *integer; }
void __attribute__((ms_abi)) destroyInteger(Integer*) { ++destroyed; }
#endif
}

int main(int argc,char** argv){try{
    if(argc!=3)throw std::runtime_error("PE output");
#ifdef MIDI_INTEGER_REFERENCE_X86
    // Only the reviewed 109-byte callback. Its two indirect calls use the
    // explicit local int64 read/destructor shims below, never PE imports.
    const reloaded::oracle::Region regions[]{{0x14194b9b0,109,true}};
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,1);
    using Callback=std::uint8_t(__attribute__((ms_abi))*)(const Range*,Variant*);
    std::array<std::uintptr_t,12> operations{};
    operations[3]=reinterpret_cast<std::uintptr_t>(&int64Value);
    operations[11]=reinterpret_cast<std::uintptr_t>(&destroyInteger);
#endif
    std::ofstream out(argv[2],std::ios::binary);std::uint32_t values=0;
    const auto emit=[&](Integer input,Integer minimum,Integer maximum){
        Observation result{};
#ifdef MIDI_INTEGER_REFERENCE_X86
        Range range{0,minimum,maximum};
        Variant variant{reinterpret_cast<std::uintptr_t>(operations.data()),input};
        destroyed=0;
        result.accepted=reinterpret_cast<Callback>(0x14194b9b0)(&range,&variant);
        result.destroyed=destroyed;result.operations=variant.operations;result.integer=variant.integer;
        if(result.operations!=sourceInt64Operations||result.destroyed!=1||result.accepted!=1)
            throw std::runtime_error("Unexpected original variant mutation/acceptance");
#else
        result.integer=reloaded::midi::storage::clampOriginalMidiInteger(input,minimum,maximum);
        result.operations=sourceInt64Operations;result.destroyed=1;result.accepted=1;
#endif
        const std::array<Integer,3> source{input,minimum,maximum};
        out.write(reinterpret_cast<const char*>(source.data()),sizeof(source));
        out.write(reinterpret_cast<const char*>(&result),sizeof(result));++values;
    };
    const std::array<std::array<Integer,2>,4> bounds{{{{0,127}},{{0,15}},{{0,4294967295ll}},
        {{std::numeric_limits<Integer>::min(),std::numeric_limits<Integer>::max()}}}};
    for(const auto& range:bounds){
        for(Integer input=-256;input<=511;++input)emit(input,range[0],range[1]);
        for(Integer input:{std::numeric_limits<Integer>::min(),std::numeric_limits<Integer>::min()+1,
                -4294967296ll,-1ll,0ll,1ll,14ll,15ll,16ll,126ll,127ll,128ll,254ll,255ll,256ll,
                4294967294ll,4294967295ll,4294967296ll,
                std::numeric_limits<Integer>::max()-1,std::numeric_limits<Integer>::max()})
            emit(input,range[0],range[1]);
    }
    std::uint32_t seed=0xfbc84971;
    for(unsigned i=0;i<65536;++i){const auto input=randomInteger(seed);auto lower=randomInteger(seed),upper=randomInteger(seed);
        // Include both ordered and reversed bounds; this qualifies the actual
        // upper-first branch order, without requiring a std::clamp precondition.
        emit(input,lower,upper);
    }
    if(!out)throw std::runtime_error("Output");
    std::cout<<"values="<<values<<" callback_only_int64_var_shims\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
