// Reuse the qualified raw cabinet/Room layout and its reviewed region ledger.
// The old runner remains a standalone test; renaming main avoids changing it.
#define main stockCabRoomReferenceMain
#include "CabRoomReference.cpp"
#undef main
#include "RecoveredCustomCab.hpp"
#include <random>

struct CustomPacket {
    CustomCabState state;
    std::array<float,32> left,right;
    std::uint32_t blocks,seed;
};
#ifdef CAB_REFERENCE_X86
static const reloaded::oracle::Region customRegions[]{
    {0x14060ed30,3078,true}, // bounded update wrapper, all generic callbacks null
    {0x140615330,0x31d,true}, // inactive bypass route only; zero channel counts
    {0x14058f040,22,true},{0x14058f285,6,true}, // clean filter-model branch
    {0x140613240,88,true},{0x1406131c0,51,true},{0x140613200,51,true},
    {0x145cdf898,4,false}, // exact1/16 morph increment, used by both callbacks
    {0x1406149a0,210,true},
    {0x14060fda0,0x269,true}, // float payload validation/copy, includes jump table
    {0x140614180,1040,true},{0x140614590,1040,true},{0x140614a80,1040,true},
    {0x145a48ef0,240,false},{0x145a49810,0x21c000,false},{0x145ecc5a0,0x10e0,false},
};
class CustomCore {
    std::unique_ptr<std::uint8_t[]> storage{new std::uint8_t[0x16f790]{}};
    std::uint8_t* raw=storage.get()+0x2c0;
    CustomCabState& custom;CabRoomState& state;
    ChannelLayout left,right;RawLayer room;
    std::array<float,8> inactiveBypass{};
    template<typename T>void put(unsigned o,const T& v){std::memcpy(raw+o,&v,sizeof(v));}
    template<typename T>void get(unsigned o,T& v)const{std::memcpy(&v,raw+o,sizeof(v));}
    void gain(unsigned o,const GainState& g,const GainTiming& t){put(o,t);put(o+8,g);}
    unsigned slot(unsigned side,unsigned c,unsigned ch)const{return(side?0xe5b8:0x7d0)+0x40+c*0x45c0+0x240+ch*0x2180;}
public:
    explicit CustomCore(CustomCabState& s):custom(s),state(s.core),left(s.core.stock.mix.microphones[0],raw+0x7d0),
        right(s.core.stock.mix.microphones[1],raw+0xe5b8),room(s.core.room,raw+0x1c5b0){
        const void* bypass=inactiveBypass.data();std::memcpy(storage.get()+0xf8,&bypass,sizeof(bypass));
        auto& m=state.stock.mix;gain(0x16f440,m.activity[0],m.timing);gain(0x16f454,m.activity[1],m.timing);
        gain(0x16f468,m.normalization,m.timing);gain(0x16f47c,m.wetMaster,m.timing);gain(0x16f490,m.dryMaster,m.timing);
        gain(0x16f4b0,state.roomCabSwitch,state.roomSwitchTiming);put(0x16f4c4,state.roomCabinet);put(0x16f4c8,state.switchBlocks);
        put(0x7cc,unsigned(state.parameters.stock.cabinet));
        for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c){
            put((side?0xe5b8:0x7d0)+0x4580+c*0x45c0,state.sends[side][c]);
            for(unsigned ch=0;ch<2;++ch){const auto b=slot(side,c,ch);const auto& ir=state.stock.impulses[side][c][ch];
                put(b+0x100,ir.morph);raw[b+0x120]=ir.dirty?1:0;
                put(b+0x124,3u);put(b+0x128,6u);put(b+0x12c,18u);
                put(b+0x130,ir.requestedMicrophone);put(b+0x134,ir.microphone);raw[b+0x138]=ir.changePending?1:0;
                raw[b+0x150]=custom.selectedCustom[side][c]?1:0;put(b+0x1180,custom.impulses[side][c].forward);
            }
        }
    }
    void select(unsigned id,unsigned index){
        if(custom.parameters.stock.mic[id/3].microphone[id%3]==index)return;
        using F=void(__attribute__((ms_abi)) *)(void*,float);
        for(unsigned ch=0;ch<2;++ch)reinterpret_cast<F>(0x140613240)(raw+slot(id/3,id%3,ch),float(index));
        custom.selectedCustom[id/3][id%3]=index==10;
        custom.parameters.stock.mic[id/3].microphone[id%3]=index;
        if(index<10){state.parameters.stock.mic[id/3].microphone[id%3]=index;state.stock.parameters.mic[id/3].microphone[id%3]=index;}
    }
    void payload(unsigned id,const std::array<float,1024>& samples){
        alignas(8)std::array<std::uint8_t,72> data{};
        const void* begin=samples.data();const void* end=samples.data()+1024;
        std::memcpy(data.data(),&begin,8);std::memcpy(data.data()+8,&end,8);data[0x40]=9;
        using F=bool(__attribute__((ms_abi)) *)(void*,unsigned,void*);
        if(!reinterpret_cast<F>(0x14060fda0)(raw,id,data.data()))throw std::runtime_error("Original rejected custom payload");
        get(slot(id/3,id%3,0)+0x1180,custom.impulses[id/3][id%3].forward);
        custom.impulses[id/3][id%3].available=true;
    }
    void position(unsigned side,float value,bool distance){
        using F=void(__attribute__((ms_abi)) *)(void*,float);
        for(unsigned c=0;c<3;++c)for(unsigned ch=0;ch<2;++ch)
            reinterpret_cast<F>(distance?0x140613200:0x1406131c0)(raw+slot(side,c,ch),value);
        auto& a=custom.parameters.stock.mic[side];auto& b=state.parameters.stock.mic[side];auto& d=state.stock.parameters.mic[side];
        if(distance)a.distance=b.distance=d.distance=value;else a.position=b.position=d.position=value;
    }
    void process(float* l,float* r){
        float* channels[]{l,r};float** audio=channels;
        using F=void(__attribute__((ms_abi)) *)(void*,float***);
        // This call performs recovered IR updates; the outer bypass is forced
        // inactive, with zero channel counts and all generic callbacks null.
        reinterpret_cast<F>(0x14060ed30)(storage.get(),&audio);
        using Process=void(__attribute__((ms_abi)) *)(void*,float**);
        reinterpret_cast<Process>(0x140610f20)(raw,channels);
    }
    void exportState(){
        left.exportState();right.exportState();room.exportState();
        auto& m=state.stock.mix;get(0x16f448,m.activity[0]);get(0x16f45c,m.activity[1]);get(0x16f470,m.normalization);
        get(0x16f484,m.wetMaster);get(0x16f498,m.dryMaster);get(0x16f4b0,state.roomSwitchTiming);get(0x16f4b8,state.roomCabSwitch);
        get(0x16f4c4,state.roomCabinet);get(0x16f4c8,state.switchBlocks);
        for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c){
            get((side?0xe5b8:0x7d0)+0x4580+0x45c0*c,state.sends[side][c]);
            for(unsigned ch=0;ch<2;++ch){const auto b=slot(side,c,ch);auto& ir=state.stock.impulses[side][c][ch];
                get(b+0x100,ir.morph);ir.dirty=raw[b+0x120]!=0;get(b+0x130,ir.requestedMicrophone);
                get(b+0x134,ir.microphone);ir.changePending=raw[b+0x138]!=0;
            }
        }
    }
};
#endif
static std::array<float,1024> testPayload(unsigned seed,unsigned id,unsigned block){
    std::array<float,1024> result{};
    // Fixed integer excitation; neither floating-point implementation creates
    // its own corpus. Sparse late taps expose reversal and truncation mistakes.
    std::mt19937 random(seed+id*65537u+block*97u);
    for(unsigned i=0;i<1024;++i)result[i]=float(int(random()%2001u)-1000)*.00001f;
    result[0]=.7f;result[1023]=-.17f;return result;
}
int main(int argc,char** argv){try{
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);auto p=std::make_unique<CustomPacket>();
        unsigned blocks=0;
        for(unsigned i=0;i<18;++i){std::memset(p.get(),0,sizeof(CustomPacket));CabRoomParameters control;
            control.stock.cabinet=Cabinet(i%3);control.room[0].active=i%2!=0;control.room[1].active=i%3!=0;
            control.stock.mic[0].stereo=i%2!=0;control.stock.mic[1].stereo=i%4!=0;
            control.stock.mic[0].position=float(i%6)*.2f;control.stock.mic[1].distance=float(i%3)*.5f;
            if(!prepareCustomCab48k(p->state,control))throw std::runtime_error("Custom fixture prepare failed");
            for(unsigned id=0;id<6;++id){auto samples=testPayload(i,id,0);setCustomCabImpulse(p->state,id,samples);
                if((id+i)%3!=0)control.stock.mic[id/3].microphone[id%3]=10;}
            setCustomCabParameters(p->state,control);p->seed=i;
            p->blocks=i<6?1u:(i<12?193u:1601u);blocks+=p->blocks;
            out.write(reinterpret_cast<const char*>(p.get()),sizeof(CustomPacket));
        }
        if(!out)throw std::runtime_error("Custom corpus write failed");
        std::cout<<"{\"cases\":18,\"audio_blocks\":"<<blocks<<",\"state_bytes\":"<<sizeof(CustomCabState)<<",\"packet_bytes\":"<<sizeof(CustomPacket)<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(CustomPacket))throw std::runtime_error("Invalid custom corpus");
