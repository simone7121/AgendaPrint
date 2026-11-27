#pragma once
#include "core.h"
namespace agenda {
enum class ReceiptFont {Heading,Date,Meta,Time,Title,Detail,Label,TimeBold};
unsigned receipt_text_height(ReceiptFont font);
unsigned receipt_text_width(const std::string& text,ReceiptFont font);
std::vector<std::string> wrap_receipt_text(const std::string& text,ReceiptFont font,unsigned width);
Row receipt_text_row(const std::string& text,ReceiptFont font,unsigned y,unsigned x,unsigned width);
}
