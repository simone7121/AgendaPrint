#include "printer_target.h"
#include <cassert>
int main() {
    if(std::strlen(AGENDAPRINT_PRINTER_ADDRESS)==0) {
        assert(!printer_target::configured());
        const uint8_t any[]={1,2,3,4,5,6};
        assert(!printer_target::matches(any));
        return 0;
    }
    uint8_t bytes[6]{};
    assert(printer_target::parse("02:AB:CD:01:23:45",bytes));
    assert(bytes[0]==0x45 && bytes[1]==0x23 && bytes[5]==2);
    assert(printer_target::parse("02:ab:cd:01:23:45",bytes));
    assert(!printer_target::parse("",bytes));
    assert(!printer_target::parse("00:00:00:00:00:00",bytes));
    assert(!printer_target::parse("02:AB:CD:01:23:45:67",bytes));
    assert(!printer_target::parse("02:AB:CD:01:23:4Z",bytes));
    assert(!printer_target::parse("02-AB-CD-01-23-45",bytes));
    const uint8_t wrong[]={2,0,0,0,0,1},correct[]={1,0,0,0,0,2};
    assert(!printer_target::matches(wrong));
    assert(printer_target::matches(correct));
}
