#include "RecoveredStockCab.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
using namespace reloaded::dsp;
using namespace reloaded::dsp::cab;
struct Packet {CabMixState state;std::array<float,32> left,right;std::uint32_t command,blocks,side,active;};
static_assert(sizeof(CabMixState)==148348 && sizeof(Packet)==148620);
#ifdef CAB_REFERENCE_X86
static constexpr reloaded::oracle::Region regions[]{
    {0x140610f20,1911,true},{0x14060d3b0,493,true},{0x14060d798,332,true},
    {0x142171030,192,true},{0x140611e70,91,true},{0x140611c00,91,true},{0x1406122e0,154,true},
    {0x145cdfc38,4,false},
    {0x140613af0,473,true},{0x140613380,1904,true},{0x140613de0,675,true},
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
class ChannelLayout {
    std::uint8_t* raw;
    CabinetChannelState& state;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw+o,sizeof(v));}
    void gain(unsigned o,const GainState& v,const GainTiming& t){put(o,t);put(o+8,v);}
public:
    explicit ChannelLayout(CabinetChannelState& s,std::uint8_t* r):raw(r),state(s){
        for(unsigned c=0;c<3;++c){const auto base=0x40+c*0x45c0;auto& m=s.cabinets[c];
            gain(base+0x1c0,m.levelPhase,m.timing);gain(base+0x1d4,m.panLeft,m.timing);
            gain(base+0x1e8,m.panRight,m.timing);gain(base+0x1fc,m.rightInput,m.timing);gain(base+0x210,m.leftToRight,m.timing);
            put(base+0x224,m.pan);put(base+0x230,m.phaseSign);put(base+0x234,m.levelAmplitude);put(base+0x238,m.stereo);
            for(unsigned i=0;i<2;++i){const auto b=base+0x240+i*0x2180;
                gain(b+0x13c,m.loaderGain[i],{48000.f,25.f});put(b+0x154,i);
                const void* pointer=m.convolution[i].reversedImpulse.data();put(b+0x168,pointer);
                pointer=m.convolution[i].history.data();put(b+0x170,pointer);put(b+0x17c,m.convolution[i].index);
            }
            gain(0xd180+c*20,s.cabinetGain[c],s.selectionTiming);
        }
        put(0xd1bc,s.requestedCabinet);put(0xd1c0,s.currentCabinet);raw[0xd1c4]=std::uint8_t(s.transitionPending);
    }
    void select(unsigned index){using Function=void(__attribute__((ms_abi)) *)(void*,unsigned);
        reinterpret_cast<Function>(0x140613af0)(raw,index);}
    void process(float* l,float* r){float* channels[]{l,r};using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Function>(0x140613380)(raw,channels);}
    void exportState(){
        for(unsigned c=0;c<3;++c){const auto base=0x40+c*0x45c0;auto& m=state.cabinets[c];
            get(base+0x1c8,m.levelPhase);get(base+0x1dc,m.panLeft);get(base+0x1f0,m.panRight);
            get(base+0x204,m.rightInput);get(base+0x218,m.leftToRight);
            for(unsigned i=0;i<2;++i){const auto b=base+0x240+i*0x2180;
                get(b+0x144,m.loaderGain[i]);get(b+0x17c,m.convolution[i].index);}
            get(0xd188+c*20,state.cabinetGain[c]);
        }
        get(0xd1bc,state.requestedCabinet);get(0xd1c0,state.currentCabinet);state.transitionPending=raw[0xd1c4];
    }
};

class Reference {
    std::unique_ptr<std::uint8_t[]> raw{new std::uint8_t[0x16f4d0]{}};
    CabMixState& state;
    ChannelLayout l,r;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw.get()+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw.get()+o,sizeof(v));}
    void gain(unsigned o,const GainState& v){put(o,state.timing);put(o+8,v);}
public:
    explicit Reference(CabMixState& s):state(s),l(s.microphones[0],raw.get()+0x7d0),r(s.microphones[1],raw.get()+0xe5b8){
        gain(0x16f440,s.activity[0]);gain(0x16f454,s.activity[1]);gain(0x16f468,s.normalization);
        gain(0x16f47c,s.wetMaster);gain(0x16f490,s.dryMaster);
        raw[0x16f4a4]=std::uint8_t(s.active[0]);raw[0x16f4a5]=std::uint8_t(s.active[1]);
        put(0x16f4a8,s.bothScale);put(0x16f4ac,s.singleScale);
        // Deliberately bounded room-absent experiment: inactive branch only,
        // both contribution gains exactly0. Active FDN code is not mapped.
        const GainState zero{0.f,0.f,0.f};
        for(unsigned o:{0xc8u,0xdcu,0x152a48u,0x152a5cu})gain(0x1c5b0+o,zero);
        gain(0x16f4b0,zero);
    }
    void active(unsigned side,bool value){using Setter=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Setter>(side?0x140611c00:0x140611e70)(raw.get(),value?1.f:0.f);}
    void process(float* left,float* right){float* channels[]{left,right};
        using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Function>(0x140610f20)(raw.get(),channels);}
    void exportState(){l.exportState();r.exportState();
        get(0x16f448,state.activity[0]);get(0x16f45c,state.activity[1]);get(0x16f470,state.normalization);
        get(0x16f484,state.wetMaster);get(0x16f498,state.dryMaster);
        state.active[0]=raw[0x16f4a4];state.active[1]=raw[0x16f4a5];
    }
};
#endif
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid mix corpus");
#ifdef CAB_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));
        if(p.blocks>512||p.command>1||p.side>1)throw std::runtime_error("Mix packet out of bounds");
#ifdef CAB_REFERENCE_X86
        Reference reference(p.state);if(p.command)reference.active(p.side,p.active!=0);
#else
        if(p.command)setCabMicActive(p.state,p.side,p.active!=0);
#endif
        for(unsigned block=0;block<(p.blocks?p.blocks:1);++block){if(p.blocks){
#ifdef CAB_REFERENCE_X86
            reference.process(p.left.data(),p.right.data());
#else
            processCabMixBlock32(p.left.data(),p.right.data(),p.state);
#endif
        }
#ifdef CAB_REFERENCE_X86
        reference.exportState();
#endif
        output.write(reinterpret_cast<const char*>(&p),sizeof(p));}
    }
    if(!output)throw std::runtime_error("Mix output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
