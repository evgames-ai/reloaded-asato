#include "RecoveredCustomCab.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
using namespace reloaded::dsp::cab;
static void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
int main(){try{
    auto custom=std::make_unique<CustomCabState>();auto stock=std::make_unique<CabRoomState>();
    CabRoomParameters control;control.room[0].active=true;control.room[1].active=true;
    require(prepareCustomCab48k(*custom,control)&&prepareCabRoom48k(*stock,control),"Stock comparison prepare failed");
    std::array<float,32> l{},r{};unsigned checked=0;
    for(unsigned b=0;b<1600;++b){
        for(unsigned i=0;i<32;++i){l[i]=float(int((b*32+i)%97)-48)*.0007f;r[i]=l[i]*.3f;}
        auto sl=l,sr=r;processCustomCabBlock32(l.data(),r.data(),*custom);processCabRoomBlock32(sl.data(),sr.data(),*stock);
        require(l==sl&&r==sr,"Stock path changed with CustomIR support");
        require(std::memcmp(&custom->core,stock.get(),sizeof(CabRoomState))==0,"Stock/Room state changed with CustomIR support");
        checked+=32;
    }
    control=CabRoomParameters{};control.stock.mic[0].microphone={10,10,10};control.stock.mic[1].active=false;
    control.stock.mic[0].pan=-1.f;control.stock.mic[0].levelDecibels=6.f;
    require(prepareCustomCab48k(*custom,control),"Custom prepare failed");l.fill(0.f);r.fill(0.f);l[0]=1.f;
    processCustomCabBlock32(l.data(),r.data(),*custom);
    for(unsigned i=0;i<32;++i)require(l[i]==0.f&&r[i]==0.f,"Empty custom response used a substitute IR");
    std::array<float,1024> taps{};taps[0]=.7f;taps[17]=.2f;taps[1023]=-.17f;
    unsigned impulseSamples=0;
    for(unsigned cab=0;cab<3;++cab)for(unsigned invert=0;invert<2;++invert){
        control.stock.cabinet=Cabinet(cab);control.stock.mic[0].inverted=invert!=0;
        require(prepareCustomCab48k(*custom,control),"Prepared custom chain failed");
        require(setCustomCabImpulse(*custom,cab,taps),"Custom payload rejected");
        for(unsigned b=0;b<40;++b){l.fill(0.f);r.fill(0.f);if(b==0)l[0]=1.f;
            processCustomCabBlock32(l.data(),r.data(),*custom);
            for(unsigned i=0;i<32;++i){const auto n=b*32+i;
                const float expected=n<1024?(invert?-taps[n]:taps[n])*custom->core.stock.mix.bothScale:0.f;
                require(std::fabs(l[i]-expected)<=std::max(1.e-8f,std::fabs(expected)*2.e-6f),"Custom impulse changed tap timing/gain");
                require(r[i]==0.f,"Hard-left custom response leaked right");++impulseSamples;
            }
        }
    }
    // Custom10→stock0 must fade even when0 was the last stock index. The
    // initial switch/crossfade implementation explicitly retained that index.
    control.stock.cabinet=Cabinet::d30;control.stock.mic[0].microphone[0]=0;
    require(setCustomCabParameters(*custom,control),"Returning to stock failed");
    require(custom->core.stock.impulses[0][0][0].changePending,"Custom-to-prior-stock skipped its fade");
    // The cabinet was previously2: its50ms selection fade precedes the25ms
    // loader fade, which advances only while cabinet0 is actually processed.
    for(unsigned b=0;b<160;++b){l.fill(0.f);r.fill(0.f);processCustomCabBlock32(l.data(),r.data(),*custom);}
    require(!custom->core.stock.impulses[0][0][0].changePending,"Returning stock IR never settled");
    for(unsigned turn=0;turn<192;++turn){
        const unsigned id=turn%6;control.stock.cabinet=Cabinet(turn%3);
        control.stock.mic[id/3].microphone[id%3]=turn%4==0?10u:turn%10;
        control.stock.mic[0].position=float(turn%101)*.01f;control.stock.mic[1].distance=float((turn*3)%101)*.01f;
        control.room[0].active=turn%3!=0;control.room[1].active=turn%5!=0;
        require(setCustomCabParameters(*custom,control),"Rapid custom control rejected");
        require(setCustomCabImpulse(*custom,id,taps),"Rapid payload rejected");
        for(unsigned i=0;i<32;++i){l[i]=std::sin(float(turn*32+i)*.031f)*.1f;r[i]=l[i]*.37f;}
        processCustomCabBlock32(l.data(),r.data(),*custom);
        for(unsigned i=0;i<32;++i)require(std::isfinite(l[i])&&std::isfinite(r[i]),"Rapid custom controls produced nonfinite audio");
    }
    auto before=std::make_unique<CustomCabState>(*custom);auto invalid=control;invalid.stock.mic[1].microphone[0]=11;
    require(!setCustomCabParameters(*custom,invalid),"Unknown microphone accepted");
    invalid=control;invalid.stock.mic[0].pan=std::numeric_limits<float>::quiet_NaN();
    require(!setCustomCabParameters(*custom,invalid),"Nonfinite pan accepted");
    require(!setCustomCabImpulse(*custom,6,taps),"Unknown payload ID accepted");
    taps[3]=std::numeric_limits<float>::infinity();require(!setCustomCabImpulse(*custom,0,taps),"Nonfinite payload accepted");
    require(std::memcmp(custom.get(),before.get(),sizeof(CustomCabState))==0,"Rejected update mutated custom cabinet state");
    std::cout<<"{\"status\":\"PASS\",\"state_bytes\":"<<sizeof(CustomCabState)<<",\"stock_frames_compared\":"<<checked
             <<",\"custom_impulse_samples_checked\":"<<impulseSamples
             <<",\"tests\":[\"stock/Room compatibility\",\"empty custom silence\",\"1024-tap timing/gain/phase/pan\",\"custom-to-stock fade\",\"rapid reloads and Room controls\",\"invalid input without mutation\"]}\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
