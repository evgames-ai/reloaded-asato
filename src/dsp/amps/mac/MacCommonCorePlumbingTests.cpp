// OWN plumbing/order regression. No Original blob, loader or oracle.
#include "RecoveredMacAmpNetworkCore.hpp"
#include "RecoveredMacD30Core.hpp"
#include "RecoveredMacStarCore.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <initializer_list>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This OWN test requires Apple ARM64 and the explicit NEON draft.
#endif

namespace {
namespace amp = reloaded::dsp::amps;
namespace mac = reloaded::dsp::amps::mac;
using amp::D30ModelData;
using amp::D30State;
using amp::NetworkCondition;
using amp::NetworkState;
using amp::StarModelData;
using mac::StarCoreState;
using Audio = std::array<float, 32>;
using Digest = std::array<unsigned char, 32>;
namespace trainedD30 {
#include "D30ModelData.inc"
}
namespace trainedStar {
#include "StarModelData.inc"
}
static_assert(sizeof(Audio) == 128 && sizeof(D30State) == 5504);
static_assert(sizeof(StarCoreState) == 5696 && sizeof(NetworkCondition) == 4608);
static_assert(sizeof(NetworkState) == 704);
static_assert(sizeof(D30ModelData) == 58628 && sizeof(StarModelData) == 102468);

std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> newCalls{0}, deleteCalls{0};
unsigned checks = 0, failures = 0;
unsigned wiringStreams = 0, wiringBlocks = 0, composedStreams = 0;
unsigned composedBlocks = 0, orderWitnesses = 0, invalidGuards = 0;

void expect(bool ok, const char* message) noexcept {
    ++checks;
    if (!ok) { ++failures; std::fprintf(stderr, "FAIL %s\n", message); }
}
template<class T> bool same(const T& a, const T& b) noexcept {
    return std::memcmp(&a, &b, sizeof(T)) == 0;
}
float bits(std::uint32_t word) noexcept {
    float value; std::memcpy(&value, &word, 4); return value;
}
Digest digest(const void* data, std::size_t bytes) noexcept {
    Digest result{};
    CC_SHA256(data, static_cast<CC_LONG>(bytes), result.data());
    return result;
}
template<class T> bool finiteWords(const T& value) noexcept {
    static_assert(sizeof(T) % sizeof(float) == 0);
    const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
    for (std::size_t at = 0; at < sizeof(T); at += 4) {
        float x; std::memcpy(&x, bytes + at, 4);
        if (!std::isfinite(x)) return false;
    }
    return true;
}
std::uint64_t readFpcr() noexcept {
    std::uint64_t value; asm volatile("mrs %0, fpcr" : "=r"(value)); return value;
}
void writeFpcr(std::uint64_t value) noexcept {
    asm volatile("msr fpcr, %0" :: "r"(value) : "memory");
}
struct RestoreFpcr {
    std::uint64_t saved = readFpcr();
    ~RestoreFpcr() { writeFpcr(saved); }
};

template<class T> struct Guarded {
    std::array<std::uint32_t, 16> before{};
    T value{};
    std::array<std::uint32_t, 16> after{};
    Guarded() { before.fill(0xa5f17b03u); after.fill(0x3940c6feu); }
    bool intact() const noexcept {
        for (auto word : before) if (word != 0xa5f17b03u) return false;
        for (auto word : after) if (word != 0x3940c6feu) return false;
        return true;
    }
};
struct AudioLane {
    Guarded<Audio> input, output;
    const float* source() const noexcept { return input.value.data(); }
    float* destination(bool inPlace) noexcept {
        return inPlace ? input.value.data() : output.value.data();
    }
    const Audio& result(bool inPlace) const noexcept {
        return inPlace ? input.value : output.value;
    }
    bool intact() const noexcept { return input.intact() && output.intact(); }
};
struct Arena {
    Guarded<StarModelData> starModel;
    Guarded<D30ModelData> d30Model;
    Guarded<StarCoreState> starWrapped, starDirect;
    Guarded<D30State> d30Wrapped, d30Direct;
    Guarded<mac::D30NativeControls> controls;
    std::array<AudioLane, 4> audio;
};
// All large storage exists before measurement; no heap/large local model copy.
Arena arena;

struct Span { std::uintptr_t first, last; };
template<class T> Span span(const T& value) noexcept {
    const auto first = reinterpret_cast<std::uintptr_t>(&value);
    const bool valid = first != 0 && first <= UINTPTR_MAX - sizeof(T)
        && first % alignof(T) == 0;
    expect(valid, "live typed span alignment/overflow");
    return {first, valid ? first + sizeof(T) : first};
}
bool disjointFixture() noexcept {
    const std::array<Span, 15> spans{{
        span(arena.starModel.value), span(arena.d30Model.value),
        span(arena.starWrapped.value), span(arena.starDirect.value),
        span(arena.d30Wrapped.value), span(arena.d30Direct.value),
        span(arena.controls.value),
        span(arena.audio[0].input.value), span(arena.audio[0].output.value),
        span(arena.audio[1].input.value), span(arena.audio[1].output.value),
        span(arena.audio[2].input.value), span(arena.audio[2].output.value),
        span(arena.audio[3].input.value), span(arena.audio[3].output.value)}};
    for (std::size_t i = 0; i < spans.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (!(spans[i].last <= spans[j].first || spans[j].last <= spans[i].first))
                return false;
    return true;
}
void canaries() noexcept {
    expect(arena.starModel.intact() && arena.d30Model.intact(), "model canaries");
    expect(arena.starWrapped.intact() && arena.starDirect.intact()
        && arena.d30Wrapped.intact() && arena.d30Direct.intact(), "state canaries");
    expect(arena.controls.intact(), "control canaries");
    for (const auto& lane : arena.audio) expect(lane.intact(), "32-sample audio canaries");
}
void modelUnchanged(const Digest& star, const Digest& d30) noexcept {
    expect(digest(&arena.starModel.value, sizeof(StarModelData)) == star,
           "entire Star semantic model unchanged");
    expect(digest(&arena.d30Model.value, sizeof(D30ModelData)) == d30,
           "entire D30 semantic model unchanged");
}
float sentinel(unsigned index) noexcept {
    constexpr std::uint32_t words[]{0, 0x80000000u, 1, 0x80000001u,
        0x00800001u, 0x3e800000u, 0xbe000000u, 0x3f000001u};
    return bits(words[index % 8]);
}
template<class S> void suffix(S& state, unsigned salt) noexcept {
    for (unsigned i = 0; i < state.features.size(); ++i)
        state.features[i] = sentinel(i + salt);
    for (unsigned i = 0; i < state.hyperScratch.size(); ++i)
        state.hyperScratch[i] = sentinel(i + salt + 3);
}
template<class S> void sameSuffix(const S& actual, const S& before) noexcept {
    expect(same(actual.features, before.features), "core preserves complete feature suffix");
    expect(same(actual.hyperScratch, before.hyperScratch), "core preserves complete hyper suffix");
}
void seedCommon(NetworkCondition& c, NetworkState& r, bool warm) noexcept {
    for (unsigned i = 0; i < 288; ++i) {
        c.targetScale[i] = 1.f + float(int(i % 5) - 2) * 0x1p-8f;
        c.targetOffset[i] = float(int(i % 7) - 3) * 0x1p-10f;
        c.currentScale[i] = warm ? .75f + float(int(i % 3) - 1) * 0x1p-8f : 0.f;
        c.currentOffset[i] = warm ? -.125f + float(int(i % 5) - 2) * 0x1p-9f : 0.f;
    }
    for (unsigned i = 0; i < 48; ++i) r.hidden[i] = warm ? sentinel(i) * .25f : 0.f;
    for (unsigned i = 0; i < 128; ++i) r.scratch[i] = sentinel(i + 5);
}
Audio blockInput(unsigned block) noexcept {
    Audio result{};
    for (unsigned i = 0; i < 32; ++i)
        result[i] = float(int((i * 7 + block * 3) % 33) - 16) * 0x1p-9f;
    result[0] = block == 0 ? .25f : result[0];
    result[1] = bits(0x80000000u); result[2] = bits(1);
    result[3] = bits(0x80000001u); result[4] = bits(0x00800001u);
    return result;
}
void audioInput(const Audio& input) noexcept {
    for (auto& lane : arena.audio) {
        lane.input.value = input;
        lane.output.value.fill(-.375f);
    }
}
void inputPreserved(const Audio& input, bool inPlace) noexcept {
    if (!inPlace)
        for (const auto& lane : arena.audio)
            expect(same(lane.input.value, input), "out-of-place input unchanged");
}

void coreWiring(unsigned model, bool warm, bool inPlace, std::uint64_t fpMode) noexcept {
    arena.starModel.value = trainedStar::modelData;
    arena.d30Model.value = trainedD30::modelData;
    // Equal typed subobjects; neither whole-model conversion nor ABI aliasing.
    if (model == 0) arena.starModel.value.network = arena.d30Model.value.network;
    else arena.d30Model.value.network = arena.starModel.value.network;
    expect(finiteWords(arena.starModel.value) && finiteWords(arena.d30Model.value),
           "two finite trained semantic fixtures");
    const auto starHash = digest(&arena.starModel.value, sizeof(StarModelData));
    const auto d30Hash = digest(&arena.d30Model.value, sizeof(D30ModelData));
    arena.starWrapped.value = StarCoreState{};
    seedCommon(arena.starWrapped.value.condition, arena.starWrapped.value.recurrent, warm);
    suffix(arena.starWrapped.value, 1);
    arena.starDirect.value = arena.starWrapped.value;
    arena.d30Wrapped.value = D30State{};
    arena.d30Wrapped.value.condition = arena.starWrapped.value.condition;
    arena.d30Wrapped.value.recurrent = arena.starWrapped.value.recurrent;
    suffix(arena.d30Wrapped.value, 4);
    arena.d30Direct.value = arena.d30Wrapped.value;
    const auto starBefore = arena.starWrapped.value;
    const auto d30Before = arena.d30Wrapped.value;
    expect(disjointFixture(), "wiring fixture typed/model/audio spans disjoint");
    expect(!same(starBefore.condition.currentScale, starBefore.condition.targetScale),
           "initial current differs from target");
    for (unsigned block = 0; block < 16; ++block) {
        const auto input = blockInput(block); audioInput(input);
        mac::processStarCoreBlock32(arena.audio[0].source(), arena.audio[0].destination(inPlace),
            arena.starModel.value, arena.starWrapped.value);
        expect(readFpcr() == fpMode, "Star wrapper preserves FPCR");
        auto& sd = arena.starDirect.value;
        mac::processMacAmpNetworkBlock32(arena.audio[1].source(), arena.audio[1].destination(inPlace),
            arena.starModel.value.network, sd.condition, sd.recurrent);
        expect(readFpcr() == fpMode, "Star member direct core preserves FPCR");
        mac::processD30CoreBlock32(arena.audio[2].source(), arena.audio[2].destination(inPlace),
            arena.d30Model.value, arena.d30Wrapped.value);
        expect(readFpcr() == fpMode, "D30 wrapper preserves FPCR");
        auto& dd = arena.d30Direct.value;
        mac::processMacAmpNetworkBlock32(arena.audio[3].source(), arena.audio[3].destination(inPlace),
            arena.d30Model.value.network, dd.condition, dd.recurrent);
        expect(readFpcr() == fpMode, "all core calls preserve FPCR");
        expect(same(arena.starWrapped.value, sd), "complete Star wrapper/direct state bits");
        expect(same(arena.d30Wrapped.value, dd), "complete D30 wrapper/direct state bits");
        expect(same(sd.condition, dd.condition) && same(sd.recurrent, dd.recurrent),
               "cross-aggregate common members identical");
        for (unsigned lane = 1; lane < 4; ++lane)
            expect(same(arena.audio[0].result(inPlace), arena.audio[lane].result(inPlace)),
                   "all four core outputs bitwise identical");
        sameSuffix(arena.starWrapped.value, starBefore); sameSuffix(sd, starBefore);
        sameSuffix(arena.d30Wrapped.value, d30Before); sameSuffix(dd, d30Before);
        expect(same(sd.condition.targetScale, starBefore.condition.targetScale)
            && same(sd.condition.targetOffset, starBefore.condition.targetOffset), "core targets unchanged");
        expect(finiteWords(sd) && finiteWords(dd) && finiteWords(arena.audio[0].result(inPlace)),
               "finite state/audio after wiring block");
        inputPreserved(input, inPlace); canaries(); modelUnchanged(starHash, d30Hash);
        ++wiringBlocks;
    }
    ++wiringStreams;
}

mac::D30NativeControls controlsFor(unsigned block) noexcept {
    return {{.125f + float(block & 3) * .125f,
             .75f - float((block >> 1) & 3) * .125f,
             .25f + float(block % 5) * .125f,
             .625f - float((block >> 2) & 1) * .125f}};
}
void composed(bool warm, bool inPlace, std::uint64_t fpMode) noexcept {
    arena.starModel.value = trainedStar::modelData;
    arena.d30Model.value = trainedD30::modelData;
    const auto starHash = digest(&arena.starModel.value, sizeof(StarModelData));
    const auto d30Hash = digest(&arena.d30Model.value, sizeof(D30ModelData));
    arena.d30Direct.value = D30State{};
    seedCommon(arena.d30Direct.value.condition, arena.d30Direct.value.recurrent, warm);
    suffix(arena.d30Direct.value, 3);
    arena.d30Wrapped.value = arena.d30Direct.value;
    expect(disjointFixture(), "composed fixture spans disjoint");
    for (unsigned block = 0; block < 16; ++block) {
        const auto input = blockInput(block); audioInput(input);
        arena.controls.value = controlsFor(block);
        const auto beforeControls = arena.controls.value;
        auto& direct = arena.d30Direct.value;
        const bool accepted = mac::updateD30Condition(arena.controls.value,
            arena.d30Model.value, direct);
        expect(accepted, "explicit finite conditioner accepted");
        expect(readFpcr() == fpMode, "explicit D30 conditioner preserves FPCR");
        if (accepted)
            mac::processMacAmpNetworkBlock32(arena.audio[0].source(), arena.audio[0].destination(inPlace),
                arena.d30Model.value.network, direct.condition, direct.recurrent);
        expect(readFpcr() == fpMode, "explicit D30 common core preserves FPCR");
        expect(mac::processD30ConditionedCoreBlock32(arena.controls.value,
            arena.d30Model.value, arena.d30Wrapped.value,
            arena.audio[1].source(), arena.audio[1].destination(inPlace)), "composed finite call accepted");
        expect(readFpcr() == fpMode, "conditioner/composed calls preserve FPCR");
        expect(same(direct, arena.d30Wrapped.value), "explicit conditioner-then-core full D30 state");
        expect(same(arena.audio[0].result(inPlace), arena.audio[1].result(inPlace)),
               "explicit/composed audio bits");
        expect(same(arena.controls.value, beforeControls), "finite controls unchanged");
        expect(finiteWords(direct) && finiteWords(arena.audio[0].result(inPlace)),
               "finite composed state/audio");
        inputPreserved(input, inPlace); canaries(); modelUnchanged(starHash, d30Hash);
        ++composedBlocks;
    }
    ++composedStreams;
}

void wrongOrderWitness(std::uint64_t fpMode) noexcept {
    arena.d30Model.value = trainedD30::modelData;
    const auto starHash = digest(&arena.starModel.value, sizeof(StarModelData));
    const auto d30Hash = digest(&arena.d30Model.value, sizeof(D30ModelData));
    arena.d30Direct.value = D30State{};
    seedCommon(arena.d30Direct.value.condition, arena.d30Direct.value.recurrent, true);
    arena.controls.value = controlsFor(5);
    expect(mac::updateD30Condition(arena.controls.value, arena.d30Model.value,
        arena.d30Direct.value), "OWN order witness conditioner setup");
    expect(readFpcr() == fpMode, "order witness setup FPCR");
    // OLD targets deliberately differ by32 from the explicit newly computed
    // targets. This is an OWN order witness, not a Source expected snapshot.
    for (unsigned i = 0; i < 288; ++i) {
        arena.d30Direct.value.condition.targetScale[i] += 32.f;
        arena.d30Direct.value.condition.targetOffset[i] -= 32.f;
        arena.d30Direct.value.condition.currentScale[i] = 0.f;
        arena.d30Direct.value.condition.currentOffset[i] = 0.f;
    }
    arena.d30Wrapped.value = arena.d30Direct.value;
    const auto input = blockInput(0); audioInput(input);
    expect(mac::processD30ConditionedCoreBlock32(arena.controls.value,
        arena.d30Model.value, arena.d30Wrapped.value,
        arena.audio[0].source(), arena.audio[0].destination(false)), "correct-order OWN witness accepted");
    expect(readFpcr() == fpMode, "correct-order witness FPCR");
    mac::processD30CoreBlock32(arena.audio[1].source(), arena.audio[1].destination(false),
        arena.d30Model.value, arena.d30Direct.value);
    expect(readFpcr() == fpMode, "deliberate late-conditioner core FPCR");
    expect(mac::updateD30Condition(arena.controls.value, arena.d30Model.value,
        arena.d30Direct.value), "late OWN conditioner accepted");
    expect(!same(arena.d30Wrapped.value.condition.currentScale,
                 arena.d30Direct.value.condition.currentScale)
        || !same(arena.d30Wrapped.value.condition.currentOffset,
                 arena.d30Direct.value.condition.currentOffset),
        "fixture distinguishes core-before-conditioner via retained current fields");
    expect(readFpcr() == fpMode, "order witness FPCR");
    expect(finiteWords(arena.d30Wrapped.value) && finiteWords(arena.d30Direct.value),
           "OWN order witness finite states");
    inputPreserved(input, false); modelUnchanged(starHash, d30Hash);
    canaries(); ++orderWitnesses;
}

void invalidControls(std::uint64_t fpMode) noexcept {
    constexpr std::uint32_t bad[]{0x7fc12345u, 0xffc12345u, 0x7f800000u, 0xff800000u};
    arena.d30Model.value = trainedD30::modelData;
    const auto d30Hash = digest(&arena.d30Model.value, sizeof(D30ModelData));
    for (unsigned slot = 0; slot < 4; ++slot) for (unsigned kind = 0; kind < 4; ++kind) {
        arena.d30Wrapped.value = D30State{};
        seedCommon(arena.d30Wrapped.value.condition, arena.d30Wrapped.value.recurrent, true);
        suffix(arena.d30Wrapped.value, slot);
        const auto beforeState = arena.d30Wrapped.value;
        const auto input = blockInput(slot); audioInput(input);
        const auto beforeOutput = arena.audio[0].output.value;
        arena.controls.value = controlsFor(slot); arena.controls.value[slot] = bits(bad[kind]);
        const auto beforeControls = arena.controls.value;
        const bool inPlace = ((slot ^ kind) & 1) != 0;
        expect(!mac::processD30ConditionedCoreBlock32(arena.controls.value,
            arena.d30Model.value, arena.d30Wrapped.value,
            arena.audio[0].source(), arena.audio[0].destination(inPlace)), "invalid control rejected");
        expect(same(arena.d30Wrapped.value, beforeState), "invalid control preserves all5504 state bytes");
        expect(same(arena.audio[0].input.value, input)
            && same(arena.audio[0].output.value, beforeOutput), "invalid guard precedes every output store");
        expect(same(arena.controls.value, beforeControls), "invalid raw controls bits unchanged");
        expect(digest(&arena.d30Model.value, sizeof(D30ModelData)) == d30Hash, "invalid guard model unchanged");
        expect(readFpcr() == fpMode, "invalid guard FPCR");
        canaries(); ++invalidGuards;
    }
}

void warmOwnImports() noexcept {
    arena.starModel.value = trainedStar::modelData;
    arena.d30Model.value = trainedD30::modelData;
    mac::StarNativeControls star{{.5f, .5f, .5f, .5f, .5f, .3f, 0.f}};
    expect(mac::updateStarCondition(star, arena.starModel.value, arena.starWrapped.value),
           "OWN Star tanhf warmup accepted");
    arena.controls.value = controlsFor(0);
    expect(mac::processD30ConditionedCoreBlock32(arena.controls.value,
        arena.d30Model.value, arena.d30Wrapped.value,
        arena.audio[0].source(), arena.audio[0].destination(false)), "OWN D30 warmup accepted");
    (void)digest(&arena.starModel.value, sizeof(StarModelData));
    (void)digest(&arena.d30Model.value, sizeof(D30ModelData));
}
} // namespace

void* operator new(std::size_t bytes) {
    if (observeHeap.load(std::memory_order_relaxed)) ++newCalls;
    if (void* p = std::malloc(bytes ? bytes : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void operator delete(void* p) noexcept {
    if (observeHeap.load(std::memory_order_relaxed)) ++deleteCalls;
    std::free(p);
}
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

int main() {
    RestoreFpcr restore;
    writeFpcr(0); warmOwnImports();
    newCalls = 0; deleteCalls = 0; observeHeap = true;
    for (const std::uint64_t mode : {std::uint64_t(0), std::uint64_t(0x01000000)}) {
        writeFpcr(mode); expect(readFpcr() == mode, "explicit FPCR0/FZ1 mode");
        for (unsigned model = 0; model < 2; ++model)
            for (const bool warm : {false, true})
                for (const bool inPlace : {false, true}) coreWiring(model, warm, inPlace, mode);
        for (const bool warm : {false, true})
            for (const bool inPlace : {false, true}) composed(warm, inPlace, mode);
        wrongOrderWitness(mode); invalidControls(mode);
    }
    observeHeap = false;
    expect(wiringStreams == 16 && wiringBlocks == 256, "all OWN wiring streams/blocks consumed");
    expect(composedStreams == 8 && composedBlocks == 128, "all OWN composed streams/blocks consumed");
    expect(orderWitnesses == 2 && invalidGuards == 32, "both order witnesses and32 guard calls consumed");
    expect(newCalls == 0 && deleteCalls == 0, "zero ordinary C++ new/delete after OWN warmup");
    writeFpcr(restore.saved); expect(readFpcr() == restore.saved, "incoming caller FPCR restored");
    std::printf("{\"scope\":\"OWN_TYPED_PLUMBING_ORDER_ONLY\",\"passed\":%s,\"checks\":%u,"
        "\"failures\":%u,\"wiring_streams\":%u,\"wiring_blocks\":%u,\"composed_streams\":%u,"
        "\"composed_blocks\":%u,\"order_witnesses\":%u,\"invalid_guards\":%u,"
        "\"FPCR_modes\":[0,16777216],\"new\":%llu,\"delete\":%llu,"
        "\"Original_calls\":0,\"SourceD30_expected_golden\":false}\n",
        failures == 0 ? "true" : "false", checks, failures, wiringStreams, wiringBlocks,
        composedStreams, composedBlocks, orderWitnesses, invalidGuards,
        newCalls.load(), deleteCalls.load());
    return failures == 0 ? 0 : 1;
}
