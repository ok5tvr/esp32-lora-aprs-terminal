// Adaptation of rdz_ttgo_sonde RX_FSK/src/RS41.cpp reedsolomon41,
// based on dxlAPRS. Copyright Hansi Reiser (DL9RDZ), Christian Rabler (OE5DXL).
// SPDX-License-Identifier: GPL-2.0-or-later
// Upstream: https://github.com/dl9rdz/rdz_ttgo_sonde/tree/c4a8220dbc50dccf6f78858be5af4bc18158f693
// Uses the upstream Phil Karn / Hannes Schmelzer LGPL Reed-Solomon decoder.
// The existing GPL-3.0-or-later RS41 block parser supplies our UI data model.
#include "rdz_rs41.h"
#include <cstring>
void *init_rs_char(int symsize,int gfpoly,int fcr,int prim,int nroots,int pad);
int decode_rs_char(void *arg,unsigned char *data,int *eras_pos,int no_eras);
namespace Sonde::Rdz {
namespace {
void* codec=nullptr;
// Upstream rdzTTGOsonde codeword order: highest polynomial coefficient first.
// 131/230 inclusive are 132/231 interleaved message bytes respectively.
bool correct(uint8_t* frame,int len,int& c0,int& c1) {
    const int n=(len-56)/2;
    uint8_t cw[2][255]{};
    for(int i=0;i<n;++i){cw[0][230-i]=frame[56+2*i];cw[1][230-i]=frame[57+2*i];}
    for(int i=0;i<24;++i){cw[0][254-i]=frame[8+i];cw[1][254-i]=frame[32+i];}
    int errors[24]{};
    c0=decode_rs_char(codec,cw[0],errors,0);
    c1=decode_rs_char(codec,cw[1],errors,0);
    if(c0<0||c1<0||c0>12||c1>12)return false;
    for(int k=0;k<2;k++)for(int i=0;i<231-n;i++)if(cw[k][i]!=0)return false;
    for(int i=0;i<n;++i){frame[56+2*i]=cw[0][230-i];frame[57+2*i]=cw[1][230-i];}
    for(int i=0;i<24;++i){frame[8+i]=cw[0][254-i];frame[32+i]=cw[1][254-i];}
    return true;
}
}
bool init(){if(!codec)codec=init_rs_char(8,0x11d,0,1,24,0);return codec!=nullptr;}
bool decode(const uint8_t* raw,int count,bool inverted,Rs41Result& result){
    result=Rs41Result{};result.ecc1=result.ecc2=-1;result.calIdx=0xff;
    if(!raw||(count!=312&&count!=510)||!init())return false;
    uint8_t frame[RS41_EXT_LEN]{};
    // Same reverse-bit and 64-byte XOR sequence as rdzTTGOsonde.
    rs41_raw_to_frame(raw,count,inverted,frame);
    const int len=count+8;
    int a=-1,b=-1;
    if(!correct(frame,len,a,b)){result.ecc1=a;result.ecc2=b;result.frameLen=len;return false;}
    const bool valid=rs41_parse_corrected(frame,len,&result);
    result.eccOk=true;result.ecc1=a;result.ecc2=b;result.frameLen=len;
    return valid;
}
}
