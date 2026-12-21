#include "RecoveredMacD30MasterCurrent.hpp"
#include "MacD30ConditionerCorpus.hpp"
#include "MacD30CoreCorpus.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared D30 Master math tests require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
namespace data=reloaded::tests::macD30Corpus;
namespace corpus=reloaded::tests::macD30CoreCorpus;
using data::State;using data::Model;using data::Controls;using corpus::Audio;
using reloaded::dsp::GainState;
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,deliveries=0,finiteCases=0,rejections=0,pipelineBlocks=0;
unsigned long long legacyCurveDifferences=0,legacyLinearDifferences=0,unclampedCases=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",message);}}
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float f32(std::uint32_t word){return data::fromBits(word);}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){setFpcr(saved);}};
struct Observe{Observe(){observeHeap=true;}~Observe(){observeHeap=false;}};
template<class T>struct Guarded{
    std::array<unsigned char,32> before;T value{};std::array<unsigned char,32> after;
    Guarded(){before.fill(0xe7);after.fill(0x59);}
    bool intact()const{for(auto v:before)if(v!=0xe7)return false;for(auto v:after)if(v!=0x59)return false;return true;}
};
struct Packet{Guarded<Controls> raw;Guarded<mac::D30ActiveLevels> levels;};

// Interleaved immutable DATA copied from the source table, represented
// independently from the production split X/Y arrays. Its two source ranges
// are admitted by their fixed SHA before numerical cases.
constexpr std::array<std::uint32_t,22> tableWords{{
    0,0xc22e70a4,0x3dcccccd,0xc207999a,0x3e4ccccd,0xc12c28f6,
    0x3e99999a,0xc09570a4,0x3ecccccd,0xc02eb852,0x3f000000,0xbfe8f5c3,
    0x3f19999a,0xbf6b851f,0x3f333333,0xbea8f5c3,0x3f4ccccd,0xbcf5c28f,
    0x3f666666,0xbe0f5c29,0x3f800000,0}};
std::array<float,22> table{};
bool hashEqual(const void* bytes,unsigned count,const char* expected){
    unsigned char digest[32]{};CC_SHA256(bytes,count,digest);char text[65]{};
    for(unsigned i=0;i<32;++i)std::snprintf(text+2*i,3,"%02x",digest[i]);return !std::strcmp(text,expected);
}
struct Curves{float source,legacy;};
Curves referenceCurves(float current){
    for(unsigned right=1;right<11;++right){
        if(current<=table[2*right]){
            const float rx=table[2*right],lx=table[2*right-2];
            const float hy=table[2*right+1],ly=table[2*right-1];
            float source,legacy,width,height,offset,product,temporary;
            // OWN A64 arithmetic text, no target opcode bytes or calls. The
            // second output intentionally uses PE's different division order.
            asm volatile(
                "fsub %s[w],%s[rx],%s[lx]\n"
                "fsub %s[h],%s[hy],%s[ly]\n"
                "fsub %s[o],%s[cur],%s[lx]\n"
                "fmul %s[p],%s[h],%s[o]\n"
                "fdiv %s[t],%s[p],%s[w]\n"
                "fadd %s[src],%s[t],%s[ly]\n"
                "fdiv %s[t],%s[h],%s[w]\n"
                "fmul %s[p],%s[t],%s[o]\n"
                "fadd %s[old],%s[p],%s[ly]\n"
                :[src]"=&w"(source),[old]"=&w"(legacy),[w]"=&w"(width),[h]"=&w"(height),
                 [o]"=&w"(offset),[p]"=&w"(product),[t]"=&w"(temporary)
                :[rx]"w"(rx),[lx]"w"(lx),[hy]"w"(hy),[ly]"w"(ly),[cur]"w"(current));
            return {source,legacy};
        }
    }
    return {table[21],table[21]};
}
float multiply(float a,float b){float result;asm volatile("fmul %s[r],%s[a],%s[b]" :[r]"=w"(result):[a]"w"(a),[b]"w"(b));return result;}
float referenceLinear(float curve){return ::__exp10f(multiply(curve,f32(0x3d4ccccd)));}

