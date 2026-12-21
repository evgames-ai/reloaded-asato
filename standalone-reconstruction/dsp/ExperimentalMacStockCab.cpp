#include "ExperimentalMacStockCab.hpp"
#include "mac_cab_v1/Assets.hpp"
#include "mac_cab_v1/Channel.hpp"
#include "mac_cab_v1/IRUpdate.hpp"
#include "mac_bank_controls_v1/Controls.hpp"
#include "mac_ir_controls_v1/Controls.hpp"
#include "mac_room_initialization_v1/ChannelPrepare.hpp"
#include "mac_room_v1/StockRoom.hpp"
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <math.h>

namespace reloaded::dsp::experimental {
namespace mc=mac_cab_v1;
namespace bc=mac_bank_controls_v1;
namespace ic=mac_ir_controls_v1;
namespace init=mac_room_initialization_v1;
namespace {
// Retained OWN CAB policy, NOT a recovered Mac constructor literal. These
// durations are named separately so future constructor evidence can replace
// that policy without changing the qualified leaf operation graphs.
constexpr float ownGainMilliseconds=10.f,ownSelectionMilliseconds=50.f;
void seed(mc::PhysicalGain& gain,float ms) noexcept {gain={{48000.f,ms},{0.f,0.f,0.f}};}
bool target(mc::PhysicalGain& gain,float value) noexcept {
    return mc::scheduleTarget(gain,value)!=mc::TargetResult::unsupported;
}
bool in(float value,float lower,float upper) noexcept {
    return std::isfinite(value)&&value>=lower&&value<=upper;
}
bool domain(const cab::StockCabParameters& p,const std::array<cab::RoomSendParameters,2>& room) noexcept {
    if(static_cast<unsigned>(p.cabinet)>=3u)return false;
    for(unsigned side=0;side<2;++side) {
        const auto& m=p.mic[side];
        if(!in(room[side].levelDecibels,-40.f,6.f)
           ||!in(m.position,0.f,1.f)||!in(m.distance,0.f,1.f)
           ||!in(m.pan,-1.f,1.f)||!in(m.levelDecibels,-40.f,6.f))return false;
        for(auto microphone:m.microphone)if(microphone>cab::customMicrophone)return false;
    }
    return true;
}
std::array<float,7> values(const cab::StockMicParameters& m,unsigned bank) noexcept {
    return {float(m.microphone[bank]),m.levelDecibels,m.pan,m.distance,m.position,
            m.inverted?1.f:0.f,m.stereo?1.f:0.f};
}
std::uint32_t bits(float value) noexcept {std::uint32_t w;std::memcpy(&w,&value,4);return w;}

// This bridge's physical-snapshot transport has N=0. The scalar callback
// boundary still owns requested/current/dirty and runs ONLY at the32-frame
// prework. It is not a general SDK event or a nonzero-N implementation.
bool deliver(mc::ScalarRecord& record,float value) noexcept {
    if(record.transitionSamples!=0||!std::isfinite(value)||!std::isfinite(record.current))return false;
    record.dirty=record.dirty||(record.requested!=value);
    record.requested=value;record.increment=mc::sub(value,record.current);
    return std::isfinite(record.increment);
}
bool visit(mc::ScalarRecord& record,bool force) noexcept {
    if(record.transitionSamples!=0||record.remaining!=0)return false;
    if(!force&&!record.dirty)return true;
    if(!std::isfinite(record.requested)||!record.callback||!record.supportProbe)return false;
    auto callback=record.callback;
    record.current=record.requested;record.dirty=false;record.remaining=0;
    auto context=record.context;auto probe=record.supportProbe;
    callback(context,record.current);
    return probe(context);
}
bool audioDomain(const float* left,const float* right) noexcept {
    mc::AddressSpan l,r;
    if((reinterpret_cast<std::uintptr_t>(left)&3u)||(reinterpret_cast<std::uintptr_t>(right)&3u)
       ||!mc::addressSpan(left,128,l)||!mc::addressSpan(right,128,r)||mc::overlap(l,r))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(left[i])||!std::isfinite(right[i]))return false;
    return true;
}
} // namespace