#ifdef CAB_REFERENCE_X86
    std::vector<reloaded::oracle::Region> all(std::begin(regions),std::end(regions));
    all.insert(all.end(),std::begin(customRegions),std::end(customRegions));
    reloaded::oracle::ReviewedPeImage image(argv[1],all.data(),all.size());MemcpyTables tables(argv[1]);
#endif
    auto p=std::make_unique<CustomPacket>();std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t off=0;off<corpus.size();off+=sizeof(CustomPacket)){
        std::memcpy(p.get(),corpus.data()+off,sizeof(CustomPacket));if(!p->blocks||p->blocks>4096)throw std::runtime_error("Invalid custom block count");
#ifdef CAB_REFERENCE_X86
        CustomCore reference(p->state);
#endif
        for(unsigned b=0;b<p->blocks;++b){
            if(b%47==1){const unsigned id=(b/47+p->seed)%6,index=b%141==1?10u:(b/47+p->seed)%10;
#ifdef CAB_REFERENCE_X86
                reference.select(id,index);
#else
                auto control=p->state.parameters;control.stock.mic[id/3].microphone[id%3]=index;
                if(!setCustomCabParameters(p->state,control))throw std::runtime_error("Native rejected custom selection");
#endif
            }
            if(b%61==2){const unsigned id=(b/61+p->seed)%6;const auto samples=testPayload(p->seed,id,b);
#ifdef CAB_REFERENCE_X86
                reference.payload(id,samples);
#else
                setCustomCabImpulse(p->state,id,samples);
#endif
            }
            if(b%19==3){const unsigned side=b%2;const bool distance=b%3!=0;const float value=float((b+p->seed)%101)*.01f;
#ifdef CAB_REFERENCE_X86
                reference.position(side,value,distance);
#else
                auto control=p->state.parameters;if(distance)control.stock.mic[side].distance=value;else control.stock.mic[side].position=value;
                setCustomCabParameters(p->state,control);
#endif
            }
#ifdef CAB_REFERENCE_X86
            reference.process(p->left.data(),p->right.data());reference.exportState();
#else
            processCustomCabBlock32(p->left.data(),p->right.data(),p->state);
#endif
            out.write(reinterpret_cast<const char*>(p->left.data()),128);out.write(reinterpret_cast<const char*>(p->right.data()),128);
            for(unsigned n=0;n<32;++n){p->left[n]=float(int((b*32+n)%97)-48)*.0007f;p->right[n]=p->left[n]*.3f;}
        }
        out.write(reinterpret_cast<const char*>(&p->state),sizeof(p->state));
    }
    if(!out)throw std::runtime_error("Custom output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
