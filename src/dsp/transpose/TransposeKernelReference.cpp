#include "RecoveredTransposeKernel.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <random>
#ifdef TRANSPOSE_REFERENCE_X86
#include <signal.h>
#include <sys/ucontext.h>
#include "../cab/CabMemcpyReference.hpp"
#include "TransposeKernelRegions.inc"
#endif
using namespace reloaded::dsp::transpose;
struct Packet {TransposeKernelState state;std::array<float,32> audio;float semitones;std::uint32_t mode,count,seed;};
static float excitation(std::uint32_t& seed){seed=seed*1664525u+1013904223u;return float(int((seed>>16)&2047)-1024)*.000244140625f;}
int main(int argc,char** argv){try{
#ifdef TRANSPOSE_REFERENCE_X86
    struct sigaction action{};action.sa_flags=SA_SIGINFO;action.sa_sigaction=[](int sig,siginfo_t* info,void* context){auto* u=static_cast<ucontext_t*>(context);std::fprintf(stderr,"signal%d address%p rip%llx rcx%llx rdx%llx r8%llx\n",sig,info->si_addr,u->uc_mcontext->__ss.__rip,u->uc_mcontext->__ss.__rcx,u->uc_mcontext->__ss.__rdx,u->uc_mcontext->__ss.__r8);std::_Exit(128+sig);};sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
#endif
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);std::mt19937 random(0x218a5);unsigned snapshots=0;
        for(unsigned i=0;i<88;++i){Packet p{};p.mode=i<8?0u:i<24?1u:i<56?2u:3u;p.count=i<80?1u:513u;p.seed=i+1;p.semitones=float(int(i%25)-12);
            prepareTransposeKernel48k(p.state,float(int(random()%25)-12));
            if(p.mode==1){for(auto& v:p.state.ring)v=excitation(p.seed);p.state.detector.confidence=.123f;p.state.filtered.fill(.125f);p.state.original.fill(-.125f);p.state.reserved=0x1234;p.state.filters.reserved=0x9876;}
            if(p.mode==2){p.state.cents=float(int(random()%201)-100);p.semitones+=float(random()%1000)*.001f;if(p.semitones>12.f)p.semitones=12.f;}
            p.state.reader.ring=nullptr;out.write(reinterpret_cast<const char*>(&p),sizeof(p));snapshots+=p.count;
        }
        std::cout<<"{\"cases\":88,\"snapshots\":"<<snapshots<<",\"packet_bytes\":"<<sizeof(Packet)<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid kernel corpus");
#ifdef TRANSPOSE_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],transposeKernelRegions,std::size(transposeKernelRegions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t at=0;at<corpus.size();at+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(p.mode>3||!p.count||p.count>4096)throw std::runtime_error("Kernel packet bounds");bindTransposeKernelStorage(p.state);
        if(p.mode==0){std::memset(&p.state,0,sizeof(p.state));
#ifdef TRANSPOSE_REFERENCE_X86
            using F=void*(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x14218ae40)(&p.state);
#else
            p.state=TransposeKernelState{};resetTransposeKernel(p.state);
#endif
        }
        if(p.mode==1){
#ifdef TRANSPOSE_REFERENCE_X86
            using F=void(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x14218a410)(&p.state);
#else
            resetTransposeKernel(p.state);
#endif
        }
        for(unsigned block=0;block<p.count;++block){
            if(p.mode>=2&&(block==0||block%17==0)){
                const float value=block==0?p.semitones:float(int(block%25)-12);
#ifdef TRANSPOSE_REFERENCE_X86
                // The generic callback receives the model0xc0 bytes before S.
                // Kernel setter14218a560 is the same arithmetic at S directly.
                using F=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<F>(0x14218a560)(&p.state,value);
#else
                if(!setTransposeKernelSemitones(p.state,value))throw std::runtime_error("Native semitone rejected");
#endif
            }
            if(p.mode==3){for(float& v:p.audio)v=excitation(p.seed);
#ifdef TRANSPOSE_REFERENCE_X86
                using F=void(__attribute__((ms_abi)) *)(void*,float*);reinterpret_cast<F>(0x14218a5d0)(&p.state,p.audio.data());
#else
                processTransposeKernel32(p.audio.data(),p.state);
#endif
            }
            const auto* saved=p.state.reader.ring;p.state.reader.ring=nullptr;out.write(reinterpret_cast<const char*>(&p),sizeof(p));p.state.reader.ring=saved;
        }
    }
    if(!out)throw std::runtime_error("Kernel output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
