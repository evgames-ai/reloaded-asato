#include "RecoveredCabRoom.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#include <cmath>
#ifdef CAB_REFERENCE_X86
#include "CabMemcpyReference.hpp"
#endif
using namespace reloaded::dsp;
using namespace reloaded::dsp::cab;
struct Packet {CabRoomState state;std::array<float,32> left,right;std::uint32_t blocks;};
#ifdef CAB_REFERENCE_X86
static const reloaded::oracle::Region regions[]{
    {0x140610f20,1911,true},{0x145ce03bc,4,false},
    {0x140613af0,473,true},
    {0x140613380,1904,true},
    {0x140613de0,675,true},
    {0x140614e90,1163,true},
    {0x140614090,233,true},
    {0x14057ca80,1047,true},
    {0x140581f40,382,true},
    {0x142170e50,282,true},
    {0x142170f70,174,true},
    {0x1406127d0,71,true},
    {0x1406125c0,88,true},
    {0x140613cd0,270,true},
    {0x1403e9550,9,true},
    {0x1416429a8,100,true},
    {0x1416464b0,73,true},
    {0x14057ed70,136,true},
    {0x1403e9630,11,true},
    {0x14044f710,5,true},
    {0x142194558,101,true},
    {0x1416463d8,213,true},
    {0x142193f14,577,true},
    {0x145cdf7a8,4,false},
    {0x145ce0338,4,false},
    {0x145cdf870,4,false},
    {0x145ce1330,16,false},
    {0x145cdf7e0,4,false},
    {0x145ce02d4,4,false},
    {0x145cdfba0,4,false},
    {0x145ce062c,4,false},
    {0x145ce1350,16,false},
    {0x145cdf880,4,false},
    {0x145ce0278,4,false},
    {0x145ce01e4,4,false},
    {0x145cdfad0,4,false},
    {0x145cdfa54,4,false},
    {0x145cdfea8,4,false},
    {0x145cdfb18,4,false},
    {0x141644c60,0x1a6,true},
    {0x141645120,0x3b,true},
    {0x141645190,8,true},
    {0x141645200,0x1a,true},
    {0x14530b4b4,8,false},
    {0x14530b4bc,8,false},
    {0x14530b4c4,8,false},
    {0x14530b4cc,8,false},
    {0x14530b4d4,8,false},
    {0x14530b4dc,8,false},
    {0x14530b540,16,false},
    {0x14530b550,16,false},
    {0x14530b560,16,false},
    {0x14530b570,16,false},
    {0x14530b780,8,false},
    {0x145311010,8,false},
    {0x145310c10,512,false},
    {0x14624559c,4,false,true},
    {0x14060d3b0,1332,true},
    {0x142171030,192,true},
    {0x142188300,544,true},
    {0x145ce0df0,16,false},
    {0x145ce0ce0,16,false},
    {0x14062b860,2302,true},
    {0x14062c160,373,true},
    {0x14062c2e0,810,true},
    {0x1406251b0,2251,true},
    {0x140624820,1089,true},
    {0x14530bdc8,32,false},
    {0x14530bde8,16,false},
    {0x14062ce20,4693,true},
    {0x14062ebc0,614,true},
    {0x141620750,0x587,true},
    {0x141620e00,400,true},
    {0x1403e9640,5,true},
    {0x142194b30,1782,true},
    {0x145ce0208,4,false},
    {0x145ce10f0,16,false},
    {0x145cdfc98,4,false},
    {0x145ce34f0,0xec0,false},
    {0x145eca8b0,8,false},
    {0x146243c84,4,false,true},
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
class RawLayer {
    std::uint8_t* raw;
    RoomLayerState& state;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw+o,sizeof(v));}
    void gain(unsigned o,const reloaded::dsp::GainState& v,const reloaded::dsp::GainTiming& t){put(o,t);put(o+8,v);}
public:
    explicit RawLayer(RoomLayerState& s,std::uint8_t* r):raw(r),state(s){
        put(0x788,s.network);
        for(unsigned i=0;i<2;++i){gain(0xc8+20*i,s.dryPan[i],s.inputTiming);gain(0x152a20+20*i,s.wetInput[i],s.inputTiming);
            put(0x238+60*i,s.firstFilter[i]);put(0x420+60*i,s.secondFilter[i]);
            put(0x152a8c+512*i,s.alignment[i]);}
        gain(0x2b0,s.firstOutput,s.inputTiming);gain(0x498,s.secondOutput,s.inputTiming);
        gain(0x152a48,s.dryMaster,s.bypassTiming);gain(0x152a5c,s.wetMaster,s.bypassTiming);
        put(0x152a70,s.requested);put(0x152a74,s.current);raw[0x152a78]=std::uint8_t(s.pending);
        put(0x152a80,s.delay);put(0x152a84,s.delayedBranch);put(0x152a88,s.writeIndex);
    }
    void process(float* l,float* r){float* channels[]{l,r};using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Function>(0x14060d3b0)(raw,channels);}
    void exportState(){get(0x788,state.network);
        for(unsigned i=0;i<2;++i){get(0xd0+20*i,state.dryPan[i]);get(0x152a28+20*i,state.wetInput[i]);
            get(0x238+60*i,state.firstFilter[i]);get(0x420+60*i,state.secondFilter[i]);get(0x152a8c+512*i,state.alignment[i]);}
        get(0x2b8,state.firstOutput);get(0x4a0,state.secondOutput);get(0x152a50,state.dryMaster);get(0x152a64,state.wetMaster);
        get(0x152a70,state.requested);get(0x152a74,state.current);state.pending=raw[0x152a78];get(0x152a88,state.writeIndex);
    }
};

