#pragma once
// Test-only normal965a cold-store table, independently expressed as byte
// writes over the pinned OWN layout. Never calls the production seed/setter.
// Columns are final mode,steps,target,current,increment, not default metadata.
#include "RecoveredMacLeadColdOwner.hpp"
#include <array>
#include <cstring>

namespace ownedLeadColdExpected {
using State=reloaded::dsp::amps::mac::LeadPreparedMixerState;
struct Node {unsigned mode,steps;std::uint32_t target,current,increment;};
inline constexpr Node external[]{
    {0,96,0x3e99999a,0x3e99999a,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3e800000,0x3f000000,0xbe800000},{2,0,0,0,0x80000000},
    {2,0,0x3f800000,0x3f800000,0},{2,0,0x3f800000,0x3f800000,0},
    {2,0,0,0,0},{0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0,0,0}};
inline constexpr Node mono[]{
    {0,0,0x3e99999a,0x3e99999a,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{2,0,0x3f800000,0x3f800000,0},
    {2,0,0x3f800000,0x3f800000,0},{2,0,0,0,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0,0,0}};
inline constexpr Node front[]{
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{1,0,0,0,0},{1,0,0,0,0},{1,0,0,0,0}};
inline constexpr Node back[]{
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0},
    {0,0,0x3f000000,0x3f000000,0},{0,0,0x3f000000,0x3f000000,0}};
inline constexpr Node audio[]{
    {0,0,0,0,0x80000000},{2,0,0,0,0x80000000},
    {0,0,0,0,0x80000000},{2,0,0,0,0x80000000},
    {0,0,0xc0a00000,0,0xc0a00000},{2,0,0,0,0}};
struct Write {unsigned offset,size;std::uint32_t value;};
struct Table {
    std::array<Write,768> writes{};unsigned count=0;
    constexpr void put(unsigned offset,unsigned size,std::uint32_t value){writes[count++]={offset,size,value};}
    constexpr void node(unsigned base,Node n){
        put(base,4,n.mode);put(base+40,4,n.target);put(base+44,1,1);
        put(base+48,4,n.steps);put(base+52,4,0);put(base+56,4,n.increment);put(base+60,4,n.current);
    }
    template<unsigned N>constexpr void group(unsigned base,const Node(&nodes)[N]){for(unsigned i=0;i<N;++i)node(base+64*i,nodes[i]);}
    constexpr void words(unsigned base,unsigned count,std::uint32_t value){for(unsigned i=0;i<count;++i)put(base+4*i,4,value);}
};
inline constexpr Table table=[] {
    Table t;
    t.group(0,external);t.group(832,mono);t.group(1600,mono);
    t.group(2368,front);t.group(2880,front);t.group(3392,back);t.group(3648,back);t.group(3904,audio);
    // Delivered Raw8/postGain, Raw4/preGain/postGain: exactly120B.
    for(unsigned base:{4344u,4404u}){t.words(base,5,0x3f000000);t.words(base+20,4,0);}
    for(unsigned base:{4380u,4440u}){t.words(base,4,0x3f000000);t.words(base+16,2,0);}
    t.put(4464,4,0x3ee4b3b6);t.put(4468,4,0x40fe2f60);
    t.put(4472,4,0x3ecbd4b4);t.put(4476,4,0x40e28aec);
    for(unsigned base:{4480u,4496u,4512u}){
        t.put(base,4,0x473b8000);t.put(base+4,4,0x41a00000);
        t.put(base+8,4,0x473b8000);t.put(base+12,4,0x42c80000);
    }
    t.words(4528,6,0);t.words(16104,6,0);t.words(22368,6,0);
    t.put(4288,4,0x473b8000);t.put(4292,4,0x42480000);
    t.put(4296,4,0x473b8000);t.put(4300,4,0x42480000);
    t.words(4304,8,0);t.put(4336,1,0); // fades,requested,current,pending;opaque3 stay.
    t.words(22904,3,0); // writeIndex,delaySamples,delayedBranch;history512 stays.
    return t;
}();
inline constexpr auto mask=[] {
    std::array<unsigned char,sizeof(State)> m{};
    for(unsigned k=0;k<table.count;++k){const auto w=table.writes[k];for(unsigned j=0;j<w.size;++j)++m[w.offset+j];}return m;
}();
inline constexpr unsigned writtenBytes=[] {unsigned n=0;for(auto b:mask){if(b>1)return 0u;n+=b;}return n;}();
static_assert(sizeof(State)==22920&&writtenBytes==1992&&table.count==549);
inline void seed(State& state){
    auto* bytes=reinterpret_cast<unsigned char*>(&state);
    for(unsigned i=0;i<table.count;++i){const auto w=table.writes[i];std::memcpy(bytes+w.offset,&w.value,w.size);}
}
} // namespace ownedLeadColdExpected
