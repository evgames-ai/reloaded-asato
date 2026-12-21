#include "RecoveredCabMic.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp;
using namespace reloaded::dsp::cab;
struct Packet {
    MicDSPState state;
    std::array<float,32> left,right,room;
    std::uint32_t command,blocks;
    std::array<float,4> controls; // dB,inverted,normalizedPan,stereo
};
static_assert(sizeof(MicDSPState)==24692&&sizeof(Packet)==25100);
#ifdef CAB_REFERENCE_X86
static constexpr reloaded::oracle::Region regions[]{
    {0x140613380,1904,true},{0x140613de0,675,true},
    {0x140614e90,1163,true},{0x140614090,233,true},
    {0x14057ca80,1047,true},{0x140581f40,382,true},
    {0x142170e50,282,true},{0x142170f70,174,true},
    {0x1406127d0,71,true},{0x1406125c0,88,true},{0x140613cd0,270,true},
    {0x1403e9550,9,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
    {0x14057ed70,136,true},{0x1403e9630,11,true},{0x14044f710,5,true},
    {0x142194558,101,true},{0x1416463d8,213,true},{0x142193f14,577,true},
    {0x145cdf7a8,4,false},{0x145ce0338,4,false},{0x145cdf870,4,false},
    {0x145ce1330,16,false},{0x145cdf7e0,4,false},{0x145ce02d4,4,false},
    {0x145cdfba0,4,false},{0x145ce062c,4,false},{0x145ce1350,16,false},
    {0x145cdf880,4,false},{0x145ce0278,4,false},{0x145ce01e4,4,false},
    {0x145cdfad0,4,false},{0x145cdfa54,4,false},{0x145cdfea8,4,false},{0x145cdfb18,4,false},
    {0x141644c60,0x1a6,true},{0x141645120,0x3b,true},
    {0x141645190,8,true},{0x141645200,0x1a,true},
    {0x14530b4b4,8,false},{0x14530b4bc,8,false},{0x14530b4c4,8,false},{0x14530b4cc,8,false},
    {0x14530b4d4,8,false},{0x14530b4dc,8,false},{0x14530b540,16,false},{0x14530b550,16,false},
    {0x14530b560,16,false},{0x14530b570,16,false},{0x14530b780,8,false},{0x145311010,8,false},
    {0x145310c10,512,false},{0x14624559c,4,false,true},
};
class Reference {
    alignas(64)std::array<std::uint8_t,0xdde8> storage{};
    MicDSPState& state;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(storage.data()+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,storage.data()+o,sizeof(v));}
    void gain(unsigned o,const GainState& v,const GainTiming& t){put(o,t);put(o+8,v);}
public:
    explicit Reference(MicDSPState& s):state(s){
        gain(0x200,s.levelPhase,s.timing);gain(0x214,s.panLeft,s.timing);gain(0x228,s.panRight,s.timing);
        gain(0x23c,s.rightInput,s.timing);gain(0x250,s.leftToRight,s.timing);
        put(0x264,s.pan);put(0x270,s.phaseSign);put(0x274,s.levelAmplitude);put(0x278,s.stereo);
        for(unsigned i=0;i<2;++i){
            const unsigned b=0x280+i*0x2180;
            gain(b+0x13c,s.loaderGain[i],GainTiming{48000.f,25.f});put(b+0x154,i);
            const void* pointer=s.convolution[i].reversedImpulse.data();put(b+0x168,pointer);
            pointer=s.convolution[i].history.data();put(b+0x170,pointer);put(b+0x17c,s.convolution[i].index);
        }
        gain(0xd180,{1.f,1.f,0.f},{48000.f,50.f});
        gain(0xd194,{0.f,0.f,0.f},{48000.f,50.f});gain(0xd1a8,{0.f,0.f,0.f},{48000.f,50.f});
    }
    void controls(const std::array<float,4>& values){
        using Setter=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Setter>(0x1406127d0)(storage.data()+0x40,values[0]);
        reinterpret_cast<Setter>(0x1406125c0)(storage.data()+0x40,values[1]);
        put(0x264,values[2]);const auto stereo=std::uint32_t(values[3]!=0.f);put(0x278,stereo);
        using Pan=void(__attribute__((ms_abi)) *)(void*);
        reinterpret_cast<Pan>(0x140613cd0)(storage.data()+0x40);
    }
    void process(float* l,float* r){
        float* channels[]{l,r};using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Function>(0x140613380)(storage.data(),channels);
    }
    void exportState(float* room){
        get(0x208,state.levelPhase);get(0x21c,state.panLeft);get(0x230,state.panRight);
        get(0x244,state.rightInput);get(0x258,state.leftToRight);
        get(0x264,state.pan);get(0x270,state.phaseSign);get(0x274,state.levelAmplitude);get(0x278,state.stereo);
        for(unsigned i=0;i<2;++i){const auto b=0x280+i*0x2180;get(b+0x144,state.loaderGain[i]);get(b+0x17c,state.convolution[i].index);}
        std::memcpy(room,storage.data()+0x4580,128);
    }
};
#endif
int main(int argc,char** argv){
    try{
        if(argc!=4)throw std::runtime_error("Expected PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid mic corpus");
#ifdef CAB_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
            Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));
            if(p.blocks>512||p.command>1||p.state.convolution[0].index>=2048||p.state.convolution[1].index>=2048)
                throw std::runtime_error("Mic packet out of bounds");
#ifdef CAB_REFERENCE_X86
            Reference reference(p.state);if(p.command)reference.controls(p.controls);
#else
            if(p.command){setMicLevel(p.state,p.controls[0]);setMicPhase(p.state,p.controls[1]!=0.f);
                setMicPanAndStereo(p.state,p.controls[2],p.controls[3]!=0.f);}
#endif
            for(unsigned block=0;block<(p.blocks?p.blocks:1);++block){
                if(p.blocks){
#ifdef CAB_REFERENCE_X86
                    reference.process(p.left.data(),p.right.data());
#else
                    processMicBlock32(p.left.data(),p.right.data(),p.room.data(),p.state);
#endif
                }
#ifdef CAB_REFERENCE_X86
                reference.exportState(p.room.data());
#endif
                output.write(reinterpret_cast<const char*>(&p),sizeof(p));
            }
        }
        if(!output)throw std::runtime_error("Mic output write failed");return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
