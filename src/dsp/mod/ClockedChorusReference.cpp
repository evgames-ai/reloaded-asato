#include "ClockedChorusReferenceCase.hpp"
#include "../ReviewedPeImage.hpp"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#ifdef CLOCKED_CHORUS_REFERENCE_X86
#include "ClockedChorusReferenceRaw.hpp"
#include "ClockedChorusReferenceRegions.inc"
#include "../amps/AmpFarLiteralReference.hpp"
#endif
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::clocked_reference;
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: helper PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed corpus");
#ifdef CLOCKED_CHORUS_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],clockedChorusRegions,std::size(clockedChorusRegions));
    reloaded::oracle::AmpFarLiteralReference far(argv[1]);
#endif
    std::ofstream out(argv[3],std::ios::binary);std::uint64_t snapshots=0,contextBlocks=0,resyncBlocks=0,rebases=0;
    std::map<unsigned,std::uint64_t> scenarios;
    for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)){
        Case c;std::memcpy(&c,corpus.data()+at,sizeof(c));
        auto& s=c.chorus;auto& clock=c.clock;
        if(!c.blocks||c.blocks>maxBlocks||c.scenario>11||s.algorithm>1||s.mixMode>1||s.sampleRate!=48000.f||clock.sampleRate!=s.sampleRate||clock.freeHertz!=s.frequency||clock.timer.offsetFrames!=int(s.clockSamples)||clock.synced>1||clock.periodTicks<2000||clock.periodTicks>288000||s.clockSamples>0x00ffffffu)
            throw std::runtime_error("State bounds refused");
        for(unsigned i=0;i<4;++i)if(s.delay.capacities[i]!=4096||s.delay.cursors[i]>=4096)throw std::runtime_error("Ring bounds refused");
#ifdef CLOCKED_CHORUS_REFERENCE_X86
        OriginalChorus original(s,clock);
#endif
        for(unsigned i=0;i<c.blocks;++i){
            const auto& step=c.steps[i];
            if(step.hasContext>1||step.source.playing>1||step.source.resync>1||!std::isfinite(step.source.seconds)||std::fabs(step.source.seconds)>10000.||step.source.bpm<1.||step.source.bpm>1000.||std::llabs(step.source.quarterTicks)>100000000||step.nativeRate<0.f||step.nativeRate>1.f||step.intensity<0.f||step.intensity>1.f)
                throw std::runtime_error("Step bounds refused");
            for(auto v:step.audio)if(!std::isfinite(v)||std::fabs(v)>.5f)throw std::runtime_error("Audio bounds refused");
            struct GuardedAudio {std::array<std::uint64_t,4> front{{71,72,73,74}};std::array<float,32> samples;std::array<std::uint64_t,4> back{{81,82,83,84}};} guardedAudio;
            guardedAudio.samples=step.audio;auto& audio=guardedAudio.samples;const auto* source=step.hasContext?&step.source:nullptr;
            s.nativeRate=step.nativeRate;s.intensity=step.intensity;
            const auto before=clock.timer.offsetFrames;
#ifdef CLOCKED_CHORUS_REFERENCE_X86
            original.process(audio,source,step.nativeRate,step.intensity);original.read(s,clock);
#else
            const auto sourceCopy=step.source;
            processModChorusClockedBlock32(audio.data(),s,clock,source);
            if(std::memcmp(&step.source,&sourceCopy,sizeof(sourceCopy)))throw std::runtime_error("Native context modified");
#endif
            if(clock.timer.offsetFrames<before)++rebases;
            if(source){++contextBlocks;if(source->resync)++resyncBlocks;}
            if(guardedAudio.front!=std::array<std::uint64_t,4>{{71,72,73,74}}||guardedAudio.back!=std::array<std::uint64_t,4>{{81,82,83,84}})throw std::runtime_error("Audio canary");
            for(auto v:audio)if(!std::isfinite(v))throw std::runtime_error("Nonfinite output");
            writeSnapshot(out,c.id,i,step.marker,audio,s,clock);++snapshots;++scenarios[c.scenario];
        }
    }
    if(!out)throw std::runtime_error("Output write failure");
    std::cout<<"{\"cases\":"<<corpus.size()/sizeof(Case)<<",\"case_bytes\":"<<sizeof(Case)<<",\"chorus_bytes\":"<<sizeof(ModChorusState)<<",\"clock_semantic_bytes\":"<<clockBytes<<",\"snapshot_bytes\":"<<snapshotBytes<<",\"snapshots\":"<<snapshots<<",\"context_blocks\":"<<contextBlocks<<",\"resync_blocks\":"<<resyncBlocks<<",\"counter_rebases\":"<<rebases<<",\"scenario_blocks\":{";
    bool first=true;for(const auto& item:scenarios){if(!first)std::cout<<',';std::cout<<'"'<<item.first<<"\":"<<item.second;first=false;}
    std::cout<<"}}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
