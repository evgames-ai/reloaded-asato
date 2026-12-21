#include "../RecoveredTapePrimitives.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef TAPE_READER_X86
#include "../../../ReviewedPeImage.hpp"
extern "C" void runTapeReaderFragment(reloaded::dsp::timefx::tape::TapeFractionalReader*,float*);
extern "C" void finishTapeReaderFragment();
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T>void read(std::istream& in,T& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));if(!in)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream& out,const T& v){out.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!out)throw std::runtime_error("Output error");}
struct Packet {
    TapeFractionalReader reader;
    TapeRingDescriptor ring;
    std::array<float,4096> samples;
    std::array<float,32> audio;
};
struct GuardedPacket {
    std::array<std::uint8_t,64> before;
    Packet p;
    std::array<std::uint8_t,64> after;
    GuardedPacket(){before.fill(0xa5);after.fill(0x5a);}
    void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Reader canary changed");}
};
static_assert(sizeof(Packet)==16584);
void validate(const Packet& p){
    const auto& s=p.reader;
    if(p.ring.size!=4096 || p.ring.writeIndex<0 || p.ring.writeIndex>=4096
       || !(s.sampleRate>=8000 && s.sampleRate<=96000 && s.targetMilliseconds>=16 && s.targetMilliseconds<=32
            && s.currentMilliseconds>=16 && s.currentMilliseconds<=32
            && s.lastMilliseconds>=15 && s.lastMilliseconds<=33
            && s.upCoefficient>=0 && s.upCoefficient<=1 && s.downCoefficient>=0 && s.downCoefficient<=1))
        throw std::runtime_error("Reader outside reviewed domain");
    for(float x:p.samples)if(!std::isfinite(x))throw std::runtime_error("Nonfinite ring");
}
}
int main(int argc,char** argv){try{
if(argc!=4)throw std::runtime_error("Usage: reader PE cases output");
#ifdef TAPE_READER_X86
const reloaded::oracle::Region regions[]{
 {0x14061e840,0x11c,true},{0x1403e9550,9,true},{0x1416429a8,100,true},{0x141642a0c,100,true},
 {0x1416464b0,73,true},{0x145ce1330,16,false}
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
// These bytes are harness code outside the copied original interval. An
// absolute jump resumes the thunk without placing a return in Win shadow space.
const auto page=std::uintptr_t(sysconf(_SC_PAGESIZE));
const auto start=std::uintptr_t(0x14061e95c)&~(page-1);
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Cannot append fragment boundary");
std::array<std::uint8_t,12> exitStub{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
const auto continuation=reinterpret_cast<std::uintptr_t>(&finishTapeReaderFragment);
std::memcpy(exitStub.data()+2,&continuation,8);
std::memcpy(reinterpret_cast<void*>(0x14061e95c),exitStub.data(),exitStub.size());
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Cannot finalize fragment boundary");
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);
std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','R','D','R','1'})throw std::runtime_error("Bad reader magic");
std::uint32_t cases;read(in,cases);if(cases>4096)throw std::runtime_error("Case count refused");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){GuardedPacket g;auto& p=g.p;read(in,p);validate(p);p.reader.ring=&p.ring;p.ring.samples=p.samples.data();
#ifdef TAPE_READER_X86
runTapeReaderFragment(&p.reader,p.audio.data());
#else
readTapeHeadBlock32(p.audio.data(),p.reader);
#endif
g.check();validate(p);p.reader.ring=nullptr;p.ring.samples=nullptr;write(out,p);
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing reader bytes");std::cerr<<"cases="<<cases<<" canaries=unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
