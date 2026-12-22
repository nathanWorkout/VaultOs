#include "io.h"
#include "pit.h"
#include <stdint.h>

// Canal 0
// Mode 3 (square wave)
// Access 16 bits
// Binary format
void pit_init(uint32_t freq) {
    if (freq < 19) freq = 19;
    if (freq > 1193182) freq = 1193182;
    uint32_t divider = 1193182 / freq;
    if (divider > 0xFFFF) divider = 0xFFFF;
    outb(COMMAND_REGISTER, 0x36);
    outb(CANAL0, divider & 0xFF); // low byte
    outb(CANAL0, divider >> 8);   // high byte
}
