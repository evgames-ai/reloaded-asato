#include "TapeLifecycleCase.hpp"
#include "../RecoveredTapeDelay.hpp"
#include "../RecoveredTapeControls.hpp"
#include "../complete/TapeControllerReferenceSupport.hpp"
#include <fstream>
#include <iostream>
#include <vector>
using namespace tape_lifecycle_reference;
namespace {
std::uint32_t randomState=6118190;
float randomUnit(){randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;return float(randomState&65535)/65535.0f;}
Audio audio(unsigned c,unsigned b){Audio v;for(unsigned j=0;j<32;++j){const float t=float(b*32+j);v[j]=.19f*std::sin(t*.131f+float(c)*.01f)+.03f*std::cos(t*.731f);v[32+j]=v[j]*(c%2?-.31f:.73f);}return v;}
void setFloat(std::uint8_t*p,unsigned at,float value){std::memcpy(p+at,&value,4);}
}
int main(int argc,char**argv){try{
 if(argc!=2)throw std::runtime_error("Expected corpus output");
 std::ofstream out(argv[1],std::ios::binary);write(out,magic);const std::uint32_t count=40;write(out,count);
 std::uint64_t totalEvents=0,sourceWarmBlocks=0,nonzeroArena=0,nonzeroDC=0,ongoingHeads=0;
 for(unsigned n=0;n<count;++n){
  const float rate=std::array<float,5>{22050,44100,48000,88200,96000}[n%5];
  TapeDelaySettings settings;settings.active=true;settings.syncMode=0;settings.timeMilliseconds=32+float(n%8)*83;
  settings.mode=(n/5)%4;settings.feedback=.1f+float(n%5)*.15f;settings.tapeModulation=float(n%5)*.25f;settings.tapeDrive=float((n/3)%5)*.25f;settings.width=float((n/7)%5)*.25f;
  RecoveredTapeDelay effect;if(!effect.prepare(rate,settings))throw std::runtime_error("Cold fixture prepare");
  for(unsigned b=0;b<40+n%9;++b){auto x=audio(n,b);effect.processBlock32(x.data(),x.data()+32);++sourceWarmBlocks;}
  auto object=effect.state();tape_reference::callbacks(object,false);auto s=object.dsp.core;auto arena=effect.saturationArena();Readers readers;
  for(unsigned j=0;j<4;++j)readers[j]=*s.readers[j];
  std::vector<float>ring(s.ring.samples,s.ring.samples+s.ring.size);
  // Dense finite warm history reaches all cursors/readers, independent of
  // delay time. Unknown fields receive sentinels only where processing does
  // not use them; they remain part of the byte-exact preservation check.
  for(unsigned j=0;j<ring.size();++j)ring[j]=.08f*std::sin(float(j+n)*.0731f)+.012f*std::cos(float(j)*.313f);
  s.ring.writeIndex=std::array<int,4>{1,31,s.ring.size-32,s.ring.size-1}[(n/5)%4];s.ring.opaqueTail=0x5a319fd2u;s.tail=0x62ab31c5u;
  s.saturation.opaqueC0=0x6218499au;s.saturation.opaque188=0x27464595a7b43129ull;s.saturation.padding16c=0x5132ac87u;
  s.saturation.dirty=(0x5a3c1200u|((n%3==0)?1u:0u));s.saturation.startupBlocks=std::array<unsigned,4>{3,13,14,57}[(n/5)%4];
  s.saturation.follower.rate=std::array<float,3>{60,47.25f,91.0f}[n%3];s.saturation.follower.envelope=.031f+randomUnit()*.2f;s.saturation.follower.last=-.081f-randomUnit()*.2f;
  s.saturation.follower.attackMilliseconds=std::array<float,4>{.25f,17,3000,8000}[n%4];s.saturation.follower.releaseMilliseconds=std::array<float,4>{.5f,131,15000,31000}[(n/4)%4];
  s.saturation.dcFilter[0]=.011f+randomUnit()*.007f;s.saturation.dcFilter[1]=-.009f-randomUnit()*.005f;
  for(float v:arena.values)if(v!=0)++nonzeroArena;for(float v:s.saturation.dcFilter)if(v!=0)++nonzeroDC;
  s.saturation.wet={rate,3.25f,.38f,.91f,6.5f};s.saturation.dry={rate,19.5f,.61f,.17f,5.75f};
  s.feedbackGain={48000,13.75f,.21f,.67f,7.25f};
  s.gate.fastPower=.0031f;s.gate.slowPower=.0043f;s.gate.envelope=.27f;
  auto&model=s.modulation.model;model.wowTableIndex=(1741+n*71)%9805;model.flutterTableIndex=(3719+n*53)%9805;model.wowPhase=17.125f+float(n%100);model.flutterPhase=33.25f+float(n%90);
  model.wowPointIndex=n%4;model.wowPoints={.001f,-.002f,.003f,-.004f};s.modulation.writeIndex=(n*73+197)%768;
  for(unsigned j=0;j<768;++j)s.modulation.ringStorage[j]=.06f*std::sin(float(j+n)*.23f);
  for(auto&f:model.filters)f.history={.001f,-.002f,.003f,-.004f};
  for(unsigned j=0;j<2;++j){auto&b=s.filters.bands[j];b.filter.history={.009f,-.007f,.005f,-.003f};b.filter.scale=.31f+.3f*j;
   b.gain={rate,6.75f+float(j),.24f+.1f*j,.71f-.1f*j,3.5f+float(j)};const float db=-7.25f+float((n+j)%8)*1.375f;setFloat(b.parameters.data(),0x128,db);
  }
  for(unsigned j=0;j<4;++j){auto&r=readers[j];r.opaqueFlag=0x53128500u+j;r.sampleRate=48000;r.sampleRateCopy=44100;
   r.upTime=.125f+float((n+j)%6)*.1375f;r.downTime=.25f+float((n+2*j)%7)*.3125f;r.upCoefficient=.00031f;r.downCoefficient=.00071f;
   r.targetMilliseconds=32+float((n+j)%11)*43.25f;r.lastMilliseconds=41+float((n+2*j)%9)*37.5f;r.currentMilliseconds=57+float((n+3*j)%13)*29.75f;
   auto&h=s.heads[j];h.left={48000,7.25f+float(j),.17f+.03f*j,.59f-.07f*j,4.25f+float(j)};h.right={44100,11.75f+float(j),.31f-.02f*j,.74f-.08f*j,2.5f+float(j)};
   h.pan=-15+float(j)*11.25f;h.level=.11f+float(j)*.1f;
   const float pan=std::array<float,5>{-100,-47.5f,0,36.25f,100}[(n+j)%5],level=.15f+float((n+2*j)%6)*.1375f;
   setFloat(h.parameters.data(),0x30,level);setFloat(h.parameters.data(),0x70,pan);ongoingHeads+=2;
  }
  // Life cycles alternate with19audio blocks, crossing the saturation
  // startup ramp at13/14after prepare, without a new allocator branch.
  std::vector<Event>events;const auto life=[&](unsigned op){Event e{};e.operation=op;e.saveFullRing=1;events.push_back(e);};const auto stream=[&](unsigned blocks){for(unsigned b=0;b<blocks;++b)events.push_back({2,b+1==blocks?1u:0u,audio(n,100+unsigned(events.size()))});};
  if(n%4==0){life(0);stream(19);life(1);stream(3);life(0);stream(2);}
  if(n%4==1){life(1);stream(3);life(0);stream(19);life(1);stream(2);}
  if(n%4==2){life(0);life(0);stream(19);life(1);life(1);stream(3);}
  if(n%4==3){life(1);life(1);stream(3);life(0);life(0);stream(19);}
  CaseHeader h{n,static_cast<unsigned>(events.size()),rate,n%4};validate(h,s,readers);canonical(s,readers);
  write(out,h);write(out,s);write(out,arena);write(out,readers);out.write(reinterpret_cast<const char*>(ring.data()),ring.size()*4);for(const auto&e:events)write(out,e);totalEvents+=events.size();
 }
 std::cout<<"{\"cases\":"<<count<<",\"events\":"<<totalEvents<<",\"warm_fixture_blocks\":"<<sourceWarmBlocks<<",\"nonzero_arena_words\":"<<nonzeroArena<<",\"nonzero_dc_words\":"<<nonzeroDC<<",\"ongoing_head_gains\":"<<ongoingHeads<<",\"sample_rates\":[22050,44100,48000,88200,96000],\"seed\":6118190}\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
