#include "core.h"
#include <cassert>
#include <iostream>
using namespace agenda;
int main() {
    assert(crc8({0,0,0x31})==0x97);
    assert(crc8({0x51,0,0,0x31,0x2e,0x30,0x2e,0x31,0x31,0})==0xa9);
    assert(frame(0xa3,{0})==Bytes({0x51,0x78,0xa3,0,1,0,0,0,0xff}));
    assert(frame(0xa1,{0x30,0})==Bytes({0x51,0x78,0xa1,0,2,0,0x30,0,0xf9,0xff}));
    Frame response;
    assert(decode({0x51,0x78,0xa3,1,3,0,8,0,0x31,0xc6,0xff},response));
    assert(response.opcode==0xa3 && response.payload[0]==8);
    assert(!decode({0x51,0x78,0xa3,1,3,0,8,0,0x31,0xc7,0xff},response));
    auto row=blank_row(); dot(row,0);dot(row,7);dot(row,8);dot(row,383);
    assert(row[0]==0x81 && row[1]==1 && row[47]==0x80);
    assert(form_encode("a b+@\xC3\xA8")=="a%20b%2B%40%C3%A8");
    assert(ascii_text("Caff\xC3\xA8 gi\xC3\xA0 pronto")=="Caffe gia pronto");
    auto lines=wrap("1234567890123456789012345678901",30);
    const auto words=wrap("ciao mondo nuovo\nseconda riga",10);
    assert(words.size()==4 && words[0]=="ciao mondo" && words[1]=="nuovo" && words[2]=="seconda" && words[3]=="riga");
    assert(lines.size()==2 && lines[1]=="1");
    assert(!should_print(false,20261127,420,420,0,true));
    assert(!should_print(true,20261127,419,420,0,true));
    assert(should_print(true,20261127,420,420,0,true));
    assert(!should_print(true,20261127,420,420,20261127,true));
    assert(!should_print(true,20261127,420,420,0,false));
    Event event; event.title="Riunione";event.start="2026-11-27T09:30:00+01:00";
    assert(event_time(event)=="09:30");
    event.end="2026-11-27T10:45:00+01:00";
    assert(event_time(event)=="09:30 - 10:45");
    event.end="2026-11-28T00:30:00+01:00";
    assert(event_time(event)=="27/11 09:30 - 28/11 00:30");
    event.all_day=true; assert(event_time(event)=="TUTTO IL GIORNO");
    assert(text_row("A",0)!=blank_row());
    std::cout<<"Protocollo, CRC, raster, escaping, testo e scheduler OK\n";
}
