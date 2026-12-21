#include "Assets.hpp"
#include "SelectedMacCabOtherData.hpp"
#include "dsp/cab/RecoveredCabIR.hpp"
#include <new>

namespace reloaded::dsp::experimental::mac_cab_v1 {
namespace {
template<std::size_t N>
bool apply(float* bank,const std::array<maccabdata::WordDelta,N>& deltas) noexcept {
    std::uint32_t previous=0;
    for(std::size_t i=0;i<N;++i) {
        const auto& d=deltas[i];
        if(d.index>=wordsPerBank||(i&&d.index<=previous)
           ||bits(bank[d.index])!=d.before)return false;
        std::memcpy(bank+d.index,&d.after,4); previous=d.index;
    }
    return true;
}
}
bool StockAssets::initialize() noexcept {
    if(data_)return true; // Immutable once published.
    std::unique_ptr<Storage> staged(new(std::nothrow) Storage);
    if(!staged)return false;
    std::array<float,impulseLength> temporary;
    for(unsigned bank=0;bank<bankCount;++bank)
        for(unsigned mic=0;mic<microphoneCount;++mic)
            for(unsigned grid=0;grid<gridCount;++grid) {
                if(!cab::copyStockImpulse(cab::Cabinet(bank),mic,grid/6,grid%6,temporary))
                    return false;
                const auto offset=((bank*microphoneCount+mic)*gridCount+grid)*impulseLength;
                std::memcpy(staged->data()+offset,temporary.data(),sizeof(temporary));
            }
    if(!apply(staged->data(),maccabdata::bank0Deltas)
       ||!apply(staged->data()+wordsPerBank,maccabdata::bank1Deltas)
       ||!apply(staged->data()+2*wordsPerBank,maccabdata::bank2Deltas))return false;
    for(float value:*staged)if(!finite(value))return false;
    data_=std::move(staged); return true;
}
const float* StockAssets::cell(unsigned bank,unsigned mic,unsigned grid) const noexcept {
    if(!data_||bank>=bankCount||mic>=microphoneCount||grid>=gridCount)return nullptr;
    return data_->data()+((bank*microphoneCount+mic)*gridCount+grid)*impulseLength;
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
