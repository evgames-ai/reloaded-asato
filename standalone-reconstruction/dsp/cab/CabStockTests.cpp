#include "RecoveredStockCab.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

using namespace reloaded::dsp::cab;
namespace {
void require(bool condition,const char* text){if(!condition)throw std::runtime_error(text);}
void zero(std::array<float,32>& a,std::array<float,32>& b){a.fill(0.f);b.fill(0.f);}
}
int main(){try{
    auto s=std::make_unique<StockCabState>();StockCabParameters p;
    p.mic[0].microphone={2,2,2};p.mic[0].position=.4f;p.mic[0].distance=.5f;
    p.mic[0].pan=-1.f;p.mic[0].levelDecibels=6.f;p.mic[1].active=false;
    std::array<float,1024> taps;std::array<float,32> l{},r{};
    unsigned checked=0;
    for(unsigned c=0;c<3;++c)for(unsigned invert=0;invert<2;++invert){
        p.cabinet=Cabinet(c);p.mic[0].inverted=invert!=0;
        require(prepareStockCab48k(*s,p),"Stock prepare failed");
        require(copyStockImpulse(p.cabinet,2,1,2,taps),"Actual IR lookup failed");
        for(unsigned block=0;block<40;++block){zero(l,r);if(block==0)l[0]=1.f;
            processStockCabBlock32(l.data(),r.data(),*s);
            for(unsigned i=0;i<32;++i){
                const unsigned sample=block*32+i;
                const float expected=sample<1024?(invert?-taps[sample]:taps[sample])*s->mix.bothScale:0.f;
                require(std::abs(l[i]-expected)<=std::max(1.e-8f,std::abs(expected)*2.e-6f),"Prepared impulse differs from recorded taps");
                require(r[i]==0.f,"Hard left pan leaked right");++checked;
            }
        }
    }
    p=StockCabParameters{};p.mic[0].active=p.mic[1].active=false;
    require(prepareStockCab48k(*s,p),"Dry prepare failed");
    for(unsigned i=0;i<32;++i){l[i]=float(i-16.f)*.007f;r[i]=-l[i]*.41f;}
    const auto dryL=l,dryR=r;processStockCabBlock32(l.data(),r.data(),*s);
    require(l==dryL&&r==dryR,"Both microphones off must recover dry input");
    p=StockCabParameters{};require(prepareStockCab48k(*s,p),"Transition prepare failed");
    p.mic[0].microphone[0]=4;require(setStockCabParameters(*s,p),"Mic change rejected");
    for(unsigned b=0;b<38;++b){zero(l,r);processStockCabBlock32(l.data(),r.data(),*s);}
    require(s->impulses[0][0][0].microphone==0,"Mic switched before its fade-out completed");
    zero(l,r);processStockCabBlock32(l.data(),r.data(),*s);
    require(s->impulses[0][0][0].microphone==4&&!s->impulses[0][0][0].changePending,"Mic did not switch after fade-out");
    require(s->mix.microphones[0].cabinets[0].convolution[0].index==32,"Mic switch did not restart FIR history");
    p.cabinet=Cabinet::vishnu;p.mic[0].position=.9f;p.mic[0].distance=.9f;
    require(setStockCabParameters(*s,p),"Cab/morph change rejected");
    for(unsigned b=0;b<100;++b){zero(l,r);processStockCabBlock32(l.data(),r.data(),*s);}
    require(s->mix.microphones[0].currentCabinet==2&&s->mix.microphones[1].currentCabinet==2,"Cab selection did not finish");
    require(!s->impulses[0][2][0].dirty&&s->impulses[0][2][0].morph.position==.9f,"Position morph did not settle");
    for(unsigned turn=0;turn<128;++turn){
        p.cabinet=Cabinet(turn%3);p.mic[0].microphone[turn%3]=turn%10;
        p.mic[1].active=turn%2!=0;p.mic[0].stereo=turn%3==0;
        p.mic[0].pan=float(turn%21-10.f)*.1f;
        require(setStockCabParameters(*s,p),"Rapid stock control update rejected");
        for(unsigned i=0;i<32;++i){l[i]=std::sin(float(turn*32+i)*.031f)*.1f;r[i]=l[i]*.37f;}
        processStockCabBlock32(l.data(),r.data(),*s);
        for(unsigned i=0;i<32;++i)require(std::isfinite(l[i])&&std::isfinite(r[i]),"Rapid control sequence produced non-finite output");
    }
    auto invalid=p;invalid.mic[0].microphone[0]=10;
    require(!setStockCabParameters(*s,invalid),"CustomIR must be rejected explicitly");
    invalid=p;invalid.mic[1].position=std::numeric_limits<float>::quiet_NaN();
    require(!setStockCabParameters(*s,invalid),"Non-finite position accepted");
    require(s->parameters.mic[0].microphone==p.mic[0].microphone,"Invalid update corrupted existing settings");
    std::cout<<"{\"status\":\"PASS\",\"recorded_impulse_samples_checked\":"<<checked
             <<",\"stock_state_bytes\":"<<sizeof(StockCabState)<<",\"tests\":[\"recorded taps through complete prepared chain\",\"phase and hard pan\",\"both mics off dry path\",\"mic fade and history restart\",\"cab selection and morph\",\"rapid controls\",\"unsupported input rejection\"]}\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
