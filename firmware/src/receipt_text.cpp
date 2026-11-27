#include "receipt_text.h"
#include <algorithm>
namespace agenda {
namespace {
struct BitmapGlyph {uint32_t cp;unsigned advance,width,height;int left;unsigned top,offset;};
struct BitmapFont {unsigned height;const BitmapGlyph* glyphs;size_t count;const uint8_t* data;};
#include "receipt_fonts.inc"
const BitmapFont& bitmap_font(ReceiptFont font) {
    switch(font) {
    case ReceiptFont::Heading:return fontHeading;
    case ReceiptFont::Date:return fontDate;
    case ReceiptFont::Meta:return fontMeta;
    case ReceiptFont::Time:return fontTime;
    case ReceiptFont::Title:return fontTitle;
    case ReceiptFont::Label:return fontLabel;
    case ReceiptFont::TimeBold:return fontTimeBold;
    default:return fontDetail;
    }
}
uint32_t next(const std::string& text,size_t& pos) {
    const unsigned char first=text[pos++];
    if(first<128) return first;
    unsigned n=0;uint32_t cp=0;
    if(first>=0xc2 && first<=0xdf) {n=1;cp=first&31;}
    else if(first>=0xe0 && first<=0xef) {n=2;cp=first&15;}
    else if(first>=0xf0 && first<=0xf4) {n=3;cp=first&7;}
    else return 0xfffd;
    if(pos+n>text.size()) return 0xfffd;
    for(unsigned i=0;i<n;++i) {
        auto c=static_cast<unsigned char>(text[pos]);
        if((c&0xc0)!=0x80) return 0xfffd;
        cp=(cp<<6)|(c&63);++pos;
    }
    if((n==2 && cp<0x800)||(n==3 && cp<0x10000)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)) return 0xfffd;
    return cp;
}
const BitmapGlyph& glyph(const BitmapFont& font,uint32_t cp) {
    size_t low=0,high=font.count;
    while(low<high) {size_t mid=(low+high)/2;if(font.glyphs[mid].cp<cp) low=mid+1;else high=mid;}
    if(low<font.count && font.glyphs[low].cp==cp) return font.glyphs[low];
    return font.glyphs[font.count-1]; // Visible replacement character, never silent loss.
}
}
unsigned receipt_text_height(ReceiptFont font) {return bitmap_font(font).height;}
unsigned receipt_text_width(const std::string& text,ReceiptFont style) {
    const auto& font=bitmap_font(style);unsigned cursor=0,width=0;
    for(size_t pos=0;pos<text.size();) {
        const bool first=pos==0;
        const auto& g=glyph(font,next(text,pos));
        if(first && g.left<0) cursor+=static_cast<unsigned>(-g.left);
        width=std::max(width,cursor+static_cast<unsigned>(std::max(0,g.left+static_cast<int>(g.width))));
        cursor+=g.advance;
    }
    return std::max(width,cursor);
}
Row receipt_text_row(const std::string& text,ReceiptFont style,unsigned y,unsigned x,unsigned width) {
    Row row{};const auto& font=bitmap_font(style);
    if(y>=font.height || x>=384) return row;
    const unsigned end=std::min(384u,x+width);int cursor=x;
    for(size_t pos=0;pos<text.size();) {
        const bool first=pos==0;
        const auto& g=glyph(font,next(text,pos));
        if(first && g.left<0) cursor-=g.left;
        if(y>=g.top && y<g.top+g.height) {
            const auto* bits=font.data+g.offset+(y-g.top)*((g.width+7)/8);
            for(unsigned col=0;col<g.width;++col) {
                const int px=cursor+g.left+col;
                if(px>=static_cast<int>(x) && px<static_cast<int>(end) && (bits[col/8]&(1<<(col%8)))) dot(row,px);
            }
        }
        cursor+=g.advance;
        if(cursor>=static_cast<int>(end)) break;
    }
    return row;
}
std::vector<std::string> wrap_receipt_text(const std::string& text,ReceiptFont font,unsigned width) {
    std::vector<std::string> lines;
    if(!width) return lines;
    size_t begin=0;
    while(begin<=text.size()) {
        auto end=text.find('\n',begin);if(end==std::string::npos) end=text.size();
        size_t pos=begin;
        if(pos==end) lines.push_back("");
        while(pos<end) {
            size_t until=pos,last_space=std::string::npos;
            while(until<end) {
                size_t after=until;next(text,after);
                if(receipt_text_width(text.substr(pos,after-pos),font)>width && until>pos) break;
                if(text[until]==' ') last_space=until;
                until=after;
            }
            if(until<end && text[until]!=' ' && last_space!=std::string::npos && last_space>pos) until=last_space;
            lines.push_back(text.substr(pos,until-pos));pos=until;
            while(pos<end && text[pos]==' ') ++pos;
        }
        if(end==text.size()) break;
        begin=end+1;
    }
    return lines;
}
}
