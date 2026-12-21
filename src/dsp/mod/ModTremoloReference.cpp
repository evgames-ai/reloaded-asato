#include "RecoveredModTremolo.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp;
using namespace reloaded::dsp::mod;
struct Packet {ModTremoloCoreState state;std::array<float,32>audio;std::uint32_t blocks;};
#ifdef MOD_TREMOLO_X86
struct Raw {
    alignas(32)std::array<std::uint8_t,0x1280>object{};
    template<class T>void put(unsigned at,const T&v){std::memcpy(object.data()+at,&v,sizeof(v));}
    template<class T>T get(unsigned at){T v;std::memcpy(&v,object.data()+at,sizeof(v));return v;}
    explicit Raw(ModTremoloCoreState& s){auto&v=s.voice;
        put(0,v.output);put(4,v.level);put(8,v.baseline);
        put(0x14,v.wave.phase);put(0x18,v.wave.previousPhase);put(0x1c,v.wave.phaseOffset);put(0x24,v.wave.invert);
        put(0x30,v.wave.split);put(0x38,v.wave.warp);put(0x4c,v.wave.wrap);
        put(0x8c,v.slew);put(0xd4,v.reportedPhase);put(0xd8,v.phaseOffset);put(0xdc,v.shiftedPhase);
        put(0xe8,v.levelTarget);put(0xec,v.levelRise);put(0xf0,v.levelFall);put(0x2f0,v.phase);put(0x2f4,v.increment);
        put(0x1224,.5f); // Native pair balance: select first superoscillator.
        put(0x1268,s.levelTiming);put(0x1270,s.level);
    }
    void read(ModTremoloCoreState& s){auto&v=s.voice;
        v.output=get<float>(0);v.level=get<float>(4);v.phase=get<float>(0x2f0);v.reportedPhase=get<float>(0xd4);v.shiftedPhase=get<float>(0xdc);
        v.wave.phase=get<float>(0x14);v.wave.previousPhase=get<float>(0x18);v.wave.wrap=get<std::int32_t>(0x4c);v.slew=get<ModSlewState>(0x8c);
        s.level=get<GainState>(0x1270);
    }
};
#endif
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: ModTremoloReference PE voice|chain corpus output");
        const bool chain=std::string(argv[2])=="chain";if(!chain&&std::string(argv[2])!="voice")throw std::runtime_error("Bad mode");
        const auto input=reloaded::oracle::readFile(argv[3]);if(input.empty()||input.size()%sizeof(Packet))throw std::runtime_error("Bad corpus");
#ifdef MOD_TREMOLO_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x14218ee3c,28,false},
            {0x14218efd0,542,true},{0x14218fdf0,515,true},{0x14218f7c0,812,true},{0x14218f640,175,true},
            {0x14218c2a0,380,true},{0x142190360,237,true},{0x142190280,203,true},
            {0x14062aae0,188,true},{0x14218ed30,268,true},{0x14057c9f0,136,true},
            {0x1403e9630,11,true},{0x1403e9640,5,true},{0x1403e9550,9,true},
            {0x142194b30,1782,true},{0x145cdf750,0x1200,false},{0x145ce1330,16,false},
            {0x145ce34f0,0xec0,false},{0x14624559c,4,false,true},
            {0x1416429a8,100,true},{0x1416464b0,73,true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(Packet)){
            Packet p;std::memcpy(&p,input.data()+at,sizeof(p));if(p.blocks>128||p.state.voice.slew.mode>4)throw std::runtime_error("Bounds");
#ifdef MOD_TREMOLO_X86
            Raw raw(p.state);std::array<float,5> depth{{p.state.depthTiming.sampleRate,p.state.depthTiming.smoothingMilliseconds,p.state.depth.current,p.state.depth.target,p.state.depth.remainingSamples}};
#endif
            for(unsigned block=0;block<p.blocks;++block){
#ifdef MOD_TREMOLO_X86
                raw.put(0xd4,raw.get<float>(0x2f0));
#else
                p.state.voice.reportedPhase=p.state.voice.phase;
#endif
                for(unsigned i=0;i<32;++i){
#ifdef MOD_TREMOLO_X86
                    if(chain){
                        using Scalar=float(__attribute__((ms_abi))*)(void*);
                        using Wave=float(__attribute__((ms_abi))*)(void*);
                        using Vca=float(__attribute__((ms_abi))*)(void*,float,float,float);
                        const float amount=reinterpret_cast<Scalar>(0x14057c9f0)(depth.data());
                        const float wave=reinterpret_cast<Wave>(0x14218c2a0)(raw.object.data());
                        p.audio[i]=reinterpret_cast<Vca>(0x14062aae0)(raw.object.data(),p.audio[i],wave,amount);
                    }
                    using Advance=void(__attribute__((ms_abi))*)(void*,std::uint64_t,std::uint64_t,std::uint8_t,float);
                    reinterpret_cast<Advance>(0x14218efd0)(raw.object.data(),0,0,0,0.f);
#else
                    if(chain){}else advanceModPrimaryVoice(p.state.voice);
#endif
                }
#ifndef MOD_TREMOLO_X86
                if(chain)processModTremoloCoreBlock32(p.audio.data(),p.state);
#endif
            }
#ifdef MOD_TREMOLO_X86
            raw.read(p.state);std::memcpy(&p.state.depth,depth.data()+2,12);
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
