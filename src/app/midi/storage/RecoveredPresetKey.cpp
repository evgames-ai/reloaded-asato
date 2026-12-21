#include "RecoveredPresetKey.hpp"
namespace reloaded::midi::storage {
std::uint64_t originalPresetPathKeyUtf8(const char* input) noexcept {
    if(!input)return 0;
    const auto* p=reinterpret_cast<const unsigned char*>(input);std::uint64_t result=0;
    while(*p){std::uint32_t c=*p++;
        if(c&0x80u){unsigned mask=0x40,characters=0,bits=0x7f;
            while(c&mask){if(mask<=8)break;bits>>=1;++characters;mask>>=1;}
            c&=bits;
            while(characters--){const auto next=*p;if((next&0xc0u)!=0x80u)break;c=(c<<6)|(next&0x3fu);++p;}
        }
        result=result*101u+c;
    }
    return result;
}
}
