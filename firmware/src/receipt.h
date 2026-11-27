#pragma once
#include "receipt_text.h"
namespace agenda {
// Only line metadata is retained. A2 consumes one 48-byte raster row at a time.
class Receipt {
public:
    int height() const {return valid()?height_:0;}
    Row row(unsigned y) const;
    bool valid() const {return error_.empty();}
    const std::string& error() const {return error_;}
private:
    enum class Kind {Text,Rule,Time,Location,Note};
    struct Block {
        unsigned top,height,x,width;
        ReceiptFont font;
        Kind kind;
        std::string text,suffix;
    };
    std::vector<Block> blocks_;
    int height_=0;
    std::string error_;
    void space(unsigned rows);
    void text(const std::string& value,ReceiptFont font,unsigned x,unsigned width,bool centered=false,Kind kind=Kind::Text);
    void paragraph(const std::string& value,ReceiptFont font,unsigned x,unsigned width,unsigned gap=4,Kind first=Kind::Text);
    void rule(unsigned thickness);
    void time(const Event& event);
    friend Receipt make_receipt(int,const std::vector<Event>&,const std::string&);
};
Receipt make_receipt(int day_YYYYMMDD,const std::vector<Event>& events,const std::string& heading="AGENDA DEL GIORNO");
Receipt make_event_receipt(int day_YYYYMMDD,const Event& event);
constexpr int receipt_demo_day=20261128;
std::vector<Event> receipt_demo_events();
}
