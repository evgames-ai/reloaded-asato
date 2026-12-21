// Written-only composition/dispatch tests. No commercial or audio oracle.
#include "RecoveredDrive1981Mono.hpp"
#include "RecoveredProteinMono.hpp"
#include "mac/RecoveredMacDrive1981Numerics.hpp"
#include "mac/RecoveredMacProteinConditioner.hpp"
#include "../amps/mac/RecoveredMacLeadPath1Network.hpp"
#include "../amps/mac/RecoveredMacLeadPath1ProjectionReset.hpp"
#include "../NativeMacFpScope.hpp"
#include "../NativeSignalPath.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
namespace {
namespace dsp=reloaded::dsp;namespace d=dsp::drives;
unsigned checks=0;void check(bool ok,const char* s){++checks;if(!ok)throw std::runtime_error(s);}
std::uint32_t word(float f){std::uint32_t x;std::memcpy(&x,&f,4);return x;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0\nisb"::"r"(x):"memory");}
struct FpScope{std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t x){fpcr(x);}~FpScope(){fpcr(saved);}};
template<std::size_t N>void same(const std::array<float,N>& a,const std::array<float,N>& b){for(unsigned i=0;i<N;++i)check(word(a[i])==word(b[i]),"float state/audio changed");}
void same(float a,float b){check(word(a)==word(b),"float scalar changed");}
void same(const d::RecurrentState& a,const d::RecurrentState& b){same(a.targetScale,b.targetScale);same(a.targetBias,b.targetBias);same(a.scale,b.scale);same(a.bias,b.bias);same(a.hidden,b.hidden);}
void same(const dsp::GainState& a,const dsp::GainState& b){same(a.current,b.current);same(a.target,b.target);same(a.remainingSamples,b.remainingSamples);}
void same(const dsp::GainTiming& a,const dsp::GainTiming& b){same(a.sampleRate,b.sampleRate);same(a.smoothingMilliseconds,b.smoothingMilliseconds);}
void same(const dsp::RingDelay128State& a,const dsp::RingDelay128State& b){same(a.samples,b.samples);check(a.writeIndex==b.writeIndex&&a.delaySamples==b.delaySamples,"ring changed");}
void same(const d::Drive1981MonoState& a,const d::Drive1981MonoState& b){same(a.recurrent,b.recurrent);same(a.dryDelay,b.dryDelay);same(a.dryMagnitude,b.dryMagnitude);same(a.dryPolarity,b.dryPolarity);same(a.wetMagnitude,b.wetMagnitude);same(a.wetPolarity,b.wetPolarity);same(a.dryMix,b.dryMix);same(a.wetMix,b.wetMix);same(a.magnitudeTiming,b.magnitudeTiming);same(a.polarityTiming,b.polarityTiming);same(a.mixTiming,b.mixTiming);same(a.drive,b.drive);same(a.cut,b.cut);same(a.inputGain,b.inputGain);same(a.outputGain,b.outputGain);check(a.desiredActive==b.desiredActive&&a.currentActive==b.currentActive&&a.transitioning==b.transitioning,"1981 mode changed");}
void same(const dsp::compressor::Biquad32State& a,const dsp::compressor::Biquad32State& b){same(a.b0,b.b0);same(a.b1,b.b1);same(a.b2,b.b2);same(a.a1,b.a1);same(a.a2,b.a2);same(a.z1,b.z1);same(a.z2,b.z2);}
void same(const d::ProteinActiveState& a,const d::ProteinActiveState& b){same(a.recurrent,b.recurrent);same(a.tone,b.tone);same(a.gain,b.gain);same(a.volumeMagnitude,b.volumeMagnitude);same(a.volumePolarity,b.volumePolarity);same(a.outputGain,b.outputGain);for(unsigned i=0;i<3;++i){same(a.filters[i].biquad,b.filters[i].biquad);same(a.filters[i].linearGain,b.filters[i].linearGain);same(a.filters[i].postGain,b.filters[i].postGain);}}
void same(const d::ProteinMonoState& a,const d::ProteinMonoState& b){same(a.active,b.active);same(a.dryDelay,b.dryDelay);same(a.dryMagnitude,b.dryMagnitude);same(a.dryPolarity,b.dryPolarity);same(a.dryMix,b.dryMix);same(a.wetMix,b.wetMix);same(a.magnitudeTiming,b.magnitudeTiming);same(a.polarityTiming,b.polarityTiming);same(a.mixTiming,b.mixTiming);same(a.inputGain,b.inputGain);same(a.midBoost,b.midBoost);check(a.desiredActive==b.desiredActive&&a.currentActive==b.currentActive&&a.transitioning==b.transitioning,"Protein mode changed");}
struct Trace{unsigned calls=0;int fail=-1;};
bool identity(void* ctx,float input,float& output)noexcept{auto& t=*static_cast<Trace*>(ctx);const auto i=t.calls++;if(int(i)==t.fail)return false;output=input;return std::isfinite(output);}
d::RecurrentState seed(){d::RecurrentState s;for(unsigned i=0;i<144;++i){s.targetScale[i]=.125f;s.targetBias[i]=-.125f;s.scale[i]=.75f+float(i%5)*0x1p-8f;s.bias[i]=float(int(i%7)-3)*0x1p-9f;}for(unsigned i=0;i<24;++i)s.hidden[i]=float(int(i)-12)*0x1p-8f;return s;}
void network(d::RecurrentWeights& w){for(unsigned i=0;i<24;++i)w.input[i]=float(int(i%7)-3)*0x1p-6f;for(unsigned i=0;i<192;++i)w.recurrentFirst[i]=float(int(i%11)-5)*0x1p-7f;for(unsigned i=0;i<384;++i){w.inputHigher[i]=float(int(i%9)-4)*0x1p-7f;w.recurrentHigher[i]=float(int(i%13)-6)*0x1p-8f;}for(unsigned i=0;i<144;++i)w.biases[i]=float(int(i%9)-4)*0x1p-8f;for(unsigned i=0;i<8;++i)w.output[i]=float(int(i)-3)*0x1p-5f;w.outputBias=.125f;}
template<unsigned N,class C>void conditioning(C& c){for(unsigned o=0;o<N;++o){c.dense[2*o]=float(o%5+1)*0x1p-6f;c.dense[2*o+1]=float(int(o%3)-1)*0x1p-7f;c.denseBias[o]=float(int(o)-int(N/2))*0x1p-9f;}for(unsigned l=0;l<2;++l)for(unsigned o=0;o<N;++o){c.dense[2*N+l*N*N+o*N+(3*o+1)%N]=.5f;c.denseBias[(l+1)*N+o]=float(int(o%7)-3)*0x1p-10f;}for(unsigned j=0;j<144;++j){c.baseScale[j]=1.f+float(j%7)*0x1p-8f;c.baseBias[j]=float(int(j%5)-2)*0x1p-9f;}for(unsigned l=0;l<3;++l)for(unsigned f=0;f<N;++f)for(unsigned o=0;o<48;++o){c.projectionScale[l*N*48+f*48+o]=float(int((l+f+o)%5)-2)*0x1p-10f;c.projectionBias[l*N*48+f*48+o]=float(int((l+2*f+o)%7)-3)*0x1p-11f;}}
struct Models{d::Drive1981Weights a{};d::ProteinWeights b{};Models(){network(a.recurrent);network(b.recurrent);conditioning<16>(a.conditioning);conditioning<32>(b.conditioning);}};
std::array<float,32> signal(){std::array<float,32> a;for(unsigned i=0;i<32;++i)a[i]=float(int(i)-16)*0x1p-7f;return a;}
void reference(const std::array<float,2>& in,const d::Drive1981Weights& model,d::RecurrentState& s){dsp::NativeMacFpScope fp;std::array<float,16> f;std::array<float,32> scratch;Trace t;const auto& w=model.conditioning;check(d::mac1981::conditionFeatures(in,{w.dense,w.denseBias},f,scratch,{identity,&t}),"reference1981 conditioner rejected");check(d::mac1981::projectTargets(f,{w.projectionScale,w.projectionBias,w.baseScale,w.baseBias},{s.targetScale,s.targetBias}),"reference1981 projection rejected");}
void reference(const std::array<float,2>& in,const d::ProteinWeights& model,d::RecurrentState& s){dsp::NativeMacFpScope fp;std::array<float,32> f;std::array<float,64> scratch;Trace t;const auto& w=model.conditioning;check(d::mac::conditionFeatures(in,{w.dense,w.denseBias},f,scratch,{identity,&t}),"referenceProtein conditioner rejected");dsp::amps::mac::projectLeadPath1Features({w.projectionScale,w.projectionBias,w.baseScale,w.baseBias},f,s);}
void referenceCore(std::array<float,32>& a,const d::RecurrentWeights& w,d::RecurrentState& s,std::array<float,64>& scratch){dsp::NativeMacFpScope fp;const std::uint32_t u=0x3a83126fu;float step;std::memcpy(&step,&u,4);dsp::amps::mac::processLeadPath1NetworkBlock32(a.data(),a.data(),w,s,scratch,step);}
void normalize(d::Drive1981MonoState& s){s.inputGain=s.outputGain=1.f;s.wetMagnitude=s.wetPolarity={1,1,0};s.dryMix={0,0,0};s.wetMix={1,1,0};s.currentActive=s.desiredActive=1;s.transitioning=0;}
void normalize(d::ProteinMonoState& s){s.inputGain=s.active.outputGain=1.f;s.active.volumeMagnitude=s.active.volumePolarity={1,1,0};for(auto& f:s.active.filters){f.biquad={};f.linearGain=1;f.postGain={1,1,0};}s.dryMix={0,0,0};s.wetMix={1,1,0};s.currentActive=s.desiredActive=1;s.transitioning=0;}
void peRegression(){for(float rate:std::array<float,3>{{32000.f,48000.f,96000.f}}){d::Drive1981MonoState a,b;d::ProteinMonoState p,q;d::Drive1981NeuralContext ac;d::ProteinNeuralContext pc;d::Drive1981Parameters ap;d::ProteinParameters pp;
 d::prepareDrive1981Mono(a,rate,ap);check(d::prepareDrive1981Mono(b,rate,ap,d::DriveNeuralProfile::windowsPe,{},ac),"PE1981 prepare rejected");same(a,b);
 d::prepareProteinMono(p,rate,pp);check(d::prepareProteinMono(q,rate,pp,d::DriveNeuralProfile::windowsPe,{},pc),"PEProtein prepare rejected");same(p,q);
 for(unsigned block=0;block<5;++block){ap.drive=.2f+.1f*float(block);ap.cut=.8f-.1f*float(block);ap.volume=.25f+.1f*float(block);pp.tone=ap.cut;pp.gain=ap.drive;pp.midBoost=.1f*float(block);ap.bypassed=pp.bypassed=(block==2);
 d::setDrive1981Parameters(a,ap);check(d::setDrive1981Parameters(b,ap,ac),"PE1981 setter rejected");same(a,b);d::setProteinParameters(p,pp);check(d::setProteinParameters(q,pp,pc),"PEProtein setter rejected");same(p,q);
 auto x=signal(),y=x;d::processDrive1981MonoBlock32(x.data(),a);check(d::processDrive1981MonoBlock32(y.data(),b,ac),"PE1981 block rejected");same(x,y);same(a,b);x=signal();y=x;d::processProteinMonoBlock32(x.data(),p);check(d::processProteinMonoBlock32(y.data(),q,pc),"PEProtein block rejected");same(x,y);same(p,q);}
 }}
void explicitMac(const Models& m){auto initial=seed();Trace aTrace,pTrace;d::Drive1981NeuralBindings ab{&m.a,{identity,&aTrace},&initial};d::ProteinNeuralBindings pb{&m.b,{identity,&pTrace},&initial};d::Drive1981NeuralContext ac;d::ProteinNeuralContext pc;d::Drive1981MonoState a;d::ProteinMonoState p;d::Drive1981Parameters ap;d::ProteinParameters pp;
 check(d::prepareDrive1981Mono(a,48000,ap,d::DriveNeuralProfile::experimentalMacNeural,ab,ac),"Mac1981 prepare rejected");check(d::prepareProteinMono(p,48000,pp,d::DriveNeuralProfile::experimentalMacNeural,pb,pc),"MacProtein prepare rejected");check(aTrace.calls==48&&pTrace.calls==96,"prepare producer routed wrong");same(a.recurrent.scale,initial.scale);same(a.recurrent.bias,initial.bias);same(a.recurrent.hidden,initial.hidden);same(p.active.recurrent.scale,initial.scale);same(p.active.recurrent.hidden,initial.hidden);
 auto ar=initial,pr=initial;reference({ap.drive,ap.cut},m.a,ar);reference({pp.tone,pp.gain},m.b,pr);same(a.recurrent,ar);same(p.active.recurrent,pr);
 // Duplicate snapshots do not reset neural state or create an MLP epoch.
 check(d::setDrive1981Parameters(a,ap,ac)&&d::setDrive1981Parameters(a,ap,ac),"Mac1981 snapshot rejected");check(d::setProteinParameters(p,pp,pc)&&d::setProteinParameters(p,pp,pc),"MacProtein snapshot rejected");check(aTrace.calls==48&&pTrace.calls==96,"snapshot created hidden update epoch");same(a.recurrent,ar);same(p.active.recurrent,pr);
 ap.drive=.2f;ap.cut=.8f;pp.tone=.15f;pp.gain=.65f;check(d::setDrive1981Parameters(a,ap,ac)&&d::setProteinParameters(p,pp,pc),"changed snapshot rejected");same(a.recurrent,ar);same(p.active.recurrent,pr);normalize(a);normalize(p);
 std::array<float,64> as{},ps{};for(unsigned block=0;block<3;++block){auto actual=signal(),expected=actual;reference({ap.drive,ap.cut},m.a,ar);referenceCore(expected,m.a.recurrent,ar,as);check(d::processDrive1981MonoBlock32(actual.data(),a,ac),"Mac1981 active rejected");same(actual,expected);same(a.recurrent,ar);
 actual=signal();expected=actual;reference({pp.tone,pp.gain},m.b,pr);referenceCore(expected,m.b.recurrent,pr,ps);check(d::processProteinMonoBlock32(actual.data(),p,pc),"MacProtein active rejected");same(actual,expected);same(p.active.recurrent,pr);}
 check(aTrace.calls==48*4&&pTrace.calls==96*4,"active producer fell back to PE or skipped refresh");
 // Direct active producer uses the same explicit context, no PE overwrite.
 auto audio=signal(),expected=audio;reference({pp.tone,pp.gain},m.b,pr);referenceCore(expected,m.b.recurrent,pr,ps);check(d::processProteinActiveBlock32(audio.data(),p.active,pc),"direct Protein active rejected");same(audio,expected);same(p.active.recurrent,pr);
 auto before=a.recurrent;ac.profile=d::DriveNeuralProfile::windowsPe;check(!d::updateDrive1981Neural({.5f,.5f},a.recurrent,ac),"profile changed without prepare");ac.profile=d::DriveNeuralProfile::experimentalMacNeural;check(!d::setDrive1981Parameters(a,ap,ac),"snapshot recovered latch");same(a.recurrent,before);
 audio=signal();expected=audio;check(!d::processDrive1981MonoBlock32(audio.data(),a,ac),"latched block accepted");same(audio,expected);
 check(d::prepareDrive1981Mono(a,48000,ap,d::DriveNeuralProfile::experimentalMacNeural,ab,ac),"explicit reprepare did not recover");same(a.recurrent.scale,initial.scale);same(a.recurrent.hidden,initial.hidden);
 // Changed bindings and unsupported rates cannot appear prepared.
 pc.bindings.model=nullptr;check(!d::updateProteinNeural({.2f,.3f},p.active.recurrent,pc),"binding mutation accepted");pc.bindings=pb;check(!d::setProteinParameters(p,pp,pc),"restored pointer silently recovered latch");
 check(!d::prepareProteinMono(p,32000,pp,d::DriveNeuralProfile::experimentalMacNeural,pb,pc)&&!pc.prepared&&!pc.supported,"Mac unsupported rate marked prepared");
 check(d::prepareProteinMono(p,48000,pp,d::DriveNeuralProfile::experimentalMacNeural,pb,pc),"explicit Protein reprepare failed");
 // Caller-provided legacy seed may alias the owner that preparation resets.
 const auto owned=a.recurrent;ab.initialSeed=&a.recurrent;check(d::prepareDrive1981Mono(a,48000,ap,d::DriveNeuralProfile::experimentalMacNeural,ab,ac),"owner-seed prepare rejected");same(a.recurrent.scale,owned.scale);same(a.recurrent.bias,owned.bias);same(a.recurrent.hidden,owned.hidden);
}
void proteinControlDelivery(const Models& models) {
    auto initial=seed();
    Trace trace;
    const d::ProteinNeuralBindings bindings{&models.b,{identity,&trace},&initial};
    constexpr auto profile=d::DriveNeuralProfile::experimentalMacNeural;
    d::ProteinMonoState running,fresh;
    d::ProteinNeuralContext runningContext,freshContext;
    d::ProteinParameters controls;
    check(d::prepareProteinMono(running,48000.f,controls,profile,bindings,runningContext),
          "Protein initial prepare rejected");
    for(unsigned i=0;i<running.active.filters.size();++i) {
        running.active.filters[i].biquad.z1=.125f*float(i+1);
        running.active.filters[i].biquad.z2=-.0625f*float(i+1);
    }
    const auto previous=running.active.filters;
    const float priorVolume=running.active.volumeMagnitude.current;
    controls.midBoost=.75f;
    controls.volume=.75000006f;
    check(d::prepareProteinMono(fresh,48000.f,controls,profile,bindings,freshContext),
          "Protein changed prepare rejected");
    check(d::setProteinParameters(running,controls,runningContext),"Protein control delivery rejected");
    for(unsigned i=0;i<previous.size();++i) {
        auto expected=fresh.active.filters[i].biquad;
        check(word(expected.b0)!=word(previous[i].biquad.b0),"MidBoost skipped a Protein filter");
        expected.z1=previous[i].biquad.z1;
        expected.z2=previous[i].biquad.z2;
        same(running.active.filters[i].biquad,expected);
    }
    same(running.midBoost,controls.midBoost);
    same(running.active.volumeMagnitude.target,fresh.active.volumeMagnitude.current);
    same(running.active.volumeMagnitude.current,priorVolume);
    check(running.active.volumeMagnitude.remainingSamples>0.f,"Protein Volume did not schedule its ramp");
}
void failureLatch(const Models& m){auto initial=seed();Trace t;t.fail=47;d::Drive1981NeuralBindings ab{&m.a,{identity,&t},&initial};d::Drive1981NeuralContext ac;d::Drive1981MonoState a;d::Drive1981Parameters ap;
 check(!d::prepareDrive1981Mono(a,48000,ap,d::DriveNeuralProfile::experimentalMacNeural,ab,ac)&&!ac.prepared&&!ac.supported,"prepare failure not latched");t.fail=-1;check(!d::setDrive1981Parameters(a,ap,ac),"setter recovered failed prepare");
 check(d::prepareDrive1981Mono(a,48000,ap,d::DriveNeuralProfile::experimentalMacNeural,ab,ac),"explicit prepare after failure rejected");normalize(a);t.fail=int(t.calls)+47;auto audio=signal();const auto original=audio;check(!d::processDrive1981MonoBlock32(audio.data(),a,ac),"late active provider failure accepted");same(audio,original);t.fail=-1;check(!d::updateDrive1981Neural({.1f,.2f},a.recurrent,ac),"update recovered active latch");
 Trace pt;d::ProteinNeuralBindings pb{&m.b,{identity,&pt},&initial};d::ProteinNeuralContext pc;d::ProteinMonoState p;d::ProteinParameters pp;check(d::prepareProteinMono(p,48000,pp,d::DriveNeuralProfile::experimentalMacNeural,pb,pc),"Protein prepare rejected");normalize(p);pt.fail=int(pt.calls)+95;audio=signal();check(!d::processProteinMonoBlock32(audio.data(),p,pc),"Protein active failure accepted");same(audio,original);pt.fail=-1;check(!d::setProteinParameters(p,pp,pc),"Protein setter recovered latch");
 for(unsigned missing=0;missing<3;++missing){auto bad=pb;if(missing==0)bad.model=nullptr;if(missing==1)bad.activation.evaluate=nullptr;if(missing==2)bad.initialSeed=nullptr;const auto before=p;check(!d::prepareProteinMono(p,48000,pp,d::DriveNeuralProfile::experimentalMacNeural,bad,pc)&&!pc.prepared,"missing explicit dependency prepared");same(p,before);}
}
void nativeSelection(const Models& m){auto initial=seed();std::array<Trace,2> at{},pt{};dsp::NativeSignalParameters params;params.cabinetEnabled=false;params.gateEnabled=false;params.drive1981Profile=params.proteinProfile=d::DriveNeuralProfile::experimentalMacNeural;params.drive1981.bypassed=params.protein.bypassed=false;
 for(unsigned i=0;i<2;++i){params.drive1981NeuralBindings[i]={&m.a,{identity,&at[i]},&initial};params.proteinNeuralBindings[i]={&m.b,{identity,&pt[i]},&initial};}
 auto native=std::make_unique<dsp::NativeSignalPath>();native->prepare(48000,params);for(unsigned i=0;i<2;++i)check(at[i].calls==48&&pt[i].calls==96,"Native did not select explicit Mac prepares");native->setParameters(params);for(unsigned i=0;i<2;++i)check(at[i].calls==48&&pt[i].calls==96,"Native duplicate snapshot reprepared neural state");
 auto changed=params;changed.proteinProfile=d::DriveNeuralProfile::windowsPe;native->setParameters(changed);check(native->parameters().proteinProfile==d::DriveNeuralProfile::experimentalMacNeural,"Native silently switched profile");auto left=signal(),right=left;check(!native->processStereoBlock32(left.data(),right.data()),"Native profile mutation did not latch");native->setParameters(params);left=signal();right=left;check(!native->processStereoBlock32(left.data(),right.data()),"Native snapshot recovered latch");
 native->prepare(48000,params);for(unsigned i=0;i<2;++i)check(at[i].calls==96&&pt[i].calls==192,"Native explicit reprepare failed");
 auto missing=params;for(auto& b:missing.proteinNeuralBindings)b.initialSeed=nullptr;native->prepare(48000,missing);left=signal();right=left;check(!native->processStereoBlock32(left.data(),right.data()),"Native missing seed fell back to PE");
}
}
int main(){const auto old=fpcr();try{Models model;for(auto mode:std::array<std::uint64_t,2>{{0,std::uint64_t{1}<<24}}){FpScope fp(mode);peRegression();explicitMac(model);proteinControlDelivery(model);failureLatch(model);nativeSelection(model);check(fpcr()==mode,"FPCR not restored by backend/wrapper");}check(fpcr()==old,"harness did not restore caller FPCR");std::printf("{\"checks\":%u,\"fp_domains\":2,\"passed\":true}\n",checks);return 0;}catch(const std::exception& e){fpcr(old);std::fprintf(stderr,"check %u: %s\n",checks,e.what());return 1;}}
