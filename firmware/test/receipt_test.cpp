#include "receipt.h"
#include "receipt_text.h"
#include <cassert>
#include <algorithm>
#include <iostream>
using namespace agenda;
bool black(const Row& row,unsigned x) {return (row[x/8]>>(x%8))&1;}
unsigned pixels(const Row& row) {unsigned count=0;for(unsigned x=0;x<384;++x) count+=black(row,x);return count;}
int main() {
    const auto empty=make_receipt(20261127,{});
    assert(empty.valid() && empty.height()>160);
    assert(pixels(empty.row(0))==0 && pixels(empty.row(empty.height()))==0);
    assert(!make_receipt(20260229,{}).valid());
    assert(make_receipt(20280229,{}).valid());
    Event event; event.id="one";event.title="Caffe e riunione con il team";event.start="2026-11-27T10:00:00+01:00";
    const auto normal=make_receipt(20261127,{event});
    const auto single=make_event_receipt(20261127,event);
    assert(normal.valid() && single.valid() && normal.height()>empty.height());
    event.location="Via Roma 12, Napoli";
    event.description="Portare i documenti\nChiedere di Luca";
    const auto detailed=make_receipt(20261127,{event});
    assert(detailed.valid() && detailed.height()>normal.height()+60);
    assert(receipt_text_width("Sala regia",ReceiptFont::Detail)>0);
    assert(receipt_text_width("Sala regia",ReceiptFont::Detail)<=320);
    bool accent_diff=false,case_diff=false;
    for(unsigned y=0;y<receipt_text_height(ReceiptFont::Detail);++y) {
        accent_diff|=receipt_text_row("caffè",ReceiptFont::Detail,y,18,348)!=receipt_text_row("caffe",ReceiptFont::Detail,y,18,348);
        case_diff|=receipt_text_row("Prova",ReceiptFont::Detail,y,18,348)!=receipt_text_row("PROVA",ReceiptFont::Detail,y,18,348);
    }
    assert(accent_diff && case_diff);
    const auto wrapped=wrap_receipt_text("Titolo molto lungo con accenti: città, perché e più\nSeconda riga.",ReceiptFont::Title,348);
    assert(wrapped.size()>2);
    for(const auto& line:wrapped) assert(receipt_text_width(line,ReceiptFont::Title)<=348);
    bool heading_diff=false,rule=false;
    for(unsigned y=0;y<static_cast<unsigned>(normal.height());++y) {
        const auto row=normal.row(y);
        for(unsigned x=0;x<18;++x) assert(!black(row,x));
        for(unsigned x=366;x<384;++x) assert(!black(row,x));
        if(pixels(row)==348) {rule=true;assert(black(row,18) && black(row,365));}
        if(y<100 && row!=single.row(y)) heading_diff=true;
    }
    assert(rule && heading_diff);
    Event demo;demo.title="Prova audio";demo.start="2026-11-28T09:00:00+01:00";demo.end="2026-11-28T10:30:00+01:00";demo.location="Sala regia";demo.description="Portare le cuffie";
    const auto mock=make_receipt(20261128,{demo});
    bool badge=false,pin=false,note=false;
    for(int y=0;y<mock.height();++y) {
        const auto row=mock.row(y);
        // Inverted badge must have solid background on both sides of white digits.
        if(black(row,18) && black(row,103) && pixels(row)>40 && pixels(row)<160) badge=true;
        // Static 17-dot pin and document icons at the detail column origin.
        if(black(row,20) && black(row,36) && !black(row,28)) pin=true;
        if(black(row,20) && black(row,21) && black(row,35) && black(row,36)) note=true;
    }
    assert(badge && pin && note);
    const auto sample=make_receipt(receipt_demo_day,receipt_demo_events());
    assert(sample.valid());
    for(int y=0;y<sample.height();++y) {
        auto row=sample.row(y);
        for(unsigned x=0;x<18;++x) assert(!black(row,x));
        for(unsigned x=366;x<384;++x) assert(!black(row,x));
    }
    // Detail wrapping uses its narrower column, with UTF-8 punctuation intact.
    const std::string sentence="Perché è già più tardi? Caffè, attività e città.";
    std::string rebuilt;
    for(const auto& line:wrap_receipt_text(sentence,ReceiptFont::Time,320)) {
        assert(receipt_text_width(line,ReceiptFont::Time)<=320);
        if(!rebuilt.empty()) rebuilt+=' ';
        rebuilt+=line;
    }
    assert(rebuilt==sentence);
    demo.all_day=true;demo.location.clear();demo.description.clear();
    assert(make_receipt(20261128,{demo}).valid());
    assert(styled_text_row("A",0,2,false,false)==text_row("A",0));
    assert(pixels(styled_text_row("A",0,2,false,true))>pixels(text_row("A",0)));
    assert(styled_text_row("caffe",0)==styled_text_row("caff\xc3\xa8",0));
    assert(pixels(styled_text_row("A",21,3))==0);
    event.title=std::string(161,'A');assert(!make_event_receipt(20261127,event).valid());
    event.title=std::string(160,'A');
    std::vector<Event> many(100,event);
    const auto bounded=make_receipt(20261127,many);
    assert(!bounded.valid() && bounded.height()==0 && bounded.error().find("16000")!=std::string::npos);
    many.push_back(event);assert(!make_receipt(20261127,many).valid());
    assert(!make_receipt(20261127,{},std::string(31,'A')).valid());
    std::cout<<"Receipt portable mockup geometry, bounds, UTF-8, accents, case, badge, icons and wrapping OK\n";
}
