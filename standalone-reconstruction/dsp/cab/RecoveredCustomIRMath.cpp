#include "RecoveredCustomIRMath.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
namespace reloaded::dsp::cab::math {
namespace {
#include "CustomMathTables.inc"
std::uint64_t bits(double x) noexcept {std::uint64_t v;std::memcpy(&v,&x,8);return v;}
double value(std::uint64_t x) noexcept {double v;std::memcpy(&v,&x,8);return v;}
struct Reduced {double main,tail;unsigned quadrant;};
Reduced reduce(double absolute) noexcept {
    const unsigned q=unsigned(absolute*0.6366197723675814+.5);
    const double turns=q,first=absolute-turns*1.5707963267341256;
    double tail=turns*6.077100506506192e-11;
    double main=first-tail,rest=first;
    if(std::int64_t((bits(absolute)>>52)-(bits(std::fabs(main))>>52))>15){
        rest=first-turns*6.077100506303966e-11;
        tail=turns*2.0222662487959506e-21-((first-rest)-turns*6.077100506303966e-11);
        main=rest-tail;
    }
    tail=(rest-main)-tail;return{main,tail,q};
}
double sinePolynomial(double z) noexcept {
    const double cube=(z*z)*z;
    const double high=((z*1.5918144304485914e-10-2.5051132068021698e-08)*z+2.7557316103728802e-06)*cube;
    const double low=(z*-.00019841269836761127+.00833333333333095)*z-.16666666666666666;
    return high+low;
}
double sineReduced(double main,double tail) noexcept {
    const double z=main*main;
    return tail+(main*z*sinePolynomial(z)-z*.5*tail)+main;
}
double cosineReduced(double main,double tail) noexcept {
    const double z=main*main,halfMinus=z*.5-1.;
    const double cube=(z*z)*z,square=z*z;
    const double high=((z*-1.138263981623609e-11+2.0876146382372144e-09)*z-2.755731727234489e-07)*cube;
    const double low=(z*2.4801587298767044e-05-.0013888888888887398)*z+.041666666666666664;
    return ((low+high)*square+(((halfMinus+1.)-z*.5)-tail*main))-halfMinus;
}
}
double irLog(double x) noexcept {
    // Source14164dd40 dispatch0, positive normal domain. Exceptional fallback
    // is outside the recovered IR preparation boundary and carries no parity.
    if(!std::isfinite(x)||x<=0.||x<0x1p-1022)return std::log(x);
    const auto word=bits(x);const double exponent=double(int((word>>52)-1023));
    const auto fraction=word&0x000fffffffffffffull;
    if(std::fabs(x-1.)<.0625){
        const double delta=x-1.,ratio=delta/(delta+2.),twice=ratio+ratio;
        const double z=twice*twice,cube=z*twice;
        return delta+(((z*.012500000003771751+.08333333333333179)*cube
             +(z*.0004348877777076146+.0022321399879194482)*((cube*cube)*twice))-delta*ratio);
    }
    const auto rounded=(word&0x000ff00000000000ull)+(word&0x0000080000000000ull)*2;
    const auto index=rounded>>44;
    const double r=(value(rounded|0x3fe0000000000000ull)-value(fraction|0x3fe0000000000000ull))*irLogReciprocal[index];
    const double square=r*r;
    const double polynomial=((r*.3333333333333333+.5)*square+r)
         +((r*.16666666666666666+.2)*r+.25)*(square*square);
    const double low=irLogLow[index]+(exponent*5.7699990475432854e-08-polynomial);
    return (irLogHigh[index]+exponent*.6931471228599548)+low;
}
double irExp(double x) noexcept {
    if(!std::isfinite(x)||x< -100.||x>100.)return std::exp(x);
    if((bits(std::fabs(x)))<0x3e50000000000001ull)return x+1.;
    const int n=int(x*92.33248261689366);const unsigned index=unsigned(n)&63;
    const double r=double(n)*-2.5728046223276688e-14+(x+double(n)*-.010830424696223417);
    const double square=r*r;
    const double result=((r*.16666666666666666+.5)*square+r
        +((r*.001388888888888889+.008333333333333333)*r+.041666666666666664)*(square*square))
        *irExpCombined[index]+irExpLow[index]+irExpHigh[index];
    return value(bits(result)+(std::uint64_t(std::int64_t(n>>6))<<52));
}
double irSin(double x) noexcept {
    const double absolute=std::fabs(x);const auto word=bits(absolute);
    if(!std::isfinite(x)||absolute>=500000.)return std::sin(x);
    if(word<0x3fe921fb54442d18ull){
        if(word<=0x3e40000000000000ull)return x;
        const double z=x*x;return x+x*z*sinePolynomial(z);
    }
    const auto r=reduce(absolute);
    double result=r.quadrant&1?cosineReduced(r.main,r.tail):sineReduced(r.main,r.tail);
    if(((r.quadrant>>1)^unsigned(bits(x)>>63))&1)result=0.-result;
    return result;
}
double irCos(double x) noexcept {
    const double absolute=std::fabs(x);const auto word=bits(absolute);
    if(!std::isfinite(x)||absolute>=500000.)return std::cos(x);
    if(word>=0x3fe921fb54442d18ull){
        const auto r=reduce(absolute);
        double result=r.quadrant&1?sineReduced(r.main,r.tail):cosineReduced(r.main,r.tail);
        if((r.quadrant+1)&2)result=0.-result;
        return result;
    }
    if(word>0x3f1fffffffffffffull){
        const double z=x*x,square=z*z,base=z*-.5+1.;
        const double fourth=square*square;
        const double low=(z*-.0013888888888887398+.041666666666666664)*square;
        const double middle=(z*-2.755731727234489e-07+2.4801587298767044e-05)*fourth;
        const double high=(square*fourth)*(z*-1.138263981623609e-11+2.0876146382372144e-09);
        return (((1.-base)+z*-.5)+((low+middle)+high))+base;
    }
    if(word<0x3e40000000000000ull)return 1.;
    return 1.-x*x*.5;
}
double irHypot(double a,double b) noexcept {
    const double x=std::fabs(a),y=std::fabs(b);
    if(!std::isfinite(x)||!std::isfinite(y)||x>=0x1p+500||y>=0x1p+500
       ||(x!=0.&&x<0x1p-500)||(y!=0.&&y<0x1p-500))return std::hypot(a,b);
    if(x==0.)return y;if(y==0.)return x;
    const auto exponentDifference=unsigned(bits(x)>>52)-unsigned(bits(y)>>52);
    if(exponentDifference+54u>108u)return x+y;
    return std::sqrt(x*x+y*y);
}
} // namespace reloaded::dsp::cab::math
