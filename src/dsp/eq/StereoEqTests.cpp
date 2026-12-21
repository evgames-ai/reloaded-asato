#include "RecoveredStereoEq.hpp"
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace reloaded::dsp::eq;
namespace {
struct Packet{StereoEqState state;float audio[2][32];std::uint32_t blocks;};
static_assert(sizeof(Packet)==11692);
unsigned checks=0;
void require(bool test,const char* message){++checks;if(!test)throw std::runtime_error(message);}
std::vector<char> read(const char* path){std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)throw std::runtime_error("Golden fixture missing");const auto n=f.tellg();if(n!=8*11692)throw std::runtime_error("Golden fixture length changed");std::vector<char> b(static_cast<std::size_t>(n));f.seekg(0);f.read(b.data(),n);return b;}
}
int main(int argc,char** argv){try {
    require(argc==3||argc==4,"Provide independent PE input/reference fixtures");const auto input=read(argv[1]),reference=read(argv[2]);
    for(unsigned caseIndex=0;caseIndex<8;++caseIndex) {
        Packet p;std::memcpy(&p,input.data()+caseIndex*sizeof(p),sizeof(p));float source[2][32];std::memcpy(source,p.audio,sizeof(source));
        for(unsigned b=0;b<p.blocks;++b){std::memcpy(p.audio,source,sizeof(source));processStereoEqBlock32(p.audio[0],p.audio[1],p.state);}
        require(std::memcmp(&p,reference.data()+caseIndex*sizeof(p),sizeof(p))==0,"Complete original EQ golden state/audio changed");
    }
    StereoEqParameters parameters;parameters.bypassed=true;StereoEqState s;prepareStereoEq48k(parameters,s);
    float left[32],right[32];for(unsigned i=0;i<32;++i){left[i]=float(i)*.007f;right[i]=float(i)*-.003f;}
    float savedLeft[32],savedRight[32];std::memcpy(savedLeft,left,128);std::memcpy(savedRight,right,128);
    processStereoEqBlock32(left,right,s);
    // The original outer mixer still adds its zero wet path. This can turn
    // negative zero into positive zero; finite dry values remain unchanged.
    for(unsigned i=0;i<32;++i)require(left[i]==savedLeft[i]&&right[i]==savedRight[i],"Prepared outer bypass changed finite dry audio");
    require(s.combo.banks[0].dynamic.cascade.channels[0][9].wet.target==0.f&&s.combo.banks[0].dynamic.cascade.channels[0][10].wet.target==0.f,"HPF/LPF endpoint bypass lost");
    parameters.bypassed=false;parameters.selected=2;parameters.banks[2].bandDecibels[3]=9.f;
    parameters.banks[2].highpass=180.f;parameters.banks[2].lowpass=6000.f;
    for(unsigned b=0;b<180;++b) {
        // Repeated UI snapshots must not restart a selector fade.
        setStereoEqParameters(parameters,s);
        for(unsigned i=0;i<32;++i){left[i]=.01f*std::sin(float(b*32+i)*.1f);right[i]=left[i]*-.5f;}
        processStereoEqBlock32(left,right,s);
        for(unsigned i=0;i<32;++i)require(std::isfinite(left[i])&&std::isfinite(right[i]),"EQ transition produced non-finite output");
    }
    require(s.combo.current==2&&s.combo.fade[2].current==1.f&&s.combo.fade[2].remainingSamples==0.f,"EQ bank transition restarted or did not complete");
    require(s.bypass.current==0&&s.bypass.wet.current==1.f&&s.bypass.dry.current==0.f,"Outer EQ bypass did not finish");
    require(s.combo.banks[2].dynamic.cascade.channels[0][9].wet.target==1.f&&s.combo.banks[2].dynamic.cascade.channels[0][10].wet.target==1.f,"HPF/LPF activation did not reach both filters");
    const std::string report="{\"passed\":true,\"checks\":"+std::to_string(checks)+",\"independent_original_goldens\":8,\"state_and_audio_bit_differences\":0}\n";
    if(argc==4){std::ofstream output(argv[3]);output<<report;if(!output)throw std::runtime_error("Cannot save EQ test report");}
    std::cout<<report;
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
