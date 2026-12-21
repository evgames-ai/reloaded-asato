#include "RecoveredTransposePrimitives.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
#include <random>
#ifdef TRANSPOSE_REFERENCE_X86
#include "../cab/CabMemcpyReference.hpp"
#include "TransposePrimitiveRegions.inc"
#endif
using namespace reloaded::dsp::transpose;
struct BankPacket {TransposeFilterBank state;std::array<float,32> audio;std::uint32_t count,mode;};
struct DetectorPacket {TransposeDetector state;std::uint32_t count,seed;};
struct GrainPacket {TransposeGrainReader state;std::array<float,8192> ring;std::uint32_t writeIndex,period,count,seed;float fraction,output;};
static float excitation(std::uint32_t& seed){seed=seed*1664525u+1013904223u;return float(int((seed>>16)&2047)-1024)*.0009765625f;}
int main(int argc,char** argv){try{
    if(argc==3&&std::string(argv[1])=="--generate"){
        const std::string prefix=argv[2];std::ofstream banks(prefix+"-bank-corpus.bin",std::ios::binary),detectors(prefix+"-detector-corpus.bin",std::ios::binary),grains(prefix+"-grain-corpus.bin",std::ios::binary);
        std::mt19937 random(628530);unsigned bankSnaps=0,detectorSnaps=0,grainSnaps=0;
        for(unsigned i=0;i<256;++i){BankPacket p{};p.mode=i<32?1u:0u;prepareTransposeFilterBank(p.state);
            for(auto& b:p.state.stages){b.z1=float(int(random()%2001)-1000)*.00001f;b.z2=b.z1*.7f;}
            for(auto& v:p.audio)v=float(int(random()%2001)-1000)*.0001f;p.count=i<240?1u:65u;bankSnaps+=p.count;
            banks.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        for(unsigned i=0;i<64;++i){DetectorPacket p{};p.count=i<48?1u:1024u;p.seed=i+1;
            detectors.write(reinterpret_cast<const char*>(&p),sizeof(p));detectorSnaps+=p.count;}
        for(unsigned i=0;i<256;++i){GrainPacket p{};for(auto& v:p.ring)v=float(int(random()%2001)-1000)*.0001f;
            p.state.readIndex=random()%8192;p.writeIndex=random()%8192;p.period=64+random()%2328;p.fraction=float(random()%1000)*.001f;
            p.state.readFraction=float(random()%1000)*.001f;p.state.capturedPeriod=p.period;p.state.capturedFraction=p.fraction;
            p.state.desiredRatio=.5f+float(random()%1501)*.001f;p.state.speedInteger=unsigned(std::floor(p.state.desiredRatio));
            p.state.speedFraction=p.state.desiredRatio-float(p.state.speedInteger);p.state.backwards=i%2;
            p.state.remaining=i%3?0u:1u+random()%128;p.state.inverseLength=p.state.remaining?1.f/float(p.state.remaining):1.f;
            p.count=i<240?1u:4096u;p.seed=i+1;grainSnaps+=p.count;grains.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        std::cout<<"{\"bank\":{\"cases\":256,\"snapshots\":"<<bankSnaps<<",\"packet_bytes\":"<<sizeof(BankPacket)<<"},\"detector\":{\"cases\":64,\"snapshots\":"<<detectorSnaps<<",\"packet_bytes\":"<<sizeof(DetectorPacket)<<"},\"grain\":{\"cases\":256,\"snapshots\":"<<grainSnaps<<",\"packet_bytes\":"<<sizeof(GrainPacket)<<"}}\n";return 0;
    }
    if(argc!=5)throw std::runtime_error("Expected PE bank|detector|grain corpus output");const std::string mode=argv[2];const auto corpus=reloaded::oracle::readFile(argv[3]);
    const std::size_t stride=mode=="bank"?sizeof(BankPacket):mode=="detector"?sizeof(DetectorPacket):mode=="grain"?sizeof(GrainPacket):0;
    if(!stride||corpus.empty()||corpus.size()%stride)throw std::runtime_error("Invalid transpose corpus");
#ifdef TRANSPOSE_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],transposePrimitiveRegions,std::size(transposePrimitiveRegions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream out(argv[4],std::ios::binary);
    for(std::size_t at=0;at<corpus.size();at+=stride){
        if(mode=="bank"){
            BankPacket p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(!p.count||p.count>4096||p.mode>1)throw std::runtime_error("Invalid bank packet");
            for(unsigned k=0;k<p.count;++k){
#ifdef TRANSPOSE_REFERENCE_X86
                if(p.mode){using F=void(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x140628cb0)(&p.state);}
                else{using F=void(__attribute__((ms_abi)) *)(void*,float*);reinterpret_cast<F>(0x140628a60)(&p.state,p.audio.data());}
#else
                if(p.mode)prepareTransposeFilterBank(p.state);else processTransposeFilterBank32(p.audio.data(),p.state);
#endif
                out.write(reinterpret_cast<const char*>(&p),sizeof(p));
            }
        }else if(mode=="detector"){
            DetectorPacket p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(!p.count||p.count>4096)throw std::runtime_error("Invalid detector packet");
            for(unsigned k=0;k<p.count;++k){for(float& v:p.state.incoming)v=excitation(p.seed);
#ifdef TRANSPOSE_REFERENCE_X86
                using F=void(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x140628530)(&p.state);
#else
                processTransposeDetector(p.state);
#endif
                out.write(reinterpret_cast<const char*>(&p),sizeof(p));
            }
        }else{
            GrainPacket p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(!p.count||p.count>8192||p.state.readIndex>=8192||p.writeIndex>=8192||p.state.ringSize!=8192)throw std::runtime_error("Invalid grain packet");
            p.state.ring=p.ring.data();
            for(unsigned k=0;k<p.count;++k){
#ifdef TRANSPOSE_REFERENCE_X86
                using F=float(__attribute__((ms_abi)) *)(void*,unsigned,unsigned,float);p.output=reinterpret_cast<F>(0x14218df10)(&p.state,p.writeIndex,p.period,p.fraction);
#else
                p.output=readTransposeGrain(p.state,p.writeIndex,p.period,p.fraction);
#endif
                const auto* saved=p.state.ring;p.state.ring=nullptr;out.write(reinterpret_cast<const char*>(&p.state),sizeof(p.state));p.state.ring=saved;
                out.write(reinterpret_cast<const char*>(&p.output),4);p.writeIndex=(p.writeIndex-1)&8191;
            }
        }
    }
    if(!out)throw std::runtime_error("Transpose primitive write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
