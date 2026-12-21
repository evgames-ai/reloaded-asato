#include "RecoveredModChorusLifecycle.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
using namespace reloaded::dsp::mod;
namespace {
unsigned checks=0,failures=0,allocations=0,deallocations=0;bool tracking=false;
float f32(std::uint32_t b){float f;std::memcpy(&f,&b,4);return f;}
std::uint32_t bits(float f){std::uint32_t b;std::memcpy(&b,&f,4);return b;}
void check(bool ok,const char*label){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",label);}}
struct ColdGolden {
 std::uint32_t fs,rate,intensity,outputDb,mode;
 std::array<std::uint32_t,32>input,output;
 std::array<std::uint32_t,35>ramps;
 std::array<std::uint32_t,3>oscillator;
};
#include "RecoveredModChorusLifecycleGolden.inc"
}
void*operator new(std::size_t n){if(tracking)++allocations;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void*operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void*p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
void operator delete[](void*p)noexcept{::operator delete(p);}
int main(){
 ModChorusState s;ModClockState c;
 initializeModChorusSource(s,c);
 check(s.nativeRate==1&&s.intensity==1&&s.frequency==1,"source constructor control/default frequency");
 check(s.wet.current==0&&s.dry.current==0&&s.wet.target==0&&s.dry.target==0,"source constructor gains start zero");
 check(s.wet.positiveStep==s.wet.factor&&s.wet.negativeStep==-s.wet.factor,"source constructor pair steps");
 check(s.baseRamp.current==.5f&&bits(s.baseRamp.target)==0x4099999au&&s.baseRamp.active==1,"source initial base target/current");
 check(s.depthRamp.configuration==2&&s.depthRamp.current==.5f&&s.depthRamp.target==s.baseRamp.target&&s.depthRamp.active==1,"source initial depth target/config");
 check(s.thirdRamp.current==.5f&&s.thirdRamp.target==0&&s.thirdRamp.active==1,"source unrendered third ramp retained");
 check(c.freeHertz==1&&c.periodTicks==48000&&c.phase==0&&c.timer.offsetFrames==0,"source clock cold anchor");
 for(const auto&g:coldGoldens){
  prepareModChorusSourceSelected(f32(g.fs),f32(g.rate),f32(g.intensity),f32(g.outputDb),g.mode,s,c);
  check(s.wet.current==0&&s.dry.current==0,"selected source preparation preserves startup gains");
  check(s.frequency==1&&c.freeHertz==1&&s.oscillator.increment==1.f/s.sampleRate,"selected preparation keeps previous frequency1");
  std::array<float,32>x;for(unsigned j=0;j<32;++j)x[j]=f32(g.input[j]);
  processModChorusClockedBlock32(x.data(),s,c,nullptr);
  check(std::memcmp(x.data(),g.output.data(),128)==0,"first cold audio block equals original bits");
  std::array<std::uint32_t,35>ramps;unsigned at=0;for(const auto*p:{static_cast<const void*>(&s.baseRamp),static_cast<const void*>(&s.depthRamp),static_cast<const void*>(&s.thirdRamp),static_cast<const void*>(&s.wet),static_cast<const void*>(&s.dry)}){std::memcpy(ramps.data()+at,p,28);at+=7;}
  check(ramps==g.ramps,"cold block ramp state equals original bits");
  const std::array<std::uint32_t,3>osc{bits(s.frequency),bits(s.oscillator.phase),bits(s.oscillator.increment)};
  check(osc==g.oscillator,"cold block frequency/phase/increment equal original bits");
 }
 bool finite=true;tracking=true;
 for(unsigned n=0;n<256;++n){const float fs=std::array<float,5>{22050,44100,48000,88200,96000}[n%5];
  prepareModChorusSourceSelected(fs,float(n%101)*.01f,float((n*13)%101)*.01f,float(int(n%49)-24),n%2,s,c);
  for(unsigned b=0;b<16;++b){std::array<float,32>x{};x[0]=.125f;processModChorusClockedBlock32(x.data(),s,c,nullptr);for(float f:x)finite=finite&&std::isfinite(f);}
 }
 tracking=false;check(finite,"cold prepare and4096blocks remain finite");check(allocations==0&&deallocations==0,"source initialization/preparation/process zero heap");
 std::printf("{\"checks\":%u,\"failures\":%u,\"rt_preparations\":256,\"rt_blocks\":4096,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,allocations,deallocations);
 return failures?1:0;
}
