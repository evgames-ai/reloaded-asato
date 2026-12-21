#include "RecoveredMidiParameters.hpp"
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>

namespace {
std::atomic<bool> watching {false};
std::atomic<unsigned> allocations {0},deallocations {0};
}
void* operator new (std::size_t size)
{
    if(watching.load(std::memory_order_relaxed)) ++allocations;
    if(auto* memory=std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size) {return ::operator new(size);}
void operator delete (void* memory) noexcept
{
    if(watching.load(std::memory_order_relaxed)) ++deallocations;
    std::free(memory);
}
void operator delete[] (void* memory) noexcept {::operator delete(memory);}
void operator delete (void* memory,std::size_t) noexcept {::operator delete(memory);}
void operator delete[] (void* memory,std::size_t) noexcept {::operator delete(memory);}

int main()
{
    using namespace reloaded::midi::parameters;
    unsigned checks=0;
    const auto check=[&](bool passed,const char* label)
    {
        ++checks;
        if(!passed) {std::cerr<<"FAILED: "<<label<<'\n';std::exit(1);}
    };
    ParameterMapping knob {ParameterKind::continuous,0,10,0,1,0};
    ParameterMapping tempo {ParameterKind::continuous,40,240,.1f,1,0};
    ParameterMapping mic {ParameterKind::continuous,-40,6,0,4.9595f,0};
    ParameterMapping pitch {ParameterKind::integer,-12,12,0,1,0};
    ParameterMapping button {ParameterKind::boolean};
    ParameterMapping three {ParameterKind::enumeration,0,1,0,1,3};
    ParameterMapping two {ParameterKind::enumeration,0,1,0,1,2};
    ParameterMapping snapped {ParameterKind::continuous,0,1,.25f,1,0};
    float value=123.0f;
    check(applyNormalized(button,63.0f/127.0f,value)&&value==0,"CC63 bool false");
    check(applyNormalized(button,64.0f/127.0f,value)&&value==1,"CC64 bool true");
    check(applyNormalized(button,.5f,value)&&value==1,"inclusive boolean threshold");
    check(applyToggle(button,value,value)&&value==0,"toggle permits aliased output");
    check(applyIncrement(button,0,127,value)&&value==1,"boolean increment saturates");
    check(applyIncrement(button,1,-127,value)&&value==0,"boolean decrement saturates");
    check(applyNormalized(pitch,.0625f,value)&&value== -11,"negative integer ties away from zero");
    check(applyNormalized(pitch,.9375f,value)&&value==11,"positive integer ties away from zero");
    check(applyNormalized(pitch,2,value)&&value==12,"integer upper clamp");
    check(applyIncrement(pitch,-12,-1,value)&&value== -12,"integer lower clamp");
    check(applyNormalized(three,.25f,value)&&value==1,"enum half index rounds up");
    check(applyIncrement(three,2,127,value)&&value==2,"enum increment saturates");
    value=321;
    check(!applyToggle(three,1,value)&&value==321,"nonbinary enum has no toggle callback");
    check(applyToggle(two,0,value)&&value==1,"two choice enum toggle");
    check(applyNormalized(knob,.5f,value)&&value==5,"continuous midpoint");
    check(applyIncrement(knob,5,1,value)&&std::fabs(value-5.1f)<1e-6f,"knob increment is one normalized percent");
    check(applyIncrement(knob,5,-127,value)&&value==0,"knob lower saturation");
    check(applyNormalized(snapped,.125f,value)&&value==.25f,"model step half point rounds toward higher step");
    check(applyNormalized(tempo,1.0f/3.0f,value)&&std::fabs(value-106.7f)<2e-5f,"tempo model snaps to a tenth");
    check(applyIncrement(tempo,123.456f,0,value)&&std::fabs(value-123.5f)<2e-5f,"zero increment still legalizes current value");
    const float micMiddle=fromNormalized(mic,.5f);
    check(micMiddle> -1 && micMiddle<1,"cab microphone midpoint uses original skew");
    check(std::fabs(toNormalized(mic,micMiddle)-.5f)<1e-6f,"original forward/inverse skew agree");
    check(toNormalized(button,.25f)==.25f,"raw bool normalizer remains identity");
    ParameterMapping tiny {ParameterKind::continuous,0,1,0,.2f,0};
    check(fromNormalized(tiny,std::numeric_limits<float>::denorm_min())==0,"inverse underflow has zero arithmetic result");
    check(toNormalized(tiny,std::numeric_limits<float>::denorm_min())>0,"forward pow retains representable tiny base");
    tiny.skew=4.9595f;
    check(toNormalized(tiny,std::numeric_limits<float>::denorm_min())==0,"forward underflow has zero arithmetic result");
    check(fromNormalized(tiny,std::numeric_limits<float>::denorm_min())>0,"inverse tiny normalization uses recovered log and exp");
    value=321;
    check(!applyNormalized(knob,std::numeric_limits<float>::quiet_NaN(),value)&&value==321,"NaN rejected without mutation");
    check(!applyIncrement(knob,std::numeric_limits<float>::infinity(),1,value)&&value==321,"nonfinite current rejected");
    check(!applyToggle(knob,5,value)&&value==321,"continuous has no toggle callback");
    auto invalid=knob;invalid.minimum=invalid.maximum;
    check(!applyNormalized(invalid,.5f,value)&&value==321,"invalid range rejected");
    invalid=knob;invalid.skew=0;
    check(!applyNormalized(invalid,.5f,value)&&value==321,"invalid skew rejected");
    invalid=three;invalid.enumCount=0;
    check(!applyNormalized(invalid,.5f,value)&&value==321,"empty enum rejected");
    const auto snapshots=mic;
    float checksum=0;
    watching=true;
    constexpr unsigned iterations=262144;
    for(unsigned i=0;i<iterations;++i)
    {
        applyNormalized(mic,float(i%128)/127.0f,value);
        applyIncrement(mic,value,int(i%5)-2,value);
        checksum+=toNormalized(mic,value);
    }
    watching=false;
    check(allocations==0&&deallocations==0,"no heap operations in runtime mapping");
    check(mic.kind==snapshots.kind&&mic.minimum==snapshots.minimum&&mic.maximum==snapshots.maximum
        &&mic.step==snapshots.step&&mic.skew==snapshots.skew&&mic.enumCount==snapshots.enumCount,"POD metadata unchanged");
    check(std::isfinite(checksum)&&checksum>0,"runtime loop processed all inputs");
    std::cout<<"{\"passed\":true,\"checks\":"<<checks<<",\"iterations\":"<<iterations
        <<",\"new_calls\":"<<allocations<<",\"delete_calls\":"<<deallocations<<"}\n";
}
