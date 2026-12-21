#include "RecoveredMacModChorusControl.hpp"
#include "../../NativeSignalPath.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <new>

// Retained NUMERICAL getter results only. These do not admit a full native
// application, lifecycle, clock, GUI timing, sibling meter or audio route.
#include "MacModMeterGoldens.inc"

namespace dsp=reloaded::dsp;
namespace mc=dsp::mod::mac;
using Shape=mc::MacModChorusShape;
namespace {
unsigned checks=0,failures=0,retainedCases=0,fileCases=0;
unsigned allocations=0,deallocations=0;
bool trackHeap=false;
void check(bool pass,const char* why){
    ++checks;
    if(!pass){++failures;std::fprintf(stderr,"FAIL %s\n",why);}
}
template<class To,class From> To bits(From value){
    static_assert(sizeof(To)==sizeof(From));
    To out;std::memcpy(&out,&value,sizeof(out));return out;
}
template<class T> bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
Shape shapeFrom(const std::uint32_t* row){
    return {bits<float>(row[1]),bits<float>(row[2]),bits<float>(row[3]),
            bits<float>(row[4]),bits<float>(row[5]),bits<float>(row[6])};
}
void golden(const std::uint32_t* row){
    const float phase=bits<float>(row[0]);
    const auto phaseBefore=bits<std::uint32_t>(phase);
    const auto shape=shapeFrom(row),shapeBefore=shape;
    float result=bits<float>(0x7fc12345u);
    check(mc::sampleMacModChorusMeter(phase,shape,result),"retained numerical getter input admitted");
    check(bits<std::uint32_t>(result)==row[7],"getter matches independent retained output bits");
    check(bits<std::uint32_t>(phase)==phaseBefore&&same(shape,shapeBefore),"getter preserves phase and shape");

    mc::MacModClockState clock;std::memset(&clock,0xa5,sizeof(clock));
    clock.phase=phase;clock.increment=0.f;
    std::array<float,32> output{};
    check(mc::renderMacModChorusTriangle32(output.data(),clock,shape),"existing renderer accepts the same graph input");
    check(bits<std::uint32_t>(output[0])==row[7]&&same(shape,shapeBefore),
          "renderer first word retains independent arithmetic after factoring");
}
void rejections(){
    const Shape valid{2.f,2.f,.55f,1.f,1.f,0.f};
    const auto reject=[&](float phase,const Shape& shape){
        const auto before=shape;
        const auto phaseBits=bits<std::uint32_t>(phase);
        float result=bits<float>(0x7fc56789u);
        check(!mc::sampleMacModChorusMeter(phase,shape,result),"invalid getter input or derived overflow rejected");
        check(bits<std::uint32_t>(result)==0x7fc56789u&&same(shape,before)
              &&bits<std::uint32_t>(phase)==phaseBits,"rejected getter preserves result/input bits");
    };
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const float inf=std::numeric_limits<float>::infinity();
    for(float phase:{nan,inf,-inf,-.01f,1.01f})reject(phase,valid);
    for(unsigned field=0;field<6;++field)for(float bad:{nan,inf,-inf}){
        auto shape=valid;
        // All six fields are float and the shape has no hidden native word.
        float fields[]{shape.upScale,shape.downScale,shape.split,shape.leftSlope,shape.rightSlope,shape.blend};
        fields[field]=bad;shape={fields[0],fields[1],fields[2],fields[3],fields[4],fields[5]};
        reject(.25f,shape);
    }
    for(float split:{-1.f,0.f,1.f,2.f}){auto shape=valid;shape.split=split;reject(.25f,shape);}
    const float maximum=std::numeric_limits<float>::max();
    reject(.5f,Shape{maximum,2.f,.75f,maximum,1.f,0.f}); // up product
    reject(.5f,Shape{0.f,maximum,.75f,-maximum,1.f,0.f}); // down FMA
    reject(.5f,Shape{-2.f,-2.f,.75f,1.f,1.f,maximum}); // final blend
}
std::uint32_t little32(const unsigned char* b){
    return std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)
        |(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);
}
void optionalRetainedFile(const char* path){
    // Optional OWN numerical packet only; default CTest needs no runtime file.
    // Exactly4096 records, one forward read, no generator/reference execution.
    auto* file=std::fopen(path,"rb");
    check(file!=nullptr,"optional retained corpus opens");
    if(file==nullptr)return;
    unsigned char header[12]{};
    const bool valid=std::fread(header,1,sizeof(header),file)==sizeof(header)
        &&std::memcmp(header,"MODMTRC1",8)==0&&little32(header+8)==4096u;
    check(valid,"optional packet magic/count are fixed MODMTRC1/4096");
    if(valid)for(unsigned i=0;i<4096;++i){
        unsigned char bytes[32];
        const bool complete=std::fread(bytes,1,sizeof(bytes),file)==sizeof(bytes);
        check(complete,"retained numerical record is complete");
        if(!complete)break;
        std::uint32_t row[8];for(unsigned k=0;k<8;++k)row[k]=little32(bytes+4*k);
        golden(row);++fileCases;
    }
    if(valid)check(std::fgetc(file)==EOF&&!std::ferror(file)&&fileCases==4096,
                   "optional packet has all4096 records and no trailing bytes");
    check(std::fclose(file)==0,"optional retained file closes");
}
}

