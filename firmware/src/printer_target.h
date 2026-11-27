#pragma once
#include <cstdint>
#include <cstring>
#ifndef AGENDAPRINT_PRINTER_ADDRESS
#if __has_include("printer_config.local.h")
#include "printer_config.local.h"
#endif
#endif
#ifndef AGENDAPRINT_PRINTER_ADDRESS
#define AGENDAPRINT_PRINTER_ADDRESS ""
#endif
namespace printer_target {
inline int hex(char c) {
    if(c>='0'&&c<='9') return c-'0';
    if(c>='a'&&c<='f') return c-'a'+10;
    if(c>='A'&&c<='F') return c-'A'+10;
    return -1;
}
inline bool parse(const char* address,uint8_t out[6]) {
    if(!address || std::strlen(address)!=17) return false;
    bool nonzero=false;
    for(unsigned i=0;i<6;++i) {
        const int high=hex(address[i*3]),low=hex(address[i*3+1]);
        if(high<0||low<0||(i<5&&address[i*3+2]!=':')) return false;
        out[5-i]=static_cast<uint8_t>(high*16+low);nonzero|=out[5-i]!=0;
    }
    return nonzero;
}
inline bool configured() {uint8_t target[6];return parse(AGENDAPRINT_PRINTER_ADDRESS,target);}
inline bool matches(const uint8_t address[6]) {
    uint8_t target[6];return parse(AGENDAPRINT_PRINTER_ADDRESS,target)&&std::memcmp(address,target,6)==0;
}
}
