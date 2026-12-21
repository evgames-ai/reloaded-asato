#include "RecoveredStereoEq.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp;
struct Packet{eq::StereoEqState state;float audio[2][32];std::uint32_t blocks;};
static_assert(sizeof(Packet)==11692);
#ifdef STEREO_EQ_X86
struct Raw {
    alignas(64) std::array<std::uint8_t,0x47a0> storage;
    std::array<std::array<std::array<float,22>,2>,3> histories{};
    std::uint8_t* data=storage.data()+64;
    template<class T>void put(unsigned at,const T& v){std::memcpy(data+at,&v,sizeof(v));}
    template<class T>T get(unsigned at){T v;std::memcpy(&v,data+at,sizeof(v));return v;}
    void gain(unsigned at,const GainState& g,const GainTiming& t){put(at,t.sampleRate);put(at+4,t.smoothingMilliseconds);put(at+8,g);}
    void readGain(unsigned at,GainState& g,GainTiming& t){t.sampleRate=get<float>(at);t.smoothingMilliseconds=get<float>(at+4);g=get<GainState>(at+8);}
    void ring(unsigned delay,unsigned index,unsigned at,const eq::StereoRing128& s){put(delay,s.delay);put(index,s.index);put(at,s.history);}
    void readRing(unsigned delay,unsigned index,unsigned at,eq::StereoRing128& s){s.delay=get<std::uint32_t>(delay);s.index=get<std::uint32_t>(index);s.history=get<decltype(s.history)>(at);}
    void bypass(unsigned at,const eq::BypassFade& s){put(at,s.current);put(at+1,s.requested);put(at+2,s.transitioning);put(at+3,s.reserved);gain(at+4,s.wet,s.wetTiming);gain(at+24,s.dry,s.dryTiming);}
    void readBypass(unsigned at,eq::BypassFade& s){s.current=get<std::uint8_t>(at);s.requested=get<std::uint8_t>(at+1);s.transitioning=get<std::uint8_t>(at+2);s.reserved=get<std::uint8_t>(at+3);readGain(at+4,s.wet,s.wetTiming);readGain(at+24,s.dry,s.dryTiming);}
    explicit Raw(eq::StereoEqState& s) {
        storage.fill(0xa5);std::memset(data,0,0x4720);
        constexpr unsigned combo=0xc80;
        for(unsigned b=0;b<3;++b) {
            const unsigned bank=combo+0x40+b*0xde8,inner=bank+0x40;
            auto& state=s.combo.banks[b];auto& d=state.dynamic;
            put(inner+0x2c0,d.bands);auto* c=d.cascade.coefficients.data();put(inner+0x958,c);
            for(unsigned channel=0;channel<2;++channel) {
                auto* history=histories[b][channel].data();put(inner+0x960+channel*8,history);
                for(unsigned section=0;section<11;++section) {
                    const auto& stage=d.cascade.channels[channel][section];
                    history[section*2]=stage.z1;history[section*2+1]=stage.z2;
                    put(inner+0x464+(channel*11+section)*20,stage.wet);
                    put(inner+0x61c+(channel*11+section)*20,stage.dry);
                }
            }
            ring(bank+0x9dc,bank+0x9e0,bank+0x9e4,state.dryAlignment);bypass(bank+0x9b0,state.bypass);
            ring(combo+0x2a44+b*4,combo+0x2a50+b*4,combo+0x2a5c+b*1024,s.combo.alignment[b]);
            gain(combo+0x29f8+b*20,s.combo.fade[b],s.combo.timing[b]);
        }
        put(combo+0x2a34,s.combo.requested);put(combo+0x2a38,s.combo.current);put(combo+0x2a3c,s.combo.transitioning);
        ring(0x430c,0x4310,0x4314,s.dryAlignment);bypass(0x42e0,s.bypass);
    }
    void read(eq::StereoEqState& s) {
        constexpr unsigned combo=0xc80;
        for(unsigned b=0;b<3;++b) {
            const unsigned bank=combo+0x40+b*0xde8,inner=bank+0x40;
            auto& state=s.combo.banks[b];auto& d=state.dynamic;
            d.bands=get<decltype(d.bands)>(inner+0x2c0);
            for(unsigned channel=0;channel<2;++channel)for(unsigned section=0;section<11;++section) {
                auto& stage=d.cascade.channels[channel][section];
                stage.z1=histories[b][channel][section*2];stage.z2=histories[b][channel][section*2+1];
                stage.wet=get<GainState>(inner+0x464+(channel*11+section)*20);
                stage.dry=get<GainState>(inner+0x61c+(channel*11+section)*20);
            }
            readRing(bank+0x9dc,bank+0x9e0,bank+0x9e4,state.dryAlignment);readBypass(bank+0x9b0,state.bypass);
            readRing(combo+0x2a44+b*4,combo+0x2a50+b*4,combo+0x2a5c+b*1024,s.combo.alignment[b]);
            readGain(combo+0x29f8+b*20,s.combo.fade[b],s.combo.timing[b]);
        }
        s.combo.requested=get<std::int32_t>(combo+0x2a34);s.combo.current=get<std::int32_t>(combo+0x2a38);
        s.combo.transitioning=get<std::uint32_t>(combo+0x2a3c);
        readRing(0x430c,0x4310,0x4314,s.dryAlignment);readBypass(0x42e0,s.bypass);
        for(unsigned i=0;i<64;++i)if(storage[i]!=0xa5||storage[storage.size()-1-i]!=0xa5)throw std::runtime_error("Raw EQ canary changed");
    }
};
static constexpr reloaded::oracle::Region regions[]{
    {0x14057e5e0,614,true},{0x14057d070,1037,true},{0x14057d480,598,true},{0x14057d6e0,675,true},
    {0x14057ad70,1280,true},{0x14057c5d0,734,true},{0x14057ca80,1047,true},{0x1421366c0,174,true},
    {0x1403e9550,9,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
    {0x14057ed70,136,true},{0x1403e9630,11,true},{0x14044f710,5,true},
    {0x142194558,101,true},{0x1416463d8,213,true},{0x142193f14,577,true},
    {0x1404b7c40,5,true},{0x142195a70,1651,true},
    {0x1403e9620,5,true},{0x1403e9640,5,true},{0x142193090,1279,true},{0x142194b30,1782,true},
    {0x142187c40,229,true},{0x142187dc0,370,true},{0x142188140,351,true},
    {0x145cdf750,0x1200,false},{0x145ce0c10,16,false},{0x145ce1330,48,false},
    {0x14530bdc8,48,false},{0x145ce34f0,0xec0,false},{0x14624559c,4,false,true},
};
#endif
int main(int argc,char** argv){try {
    if(argc!=4)throw std::runtime_error("Usage: StereoEqReference PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);
    if(input.empty()||input.size()%sizeof(Packet))throw std::runtime_error("Invalid stereo EQ corpus");
#ifdef STEREO_EQ_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t i=0;i<input.size();i+=sizeof(Packet)) {
        Packet p;std::memcpy(&p,input.data()+i,sizeof(p));
        if(p.blocks>256||p.state.combo.current<0||p.state.combo.current>2||p.state.combo.requested<0||p.state.combo.requested>2)
            throw std::runtime_error("Invalid EQ blocks/selector");
        for(const auto& b:p.state.combo.banks)if(b.dryAlignment.index>127)throw std::runtime_error("Invalid bank ring index");
        for(const auto& bank:p.state.combo.banks)for(const auto& b:bank.dynamic.bands)
            if(!(static_cast<unsigned>(b.type)<10&&b.frequency>=2&&b.frequency<=20000&&b.currentFrequency>=2&&b.currentFrequency<=20000
                &&b.q>=.1f&&b.q<=20&&b.currentQ>=.1f&&b.currentQ<=20&&b.linearGain>=.0001f&&b.linearGain<=16
                &&b.currentGain>=.0001f&&b.currentGain<=16&&b.smoothing>=0&&b.smoothing<=1))
                throw std::runtime_error("Outside reviewed dynamic EQ domain");
        for(const auto& ring:p.state.combo.alignment)if(ring.index>127)throw std::runtime_error("Invalid combo ring index");
        if(p.state.dryAlignment.index>127)throw std::runtime_error("Invalid outer ring index");
        float source[2][32];std::memcpy(source,p.audio,sizeof(source));
#ifdef STEREO_EQ_X86
        Raw raw(p.state);auto* object=raw.data;float* channels[]{p.audio[0],p.audio[1]};auto* audio=channels;
        using Function=void (__attribute__((ms_abi)) *)(void*,void*);
        for(unsigned block=0;block<p.blocks;++block){std::memcpy(p.audio,source,sizeof(source));reinterpret_cast<Function>(0x14057e5e0)(&object,&audio);}
        raw.read(p.state);
#else
        for(unsigned block=0;block<p.blocks;++block){std::memcpy(p.audio,source,sizeof(source));eq::processStereoEqBlock32(p.audio[0],p.audio[1],p.state);}
#endif
        out.write(reinterpret_cast<const char*>(&p),sizeof(p));
    }
    if(!out)throw std::runtime_error("Output failed");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
