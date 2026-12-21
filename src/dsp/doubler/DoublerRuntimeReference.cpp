#include "RecoveredDoublerGraphMute.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <new>
#include <limits>
#include <sstream>
#include <stdexcept>
namespace {bool counting=false;std::size_t allocated=0,released=0;}
void* operator new(std::size_t n){if(counting)++allocated;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(counting&&p)++released;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
using namespace reloaded::dsp::doubler;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failure");}
void state(std::ostream& out,const RecoveredDoubler& d){auto s=d.state();DoublerStorage v{};v.adaptive=*s.core.adaptive;std::copy_n(s.core.ring,3200,v.ring.data());std::copy_n(s.core.crossings,100,v.crossings.data());std::copy_n(s.core.periods,100,v.periods.data());s.core.adaptive=nullptr;s.core.ring=nullptr;s.core.crossings=nullptr;s.core.periods=nullptr;v.adaptive.samples=nullptr;v.adaptive.crossingOffsets=nullptr;v.adaptive.periods=nullptr;for(auto& p:s.parameters)p.owner=0;write(out,s);write(out,v);}
DoublerSettings settings(const std::array<float,4>& v){return {v[0]>0.0f,v[1],v[2],v[3]};}
void render(const char* input,const char* output){std::ifstream in(input,std::ios::binary);std::ofstream out(output,std::ios::binary);std::array<char,8> magic;unsigned cases;read(in,magic);read(in,cases);if(magic!=std::array<char,8>{'D','O','U','B','F','U','L','1'}||cases!=72)throw std::runtime_error("Fixture identity");write(out,magic);write(out,cases);
 for(unsigned n=0;n<cases;++n){unsigned kind,blocks,fill;float rate;std::array<float,4> targets;read(in,kind);read(in,blocks);read(in,fill);read(in,rate);read(in,targets);if((kind!=3&&kind!=4)||fill!=0||rate!=48000||blocks>4096)throw std::runtime_error("Runtime fixture bounds");RecoveredDoubler d;if(!d.prepare(rate,settings(targets)))throw std::runtime_error("Runtime prepare");std::ostringstream result(std::ios::binary);write(result,kind);write(result,blocks);state(result,d);
  for(unsigned b=0;b<blocks;++b){std::array<float,4> event;std::array<float,64> audio;read(in,event);read(in,audio);if(b%127==0&&!d.setSettings(settings(event)))throw std::runtime_error("Runtime event");if(kind==4&&b%1021==1020)d.reset();d.processBlock32(audio.data(),audio.data()+32,audio.data()+32);write(result,audio);}
  state(result,d);const auto payload=result.str();const unsigned size=payload.size();write(out,size);out.write(payload.data(),size);
 }if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"Runtime source states/audio exported;72cases\n";
}
void realtime(){RecoveredDoubler d;DoublerSettings p;d.prepare(48000,p);DoublerGraphMuteState mute;prepareDoublerGraphMute(mute,false);std::array<float,32> left{},right{},side{};unsigned resets=0,reinitializations=0;
 counting=true;
 for(unsigned j=0;j<144;++j){p.spreadMilliseconds=3.0f+float(j%18);p.enabled=j%2;switch(j%3){case 0:if(!d.prepare(48000,p))std::abort();break;case 1:if(!d.resetForSettings(p))std::abort();break;default:d.reset();break;}prepareDoublerGraphMute(mute,j%2);++resets;if(j%3==0){if(!d.reinitializeForSettings(p))std::abort();++reinitializations;}}
 for(unsigned b=0;b<6144;++b){if(b%127==0){p.spreadMilliseconds=3+float((b/127)%18);p.enabled=(b/127)%3;if(!d.setSettings(p))std::abort();}if(b%151==0)setDoublerGraphMuted(mute,(b/151)%3);for(unsigned i=0;i<32;++i){left[i]=float(.2*std::sin((b*32+i)*.123));side[i]=(b%151<10)?left[i]:0.0f;}right=side;processDoublerGraphMutedBlock32(left.data(),right.data(),d,mute);}
 p.enabled=!p.enabled;d.setSettings(p);d.processBlock32(left.data(),right.data(),side.data());const auto before=d.state();bool inert=true;
 const auto muteBefore=mute;
 for(unsigned i=0;i<240;++i){inert=d.setSettings(p)&&inert;setDoublerGraphMuted(mute,mute.muted);inert=std::memcmp(&before,&d.state(),sizeof(before))==0&&std::memcmp(&muteBefore,&mute,sizeof(mute))==0&&inert;}
 const auto reject=d.state();DoublerSettings invalid=p;invalid.spreadMilliseconds=20.01f;const bool rejected=!d.prepare(44100,p)&&!d.setSettings(invalid)&&std::memcmp(&reject,&d.state(),sizeof(reject))==0;
 auto& poisoned=const_cast<DoublerSourceState&>(d.state());const auto nan=std::numeric_limits<float>::quiet_NaN();poisoned.core.detector.power=nan;poisoned.core.detector.bands[0].first=nan;poisoned.core.adaptive->previousSample=nan;poisoned.core.ring[0]=nan;poisoned.core.leftGain.current=nan;
 const DoublerSettings defaults{};const bool reinitialized=d.reinitializeForSettings(defaults);++reinitializations;
 counting=false;
 const auto measuredNew=allocated,measuredDelete=released;RecoveredDoubler fresh;fresh.prepare(48000,defaults);std::ostringstream recoveredState,freshState;state(recoveredState,d);state(freshState,fresh);const bool recovered=reinitialized&&recoveredState.str()==freshState.str();
 std::cout<<"{\"blocks\":6144,\"includes_graph_mute\":true,\"prepare_reset_calls\":"<<resets<<",\"explicit_reinitializations\":"<<reinitializations<<",\"new_calls\":"<<measuredNew<<",\"delete_calls\":"<<measuredDelete<<",\"reinitialize_after_nan_matches_fresh\":"<<(recovered?"true":"false")<<",\"repeated_snapshots\":240,\"snapshots_inert\":"<<(inert?"true":"false")<<",\"invalid_rejected_without_mutation\":"<<(rejected?"true":"false")<<"}\n";
 if(measuredNew||measuredDelete||!inert||!rejected||!recovered)throw std::runtime_error("Realtime invariant");
}
}
int main(int argc,char**argv){try{if(argc==3)render(argv[1],argv[2]);else if(argc==1)realtime();else throw std::runtime_error("Usage: runtime [input output]");}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
