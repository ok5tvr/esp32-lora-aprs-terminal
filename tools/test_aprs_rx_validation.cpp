#include "aprs_codec.h"
#include <cassert>
#include <cstring>
#include <initializer_list>
int main(){
    Aprs::ParsedFrame f;
    for(const char* bad:{"ZZaBPL-5>APRS:>status","OK0B-u>APRS:>test","F|BYL-5>APRS:>test","OK0BPL-5>APRS:bad","OK0BPL-5>APRS:!broken","OK0BPL-5>APRS:","OK0BPL-5>:>test","OK0BPL-5>APRS,,WIDE1-1:>test","OK0BPL-5>APRS,WIDE1-1,:>test","OK1ABC>APRS:}broken","OK1ABC>APRS:!9944.20N/01323.10E>bad","OK1ABC>APRS:!4944.20N?01323.10E>bad","OK1ABC>APRS:;LEADER   *092345zbroken","OK1ABC>APRS::OK1ABC-7 :bad{","OK1ABC>APRS:`short"}){
        assert(!Aprs::parseTnc2(bad,f));assert(!f.valid);
    }
    const unsigned char corrupt[]={'O','K','1','A','B','C','>','A','P','R','S',':','>',0,'x'};
    assert(!Aprs::parseTnc2(corrupt,sizeof(corrupt),f));
    for(const char* good:{"OK0BPL-5>APRS:>status","OK5TVR-17>APRS:!4944.20N/01323.10E>LoRa","OK1ABC>APRS::OK5TVR-15:hello{123","OK5WX-2>APRS:_07281430c180s010g020t068h50b10130","TEL1>APRS:T#123,001,002,003,004,005,10101010","IGATE>APRS,TCPIP*:}OK2AAA-5>APRS:!4900.00N/01400.00E>inner","OK1ABC>APRS,TCPIP*,qAC,T2SERVER:>status"}){
        assert(Aprs::parseTnc2(good,f));assert(f.valid);
    }
    assert(Aprs::parseTnc2("OK0BPL-5>APRS:>status",f)&&!f.hasPosition);
    Aprs::ParsedMessage m;assert(!Aprs::parseMessageTnc2("ZZaBPL-5>APRS::OK5TVR-15:hello",m));
}