struct MacStockCabinet::Impl {
    // This is a two-record OWN transport, not the Common31 binding or an SDK
    // queue. Identity and callback context remain fixed after construction.
    struct CommonLevel {
        mc::ScalarRecord record{};
        std::array<mc::ScalarRecord*,3> destinations{};
        bool supported=true;
        static void callback(void* context,float value) noexcept {
            auto& owner=*static_cast<CommonLevel*>(context);
            for(auto* destination:owner.destinations)
                if(!destination||!deliver(*destination,value)){owner.supported=false;return;}
        }
        static bool support(const void* context) noexcept {
            return static_cast<const CommonLevel*>(context)->supported;
        }
        void install() noexcept {
            record.callback=callback;record.context=this;record.supportProbe=support;
        }
    };
    struct Bank {
        std::array<mc::ScalarRecord,7> records{};
        std::array<mc::ScalarRecord*,7> pointers{};
        std::array<mc::IRState,2> ir{};
        // The actual bank callbacks share these caches with ChannelPrepare.
        float minimum=0.f,maximum=1.f,skew=1.f,pan=0.f;
        float amplitude=1.f,polarity=1.f;
        std::uint8_t stereo=0;
        mac_room_composition_v1::BankPreworkState view;
        bc::Binding binding;
        std::array<std::unique_ptr<ic::Binding>,2> child;
        Bank(const mc::AssetView& assets,unsigned bank,mc::ChannelBankState& state)
            :view{pointers,ir[0],ir[1],assets,bank},
             binding(bc::BankControlState{view,state,pan,stereo,amplitude,polarity}) {
            constexpr unsigned modes[]{1,0,0,0,0,2,2};
            for(unsigned i=0;i<7;++i){pointers[i]=&records[i];records[i].mode=modes[i];}
            for(auto& gain:{&state.preRight,&state.sharedLevelPhase,&state.merge,&state.panLeft,&state.panRight})
                seed(*gain,ownGainMilliseconds);
            for(unsigned m=0;m<2;++m) {
                auto& owner=ir[m];
                owner.grid={.5f,.5f,.5f,.5f,0.f,0.f,0};
                for(unsigned i=0;i<3;++i) {
                    owner.controls[i].mode=i==0?1u:0u;
                    owner.controls[i].requested=owner.controls[i].current=i==0?0.f:.5f;
                }
                for(auto& corner:owner.corners)corner={nullptr,1.f};
                seed(owner.loaderGain,25.f);
                child[m]=std::make_unique<ic::Binding>(owner);
            }
        }
        bool install() noexcept {return binding.install()&&child[0]->install()&&child[1]->install();}
        init::ChannelBankPrepareControls controls() noexcept {
            return {records[1].requested,records[5].requested,records[6].requested,
                    minimum,maximum,skew,pan,stereo};
        }
        bool prework(bool force) noexcept {
            for(auto& record:records)if(!visit(record,force))return false;
            if(mc::updateIR(ir[0],view.assets,view.bank,force)==mc::UpdateResult::unsupported)return false;
            return mc::updateIR(ir[1],view.assets,view.bank,force)!=mc::UpdateResult::unsupported;
        }
    };

    mc::StockAssets assets;
    const mc::AssetView assetView=assets.view();
    std::array<mc::ChannelState,2> channels{};
    std::array<std::unique_ptr<Bank>,6> banks;
    std::array<CommonLevel,2> commonLevels{};
    std::array<std::unique_ptr<init::ChannelPrepareState>,2> preparation;
    std::array<mc::ChannelWork,2> channelWork{};
    std::array<mc::PhysicalGain,2> flags;
    std::array<mc::PhysicalGain,3> posts;
    std::array<float,2> mainLevels{};
    std::array<bool,2> active{true,true};
    // Independent physical buffer-selector owners, never microphone indices.
    std::array<std::array<std::array<std::int32_t,2>,3>,2> selectors{};
    mc::ChannelStereoBlock a{},b{},z{},output{};
    mac_room_v1::StockRoom roomStage;
    cab::StockCabParameters parameters;
    ParameterMode mode=ParameterMode::unprepared;
    bool installed=false,ready=false;

