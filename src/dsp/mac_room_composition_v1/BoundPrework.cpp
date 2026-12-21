#include "BoundPrework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
bool boundPrework(const BoundPreworkState& state,std::uint32_t forceWord,
                  const prep::FilterDispatch& dispatch,
                  const init::FilterUpdateMath& math) noexcept {
    for(unsigned i=0;i<state.banks.size();++i) {
        if(!state.banks[i]||state.banks[i]->bank!=i%3u)return false;
        for(unsigned j=0;j<i;++j)if(state.banks[i]==state.banks[j])return false;
    }
    PreworkProviders providers;
    for(unsigned i=0;i<state.banks.size();++i)
        providers.modules[i]={state.banks[i],bankPreworkProvider};
    providers.auxiliary={&state.auxiliary,auxPreworkProvider};
    return prework(state.common,providers,forceWord,dispatch,math);
}
bool boundPreworkForce1(const BoundPreworkState& state,const prep::FilterDispatch& dispatch,
                       const init::FilterUpdateMath& math) noexcept {
    return boundPrework(state,1u,dispatch,math);
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
