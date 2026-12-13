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
int correctLane(uint8_t* frame, int len, int lane) {
    const int symbols = (len - 56) / 2;
    uint8_t codeword[255]{};
    for (int i = 0; i < symbols; ++i) codeword[230-i] = frame[56+2*i+lane];
    for (int i = 0; i < 24; ++i) codeword[254-i] = frame[8+24*lane+i];

    int errors[24]{};
    const int fixed = decode_rs_char(codec, codeword, errors, 0);
    if (fixed < 0 || fixed > 12) return -1;
    for (int i = 0; i < 231-symbols; ++i) {
        if (codeword[i] != 0) return -1;
    }
    // A failed lane stays exactly as received. Only commit verified corrections.
    for (int i = 0; i < symbols; ++i) frame[56+2*i+lane] = codeword[230-i];
    return fixed;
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
    const int even = correctLane(frame, len, 0);
    const int odd = correctLane(frame, len, 1);
    const bool eccOk = even >= 0 && odd >= 0;
    const bool accepted = rs41_parse_blocks(frame, len, &result, !eccOk);
    result.eccOk = eccOk;
    result.ecc1 = even;
    result.ecc2 = odd;
    return accepted;
}
}
