#if defined(__APPLE__) && defined(__aarch64__)
#include "mac_room_prepare_v1/Filter.hpp"
#endif
#include "RecoveredTapeControls.hpp"
#include "RecoveredTapeDelayLifecycle.hpp"
#include "RecoveredTapeLifecycle.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
template<class T>T get(const void*b,unsigned o) noexcept {T x;std::memcpy(&x,static_cast<const std::uint8_t*>(b)+o,sizeof(T));return x;}
template<class T>void put(void*b,unsigned o,const T&x) noexcept {std::memcpy(static_cast<std::uint8_t*>(b)+o,&x,sizeof(T));}
void target(void*b,unsigned o,float x) noexcept {auto p=get<TapeControlParameter>(b,o);setTapeControlTarget(p,x);put(b,o,p);}
template<class F>void advance(void*b,unsigned o,bool force,F callback) noexcept {
    auto p=get<TapeControlParameter>(b,o);if(advanceTapeControl(p,force)){put(b,o,p);callback(p.current);}
}
void initializeParameter(void*b,unsigned o,float x,unsigned type=0,unsigned blocks=0) noexcept {
    TapeControlParameter p{};p.type=type;p.defaultValue=p.target=p.current=x;p.skew=1;p.blocks=blocks;p.flags=1;put(b,o,p);
}
void seedBand(void*b,RecoveredFilterType type,float db,float frequency,float q=.5f) noexcept {
    initializeParameter(b,0,float(static_cast<unsigned>(type)),1);
    initializeParameter(b,0x40,db,0,72);initializeParameter(b,0x80,frequency,0,72);
    initializeParameter(b,0xc0,q,0,72);initializeParameter(b,0x100,0);
}
template<class Band>bool updateBand(Band&b,bool force,TapeProcessingProfile profile) noexcept {
    constexpr bool stereo=std::is_same_v<Band,TapeStereoBand>;
    constexpr unsigned pending=stereo?0x1cc:0x190;
    constexpr unsigned dirty=pending+20;
    for(unsigned i=0;i<5;++i)advance(&b,i*64,force,[&](float x){
        if(i==4)setTapeSourceGainTarget(b.gain,amps::pow10ForAudio(x*.05f));
        else{
            if(i==0)put(&b,pending+16,static_cast<std::uint32_t>(std::round(x)));
            if(i==1)put(&b,pending+12,amps::pow10ForAudio(x*.05f));
            if(i==2)put(&b,pending+4,std::fmax(x,1.0f));
            if(i==3)put(&b,pending+8,std::fmax(x,.001f));
            put(&b,dirty,std::uint8_t(1));
        }
    });
    if(get<std::uint8_t>(&b,dirty)==0)return true;
    const float f=get<float>(&b,pending+4),q=get<float>(&b,pending+8),gain=get<float>(&b,pending+12);
    const auto type=static_cast<RecoveredFilterType>(get<std::uint32_t>(&b,pending+16));
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==TapeProcessingProfile::experimentalMacPrimitives){
        namespace filters = reloaded::dsp::experimental::mac_room_prepare_v1;
        filters::FilterSection calculated{};
        if constexpr(stereo) {
            calculated.sampleRate=b.filters[0].sampleRate;
            if(b.filters[1].sampleRate!=calculated.sampleRate)return false;
        }else calculated.sampleRate=b.filter.sampleRate;
        if(filters::calculateSection(calculated,static_cast<std::uint32_t>(type),f,q,gain,1.f,
                                     filters::selectedDispatch,filters::systemFilterMath())
           !=filters::FilterResult::updated)return false;
        const auto install=[&](auto& section){
            section.frequency=f;section.q=q;section.gain=gain;
            section.type=static_cast<unsigned>(type);section.scale=1.f;
            std::copy(calculated.coefficients.begin(),calculated.coefficients.end(),section.coefficients.begin());
        };
        if constexpr(stereo){for(auto& section:b.filters)install(section);}
        else install(b.filter);
    }else
#else
    (void)profile;
