#include "MidiLearnCase.hpp"
#include "../../../dsp/ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::midi;
using namespace reloaded::midi::learn;
using namespace reloaded::midi::learn::reference;
namespace {
#ifdef MIDI_LEARN_REFERENCE_X86
// These adapters implement explicit observation/storage boundaries. None of
// their generated trampolines are presented as bytes of the Windows artifact.
// All classifiers, pruning, iteration and completion control run unmodified.
struct History {std::uint8_t* begin;std::uint8_t* end;std::uint8_t* capacity;std::uint32_t count,padding;std::int64_t last;};
static_assert(sizeof(History)==40);
struct NativeLearner {
    void* router=nullptr;bool active=false;std::array<std::uint8_t,7>padding{};
    LearnTarget target;History history{};void* unused=nullptr;
    bool stop=true,multiple=true,keep=false;std::array<std::uint8_t,5>padding2{};
};
static_assert(sizeof(NativeLearner)==0x60);
static_assert(offsetof(NativeLearner,history)==0x28);
Output* capture=nullptr;
template<class T>void put(std::uint8_t* base,unsigned offset,const T& value){std::memcpy(base+offset,&value,sizeof value);}
std::uint32_t mask(const std::uint32_t*const* vector){
    std::uint32_t result=0;const auto count=vector[1]-vector[0];
    if(count<0 || count>24)throw std::runtime_error("Bad owned type fixture");
    for(auto p=vector[0];p!=vector[1];++p){if(*p==0)return 0;if(*p>=32)throw std::runtime_error("Type mask exceeded");result|=1u<<*p;}
    return result;
}
RemovalRule& next(){if(!capture || capture->removalCount>=capture->removals.size())throw std::runtime_error("Observation bound exceeded");return capture->removals[capture->removalCount++];}
std::int32_t* __attribute__((ms_abi)) parameterBoundary(const LearnTarget* t,std::int32_t* out){
    const auto k=static_cast<unsigned>(t->kind);*out=k>=1&&k<=5?static_cast<std::int32_t>(t->target):-1;return out;
}
std::uint64_t* __attribute__((ms_abi)) presetBoundary(const LearnTarget* t,std::uint64_t* out){*out=t->kind==TargetKind::preset?t->target:0;return out;}
std::uint32_t* __attribute__((ms_abi)) actionBoundary(const LearnTarget* t,std::uint32_t* out){*out=t->kind==TargetKind::action?static_cast<std::uint32_t>(t->target):0;return out;}
std::uint32_t* __attribute__((ms_abi)) candidateBoundary(void*,std::uint32_t* id,const Route* r){capture->candidate=*r;*id=1;return id;}
std::int64_t __attribute__((ms_abi)) familyRemovalBoundary(void*,const std::uint32_t*const* group,std::uint8_t channel,std::uint8_t key,std::uintptr_t,std::int32_t increment){
    auto& r=next();r.typeMask=mask(group);r.channel=channel;r.number=key;r.increment=increment;return 0;
}
std::int64_t __attribute__((ms_abi)) parameterRemovalBoundary(void*,const std::int32_t* parameter,const std::uint32_t*const* group,std::uintptr_t,std::uintptr_t,float value){
    auto& r=next();r.typeMask=mask(group);r.parameter=*parameter;r.value=value;return 0;
}
std::int64_t __attribute__((ms_abi)) singleRemovalBoundary(void*,const std::int32_t* parameter,std::uint32_t type,std::uint8_t channel,std::uint8_t key,float value,std::int32_t increment){
    auto& r=next();r.typeMask=type?1u<<type:0;r.parameter=*parameter;r.channel=channel;r.number=key;r.value=value;r.increment=increment;return 0;
}
std::int64_t __attribute__((ms_abi)) presetRemovalBoundary(void*,const std::uint64_t* target){auto& r=next();r.kind=RemovalKind::presetKey;r.target=*target;return 0;}
std::int64_t __attribute__((ms_abi)) actionRemovalBoundary(void*,std::uint32_t target){auto& r=next();r.kind=RemovalKind::actionId;r.target=target;return 0;}
void* __attribute__((ms_abi)) moveBoundary(void* dest,const void* src,std::size_t bytes){return std::memmove(dest,src,bytes);}
void __attribute__((ms_abi)) resizeBoundary(History* h,std::size_t size){
    if(size>static_cast<std::size_t>(h->capacity-h->begin))throw std::runtime_error("History capacity exceeded");
    h->end=h->begin+size;
}
void* __attribute__((ms_abi)) insertBoundary(History* h,void* result,std::uint8_t* at,std::size_t size,const std::uint8_t* value){
    if(at<h->begin || at>h->end || size>static_cast<std::size_t>(h->capacity-h->end))throw std::runtime_error("History insert exceeded");
    std::memmove(at+size,at,h->end-at);std::memset(at,*value,size);h->end+=size;
    // The original output iterator is not read by14214d760.
    (void)result;return result;
}
struct Bridge {std::uint64_t at;void* callback;};
void installBoundaries(){
    const Bridge bridges[]{
        {0x1421299e0,reinterpret_cast<void*>(&parameterBoundary)},
        {0x1421298d0,reinterpret_cast<void*>(&presetBoundary)},
        {0x1421297c0,reinterpret_cast<void*>(&actionBoundary)},
        {0x142129da0,reinterpret_cast<void*>(&candidateBoundary)},
        {0x142128bd0,reinterpret_cast<void*>(&familyRemovalBoundary)},
        {0x142128e60,reinterpret_cast<void*>(&parameterRemovalBoundary)},
        {0x142128770,reinterpret_cast<void*>(&singleRemovalBoundary)},
        {0x142128700,reinterpret_cast<void*>(&presetRemovalBoundary)},
        {0x142128630,reinterpret_cast<void*>(&actionRemovalBoundary)},
        {0x141620750,reinterpret_cast<void*>(&moveBoundary)},
        {0x140566440,reinterpret_cast<void*>(&resizeBoundary)},
        {0x1405664c0,reinterpret_cast<void*>(&insertBoundary)}
    };
    const auto page=std::uintptr_t(sysconf(_SC_PAGESIZE));
    for(const auto& bridge:bridges){
        const auto first=bridge.at&~(page-1);
        if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Cannot prepare adapter page");
        std::array<std::uint8_t,12> jump{{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0}};
        std::memcpy(jump.data()+2,&bridge.callback,8);std::memcpy(reinterpret_cast<void*>(bridge.at),jump.data(),jump.size());
        if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Cannot finalize adapter page");
    }
    static constexpr std::array<std::uint32_t,9> cc{{1,2,3,4,5,6,7,8,9}};
    static constexpr std::array<std::uint32_t,7> note{{10,11,12,13,14,15,16}};
    static constexpr std::array<std::uint32_t,6> pc{{17,18,19,20,21,22}};
    static constexpr std::array<std::uint32_t,3> pairs{{11,4,18}},values{{6,13,19}},increments{{15,8,21}},toggles{{3,10,17}};
    static constexpr std::array<std::uint32_t,2> gates{{5,12}},ccConflicts{{8,7}},noteConflicts{{15,14}},pcConflicts{{21,20}};
    const auto first=std::uintptr_t(0x14624fc80)&~(page-1);
    if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Cannot prepare group fixture");
    const auto set=[](std::uint64_t at,const auto& a){
        const std::array<const std::uint32_t*,3> v{{a.data(),a.data()+a.size(),a.data()+a.size()}};
        std::memcpy(reinterpret_cast<void*>(at),v.data(),sizeof v);
    };
    set(0x14624fc80,cc);set(0x14624fcc8,note);set(0x14624fd88,pc);set(0x14624fcb0,pairs);
    set(0x14624fd70,values);set(0x14624fd28,increments);set(0x14624fdb8,toggles);set(0x14624fd10,gates);
    set(0x14624fdd0,ccConflicts);set(0x14624fd58,noteConflicts);set(0x14624fc98,pcConflicts);
    if(mprotect(reinterpret_cast<void*>(first),page,PROT_READ))throw std::runtime_error("Cannot finalize group fixture");
}

struct OriginalState {
    alignas(16)std::array<std::uint8_t,0x48> router{};
    std::array<std::uint8_t,128> storage{};NativeLearner learner;
    explicit OriginalState(const Case& c){
        learner.router=router.data();learner.active=(c.flags&1)!=0;learner.target=c.target;
        learner.stop=(c.flags&2)!=0;learner.multiple=(c.flags&4)!=0;learner.keep=(c.flags&8)!=0;
        learner.history={storage.data(),storage.data(),storage.data()+storage.size(),0,0,std::numeric_limits<std::int64_t>::min()};
        put(router.data(),0x18,&learner);put(router.data(),0x30,c.unitsPerSecond);router[0x40]=c.threshold;
        // Route storage is deliberately outside this oracle. Cleanups/addition
        // are observation adapters; there are no listeners or live model data.
    }
    Output step(const Step& step,const Case& c){
        Output out;capture=&out;
        if(step.operation==2 || step.operation==3){
            using Set=bool(__attribute__((ms_abi))*)(NativeLearner*,bool);
            reinterpret_cast<Set>(0x14214da70)(&learner,step.operation==3);
        }else if(step.operation==4){
            auto target=learner.target;target.kind=static_cast<TargetKind>(step.bytes[0]);std::memcpy(&target.value,&step.byteCount,4);
            using Set=bool(__attribute__((ms_abi))*)(NativeLearner*,const LearnTarget*);
            reinterpret_cast<Set>(0x14214d9c0)(&learner,&target);
        }else if(step.operation==5){
            using Set=bool(__attribute__((ms_abi))*)(NativeLearner*,const LearnTarget*);
            using Active=bool(__attribute__((ms_abi))*)(NativeLearner*,bool);
            reinterpret_cast<Set>(0x14214d9c0)(&learner,&c.target);
            reinterpret_cast<Active>(0x14214da70)(&learner,true);
        }
        else{
            put(router.data(),0x28,step.timestamp);
            const auto f=step.bytes[0]&0xf0;
            if(step.operation!=1 && f!=0x80 && f!=0x90 && f!=0xb0 && f!=0xc0){}
            else{
                using Process=bool(__attribute__((ms_abi))*)(NativeLearner*,const std::uint8_t*,std::uint32_t);
                out.complete=reinterpret_cast<Process>(0x14214d760)(&learner,step.operation==1?nullptr:step.bytes.data(),step.byteCount);
            }
        }
        out.active=learner.active;out.lastTimestamp=learner.history.last;out.historyCount=learner.history.count;
        if(out.historyCount>5)throw std::runtime_error("Original logical history bound exceeded");
        auto* at=learner.history.begin;
        for(unsigned i=0;i<out.historyCount;++i){
            auto& message=out.history[i];if(at+9>learner.history.end)throw std::runtime_error("Original history truncated");
            std::memcpy(&message.timestamp,at,8);message.size=at[8];at+=9;
            if(message.size>3 || at+message.size>learner.history.end)throw std::runtime_error("Original history size refused");
            std::memcpy(message.bytes.data(),at,message.size);at+=message.size;
        }
        if(at!=learner.history.end)throw std::runtime_error("Original history trailing bytes");
        return out;
    }
};
#endif
}

