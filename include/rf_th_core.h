#pragma once
#include <cstdint>
namespace RfTh {
enum class Protocol : uint8_t {
    Nexus, Rubicson, Prologue, AuriolAhfl, Esperanza, InFactory, Vauno, Tx960,
    BresserSt1005h, GtWt02, AlectoV1, TfaTwin, AuriolAfw2, Tx141Th, Bresser3ch,
    AuriolHg02832, GtWt03, Emos, LaCrosseTx, Count
};
struct Reading {Protocol protocol=Protocol::Nexus;uint8_t id=0,channel=0;int16_t temp10=0;int humidity=-1,battery=-1;};
inline uint8_t crc8(const uint8_t* b){uint8_t c=0x6c;for(int i=0;i<5;i++){c^=b[i];for(int j=0;j<8;j++)c=uint8_t((c<<1)^((c&128)?0x31:0));}return c;}
inline int signed12(unsigned n){return (n&0x800)?int(n)-4096:int(n);}
inline bool decode(uint64_t w,bool slow,Reading& out){
    Reading v;unsigned h=w&255,t;
    if(slow){unsigned type=(w>>32)&15;if(type!=9&&type!=5)return false;v.protocol=Protocol::Prologue;v.id=(w>>24)&255;v.channel=((w>>20)&3)+1;t=(w>>8)&4095;v.humidity=h==204?-1:int(h);v.battery=((w>>23)&1);}
    else {if(((w>>8)&15)!=15)return false;v.id=(w>>28)&255;unsigned flags=(w>>24)&15;v.channel=(flags&3)+1;if(v.channel>3)return false;v.battery=(flags>>3)&1;t=(w>>12)&4095;uint8_t b[]={uint8_t(w>>28),uint8_t(w>>20),uint8_t(w>>12),0xf0,uint8_t(h)};if(!crc8(b)){v.protocol=Protocol::Rubicson;v.humidity=-1;}else{v.protocol=Protocol::Nexus;v.humidity=h?int(h):-1;}}
    v.temp10=signed12(t);if(v.temp10< -600||v.temp10>800||v.humidity>100)return false;out=v;return true;
}
struct PulseStats {
    uint32_t pairs=0,syncs=0,frames=0,matches=0;
};
class Decoder {
    uint64_t word=0,previous=0;
    unsigned bits=0,repeats=0;
    bool synced=false,previousValid=false;
    uint32_t last=0;
public:
    bool slow=false;
    PulseStats stats{};
    void reset(){word=previous=0;bits=repeats=0;synced=previousValid=false;last=0;}
    bool pulse(unsigned high,unsigned low,uint32_t now,Reading& out){
        // A data slicer may shift the falling edge by several hundred us.
        // Classify rise-to-rise periods rather than low duration alone.
        if(high<120||high>1250||low<150||low>13000){bits=0;synced=false;return false;}
        unsigned period=high+low;
        ++stats.pairs;
        const bool sync=slow?(period>=7000&&period<=12000):(period>=3450&&period<=5800);
        if(sync){
            ++stats.syncs;
            bool ok=false;
            if(synced&&(bits==36||bits==37)){
                ++stats.frames;
                if(previousValid&&word==previous&&uint32_t(now-last)<2000){++repeats;++stats.matches;}
                else repeats=1;
                previous=word;previousValid=true;last=now;
                if(repeats==(slow?4u:3u))ok=decode(word,slow,out);
            }
            word=0;bits=0;synced=true;return ok;
        }
        if(!synced)return false;
        int bit=-1;
        if(slow){
            if(period>=2000&&period<=3150)bit=0;
            else if(period>=3500&&period<=5350)bit=1;
        }else{
            if(period>=1120&&period<=1900)bit=0;
            else if(period>=2050&&period<=3050)bit=1;
        }
        // Some sensors transmit an additional trailing zero.
        if(bits==36&&bit==0){bits=37;return false;}
        if(bit<0||bits>=36){synced=false;bits=0;return false;}
        word=(word<<1)|unsigned(bit);++bits;return false;
    }
};
class PulseStream {
    unsigned high=0;
    Decoder fast,slow;
public:
    PulseStream(){slow.slow=true;}
    void reset(){high=0;fast.reset();slow.reset();}
    PulseStats stats()const{
        return {fast.stats.pairs+slow.stats.pairs,fast.stats.syncs+slow.stats.syncs,
                fast.stats.frames+slow.stats.frames,fast.stats.matches+slow.stats.matches};
    }
    template<class Emit> void segment(bool level,unsigned duration,uint32_t now,Emit emit){
        if(!duration)return;
        if(level){high=duration;return;}
        if(!high)return;
        Reading v;
        if(fast.pulse(high,duration,now,v))emit(v);
        if(slow.pulse(high,duration,now,v))emit(v);
        high=0;
    }
};
// Merge short opposite-polarity glitches into the surrounding same-level
// intervals. Preserve elapsed time; dropping a single edge would invert all
// subsequent pulse/gap pairs. Keep two pending segments for look-ahead.
class PulseFilter {
    struct Run{bool level=false;uint32_t us=0;};
    Run a{},b{};
    unsigned count=0;
public:
    uint32_t glitches=0;
    void reset(){count=0;a={};b={};}
    template<class Emit> void segment(bool level,uint32_t duration,Emit emit){
        if(!duration)return;
        Run c{level,duration};
        if(!count){a=c;count=1;return;}
        if(count==1){
            if(a.level==c.level)a.us+=c.us;
            else{b=c;count=2;}
            return;
        }
        if(b.level==c.level){b.us+=c.us;return;}
        if(a.level==c.level&&b.us<100){
            a.us+=b.us+c.us;b={};count=1;++glitches;return;
        }
        emit(a.level,a.us);a=b;b=c;
    }
};
// Timestamp-based OOK pulse decoder; no assumption of uniform sampling.
class TimedStream {
    bool started=false,level=false;uint32_t edge=0,high=0;
    Decoder fast,slow;
public:
    TimedStream(){slow.slow=true;}
    void reset(){started=false;high=0;fast.reset();slow.reset();}
    template<class Emit> void sample(bool value,uint32_t us,uint32_t ms,Emit emit){
        if(!started){started=true;level=value;edge=us;return;}
        if(value==level)return;
        uint32_t duration=us-edge;
        if(level)high=duration;
        else if(high){Reading v;if(fast.pulse(high,duration,ms,v))emit(v);if(slow.pulse(high,duration,ms,v))emit(v);}
        level=value;edge=us;
    }
};
class Stream {
    unsigned rate=8000;
    bool level=false,started=false;unsigned count=0,high=0;
    Decoder fast,slow;
public:
    Stream(){slow.slow=true;}
    void setRate(unsigned value){rate=value;reset();}
    void reset(){level=started=false;count=high=0;fast.reset();slow.reset();}
    template<class Emit> void byte(uint8_t b,uint32_t now,Emit emit){
        for(int i=7;i>=0;i--){bool bit=(b>>i)&1;if(!started){started=true;level=bit;count=1;continue;}
            if(bit==level){if(count<100000)++count;continue;}
            if(level)high=unsigned(uint64_t(count)*1000000/rate);else if(high){Reading v;if(fast.pulse(high,unsigned(uint64_t(count)*1000000/rate),now,v))emit(v);if(slow.pulse(high,unsigned(uint64_t(count)*1000000/rate),now,v))emit(v);}
            level=bit;count=1;
        }
    }
};
}