void scalarCase(float current,std::uint64_t mode){
    expect(std::isfinite(current),"only finite inputs enter scalar accepted corpus");++finiteCases;
    Packet actual;actual.raw.value={{f32(0x7fc12345),-0.f,.375f,f32(1)}};
    // Unrelated fields intentionally carry opaque initialized nonfinite bits.
    // This delivery is not whole-packet validation for subsequent active math.
    actual.levels.value={f32(0xffc54321),f32(0x7f800000),f32(0xff800000)};
    Packet expected=actual;const auto curves=referenceCurves(current);
    expected.raw.value[2]=current;expected.levels.value.compensationLinear=referenceLinear(curves.source);
    const float legacyLinear=referenceLinear(curves.legacy);
    legacyCurveDifferences+=bits(curves.source)!=bits(curves.legacy);
    legacyLinearDifferences+=bits(expected.levels.value.compensationLinear)!=bits(legacyLinear);
    bool ok;{Observe observe;ok=mac::deliverD30MasterCurrent(current,actual.raw.value,actual.levels.value);}++deliveries;
    expect(ok,"finite current accepted including overshoot/extreme");
    expect(!std::memcmp(&actual,&expected,sizeof(Packet)),"only Raw4 slot2 and compensation change to independent expected bits");
    expect(bits(actual.raw.value[2])==bits(current),"current raw bits preserved including signedzero/denormal");
    expect(std::isfinite(actual.levels.value.compensationLinear),"source finite-current domain produces finite linear result");
    const auto settled=actual;
    {Observe observe;ok=mac::deliverD30MasterCurrent(actual.raw.value[2],actual.raw.value,actual.levels.value);}++deliveries;
    expect(ok&&!std::memcmp(&actual,&settled,sizeof(Packet)),"repeated current delivery is stable without a new ramp/default");
    expect(actual.raw.intact()&&actual.levels.intact()&&fpcr()==mode,"scalar canaries and FPCR");
    if(current<0.f||current>1.f){++unclampedCases;expect(bits(actual.raw.value[2])==bits(current),"out-of-range finite current was not normalized");}
}

