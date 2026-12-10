#include "rf_th_core.h"
#include <cassert>
int main(){using namespace RfTh;Reading r;uint64_t w=0x5c910ff38ULL;assert(decode(w,false,r));assert(r.id==0x5c&&r.channel==2&&r.temp10==271&&r.humidity==56);assert(!decode(w^0x100,false,r));uint64_t neg=(w&~(0xfffULL<<12))|(0xfe4ULL<<12);assert(decode(neg,false,r)&&r.temp10==-28);Decoder d;assert(!d.pulse(500,4000,0,r));for(int j=0;j<3;j++){for(int i=35;i>=0;i--)assert(!d.pulse(500,((w>>i)&1)?2000:1000,100*j,r));assert(d.pulse(500,4000,100*j,r)==(j==2));}Stream s;unsigned n=0;uint8_t byte=0;int count=0;auto bit=[&](bool v){byte=(byte<<1)|v;if(++count==8){s.byte(byte,100,[&](Reading x){assert(x.id==0x5c);++n;});count=0;byte=0;}};auto pulse=[&](int low){for(int i=0;i<4;i++)bit(1);for(int i=0;i<low/125;i++)bit(0);};pulse(4000);for(int j=0;j<3;j++){for(int i=35;i>=0;i--)pulse((w>>i)&1?2000:1000);pulse(4000);}pulse(1000);for(int i=0;i<8;i++)bit(0);assert(n==1);TimedStream ts;uint32_t us=0;unsigned hits=0;auto edge=[&](bool v){ts.sample(v,us,us/1000,[&](Reading x){assert(x.id==0x5c);++hits;});};auto p=[&](int low){edge(true);us+=500;edge(false);us+=low;};p(4000);for(int j=0;j<3;j++){for(int i=35;i>=0;i--)p((w>>i)&1?2000:1000);p(4000);}edge(true);assert(hits==1);assert(decode(0xa61008f4dULL,false,r));assert(r.id==166&&r.channel==2&&r.temp10==8&&r.humidity==77&&r.battery==0); 
    // Synthetic reference vector reconstructed from the Quansheng display:
    // Nexus ID 166/A6, CH2, 6.0 C, RH 100%, low battery (normal mode).
    constexpr uint64_t reference=0xa6103cf64ULL;
    assert(decode(reference,false,r)&&r.protocol==Protocol::Nexus&&r.id==166&&r.channel==2&&r.temp10==60&&r.humidity==100&&r.battery==0);
    Decoder referenceDecoder;
    unsigned referenceHits=0;
    referenceDecoder.pulse(500,4000,0,r);
    for(int rep=0;rep<4;rep++){
        for(int bit=35;bit>=0;bit--)assert(!referenceDecoder.pulse(500,(reference>>bit)&1?2000:1000,100+rep*100,r));
        if(referenceDecoder.pulse(500,4000,100+rep*100,r)){
            assert(r.id==166&&r.temp10==60&&r.humidity==100&&r.battery==0);
            ++referenceHits;
        }
    }
    assert(referenceHits==1);
    PulseStream stream;unsigned captured=0;
    auto segment=[&](bool level,unsigned len){stream.segment(level,len,100,[&](Reading x){assert(x.id==166&&x.temp10==8&&x.humidity==77);++captured;});};
    auto pair=[&](unsigned gap){segment(true,500);segment(false,gap);};
    pair(4000);
    for(int repeat=0;repeat<3;repeat++){for(int i=35;i>=0;i--)pair((0xa61008f4dULL>>i)&1?2000:1000);pair(4000);}
    assert(captured==1);
    stream.reset();for(int i=0;i<80;i++)pair(200);assert(captured==1);
    // Real slicer may stretch high intervals; rising-to-rising period stays
    // intact. Inject 30 us opposite-level glitches and test both polarities.
    for(int inv=0;inv<2;inv++){
        PulseFilter clean;PulseStream p;unsigned seen=0;
        auto raw=[&](bool l,unsigned t){
            clean.segment(l^bool(inv),t,[&](bool a,unsigned d){
                p.segment(a^bool(inv),d,200,[&](Reading x){
                    assert(x.id==166&&x.channel==2&&x.temp10==8&&x.humidity==77);++seen;
                });
            });
        };
        auto pulse=[&](unsigned period){
            raw(true,420);raw(false,30);raw(true,450);
            raw(false,period-900);
        };
        pulse(4500);
        for(int rep=0;rep<4;rep++){
            for(int bit=35;bit>=0;bit--)pulse((0xa61008f4dULL>>bit)&1?2500:1500);
            pulse(4500);
        }
        pulse(1500);pulse(1500);
        assert(seen==1&&clean.glitches>100&&p.stats().frames>=3);
    }
    // A partial frame must not be joined to another capture after a loss.
    Decoder lost;lost.pulse(500,4000,0,r);
    for(int bit=35;bit>=20;bit--)lost.pulse(500,1000,1,r);
    lost.reset();
    for(int bit=19;bit>=0;bit--)assert(!lost.pulse(500,1000,2,r));
    assert(!lost.pulse(500,4000,3,r));
}
