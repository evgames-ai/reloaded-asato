// Test-only bridge. The production build links RecoveredCustomIRMath.cpp and
// RecoveredEqLeaf.cpp instead. No original allocator/file/OS code is called.
#ifndef CAB_REFERENCE_X86
#error This bridge is restricted to the reviewed x86 oracle.
#endif
#include "RecoveredCustomIRPreparation.hpp"
#include "RecoveredCustomIRMath.hpp"
#include "../RecoveredFilterMath.hpp"
#include <cmath>
#include <stdexcept>
namespace reloaded::dsp::cab::math {
using Unary=double(__attribute__((ms_abi)) *)(double);
static double unary(double x,std::uintptr_t address){return reinterpret_cast<Unary>(address)(x);}
double irLog(double x)noexcept{return unary(x,0x14164dd40);}
double irExp(double x)noexcept{return unary(x,0x142193590);}
double irSin(double x)noexcept{return unary(x,0x1421945c0);}
double irCos(double x)noexcept{return unary(x,0x142192b10);}
double irHypot(double a,double b)noexcept{
    using F=double(__attribute__((ms_abi)) *)(double,double);
    return reinterpret_cast<F>(0x141641988)(a,b);
}
}
namespace reloaded::dsp::cab::detail {
static void transform(IRComplex* data,unsigned length,std::uintptr_t address)noexcept{
    const void* vector[]{data,data+length,data+length};using F=void(__attribute__((ms_abi)) *)(const void*);
    reinterpret_cast<F>(address)(vector);
}
void customIRRadix2(IRComplex* data,unsigned length)noexcept{transform(data,length,0x1405589b0);}
void customIRInverseRadix2(IRComplex* data,unsigned length)noexcept{transform(data,length,0x140558c40);}
}
namespace reloaded::dsp {
float crtFilterCos(float x)noexcept{using F=float(__attribute__((ms_abi)) *)(float);return reinterpret_cast<F>(0x142193090)(x);}
}
