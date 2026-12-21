#include "RecoveredPresetKey.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#ifdef PRESET_KEY_REFERENCE_X86
#include "../../../dsp/ReviewedPeImage.hpp"
#endif
namespace {
std::uint32_t random(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
void append(std::string& s,std::uint32_t c){if(c<128)s+=char(c);else if(c<2048){s+=char(0xc0|(c>>6));s+=char(0x80|(c&63));}else if(c<65536){s+=char(0xe0|(c>>12));s+=char(0x80|((c>>6)&63));s+=char(0x80|(c&63));}else{s+=char(0xf0|(c>>18));s+=char(0x80|((c>>12)&63));s+=char(0x80|((c>>6)&63));s+=char(0x80|(c&63));}}
}
int main(int argc,char** argv){try{if(argc!=3)throw std::runtime_error("PE output");
#ifdef PRESET_KEY_REFERENCE_X86
 const reloaded::oracle::Region regions[]{{0x1403e0390,138,true}};reloaded::oracle::ReviewedPeImage image(argv[1],regions,1);using Hash=std::uint64_t(__attribute__((ms_abi))*)(const char*);
#endif
 std::ofstream out(argv[2],std::ios::binary);unsigned values=0;const auto emit=[&](const std::string& s){
#ifdef PRESET_KEY_REFERENCE_X86
  const auto key=reinterpret_cast<Hash>(0x1403e0390)(s.c_str());
#else
  const auto key=reloaded::midi::storage::originalPresetPathKeyUtf8(s.c_str());
#endif
  const std::uint32_t n=unsigned(s.size());out.write(reinterpret_cast<const char*>(&n),4);out.write(s.data(),n);out.write(reinterpret_cast<const char*>(&key),8);++values;
 };
 for(const auto* s:{"","abc","C:\\ProgramData\\Neural DSP\\Archetype Mateus Asato\\Default.xml","c:\\ProgramData\\Neural DSP\\Archetype Mateus Asato\\Default.xml","C:/ProgramData/Neural DSP/Archetype Mateus Asato/Default.xml","/Users/example/Library/Audio/Presets/Default.xml",u8"C:\\Presets\\São João\\Som limpo.xml",u8"C:\\音色\\🎸.xml"})emit(s);
 std::uint32_t seed=0x8f721a35;
 for(unsigned i=0;i<32768;++i){std::string s="C:\\";const auto size=1+random(seed)%64;
  for(unsigned j=0;j<size;++j){auto c=1+random(seed)%0x10ffff;if(c>=0xd800&&c<=0xdfff)c='?';append(s,c);}s+=".xml";emit(s);
 }
 for(unsigned i=0;i<8192;++i){std::string s;const auto size=random(seed)%256;for(unsigned j=0;j<size;++j)s+=char(1+random(seed)%255);emit(s);}
 if(!out)throw std::runtime_error("Output");std::cout<<"values="<<values<<" original_hash_path_key_leaf_only\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
