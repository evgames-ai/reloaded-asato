#include "RecoveredTuner.hpp"
#include "TunerCase.hpp"
#include "TunerRawView.hpp"
#include "../ReviewedPeImage.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>

int main(int argc,char** argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: TunerReference PE mode corpus output");
        const std::string mode=argv[2];
        const auto input=reloaded::oracle::readFile(argv[3]);
#ifdef TUNER_REFERENCE_X86
        // Reviewed pure positive-input log2 route. Error/errno paths are not
        // mapped or invoked. Read-only pages precede RX pages during finalizing.
        static constexpr reloaded::oracle::Region regions[]{
            {0x145309e90,44,false},{0x145cdfacc,4,false},{0x145cdfba0,4,false},{0x145cdfc78,4,false},
            {0x145ce1330,32,false},{0x145ce1340,16,false},{0x145cdf000,0x2400,false},
            {0x14530bdc8,48,false},{0x145ce0658,8,false},{0x145ce10b0,16,false},
            {0x141642c94,399,true},{0x141642e24,8,true},
            {0x141654200,138,true},{0x14165963c,203,true},
            {0x142182100,278,true},{0x142182220,918,true},{0x1421825c0,3412,true},
            {0x1403e9550,9,true},{0x1403e9630,11,true},
            {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
            {0x1406174e0,92,true},{0x140617540,92,true},{0x1406175a0,17,true},{0x1406175c0,595,true},
            {0x142188300,544,true},{0x140581f40,382,true},{0x14057ed70,136,true},
            {0x1416429a8,100,true},{0x1416464b0,73,true},
            {0x142193f14,577,true}
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream out(argv[4],std::ios::binary);
        if(mode=="log"){
            if(input.size()%4)throw std::runtime_error("Bad log corpus");
            for(std::size_t at=0;at<input.size();at+=4){
                float value;std::memcpy(&value,input.data()+at,4);
                if(!(value>0.f)||!std::isfinite(value))throw std::runtime_error("Only positive finite log inputs are reviewed");
#ifdef TUNER_REFERENCE_X86
                using Fn=float(__attribute__((ms_abi))*)(float);
                const float result=reinterpret_cast<Fn>(0x141642e24)(value);
#else
                const float result=reloaded::dsp::tuner::tunerLog2(value);
#endif
                out.write(reinterpret_cast<const char*>(&result),4);
            }
        }else{
            using namespace reloaded::dsp::tuner;
            if(mode!="note"&&mode!="interpolate"&&mode!="detector"&&mode!="processor")throw std::runtime_error("Unknown mode");
            std::size_t at=0;
            const auto read=[&](auto& value){if(sizeof(value)>input.size()-at)throw std::runtime_error("Truncated corpus");std::memcpy(&value,input.data()+at,sizeof(value));at+=sizeof(value);};
            const auto write=[&](const auto& value){out.write(reinterpret_cast<const char*>(&value),sizeof(value));};
            std::uint32_t magic,records;read(magic);read(records);if(magic!=tunerCorpusMagic||records>2048)throw std::runtime_error("Bad corpus header");
            for(unsigned record=0;record<records;++record){
                TunerCaseHeader packet{};read(packet);auto& state=packet.state;
                if(packet.blocks>4096)throw std::runtime_error("Block count refused");
                TunerRawProcessor raw{};
#ifdef TUNER_REFERENCE_X86
                writeTunerProcessor(raw,state);
#endif
                for(unsigned block=0;block<packet.blocks;++block){
                    TunerBlock frame{};read(frame);
                    if(mode=="processor"){
                        setTunerControls(frame.controls,state);
#ifdef TUNER_REFERENCE_X86
                        for(unsigned i=0;i<3;++i){float v;if(reloaded::dsp::amps::advanceAmpParameterBlock(state.parameters[i],v)){
                            const std::uint64_t callbacks[]{0x1406174e0,0x140617540,0x1406175a0};
                            using Setter=void(__attribute__((ms_abi))*)(void*,float);
                            reinterpret_cast<Setter>(callbacks[i])(raw.data(),v);
                            if(i==0)state.controls.enabled=v;else if(i==1)state.controls.mute=v;else state.controls.referenceFrequency=v;
                        }}
                        float* channel=frame.audio.data();using Process=void(__attribute__((ms_abi))*)(void*,float**);
                        if(std::getenv("TUNER_TRACE"))std::cerr<<"before "<<record<<' '<<block<<" period="<<state.detector.core.period<<" age="<<state.detector.core.age<<" ref="<<rawGet<float>(raw.data(),0x1ec)<<" freq="<<rawGet<float>(raw.data(),0x1d0)<<" mute="<<int(raw[0xe0])<<'\n';
                        reinterpret_cast<Process>(0x1406175c0)(raw.data(),&channel);readTunerProcessor(raw,state);
#else
                        processTunerBlock32(frame.audio.data(),state);
#endif
                    }else{
#ifdef TUNER_REFERENCE_X86
                        auto* detector=raw.data()+0xe8;
                        if(mode=="note"){
                            using Fn=void(__attribute__((ms_abi))*)(void*,float);reinterpret_cast<Fn>(0x142182220)(detector,frame.audio[0]);
                        }else if(mode=="interpolate"){
                            using Fn=float(__attribute__((ms_abi))*)(void*,std::uint32_t);frame.audio[0]=reinterpret_cast<Fn>(0x142182100)(detector,frame.count);
                        }else{
                            if(frame.count>32)throw std::runtime_error("Detector input bound refused");
                            using Fn=void(__attribute__((ms_abi))*)(void*,const float*,std::uint32_t);reinterpret_cast<Fn>(0x1421825c0)(detector,frame.audio.data(),frame.count);
                        }
                        readTunerDetector(detector,state.detector);
#else
                        if(mode=="note")updateTunerNote(frame.audio[0],state.detector);
                        else if(mode=="interpolate")frame.audio[0]=interpolateTunerPeriod(frame.count,state.detector);
                        else processTunerDetector(frame.audio.data(),frame.count,state.detector);
#endif
                    }
                    write(frame.audio);write(state.snapshot);
                    out.write(reinterpret_cast<const char*>(&state.detector.core),0x148);
                    write(state.filterHistory);write(state.muteGain);write(state.publicationCounter);
                }
                write(state);
            }
            if(at!=input.size())throw std::runtime_error("Trailing corpus bytes");
        }
        if(!out)throw std::runtime_error("Output failed");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
