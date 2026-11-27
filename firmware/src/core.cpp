#include "core.h"
#include <algorithm>
#include <cctype>
namespace agenda {
uint8_t crc8(const Bytes& payload) {
    uint8_t crc=0;
    for(auto b:payload) { crc^=b; for(int i=0;i<8;++i) crc=(crc<<1)^((crc&128)?7:0); }
    return crc;
}
Bytes frame(uint8_t opcode,const Bytes& payload) {
    if(payload.size()>65535) return {};
    Bytes raw={0x51,0x78,opcode,0,static_cast<uint8_t>(payload.size()),static_cast<uint8_t>(payload.size()>>8)};
    raw.insert(raw.end(),payload.begin(),payload.end());raw.push_back(crc8(payload));raw.push_back(255);
    return raw;
}
bool decode(const Bytes& raw,Frame& out) {
    if(raw.size()<8 || raw[0]!=0x51 || raw[1]!=0x78 || raw[3]>1 || raw.back()!=255) return false;
    if(raw.size()!=static_cast<size_t>(raw[4]+256*raw[5]+8)) return false;
    Bytes payload(raw.begin()+6,raw.end()-2);
    if(crc8(payload)!=raw[raw.size()-2]) return false;
    out.opcode=raw[2];out.direction=raw[3];out.payload=payload;return true;
}
Row blank_row() { return Row{}; }
void dot(Row& row,unsigned x) { if(x<384) row[x/8]|=1<<(x%8); }
struct Glyph { char c; uint8_t rows[7]; };
static const Glyph glyphs[]={
 {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}},
 {'C',{14,17,16,16,16,17,14}}, {'D',{30,17,17,17,17,17,30}},
 {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
 {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}},
 {'I',{14,4,4,4,4,4,14}}, {'J',{7,2,2,2,18,18,12}},
 {'K',{17,18,20,24,20,18,17}}, {'L',{16,16,16,16,16,16,31}},
 {'M',{17,27,21,21,17,17,17}}, {'N',{17,25,21,19,17,17,17}},
 {'O',{14,17,17,17,17,17,14}}, {'P',{30,17,17,30,16,16,16}},
 {'Q',{14,17,17,17,21,18,13}}, {'R',{30,17,17,30,20,18,17}},
 {'S',{15,16,16,14,1,1,30}}, {'T',{31,4,4,4,4,4,4}},
 {'U',{17,17,17,17,17,17,14}}, {'V',{17,17,17,17,17,10,4}},
 {'W',{17,17,17,21,21,21,10}}, {'X',{17,17,10,4,10,17,17}},
 {'Y',{17,17,10,4,4,4,4}}, {'Z',{31,1,2,4,8,16,31}},
 {'0',{14,17,19,21,25,17,14}}, {'1',{4,12,4,4,4,4,14}},
 {'2',{14,17,1,2,4,8,31}}, {'3',{30,1,1,14,1,1,30}},
 {'4',{2,6,10,18,31,2,2}}, {'5',{31,16,16,30,1,1,30}},
 {'6',{14,16,16,30,17,17,14}}, {'7',{31,1,2,4,8,8,8}},
 {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,15,1,1,14}},
 {':',{0,4,4,0,4,4,0}}, {'-',{0,0,0,31,0,0,0}},
 {'.',{0,0,0,0,0,12,12}}, {'/',{1,2,2,4,8,8,16}},
 {'(',{2,4,8,8,8,4,2}}, {')',{8,4,2,2,2,4,8}},
 {'?',{14,17,1,2,4,0,4}}, {'!',{4,4,4,4,4,0,4}},
 {'+',{0,4,4,31,4,4,0}}, {'=',{0,0,31,0,31,0,0}},
 {'\'',{4,4,0,0,0,0,0}}, {',',{0,0,0,0,4,4,8}},
 {'@',{14,17,23,21,23,16,14}}, {'_',{0,0,0,0,0,0,31}}
};
Row text_row(const std::string& text,unsigned y) {
    Row row{}; if(y>=14) return row;
    unsigned x=12;
    for(unsigned char c:text) {
        c=std::toupper(c); const uint8_t* pattern=nullptr;
        for(const auto& glyph:glyphs) if(glyph.c==c) {pattern=glyph.rows;break;}
        if(pattern) for(unsigned bit=0;bit<5;++bit) if(pattern[y/2]&(1<<(4-bit))) { dot(row,x+bit*2);dot(row,x+bit*2+1); }
        x+=12; if(x+10>372) break;
    }
    return row;
}
Row styled_text_row(const std::string& text,unsigned y,unsigned scale,bool centered,bool bold) {
    Row row{};
    if(scale<1 || scale>3 || y>=7*scale) return row;
    const auto clean=ascii_text(text);
    const unsigned width=clean.empty()?0:static_cast<unsigned>(clean.size())*6*scale-scale+(bold?1:0);
    unsigned x=centered && width<360?(384-width)/2:12;
    for(unsigned char c:clean) {
        if(x+5*scale+(bold?1:0)>372) break;
        c=std::toupper(c); const uint8_t* pattern=nullptr;
        for(const auto& glyph:glyphs) if(glyph.c==c) {pattern=glyph.rows;break;}
        if(pattern) for(unsigned bit=0;bit<5;++bit) if(pattern[y/scale]&(1<<(4-bit)))
            for(unsigned dx=0;dx<scale+(bold?1u:0u);++dx) dot(row,x+bit*scale+dx);
        x+=6*scale;
    }
    return row;
}
std::string ascii_text(const std::string& text) {
    std::string out;
    for(size_t i=0;i<text.size();++i) {
        unsigned char c=text[i];
        if(c<128) { out+= (c>=32 || c=='\n')?static_cast<char>(c):' '; continue; }
        if(c==0xc3 && i+1<text.size()) {
            unsigned char b=text[++i];
            if((b>=0x80 && b<=0x85)||(b>=0xa0 && b<=0xa5)) out+='a';
            else if((b>=0x88 && b<=0x8b)||(b>=0xa8 && b<=0xab)) out+='e';
            else if((b>=0x8c && b<=0x8f)||(b>=0xac && b<=0xaf)) out+='i';
            else if((b>=0x92 && b<=0x96)||(b>=0xb2 && b<=0xb6)) out+='o';
            else if((b>=0x99 && b<=0x9c)||(b>=0xb9 && b<=0xbc)) out+='u';
            else out+='?';
        } else {
            while(i+1<text.size() && (static_cast<unsigned char>(text[i+1])&0xc0)==0x80) ++i;
            out+='?';
        }
    }
    return out;
}
std::vector<std::string> wrap(const std::string& text,unsigned width) {
    std::vector<std::string> out;
    if(width==0) return out;
    const auto clean=ascii_text(text);
    size_t begin=0;
    while(begin<=clean.size()) {
        auto end=clean.find('\n',begin);
        if(end==std::string::npos) end=clean.size();
        size_t pos=begin;
        if(pos==end) out.push_back("");
        while(pos<end) {
            size_t until=std::min(end,pos+width);
            if(until<end && clean[until]!=' ') {
                const auto space=clean.rfind(' ',until);
                if(space!=std::string::npos && space>pos) until=space;
            }
            out.push_back(clean.substr(pos,until-pos));pos=until;
            while(pos<end && clean[pos]==' ') ++pos;
        }
        if(end==clean.size()) break;
        begin=end+1;
    }
    return out;
}
std::string form_encode(const std::string& text) {
    const char* hex="0123456789ABCDEF"; std::string out;
    for(unsigned char c:text) {
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~') out+=c;
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
std::string event_time(const Event& event) {
    if(event.all_day) return "TUTTO IL GIORNO";
    const auto start=event.start.size()>=16?event.start.substr(11,5):"--:--";
    if(event.end.size()<16) return start;
    const auto end=event.end.substr(11,5);
    if(event.start.size()>=16 && event.start.substr(0,10)!=event.end.substr(0,10))
        return event.start.substr(8,2)+"/"+event.start.substr(5,2)+" "+start+
            " - "+event.end.substr(8,2)+"/"+event.end.substr(5,2)+" "+end;
    return start+" - "+end;
}
bool should_print(bool valid,int today,int minute,int scheduled,int reserved,bool enabled) {
    return enabled && valid && today>0 && minute>=scheduled && today!=reserved;
}
}