class Core {
    std::unique_ptr<std::uint8_t[]> raw{new std::uint8_t[0x16f4d0]{}};
    CabRoomState& state;ChannelLayout left,right;RawLayer room;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw.get()+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw.get()+o,sizeof(v));}
    void gain(unsigned o,const GainState& g,const GainTiming& t){put(o,t);put(o+8,g);}
public:
    explicit Core(CabRoomState& s):state(s),left(s.stock.mix.microphones[0],raw.get()+0x7d0),right(s.stock.mix.microphones[1],raw.get()+0xe5b8),room(s.room,raw.get()+0x1c5b0){
        auto& m=s.stock.mix;gain(0x16f440,m.activity[0],m.timing);gain(0x16f454,m.activity[1],m.timing);
        gain(0x16f468,m.normalization,m.timing);gain(0x16f47c,m.wetMaster,m.timing);gain(0x16f490,m.dryMaster,m.timing);
        gain(0x16f4b0,s.roomCabSwitch,s.roomSwitchTiming);put(0x16f4c4,s.roomCabinet);put(0x16f4c8,s.switchBlocks);
        const auto selected=unsigned(s.parameters.stock.cabinet);put(0x7cc,selected);
        for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)put((side?0xe5b8:0x7d0)+0x4580+0x45c0*c,s.sends[side][c]);
    }
    void process(float* l,float* r){float* channels[]{l,r};using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Function>(0x140610f20)(raw.get(),channels);}
    void exportState(){left.exportState();right.exportState();room.exportState();
        auto& m=state.stock.mix;get(0x16f448,m.activity[0]);get(0x16f45c,m.activity[1]);get(0x16f470,m.normalization);
        get(0x16f484,m.wetMaster);get(0x16f498,m.dryMaster);get(0x16f4b0,state.roomSwitchTiming);get(0x16f4b8,state.roomCabSwitch);
        get(0x16f4c4,state.roomCabinet);get(0x16f4c8,state.switchBlocks);
        for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)get((side?0xe5b8:0x7d0)+0x4580+0x45c0*c,state.sends[side][c]);
    }
};
#endif
int main(int argc,char** argv){try{
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);auto p=std::make_unique<Packet>();
        for(unsigned i=0;i<12;++i){std::memset(p.get(),0,sizeof(Packet));CabRoomParameters control;
            control.stock.cabinet=Cabinet(i%3);control.stock.mic[0].microphone={i%10,(i+2)%10,(i+4)%10};
            control.stock.mic[1].microphone={(i+8)%10,(i+5)%10,(i+3)%10};
            control.stock.mic[0].position=float(i%6)*.2f;control.stock.mic[1].distance=float(i%3)*.5f;
            control.room[0].active=i%2!=0;control.room[1].active=i%3!=0;
            control.room[0].levelDecibels=-6.f+float(i%3);control.room[1].levelDecibels=-9.f;
            if(!prepareCabRoom48k(p->state,control))throw std::runtime_error("Fixture prepare failed");
            if(i%4==0){control.room[0].active=control.room[1].active=true;setCabRoomParameters(p->state,control);}
            if(i%4==1){control.room[0].active=control.room[1].active=false;setCabRoomParameters(p->state,control);}
            if(i%4==2){control.stock.cabinet=Cabinet((i+1)%3);setCabRoomParameters(p->state,control);}
            p->state.switchBlocks=i%2?149u:160u;
            if(i%2==0)p->state.roomCabSwitch={1.f,1.f,0.f};
            for(unsigned n=0;n<32;++n){p->left[n]=std::sin(float(i*32+n)*.07f)*.05f;p->right[n]=p->left[n]*.3f;}
            p->blocks=i<6?1u:1601u;out.write(reinterpret_cast<const char*>(p.get()),sizeof(Packet));
        }
        if(!out)throw std::runtime_error("Fixture write failed");std::cout<<"{\"packet_bytes\":"<<sizeof(Packet)<<",\"state_bytes\":"<<sizeof(CabRoomState)<<",\"cases\":12,\"audio_blocks\":9612}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid CabRoom corpus");
#ifdef CAB_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream output(argv[3],std::ios::binary);auto p=std::make_unique<Packet>();
    for(std::size_t off=0;off<corpus.size();off+=sizeof(Packet)){
        std::memcpy(p.get(),corpus.data()+off,sizeof(Packet));if(p->blocks<1||p->blocks>4096)throw std::runtime_error("Block count outside bounds");
#ifdef CAB_REFERENCE_X86
        Core reference(p->state);
#endif
        for(unsigned b=0;b<p->blocks;++b){
#ifdef CAB_REFERENCE_X86
            reference.process(p->left.data(),p->right.data());reference.exportState();
#else
            processCabRoomBlock32(p->left.data(),p->right.data(),p->state);
#endif
            output.write(reinterpret_cast<const char*>(p->left.data()),128);output.write(reinterpret_cast<const char*>(p->right.data()),128);
            // Deterministic continuing excitation, not generated by either DSP.
            for(unsigned n=0;n<32;++n){p->left[n]=float(int((b*32+n)%97)-48)*.0007f;p->right[n]=p->left[n]*.3f;}
        }
        output.write(reinterpret_cast<const char*>(&p->state),sizeof(p->state));
    }
    if(!output)throw std::runtime_error("CabRoom output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
