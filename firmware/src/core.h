#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace agenda {
using Bytes=std::vector<uint8_t>;
using Row=std::array<uint8_t,48>;
struct Frame { uint8_t opcode=0, direction=0; Bytes payload; };
struct Event { std::string id,title,start,end; bool all_day=false; std::string description,location; };
uint8_t crc8(const Bytes& payload);
Bytes frame(uint8_t opcode,const Bytes& payload);
bool decode(const Bytes& raw,Frame& output);
Row blank_row();
void dot(Row& row,unsigned x);
Row styled_text_row(const std::string& text,unsigned y,unsigned scale=2,bool centered=false,bool bold=false);
Row text_row(const std::string& text,unsigned y);
std::string ascii_text(const std::string& text);
std::vector<std::string> wrap(const std::string& text,unsigned width=30);
std::string form_encode(const std::string& text);
std::string event_time(const Event& event);
bool should_print(bool clock_valid,int today,int minute,int scheduled,int reserved_day,bool enabled);
}