void* operator new(std::size_t n){
    if(trackHeap)++allocations;
    if(auto* p=std::malloc(n?n:1))return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(trackHeap&&p)++deallocations;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}

namespace reloaded::dsp {
struct NativeModulationMeterTestAccess {
    static auto& mono(NativeSignalPath& p){return p.modulation;}
    static auto& chorus(NativeSignalPath& p){return p.modulationMac;}
    static auto& controls(NativeSignalPath& p){return p.controls;}
    static void ready(NativeSignalPath& p,bool valid){p.modulationValid=valid;}
    static void rate(NativeSignalPath& p,float value){p.rate=value;}
};
}
namespace {
void snapshots(){
    using Access=dsp::NativeModulationMeterTestAccess;
    auto path=std::make_unique<dsp::NativeSignalPath>();
    auto& mono=Access::mono(*path);auto& chorus=Access::chorus(*path);
    std::memset(&mono,0,sizeof(mono));
    std::memset(&chorus,0xa5,sizeof(chorus));
    Access::controls(*path).modulationProfile=dsp::NativeModulationProfile::macArm64;
    Access::controls(*path).macTremoloMorph=true;
    Access::ready(*path,true);Access::rate(*path,48000.f);
    // Synthetic OWN selector/phase fixture. It is not a constructor/prepare
    // oracle. Other DSP bytes may be poison because the export never reads them.
    mono[0].currentModel=0;mono[0].requestedModel=1;
    dsp::mod::prepareModChorus(48000.f,.5f,.5f,0.f,0u,mono[0].chorus);
    mono[0].chorus.oscillator.phase=.125f;
    chorus[0].voice.clock.phase=bits<float>(macModMeterGoldens[3][0]);
    chorus[0].voice.shape=shapeFrom(macModMeterGoldens[3]);
    chorus[1].voice.clock.phase=.9375f;
    chorus[1].voice.shape={1.f,3.f,.25f,2.f,4.f,.75f};
    using MonoPair=std::remove_reference_t<decltype(mono)>;
    using ChorusPair=std::remove_reference_t<decltype(chorus)>;
    auto beforeMono=std::make_unique<MonoPair>();
    auto beforeChorus=std::make_unique<ChorusPair>();
    const auto inspect=[&](bool chorusAvailable,bool tremoloAvailable=false){
        std::memcpy(beforeMono.get(),&mono,sizeof(mono));
        std::memcpy(beforeChorus.get(),&chorus,sizeof(chorus));
        const auto snapshot=path->modulationMeterSnapshot();
        check(snapshot.available==((chorusAvailable||tremoloAvailable)?1u:0u)
              &&snapshot.currentModel==mono[0].currentModel
              &&snapshot.requestedModel==mono[0].requestedModel,"snapshot uses delivered selection with separate audio-current diagnostic");
        if(chorusAvailable){
            check(bits<std::uint32_t>(snapshot.phase)==bits<std::uint32_t>(chorus[0].voice.clock.phase)
                  &&same(snapshot.shape,chorus[0].voice.shape),"snapshot copies channel0 persisted Mac C phase/shape");
        }else{
            const Shape empty{};
            check(bits<std::uint32_t>(snapshot.phase)==0u&&same(snapshot.shape,empty),
                  "snapshot carries no inactive Chorus/Vibrato phase or shape");
        }
        check(bits<std::uint32_t>(snapshot.tremoloLevel)==
                  bits<std::uint32_t>(tremoloAvailable?mono[0].tremolo.voice.output:0.f),
              "snapshot copies the active channel-zero Tremolo voice only");
        check(same(mono,*beforeMono)&&same(chorus,*beforeChorus),"snapshot preserves complete model/clock/shape/audio state bytes");
    };
    inspect(true); // Audio remains Tremolo while delivered Mode selects C.
    dsp::mod::setModMonoParameter(dsp::mod::ModMonoParameter::mode,0.f,mono[0]);
    check(mono[0].requestedModel==1u,"queueing Mode does not deliver the callback");
    inspect(true); // Queued target must not select the visual branch.
    check(dsp::mod::requestModModeMac(0.f,mono[0]),"normal target-only Mode callback accepted");
    mono[0].tremolo.voice.output=.375f;
    mono[1].tremolo.voice.output=.625f;
    inspect(false,true);
    mono[0].tremolo.intensity=0.f;
    mono[0].tremolo.voice.output=.875f;
    inspect(false,true);
    mono[0].tremolo.voice.output=std::numeric_limits<float>::quiet_NaN();
    inspect(false);
    mono[0].tremolo.voice.output=.875f;
    mono[0].currentModel=1;mono[0].modelPending=0;
    inspect(false); // Audio still C while delivered Mode already selects T.
    dsp::mod::setModMonoParameter(dsp::mod::ModMonoParameter::mode,2.f,mono[0]);
    inspect(false);
    check(dsp::mod::requestModModeMac(2.f,mono[0]),"Vibrato callback delivers the C branch");
    inspect(true);
    Access::ready(*path,false);inspect(false);Access::ready(*path,true);
    Access::controls(*path).modulationProfile=dsp::NativeModulationProfile::windowsPe;
    inspect(false);
    Access::controls(*path).modulationProfile=dsp::NativeModulationProfile::macArm64;
    Access::rate(*path,44100.f);inspect(false);Access::rate(*path,48000.f);

    const auto snapshot=path->modulationMeterSnapshot();
    float result=0.f;
    check(mc::sampleMacModChorusMeter(snapshot.phase,snapshot.shape,result)
          &&bits<std::uint32_t>(result)==macModMeterGoldens[3][7],"copied current phase yields retained visual result without an advance");
    const auto before=path->modulationMeterSnapshot();
    trackHeap=true;
    bool stable=true;
    for(unsigned i=0;i<10000;++i){
        const auto frame=path->modulationMeterSnapshot();
        float value=0.f;
        stable=mc::sampleMacModChorusMeter(frame.phase,frame.shape,value)
            &&bits<std::uint32_t>(value)==macModMeterGoldens[3][7]
            &&same(frame,before)&&stable;
    }
    trackHeap=false;
    check(stable&&allocations==0&&deallocations==0,"repeated snapshot/getter does not advance phase or allocate");
    inspect(true);
}
}

int main(int argc,char** argv){
    if(argc>2){std::fprintf(stderr,"Expected optional retained-numerical-expected.bin\n");return 2;}
    static_assert(std::size(macModMeterGoldens)==96);
    for(const auto& row:macModMeterGoldens){golden(row);++retainedCases;}
    rejections();snapshots();
    if(argc==2)optionalRetainedFile(argv[1]);
    std::printf("{\"checks\":%u,\"failures\":%u,\"retained_cases\":%u,\"optional_file_cases\":%u,\"repeated_snapshot_getters\":10000,\"new\":%u,\"delete\":%u,\"original_calls\":0}\n",
                checks,failures,retainedCases,fileCases,allocations,deallocations);
    return failures?1:0;
}
