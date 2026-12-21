#include "RecoveredCustomIRPreparation.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace reloaded::dsp::cab;
static void require(bool v,const char* text){if(!v)throw std::runtime_error(text);}
int main(){try{
    using detail::IRComplex;double maximumDftError=0.,maximumRoundtripError=0.;unsigned dftBins=0;
    for(unsigned n:{3u,5u,7u,17u,31u}){
        std::vector<IRComplex> input(n);for(unsigned i=0;i<n;++i)input[i]={std::sin(i*.31)*.1,std::cos(i*.17)*.07};
        auto transformed=input;detail::customIRTransform(transformed);
        for(unsigned k=0;k<n;++k){IRComplex expected{};
            for(unsigned i=0;i<n;++i){const double phase=(-2.*3.141592653589793*double(i)*double(k))/n;
                expected.real+=input[i].real*std::cos(phase)-input[i].imaginary*std::sin(phase);
                expected.imaginary+=input[i].real*std::sin(phase)+input[i].imaginary*std::cos(phase);}
            const double error=std::max(std::fabs(expected.real-transformed[k].real),std::fabs(expected.imaginary-transformed[k].imaginary));
            maximumDftError=std::max(maximumDftError,error);require(error<2.e-11,"Bluestein differs from independent DFT");++dftBins;
        }
        detail::customIRTransform(transformed,true);
        for(unsigned i=0;i<n;++i){const double error=std::max(std::fabs(input[i].real-transformed[i].real),std::fabs(input[i].imaginary-transformed[i].imaginary));
            maximumRoundtripError=std::max(maximumRoundtripError,error);require(error<2.e-11,"Arbitrary FFT roundtrip failed");}
    }
    for(auto sizes:{std::pair<unsigned,unsigned>{63,127},{127,63},{1024,1536},{1536,1024}}){
        std::vector<float> constant(sizes.first,.25f);detail::customIRResample(constant,sizes.second);
        require(constant.size()==sizes.second,"Resample length incorrect");
        for(float v:constant)require(std::fabs(v-.25f)<2.e-6f,"Spectral resample changed DC level");
    }
    std::vector<float> input(1024);for(unsigned i=0;i<1024;++i)input[i]=float(std::sin((2.*3.141592653589793*7.*i)/1024.));
    detail::customIRResample(input,1536);
    for(unsigned i=0;i<1536;++i)require(std::fabs(input[i]-float(std::sin((2.*3.141592653589793*7.*i)/1536.)))<3.e-6f,"Spectral resample changed periodic tone");
    input.assign(256,0.f);input[17]=.7f;input[29]=-.2f;input[90]=.03f;
    std::vector<IRComplex> before(input.size()),after(input.size());for(unsigned i=0;i<input.size();++i)before[i].real=input[i];
    detail::customIRRadix2(before.data(),unsigned(before.size()));detail::customIRMinimumPhase(input);
    for(unsigned i=0;i<input.size();++i)after[i].real=input[i];detail::customIRRadix2(after.data(),unsigned(after.size()));
    double maximumMagnitudeError=0.;
    for(unsigned i=0;i<input.size();++i){const double a=std::hypot(before[i].real,before[i].imaginary),b=std::hypot(after[i].real,after[i].imaginary);
        maximumMagnitudeError=std::max(maximumMagnitudeError,std::fabs(a-b));require(std::fabs(a-b)<2.e-6,"Minimum phase changed source magnitude");}
    require(std::fabs(input[0])>.65f,"Minimum phase retained original17-sample delay");
    std::array<float,1024> prepared{},scaled{};CustomIRPreparationInfo info;
    std::vector<float> delta(1024,0.f);delta[17]=.7f;
    require(prepareCustomImpulse48k(delta.data(),delta.size(),48000.,prepared,&info),"IR prepare failed");
    require(info.usedInputFrames==1024&&info.resampledFrames==1024&&info.minimumPhaseFFTFrames==1024,"IR prepare metadata incorrect");
    require(std::fabs(prepared[0]-.7f)<1.e-6f,"Delayed impulse did not become minimum phase");
    for(unsigned i=1;i<1024;++i)require(std::fabs(prepared[i])<1.e-6f,"Minimum phase impulse has a significant tail");
    delta[17]=1.4f;require(prepareCustomImpulse48k(delta.data(),delta.size(),48000.,scaled),"Scaled IR prepare failed");
    for(unsigned i=0;i<1024;++i)require(std::fabs(scaled[i]-prepared[i]*2.f)<2.e-6f,"IR prepare normalized level unexpectedly");
    std::vector<float> longInput(48001,0.f);longInput[0]=.5f;longInput[48000]=16.f;
    require(prepareCustomImpulse48k(longInput.data(),48000,48000.,prepared),"One-second IR failed");
    require(prepareCustomImpulse48k(longInput.data(),48001,48000.,scaled,&info),"Frame-limited IR failed");
    require(prepared==scaled&&info.usedInputFrames==48000,"IR reader policy consumed beyond48000 frames");
    const auto saved=scaled;const auto oldInfo=info;
    require(!prepareCustomImpulse48k(longInput.data(),1,48000.,scaled,&info),"Unsafe tiny IR accepted");
    require(!prepareCustomImpulse48k(longInput.data(),48000,8000.,scaled,&info),"Unqualified rate accepted");
    longInput[0]=std::numeric_limits<float>::quiet_NaN();require(!prepareCustomImpulse48k(longInput.data(),48000,48000.,scaled,&info),"NaN input accepted");
    require(scaled==saved&&info.usedInputFrames==oldInfo.usedInputFrames&&info.fileSampleRate==oldInfo.fileSampleRate,"Rejected preparation mutated results");
    std::cout<<"{\"status\":\"PASS\",\"independent_dft_bins\":"<<dftBins<<",\"maximum_dft_error\":"<<maximumDftError
             <<",\"maximum_roundtrip_error\":"<<maximumRoundtripError<<",\"maximum_minimum_phase_magnitude_error\":"<<maximumMagnitudeError
             <<",\"tests\":[\"independent DFT\",\"arbitrary FFT roundtrip\",\"DC and periodic resample\",\"minimum-phase magnitude\",\"delay removal\",\"no normalization\",\"48000-frame limit\",\"rejection without mutation\"]}\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
