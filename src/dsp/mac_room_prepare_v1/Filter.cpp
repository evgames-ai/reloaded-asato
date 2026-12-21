#include "Filter.hpp"
#include <math.h>

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
namespace a=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
float fms(float x,float y,float z) noexcept {return std::fma(-x,y,z);}
float fnms(float x,float y,float z) noexcept {return std::fma(x,y,-z);}
bool finite5(const std::array<float,5>& c) noexcept {
    for(float v:c)if(!a::finite(v))return false;
    return true;
}
bool storage(const FilterSection& state,const FilterDispatch& table,const FilterMath& math) noexcept {
    a::AddressSpan s,t,m;
    return a::addressSpan(&state,sizeof(state),s)&&a::addressSpan(&table,sizeof(table),t)
        &&a::addressSpan(&math,sizeof(math),m)&&!a::overlap(s,t)&&!a::overlap(s,m)&&!a::overlap(t,m);
}
bool tangent(const FilterSection& s,const FilterMath& math,float& t) noexcept {
    if(!math.tangent||!a::finite(s.sampleRate)||s.sampleRate==0.f)return false;
    const float angle=a::div(a::mul(s.frequency,a::fromBits(0x40490fdbu)),s.sampleRate);
    return a::finite(angle)&&math.tangent(math.context,angle,t)&&a::finite(t);
}
bool paired(const FilterSection& s,const FilterMath& math,float frequency,float& p0,float& p1) noexcept {
    if(!math.paired||!a::finite(s.sampleRate)||s.sampleRate==0.f)return false;
    const float angle=a::div(a::mul(frequency,a::fromBits(0x40c90fdbu)),s.sampleRate);
    return a::finite(angle)&&math.paired(math.context,angle,p0,p1)&&a::finite(p0)&&a::finite(p1);
}
}
FilterResult calculateSection(FilterSection& s,std::uint32_t mode,float frequency,
                              float quality,float amplitude,float postScale,
                              const FilterDispatch& table,const FilterMath& math) noexcept {
    if(!storage(s,table,math)||!a::finite(frequency)||!a::finite(quality)
       ||!a::finite(amplitude)||!a::finite(postScale))return FilterResult::unsupported;
    s.mode=mode;s.frequency=frequency;s.quality=quality;s.amplitude=amplitude;s.postScale=postScale;
    if(mode>9)return FilterResult::parametersOnly;
    const std::uint32_t target=0x169e278u+4u*table.bytes[mode];
    std::array<float,5> c{};
    float t=0.f,r=0.f,h=0.f,p0=0.f,p1=0.f;
    switch(target) {
    case 0x169e278u: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        r=a::div(1.f,a::add(t,1.f));const float v=a::mul(r,t);
        c={v,v,0.f,fnms(t,r,r),0.f};break;
    }
    case 0x169e2acu: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        const float u=a::div(1.f,t),u2=a::mul(u,u),v=a::div(u,s.quality);
        r=a::div(1.f,std::fma(u,u,a::add(v,1.f)));const float twoR=a::add(r,r);
        c={r,twoR,r,fms(u2,twoR,twoR),a::mul(r,std::fma(u,u,a::sub(1.f,v)))};break;
    }
    case 0x169e2fcu: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        r=a::div(1.f,a::add(t,1.f));c={r,-r,0.f,fnms(t,r,r),0.f};break;
    }
    case 0x169e33cu: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        const float t2=a::mul(t,t),v=a::div(t,s.quality);
        r=a::div(1.f,std::fma(t,t,a::add(v,1.f)));
        c={r,a::mul(r,-2.f),r,a::mul(std::fma(t2,2.f,-2.f),r),
           a::mul(r,std::fma(t,t,a::sub(1.f,v)))};break;
    }
    case 0x169e39cu: {
        h=std::sqrt(std::fmax(s.amplitude,a::fromBits(0x322bcc77u)));
        if(!a::finite(h)||!paired(s,math,s.frequency,p0,p1))return FilterResult::unsupported;
        const float alpha=a::div(p0,a::add(s.quality,s.quality)),m=a::mul(p1,-2.f);
        const float beta=a::mul(alpha,h),gamma=a::div(alpha,h);r=a::div(1.f,a::add(gamma,1.f));
        c={std::fma(beta,r,r),a::mul(m,r),fms(beta,r,r),a::mul(m,r),fms(gamma,r,r)};break;
    }
    case 0x169e40cu: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        h=std::sqrt(s.amplitude);r=a::div(1.f,a::add(t,h));
        const float b=std::fma(t,s.amplitude,h),v=fnms(t,s.amplitude,h),z=a::sub(t,h);
        c={a::mul(b,r),a::mul(v,r),0.f,a::mul(r,z),0.f};break;
    }
    case 0x169e45cu: {
        h=std::fmax(std::sqrt(s.amplitude),0.f);
        const float hm=a::add(h,-1.f),hp=a::add(h,1.f);
        if(!a::finite(h)||!paired(s,math,std::fmax(s.frequency,2.f),p0,p1))return FilterResult::unsupported;
        const float alpha=a::div(a::mul(std::sqrt(h),p0),s.quality);
        const float d=std::fma(hm,p1,hp),n=fms(hm,p1,hp),m=fms(hp,p1,hm);
        r=a::div(1.f,a::add(d,alpha));const float rh=a::mul(r,h);
        c={a::mul(rh,a::add(n,alpha)),a::mul(rh,a::add(m,m)),a::mul(rh,a::sub(n,alpha)),
           a::mul(a::mul(std::fma(hp,p1,hm),-2.f),r),a::mul(r,a::sub(d,alpha))};break;
    }
    case 0x169e4f4u: {
        if(!tangent(s,math,t))return FilterResult::unsupported;
        h=std::sqrt(s.amplitude);const float p=a::mul(t,h);
        r=a::div(1.f,std::fma(t,h,1.f));
        c={a::mul(r,std::fma(t,h,s.amplitude)),a::mul(r,fnms(t,h,s.amplitude)),0.f,fnms(p,r,r),0.f};break;
    }
    case 0x169e54cu:c={1.f,0.f,0.f,0.f,0.f};break;
    case 0x169e560u: {
        h=std::fmax(std::sqrt(s.amplitude),0.f);
        const float hm=a::add(h,-1.f),hp=a::add(h,1.f);
        if(!a::finite(h)||!paired(s,math,std::fmax(s.frequency,2.f),p0,p1))return FilterResult::unsupported;
        const float alpha=a::div(a::mul(std::sqrt(h),p0),s.quality);
        const float n=fms(hm,p1,hp),d=std::fma(hm,p1,hp),m=fms(hp,p1,hm);
        r=a::div(1.f,a::add(n,alpha));const float rh=a::mul(r,h);
        c={a::mul(rh,a::add(d,alpha)),a::mul(rh,a::mul(-2.f,std::fma(hp,p1,hm))),
           a::mul(rh,a::sub(d,alpha)),a::mul(m,a::add(r,r)),a::mul(r,a::sub(n,alpha))};break;
    }
    default:return FilterResult::unsupported;
    }
    if(!finite5(c))return FilterResult::unsupported;
    s.coefficients=c;return FilterResult::updated;
}
bool systemTangent(void*,float angle,float& value) noexcept {
    if(!a::finite(angle))return false;
    const float result=::tanf(angle);
    if(!a::finite(result))return false;
    value=result;return true;
}
bool systemPaired(void*,float angle,float& sine,float& cosine) noexcept {
    if(!a::finite(angle))return false;
    float s,c;::__sincosf(angle,&s,&c);
    if(!a::finite(s)||!a::finite(c))return false;
    sine=s;cosine=c;return true;
}
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
