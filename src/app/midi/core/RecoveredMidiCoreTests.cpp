#include "MidiCase.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
using namespace reloaded::midi;
using namespace reloaded::midi::reference;
#include "MidiCoreGolden.inc"
namespace {
unsigned checks=0;
bool watch=false;
std::size_t allocations=0,deallocations=0;
bool check(bool value,const char* why){++checks;if(!value)std::cerr<<"FAIL: "<<why<<'\n';return value;}
void* allocate(std::size_t n,std::size_t alignment=0){
    if(watch)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(p&&watch)++deallocations;std::free(p);}
Output run(const Routing* routes,std::size_t count,const std::uint8_t* bytes,std::size_t size,DispatchOptions options={}){
    Output out;const auto result=dispatchMidiMessage(routes,count,bytes,size,options,&collect,&out);
    out.handled=result.handled;out.matchedRoutes=static_cast<std::uint32_t>(result.matchedRoutes);
    return out;
}
Output one(Route route,std::uint8_t status,std::uint8_t data1,std::uint8_t data2,DispatchOptions options={}){
    const Routing row{1,0,route};const std::array<std::uint8_t,3> bytes{{status,data1,data2}};
    return run(&row,1,bytes.data(),status>>4==12?2:3,options);
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){
    bool pass=true;
    for(unsigned record=0;record<22;++record){
        Case packet;Output expected;
        std::memcpy(&packet,midiInputs[record],sizeof packet);std::memcpy(&expected,midiOutputs[record],sizeof expected);
        const auto before=packet;DispatchOptions options;options.ccThreshold=packet.threshold;options.continueAfterHandled=packet.continueAfterHandled;
        auto actual=run(packet.routes.data(),packet.routeCount,packet.nullBytes?nullptr:packet.bytes.data(),packet.byteCount,options);
        actual.mutatedInputs=std::memcmp(&packet,&before,sizeof packet)!=0;
        for(unsigned word=0;word<sizeof(Output)/4;++word)
            pass&=check(std::memcmp(reinterpret_cast<const std::uint8_t*>(&actual)+word*4,reinterpret_cast<const std::uint8_t*>(&expected)+word*4,4)==0,"original dispatcher golden for all22 types");
    }
    Route route;route.type=RouteType::ccRelative;route.data1=21;route.data2=22;route.target=0x8123456789abcdefull;
    for(unsigned value:std::array<unsigned,5>{{0,1,64,127,255}}){
        const auto out=one(route,0xb0,21,std::uint8_t(value));
        pass&=check(out.handled&&out.commandCount==1&&out.commands[0].increment==int(value)-64,"CC relative uses value-64, including zero increment");
        pass&=check(out.commands[0].target==0x89abcdefu,"parameter target retains low32 only");
    }
    route.type=RouteType::ccToggle;
    pass&=check(one(route,0xb0,21,0).handled&&!one(route,0xb0,21,0).commandCount,"low CC is handled without toggling");
    for(unsigned repetition=0;repetition<3;++repetition)
        pass&=check(one(route,0xb0,21,1).commandCount==1,"default threshold1 and repeated messages do not latch edges");
    DispatchOptions threshold;threshold.ccThreshold=64;
    pass&=check(!one(route,0xb0,21,63,threshold).commandCount&&one(route,0xb0,21,64,threshold).commandCount==1,"CC threshold is inclusive");
    route.type=RouteType::ccGate;
    pass&=check(one(route,0xb0,21,0).commands[0].value==0.f&&one(route,0xb0,21,1).commands[0].value==1.f,"CC gate emits both low and high levels");
    for(const auto kind:std::array<RouteType,3>{{RouteType::ccDecInc,RouteType::noteDecInc,RouteType::pcDecInc}}){
        route.type=kind;route.data1=21;route.data2=22;
        const std::uint8_t status=kind==RouteType::ccDecInc?0xb0:(kind==RouteType::noteDecInc?0x90:0xc0);
        pass&=check(one(route,status,21,127).commands[0].increment==-1&&one(route,status,22,127).commands[0].increment==1,"pair primary decreases, secondary increases");
        route.data2=21;
        pass&=check(one(route,status,21,127).commands[0].increment==(kind==RouteType::noteDecInc?1:-1),"alias priority differs for note versus CC/PC");
    }
    route.type=RouteType::noteGate;
    pass&=check(one(route,0x90,21,1).commands[0].value==1.f,"note gate press");
    pass&=check(one(route,0x90,21,0).handled&&one(route,0x90,21,0).commands[0].value==0.f,"NoteOn velocity0 is gate release");
    pass&=check(one(route,0x80,21,127).handled&&one(route,0x80,21,127).commands[0].value==0.f,"NoteOff velocity is ignored for gate release");
    route.type=RouteType::noteToggle;
    pass&=check(!one(route,0x80,21,127).handled&&!one(route,0x90,21,0).handled,"other note routes do not consume release");
    route.type=RouteType::pcPreset;route.target=0x8123456789abcdefull;
    pass&=check(one(route,0xc0,21,0).commands[0].target==route.target,"preset target retains all64 bits");
    route.type=RouteType::ccPresetIncrement;route.increment=-2147483647;
    pass&=check(one(route,0xb0,21,127).commands[0].increment==route.increment,"preset increment is the stored signed integer");
    route.type=RouteType::ccValue;route.value=.25f;route.target=10;
    Routing rows[2]{{1,0,route},{2,0,route}};rows[1].route.value=.75f;rows[1].route.target=11;
    const std::array<std::uint8_t,3> cc{{0xb0,21,127}};
    auto out=run(rows,2,cc.data(),3);
    pass&=check(out.commandCount==2&&out.commands[0].target==11&&out.commands[1].target==10,"last routing is dispatched first; continuation defaults true");
    DispatchOptions first;first.continueAfterHandled=false;
    out=run(rows,2,cc.data(),3,first);
    pass&=check(out.commandCount==1&&out.matchedRoutes==1&&out.commands[0].target==11,"single-match mode stops after the last matching routing");
    rows[1].route.type=RouteType::ccToggle;const std::array<std::uint8_t,3> low{{0xb0,21,0}};
    out=run(rows,2,low.data(),3,first);
    pass&=check(out.handled&&out.matchedRoutes==1&&!out.commandCount,"handled-without-command still stops dispatch");
    rows[1].route.enabled=0;rows[0].route.channel=15;
    pass&=check(!run(rows,2,cc.data(),3).handled,"disabled rows and mismatched channels are skipped");
    const std::array<std::uint8_t,3> channel15{{0xbf,21,127}};
    pass&=check(run(rows,2,channel15.data(),3).handled,"channel15 matches exactly");
    rows[0].route.channel=255;
    pass&=check(!run(rows,2,channel15.data(),3).handled,"channel255 is not an omni channel");
    rows[0].route.channel=0;
    for(unsigned length=0;length<3;++length)pass&=check(!run(rows,1,cc.data(),length).handled,"truncated CC packets are unhandled");
    pass&=check(!run(rows,1,nullptr,3).handled&&!run(nullptr,1,cc.data(),3).handled,"null pointers are bounded");
    const std::array<std::uint8_t,3> bend{{0xe0,21,127}};
    pass&=check(!run(rows,1,bend.data(),3).handled,"pitch bend is outside the22-type router");
    DispatchOptions learned;learned.learnedMessage=true;
    out=run(rows,2,cc.data(),3,learned);
    pass&=check(out.handled&&!out.commandCount&&!out.matchedRoutes,"successful external learning consumes before route dispatch");
    watch=true;
    for(unsigned iteration=0;iteration<8192;++iteration){
        DispatchOptions options;options.ccThreshold=std::uint8_t(iteration);options.continueAfterHandled=(iteration&1)!=0;
        const auto result=run(rows,2,cc.data(),3,options);(void)result;
    }
    watch=false;
    pass&=check(allocations==0&&deallocations==0,"dispatch allocates/deletes zero C++ objects");
    std::cout<<"RecoveredMidiCore: "<<checks<<" checks, RTnew="<<allocations<<", RTdelete="<<deallocations<<' '<<(pass?"PASS":"FAIL")<<'\n';return pass?0:1;
}
