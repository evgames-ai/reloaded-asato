#include "RecoveredCustomIRPreparation.hpp"
#include "RecoveredCustomIRMath.hpp"
#include "../RecoveredFilterMath.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#if defined(__APPLE__) && defined(__aarch64__)
#include <math.h>
#endif
namespace reloaded::dsp::cab {
namespace {
double signFlip(double x) noexcept {std::uint64_t b;std::memcpy(&b,&x,8);b^=0x8000000000000000ull;std::memcpy(&x,&b,8);return x;}
unsigned powerOfTwo(unsigned n) noexcept {unsigned result=1;while(result<n)result<<=1;return result;}
bool isPowerOfTwo(unsigned n) noexcept {return n&&(n&(n-1))==0;}
detail::IRComplex product(const detail::IRComplex& a,const detail::IRComplex& b) noexcept {
    return{a.real*b.real-a.imaginary*b.imaginary,a.real*b.imaginary+a.imaginary*b.real};
}
void inverseScale(detail::IRComplex* data,unsigned count) noexcept {
    const double divisor=count;
    // Preserve the original complex-division sequence140558c40/559060. The
    // zero products are relevant to signed zero and may not be optimized away.
    const double ratio=0./divisor,denominator=ratio*0.+divisor;
    for(unsigned i=0;i<count;++i){const double re=data[i].real,im=data[i].imaginary;
        data[i].real=(im*ratio+re)/denominator;
        data[i].imaginary=(im-re*ratio)/denominator;
    }
}
}
namespace detail {
#ifndef CUSTOM_IR_USE_EXTERNAL_RADIX2
void customIRRadix2(IRComplex* data,unsigned length) noexcept {
    const double angle=0x1.921fb54442d18p+1/double(length);
    double rootReal=math::irCos(angle),rootImaginary=signFlip(math::irSin(angle));
    unsigned span=length;
    while(span>1){
        const double squaredReal=rootReal*rootReal-rootImaginary*rootImaginary;
        rootImaginary=rootImaginary*rootReal+rootImaginary*rootReal;rootReal=squaredReal;
        const unsigned half=span>>1;double re=1.,im=0.;
        for(unsigned j=0;j<half;++j){
            for(unsigned i=j;i<length;i+=span){auto& a=data[i];auto& b=data[i+half];
                const double differenceReal=a.real-b.real,differenceImaginary=a.imaginary-b.imaginary;
                a.real=a.real+b.real;a.imaginary=b.imaginary+a.imaginary;
                b.imaginary=im*differenceReal+re*differenceImaginary;
                b.real=re*differenceReal-im*differenceImaginary;
            }
            const double productImaginary=rootImaginary*im;
            im=rootImaginary*re+im*squaredReal;re=re*squaredReal-productImaginary;
        }
        span=half;
    }
    unsigned shift=0;for(unsigned n=length;n>1;n>>=1)++shift;
    for(unsigned i=0;i<length;++i){unsigned source=i,reversed=0;
        for(unsigned b=0;b<shift;++b){reversed=(reversed<<1)|(source&1);source>>=1;}
        if(i<reversed)std::swap(data[i],data[reversed]);
    }
}
void customIRInverseRadix2(IRComplex* data,unsigned length) noexcept {
    for(unsigned i=0;i<length;++i)data[i].imaginary=signFlip(data[i].imaginary);
    customIRRadix2(data,length);
    for(unsigned i=0;i<length;++i)data[i].imaginary=signFlip(data[i].imaginary);
    inverseScale(data,length);
}
#endif
void customIRTransform(std::vector<IRComplex>& data,bool inverse){
    const auto count=unsigned(data.size());if(count<=1)return;
    if(inverse){
        for(auto& v:data)v.imaginary=signFlip(v.imaginary);
        customIRTransform(data,false);
        for(auto& v:data)v.imaginary=signFlip(v.imaginary);
        inverseScale(data.data(),count);return;
    }
    if(isPowerOfTwo(count)){customIRRadix2(data.data(),count);return;}
    // Source140559260, Bluestein chirp/convolution. Its pi literal differs by
    // seven double ULPs from the radix2 literal; retain those original bytes.
    const unsigned extended=powerOfTwo(count*2-1);
    std::vector<IRComplex> chirp(count),kernel(extended);
    for(unsigned i=0;i<count;++i){const double index=i;
        const double phase=((index*-0x1.921fb54442d11p+1)*index)/double(count);
        chirp[i]={math::irCos(phase),math::irSin(phase)};data[i]=product(data[i],chirp[i]);
        kernel[i]={chirp[i].real,signFlip(chirp[i].imaginary)};
    }
    data.resize(extended);
    for(unsigned i=1;i<count;++i)kernel[extended-i]=kernel[i];
    customIRRadix2(data.data(),extended);customIRRadix2(kernel.data(),extended);
    for(unsigned i=0;i<extended;++i)data[i]=product(data[i],kernel[i]);
    customIRInverseRadix2(data.data(),extended);
    for(unsigned i=0;i<count;++i)data[i]=product(data[i],chirp[i]);
    data.resize(count);
}
void customIRResample(std::vector<float>& data,unsigned length){
    const auto original=unsigned(data.size());if(original==length)return;
    std::vector<IRComplex> spectrum(original);for(unsigned i=0;i<original;++i)spectrum[i].real=data[i];
    customIRTransform(spectrum);
    const unsigned retained=std::min(original,length),half=retained>>1;
    std::vector<IRComplex> converted(length);
    for(unsigned i=0;i<=half;++i)converted[i]=spectrum[i];
    if((retained&1)==0){const double factor=length<original?2.:.5;
        converted[half].real=factor*converted[half].real;converted[half].imaginary=factor*converted[half].imaginary;}
    const unsigned mirrorStart=(length>>1)-((~length)&1);
    for(unsigned i=1;i<=mirrorStart;++i)converted[length-i]={converted[i].real,signFlip(converted[i].imaginary)};
    customIRTransform(converted,true);data.resize(length);
    const double scale=double(length)/double(original);
    for(unsigned i=0;i<length;++i)data[i]=float(scale*converted[i].real);
}
void customIRMinimumPhase(std::vector<float>& data,CustomIRPreparationProfile profile){
    const unsigned count=unsigned(data.size()),half=count>>1;
    std::vector<IRComplex> spectrum(count);for(unsigned i=0;i<count;++i)spectrum[i].real=data[i];
    customIRRadix2(spectrum.data(),count);
    std::vector<double> logMagnitude(count);
    for(unsigned i=0;i<=half;++i){const double magnitude=math::irHypot(spectrum[i].real,spectrum[i].imaginary);
        logMagnitude[i]=math::irLog(std::max(1.e-9,magnitude));}
    for(unsigned i=1;i<half;++i)logMagnitude[count-i]=logMagnitude[i];
    std::vector<IRComplex> cepstrum(count);for(unsigned i=0;i<count;++i)cepstrum[i].real=logMagnitude[i];
    customIRInverseRadix2(cepstrum.data(),count);
    for(auto& c:cepstrum)c.imaginary=0.;
    for(unsigned i=1;i<half;++i)cepstrum[i].real=cepstrum[i].real*2.;
    for(unsigned i=half+1;i<count;++i)cepstrum[i].real=0.;
    customIRRadix2(cepstrum.data(),count);
    for(unsigned i=0;i<=half;++i) {
        auto& bin=cepstrum[i];
        const double amplitude=math::irExp(bin.real),phase=bin.imaginary;
#if defined(__APPLE__) && defined(__aarch64__)
        if(profile==CustomIRPreparationProfile::macArm64) {
            double sine,cosine;
            ::__sincos(phase,&sine,&cosine);
            bin={cosine*amplitude,sine*amplitude};
            continue;
        }
#else
        (void)profile;
#endif
        bin={math::irCos(phase)*amplitude,math::irSin(phase)*amplitude};
    }
    cepstrum[0].imaginary=0.;cepstrum[half].imaginary=0.;
    for(unsigned i=1;i<half;++i)cepstrum[count-i]={cepstrum[i].real,signFlip(cepstrum[i].imaginary)};
    customIRInverseRadix2(cepstrum.data(),count);
    for(unsigned i=0;i<count;++i)data[i]=float(cepstrum[i].real);
}
}
bool prepareCustomImpulse48k(const float* input,std::size_t frames,double rate,
                             std::array<float,impulseLength>& destination,CustomIRPreparationInfo* info,
                             CustomIRPreparationProfile profile){
#if !defined(__APPLE__) || !defined(__aarch64__)
    if(profile==CustomIRPreparationProfile::macArm64)return false;
#endif
    if(input==nullptr||frames<2||!std::isfinite(rate)||rate<16000.||rate>192000.)return false;
    const auto used=unsigned(std::min<std::size_t>(frames,48000));
    for(unsigned i=0;i<used;++i)if(!std::isfinite(input[i])||std::fabs(input[i])>16.f)return false;
    const float ratio=48000.f/float(rate),scaled=ratio*float(used);
    const unsigned resampled=unsigned(std::round(scaled));if(resampled<2||resampled>144000)return false;
    std::vector<float> samples(input,input+used);detail::customIRResample(samples,resampled);
    const unsigned padded=powerOfTwo(resampled);samples.resize(padded,0.f);
    detail::customIRMinimumPhase(samples,profile);
    std::array<float,1024> result{};const unsigned copied=std::min(1024u,padded);
    std::copy_n(samples.data(),copied,result.data());
    if(padded>=1024)for(unsigned i=0;i<64;++i){const float angle=float(i)*0x1.921fb6p+1f*.0078125f;
        result[960+i]=crtFilterCos(angle)*result[960+i];}
    for(float v:result)if(!std::isfinite(v))return false;
    destination=result;if(info)*info={used,resampled,padded,rate};return true;
}
} // namespace reloaded::dsp::cab
