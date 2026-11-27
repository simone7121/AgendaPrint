// Locally authored simulation: exercises production printer.cpp, not real NimBLE.
#include "printer.h"
#include "fake_boundary.h"
#include <cassert>
#include <iostream>

EventBits_t fake_bits = 0;
FakeHostConfig ble_hs_cfg{nullptr};
namespace fake {
GapCallback gap = nullptr;
void* gap_arg = nullptr;
bool permit_connection = true, subscribed = false;
unsigned scan_calls = 0, write_attempts = 0, fail_write = 0, terminations = 0;
std::vector<std::vector<uint8_t>> writes;
std::function<void()> after_write;
}

static agenda::Bytes accepted() {
    agenda::Bytes all;
    for (const auto& chunk : fake::writes) all.insert(all.end(), chunk.begin(), chunk.end());
    return all;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string scenario = argv[1];
    printer::start();
    assert(printer::ensure_ready(100));
    assert(printer::ready());
    assert(fake::subscribed && fake::scan_calls == 1);
    int completed = 0;
    const auto progress = [&](int current, int total) {
        assert(current == ++completed);
        assert(total == 20);
        // Every reported row must already have all 56 bytes accepted.
        assert(accepted().size() == static_cast<size_t>(current * 56));
    };
    printer::begin_job();
    if (scenario == "cancel_before") {
        printer::cancel();
        assert(!printer::print_text({"A"}, progress));
        assert(fake::writes.empty() && completed == 0 && printer::cancelled());
    } else if (scenario == "cancel_frame") {
        fake::after_write = [] { if (fake::writes.size() == 1) printer::cancel(); };
        assert(!printer::print_text({"A"}, progress));
        auto row = agenda::text_row("A", 0);
        assert(accepted() == agenda::frame(0xa2, agenda::Bytes(row.begin(), row.end())));
        assert(fake::writes.size() == 3);
        assert(fake::writes[0].size() == 20 && fake::writes[1].size() == 20 && fake::writes[2].size() == 16);
        assert(completed == 1 && fake::terminations == 0);
    } else if (scenario == "success") {
        assert(printer::print_text({"A"}, progress));
        agenda::Bytes expected;
        for (unsigned y = 0; y < 20; ++y) {
            auto row = agenda::text_row("A", y);
            auto frame = agenda::frame(0xa2, agenda::Bytes(row.begin(), row.end()));
            expected.insert(expected.end(), frame.begin(), frame.end());
        }
        // Independent capture-style final feed bytes (CRC calculated by fixture).
        const agenda::Bytes feed = {0x51,0x78,0xa1,0,2,0,96,0,0xf5,0xff};
        expected.insert(expected.end(), feed.begin(), feed.end());
        assert(accepted() == expected);
        assert(completed == 20 && fake::terminations == 0);
    } else if (scenario == "write_failure") {
        fake::fail_write = 2;
        assert(!printer::print_text({"A"}, progress));
        assert(fake::write_attempts == 2 && fake::writes.size() == 1);
        assert(completed == 0 && fake::terminations == 1 && !printer::ready());
        // Reusing the failed job must not append another frame to a partial one.
        fake::permit_connection = false;
        assert(!printer::print_text({"B"}, progress));
        assert(fake::write_attempts == 2 && fake::writes.size() == 1);
    } else if (scenario == "raster_options") {
        unsigned generated=0,reported=0;
        printer::PrintOptions options;options.chunk_delay_ms=10;options.end_feed_steps=48;
        assert(printer::print_raster(2,[&](unsigned y){assert(y==generated++);agenda::Row row{};row[y]=1;return row;},[&](int n,int total){assert(total==2&&n==int(++reported));},options));
        assert(generated==2&&reported==2);
        auto bytes=accepted();assert(bytes.size()==122);
        assert(bytes[0]==0x51&&bytes[1]==0x78&&bytes[2]==0xa2&&bytes[4]==48&&bytes[6]==1&&bytes[7]==0);
        assert(bytes[56+6]==0&&bytes[56+7]==1);
        agenda::Bytes final(bytes.end()-10,bytes.end());
        assert(final==agenda::Bytes({0x51,0x78,0xa1,0,2,0,0x30,0,0xf9,0xff}));
        auto count=fake::writes.size();options.end_feed_steps=2001;
        assert(!printer::print_raster(2,[](unsigned){return agenda::Row{};},[](int,int){},options));
        assert(fake::writes.size()==count);
    } else {
        assert(false && "unknown scenario");
    }
    std::cout << scenario << " OK\n";
}
