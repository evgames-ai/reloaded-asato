// Own C++ regression driver; no copied code, mapper, or plugin APIs.
// The expected digests must be generated from the retained approved reference.
#include "eq/mac/RecoveredMacStereoEq.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace reloaded::dsp;
using namespace reloaded::dsp::eq;
namespace mac=reloaded::dsp::eq::mac;
namespace {
struct Event {std::uint32_t block,kind,index;float value;};
struct BankCase {std::uint32_t id,blocks,initialBypass,wave,index,delay;float db[9],hpf,lpf;const Event* events;std::size_t eventCount;};
struct ControlEvent {std::uint32_t kind;float value;};
#include "RetainedMacEqCases.inc"
#include "RetainedMacEqSignal.inc"
struct Golden {std::uint32_t kind,id,mode,records;const char* sha256;};
#if !defined(MAC_EQ_GOLDEN_CAPTURE)
#include "RetainedMacEqGoldens.inc"
#endif
float bits(std::uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
struct Digest {
    CC_SHA256_CTX context;std::uint32_t records=0;
    Digest(){CC_SHA256_Init(&context);}
    void append(const void* data,std::size_t size){CC_SHA256_Update(&context,data,static_cast<CC_LONG>(size));}
    template<class T>void value(const T& value){append(&value,sizeof(value));}
    void header(std::uint32_t kind,std::uint32_t id,std::uint32_t mode,std::uint32_t phase,std::uint32_t block){const std::uint32_t values[]{kind,id,mode,phase,block};append(values,sizeof(values));++records;}
    std::array<char,65> finish(){std::array<unsigned char,32> bytes;CC_SHA256_Final(bytes.data(),&context);std::array<char,65> result{};for(unsigned i=0;i<32;++i)std::snprintf(result.data()+i*2,3,"%02x",bytes[i]);return result;}
};
void bankDigest(Digest& d,unsigned id,unsigned mode,unsigned phase,unsigned block,const EqBankState& s,const mac::StageBypassFlags& flags,const std::array<float,32>& l,const std::array<float,32>& r){
    static_assert(sizeof(DynamicBand)==36&&sizeof(EqBiquadCoefficients)==20&&sizeof(GainState)==12&&sizeof(GainTiming)==8);
    d.header(0,id,mode,phase,block);d.value(s.dynamic.bands);d.value(s.dynamic.cascade.coefficients);
    for(const auto& channel:s.dynamic.cascade.channels)for(const auto& stage:channel){d.value(stage.z1);d.value(stage.z2);}
    for(const auto& channel:s.dynamic.cascade.channels)for(const auto& stage:channel)d.value(stage.wet);
    for(const auto& channel:s.dynamic.cascade.channels)for(const auto& stage:channel)d.value(stage.dry);
    d.value(flags);const std::uint8_t b[]{s.bypass.current,s.bypass.requested,s.bypass.transitioning,s.bypass.reserved};d.value(b);
    d.value(s.bypass.wetTiming);d.value(s.bypass.wet);d.value(s.bypass.dryTiming);d.value(s.bypass.dry);
    d.value(s.dryAlignment.delay);d.value(s.dryAlignment.index);d.value(s.dryAlignment.history);d.value(l);d.value(r);
}
void controlDigest(Digest& d,unsigned mode,unsigned step,const EqComboState& c,const BypassFade& b){
    d.header(1,8,mode,20,step);for(unsigned i=0;i<3;++i){d.value(c.timing[i]);d.value(c.fade[i]);}
    d.value(c.requested);d.value(c.current);d.value(c.transitioning);
    const std::uint8_t flags[]{b.current,b.requested,b.transitioning,b.reserved};d.value(flags);
    d.value(b.wetTiming);d.value(b.wet);d.value(b.dryTiming);d.value(b.dry);
}
void wave(const BankCase& c,unsigned block,std::array<float,32>& l,std::array<float,32>& r){
    for(unsigned i=0;i<32;++i){const unsigned frame=block*32+i;
        if(c.wave==2){l[i]=bits((frame&1?0x80000000u:0u)|(0x12345u+(frame%256)*17));r[i]=bits((frame&2?0x80000000u:0u)|(0x54321u-(frame%256)*3));continue;}
        if(c.wave==3){l[i]=frame<48000?0.f:bits(signalTail[frame-48000]);r[i]=l[i]*-.5f;continue;}
        std::uint32_t x=(frame+1+c.id*1024)*1664525u+1013904223u;x^=x>>13;x*=2246822519u;
        l[i]=(float(x>>8)*0x1p-24f-.5f)*.5f;r[i]=c.wave==0?l[i]:l[i]*-.5f+float(int(frame%7)-3)*.0078125f;
    }
}
struct FloatScope {
    std::uint64_t mode,status;
    explicit FloatScope(std::uint64_t bits){asm volatile("mrs %0, fpcr":"=r"(mode));asm volatile("mrs %0, fpsr":"=r"(status));asm volatile("msr fpcr, %0"::"r"(bits):"memory");std::uint64_t zero=0;asm volatile("msr fpsr, %0"::"r"(zero):"memory");}
    ~FloatScope(){asm volatile("msr fpcr, %0"::"r"(mode):"memory");asm volatile("msr fpsr, %0"::"r"(status):"memory");}
};
unsigned groups=0,failures=0,totalRecords=0;
void result(unsigned kind,unsigned id,unsigned mode,Digest& d){
    const auto hash=d.finish();++groups;totalRecords+=d.records;
#if defined(MAC_EQ_GOLDEN_CAPTURE)
    std::printf("%s{\"kind\":%u,\"id\":%u,\"mode\":%u,\"records\":%u,\"sha256\":\"%s\"}",groups>1?",":"",kind,id,mode,d.records,hash.data());
#else
    const Golden* found=nullptr;for(const auto& value:expectedGoldens)if(value.kind==kind&&value.id==id&&value.mode==mode)found=&value;
    if(!found||found->records!=d.records||std::strcmp(found->sha256,hash.data())!=0){++failures;std::fprintf(stderr,"golden mismatch kind=%u id=%u mode=%u records=%u SHA=%s\n",kind,id,mode,d.records,hash.data());}
#endif
}
}
int main(){
#if defined(MAC_EQ_GOLDEN_CAPTURE)
    std::printf("{\"kind\":\"own-digest-capture-not-reference\",\"groups\":[");
#endif
    for(unsigned mode:{0u,0x1000000u}){FloatScope fp(mode);
        for(const auto& c:bankCases){Digest digest;EqBankState s;mac::StageBypassFlags flags;std::array<float,32> l{},r{};mac::constructEqBankCold(s,flags);bankDigest(digest,c.id,mode,0,0,s,flags,l,r);
            s.dryAlignment.index=c.index;s.dryAlignment.delay=c.delay;mac::prepareEqBankSource48k(s,flags);bankDigest(digest,c.id,mode,1,0,s,flags,l,r);
            EqBankParameters p;for(unsigned i=0;i<9;++i)p.bandDecibels[i]=c.db[i];p.highpass=c.hpf;p.lowpass=c.lpf;p.bypassed=c.initialBypass;mac::setEqBankParameters(p,s,flags,true);bankDigest(digest,c.id,mode,2,0,s,flags,l,r);
            for(unsigned block=0;block<c.blocks;++block){for(unsigned e=0;e<c.eventCount;++e)if(c.events[e].block==block){const auto& event=c.events[e];bool apply=false,force=false;
                    if(event.kind==0){p.bandDecibels[event.index]=event.value;apply=true;}else if(event.kind==1){p.highpass=event.value;apply=true;}else if(event.kind==2){p.lowpass=event.value;apply=true;}else if(event.kind==3){p.bypassed=event.value!=0.f;apply=true;}else if(event.kind==4)mac::resetEqBankSource(s,flags);else if(event.kind==5){mac::prepareEqBankSource48k(s,flags);apply=force=true;}else if(event.kind==7){apply=force=true;}else if(event.kind==8){for(auto& channel:s.dynamic.cascade.channels)for(unsigned i=0;i<11;++i){channel[i].z1=bits(0x1234+i);channel[i].z2=bits(0x80005678+i);}}
                    if(apply)mac::setEqBankParameters(p,s,flags,force);bankDigest(digest,c.id,mode,10+event.kind,block,s,flags,l,r);
                }wave(c,block,l,r);mac::processEqBankBlock32(l.data(),r.data(),s);bankDigest(digest,c.id,mode,3,block,s,flags,l,r);
            }result(0,c.id,mode,digest);
        }
        Digest digest;EqComboState combo;combo.current=combo.requested=0;combo.transitioning=0;for(unsigned i=0;i<3;++i)combo.fade[i]={i?0.f:1.f,i?0.f:1.f,0.f};BypassFade bypass;
        for(unsigned step=0;step<controlEvents.size();++step){const auto event=controlEvents[step];if(event.kind==0)mac::detail::requestSelection(int(event.value),combo);else if(event.kind==1)mac::detail::requestBypass(event.value!=0.f,bypass);else for(unsigned count=0;count<unsigned(event.value);++count)for(unsigned gain=0;gain<5;++gain){std::array<float,32> l,r;l.fill(.25f);r.fill(-.125f);auto& value=gain<3?combo.fade[gain]:gain==3?bypass.wet:bypass.dry;mac::processStereoGainBlock32(l.data(),r.data(),value);}controlDigest(digest,mode,step,combo,bypass);}
        result(1,8,mode,digest);
    }
#if defined(MAC_EQ_GOLDEN_CAPTURE)
    std::printf("],\"records\":%u}\n",totalRecords);
#else
    if(groups!=18||totalRecords!=6472)++failures;
    std::printf("{\"passed\":%s,\"groups\":%u,\"records\":%u,\"failed\":%u,\"source\":\"retained-reviewed-prepared965a-reference\",\"new_original_calls\":0}\n",failures?"false":"true",groups,totalRecords,failures);
#endif
    return failures?1:0;
}
