#include "RecoveredTranspose.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#ifdef TRANSPOSE_REFERENCE_X86
#include "../cab/CabMemcpyReference.hpp"
#include "TransposeStereoRegions.inc"
#include <signal.h>
#include <sys/ucontext.h>
#endif
using namespace reloaded::dsp;using namespace reloaded::dsp::transpose;
struct Packet {std::array<TransposeState,2> state;std::array<std::array<float,32>,2> audio;std::uint32_t blocks,seed,events,kind;};
static float excitation(std::uint32_t& seed){seed=seed*1664525u+1013904223u;return float(int((seed>>16)&2047)-1024)*.000244140625f;}
#ifdef TRANSPOSE_REFERENCE_X86
struct Raw {
    alignas(64)std::array<std::uint8_t,0x11b20> p{};
    template<class T>T& at(std::size_t off){return *reinterpret_cast<T*>(p.data()+off);}
    void writeParameter(std::size_t off,const amps::AmpParameterRamp& v,std::uint64_t callback){
        at<std::uint32_t>(off)=v.mode;at<std::uint64_t>(off+24)=callback;at<void*>(off+32)=p.data()+(off?0x80:0);
        at<float>(off+40)=v.target;at<std::uint32_t>(off+44)=v.dirty;at<std::uint32_t>(off+48)=v.steps;
        at<std::uint32_t>(off+52)=v.remaining;at<float>(off+56)=v.increment;at<float>(off+60)=v.current;
    }
    amps::AmpParameterRamp parameter(std::size_t off){return {at<std::uint32_t>(off),at<float>(off+40),at<float>(off+60),at<float>(off+56),at<std::uint32_t>(off+48),at<std::uint32_t>(off+52),at<std::uint32_t>(off+44)};}
    void put(const std::array<TransposeState,2>& pair){
        for(unsigned i=0;i<2;++i){const auto off=0x140+i*0x8ad0;std::memcpy(p.data()+off,&pair[i].kernel,sizeof(TransposeKernelState));at<TransposeKernelState>(off).reader.ring=at<TransposeKernelState>(off).ring.data();std::memcpy(p.data()+0x11714+i*512,pair[i].dryRing.data(),512);}
        const auto& s=pair[0];at<std::uint8_t>(0x116e0)=s.currentDry;at<std::uint8_t>(0x116e1)=s.requestedDry;at<std::uint8_t>(0x116e2)=s.transitionPending;
        at<GainTiming>(0x116e4)=at<GainTiming>(0x116f8)=s.transitionTiming;at<GainState>(0x116ec)=s.processedFade;at<GainState>(0x11700)=s.dryFade;
        at<std::uint32_t>(0x1170c)=s.alignmentSamples;at<std::uint32_t>(0x11710)=s.alignmentWrite;
        writeParameter(0,s.publicSemitones,0x1405a7260);const std::array<std::uint64_t,3> callbacks{0x1405a70b0,0x1405a7180,0x1405a7240};
        for(unsigned i=0;i<3;++i)writeParameter(0x80+i*64,s.kernelParameters[i],callbacks[i]);
    }
    void get(std::array<TransposeState,2>& pair){
        for(unsigned i=0;i<2;++i){auto& s=pair[i];std::memcpy(&s.kernel,p.data()+0x140+i*0x8ad0,sizeof(s.kernel));s.kernel.reader.ring=nullptr;
            s.currentDry=at<std::uint8_t>(0x116e0);s.requestedDry=at<std::uint8_t>(0x116e1);s.transitionPending=at<std::uint8_t>(0x116e2);
            s.transitionTiming=at<GainTiming>(0x116e4);s.processedFade=at<GainState>(0x116ec);s.dryFade=at<GainState>(0x11700);
            s.alignmentSamples=at<std::uint32_t>(0x1170c);s.alignmentWrite=at<std::uint32_t>(0x11710);std::memcpy(s.dryRing.data(),p.data()+0x11714+i*512,512);
            s.publicSemitones=parameter(0);for(unsigned k=0;k<3;++k)s.kernelParameters[k]=parameter(0x80+k*64);
        }
    }
    void event(int value){using F=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<F>(0x14057a640)(p.data(),float(value));}
    void advance(std::size_t off){auto v=parameter(off);float emitted;const bool changed=amps::advanceAmpParameterBlock(v,emitted);
        const auto callback=at<std::uint64_t>(off+24);const auto context=at<void*>(off+32);writeParameter(off,v,callback);at<void*>(off+32)=context;
        if(changed){using F=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<F>(callback)(context,emitted);}}
    void process(std::array<std::array<float,32>,2>& audio){advance(0);for(unsigned i=0;i<3;++i)advance(0x80+i*64);
        using F=void(__attribute__((ms_abi)) *)(void*,float**);std::array<float*,2> channels{audio[0].data(),audio[1].data()};reinterpret_cast<F>(0x1405a74c0)(p.data()+0x40,channels.data());}
};
#endif
int main(int argc,char** argv){try{
#ifdef TRANSPOSE_REFERENCE_X86
    struct sigaction action{};action.sa_flags=SA_SIGINFO;action.sa_sigaction=[](int sig,siginfo_t* info,void* context){auto* u=static_cast<ucontext_t*>(context);std::fprintf(stderr,"signal%d address%p rip%llx\n",sig,info->si_addr,u->uc_mcontext->__ss.__rip);std::_Exit(128+sig);};sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
#endif
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);unsigned snapshots=0;
        for(unsigned i=0;i<40;++i){Packet p{};for(auto& s:p.state){prepareTranspose48k(s,int(i%25)-12);s.alignmentSamples=std::array<unsigned,8>{0,1,31,32,63,64,126,127}[i%8];s.alignmentWrite=(i*7)%128;s.kernel.reader.ring=nullptr;}
            p.blocks=i<32?1u:257u;p.seed=i+1;p.events=i%2;p.kind=i%4;out.write(reinterpret_cast<const char*>(&p),sizeof(p));snapshots+=p.blocks;
        }
        std::cout<<"{\"cases\":40,\"snapshots\":"<<snapshots<<",\"packet_bytes\":"<<sizeof(Packet)<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid stereo corpus");
#ifdef TRANSPOSE_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],transposeStereoRegions,std::size(transposeStereoRegions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));if(!p.blocks||p.blocks>4096||p.events>1||p.kind>3)throw std::runtime_error("Stereo packet bounds");
#ifdef TRANSPOSE_REFERENCE_X86
        Raw raw;raw.put(p.state);
#else
        for(auto& s:p.state)bindTransposeKernelStorage(s.kernel);
#endif
        for(unsigned block=0;block<p.blocks;++block){if(p.events&&(block%3==0||block%17==0)){const int value=block%3==0?0:int(block%25)-12;
#ifdef TRANSPOSE_REFERENCE_X86
                raw.event(value);
#else
                for(auto& s:p.state)setTransposeSemitones(s,value);
#endif
            }
            for(unsigned i=0;i<32;++i){const auto sample=block*32+i;p.audio[0][i]=p.kind==0?excitation(p.seed):p.kind==1?(sample==0?.5f:0.f):((sample%193)<96?.15f:-.15f);
                p.audio[1][i]=p.kind==0?excitation(p.seed):p.kind==1?0.f:p.kind==2?((sample%307)<153?.1f:-.1f):excitation(p.seed);}
#ifdef TRANSPOSE_REFERENCE_X86
            raw.process(p.audio);raw.get(p.state);
#else
            for(unsigned i=0;i<2;++i)processTransposeBlock32(p.audio[i].data(),p.state[i]);
            for(auto& s:p.state)s.kernel.reader.ring=nullptr;
#endif
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));
#ifndef TRANSPOSE_REFERENCE_X86
            for(auto& s:p.state)bindTransposeKernelStorage(s.kernel);
#endif
        }
    }
    if(!out)throw std::runtime_error("Stereo output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
