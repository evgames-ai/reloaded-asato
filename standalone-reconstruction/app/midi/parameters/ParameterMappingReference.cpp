#include "RecoveredMidiParameters.hpp"
#include "../../../dsp/ReviewedPeImage.hpp"
#include <array>
#include <cmath>
#include <iostream>
#ifdef MIDI_PARAMETERS_X86
#include <signal.h>
#include <sys/ucontext.h>
#endif

using namespace reloaded::midi::parameters;
struct Packet
{
    ParameterMapping mapping;
    float value;
    std::int32_t increment;
    std::uint32_t operation;
};
static_assert (sizeof (Packet) == 36);

#ifdef MIDI_PARAMETERS_X86
// Only math leaves and their constant tables. Allocating factories, model
// storage/notification queues, CRT error handling and OS code are not mapped.
static constexpr reloaded::oracle::Region regions[] {
    {0x14045f660,0x9f,true}, {0x14045f710,0x14d,true}, {0x14045f870,0x11a,true},
    {0x1418647d0,13,true}, {0x1418648b0,42,true}, {0x1418649a0,13,true}, {0x141864a80,55,true},
    {0x141864b60,5,true}, {0x141864bf0,32,true}, {0x141864ca0,10,true}, {0x141864d30,91,true},
    {0x141864f60,125,true}, {0x141865070,14,true}, {0x141865110,43,true},
    {0x1418651d0,32,true}, {0x141865280,40,true}, {0x141865330,32,true},
    {0x141862c20,13,true}, {0x141862d00,39,true}, {0x141862df0,42,true}, {0x141863040,32,true},
    {0x1418635b0,13,true},
    {0x141644c60,0x1b0,true}, {0x141644e10,0x10,true}, {0x141644e65,0x8f,true},
    {0x141644f00,0xac,true}, {0x141645120,0x3b,true}, {0x141645190,8,true}, {0x141645200,0x1a,true},
    {0x142194160,1014,true}, {0x142193990,679,true},
    {0x141642a0c,100,true}, {0x1416429a8,100,true}, {0x1416464b0,73,true},
    {0x142194558,101,true}, {0x1416463d8,213,true},
    {0x14530b4b4,0xd4,false}, {0x14530b580,257*8,false}, {0x145310e10,257*8,false},
    {0x145310c10,64*8,false}, {0x145311010,8,false},
    {0x14530bdc8,32,false}, {0x14530bde8,16,false},
    {0x145ce3710,0x260,false}, {0x14530f5c0,129*4,false},
    {0x145ce43c0,129*4,false}, {0x145ce45d0,129*4,false},
    {0x145cdfba0,4,false}, {0x145cdf7e0,4,false}, {0x145cdfa54,4,false},
    {0x145cdffc8,4,false}, {0x145ce1330,16,false}, {0x145ce062c,4,false}, {0x145cdf82c,4,false},
    {0x145ca73a0,32,false}, {0x145ca7ed0,32,false},
    {0x14624559c,4,false,true},
};

