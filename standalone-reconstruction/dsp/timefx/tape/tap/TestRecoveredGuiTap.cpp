#include "RecoveredGuiTap.hpp"
#include "RecoveredTapMath.hpp"
#include "RecoveredTapSquare.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace {bool watch=false;std::size_t allocations=0,deallocations=0;}
void* operator new(std::size_t n){if(watch)++allocations;if(void*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void*p)noexcept {if(watch&&p)++deallocations;std::free(p);}
void operator delete[](void*p)noexcept {::operator delete(p);}
void operator delete(void*p,std::size_t)noexcept {::operator delete(p);}
void operator delete[](void*p,std::size_t)noexcept {::operator delete(p);}
using namespace reloaded::dsp::timefx::tape::tap;
namespace {
void require(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL:%s\n",message);std::exit(1);}}
std::uint32_t bits(float value){std::uint32_t result;std::memcpy(&result,&value,4);return result;}
float fromBits(std::uint32_t word){float result;std::memcpy(&result,&word,4);return result;}
std::uint64_t stateHash(const TapEstimatorState& state){const auto*p=reinterpret_cast<const unsigned char*>(&state);std::uint64_t h=14695981039346656037ull;for(unsigned i=0;i<sizeof(state);++i)h=(h^p[i])*1099511628211ull;return h;}
struct GuiTapGolden {std::int64_t now;std::uint64_t state;std::uint32_t interval,bpm;bool publish,reset;};
#include "GuiTapGoldens.inc"
std::uint32_t random(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
}
int main(){
 // Values are copied from original powf(x,2), including the counterexample to
 // replacing the CRT operation by x*x.
 for(const auto pair:std::array<std::array<std::uint32_t,2>,5>{{
  {0xc4985800u,0x49b5513du},{0x44fa0000u,0x4a742400u},{0xbf800000u,0x3f800000u},
  {0x3f700000u,0x3f610000u},{0x3f880000u,0x3f908000u}}})require(bits(tapSquare(fromBits(pair[0])))==pair[1],"Original square golden");
 GuiTapState golden;
 for(const auto& g:guiTapGoldens){const auto event=tapGuiAtMilliseconds(golden,g.now);require(bits(event.intervalMilliseconds)==g.interval,"GUI original interval");require(event.publish==g.publish&&event.historyRestarted==g.reset,"GUI event");if(event.publish)require(bits(event.beatsPerMinute)==g.bpm,"GUI original BPM");require(stateHash(golden.estimator)==g.state,"GUI entire state");require(event.withinOracleDomain,"Golden numerical domain");}
 GuiTapState timestamp,ms;for(std::int64_t t:{-15001ll,-10001ll,0ll,10000000000ll,10005000000ll,10010000001ll}){auto a=tapGuiAt100ns(timestamp,t),b=tapGuiAtMilliseconds(ms,t/10000);require(bits(a.intervalMilliseconds)==bits(b.intervalMilliseconds)&&stateHash(timestamp.estimator)==stateHash(ms.estimator),"100ns truncation");}
 GuiTapState regular;std::int64_t now=1700000000000ll;for(unsigned j=0;j<16;++j){const auto event=tapGuiAtMilliseconds(regular,now);require(event.publish==(j>0),"First tap owns no estimate");if(event.publish)require(std::fabs(event.beatsPerMinute-120.f)<.001f,"Steady120BPM rounding");now+=500;}
 require(regular.estimator.count==8&&regular.estimator.variance==.2f,"History8 and zero variance floor");
 // No test-side or production reset is inserted before an underflow path.
 // A 1500ms outlier after a steady500ms train produces a zero new Gaussian
 // weight; the source numerical history continues and the domain marker falls.
 const auto outlier=tapGuiAtMilliseconds(regular,now+1500);require(!outlier.historyRestarted&&!outlier.withinOracleDomain,"Expose reporter domain");require(regular.estimator.weights[7]==0.f,"Underflow numeric zero");
 for(std::int64_t gap:{0ll,-1ll,9ll,2001ll,60000ll}){const auto previous=regular.estimator.timestamps[regular.estimator.count-1];const auto event=tapGuiAtMilliseconds(regular,previous+gap);require(event.historyRestarted&&!event.publish&&regular.estimator.count==1,"Source invalid-gap reset");require(event.withinOracleDomain,"Reset restores domain marker");}
 // The Mac publication edge rejects invalid bounds or an invalid arithmetic
 // result without silently resetting the source history.
 GuiTapState invalid;invalid.estimator.count=2;invalid.estimator.timestamps[0]=1000;invalid.estimator.timestamps[1]=1500;invalid.estimator.weights[0]=0;invalid.estimator.weights[1]=0;invalid.estimator.intervalMilliseconds=500;invalid.estimator.variance=0;
 const auto bad=tapGuiAtMilliseconds(invalid,2000);require(!bad.publish&&!bad.withinOracleDomain&&!bad.historyRestarted&&invalid.estimator.count==3,"Zero variance remains explicit");
 require(!tapGuiAtMilliseconds(invalid,4001).publish&&invalid.estimator.count==1,"Real gap recovers invalid state");
 GuiTapState bounds;bounds.minimumBpm=240;bounds.maximumBpm=40;tapGuiAtMilliseconds(bounds,0);require(!tapGuiAtMilliseconds(bounds,500).publish,"Invalid bound publication");
 unsigned events=0,outside=0,resets=0,explicitResets=0,published=0,nonfinite=0;std::uint32_t seed=0x927e45d1;GuiTapState stress;now=1700000000000ll;
 watch=true;
 for(unsigned i=0;i<262144;++i){std::int64_t gap=i%257==256?std::array<std::int64_t,5>{0,-1,9,2001,60000}[(i/257)%5]:(i%4096<32?500:10+random(seed)%1991);now+=gap;const auto event=tapGuiAtMilliseconds(stress,now);++events;outside+=!event.withinOracleDomain;resets+=event.historyRestarted;published+=event.publish;nonfinite+=!std::isfinite(event.intervalMilliseconds);require(stress.estimator.count>=1&&stress.estimator.count<=8,"Stress history bounds");if(event.publish)require(std::isfinite(event.beatsPerMinute)&&event.beatsPerMinute>=40&&event.beatsPerMinute<=240,"Finite clamped publication");if(i%8191==8190){resetGuiTap(stress);++explicitResets;}}
 watch=false;require(allocations==0&&deallocations==0,"Tap/reset allocation-free");require(outside>0&&resets>0,"Irregular corpus reaches exclusions and resets");
 std::printf("PASS:GUI goldens=%zu;stress=%u;published=%u;nonfinite=%u;outside_oracle=%u;source_gap_resets=%u;explicit_resets=%u;new=%zu;delete=%zu\n",std::size(guiTapGoldens),events,published,nonfinite,outside,resets,explicitResets,allocations,deallocations);
}