    Impl() {
        if(!assets.initialize())return;
        // Exact local producer17717b8/17c4: TWO ordinary imported calls.
        float(*volatile exp10)(float)=&::__exp10f;
        const float argument=mc::fromBits(0xbf19999au);
        mainLevels[0]=exp10(argument);mainLevels[1]=exp10(argument);
        if(!std::isfinite(mainLevels[0])||!std::isfinite(mainLevels[1]))return;
        for(auto& gain:flags)seed(gain,ownGainMilliseconds);
        for(auto& gain:posts)seed(gain,ownGainMilliseconds);
        for(unsigned side=0;side<2;++side) {
            for(unsigned bank=0;bank<3;++bank) {
                seed(channels[side].selection[bank],ownSelectionMilliseconds);
                selectors[side][bank]={0,1};
                banks[3*side+bank]=std::make_unique<Bank>(assetView,bank,channels[side].banks[bank]);
                if(!banks[3*side+bank]->install())return;
            }
            const unsigned k=3*side;
            for(unsigned bank=0;bank<3;++bank)
                commonLevels[side].destinations[bank]=&banks[k+bank]->records[1];
            commonLevels[side].install();
            preparation[side]=std::make_unique<init::ChannelPrepareState>(init::ChannelPrepareState{
                channels[side],{{{&banks[k]->ir[0],&banks[k]->ir[1]},
                                 {&banks[k+1]->ir[0],&banks[k+1]->ir[1]},
                                 {&banks[k+2]->ir[0],&banks[k+2]->ir[1]}}},
                {banks[k]->controls(),banks[k+1]->controls(),banks[k+2]->controls()}});
        }
        installed=true;
    }
    bool commonPrework(bool force) noexcept {
        if(mode!=ParameterMode::commonLevels)return true;
        for(auto& owner:commonLevels)if(!visit(owner.record,force))return false;
        return true;
    }
    bool routeOutputs() noexcept {
        if(active[0]||active[1])
            return target(posts[0],mainLevels[active[0]&&active[1]?0:1])
                &&target(posts[1],1.f)&&target(posts[2],0.f);
        return target(posts[1],0.f)&&target(posts[2],1.f);
    }
    bool requestSelection(mc::ChannelState& channel,unsigned requested) noexcept {
        // Selected common callback177c878: promote the previous pending choice
        // first, then fade the OTHER banks for a genuinely new request.
        if(channel.transitionFlag) {
            if(channel.current<3&&channel.requested<3&&channel.requested!=channel.current) {
                channel.current=channel.requested;
                if(!target(channel.selection[channel.current],1.f))return false;
            }
            channel.transitionFlag=0;
        }
        if(channel.requested==requested)return true;
        channel.requested=requested;
        for(unsigned bank=0;bank<3;++bank)
            if(bank!=requested&&!target(channel.selection[bank],0.f))return false;
        channel.transitionFlag=1;return true;
    }
    bool snapshot(const cab::StockCabParameters& p,const mac_room_v1::StockRoom::Sends& sends) noexcept {
        for(unsigned side=0;side<2;++side) {
            if(active[side]!=p.mic[side].active) {
                active[side]=p.mic[side].active;
                if(!target(flags[side],active[side]?1.f:0.f)||!routeOutputs())return false;
            }
            if(mode==ParameterMode::commonLevels) {
                auto& record=commonLevels[side].record;
                const float value=p.mic[side].levelDecibels;
                if(bits(record.requested)!=bits(value)&&!deliver(record,value))return false;
            }
            for(unsigned bank=0;bank<3;++bank) {
                const auto next=values(p.mic[side],bank);
                auto& records=banks[3*side+bank]->records;
                for(unsigned i=0;i<7;++i) {
                    if(mode==ParameterMode::commonLevels&&i==1)continue;
                    if(bits(records[i].requested)!=bits(next[i])&&!deliver(records[i],next[i]))return false;
                }
            }
        }
        if(parameters.cabinet!=p.cabinet) {
            if(!requestSelection(channels[0],unsigned(p.cabinet))
               ||!requestSelection(channels[1],unsigned(p.cabinet)))return false;
        }
        if(!roomStage.setParameters(unsigned(p.cabinet),sends))return false;
        parameters=p;return true;
    }
    bool prepare(float fs,const cab::StockCabParameters& p,const mac_room_v1::StockRoom::Sends& sends) noexcept {
        if(!installed)return false;
        for(unsigned side=0;side<2;++side) {
            if(mode==ParameterMode::commonLevels
               &&!deliver(commonLevels[side].record,p.mic[side].levelDecibels))return false;
            active[side]=p.mic[side].active;
            channels[side].requested=unsigned(p.cabinet);
            for(unsigned bank=0;bank<3;++bank) {
                auto& owner=*banks[3*side+bank];const auto inputs=values(p.mic[side],bank);
                // Explicit OWN prepared physical snapshot, not a public restore.
                // Channel prepare consumes the existing cache; incoming pan
                // is delivered by the forced bank prework below, afterward.
                for(unsigned i=0;i<7;++i) {
                    // Common mode preserves the bank-level history through
                    // ChannelPrepare. Only common prework may deliver it.
                    if(mode==ParameterMode::commonLevels&&i==1)continue;
                    auto& record=owner.records[i];
                    record.requested=record.current=inputs[i];record.increment=0.f;
                    record.remaining=record.transitionSamples=0;record.dirty=true;
                }
                for(auto& ir:owner.ir) {
                    const auto microphone=p.mic[side].microphone[bank];
                    ir.custom=microphone==cab::customMicrophone;
                    ir.requestedMicrophone=ir.custom?0:int(microphone);
                    ir.grid.targetPosition=p.mic[side].position;
                    ir.grid.targetDistance=p.mic[side].distance;
                }
            }
            if(!init::prepareChannel(*preparation[side],fs,init::systemChannelPrepareMath()))return false;
        }
        if(!roomStage.prepare(fs,unsigned(p.cabinet),sends,active,mainLevels,flags,posts))return false;
        if(!commonPrework(true))return false;
        for(auto& bank:banks)if(!bank->prework(true))return false;
        parameters=p;return true;
    }
    bool process(float* left,float* right) noexcept {
        if(!commonPrework(false))return false;
        for(auto& bank:banks)if(!bank->prework(false))return false;
        std::memcpy(a.left.data(),left,128);std::memcpy(a.right.data(),right,128);
        b=a;z=a;
        // Copy ALL three pairs before any shared gain, in actual Main order.
        mc::stereo32(z.left.data(),z.right.data(),posts[2]);
        mc::stereo32(a.left.data(),a.right.data(),flags[0]);
        mc::stereo32(b.left.data(),b.right.data(),flags[1]);
        mc::ChannelStereoBlock* audio[]{&a,&b};
        for(unsigned side=0;side<2;++side) {
            mc::ChannelIRViews views{};
            for(unsigned bank=0;bank<3;++bank)for(unsigned m=0;m<2;++m) {
                auto& ir=banks[3*side+bank]->ir[m];
                views[bank][m]={&ir.fir,&ir.loaderGain,selectors[side][bank][m],ir.coefficientsReady};
            }
            if(!mc::processChannel32(audio[side]->left.data(),audio[side]->right.data(),
                                     channels[side],views,channelWork[side]))return false;
        }
        if(!roomStage.process(channels,output))return false;
        for(unsigned i=0;i<32;++i) {
            output.left[i]=mc::add(mc::add(b.left[i],a.left[i]),output.left[i]);
            output.right[i]=mc::add(mc::add(b.right[i],a.right[i]),output.right[i]);
        }
        mc::stereo32(output.left.data(),output.right.data(),posts[0]);
        mc::stereo32(output.left.data(),output.right.data(),posts[1]);
        for(unsigned i=0;i<32;++i) {
            output.left[i]=mc::add(output.left[i],z.left[i]);
            output.right[i]=mc::add(output.right[i],z.right[i]);
            if(!std::isfinite(output.left[i])||!std::isfinite(output.right[i]))return false;
        }
        std::memcpy(left,output.left.data(),128);std::memcpy(right,output.right.data(),128);return true;
    }
};