class Original
{
    alignas(16) std::array<std::uint8_t,0xe0> closure{}, normalizer{}, inverse{};
    alignas(16) std::array<std::uint8_t,0x180> property{};
    alignas(16) std::array<std::uint8_t,0x70> mappingObject{};
    alignas(16) std::array<std::uint8_t,16> incrementClosure{};
    ParameterKind kind;
    std::uint32_t enumCount;
    template<class T, std::size_t N> static void put (std::array<std::uint8_t,N>& storage, std::size_t offset, T value)
    {
        std::memcpy (storage.data() + offset, &value, sizeof value);
    }
    void range (std::array<std::uint8_t,0xe0>& object, const ParameterMapping& p)
    {
        const bool isEnum = p.kind == ParameterKind::enumeration;
        put (object,8,isEnum ? 0.0f : p.minimum);
        put (object,12,isEnum ? float (p.enumCount - 1) : p.maximum);
        put (object,16,isEnum ? 1.0f : p.step);
        put (object,20,p.kind == ParameterKind::continuous ? p.skew : 1.0f);
    }
    float leaf (std::uint64_t address, std::uint8_t* object, float value) const
    {
        using F = float (__attribute__((ms_abi)) *)(void*, const float*);
        return reinterpret_cast<F> (address) (object, &value);
    }
public:
    explicit Original (const ParameterMapping& p) : kind(p.kind), enumCount(p.enumCount)
    {
        range (closure,p); range (normalizer,p); range (inverse,p);
        if (kind == ParameterKind::enumeration) put (closure,8,float(enumCount-1));
        put (normalizer,0,std::uint64_t (0x145ca73a0));
        put (inverse,0,std::uint64_t (0x145ca7ed0));
        put (property,0x130,normalizer.data()); put (property,0x170,inverse.data());
        put (mappingObject,0x68,property.data()); put (incrementClosure,8,mappingObject.data());
    }
    float to (float x)
    {
        return leaf (kind==ParameterKind::continuous ? 0x1418647d0 : kind==ParameterKind::integer ? 0x1418649a0
            : kind==ParameterKind::boolean ? 0x141864b60 : 0x141864ca0,closure.data(),x);
    }
    float from (float x)
    {
        return leaf (kind==ParameterKind::continuous ? 0x1418648b0 : kind==ParameterKind::integer ? 0x141864a80
            : kind==ParameterKind::boolean ? 0x141864bf0 : 0x141864d30,closure.data(),x);
    }
    float legalize (float x)
    {
        // Actual enum wrapper has start0,endN-1,step1 and the same range leaf.
        return leaf (kind==ParameterKind::boolean ? 0x141863040
            : kind==ParameterKind::enumeration ? 0x1418635b0 : 0x141862c20,normalizer.data(),x);
    }
    float increment (float x, std::int32_t amount)
    {
        using F = float (__attribute__((ms_abi)) *)(void*,const float*,const std::int32_t*);
        const auto address = kind==ParameterKind::continuous ? 0x141864f60 : kind==ParameterKind::integer ? 0x141865070
            : kind==ParameterKind::boolean ? 0x141865110 : 0x141865280;
        auto* object = kind==ParameterKind::continuous ? incrementClosure.data() : closure.data();
        return legalize (reinterpret_cast<F> (address) (object,&x,&amount));
    }
    float toggle (float x)
    {
        return legalize (leaf (kind==ParameterKind::boolean ? 0x1418651d0 : 0x141865330,closure.data(),x));
    }
};
#endif

int main (int argc, char** argv)
{
    try
    {
#ifdef MIDI_PARAMETERS_X86
        struct sigaction action{};
        action.sa_flags=SA_SIGINFO;
        action.sa_sigaction=[](int signal,siginfo_t* info,void* context)
        {
            auto* u=static_cast<ucontext_t*>(context);
            std::fprintf(stderr,"signal %d address %p RIP %llx RCX %llx RDX %llx\n",signal,info->si_addr,
                u->uc_mcontext->__ss.__rip,u->uc_mcontext->__ss.__rcx,u->uc_mcontext->__ss.__rdx);
            std::_Exit(128+signal);
        };
        sigaction(SIGSEGV,&action,nullptr); sigaction(SIGBUS,&action,nullptr);
#endif
        if (argc!=4) throw std::runtime_error("Expected PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if (corpus.empty() || corpus.size()%sizeof(Packet)) throw std::runtime_error("Invalid mapping corpus");
#ifdef MIDI_PARAMETERS_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for (std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet))
        {
            Packet p;
            std::memcpy(&p,corpus.data()+offset,sizeof p);
            if (!isValidMapping(p.mapping) || !std::isfinite(p.value) || p.operation>5)
                throw std::runtime_error("Corpus outside mapping domain at " + std::to_string(offset/sizeof(Packet)));
            if (p.operation==5 && p.mapping.kind!=ParameterKind::boolean
                && !(p.mapping.kind==ParameterKind::enumeration && p.mapping.enumCount==2))
                throw std::runtime_error("Toggle outside installed callback domain");
            float result=0;
#ifdef MIDI_PARAMETERS_X86
            Original original(p.mapping);
            switch(p.operation)
            {
                case 0: result=original.to(p.value); break;
                case 1: result=original.from(p.value); break;
                case 2: result=original.legalize(p.value); break;
                case 3: result=original.legalize(original.from(p.value)); break;
                case 4: result=original.increment(p.value,p.increment); break;
                case 5: result=original.toggle(p.value); break;
            }
#else
            switch(p.operation)
            {
                case 0: result=toNormalized(p.mapping,p.value); break;
                case 1: result=fromNormalized(p.mapping,p.value); break;
                case 2: result=legalizeModelValue(p.mapping,p.value); break;
                case 3: if(!applyNormalized(p.mapping,p.value,result)) throw std::runtime_error("Normalized rejected"); break;
                case 4: if(!applyIncrement(p.mapping,p.value,p.increment,result)) throw std::runtime_error("Increment rejected"); break;
                case 5: if(!applyToggle(p.mapping,p.value,result)) throw std::runtime_error("Toggle rejected"); break;
            }
#endif
            output.write(reinterpret_cast<const char*>(&result),sizeof result);
        }
        if(!output) throw std::runtime_error("Output failed");
    }
    catch(const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
}
