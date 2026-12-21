#include "RecoveredRoomLayer.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#ifdef CAB_REFERENCE_X86
#include "CabMemcpyReference.hpp"
#endif

using namespace reloaded::dsp::cab;
struct Packet {RoomLayerState state;std::array<float,32> left,right;std::uint32_t blocks;};
static_assert(sizeof(Packet)==1386380);
#ifdef CAB_REFERENCE_X86
class RawLayer {
    std::unique_ptr<std::uint8_t[]> raw{new std::uint8_t[0x152e8c]{}};
    RoomLayerState& state;
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw.get()+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw.get()+o,sizeof(v));}
    void gain(unsigned o,const reloaded::dsp::GainState& v,const reloaded::dsp::GainTiming& t){put(o,t);put(o+8,v);}
public:
    explicit RawLayer(RoomLayerState& s):state(s){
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
        reinterpret_cast<Function>(0x14060d3b0)(raw.get(),channels);}
    void exportState(){get(0x788,state.network);
        for(unsigned i=0;i<2;++i){get(0xd0+20*i,state.dryPan[i]);get(0x152a28+20*i,state.wetInput[i]);
            get(0x238+60*i,state.firstFilter[i]);get(0x420+60*i,state.secondFilter[i]);get(0x152a8c+512*i,state.alignment[i]);}
        get(0x2b8,state.firstOutput);get(0x4a0,state.secondOutput);get(0x152a50,state.dryMaster);get(0x152a64,state.wetMaster);
        get(0x152a70,state.requested);get(0x152a74,state.current);state.pending=raw[0x152a78];get(0x152a88,state.writeIndex);
    }
};
#endif
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Room FDN corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
        {0x14060d3b0,1332,true},{0x14057ca80,1047,true},{0x142171030,192,true},{0x142188300,544,true},
        {0x145ce0df0,16,false},{0x145ce0ce0,16,false},
        {0x14062b860,2302,true},{0x14062c160,373,true},{0x14062c2e0,810,true},
        {0x1406251b0,2251,true},{0x140624820,1089,true},{0x140581f40,382,true},{0x14057ed70,136,true},
        {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
        {0x14530bdc8,32,false},{0x14530bde8,16,false},
        {0x145ce1330,16,false},{0x145ce1350,16,false},{0x145ce02d4,4,false},{0x145ce062c,4,false},
        {0x14062ce20,4693,true},{0x14062ebc0,614,true},{0x141620750,0x587,true},
        {0x141620e00,400,true},{0x142193f14,577,true},{0x1403e9630,11,true},
        {0x1403e9640,5,true},{0x142194b30,1782,true},{0x1403e9550,9,true},
        {0x1416429a8,100,true},{0x1416464b0,73,true},
        {0x145cdf7a8,4,false},{0x145ce0338,4,false},{0x145cdf870,4,false},
        {0x145cdf7e0,4,false},{0x145cdfba0,4,false},{0x145ce0208,4,false},
        {0x145ce10f0,16,false},{0x145cdfa54,4,false},{0x145cdfc98,4,false},
        {0x145ce1330,16,false},{0x145ce1350,16,false},
        {0x145ce34f0,0xec0,false},{0x145eca8b0,8,false},
        {0x14624559c,4,false,true},{0x146243c84,4,false,true},
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream output(argv[3],std::ios::binary);auto p=std::make_unique<Packet>();
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        std::memcpy(p.get(),corpus.data()+offset,sizeof(Packet));
        if(p->blocks<1||p->blocks>256)throw std::runtime_error("FDN block count out of bounds");
        for(auto index:p->state.network.fdn.read)if(index>262144)throw std::runtime_error("FDN read index out of bounds");
        for(auto index:p->state.network.fdn.write)if(index>262144)throw std::runtime_error("FDN write index out of bounds");
        for(const auto& d:p->state.network.fdn.modulated)if(d.writeIndex>16384||d.delayMilliseconds<2.f||d.delayMilliseconds>100.f)
            throw std::runtime_error("FDN modulated index/time out of bounds");
#ifdef CAB_REFERENCE_X86
        RawLayer reference(p->state);
#endif
        for(unsigned b=0;b<p->blocks;++b){
#ifdef CAB_REFERENCE_X86
            reference.process(p->left.data(),p->right.data());reference.exportState();
#else
            processRoomLayerBlock32(p->left.data(),p->right.data(),p->state);
#endif
            output.write(reinterpret_cast<const char*>(p.get()),sizeof(Packet));
        }
    }
    if(!output)throw std::runtime_error("Room FDN output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
