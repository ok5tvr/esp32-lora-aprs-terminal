#include "sonde/rdz/rdz_rs41.h"
#include "sonde/third_party/rs_ecc.h"
#include <cassert>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <initializer_list>
static uint16_t crc(const uint8_t* p,int n){uint16_t c=0xffff;for(int i=0;i<n;i++){c^=uint16_t(p[i])<<8;for(int j=0;j<8;j++)c=uint16_t((c<<1)^((c&0x8000)?0x1021:0));}return c;}
static void put32(uint8_t* p,int32_t n){for(int i=0;i<4;i++)p[i]=uint8_t(uint32_t(n)>>(8*i));}
static void block(uint8_t* f,int& p,uint8_t id,const uint8_t* d,int n){f[p++]=id;f[p++]=uint8_t(n);memcpy(f+p,d,n);p+=n;uint16_t c=crc(d,n);f[p++]=uint8_t(c);f[p++]=uint8_t(c>>8);}
static void encode(uint8_t* f,int len){uint8_t cw[2][RS_N]{};for(int i=56;i<len;i++)cw[(i-56)&1][24+(i-56)/2]=f[i];for(int c=0;c<2;c++){rs_encode(cw[c]);memcpy(f+8+c*24,cw[c],24);}}
static void fixture(uint8_t* f,int len,bool goodId=true){memset(f,0,518);f[56]=len==320?0x0f:0xf0;int p=57;uint8_t id[40]{};id[0]=42;memcpy(id+2,"T1234567",8);id[10]=29;id[23]=4;block(f,p,0x79,id,40);if(!goodId)f[60]^=1;uint8_t gps[21]{};put32(gps,637913700);gps[18]=8;block(f,p,0x7b,gps,21);uint8_t ptu[27]{};ptu[0]=123;block(f,p,0x7f,ptu,27);encode(f,len);}
// Damage parity in one interleaved codeword; retain a correctable GPS
// error in the other. The fixed lane must still contribute to the fix.
static void testWeakFrame(int len, bool inverted) {
    constexpr int firstGpsByte = 57 + 44 + 2;
    uint8_t frame[RS41_EXT_LEN]{}, raw[RS41_EXT_LEN]{};
    Rs41Result result{};
    fixture(frame, len);
    rs41_frame_to_raw(frame, len, raw);
    if (inverted) for (int i = 8; i < len; ++i) raw[i] ^= 0xff;
    auto decode = [&] { return Sonde::Rdz::decode(raw+8, len-8, inverted, result); };
    for (int i = 0; i < 13; ++i) raw[8+i] ^= uint8_t(i+1);
    raw[firstGpsByte] ^= 0x10; // odd lane can repair this byte
    assert(decode() && !result.eccOk && result.ecc1 == -1 && result.ecc2 == 1);
    assert(result.frameCrcOk && !strcmp(result.id,"T1234567"));
    assert(result.gpsCrcOk && result.gpsValid && fabs(result.alt-1000) < 0.1);
    assert(!result.ptuCrcOk);
    raw[60] ^= 1; // corrupt identity in the uncorrectable lane
    assert(!decode());
    raw[60] ^= 1;
    raw[firstGpsByte+1] ^= 1; // corrupt GPS in the uncorrectable lane
    assert(!decode());
    raw[firstGpsByte+1] ^= 1;
    raw[58] ^= 1; // damaged status length, outside the payload CRC
    assert(!decode());
    fixture(frame, len);
    frame[firstGpsByte+18] = 2; // valid CRC but insufficient satellites
    uint16_t checksum = crc(frame+firstGpsByte,21);
    frame[firstGpsByte+21] = uint8_t(checksum);
    frame[firstGpsByte+22] = uint8_t(checksum >> 8);
    encode(frame,len);
    rs41_frame_to_raw(frame,len,raw);
    if (inverted) for (int i = 8; i < len; ++i) raw[i] ^= 0xff;
    for (int i = 0; i < 13; ++i) raw[8+i] ^= uint8_t(i+1);
    assert(!decode());
}

int main(){rs_init();assert(Sonde::Rdz::init());for(int len:{320,518}){testWeakFrame(len,false);testWeakFrame(len,true);uint8_t f[518]{},raw[518]{};Rs41Result d{};fixture(f,len);rs41_frame_to_raw(f,len,raw);assert(Sonde::Rdz::decode(raw+8,len-8,false,d));assert(d.eccOk&&d.ecc1==0&&d.ecc2==0&&d.frameNb==42&&strcmp(d.id,"T1234567")==0);assert(d.gpsValid&&d.numSV==8&&fabs(d.alt-1000)<0.1);assert(d.ptuCrcOk&&d.meas[0]==123);for(int i=0;i<12;i++){raw[56+2*i]^=uint8_t(i+1);raw[57+2*i]^=uint8_t(i+1);}assert(Sonde::Rdz::decode(raw+8,len-8,false,d));assert(d.ecc1==12&&d.ecc2==12);for(int i=8;i<len;i++)raw[i]=uint8_t(~raw[i]);assert(Sonde::Rdz::decode(raw+8,len-8,true,d));fixture(f,len,false);rs41_frame_to_raw(f,len,raw);assert(!Sonde::Rdz::decode(raw+8,len-8,false,d));assert(d.eccOk&&!d.frameCrcOk);}Rs41Result d{};uint8_t bad[510]{};assert(!Sonde::Rdz::decode(bad,311,false,d));assert(!Sonde::Rdz::decode(bad,312,false,d));puts("PASS: RDZ RS41 standard/extended, ECC, polarity, CRC and GPS");}
