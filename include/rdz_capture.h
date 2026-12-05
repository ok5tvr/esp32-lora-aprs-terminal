#pragma once
#include <stdint.h>
namespace Sonde::Rdz {
constexpr uint16_t payloadLength(bool extended){return extended?510:312;}
enum class Decision { Wait, Complete, Overrun, WrongLength, Timeout };
constexpr Decision decide(uint16_t used,uint16_t wanted,bool ready,bool empty,bool overrun,bool active,uint32_t idleMs){
    if(overrun)return Decision::Overrun;
    if(used>wanted||(used==wanted&&!empty))return Decision::WrongLength;
    if(ready&&empty)return used==wanted?Decision::Complete:Decision::WrongLength;
    if(active&&idleMs>=1000)return Decision::Timeout;
    return Decision::Wait;
}
}
