#define main reusedFFTReferenceMain
#include "CustomFFTReference.cpp"
#undef main
#include <random>
struct PreparationHeader {std::uint32_t frames,padding;double rate;};
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
#ifdef CAB_REFERENCE_X86
    std::vector<reloaded::oracle::Region> all(std::begin(customMathRegions),std::end(customMathRegions));
    all.insert(all.end(),std::begin(fftRegions),std::end(fftRegions));
    all.push_back({0x142193090,1279,true});all.push_back({0x145ce34f0,0xec0,false});
    reloaded::oracle::ReviewedPeImage image(argv[1],all.data(),all.size());
#endif
    std::ofstream out(argv[3],std::ios::binary);std::size_t at=0;
    while(at<corpus.size()){
        if(corpus.size()-at<sizeof(PreparationHeader))throw std::runtime_error("Preparation header truncated");
        PreparationHeader h;std::memcpy(&h,corpus.data()+at,sizeof(h));at+=sizeof(h);
        if(h.frames<2||h.frames>48001||h.rate<16000.||h.rate>192000.)throw std::runtime_error("Preparation domain rejected");
        const std::size_t bytes=h.frames*4;if(corpus.size()-at<bytes)throw std::runtime_error("Preparation samples truncated");
        std::vector<float> input(h.frames);std::memcpy(input.data(),corpus.data()+at,bytes);at+=bytes;
        for(float v:input)if(!std::isfinite(v)||std::fabs(v)>16.f)throw std::runtime_error("Invalid preparation input");
        std::array<float,1024> result;result.fill(-17.f);reloaded::dsp::cab::CustomIRPreparationInfo info{};
        const std::uint32_t accepted=reloaded::dsp::cab::prepareCustomImpulse48k(input.data(),input.size(),h.rate,result,&info)?1u:0u;
        out.write(reinterpret_cast<const char*>(&accepted),4);out.write(reinterpret_cast<const char*>(&info),sizeof(info));
        out.write(reinterpret_cast<const char*>(result.data()),sizeof(result));
    }
    if(!out)throw std::runtime_error("Preparation output failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
