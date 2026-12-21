#include "RecoveredCabRoom.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace reloaded::dsp::cab;
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void zero(std::array<float,32>& l,std::array<float,32>& r){l.fill(0.f);r.fill(0.f);}
}
int main(){try{
    auto on=std::make_unique<CabRoomState>(),off=std::make_unique<CabRoomState>();
    auto stock=std::make_unique<StockCabState>();CabRoomParameters parameters;
    parameters.stock.cabinet=Cabinet::star;parameters.room[0].active=parameters.room[1].active=true;
    require(prepareCabRoom48k(*on,parameters),"Room prepare failed");
    auto inactive=parameters;inactive.room[0].active=inactive.room[1].active=false;
    require(prepareCabRoom48k(*off,inactive)&&prepareStockCab48k(*stock,parameters.stock),"Inactive/baseline prepare failed");
    std::array<float,32> l{},r{},a{},b{},x{},y{};
    for(unsigned block=0;block<256;++block){
        zero(l,r);processCabRoomBlock32(l.data(),r.data(),*on);
        zero(l,r);processCabRoomBlock32(l.data(),r.data(),*off);
        zero(l,r);processStockCabBlock32(l.data(),r.data(),*stock);
    }
    double tailEnergy=0.,earlyEnergy=0.,lateEnergy=0.;unsigned comparisons=0;
    for(unsigned block=0;block<1100;++block){
        zero(l,r);if(block==0){l[0]=.1f;r[0]=.03f;}a=l;b=r;x=l;y=r;
        processCabRoomBlock32(l.data(),r.data(),*on);
        processCabRoomBlock32(a.data(),b.data(),*off);processStockCabBlock32(x.data(),y.data(),*stock);
        for(unsigned i=0;i<32;++i){
            require(std::isfinite(l[i])&&std::isfinite(r[i]),"Room produced non-finite audio");
            require(a[i]==x[i]&&b[i]==y[i],"Room disabled differs from qualified stock chain");++comparisons;
            const double differenceL=double(l[i])-a[i],differenceR=double(r[i])-b[i];
            const double energy=differenceL*differenceL+differenceR*differenceR;
            if(block>32)tailEnergy+=energy;
            if(block>=80&&block<400)earlyEnergy+=energy;
            if(block>=800)lateEnergy+=energy;
        }
    }
    require(tailEnergy>1.e-10,"Prepared Room has no tail beyond the1024-tap direct response");
    require(lateEnergy<earlyEnergy,"Recovered Room tail does not decay");
    require(setCabRoomParameters(*on,inactive),"Room off request failed");
    for(unsigned block=0;block<200;++block){zero(l,r);processCabRoomBlock32(l.data(),r.data(),*on);}
    require(on->room.current==0&&on->room.requested==0&&on->room.wetMaster.current==0.f,"Room off transition did not finish");
    for(unsigned change=0;change<192;++change){
        parameters.stock.cabinet=Cabinet(change%3);parameters.stock.mic[0].microphone[change%3]=change%10;
        parameters.room[0].active=change%3!=0;parameters.room[1].active=change%5!=0;
        parameters.room[0].levelDecibels=-24.f+float(change%25);
        require(setCabRoomParameters(*on,parameters),"Rapid Cab/Room update failed");
        for(unsigned i=0;i<32;++i){l[i]=std::sin(float(change*32+i)*.03f)*.02f;r[i]=l[i]*.2f;}
        processCabRoomBlock32(l.data(),r.data(),*on);
        for(unsigned i=0;i<32;++i)require(std::isfinite(l[i])&&std::isfinite(r[i]),"Rapid Cab/Room changes produced non-finite audio");
    }
    auto invalid=parameters;invalid.stock.mic[0].microphone[0]=10;
    require(!setCabRoomParameters(*on,invalid),"Unsupported CustomIR was silently accepted");
    std::cout<<"{\"status\":\"PASS\",\"state_bytes\":"<<sizeof(CabRoomState)
             <<",\"stock_baseline_frames\":"<<comparisons<<",\"room_tail_energy\":"<<tailEnergy
             <<",\"early_window_energy\":"<<earlyEnergy<<",\"late_window_energy\":"<<lateEnergy<<"}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
