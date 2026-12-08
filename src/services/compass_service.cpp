#include "services/compass_service.h"
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include "board_pins.h"
namespace Services::MagCompass {
namespace {
View v;
Compass::Capture capture;
bool loaded=false,probed=false,filtered=false,txSeen=false;
uint32_t lastProbe=0,lastPoll=0,lastTx=0;
unsigned failures=0;
void load(){
    if(loaded)return;
    loaded=true;Preferences p;
    if(!p.begin("qmc5883p",false)){v.storageError=true;return;}
    if(p.isKey("cal")){
        Compass::Config c{};
        if(p.getBytesLength("cal")==sizeof(c)&&p.getBytes("cal",&c,sizeof(c))==sizeof(c)&&Compass::valid(c))v.config=c;
        else v.storageError=true;
    }
    p.end();
}
bool write(uint8_t reg,uint8_t val){
    Wire.beginTransmission(BoardPins::COMPASS_ADDRESS);
    Wire.write(reg);Wire.write(val);return Wire.endTransmission()==0;
}
bool read(uint8_t reg,uint8_t* dst,uint8_t n){
    Wire.beginTransmission(BoardPins::COMPASS_ADDRESS);Wire.write(reg);
    if(Wire.endTransmission(false)!=0)return false;
    if(Wire.requestFrom(uint8_t(BoardPins::COMPASS_ADDRESS),n)!=n){while(Wire.available())Wire.read();return false;}
    for(uint8_t i=0;i<n;i++)dst[i]=uint8_t(Wire.read());
    return true;
}
bool detect(){
    uint8_t id=0;
    // QST QMC5883P Rev E: identify, axis sign, set/reset on, +/-8 G,
    // normal mode at 50 Hz. Never reinitialize the shared Wire bus.
    return read(0x00,&id,1)&&id==Compass::ChipId&&write(0x0a,0x00)&&
        write(0x29,Compass::AxisConfig)&&write(0x0b,Compass::RangeConfig)&&write(0x0a,Compass::Normal50Hz);
}
void invalidate(){v.sampleValid=false;v.headingValid=false;filtered=false;}
void failure(){
    invalidate();
    if(++failures>=3){v.present=false;v.calibrating=false;v.samples=0;failures=0;}
    ++v.revision;
}
}
const View& view(){load();return v;}
bool usable(uint32_t now){return v.present&&v.headingValid&&!v.calibrating&&!v.txPaused&&uint32_t(now-v.lastSampleAt)<500;}
void update(uint32_t now,bool wanted,bool transmitting){
    if(transmitting){txSeen=true;lastTx=now;}
    v.txPaused=transmitting||(txSeen&&uint32_t(now-lastTx)<300);
    if(!wanted||v.txPaused){invalidate();return;}
    load();
    if(!v.present){
        if(probed&&uint32_t(now-lastProbe)<5000)return;
        probed=true;lastProbe=now;
        v.present=detect();failures=0;invalidate();++v.revision;
        if(!v.present)return;
        lastPoll=now;return;
    }
    if(uint32_t(now-lastPoll)<100)return;
    lastPoll=now;
    uint8_t status=0;
    if(!read(0x09,&status,1)){failure();return;}
    if(!(status&1)){
        if(status&2)invalidate();
        if(uint32_t(now-v.lastSampleAt)>=500)invalidate();
        return;
    }
    uint8_t b[6];
    if(!read(0x01,b,6)){failure();return;}
    failures=0;v.raw=Compass::decode(b);
    if((status&2)||Compass::saturated(v.raw)){invalidate();++v.revision;return;}
    v.sampleValid=true;v.lastSampleAt=now;
    if(v.calibrating){capture.add(v.raw);v.samples=capture.samples;v.headingValid=false;filtered=false;++v.revision;return;}
    auto h=Compass::calculate(v.raw,v.config);v.relativeField=h.relativeField;
    v.headingValid=h.valid;
    if(h.valid){
        v.heading=filtered?Compass::smooth(v.heading,h.trueDegrees):h.trueDegrees;
        v.magnetic=Compass::normalize(v.heading-v.config.declinationTenths/10.0);filtered=true;
    }else filtered=false;
    ++v.revision;
}
bool startCalibration(){
    load();if(!v.present||v.txPaused)return false;
    capture=Compass::Capture{};v.samples=0;v.calibrating=true;v.headingValid=false;filtered=false;++v.revision;return true;
}
bool saveSettings(){
    load();Preferences p;bool ok=false;
    if(p.begin("qmc5883p",false)){ok=p.putBytes("cal",&v.config,sizeof(v.config))==sizeof(v.config);p.end();}
    v.storageError=!ok;++v.revision;return ok;
}
bool finishCalibration(){
    if(!v.calibrating)return false;
    auto c=v.config;if(!capture.finish(c))return false;
    v.config=c;v.calibrating=false;invalidate();++v.revision;
    return saveSettings();
}
void cancelCalibration(){v.calibrating=false;v.samples=0;invalidate();++v.revision;}
void adjustOffset(int tenths){
    load();int n=int(v.config.offsetTenths)+tenths;
    if(n>1800)n-=3600;if(n< -1800)n+=3600;
    v.config.offsetTenths=int16_t(n);invalidate();++v.revision;
}
void adjustDeclination(int tenths){
    load();v.config.declinationTenths=int16_t(std::max(-900,std::min(900,int(v.config.declinationTenths)+tenths)));
    invalidate();++v.revision;
}
void reverseDirection(){load();v.config.reverse^=1;invalidate();++v.revision;}
}
