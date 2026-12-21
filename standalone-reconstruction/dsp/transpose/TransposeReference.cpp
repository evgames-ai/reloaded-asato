#include "RecoveredTranspose.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <random>
#ifdef TRANSPOSE_REFERENCE_X86
#include "../cab/CabMemcpyReference.hpp"
#include "TransposeModuleRegions.inc"
#include <signal.h>
#include <sys/ucontext.h>
#endif
using namespace reloaded::dsp;using namespace reloaded::dsp::transpose;
struct Packet {TransposeState state;std::array<float,32> audio;std::uint32_t blocks,seed,events,kind;};
static float excitation(std::uint32_t& seed){seed=seed*1664525u+1013904223u;return float(int((seed>>16)&2047)-1024)*.000244140625f;}
#ifdef TRANSPOSE_REFERENCE_X86
struct Raw {
    alignas(64)std::array<std::uint8_t,0x8e50> p{};
    template<class T>T& at(std::size_t off){return *reinterpret_cast<T*>(p.data()+off);}
    void writeParameter(std::size_t off,const amps::AmpParameterRamp& v,std::uint64_t callback){
        at<std::uint32_t>(off)=v.mode;at<std::uint64_t>(off+24)=callback;at<void*>(off+32)=p.data()+(off?0x80:0);
        at<float>(off+40)=v.target;at<std::uint32_t>(off+44)=v.dirty;at<std::uint32_t>(off+48)=v.steps;
        at<std::uint32_t>(off+52)=v.remaining;at<float>(off+56)=v.increment;at<float>(off+60)=v.current;
    }
    amps::AmpParameterRamp parameter(std::size_t off){return {at<std::uint32_t>(off),at<float>(off+40),at<float>(off+60),at<float>(off+56),at<std::uint32_t>(off+48),at<std::uint32_t>(off+52),at<std::uint32_t>(off+44)};}
    void put(const TransposeState& s){
        std::memcpy(p.data()+0x140,&s.kernel,sizeof(s.kernel));at<TransposeKernelState>(0x140).reader.ring=at<TransposeKernelState>(0x140).ring.data();
        at<std::uint8_t>(0x8c10)=s.currentDry;at<std::uint8_t>(0x8c11)=s.requestedDry;at<std::uint8_t>(0x8c12)=s.transitionPending;
        at<GainTiming>(0x8c14)=at<GainTiming>(0x8c28)=s.transitionTiming;at<GainState>(0x8c1c)=s.processedFade;at<GainState>(0x8c30)=s.dryFade;
        at<std::uint32_t>(0x8c3c)=s.alignmentSamples;at<std::uint32_t>(0x8c40)=s.alignmentWrite;std::memcpy(p.data()+0x8c44,s.dryRing.data(),512);
        writeParameter(0,s.publicSemitones,0x1405fe550);for(unsigned i=0;i<3;++i)writeParameter(0x80+i*64,s.kernelParameters[i],0x1405fe480+i*0x60);
        at<std::uint64_t>(0x118)=0x1405fe540; // blend callback has a shorter preceding function.
    }
    void get(TransposeState& s){
        std::memcpy(&s.kernel,p.data()+0x140,sizeof(s.kernel));s.kernel.reader.ring=nullptr;
        s.currentDry=at<std::uint8_t>(0x8c10);s.requestedDry=at<std::uint8_t>(0x8c11);s.transitionPending=at<std::uint8_t>(0x8c12);
        s.transitionTiming=at<GainTiming>(0x8c14);s.processedFade=at<GainState>(0x8c1c);s.dryFade=at<GainState>(0x8c30);
        s.alignmentSamples=at<std::uint32_t>(0x8c3c);s.alignmentWrite=at<std::uint32_t>(0x8c40);std::memcpy(s.dryRing.data(),p.data()+0x8c44,512);
        s.publicSemitones=parameter(0);for(unsigned i=0;i<3;++i)s.kernelParameters[i]=parameter(0x80+i*64);
    }
    void event(int value){using F=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<F>(0x14057a640)(p.data(),float(value));}
    void advance(std::size_t off){
        // Isolated port of the reviewed wrapper's public1->internal3 loops.
        // The protected/host wrapper142166c10 itself is never executed.
        auto v=parameter(off);float emitted;const bool changed=amps::advanceAmpParameterBlock(v,emitted);
        const auto callback=at<std::uint64_t>(off+24);const auto context=at<void*>(off+32);writeParameter(off,v,callback);at<void*>(off+32)=context;
        if(changed){using F=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<F>(callback)(context,emitted);}
    }
    void process(float* audio){advance(0);for(unsigned i=0;i<3;++i)advance(0x80+i*64);
        using F=void(__attribute__((ms_abi)) *)(void*,float**);float* channel=audio;reinterpret_cast<F>(0x1405fe7b0)(p.data()+0x40,&channel);}
};
#endif
int main(int argc,char** argv){try{
#ifdef TRANSPOSE_REFERENCE_X86
    struct sigaction action{};action.sa_flags=SA_SIGINFO;action.sa_sigaction=[](int sig,siginfo_t* info,void* context){auto* u=static_cast<ucontext_t*>(context);std::fprintf(stderr,"signal%d address%p rip%llx\n",sig,info->si_addr,u->uc_mcontext->__ss.__rip);std::_Exit(128+sig);};sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
#endif
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);unsigned snapshots=0;
        for(unsigned i=0;i<80;++i){Packet p{};prepareTranspose48k(p.state,int(i%25)-12);p.blocks=i<32?1u:257u;p.seed=i+1;p.events=i%2;p.kind=i%4;
            if(i>=64){p.state.alignmentSamples=std::array<unsigned,8>{0,1,31,32,63,64,126,127}[i%8];p.state.alignmentWrite=(i*7)%128;}
            p.state.kernel.reader.ring=nullptr;out.write(reinterpret_cast<const char*>(&p),sizeof(p));snapshots+=p.blocks;
        }
        std::cout<<"{\"cases\":80,\"snapshots\":"<<snapshots<<",\"packet_bytes\":"<<sizeof(Packet)<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Transpose corpus");
#ifdef TRANSPOSE_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],transposeModuleRegions,std::size(transposeModuleRegions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));if(!p.blocks||p.blocks>4096||p.events>1||p.kind>3)throw std::runtime_error("Transpose packet bounds");
#ifdef TRANSPOSE_REFERENCE_X86
        Raw raw;raw.put(p.state);
#else
        bindTransposeKernelStorage(p.state.kernel);
#endif
        for(unsigned block=0;block<p.blocks;++block){
            if(p.events&&(block%3==0||block%17==0)){
                const int value=block%3==0?0:int(block%25)-12;
#ifdef TRANSPOSE_REFERENCE_X86
                raw.event(value);
#else
                setTransposeSemitones(p.state,value);
#endif
            }
            for(unsigned i=0;i<32;++i){const auto sample=block*32+i;
                p.audio[i]=p.kind==0?excitation(p.seed):p.kind==1?(sample==0?.5f:0.f):p.kind==2?((sample%193)<96?.15f:-.15f):0.f;
            }
#ifdef TRANSPOSE_REFERENCE_X86
            raw.process(p.audio.data());raw.get(p.state);
#else
            processTransposeBlock32(p.audio.data(),p.state);const auto* saved=p.state.kernel.reader.ring;p.state.kernel.reader.ring=nullptr;
#endif
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));
#ifndef TRANSPOSE_REFERENCE_X86
            p.state.kernel.reader.ring=saved;
#endif
        }
    }
    if(!out)throw std::runtime_error("Transpose output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
