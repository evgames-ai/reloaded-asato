#pragma once
#include "RecoveredReverbProcessing.hpp"
#include <memory>

namespace reloaded::dsp::timefx::late {
struct ReverbSettings {
    bool active=false;
    float mix=.5f;
    unsigned mode=0;
    float decaySeconds=2.5f,lowCutHz=200.0f,highCutHz=3100.0f,predelayMilliseconds=60.0f;
};
struct alignas(8) ReverbObject {std::array<std::uint8_t,0x92e88> bytes;};
// OWN48k path. Explicit partial Mac processing preserves the PE projection,
// producers and cold policy. Constructor allocates one601736-byte object; all later
// prepare/reset/settings/process operations reuse that storage without heap.
// Call process only with32 disjoint writable floats per channel.
class RecoveredReverb {
public:
    RecoveredReverb();
    bool prepare(float sampleRate,const ReverbSettings& = {}) noexcept;
    bool prepare(float sampleRate,const ReverbSettings&,ReverbProcessingProfile) noexcept;
    bool resetForSettings(const ReverbSettings&) noexcept;
    bool setSettings(const ReverbSettings&) noexcept;
    void processBlock32(float* left,float* right) noexcept;
    bool processBlock32Checked(float* left,float* right) noexcept;
    bool processingProfileSupported()const noexcept{return reverbProcessingSupported(processing_);}
    bool processingRequiresExplicitPrepare()const noexcept{return processing_.requiresPrepare;}
    ReverbProcessingProfile processingProfile()const noexcept{return processing_.profile;}
    bool acceptProcessingProfile(ReverbProcessingProfile requested)noexcept{return requestReverbProcessingProfile(requested,processing_);}
    void reset() noexcept;
    const ReverbSettings& settings()const noexcept{return settings_;}
    const ReverbObject& state()const noexcept{return *object_;}
    RecoveredReverb(const RecoveredReverb&)=delete;
    RecoveredReverb& operator=(const RecoveredReverb&)=delete;
private:
    friend struct MacReverbIntegrationTestAccess;
    bool resetNumericForSettings(const ReverbSettings&,ReverbProcessingProfile) noexcept;
    ReverbProcessingContext processing_;
    std::unique_ptr<ReverbObject> object_;
    ReverbSettings settings_;
};
// Review/oracle interfaces. Callback identity is interpreted in a closed
// switch, never called as a recovered address. Metadata owners are offset+1.
void initializeRecoveredReverbProfile(ReverbObject&) noexcept;
bool applyRecoveredReverbCallback(ReverbObject&,std::uint64_t callback,
    unsigned ownerOffset,float value) noexcept;
bool advanceRecoveredReverbControls(ReverbObject&,bool force=false) noexcept;
bool advanceRecoveredReverbControls(ReverbObject&,ReverbProcessingProfile,
                                    bool force=false) noexcept;
} // namespace reloaded::dsp::timefx::late
