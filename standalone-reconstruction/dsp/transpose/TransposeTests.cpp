#include "RecoveredTranspose.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <cstdlib>
#include <new>
#include <stdexcept>
using namespace reloaded::dsp::transpose;
static bool watchAllocations=false;static unsigned allocations=0,deallocations=0;
void* operator new(std::size_t bytes){if(watchAllocations)++allocations;if(auto* p=std::malloc(bytes?bytes:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t bytes){return ::operator new(bytes);}
void operator delete(void* p)noexcept{if(watchAllocations&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
namespace {
void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct ImpulseResult{int first=-1,peak=-1,last=-1;unsigned nonzero=0;float maximum=0.f;};
ImpulseResult impulse(int semitones,bool kernelOnly){
    auto s=std::make_unique<TransposeState>();prepareTranspose48k(*s,semitones);ImpulseResult r;
    for(unsigned block=0;block<160;++block){std::array<float,32> a{};if(!block)a[0]=.5f;
        if(kernelOnly)processTransposeKernel32(a.data(),s->kernel);else processTransposeBlock32(a.data(),*s);
        for(unsigned i=0;i<32;++i){const int at=int(block*32+i);const float v=std::fabs(a[i]);require(std::isfinite(v),"Impulse nonfinite");
            if(v>1.e-7f){if(r.first<0)r.first=at;r.last=at;++r.nonzero;if(v>r.maximum){r.maximum=v;r.peak=at;}}}
    }return r;
}
double shiftedFrequency(int semitones){
    constexpr unsigned frames=48000,begin=24000;auto s=std::make_unique<TransposeState>();prepareTranspose48k(*s,semitones);
    std::array<float,frames-begin> signal{};
    for(unsigned pos=0;pos<frames;pos+=32){std::array<float,32> audio{};for(unsigned j=0;j<32;++j)audio[j]=float(.2*std::sin(2.*3.14159265358979323846*220.*double(pos+j)/48000.));
        processTransposeBlock32(audio.data(),*s);for(unsigned j=0;j<32;++j){require(std::isfinite(audio[j]),"Tone nonfinite");if(pos+j>=begin)signal[pos+j-begin]=audio[j];}}
    // Rising zero crossings over the steady half-second: independent physical
    // pitch check, not a restatement of the reader's implementation.
    unsigned crossings=0;double first=0,last=0;
    for(unsigned i=1;i<signal.size();++i)if(signal[i-1]<=0.f&&signal[i]>0.f){const double at=double(i-1)-double(signal[i-1])/double(signal[i]-signal[i-1]);if(!crossings)first=at;last=at;++crossings;}
    require(crossings>1,"Tone no zero crossings");return double(crossings-1)*48000./(last-first);
}
}
int main(){try{
    auto s=std::make_unique<TransposeState>();require(prepareTranspose48k(*s,0),"Prepare rejected0");std::uint32_t seed=1;
    watchAllocations=true;
    for(unsigned k=0;k<1024;++k){std::array<float,32> a{};for(auto& x:a){seed=seed*1664525u+1013904223u;x=float(int(seed>>16)-32768)*.0000152587890625f;}const auto original=a;
        processTransposeBlock32(a.data(),*s);require(std::memcmp(a.data(),original.data(),128)==0,"Prepared semitone0 changed audio");}
    for(unsigned k=0;k<4096;++k){if(k%3==0)setTransposeSemitones(*s,int(k%25)-12);std::array<float,32> a{};a.fill(.125f);processTransposeBlock32(a.data(),*s);for(auto x:a)require(std::isfinite(x),"Automation produced nonfinite");}
    watchAllocations=false;require(allocations==0&&deallocations==0,"Audio path allocated/freed");
    const auto before=*s;require(!prepareTranspose48k(*s,-13)&&!setTransposeSemitones(*s,13),"Out-of-range accepted");require(std::memcmp(s.get(),&before,sizeof(before))==0,"Rejection mutated state");
    auto copy=std::make_unique<TransposeState>(*s);bindTransposeKernelStorage(copy->kernel);require(copy->kernel.reader.ring==copy->kernel.ring.data(),"Move rebind");
    const auto zero=impulse(0,false),kernelZero=impulse(0,true),down=impulse(-12,false),up=impulse(12,false);
    require(zero.first==0&&zero.peak==0&&zero.last==0&&zero.nonzero==1,"Public semitone0 impulse delay");
    require(kernelZero.first==127&&kernelZero.peak==127,"Kernel unity initial impulse response");
    const double downHz=shiftedFrequency(-12),upHz=shiftedFrequency(12);
    require(std::fabs(downHz-110.)<4.&&std::fabs(upHz-440.)<8.,"Pitch ratio physical check");
    std::cout<<"{\"public_zero\":{\"first\":"<<zero.first<<",\"peak\":"<<zero.peak<<",\"nonzero\":"<<zero.nonzero<<"},\"kernel_unity\":{\"first\":"<<kernelZero.first<<",\"peak\":"<<kernelZero.peak<<"},\"minus12_impulse\":{\"first\":"<<down.first<<",\"peak\":"<<down.peak<<"},\"plus12_impulse\":{\"first\":"<<up.first<<",\"peak\":"<<up.peak<<"},\"tone_input_hz\":220,\"minus12_hz\":"<<downHz<<",\"plus12_hz\":"<<upHz<<",\"zero_identity_frames\":32768,\"allocation_watch_frames\":163840,\"audio_new\":"<<allocations<<",\"audio_delete\":"<<deallocations<<",\"state_bytes\":"<<sizeof(TransposeState)<<",\"PASS\":true}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