int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: MidiLearnReference PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);if(input.size()%sizeof(Case))throw std::runtime_error("Bad corpus size");
#ifdef MIDI_LEARN_REFERENCE_X86
    static constexpr reloaded::oracle::Region regions[]{
        {0x145cdffd0,8,false},{0x145cdfba0,4,false},{0x145ce062c,4,false},
        {0x14624fc80,0x168,false,true},
        {0x1405acfb0,249,true},{0x1405ad0b0,38,true},{0x1405ad0e0,129,true},
        {0x1405ad170,295,true},{0x1405ad2a0,163,true},
        {0x142129ce0,81,true},{0x14214bd40,429,true},
        {0x14214c000,1349,true},{0x14214c550,2319,true},{0x14214ce70,2247,true},
        {0x14214d760,596,true},{0x14214d9c0,159,true},{0x14214da70,96,true}
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
    std::vector<std::vector<std::uint8_t>> saved;
    for(const auto& r:regions)if(r.code)saved.emplace_back(reinterpret_cast<const std::uint8_t*>(r.address),reinterpret_cast<const std::uint8_t*>(r.address)+r.count);
    installBoundaries();unsigned check=0;
    for(const auto& r:regions)if(r.code)if(std::memcmp(reinterpret_cast<const void*>(r.address),saved[check++].data(),r.count))throw std::runtime_error("Original instruction bytes changed");
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t at=0;at<input.size();at+=sizeof(Case)){
        Case packet;std::memcpy(&packet,input.data()+at,sizeof packet);if(packet.stepCount>maximumSteps)throw std::runtime_error("Sequence too long");
#ifdef MIDI_LEARN_REFERENCE_X86
        OriginalState state(packet);
#else
        LearnState state;resetMidiLearn(state,options(packet));state.target=packet.target;state.active=(packet.flags&1)!=0;
#endif
        for(unsigned i=0;i<packet.stepCount;++i){const auto& step=packet.steps[i];
            if(step.operation<2 && step.byteCount>8)throw std::runtime_error("Packet bound exceeded");
            // Source checks the third byte of NoteOn before validating its
            // logical message size. Corpus short packets use allocated zeros.
            if(step.byteCount==2 && (step.bytes[0]&0xf0)==0x90 && step.bytes[2]!=0)throw std::runtime_error("Short NoteOn padding refused");
#ifdef MIDI_LEARN_REFERENCE_X86
            const auto out=state.step(step,packet);
#else
            const auto out=portableStep(step,packet,state);
#endif
            output.write(reinterpret_cast<const char*>(&out),sizeof out);
        }
    }
    if(!output)throw std::runtime_error("Output failed");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
