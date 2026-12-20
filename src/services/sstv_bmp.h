#pragma once
#include <cstdint>
#include <stddef.h>

namespace Sstv::Bmp {
// 24-bit bottom-up BI_RGB. All supported widths are multiples of 32.
// Process 32 pixels at a time to bound stack usage on the Arduino loop task.
inline bool supported(unsigned w, unsigned h) {
    return (w == 320 && (h == 240 || h == 256)) || (w == 512 && h == 400) ||
           (w == 640 && h == 496) || (w == 800 && h == 616);
}
inline void put32(uint8_t* p, uint32_t v) {
    for (int i=0;i<4;++i) p[i] = uint8_t(v >> (8*i));
}
inline uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}

template<class File>
bool write(File& f, const uint16_t* pixels, int H, int W=320) {
    if (!supported(W,H)) return false;
    uint8_t header[54]{};
    header[0]='B'; header[1]='M'; put32(header+2,54+W*H*3);
    put32(header+10,54); put32(header+14,40); put32(header+18,W); put32(header+22,H);
    header[26]=1; header[28]=24; put32(header+34,W*H*3);
    bool ok = f.write(header,54)==54;
    uint8_t line[32*3];
    for (int y=H-1;y>=0 && ok;--y) {
        for (int base=0; base<W && ok; base+=32) {
            for (int x=0; x<32; ++x) {
                uint16_t p=pixels[y*W+base+x];
                line[x*3]=uint8_t((p&31)*255/31);
                line[x*3+1]=uint8_t(((p>>5)&63)*255/63);
                line[x*3+2]=uint8_t(((p>>11)&31)*255/31);
            }
            ok=f.write(line,sizeof(line))==sizeof(line);
        }
    }
    return ok;
}

// Validate before allocating the staging buffer or modifying the displayed image.
template<class File>
int readHeight(File& f, int* width=nullptr) {
    uint8_t header[54];
    if (!f || f.read(header,54)!=54 || header[0]!='B' || header[1]!='M' ||
        get32(header+14)!=40 || !supported(get32(header+18),get32(header+22)) ||
        header[26]!=1 || header[27]!=0 || header[28]!=24 || header[29]!=0 || get32(header+30)!=0 ||
        get32(header+10)!=54) return 0;
    const int W=get32(header+18);
    if (width) *width = W;
    else if (W != 320) return 0;
    const int H=get32(header+22);
    return f.size() >= unsigned(54+W*H*3) ? H : 0;
}

template<class File>
bool readPixels(File& f, uint16_t* temp, int H, int W=320) {
    uint8_t line[32*3];
    if (!supported(W,H)) return false;
    for(int y=H-1;y>=0;--y) {
        for (int base=0; base<W; base+=32) {
            if (f.read(line,sizeof(line))!=sizeof(line)) return false;
            for (int x=0; x<32; ++x)
                temp[y*W+base+x]=((line[x*3+2]&248)<<8)|((line[x*3+1]&252)<<3)|(line[x*3]>>3);
        }
    }
    return true;
}
}
