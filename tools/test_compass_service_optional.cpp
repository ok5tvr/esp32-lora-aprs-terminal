#include "Wire.h"
#include "services/compass_service.h"
#include <cassert>
FakeWire Wire;
int main(){
    using namespace Services::MagCompass;
    update(0,false,false);
    assert(Wire.transmissions==0&&!usable(0));
    // Open compass / navigation. NACK must leave service absent and non-fatal.
    update(100,true,false);
    assert(Wire.transmissions==1&&!view().present&&!usable(100));
    assert(!startCalibration());
    update(1000,true,false);
    assert(Wire.transmissions==1);
    update(5100,true,false);
    assert(Wire.transmissions==2&&!view().present);
    // Wrong chip ID must not configure the device.
    Wire.present=true;Wire.chipId=0;
    update(10100,true,false);
    assert(Wire.transmissions==3&&!view().present);
    Wire.chipId=0x80;
    update(15100,true,false);
    assert(view().present&&!usable(15100));
    update(15200,true,false);
    assert(view().sampleValid&&!usable(15200));
    Wire.present=false;
    update(15300,true,false);
    assert(!view().sampleValid&&!usable(15300));
    update(15400,true,false);
    update(15500,true,false);
    assert(!view().present&&!usable(15500)&&!startCalibration());
    unsigned before=Wire.transmissions;
    update(25000,false,false);
    assert(Wire.transmissions==before);
}
