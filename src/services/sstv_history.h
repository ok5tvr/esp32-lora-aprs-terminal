#pragma once
#include "services/sstv_bmp.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace Sstv::History {
constexpr int Width = 72, Height = 54, PageSize = 3;
struct Entry {
    char name[100]{};
    unsigned long long key = 0;
    void assign(const char* filename) {
        snprintf(name,sizeof(name),"%s",filename);
        // UTC names sort above legacy boot-relative names.
        unsigned date, time;
        if (sscanf(name,"%8u_%6u_",&date,&time)==2 && date >= 20000101)
            key = 1000000ULL*date + time;
        else if (!strncmp(name,"boot_",5)) key = strtoul(name+5,nullptr,10);
        else key = 0;
    }
    bool newer(const Entry& other) const {
        return key != other.key ? key > other.key : strcmp(name,other.name)>0;
    }
};

// Retain just the nearest three entries on one side of the page boundary.
// The SD directory need not be sorted or fit in RAM.
struct Page {
    Entry rows[PageSize];
    int count = 0;
    bool newer = false, older = false;
    void consider(const char* filename,const Entry& boundary,bool backwards) {
        Entry item;
        item.assign(filename);
        if (*boundary.name && !(backwards ? item.newer(boundary) : boundary.newer(item))) {
            if (backwards) older = true;
            else newer = true;
            return;
        }
        int pos = 0;
        while (pos < count && rows[pos].newer(item)) ++pos;
        if (count == PageSize) {
            if (backwards) {
                newer = true;
                if (!pos) return;
                for (int i=1;i<pos;++i) rows[i-1]=rows[i];
                rows[pos-1]=item;
                return;
            }
            older = true;
            if (pos == count) return;
        } else ++count;
        for (int i=count-1;i>pos;--i) rows[i]=rows[i-1];
        rows[pos]=item;
    }
};

template<class File>
bool thumbnail(File& file,uint16_t* out,uint8_t* line) {
    int w = 0;
    const int h = Bmp::readHeight(file,&w);
    if (!h) return false;
    const int scaled = w*Height/h;
    memset(out,0,Width*Height*sizeof(*out));
    // Read only the 54 sampled scanlines, in on-disk order.
    for (int y=0;y<Height;++y) {
        const int row = (2*y+1)*h/(2*Height);
        if (!file.seek(54+row*w*3) || file.read(line,w*3)!=size_t(w*3)) return false;
        auto* dst = out+(Height-1-y)*Width+(Width-scaled)/2;
        for (int x=0;x<scaled;++x) {
            const auto* p = line + 3*((2*x+1)*w/(2*scaled));
            dst[x] = ((p[2]&248)<<8) | ((p[1]&252)<<3) | (p[0]>>3);
        }
    }
    return true;
}
}