MacStockCabinet::MacStockCabinet():impl(std::make_unique<Impl>()) {}
MacStockCabinet::~MacStockCabinet()=default;
bool MacStockCabinet::assetsReady() const noexcept {return impl&&impl->assets.ready();}
bool MacStockCabinet::preparePhysical(float fs,const cab::StockCabParameters& p,
                                    const std::array<cab::RoomSendParameters,2>& room) noexcept {
    impl->ready=false;
    if(fs!=48000.f||!domain(p,room))return false;
    impl->mode=ParameterMode::physical;
    return impl->ready=impl->prepare(fs,p,room);
}
bool MacStockCabinet::setPhysicalParameters(const cab::StockCabParameters& p,
                                           const std::array<cab::RoomSendParameters,2>& room) noexcept {
    if(!impl->ready||impl->mode!=ParameterMode::physical||!domain(p,room)){impl->ready=false;return false;}
    return impl->ready=impl->snapshot(p,room);
}
bool MacStockCabinet::prepareCommonLevels(float fs,const cab::StockCabParameters& p,
                                        const std::array<cab::RoomSendParameters,2>& room) noexcept {
    impl->ready=false;
    if(fs!=48000.f||!domain(p,room))return false;
    impl->mode=ParameterMode::commonLevels;
    return impl->ready=impl->prepare(fs,p,room);
}
bool MacStockCabinet::setCommonLevelParameters(const cab::StockCabParameters& p,
                                              const std::array<cab::RoomSendParameters,2>& room) noexcept {
    if(!impl->ready||impl->mode!=ParameterMode::commonLevels||!domain(p,room)){impl->ready=false;return false;}
    return impl->ready=impl->snapshot(p,room);
}
bool MacStockCabinet::setCustomImpulse(unsigned slot,const cab::CustomIRPayload& payload) noexcept {
    if(!impl->installed||slot>=impl->banks.size())return false;
    if(payload.available)
        for(const float tap:payload.forward)
            if(!std::isfinite(tap))return false;
    for(auto& ir:impl->banks[slot]->ir) {
        if(payload.available)ir.customForward=payload.forward;
        else ir.customForward.fill(0.f);
        if(ir.custom)ir.dirty=true;
    }
    return true;
}
MacStockCabinet::LevelState MacStockCabinet::levelState() const noexcept {
    LevelState state;
    state.mode=impl->mode;state.ready=impl->ready;
    const auto record=[](const mc::ScalarRecord& r) noexcept {
        return LevelRecordState{r.requested,r.current,r.increment,r.transitionSamples,r.remaining,r.dirty};
    };
    for(unsigned side=0;side<2;++side) {
        state.common[side]=record(impl->commonLevels[side].record);
        for(unsigned bank=0;bank<3;++bank) {
            if(!impl->banks[3*side+bank])continue;
            state.bank[side][bank]=record(impl->banks[3*side+bank]->records[1]);
            state.amplitudeCache[side][bank]=impl->banks[3*side+bank]->amplitude;
            const auto& gain=impl->channels[side].banks[bank].sharedLevelPhase.value;
            state.sharedLevelPhase[side][bank]={gain.current,gain.target,gain.remainingSamples};
        }
    }
    return state;
}
bool MacStockCabinet::processStereoBlock32(float* left,float* right) noexcept {
    if(!impl->ready||!audioDomain(left,right)){impl->ready=false;return false;}
    return impl->ready=impl->process(left,right);
}
} // namespace reloaded::dsp::experimental
