#include "rdz_scan.h"
#include <cassert>
using namespace Sonde::RdzScan;
int main(){
    static_assert(Channels==2401&&Bins==241);
    static_assert(moveCursor(401100,1)==401105&&moveCursor(401100,-1)==401095);
    static_assert(moveCursor(400000,-1)==400000&&moveCursor(406000,1)==406000);
    static_assert(cursorAtPixel(0,301)==400000&&cursorAtPixel(300,301)==406000);
    static_assert(cursorAtPixel(55,301)==401100&&cursorChannel(401100)==440);
    static_assert(afterVerify(2999,false,false)==VerifyAction::Wait);
    static_assert(afterVerify(3000,false,false)==VerifyAction::Invert);
    static_assert(afterVerify(3000,true,true)==VerifyAction::Wait);
    static_assert(afterVerify(4200,true,true)==VerifyAction::ResumeSweep);
    static_assert(frf(400000000)==0x640000);
    static_assert(frf(406000000)==6651904);
    Sweep s;s.reset();assert(s.frequency()==StartHz&&s.progress()==0);
    Result r;
    for(unsigned p=0;p<Passes;p++)for(size_t i=0;i<Channels;i++){
        uint8_t raw=220;
        if(p==1&&i>=438&&i<=442)raw=160;
        if(p==2&&i==1520)raw=180;
        if(i==100)raw=215;
        assert(s.sample(raw)==(i==Channels-1));
    }
    assert(s.done()&&s.progress()==100);assert(!s.sample(0));s.summarize(r);
    assert(r.floorRaw==220&&r.count==2);
    assert(r.candidates[0].khz==401100&&r.candidates[0].raw==160);
    assert(r.candidates[1].khz==403800&&r.candidates[1].raw==180);
    assert(r.bins[44]==160);
    s.reset();for(unsigned p=0;p<Passes;p++)for(size_t i=0;i<Channels;i++)s.sample(230);s.summarize(r);assert(r.count==0);
    s.reset();for(unsigned p=0;p<Passes;p++)for(size_t i=0;i<Channels;i++)s.sample(i==Channels-1?150:230);s.summarize(r);assert(r.count==1&&r.candidates[0].khz==406000);
}
