#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include "TapeNetworkGoldens.hpp"
#include "TapeConditionerGoldens.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "This focused OWN bridge test requires Apple ARM64"
#endif

namespace {
namespace t = reloaded::dsp::timefx::tape;
namespace m = t::mac;
namespace b = m::binding;
using Arena = t::TapeSaturationArena;
using ModelWords = std::array<std::uint32_t,452>;
using StateWords = std::array<std::uint32_t,16>;
using ArenaWords = std::array<std::uint32_t,596>;
using OutputWords = std::array<std::uint32_t,32>;

static_assert(sizeof(Arena)==sizeof(ArenaWords));
static_assert(sizeof(m::Block32)==sizeof(OutputWords));
static_assert(std::is_trivially_copyable_v<Arena>);
static_assert(std::is_trivially_copyable_v<m::NetworkInputs32>);
static_assert(tape_nn_goldens::cases.size()==32);

std::size_t checks=0,acceptedCalls=0,rejectedCalls=0,caseRuns=0,corpusBlocks=0,endpointWords=0;
void check(bool ok,const char* message) {
    ++checks;
    if(!ok)throw std::runtime_error(message);
}
std::uint64_t fpcr() noexcept {
    std::uint64_t bits;asm volatile("mrs %0, fpcr":"=r"(bits)::"memory");return bits;
}
void fpcr(std::uint64_t bits) noexcept {
    asm volatile("msr fpcr, %0\nisb"::"r"(bits):"memory");
}
struct FpScope {
    const std::uint64_t saved;
    explicit FpScope(std::uint64_t bits) noexcept:saved(fpcr()){fpcr(bits);}
    ~FpScope(){fpcr(saved);}
    FpScope(const FpScope&)=delete;
    FpScope& operator=(const FpScope&)=delete;
};
void put(float& destination,std::uint32_t bits) noexcept {std::memcpy(&destination,&bits,4);}
std::uint32_t word(const float& value) noexcept {std::uint32_t bits;std::memcpy(&bits,&value,4);return bits;}
ArenaWords arenaWords(const Arena& value) noexcept {
    ArenaWords result;std::memcpy(result.data(),&value,sizeof(value));return result;
}
OutputWords outputWords(const m::Block32& value) noexcept {
    OutputWords result;std::memcpy(result.data(),&value,sizeof(value));return result;
}
std::array<std::uint32_t,96> inputWords(const m::NetworkInputs32& input) noexcept {
    std::array<std::uint32_t,96> result{};unsigned at=0;
    for(const auto* block:{&input.X,&input.D,&input.Z})for(const auto& x:*block)result[at++]=word(x);
    return result;
}

// Frozen OWN packing, deliberately expressed as five coalesced physical spans
// rather than copying an adapter tensor traversal. No native arena is cast.
struct ModelSpan {unsigned semantic,physical,count;};
constexpr std::array<ModelSpan,5> modelSpans{{
    {0,0,352},{352,356,4},{356,364,16},{372,384,16},{388,404,64}
}};
constexpr std::array<unsigned,16> stateCells{{
    484,485,486,487,492,493,494,495, // A0,A1: eight active A words.
    468,469,470,471,476,477,478,479  // B0,B1: eight active B words.
}};
// Each physical bank is16 floats; its other eight words are padding. The pure
// network bridge must preserve those pads, the16 model pads and scratch96.
void encodeModel(Arena& arena,const ModelWords& words) noexcept {
    for(const auto span:modelSpans)for(unsigned j=0;j<span.count;++j)
        put(arena.values[span.physical+j],words[span.semantic+j]);
}
void encodeState(Arena& arena,const StateWords& words) noexcept {
    for(unsigned j=0;j<stateCells.size();++j)put(arena.values[stateCells[j]],words[j]);
}
void expectedState(ArenaWords& arena,const StateWords& words) noexcept {
    for(unsigned j=0;j<stateCells.size();++j)arena[stateCells[j]]=words[j];
}
ModelWords semanticWords(const m::NetworkModel& model) noexcept {
    ModelWords result{};unsigned at=0;
    const auto append=[&](const auto& a){for(const auto& x:a)result[at++]=word(x);};
    for(const auto& k:model.firstInput)for(const auto& q:k)append(q);
    for(const auto* tensor:{&model.firstRecurrent,&model.secondInput,&model.secondRecurrent})
        for(const auto& k:*tensor)for(const auto& q:k)append(q);
    for(const auto& k:model.betweenStages)append(k);
    append(model.finalProjection);
    for(const auto& stage:model.auxiliary)for(const auto& k:stage)append(k);
    for(const auto& stage:model.bias)for(const auto& q:stage)append(q);
    return result;
}
StateWords semanticWords(const m::NetworkState& state) noexcept {
    StateWords result{};unsigned at=0;
    for(const auto* bank:{&state.A,&state.B})for(const auto& stage:*bank)for(const auto& x:stage)result[at++]=word(x);
    return result;
}
m::NetworkState stateFromWords(const StateWords& words) noexcept {
    m::NetworkState result{};unsigned at=0;
    for(auto* bank:{&result.A,&result.B})for(auto& stage:*bank)for(auto& x:stage)put(x,words[at++]);
    return result;
}
void poison(Arena& arena) noexcept {
    for(unsigned j=0;j<arena.values.size();++j)put(arena.values[j],0x7fc10000u+j);
}
void poison(m::Block32& output) noexcept {
    for(unsigned j=0;j<output.size();++j)put(output[j],0x7fc90000u+j);
}
constexpr std::uint64_t beforeCanary=0x1234567887654321ull,afterCanary=0xabcdef01fedcba98ull;
struct ArenaProbe {std::uint64_t before=beforeCanary;Arena arena;std::uint64_t after=afterCanary;};
struct OutputProbe {std::uint64_t before=beforeCanary;m::Block32 output;std::uint64_t after=afterCanary;};
void canaries(const ArenaProbe& a,const OutputProbe& o) {
    check(a.before==beforeCanary&&a.after==afterCanary,"arena bridge canary changed");
    check(o.before==beforeCanary&&o.after==afterCanary,"output bridge canary changed");
}
m::NetworkInputs32 inputs(const tape_nn_goldens::Case& c,unsigned block) noexcept {
    m::NetworkInputs32 result{};
    for(unsigned j=0;j<32;++j){
        put(result.X[j],c.input[0][block*32+j]);
        put(result.D[j],c.input[1][block*32+j]);
        put(result.Z[j],c.input[2][block*32+j]);
    }
    return result;
}

void packing() {
    Arena arena;poison(arena);
    ModelWords labels{};StateWords initial{},replacement{};
    for(unsigned j=0;j<labels.size();++j)labels[j]=0x3e800001u+j*0x101u;
    for(unsigned j=0;j<initial.size();++j){initial[j]=0x3f000001u+j*17u;replacement[j]=0xbf000001u+j*19u;}
    encodeModel(arena,labels);encodeState(arena,initial);
    const auto before=arenaWords(arena);
    const auto context=fpcr();
    const auto model=b::gatherModel(arena);const auto state=b::gatherState(arena);
    check(semanticWords(model)==labels,"452 semantic weight gather differs from frozen OWN spans");
    check(semanticWords(state)==initial,"16 active state gather differs from frozen OWN cells");
    check(arenaWords(arena)==before,"gather mutated arena or NaN pads/scratch");
    auto expected=before;expectedState(expected,replacement);
    const auto newState=stateFromWords(replacement);
    b::scatterState(newState,arena);
    check(arenaWords(arena)==expected,"scatter changed model/pads/scratch or wrong active cells");
    check(semanticWords(newState)==replacement,"scatter mutated its supplied state");
    check(fpcr()==context,"packing changed inherited FPCR");
}

void endpointBinding() {
    const auto& expected=conditioner_goldens::models[1];
    check(std::strcmp(expected.name,"accepted-endpoints")==0,"Conditioner model1 identity changed");
    const auto context=fpcr();const auto& e=b::endpoints();
    const std::array<const m::ConditionerEndpointSet*,4> groups{{&e.A0,&e.B0,&e.A1,&e.B1}};
    for(unsigned g=0;g<4;++g){
        const std::array<const std::array<float,4>*,3> points{{&groups[g]->low,&groups[g]->mid,&groups[g]->high}};
        for(unsigned p=0;p<3;++p)for(unsigned lane=0;lane<4;++lane){
            check(word((*points[p])[lane])==expected.words[12*g+4*p+lane],"48 endpoint binding differs from accepted retained-data fixture");
            ++endpointWords;
        }
    }
    check(fpcr()==context,"endpoint binding changed inherited FPCR");
}

void allCases(unsigned mode) {
    for(const auto& c:tape_nn_goldens::cases){
        ArenaProbe a;poison(a.arena);encodeModel(a.arena,c.model);encodeState(a.arena,c.initial);
        // Encode only once. Block2 consumes the actual state from block1.
        ++caseRuns;
        for(unsigned block=0;block<2;++block){
            const auto input=inputs(c,block);
            const auto inputBefore=inputWords(input);
            auto expected=arenaWords(a.arena);expectedState(expected,c.states[mode*2+block]);
            OutputProbe o;poison(o.output);const auto context=fpcr();
            check(b::processArenaNetwork32(input,o.output,a.arena),"qualified finite corpus bridge rejected");
            ++acceptedCalls;++corpusBlocks;
            check(fpcr()==context,"bridge changed inherited FPCR");
            check(inputWords(input)==inputBefore,"bridge changed caller input object");
            const auto actual=outputWords(o.output);
            for(unsigned j=0;j<32;++j)check(actual[j]==c.output[mode][block*32+j],"bridge output differs from existing NetworkGoldens");
            const auto actualState=semanticWords(b::gatherState(a.arena));
            for(unsigned j=0;j<16;++j)check(actualState[j]==c.states[mode*2+block][j],"bridge recurrent state/continuity differs from existing NetworkGoldens");
            check(arenaWords(a.arena)==expected,"successful bridge changed model/pads/scratch or wrong state cell");
            canaries(a,o);
        }
    }
}

void expectFailure(const Arena& initial,m::NetworkInputs32 input) {
    ArenaProbe a;std::memcpy(&a.arena,&initial,sizeof(initial));
    OutputProbe o;poison(o.output);
    const auto arenaBefore=arenaWords(a.arena);
    const auto outputBefore=outputWords(o.output);
    const auto inputBefore=inputWords(input);
    const auto context=fpcr();
    check(!b::processArenaNetwork32(input,o.output,a.arena),"invalid/late-overflow bridge accepted or fell back");
    ++rejectedCalls;
    check(arenaWords(a.arena)==arenaBefore,"failed bridge published any arena byte");
    check(outputWords(o.output)==outputBefore,"failed bridge published any output byte");
    check(inputWords(input)==inputBefore,"failed bridge changed caller input");
    check(fpcr()==context,"failed bridge changed inherited FPCR");
    canaries(a,o);
}

void failures() {
    const auto& c=tape_nn_goldens::cases[4];
    Arena valid;poison(valid);encodeModel(valid,c.model);encodeState(valid,c.initial);
    const auto ordinary=inputs(c,0);
    for(const auto span:modelSpans)for(unsigned j=0;j<span.count;++j){
        Arena a;std::memcpy(&a,&valid,sizeof(a));put(a.values[span.physical+j],0x7fc01234u);
        expectFailure(a,ordinary);
    }
    for(const auto physical:stateCells){
        Arena a;std::memcpy(&a,&valid,sizeof(a));put(a.values[physical],0x7f800000u);
        expectFailure(a,ordinary);
    }
    for(unsigned group=0;group<3;++group)for(unsigned j=0;j<32;++j){
        auto input=ordinary;auto* channel=group==0?&input.X:group==1?&input.D:&input.Z;
        put((*channel)[j],0xff800000u);expectFailure(valid,input);
    }
    // Same fixed late-invalid construction as the accepted pure-leaf guard:
    // 31 finite frames precede maxNormal*maxNormal at frame31. No new golden.
    ModelWords overflow{};overflow[0]=0x7f7fffffu;
    Arena late;poison(late);encodeModel(late,overflow);encodeState(late,c.initial);
    m::NetworkInputs32 input{};put(input.X[31],0x7f7fffffu);
    expectFailure(late,input);
}
} // namespace

int main() {
    try{
        for(unsigned mode=0;mode<2;++mode){
            const auto requested=mode?(std::uint64_t{1}<<24):0;
            FpScope context(requested);check(fpcr()==requested,"test FPCR setup failed");
            packing();endpointBinding();allCases(mode);failures();
            check(fpcr()==requested,"test FPCR scope changed");
        }
        check(caseRuns==64&&corpusBlocks==128&&acceptedCalls==128,"32case/two-block/two-FP coverage changed");
        check(rejectedCalls==1130,"452weight+16state+96input+late guard coverage changed");
        check(endpointWords==96,"48endpoint/two-FP coverage changed");
        std::printf("%zu OWN Tape NN binding checks; accepted=%zu rejected=%zu case_runs=%zu blocks=%zu endpoint_words=%zu; no Source/PCM/full owner\n",
                    checks,acceptedCalls,rejectedCalls,caseRuns,corpusBlocks,endpointWords);
        return 0;
    }catch(const std::exception& error){
        std::fprintf(stderr,"%s\n",error.what());return 1;
    }
}
