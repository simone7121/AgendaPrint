#pragma once
#include "core.h"
#include <functional>
namespace printer {
void start();
void disconnect();
bool ready();
bool ensure_ready(unsigned timeout_ms=20000);
bool probe();
bool probe_request();
void begin_job();
bool cancelled();
std::string firmware();
std::string raw_state();
std::string diagnostics();
struct PrintOptions { unsigned chunk_delay_ms=5; unsigned end_feed_steps=96; };
bool print_raster(unsigned total_rows,const std::function<agenda::Row(unsigned)>& row,
                  const std::function<void(int,int)>& progress,const PrintOptions& options=PrintOptions{});
bool print_text(const std::vector<std::string>& lines,const std::function<void(int,int)>& progress);
void cancel();
}
