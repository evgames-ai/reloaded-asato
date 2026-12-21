// Executes only the bounded, call-free data-scatter loader 0x14061eeb0.
// No PE loader, constructors, allocation imports or startup are executed.
#include "../../../ReviewedPeImage.hpp"
#include <array>
#include <cstring>
#include <iostream>

int main(int argc,char** argv) {
    try {
        if(argc!=3)throw std::runtime_error("Expected PE output");
        const reloaded::oracle::Region regions[]{
            {0x14061eeb0,2891,true},{0x145a49040,0x800,false},{0x1459a6d08,64,false}
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        alignas(32) std::array<std::uint32_t,596> arena;
        arena.fill(0x7fa12345u);
        std::array<std::uint8_t,0xa0> descriptor{};
        for(const auto& x:std::array<std::array<unsigned,2>,11>{{
             {{0x20,0}},{{0x28,0xc0}},{{0x40,0x240}},{{0x48,0x3c0}},
             {{0x60,0x540}},{{0x68,0x5b0}},{{0x70,0x650}},{{0x78,0x750}},
             {{0x80,0x790}},{{0x88,0x7d0}},{{0,0}} }}) {
            const auto* p=reinterpret_cast<const std::uint8_t*>(arena.data())+x[1];
            std::memcpy(descriptor.data()+x[0],&p,8);
        }
        using Loader=void(__attribute__((ms_abi)) *)(void*,void*);
        reinterpret_cast<Loader>(0x14061eeb0)(nullptr,descriptor.data());
        std::ofstream out(argv[2],std::ios::binary);
        out.write(reinterpret_cast<const char*>(arena.data()),sizeof(arena));
        if(!out)throw std::runtime_error("Write failed");
        std::cout<<"596 words; loader only\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