std::vector<float> makeCurrents(){
    std::vector<float> values;values.reserve(26000);
    for(auto word:{0u,0x80000000u,1u,0x80000001u,0x007fffffu,0x807fffffu,
        0x00800000u,0x80800000u,0x3f800001u,0x3fffffffu,0x7f7fffffu,0xff7fffffu})values.push_back(f32(word));
    for(unsigned i=0;i<11;++i){const float point=table[2*i];values.push_back(point);
        values.push_back(std::nextafter(point,-INFINITY));values.push_back(std::nextafter(point,INFINITY));}
    for(int step=-256;step<=8448;++step)values.push_back(float(step)*0x1p-13f);
    std::uint32_t seed=0xd30ca117u;
    for(unsigned i=0;i<16384;++i){seed=seed*1664525u+1013904223u;auto word=seed;
        if((word&0x7f800000u)==0x7f800000u)word^=0x00800000u;
        values.push_back(f32(word));}
    return values;
}
void rejectedCases(std::uint64_t mode){
    for(auto word:{0x7fc12345u,0xffc54321u,0x7f800001u,0xff800001u,0x7f800000u,0xff800000u}){
        Packet p;p.raw.value={{.1f,.2f,-0.f,.4f}};p.levels.value={.25f,.75f,1.5f};const auto before=p;
        bool accepted;{Observe observe;accepted=mac::deliverD30MasterCurrent(f32(word),p.raw.value,p.levels.value);}++deliveries;++rejections;
        expect(!accepted&&!std::memcmp(&p,&before,sizeof(Packet)),"nonfinite current rejected before any write");
        expect(fpcr()==mode,"rejection preserves FPCR");
    }
}
void independentGain(Audio& samples,GainState& state){
    std::array<float,3> copy{{state.current,state.target,state.remainingSamples}};
    ownedMacMonoGain::process(samples.data(),copy.data());state={copy[0],copy[1],copy[2]};
}
struct Channel {Guarded<State> neural;Guarded<GainState> output,polarity;};
void explicitActive(const Audio& input,Audio& output,const Controls& raw,mac::D30ActiveLevels levels,const Model& model,Channel& s){
    for(unsigned i=0;i<32;++i)output[i]=multiply(input[i],levels.inputLinear);
    expect(mac::updateD30Condition(raw,model,s.neural.value),"explicit conditioned Raw4 accepts");
    mac::processD30CoreBlock32(output.data(),output.data(),model,s.neural.value);
    for(auto& sample:output)sample=multiply(sample,levels.compensationLinear);
    for(auto& sample:output)sample=multiply(sample,levels.outputLinear);
    independentGain(output,s.output.value);independentGain(output,s.polarity.value);
}
void pipeline(const Model& model,std::uint64_t mode){
    for(unsigned scenario=0;scenario<4;++scenario){
        Packet p;p.raw.value={{.25f,.75f,.5f,.4f}};
        // Explicit OWN fixture uses values found in local cold stores, without
        // claiming these levels/model/state equal source prepare-return state.
        p.levels.value={f32(0x3e361887),.5f,f32(0x3f8f9e4d)};
        Channel actual,expected;actual.neural.value=data::makeInitialState(scenario%2);
        actual.output.value={.25f,1.f,96};actual.polarity.value={1.f,-1.f,200};expected=actual;
        Packet reference=p;
        const std::array<float,12> steps{{0,.1f,.5f,.8f,.9f,.85f,1,
            f32(0x3f800001),f32(0xb01e0000),.25f,.75f,.4f}};
        for(unsigned block=0;block<48;++block){const float current=steps[block%steps.size()];
            reference.raw.value[2]=current;reference.levels.value.compensationLinear=referenceLinear(referenceCurves(current).source);
            const auto input=corpus::inputFor(scenario,block%16);Audio expectedAudio{};
            explicitActive(input,expectedAudio,reference.raw.value,reference.levels.value,model,expected);
            Guarded<std::array<float,40>> source,dest;source.value.fill(.375f);dest.value.fill(-.375f);
            const unsigned offset=4+scenario;float* in=source.value.data()+offset;std::memcpy(in,input.data(),128);
            float* out=block%2==0?in:dest.value.data()+offset;
            bool delivered,processed;
            {Observe observe;delivered=mac::deliverD30MasterCurrent(current,p.raw.value,p.levels.value);
                processed=delivered&&mac::processD30ActiveBlock32(in,out,p.raw.value,p.levels.value,model,
                    actual.neural.value,actual.output.value,actual.polarity.value);}++deliveries;++pipelineBlocks;
            expect(delivered&&processed,"Master delivery and prepared active path accepted");
            expect(!std::memcmp(&p,&reference,sizeof(Packet)),"delivered prepared controls/levels match independently set fields");
            expect(!std::memcmp(out,expectedAudio.data(),128)&&!std::memcmp(&actual,&expected,sizeof(Channel)),"Master-to-audio complete neural/gain/audio match");
            expect(p.raw.intact()&&p.levels.intact()&&actual.neural.intact()&&actual.output.intact()&&actual.polarity.intact()
                &&source.intact()&&dest.intact()&&fpcr()==mode,"pipeline guards and FPCR");
            bool boundaries=true;
            for(unsigned i=0;i<40;++i)if(i<offset||i>=offset+32)
                boundaries=boundaries&&source.value[i]==.375f&&dest.value[i]==-.375f;
            expect(boundaries,"four-byte audio windows preserve their inner prefix/suffix");
            if(out!=in)expect(!std::memcmp(in,input.data(),128),"disjoint pipeline input unchanged");
        }
    }
}
}
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;std::memcpy(table.data(),tableWords.data(),88);
    expect(hashEqual(tableWords.data(),80,"5c5eb73daac777900458bd807ce985d96ce0cd7e989695c3df85b51588f6ab35"),"source first80B table SHA");
    expect(hashEqual(tableWords.data()+20,8,"434b26042aff3fb844a4c4c6be0d81a079b0ce84cfb8190679024404e5dc4822"),"separate final[1,0] pair SHA");
    auto model=std::make_unique<Guarded<Model>>();data::makeModel(0,model->value);
    expect(hashEqual(&model->value,sizeof(Model),corpus::modelSha256[0]),"existing explicit model data SHA");
    const auto currents=makeCurrents();
    for(auto mode:data::modes){setFpcr(mode);expect(fpcr()==mode,"set explicit FPCR0/FZ1");
        for(auto current:currents)scalarCase(current,mode);
        rejectedCases(mode);pipeline(model->value,mode);
        Controls a{{0,0,0,0}},b=a;mac::D30ActiveLevels x{1,0,1},y=x;
        bool acceptedA,acceptedB;
        {Observe observe;acceptedA=mac::deliverD30MasterCurrent(f32(0x3f4ccccd),a,x);
            acceptedB=mac::deliverD30MasterCurrent(f32(0x3f666666),b,y);}deliveries+=2;
        expect(acceptedA&&acceptedB&&x.compensationLinear>y.compensationLinear,"declining source compensation .8->.9 preserved");
    }
    expect(model->intact()&&hashEqual(&model->value,sizeof(Model),corpus::modelSha256[0]),"entire model immutable with canaries");
    expect(legacyCurveDifferences>0&&legacyLinearDifferences>0&&unclampedCases>0,"witnesses distinguish source division order and unclamped currents");
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during direct delivered/active calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"finite_cases_per_mode\":%zu,\"finite_case_evaluations\":%llu,\"delivery_calls\":%llu,\"rejections\":%llu,\"pipeline_blocks\":%llu,\"legacy_curve_differences\":%llu,\"legacy_linear_differences\":%llu,\"unclamped_cases\":%llu,\"new\":%llu,\"delete\":%llu,\"new_original_calls\":0,\"qualification\":\"owned_static_arithmetic_and_prepared_wiring_not_original_callback_or_owner\"}\n",
        failures?"false":"true",checks,failures,currents.size(),finiteCases,deliveries,rejections,pipelineBlocks,
        legacyCurveDifferences,legacyLinearDifferences,unclampedCases,news.load(),deletes.load());
    return failures?1:0;
}
