#include "receipt.h"
#include "receipt_icons.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
namespace agenda {
namespace {
constexpr unsigned dots=std::tuple_size<Row>::value*8;
constexpr unsigned margin=18,body=dots-2*margin,details_x=46,details_width=dots-margin-details_x;
static_assert(dots==384,"Receipt geometry must match the printer raster width");
void merge(Row& row,const Row& other) {for(size_t i=0;i<row.size();++i) row[i]|=other[i];}
}
void Receipt::space(unsigned rows) {
    if(rows>16000 || height_>16000-static_cast<int>(rows)) {error_="Receipt exceeds 16000 rows";return;}
    height_+=rows;
}
void Receipt::text(const std::string& value,ReceiptFont font,unsigned x,unsigned width,bool centered,Kind kind) {
    unsigned h=receipt_text_height(font);
    if(kind==Kind::Location) h=std::max(h,20u);
    if(kind==Kind::Note) h=std::max(h,19u);
    if(centered) {unsigned w=receipt_text_width(value,font);if(w<width) x+=(width-w)/2;}
    blocks_.push_back(Block{static_cast<unsigned>(height_),h,x,width,font,kind,value,""});space(h);
}
void Receipt::paragraph(const std::string& value,ReceiptFont font,unsigned x,unsigned width,unsigned gap,Kind first) {
    bool initial=true;
    for(const auto& line:wrap_receipt_text(value,font,width)) {
        text(line,font,x,width,false,initial?first:Kind::Text);space(gap);initial=false;
    }
}
void Receipt::rule(unsigned thickness) {
    blocks_.push_back(Block{static_cast<unsigned>(height_),thickness,margin,body,ReceiptFont::Detail,Kind::Rule,"",""});space(thickness);
}
void Receipt::time(const Event& event) {
    if(event.all_day) {paragraph("Tutto il giorno",ReceiptFont::Time,margin,body);return;}
    const auto start=event.start.size()>=16?event.start.substr(11,5):"--:--";
    std::string end;
    if(event.end.size()>=16) {
        end="- ";
        if(event.start.size()>=10 && event.start.substr(0,10)!=event.end.substr(0,10))
            end+=event.end.substr(8,2)+"/"+event.end.substr(5,2)+" ";
        end+=event.end.substr(11,5);
    }
    const unsigned badge=std::max(86u,receipt_text_width(start,ReceiptFont::TimeBold)+12);
    const bool fits=receipt_text_width(end,ReceiptFont::Time)<=body-badge-10;
    blocks_.push_back(Block{static_cast<unsigned>(height_),37,margin,badge,ReceiptFont::TimeBold,Kind::Time,start,fits?end:""});space(37);
    if(!fits) {space(4);paragraph(end,ReceiptFont::Time,margin,body);}
    if(event.start.size()>=10 && event.end.size()>=10 && event.start.substr(0,10)!=event.end.substr(0,10)) {
        space(3);paragraph("Inizio: "+event.start.substr(8,2)+"/"+event.start.substr(5,2),ReceiptFont::Meta,margin,body);
    }
}
Row Receipt::row(unsigned y) const {
    Row result{};
    if(!valid() || y>=static_cast<unsigned>(height_)) return result;
    size_t low=0,high=blocks_.size();
    while(low<high) {size_t mid=(low+high)/2;if(blocks_[mid].top<=y) low=mid+1;else high=mid;}
    if(!low) return result;
    const auto& block=blocks_[low-1];const unsigned dy=y-block.top;
    if(dy>=block.height) return result;
    if(block.kind==Kind::Rule) {for(unsigned x=block.x;x<block.x+block.width;++x) dot(result,x);return result;}
    if(block.kind==Kind::Time) {
        const unsigned inset=(dy==0 || dy==36)?3:(dy==1 || dy==35)?1:0;
        for(unsigned x=block.x+inset;x<block.x+block.width-inset;++x) dot(result,x);
        const unsigned offset=(37-receipt_text_height(ReceiptFont::TimeBold))/2;
        if(dy>=offset) {
            const auto glyphs=receipt_text_row(block.text,ReceiptFont::TimeBold,dy-offset,block.x+(block.width-receipt_text_width(block.text,ReceiptFont::TimeBold))/2,block.width-6);
            for(size_t i=0;i<result.size();++i) result[i]&=~glyphs[i];
        }
        const unsigned end_offset=(37-receipt_text_height(ReceiptFont::Time))/2;
        if(dy>=end_offset) merge(result,receipt_text_row(block.suffix,ReceiptFont::Time,dy-end_offset,block.x+block.width+10,body-block.width-10));
        return result;
    }
    merge(result,receipt_text_row(block.text,block.font,dy,block.x,block.width));
    if(block.kind==Kind::Location || block.kind==Kind::Note) {
        const auto* icon=block.kind==Kind::Location?receipt_pin:receipt_note;
        const unsigned h=block.kind==Kind::Location?20:19;
        if(dy<h) for(unsigned bit=0;bit<17;++bit) if(icon[dy]&(1u<<bit)) dot(result,20+bit);
    }
    return result;
}
Receipt make_receipt(int day,const std::vector<Event>& events,const std::string& heading) {
    Receipt receipt;
    if(events.size()>100) {receipt.error_="Receipt exceeds 100 events";return receipt;}
    int year=day/10000,month=day/100%100,date=day%100;
    std::tm local{};local.tm_year=year-1900;local.tm_mon=month-1;local.tm_mday=date;local.tm_hour=12;local.tm_isdst=-1;
    if(year<2024 || year>9999 || month<1 || month>12 || date<1 || date>31 ||
       std::mktime(&local)==static_cast<time_t>(-1) || local.tm_year!=year-1900 || local.tm_mon!=month-1 || local.tm_mday!=date) {
        receipt.error_="Invalid receipt date";return receipt;
    }
    if(heading.empty() || heading.size()>30 || heading.find('\n')!=std::string::npos) {receipt.error_="Invalid receipt heading";return receipt;}
    receipt.space(22);
    for(const auto& line:wrap_receipt_text(heading,ReceiptFont::Heading,body)) {receipt.text(line,ReceiptFont::Heading,margin,body,true);receipt.space(6);}
    static const char* months[]={"GENNAIO","FEBBRAIO","MARZO","APRILE","MAGGIO","GIUGNO","LUGLIO","AGOSTO","SETTEMBRE","OTTOBRE","NOVEMBRE","DICEMBRE"};
    const auto date_line=std::to_string(date)+" "+months[month-1];
    for(const auto& line:wrap_receipt_text(date_line,ReceiptFont::Date,body)) {receipt.text(line,ReceiptFont::Date,margin,body,true);receipt.space(3);}
    static const char* weekdays[]={"Domenica","Lunedì","Martedì","Mercoledì","Giovedì","Venerdì","Sabato"};
    const auto meta=std::string(weekdays[local.tm_wday])+" · "+std::to_string(year)+" · "+std::to_string(events.size())+(events.size()==1?" impegno":" impegni");
    for(const auto& line:wrap_receipt_text(meta,ReceiptFont::Meta,body)) {receipt.text(line,ReceiptFont::Meta,margin,body,true);receipt.space(3);}
    receipt.space(11);receipt.rule(3);receipt.space(16);
    if(events.empty()) receipt.paragraph("Nessun impegno",ReceiptFont::Time,margin,body);
    for(size_t i=0;i<events.size();++i) {
        const auto& event=events[i];
        if(event.title.size()>160) {receipt.error_="Event title exceeds 160 bytes";return receipt;}
        if(event.description.size()>2048 || event.location.size()>512) {receipt.error_="Event details exceed size limit";return receipt;}
        receipt.time(event);receipt.space(8);
        receipt.paragraph(event.title.empty()?"(Senza titolo)":event.title,ReceiptFont::Title,margin,body,4);
        if(!event.location.empty()) {receipt.space(4);receipt.paragraph(event.location,ReceiptFont::Detail,details_x,details_width,3,Receipt::Kind::Location);}
        if(!event.description.empty()) {
            receipt.space(5);receipt.text("NOTE",ReceiptFont::Label,details_x,details_width,false,Receipt::Kind::Note);receipt.space(4);
            receipt.paragraph(event.description,ReceiptFont::Time,details_x,details_width,3);
        }
        if(i+1<events.size()) {receipt.space(25);receipt.rule(2);receipt.space(22);}
    }
    receipt.space(20);
    return receipt;
}
Receipt make_event_receipt(int day,const Event& event) {return make_receipt(day,{event},"NUOVO IMPEGNO");}
std::vector<Event> receipt_demo_events() {
    Event audio;audio.id="layout-demo-audio";audio.title="Prova audio";
    audio.start="2026-11-28T09:00:00+01:00";audio.end="2026-11-28T10:30:00+01:00";
    audio.location="Sala regia";audio.description="Portare le cuffie";
    Event prints;prints.id="layout-demo-prints";prints.title="Ritiro stampe";
    prints.start="2026-11-28T16:30:00+01:00";prints.end="2026-11-28T17:00:00+01:00";
    prints.location="Studio fotografico";
    return {audio,prints};
}
}
