#pragma once
#include "ColdChorusCase.hpp"
#include <cstdlib>
#include <utility>
#include <sys/mman.h>
#include <unistd.h>
namespace reloaded::dsp::mod::cold_reference {
// Fixed owned storage. The original allocation implementations are never
// admitted: only two12-byte private jump shims reach these checked callbacks.
struct FixedStorage {
 std::array<Guarded<std::array<float,4096>>,4>rings;
 Guarded<std::array<float,6>>coefficients;
 unsigned allocationCount=0;
 void*allocate(std::uint64_t bytes,bool array){
  if(allocationCount<4){if(bytes!=16384||array!=((allocationCount&1)==0))__builtin_trap();return rings[allocationCount++].value.data();}
  if(allocationCount==4&&bytes==24&&!array){++allocationCount;return coefficients.value.data();}
  __builtin_trap();
 }
 void check()const {if(allocationCount!=5)throw std::runtime_error("Allocation sequence changed");for(const auto&r:rings)r.check();coefficients.check();}
};
inline FixedStorage*activeStorage=nullptr;
extern "C" inline void* __attribute__((ms_abi,noinline)) coldChorusNew(std::uint64_t bytes){if(!activeStorage)__builtin_trap();return activeStorage->allocate(bytes,false);}
extern "C" inline void* __attribute__((ms_abi,noinline)) coldChorusArrayNew(std::uint64_t bytes){if(!activeStorage)__builtin_trap();return activeStorage->allocate(bytes,true);}
inline void installFixedAllocatorShims(){
 const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));
 for(const auto&r:std::array<std::pair<std::uint64_t,std::uint64_t>,2>{{{0x14162e190,reinterpret_cast<std::uint64_t>(&coldChorusNew)},{0x1415fbf58,reinterpret_cast<std::uint64_t>(&coldChorusArrayNew)}}}){
  const auto base=r.first&~(page-1);if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Fixed shim RW");
  std::array<std::uint8_t,12>code{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};std::memcpy(code.data()+2,&r.second,8);std::memcpy(reinterpret_cast<void*>(r.first),code.data(),code.size());
  if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Fixed shim RX");
 }
}
struct Original {
 Guarded<std::array<std::uint8_t,0x738>>raw;
 FixedStorage storage;
 template<class T>void put(unsigned at,const T&v){if(at+sizeof(v)>raw.value.size())throw std::runtime_error("Raw bounds");std::memcpy(raw.value.data()+at,&v,sizeof(v));}
 template<class T>T get(unsigned at)const {T v;if(at+sizeof(v)>raw.value.size())throw std::runtime_error("Raw bounds");std::memcpy(&v,raw.value.data()+at,sizeof(v));return v;}
 Original(){
  activeStorage=&storage;using Fn=void*(__attribute__((ms_abi))*)(void*);if(reinterpret_cast<Fn>(0x1406066d0)(raw.value.data())!=raw.value.data())throw std::runtime_error("Constructor return");activeStorage=nullptr;check();
 }
 void prepare(float fs){using Fn=void(__attribute__((ms_abi))*)(void*,float);reinterpret_cast<Fn>(0x140607040)(raw.value.data(),fs);check();}
 void force(const Input&i){
  const std::array<std::uint64_t,9>fn{0x140606500,0x140606510,0x140606550,0x1406065a0,0x1406065b0,0x1406065e0,0x140606610,0x140606650,0x140606690};
  const std::array<float,9>v{i.rate,0,13,i.intensity,0,float(i.mode),i.outputDb-3,i.outputDb-5,i.outputDb-6};
  using Fn=void(__attribute__((ms_abi))*)(void*,float);for(unsigned j=0;j<9;++j)reinterpret_cast<Fn>(fn[j])(raw.value.data(),v[j]);check();
 }
 void process(std::array<float,32>&x){using Fn=void(__attribute__((ms_abi))*)(void*,float**);float*p=x.data();reinterpret_cast<Fn>(0x1406071c0)(raw.value.data(),&p);if(p!=x.data())throw std::runtime_error("Audio pointer changed");check();}
 void check()const {
  raw.check();storage.check();if(get<void*>(0)!=raw.value.data()+0x380||get<void*>(0x2c8)!=storage.coefficients.value.data()||get<void*>(0x6a0)!=storage.coefficients.value.data())throw std::runtime_error("Constructor binding changed");
  for(unsigned j=0;j<4;++j)if(get<void*>(0x320+8*j)!=storage.rings[j].value.data()||get<std::uint32_t>(0x340+4*j)!=4096||get<std::uint32_t>(0x350+4*j)>=4096)throw std::runtime_error("Ring binding/bounds");
  if(get<std::uint64_t>(0x3d0)!=0x145cd8e90||get<std::uint64_t>(0x448)!=0x145cd9228||get<std::uint64_t>(0x4c0)!=0x145cd91b8)throw std::runtime_error("Constructed vtable changed");
  for(unsigned at:{0x428u,0x488u,0x490u,0x4a0u})if(get<void*>(at))throw std::runtime_error("Unexpected timer event");
  for(unsigned j=1;j<4;++j)for(float f:storage.rings[j].value)if(f!=0)throw std::runtime_error("Unused ring changed");
 }
 void semantic(ModChorusState&s,ModClockState&c)const {
  s={};s.sampleRate=get<float>(0x3c0);s.nativeRate=get<float>(0x688);s.intensity=get<float>(0x68c);s.frequency=get<float>(0x510);
  s.algorithm=get<std::uint32_t>(0x684);s.mixMode=get<std::uint32_t>(0x680);s.clockSamples=get<std::uint32_t>(0x410);
  s.oscillator.phase=get<float>(0x528);s.oscillator.increment=get<float>(0x52c);s.oscillator.reportedPhase=get<float>(0x3b0);s.oscillator.blend=get<float>(0x3b8);s.oscillator.shape=get<std::array<float,6>>(0x538);
  s.baseRamp=get<ModBlockRamp>(0x25c);s.depthRamp=get<ModBlockRamp>(0x278);s.thirdRamp=get<ModBlockRamp>(0x294);
  s.baseDelayMilliseconds=get<float>(0x254);s.depthDelayMilliseconds=get<float>(0x258);s.centeredDelay=get<std::uint8_t>(0x308);s.negativeDelay=get<std::uint8_t>(0x309);
  s.delay.feedback=get<float>(0x2c0);s.delay.coefficients=storage.coefficients.value;s.delay.history=get<std::array<float,8>>(0x2d0);s.delay.capacities=get<std::array<std::uint32_t,4>>(0x340);s.delay.cursors=get<std::array<std::uint32_t,4>>(0x350);s.ring=storage.rings[0].value;
  s.highpass=get<RecoveredFilterState>(0x550);s.highShelf=get<RecoveredFilterState>(0x58c);s.inputLowpass=get<RecoveredFilterState>(0x5c8);s.outputLowpass=get<RecoveredFilterState>(0x604);
  s.wet=get<ModPairGain>(0x640);s.dry=get<ModPairGain>(0x65c);s.shapeScale=get<float>(0x678);s.saturationBaseline=get<float>(0x67c);s.vibratoLevel=get<float>(0x690);s.chorusWetLevel=get<float>(0x694);s.chorusDryLevel=get<float>(0x698);
  c={};auto&t=c.timer;t.sampleRate=get<double>(0x3d8);t.bpm=get<double>(0x3e0);t.samplesPerMinute=get<double>(0x3e8);t.rateScale=get<std::uint32_t>(0x3f0);t.tempoScale=get<std::uint32_t>(0x3f4);t.tempoDirty=get<std::uint8_t>(0x3f8);t.baseTicks=get<std::int64_t>(0x400);t.baseFrames=get<std::int64_t>(0x408);t.offsetFrames=get<std::int32_t>(0x410);
  c.seekOriginTicks=get<std::int64_t>(0x418);c.sampleRate=get<float>(0x3c0);c.freeHertz=get<float>(0x510);c.syncHertz=get<float>(0x514);c.phaseOffset=get<float>(0x518);c.synced=get<std::uint8_t>(0x51c);c.periodTicks=get<std::int64_t>(0x520);c.phase=get<float>(0x528);c.increment=get<float>(0x52c);c.resetPhase=get<float>(0x530);
 }
 void dump(std::ostream&o,const Input&i,unsigned stage)const {
  auto bytes=raw.value;const auto zero=[&](unsigned at){std::fill_n(bytes.data()+at,8,std::uint8_t(0));};
  zero(0);for(unsigned j=0;j<9;++j){zero(0x20+j*64);zero(0x28+j*64);}zero(0x2c8);zero(0x6a0);
  for(unsigned j=0;j<4;++j)zero(0x320+8*j);for(unsigned at:{0x450u,0x480u,0x4a8u,0x4c8u,0x4f8u})zero(at);
  const std::array<std::uint32_t,2>header{i.id,stage};write(o,header);write(o,bytes);write(o,storage.coefficients.value);for(const auto&r:storage.rings)write(o,r.value);
 }
};
}
