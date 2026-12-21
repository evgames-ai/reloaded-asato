// Own A64 transcription and structural tests. No original code/plugin is run.
#include "RecoveredMacResampling.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

extern "C" float ownedMacResamplingOutput(const float*,const float*,std::uint32_t,
                                          std::uint32_t,std::uint32_t,float);
namespace {
std::atomic<bool> track{false};std::atomic<unsigned> allocations{0};
void* allocate(std::size_t n){if(track)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
}
void* operator new(std::size_t n){return allocate(n);}void* operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}

using namespace reloaded::dsp::amps;
namespace mac=reloaded::dsp::amps::mac;
namespace {
std::uint32_t rng=0x7c319ba1u;
std::uint32_t next(){rng=rng*1664525u+1013904223u;return rng;}
float bits(std::uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
std::uint32_t word(float f){std::uint32_t x;std::memcpy(&x,&f,4);return x;}
float noise(){return (float(next()>>8)*0x1p-24f-.5f)*.5f;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
struct FpScope {std::uint64_t mode=fpcr(),status;explicit FpScope(std::uint64_t x){asm volatile("mrs %0, fpsr":"=r"(status));asm volatile("msr fpcr, %0"::"r"(x):"memory");}~FpScope(){asm volatile("msr fpcr, %0"::"r"(mode):"memory");asm volatile("msr fpsr, %0"::"r"(status):"memory");}};
struct Output {
    std::array<std::uint32_t,16> prefix;
    std::array<float,4096> data;
    std::array<std::uint32_t,16> suffix;
    Output(){prefix.fill(0xa53c1a5u);suffix=prefix;for(auto& x:data)x=bits(0x4a123456);}
    bool guards()const{return std::all_of(prefix.begin(),prefix.end(),[](auto x){return x==0xa53c1a5u;})&&std::all_of(suffix.begin(),suffix.end(),[](auto x){return x==0xa53c1a5u;});}
};
std::size_t ownA64Reference(const float* in,std::size_t n,float* out,ResamplingState& s){
    const auto& m=ampResamplingModel(s);const float reciprocal=1.f/float(m.outputRate);std::size_t written=0;
    for(std::size_t i=0;i<n;++i){std::memmove(s.history.data()+1,s.history.data(),(m.taps-1)*sizeof(float));s.history[0]=in[i];
        const std::uint64_t accumulated=std::uint64_t(s.phase)+m.outputRate;
        const auto outputs=accumulated/m.inputRate;
        for(std::uint64_t j=1;j<=outputs;++j){const auto distance=std::uint32_t(j*m.inputRate-s.phase);out[written++]=ownedMacResamplingOutput(s.history.data(),m.coefficients.data(),m.taps,m.degree,distance,reciprocal);}
        s.phase=std::uint32_t(accumulated%m.inputRate);
    }
    return written;
}
void seed(ResamplingState& s,std::array<float,1024>& input,unsigned pattern){
    for(auto& x:s.history)x=pattern==2?noise():pattern==3?bits((next()&0x80000000u)|(1+(next()&0x7fffffu))):0.f;
    for(auto& x:input)x=pattern==2?noise():pattern==3?bits((next()&0x80000000u)|(1+(next()&0x7fffffu))):0.f;
    if(pattern==1)input[0]=1.f;
}
}
int main(){
    unsigned checks=0,failed=0,cases=0,partitions=0;std::uint64_t samples=0,wordsCompared=0,peDifferences=0;
    auto check=[&](bool ok,const char* label){++checks;if(!ok){++failed;std::fprintf(stderr,"FAIL %s case=%u\n",label,cases);}};
    constexpr unsigned lengths[]{0,1,2,7,31,32,33,127,257,1024};
    for(std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x1000000)}){FpScope fp(mode);
        for(unsigned model=0;model<14;++model){ResamplingState description;description.modelIndex=model;const auto& m=ampResamplingModel(description);
            for(unsigned phase:{0u,m.inputRate/2,m.inputRate-1})for(unsigned pattern=0;pattern<4;++pattern)for(unsigned n:lengths){++cases;ResamplingState initial;initial.modelIndex=model;initial.phase=phase;std::array<float,1024> input;seed(initial,input,pattern);auto actual=initial,expected=initial,pe=initial;Output out,ref,old;
                const auto predicted=ampResamplingOutputCount(n,initial);const auto emitted=mac::processMacResampling(input.data(),n,out.data.data(),actual);const auto reference=ownA64Reference(input.data(),n,ref.data.data(),expected);
                check(emitted==predicted&&emitted==reference,"count");check(std::memcmp(&actual,&expected,sizeof(actual))==0,"all phase/history/state words");check(out.guards()&&ref.guards(),"red zones");check(std::memcmp(out.data.data(),ref.data.data(),sizeof(out.data))==0,"all audio and unused sentinels");check(fpcr()==mode,"FPCR preserved");
                processAmpResampling(input.data(),n,old.data.data(),pe);for(unsigned i=0;i<emitted;++i){check(std::isfinite(out.data[i]),"finite output");peDifferences+=word(out.data[i])!=word(old.data[i]);}
                wordsCompared+=sizeof(actual)/4+out.data.size();samples+=emitted;
                if(n==1024){Output chunked;auto partitioned=initial;std::size_t at=0,offset=0;constexpr unsigned sizes[]{1,31,32,33,7,127,95};unsigned turn=0;while(at<n){const auto size=std::min<std::size_t>(sizes[turn++%7],n-at);offset+=mac::processMacResampling(input.data()+at,size,chunked.data.data()+offset,partitioned);at+=size;}
                    ++partitions;check(offset==emitted&&std::memcmp(&partitioned,&actual,sizeof(actual))==0&&std::memcmp(chunked.data.data(),out.data.data(),sizeof(out.data))==0&&chunked.guards(),"arbitrary partitioning");
                    Output singles;partitioned=initial;offset=0;for(unsigned i=0;i<n;++i)offset+=mac::processMacResampling(input.data()+i,1,singles.data.data()+offset,partitioned);check(offset==emitted&&std::memcmp(&partitioned,&actual,sizeof(actual))==0&&std::memcmp(singles.data.data(),out.data.data(),sizeof(out.data))==0&&singles.guards(),"single sample partitioning");
                }
            }
        }
        ResamplingState s;std::array<float,32> input{};std::array<float,128> output{};allocations=0;track=true;for(unsigned i=0;i<1000;++i)mac::processMacResampling(input.data(),32,output.data(),s);track=false;check(allocations==0,"scoped C++ new0");
    }
    std::printf("{\"passed_own_transcription\":%s,\"cases\":%u,\"checks\":%u,\"failed\":%u,\"compared_words\":%llu,\"output_samples\":%llu,\"partition_cases\":%u,\"informational_words_different_from_PE_own\":%llu,\"cpp_new_calls_in_scope\":%u,\"original_code_calls\":0,\"original_parity_qualified\":false}\n",failed?"false":"true",cases,checks,failed,wordsCompared,samples,partitions,peDifferences,unsigned(allocations));return failed?1:0;
}
