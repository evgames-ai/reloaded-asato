#pragma once
#include "Arithmetic.hpp"
#include <array>
#include <memory>

namespace reloaded::dsp::experimental::mac_cab_v1 {
inline constexpr unsigned bankCount=3,microphoneCount=10,gridCount=18;
inline constexpr std::size_t wordsPerBank=microphoneCount*gridCount*impulseLength;
inline constexpr std::size_t assetWords=bankCount*wordsPerBank;
inline constexpr char selectedImage[]="cf3227be043e16aa2072f9ca84e8be4a6111c0095d7d460976ca0811adf301b8";
inline constexpr char stockAssetSHA256[]="42d4a15637d8670ad11aee3b3257febe8e98cbbc5b19b63c7ca478c9ef5fea4e";

// The callback is an OWN immutable asset lookup, not a Source function pointer.
// Returned nonnull cells must remain accessible, finite,1024 floats, disjoint
// from the IR owner. A null cell invokes the observed sticky-cache semantics.
// No lookup may allocate, mutate the owner or change FP environment.
struct AssetView {
    const void* context=nullptr;
    const float* (*lookup)(const void*,unsigned,unsigned,unsigned) noexcept=nullptr;
    const float* cell(unsigned bank,unsigned microphone,unsigned grid) const noexcept {
        return lookup?lookup(context,bank,microphone,grid):nullptr;
    }
};

class StockAssets final {
public:
    StockAssets()=default;
    StockAssets(const StockAssets&)=delete;
    StockAssets& operator=(const StockAssets&)=delete;
    StockAssets(StockAssets&&)=delete;
    StockAssets& operator=(StockAssets&&)=delete;
    // Non-audio preparation only. Loads all540 OWN baseline cells then applies
    // ALL419 fixed Source-input deltas with before-word assertions. No files,
    // commercial library, resampling, scaling or PCM-dependent selection.
    bool initialize() noexcept;
    bool ready() const noexcept {return bool(data_);}
    const float* cell(unsigned bank,unsigned microphone,unsigned grid) const noexcept;
    AssetView view() const noexcept {return {this,&lookup};}
private:
    using Storage=std::array<float,assetWords>;
    std::unique_ptr<Storage> data_;
    static const float* lookup(const void* p,unsigned b,unsigned m,unsigned g) noexcept {
        return static_cast<const StockAssets*>(p)->cell(b,m,g);
    }
};
} // namespace reloaded::dsp::experimental::mac_cab_v1
