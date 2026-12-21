#include "RecoveredMidiCore.hpp"

namespace reloaded::midi {
namespace {
struct Evaluation {bool handled=false,emits=false;Command command;};

Evaluation evaluate(const Route& route,const std::uint8_t* bytes,std::size_t size,
                    std::uint8_t threshold) noexcept {
    Evaluation result;
    const auto type=static_cast<std::uint32_t>(route.type);
    const unsigned status=bytes[0]&0xf0u;
    Command command;
    command.target=static_cast<std::uint32_t>(route.target);
    if(status==0x90&&size>=3&&bytes[2]!=0){
        const auto note=bytes[1];
        if(note!=route.data1&&(type!=11||note!=route.data2))return result;
        result.handled=true;result.emits=true;
        switch(type){
        case 10:command.type=CommandType::toggle;break;
        case 11:command.type=CommandType::increment;command.increment=note==route.data2?1:-1;break;
        case 12:command.value=1.f;break;
        case 13:command.value=route.value;break;
        case 14:command.type=CommandType::preset;command.target=route.target;break;
        case 15:command.type=CommandType::presetIncrement;command.target=0;command.increment=route.increment;break;
        case 16:command.type=CommandType::action;break;
        default:return Evaluation{};
        }
    }else if(size>=3&&(status==0x80||(status==0x90&&bytes[2]==0))){
        if(type!=12||bytes[1]!=route.data1)return result;
        result.handled=true;result.emits=true;command.value=0.f;
    }else if(status==0xb0&&size>=3){
        const auto controller=bytes[1],value=bytes[2];
        if(controller!=route.data1&&(type!=4||controller!=route.data2))return result;
        if(type<1||type>9)return result;
        result.handled=true;result.emits=true;
        const bool high=value>=threshold;
        switch(type){
        case 1:command.value=float(value)*0x1.020408p-7f;break;
        case 2:command.type=CommandType::increment;command.increment=int(value)-64;break;
        case 3:command.type=CommandType::toggle;result.emits=high;break;
        case 4:command.type=CommandType::increment;command.increment=controller==route.data1?-1:1;result.emits=high;break;
        case 5:command.value=high?1.f:0.f;break;
        case 6:command.value=route.value;result.emits=high;break;
        case 7:command.type=CommandType::preset;command.target=route.target;result.emits=high;break;
        case 8:command.type=CommandType::presetIncrement;command.target=0;command.increment=route.increment;result.emits=high;break;
        case 9:command.type=CommandType::action;result.emits=high;break;
        }
    }else if(status==0xc0&&size>=2){
        const auto program=bytes[1];
        if(program!=route.data1&&(type!=18||program!=route.data2))return result;
        result.handled=true;result.emits=true;
        switch(type){
        case 17:command.type=CommandType::toggle;break;
        case 18:command.type=CommandType::increment;command.increment=program==route.data1?-1:1;break;
        case 19:command.value=route.value;break;
        case 20:command.type=CommandType::preset;command.target=route.target;break;
        case 21:command.type=CommandType::presetIncrement;command.target=0;command.increment=route.increment;break;
        case 22:command.type=CommandType::action;break;
        default:return Evaluation{};
        }
    }
    result.command=command;return result;
}
}

DispatchResult dispatchMidiMessage(const Routing* routes,std::size_t routeCount,
    const std::uint8_t* bytes,std::size_t byteCount,const DispatchOptions& options,
    CommandSink sink,void* context) noexcept {
    DispatchResult result;
    if(!bytes||byteCount==0)return result;
    const unsigned status=bytes[0]&0xf0u;
    if(status!=0x80&&status!=0x90&&status!=0xb0&&status!=0xc0)return result;
    if(options.learnedMessage){result.handled=true;return result;}
    if(!routes)return result;
    const auto channel=bytes[0]&15u;
    for(std::size_t i=routeCount;i>0;--i){
        const auto& route=routes[i-1].route;
        if(!route.enabled||route.channel!=channel)continue;
        const auto evaluated=evaluate(route,bytes,byteCount,options.ccThreshold);
        if(!evaluated.handled)continue;
        result.handled=true;++result.matchedRoutes;
        if(evaluated.emits){++result.commandCount;if(sink)sink(context,evaluated.command);}
        if(!options.continueAfterHandled)break;
    }
    return result;
}
} // namespace reloaded::midi
