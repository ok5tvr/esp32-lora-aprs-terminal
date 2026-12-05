#pragma once
#include <stdint.h>
#include <stddef.h>
// Fast-hop/max-hold approach from rdzTTGOsonde Scanner.cpp and SX1278FSK.cpp.
// Hansi Reiser DL9RDZ, GPL-2.0-or-later; candidate selection and tests are new.
namespace Sonde::RdzScan {
constexpr uint32_t StartHz=400000000, EndHz=406000000, StepHz=2500;
constexpr size_t Channels=(EndHz-StartHz)/StepHz+1;
constexpr size_t BinWidth=10, Bins=(Channels+BinWidth-1)/BinWidth;
constexpr unsigned Passes=3, Capacity=8;
constexpr uint32_t SeparationHz=25000;
constexpr uint32_t CursorStepKHz=5;
constexpr uint32_t clampCursor(int64_t khz){return khz<400000?400000:khz>406000?406000:uint32_t(khz);}
constexpr uint32_t moveCursor(uint32_t khz,int steps){return clampCursor(int64_t(khz)+int64_t(steps)*CursorStepKHz);}
constexpr size_t cursorChannel(uint32_t khz){return size_t((uint64_t(clampCursor(khz)-400000)*1000+StepHz/2)/StepHz);}
constexpr uint32_t cursorAtPixel(int x,int width){return width<2?400000:clampCursor(400000+((int64_t(x<0?0:x>=width?width-1:x)*6000+(width-1)/2)/(width-1)));}
constexpr uint32_t VerifyMs=3000, VerifyHardLimitMs=4200;
enum class VerifyAction { Wait, Invert, ResumeSweep };
constexpr VerifyAction afterVerify(uint32_t elapsed,bool receiving,bool inverted){return elapsed<VerifyMs||(receiving&&elapsed<VerifyHardLimitMs)?VerifyAction::Wait:inverted?VerifyAction::ResumeSweep:VerifyAction::Invert;}
constexpr uint32_t frf(uint32_t hz){return uint32_t((uint64_t(hz)*524288ULL+16000000ULL)/32000000ULL);}
constexpr uint32_t hzAt(size_t i){return StartHz+uint32_t(i)*StepHz;}
struct Candidate{uint32_t khz=0;uint8_t raw=255;};
struct Result{uint8_t bins[Bins]{};uint8_t floorRaw=255;Candidate candidates[Capacity]{};unsigned count=0;};
struct Sweep {
    uint8_t peak[Channels]{};
    unsigned pass=0;
    size_t index=0;
    void reset(){for(auto& x:peak)x=255;pass=0;index=0;}
    bool done() const{return pass>=Passes;}
    unsigned progress() const{return unsigned((pass*Channels+index)*100/(Passes*Channels));}
    uint32_t frequency() const{return hzAt(index<Channels?index:Channels-1);}
    bool sample(uint8_t raw){
        if(done())return false;
        if(raw<peak[index])peak[index]=raw;
        if(++index==Channels){index=0;++pass;return true;}
        return false;
    }
    void summarize(Result& out) const {
        out=Result{};
        uint16_t hist[256]{};
        for(auto raw:peak)++hist[raw];
        unsigned total=0;
        for(unsigned i=0;i<256;i++){total+=hist[i];if(total>=((Channels+1)/2)){out.floorRaw=uint8_t(i);break;}}
        for(size_t b=0;b<Bins;b++){
            uint8_t best=255;
            for(size_t j=b*BinWidth;j<Channels&&j<(b+1)*BinWidth;j++)if(peak[j]<best)best=peak[j];
            out.bins[b]=best;
        }
        // RSSI register is positive magnitude in half-dB units: smaller = stronger.
        // Require 6 dB above median max-hold floor, suppress adjacent duplicate peaks.
        for(unsigned k=0;k<Capacity;k++){
            size_t best=Channels;
            for(size_t i=0;i<Channels;i++){
                if(unsigned(peak[i])+12>out.floorRaw)continue;
                if(best<Channels&&peak[i]>=peak[best])continue;
                bool near=false;
                for(unsigned j=0;j<out.count;j++){
                    int64_t diff=int64_t(hzAt(i))-int64_t(out.candidates[j].khz)*1000;
                    if(diff>-int64_t(SeparationHz)&&diff<int64_t(SeparationHz)){near=true;break;}
                }
                if(!near)best=i;
            }
            if(best==Channels)break;
            // Center a locally flat/rounded maximum (within 2 dB of peak).
            size_t lo=best,hi=best;
            while(lo>0&&best-lo<4&&unsigned(peak[lo-1])<=unsigned(peak[best])+4)--lo;
            while(hi+1<Channels&&hi-best<4&&unsigned(peak[hi+1])<=unsigned(peak[best])+4)++hi;
            uint32_t center=(hzAt(lo)+hzAt(hi))/2;
            out.candidates[out.count++]={(center+500)/1000,peak[best]};
        }
    }
};
}
