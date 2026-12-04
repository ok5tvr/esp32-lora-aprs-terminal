#include "rs41.h"
#include "rs_ecc.h"
#include <cassert>
#include <cstring>
int main(){
 rs_init();uint8_t c[RS_N]{};for(int i=RS_R;i<RS_N;i++)c[i]=uint8_t(i*7);rs_encode(c);
 uint8_t orig[RS_N];memcpy(orig,c,sizeof(c));assert(rs_decode(c,nullptr,0)==0);
 for(int i=0;i<12;i++)c[i*13]^=uint8_t(i+1);
 assert(rs_decode(c,nullptr,0)==12);assert(memcmp(orig,c,sizeof(c))==0);
 uint8_t frame[RS41_EXT_LEN]{},raw[RS41_EXT_LEN]{},out[RS41_EXT_LEN]{};
 for(int i=8;i<320;i++)frame[i]=uint8_t(i);
 rs41_frame_to_raw(frame,320,raw);rs41_raw_to_frame(raw+8,312,false,out);
 assert(memcmp(frame+8,out+8,312)==0);
 for(int i=8;i<320;i++)raw[i]=uint8_t(~raw[i]);
 rs41_raw_to_frame(raw+8,312,true,out);assert(memcmp(frame+8,out+8,312)==0);
 Rs41Result result{};uint8_t bad[RS41_EXT_LEN]{};assert(!rs41_decode(bad,320,&result,false)||!result.frameCrcOk);
}