#endif
    if constexpr(stereo)setTapeStereoBandCoefficients(b,type,f,q,gain);
    else{auto& s=b.filter;s.frequency=f;s.q=q;s.gain=gain;s.type=static_cast<unsigned>(type);s.scale=1;
        const auto c=makeRecoveredFilterCoefficients(type,f,q,gain,s.sampleRate);std::memcpy(s.coefficients.data(),&c,sizeof(c));}
    put(&b,dirty,std::uint8_t(0));
    return true;
}
bool valid(const TapeDelaySettings&s) noexcept {
    const auto unit=[](float x){return x>=0&&x<=1;};
    return unit(s.mix)&&s.tempo>=40&&s.tempo<=240&&s.timeMilliseconds>=16&&s.timeMilliseconds<=2500
        &&s.mode<4&&s.syncMode<3&&s.syncNote<21&&unit(s.feedback)&&unit(s.tapeModulation)&&unit(s.tapeDrive)
        &&unit(s.treble)&&unit(s.bass)&&unit(s.width);
}
std::array<float,14> values(const TapeDelaySettings&s) noexcept {
    return {s.mix,s.tempo,float(s.mode),float(s.syncMode),s.timeMilliseconds,float(s.syncNote),s.feedback,
            s.tapeModulation,s.tapeDrive,s.treble,s.bass,s.width,0,float(!s.active)};
}
}
// Supplied scalar graph only; OWN descriptors/count/readers keep their policy.
float recoveredMacTapeHeadTargetMilliseconds(float time,float width,float ratio,float d) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float q=1.0f-width;
    const float first=ratio*time;
    const float inverse=1.0f-d;
    const float factor=std::fma(q,d,inverse);
    const float product=first*factor;
    const float bounded=std::fmin(product,2500.0f);
    const float shifted=bounded+(-5.0f);
    return std::fmax(shifted,16.0f);
}
// Supplied ratio/tempo arithmetic only; OWN selection and cadence stay separate.
float recoveredMacTapeSyncTimeMilliseconds(float ratio,float tempo) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float product=ratio*60000.0f;
    return product/tempo;
}
// Supplied-value affine at Mac16f5434..5468. The surrounding OWN controller,
// its descriptor/timing policy and its initialization seeds remain separate.
static float macControllerTimeShape(float time) noexcept {
    const std::uint32_t slopeWord=0xbb8e7835u,interceptWord=0x3fbd37a7u;
    float slope,intercept;
    std::memcpy(&slope,&slopeWord,sizeof(slope));
    std::memcpy(&intercept,&interceptWord,sizeof(intercept));
    const float clamped=std::fmax(std::fmin(time,340.0f),110.0f);
    return std::fma(clamped,slope,intercept);
}
static bool updateControllerForProfile(TapeDelayObject&o,bool force,TapeProcessingProfile profile) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto& dsp=o.dsp;auto&core=dsp.core;
    const auto mode=get<std::int32_t>(&o,0x53c);const auto previousMode=get<std::int32_t>(&o,0x538);
    const float width=get<float>(&o,0x384),oldWidth=get<float>(&o,0x380);
    const bool sameMode=mode==previousMode,sameWidth=width==oldWidth;
    if(!sameWidth)put(&o,0x380,width);
    if(!sameMode)put(&o,0x538,mode);
    if(!sameMode||!sameWidth){
        const auto& heads=recoveredTapeMode(static_cast<unsigned>(mode));
        for(unsigned j=0;j<4;++j){
            auto& h=core.heads[j];const auto&p=heads[j];
            target(h.parameters.data(),8,p.level);
            const float pan=p.pan-((1.0f-width)*p.pan)*p.widthPan;
            target(h.parameters.data(),0x48,pan);
        }
    }
    const auto sync=get<std::int32_t>(&o,0x38c);const auto note=get<std::int32_t>(&o,0x390);
    const bool timeDirty=get<std::uint8_t>(&o,0x388)!=0;
    // A changed mode takes the original direct branch to the head update.
    // A simultaneous sync/time dirty flag is serviced on the following tick.
    if(timeDirty&&sameMode){const float tempo=get<float>(&o,sync==1?0x39c:0x3a0);
        if(tempo>0){
            if(profile==TapeProcessingProfile::experimentalMacPrimitives)
                put(&o,0x3a4,recoveredMacTapeSyncTimeMilliseconds(recoveredTapeSyncRatio(static_cast<unsigned>(note)),tempo));
            else put(&o,0x3a4,(60000.0f/tempo)*recoveredTapeSyncRatio(static_cast<unsigned>(note)));
        }
        put(&o,0x388,std::uint8_t(0));
    }
    const float time=get<float>(&o,sync==0?0x394:0x3a4);
    if(!sameMode||!sameWidth||timeDirty){const auto&heads=recoveredTapeMode(static_cast<unsigned>(mode));
        for(unsigned j=0;j<4;++j){const auto&p=heads[j];
            float desired;
            if(profile==TapeProcessingProfile::experimentalMacPrimitives)
                desired=recoveredMacTapeHeadTargetMilliseconds(time,width,p.timeRatio,p.timeWidthOffset);
            else{
                const float factor=(1.0f-width)*p.timeWidthOffset+(1.0f-p.timeWidthOffset);
                desired=std::fmax(std::fmin((factor*time)*p.timeRatio,2500.0f)-5.0f,16.0f);
            }
            core.readers[j]->targetMilliseconds=desired;
            if(get<std::uint8_t>(&o,0x31a8)!=0)core.readers[j]->currentMilliseconds=desired;
        }
    }
    const float shape=profile==TapeProcessingProfile::experimentalMacPrimitives
        ?macControllerTimeShape(time):recoveredTapeTimeShape(time);
    target(&o,0xff8,shape);target(&o,0x11d0,shape);
    if(!updateBand(dsp.inputFilters.bands[1],force,profile)||!updateBand(dsp.inputFilters.bands[0],force,profile))return false;
    advance(&o,0xbe8,force,[&](float x){setTapeSourceGainTarget(core.feedbackGain,x*.01f);});
    advance(&o,0x1fb0,force,[&](float x){setTapeGateThresholdDb(core.gate,x);});
    advance(&o,0x1190,force,[&](float x){setTapeModulationLevel(core.modulation,x);});
    bool modulationAccepted=true;
    advance(&o,0x11d0,force,[&](float x){
        const bool accepted=setTapeModulationShapeForProfile(core.modulation.model,x,profile);
        if(profile==TapeProcessingProfile::experimentalMacPrimitives&&!accepted)modulationAccepted=false;
    });
    if(!modulationAccepted)return false;
    advance(&o,0xf78,force,[&](float x){setTapeSaturationInputDb(core.saturation,x);});
    advance(&o,0xfb8,force,[&](float x){setTapeSaturationOutputDb(core.saturation,x);});
    advance(&o,0xff8,force,[&](float x){setTapeSaturationDrive(core.saturation,x);});
    if(!updateBand(core.filters.bands[1],force,profile)||!updateBand(core.filters.bands[0],force,profile))return false;
    for(auto&h:core.heads){
        const auto place=[&](float pan,float level){
            if(profile!=TapeProcessingProfile::experimentalMacPrimitives){
                setTapeHeadPanAndLevel(h,pan,level);
                return;
            }
            h.pan=pan;h.level=level;
            const float position=std::fma(pan,.005f,.5f);
            const float right=std::fmin(1.f,position*2.f);
            const float left=std::fmin(1.f,std::fma(-pan,.005f,.5f)*2.f);
            setTapeSourceGainTarget(h.left,left*level);
            setTapeSourceGainTarget(h.right,right*level);
            // Forced preparation publishes the exact endpoints, including
            // cross-channel gains below the ordinary scheduler epsilon.
            if(force){
                h.left.target=left*level;
                h.right.target=right*level;
            }
        };
        advance(h.parameters.data(),8,force,[&](float x){place(h.pan,x);});
        advance(h.parameters.data(),0x48,force,[&](float x){place(x,h.level);});
    }
    for(unsigned j=3;j>0;--j)if(!updateBand(dsp.tone[j-1],force,profile))return false;
    advance(&o,0x588,force,[&](float x){setTapeSourceGainTarget(dsp.driveCompensation,amps::pow10ForAudio(x*.05f));});
    advance(&o,0x5c8,force,[&](float x){setTapeSourceGainTarget(dsp.polarity,std::round(x)>0?-1.0f:1.0f);});
    return true;
}
void updateRecoveredTapeController(TapeDelayObject&o,bool force) noexcept {
    (void)updateControllerForProfile(o,force,TapeProcessingProfile::windowsPe);
}
RecoveredTapeDelay::RecoveredTapeDelay():ring(240032,0.0f){}
bool RecoveredTapeDelay::prepare(float fs,const TapeDelaySettings&s) noexcept {
    return prepare(fs,s,TapeProcessingProfile::windowsPe);
}
bool RecoveredTapeDelay::prepare(float fs,const TapeDelaySettings&s,TapeProcessingProfile profile) noexcept {
    TapeProcessingContext next;
    if(!prepareTapeProcessing(profile,fs,next)){processing=next;return false;}
    if(!prepareNumeric(fs,s,profile)){
        // Preserve legacy PE failed-prepare ownership. A rejected experimental
        // selection is a new rejected epoch, never an implicit PE fallback.
        if(profile!=TapeProcessingProfile::windowsPe){rejectTapeProcessing(next);processing=next;}
        return false;
    }
    processing=next;return true;
}
bool RecoveredTapeDelay::prepareNumeric(float fs,const TapeDelaySettings&s,TapeProcessingProfile profile) noexcept {
    if(!(fs>=22050&&fs<=96000)||!valid(s))return false;
    // Reused original preparation is qualified on its non-allocating branch.
    // A rate change uses fresh owned storage so an old cursor cannot address
    // beyond the new ring size; the application graph itself stays at48k.
    if(!ready||fs!=rate)return initializeCold(fs,s,profile);
    if(!canPrepareTapeCoreNoAllocation(object.dsp.core,fs))return false;
    const auto requested=s;
    if(!setSettings(requested)||!prepareTapeDelayExisting(object,arena,fs))return false;
    // Source61ff30 delivers public targets AFTER61c7b0 prepares existing DSP.
    // Tap12 remains the explicit timestamp API's separate, nonnumeric scope.
    advanceParameters(true);return updateControllerForProfile(object,true,profile);
}
bool RecoveredTapeDelay::initializeCold(float fs,const TapeDelaySettings&s,TapeProcessingProfile profile) noexcept {
    if(!(fs>=22050&&fs<=96000)||!valid(s))return false;
    rate=fs;selected=s;object={};
    const float ms=s.syncMode==0?s.timeMilliseconds:(60000.0f/s.tempo)*recoveredTapeSyncRatio(s.syncNote);
    const float shape=recoveredTapeTimeShape(ms);
    auto&d=object.dsp;auto&c=d.core;
    const auto count=32-static_cast<std::int32_t>((rate*-2500.0f)*.001f);
    std::fill_n(ring.data(),static_cast<std::size_t>(count),0.0f);c.ring={ring.data(),count,rate,0,0};
    for(unsigned j=0;j<4;++j){prepareTapeFractionalReader(readers[j],c.ring,rate,16.0f);readers[j].lastMilliseconds=0;c.readers[j]=&readers[j];}
    resetTapeSaturation(c.saturation,arena,rate,shape*10.0f);
    resetRecoveredTapeWowFlutter(c.modulation,rate,recoveredTapeModulationLevel(s.tapeModulation),shape);
    resetTapeGate(c.gate,-103.0f);
    // The outer 61b790 constructor overrides the nested band defaults.
    prepareTapeMonoBand(c.filters.bands[0],rate,RecoveredFilterType::lowpassSecond,6000.0f,0x1.69fbe8p-1f,1.0f);
    prepareTapeMonoBand(c.filters.bands[1],rate,RecoveredFilterType::highpassSecond,150.0f,0x1.69fbe8p-1f,1.0f);
    bindTapeSaturationStorage(c.saturation,arena);bindTapeWowFlutterStorage(c.modulation);
    initializeRecoveredTapeProfileTables(&object);
    const auto top=values(s);
    for(unsigned j=0;j<14;++j)initializeParameter(&object,j*64,top[j],j==2||j==3||j==5?1:j>=12?2:0,j==7||j==8||j==11?50:0);
    initializeParameter(&object,0x588,0);initializeParameter(&object,0x5c8,0);
    initializeParameter(&object,0xbe8,0);initializeParameter(&object,0xf78,0);initializeParameter(&object,0xfb8,0);
    initializeParameter(&object,0xff8,.5f);initializeParameter(&object,0x1190,.5f);initializeParameter(&object,0x11d0,.5f);
    initializeParameter(&object,0x1fb0,-103.0f);
    d.driveCompensation={rate,20,1,1,0};d.polarity={rate,100,1,1,0};
    d.bypassDry={rate,10,0,0,0};d.input={rate,10,1,1,0};
    d.delayedDry={rate,10,0,0,0};d.wet={rate,10,1,1,0};d.mix=1.0f;
    seedBand(&d.inputFilters.bands[0],RecoveredFilterType::highShelfSecond,-0x1.0d70a4p+2f,0x1.16b8ccp+13f,0x1.1be76cp+0f);
    seedBand(&d.inputFilters.bands[1],RecoveredFilterType::highpassFirst,0,0x1.d4c084p+4f,0x1.69fbe8p-1f);
    for(auto&b:d.inputFilters.bands){b.filter.sampleRate=rate;b.gain={rate,10,1,1,0};}
    seedBand(&c.filters.bands[0],RecoveredFilterType::lowpassSecond,0,6000.0f,0x1.69fbe8p-1f);
    seedBand(&c.filters.bands[1],RecoveredFilterType::highpassSecond,0,150.0f,0x1.69fbe8p-1f);
    const auto t=recoveredTapeToneTargets(s.treble,s.bass);
    seedBand(&d.tone[0],RecoveredFilterType::peak,t.midDb,t.midFrequency);
    seedBand(&d.tone[1],RecoveredFilterType::lowShelfSecond,t.bassDb,t.bassFrequency);
    seedBand(&d.tone[2],RecoveredFilterType::highShelfFirst,t.trebleDb,t.trebleFrequency);
    for(auto&b:d.tone){for(auto&f:b.filters)f.sampleRate=rate;b.gain={rate,10,1,1,0};}
    for(auto&h:c.heads){initializeParameter(h.parameters.data(),8,1);initializeParameter(h.parameters.data(),0x48,0);h.left={48000,10,0,0,0};h.right={48000,10,0,0,0};h.pan=0;h.level=1;}
    c.feedbackGain={48000,10,0,0,0};
    put(&object,0x538,std::int32_t(-1));put(&object,0x39c,s.tempo);put(&object,0x3a0,s.tempo);
    put(&object,0x31a8,std::uint8_t(1));
    advanceParameters(true);
    if(!updateControllerForProfile(object,true,profile)){
        // Only the new Mac coefficient refusal reaches this branch. This also
        // latches direct reinitializeForSettings; old preflight errors stay as-is.
        if(profile==TapeProcessingProfile::experimentalMacPrimitives)rejectTapeProcessing(processing);
        return false;
    }
    ready=true;return true;
}
void RecoveredTapeDelay::advanceParameters(bool force) noexcept {
    for(unsigned j=0;j<14;++j){if(j==12)continue;advance(&object,j*64,force,[&](float x){applyRecoveredTapeControllerCallback(&object,j,x);});}
}
bool RecoveredTapeDelay::setSettings(const TapeDelaySettings&s) noexcept {
    if(!valid(s))return false;
    const auto v=values(s),old=values(selected);
    for(unsigned j=0;j<14;++j)if(j!=12&&v[j]!=old[j])target(&object,j*64,v[j]);
    selected=s;return true;
}
bool RecoveredTapeDelay::setHostTempo(float bpm) noexcept {
    if(!(bpm>0&&std::isfinite(bpm)))return false;
    if(get<float>(&object,0x39c)!=bpm&&get<int>(&object,0x38c)==1)put(&object,0x388,std::uint8_t(1));
    put(&object,0x39c,bpm);return true;
}
void RecoveredTapeDelay::processBlock32(float*left,float*right) noexcept {
    (void)processBlock32Checked(left,right);
}
bool RecoveredTapeDelay::processBlock32Checked(float*left,float*right) noexcept {
    if(!ready||!validateTapeProcessing(processing))return false;
    advanceParameters();
    if(!updateControllerForProfile(object,false,processing.profile)){
        rejectTapeProcessing(processing);return false;
    }
    put(&object,0x31a8,std::uint8_t(0));
    return processTapeDelayBlock32(left,right,object.dsp,arena,processing);
}
bool RecoveredTapeDelay::resetForSettings(const TapeDelaySettings&s) noexcept {return prepare(rate,s,processing.profile);}
bool RecoveredTapeDelay::reinitializeForSettings(const TapeDelaySettings&s) noexcept {return initializeCold(rate,s,processing.profile);}
void RecoveredTapeDelay::reset() noexcept {if(ready)resetTapeDelaySource(object,arena);}
}
