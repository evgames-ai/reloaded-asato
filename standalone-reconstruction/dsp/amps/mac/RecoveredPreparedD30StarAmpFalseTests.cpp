#include "RecoveredPreparedD30StarAmp.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacStarActive.hpp"
#include <atomic>
#include <limits>
#include <new>

namespace {
namespace pe=reloaded::dsp::amps;namespace mac=pe::mac;namespace pt=preparedMixedTest;
std::atomic<bool> countHeap{false};std::atomic<unsigned> news{0},deletes{0};
unsigned faultMode=0,d30Calls=0,starCalls=0,checks=0,failures=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL OWN finite-false: %s\n",message);}}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr, %0"::"r"(v):"memory");}
bool ownFault(reloaded::dsp::GainState& output,reloaded::dsp::GainState& polarity){
    if(faultMode==0)return false;
    if(faultMode==1)output.current=std::numeric_limits<float>::infinity();
    else polarity.remainingSamples=std::numeric_limits<float>::infinity();
    return true;
}
struct Fixture {
    pt::Guarded<mac::PreparedD30StarAmpState> state;
    pt::Guarded<mac::PreparedD30StarAmpWork> work;
    pt::Guarded<std::array<float,32>> audio;
    bool intact()const{return state.intact()&&work.intact()&&audio.intact();}
};
// Test-only explicit prepared fixture. Never a production fresh/warm API.
void prepare(Fixture& f,unsigned selected){
    auto& s=f.state.value;
    mac::seedD30OwnerOperationalDefaults(s.d30Owner);
    mac::seedStarOwnerOperationalDefaults(s.starOwner);
    pt::require(mac::applyD30NeuralPrepareEffect(s.d30Owner.nativeCurrent.data(),mac::macD30ModelData(),s.d30Neural));
    pt::require(mac::snapD30GainsFromExistingNodeTargets(s.d30Owner,48000));
    pt::require(mac::applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),pt::modelData,s.starNeural));
    pt::require(mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000));
    pt::require(mac::forceOwnerPublic5(s.d30Owner)&&mac::forceOwnerPublic8(s.starOwner));
    pt::require(mac::forceOwnerMono5(s.d30Owner)&&mac::forceOwnerInner4(s.d30Owner,mac::macD30ModelData(),s.d30Neural)
        &&mac::forceOwnerOutputPolarity2(s.d30Owner));
    pt::require(mac::forceOwnerMono8(s.starOwner)&&mac::forceOwnerInner7(s.starOwner,pt::modelData,s.starNeural)
        &&mac::forceOwnerOutputPolarity2(s.starOwner));
    s.leadControls=pe::LeadControls{};pe::prepareLeadMono(48000,s.leadControls,-2,0,s.lead);
    const float values[]{s.leadControls.master,s.leadControls.presence,s.leadControls.bright,
        s.leadControls.shift,s.leadControls.gain,s.leadControls.bass,s.leadControls.middle,
        s.leadControls.treble,s.leadControls.volume,-2,float(selected)};
    for(unsigned i=0;i<11;++i){auto& n=s.otherPublic[i];const unsigned id=i+13;
        n.mode=id==23?1u:(id==15||id==16?2u:0u);n.current=n.target=values[i];n.dirty=0;}
    s.leadMaster.current=s.leadMaster.target=s.leadControls.master;s.leadMaster.steps=96;s.leadMaster.dirty=0;
    s.router.currentModel=s.router.requestedModel=selected;
    for(unsigned i=0;i<3;++i){s.router.fadeTiming[i]={48000,50};s.router.modelFade[i]={float(i==selected),float(i==selected),0};}
    for(unsigned i=0;i<32;++i)f.audio.value[i]=float(i+1)*.001f;
}
} // namespace

// OWN test-only link replacements. The real two Active objects are excluded
// from this executable; no fault hook is present in production/normal tests.
// All modes leave audio finite. Mode0 exercises accepted=false specifically;
// modes1/2 exercise full typed gain post-checks after accepted=true. They are
// boundary corruption negatives, not Source numerical equivalence cases.
namespace reloaded::dsp::amps::mac {
bool processD30ActiveBlock32(const float*,float*,const D30NativeControls&,D30ActiveLevels,
    const D30ModelData&,D30State&,GainState& output,GainState& polarity) noexcept {
    ++d30Calls;return ownFault(output,polarity);
}
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,
    const StarModelData&,StarCoreState&,GainState& output,GainState& polarity) noexcept {
    ++starCalls;return ownFault(output,polarity);
}
}
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){const auto saved=fpcr();
    for(std::uint64_t mode:{0ull,0x1000000ull}){fpcr(mode);
        for(unsigned selected=0;selected<2;++selected)for(faultMode=0;faultMode<3;++faultMode){
            Fixture f;prepare(f,selected);
            pt::require(mac::setPreparedD30StarAmpTarget(f.state.value,pe::AmpParameterId::cleanVolume,.81f));
            pt::require(mac::setPreparedD30StarAmpTarget(f.state.value,pe::AmpParameterId::crunchGain,.74f));
            const auto before=f.state.value;const auto audio=f.audio.value;
            const auto oldD30=d30Calls,oldStar=starCalls;
            countHeap=true;const bool accepted=mac::processPreparedD30StarAmpBlock32(f.audio.value.data(),pt::modelData,f.state.value,f.work.value);countHeap=false;
            expect(!accepted,"finite false or typed gain corruption rejects outer driver");
            expect(d30Calls==oldD30+unsigned(selected==0)&&starCalls==oldStar+unsigned(selected==1),"exactly the selected OWN stand-in runs once");
            expect(pt::same(f.state.value,before)&&pt::same(f.audio.value,audio)&&f.intact(),"entire State/audio rollback and canaries");
            float mapped;pt::require(mac::starGainTargetFromPhysical(.74f,mapped));
            expect(f.work.value.staged.d30Owner.nativeCurrent[0]==.81f&&f.work.value.staged.starOwner.nativeCurrent[0]==mapped,"earlier public and both downstream phases actually ran in Work");
            bool finite=true;for(float value:f.work.value.audio)finite&=std::isfinite(value);
            expect(finite,"Work audio remains finite; finite(audio) alone cannot reject these cases");
            expect(fpcr()==mode,"inherited FPCR preserved");
        }
    }
    fpcr(saved);expect(news==0&&deletes==0,"zero ordinary C++ new/delete during observed driver calls");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"d30_stand_in_calls\":%u,\"star_stand_in_calls\":%u,\"finite_false_calls\":4,\"own_gain_corruption_negatives\":8,\"new\":%u,\"delete\":%u,\"fpcr_modes\":[0,16777216],\"scope\":\"OWN_separate_link_boundary_only_not_Source_audio\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,d30Calls,starCalls,news.load(),deletes.load());
    return failures?1:0;
}
