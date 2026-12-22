#include <stdint.h>
#include <stdbool.h>
#include "io.h"
#include "ring_buffer.h"
#include "pic8089.h"

static bool shift;

static char scancode_table[128] = {
    [0x01] = 27,   // ESC
    [0x02] = '1',
    [0x03] = '2',
    [0x04] = '3',
    [0x05] = '4',
    [0x06] = '5',
    [0x07] = '6',
    [0x08] = '7',
    [0x09] = '8',
    [0x0A] = '9',
    [0x0B] = '0',
    [0x0C] = '-',
    [0x0D] = '=',
    [0x0E] = '\b',
    [0x0F] = '\t',

    [0x10] = 'q',
    [0x11] = 'w',
    [0x12] = 'e',
    [0x13] = 'r',
    [0x14] = 't',
    [0x15] = 'y',
    [0x16] = 'u',
    [0x17] = 'i',
    [0x18] = 'o',
    [0x19] = 'p',
    [0x1A] = '[',
    [0x1B] = ']',
    [0x1C] = '\n',

    [0x1E] = 'a',
    [0x1F] = 's',
    [0x20] = 'd',
    [0x21] = 'f',
    [0x22] = 'g',
    [0x23] = 'h',
    [0x24] = 'j',
    [0x25] = 'k',
    [0x26] = 'l',
    [0x27] = ';',
    [0x28] = '\'',
    [0x29] = '`',

    [0x2B] = '\\',
    [0x2C] = 'z',
    [0x2D] = 'x',
    [0x2E] = 'c',
    [0x2F] = 'v',
    [0x30] = 'b',
    [0x31] = 'n',
    [0x32] = 'm',
    [0x33] = ',',
    [0x34] = '.',
    [0x35] = '/',
    [0x39] = ' ',

    [0x37] = '*',
    [0x4A] = '-',
    [0x4E] = '+',
    [0x53] = '.',
};

static char scancode_table_shift[128] = {
    [0x01] = 27,
    [0x02] = '!',
    [0x03] = '@',
    [0x04] = '#',
    [0x05] = '$',
    [0x06] = '%',
    [0x07] = '^',
    [0x08] = '&',
    [0x09] = '*',
    [0x0A] = '(',
    [0x0B] = ')',
    [0x0C] = '_',
    [0x0D] = '+',
    [0x0E] = '\b',
    [0x0F] = '\t',

    [0x10] = 'Q',
    [0x11] = 'W',
    [0x12] = 'E',
    [0x13] = 'R',
    [0x14] = 'T',
    [0x15] = 'Y',
    [0x16] = 'U',
    [0x17] = 'I',
    [0x18] = 'O',
    [0x19] = 'P',
    [0x1A] = '{',
    [0x1B] = '}',
    [0x1C] = '\n',

    [0x1E] = 'A',
    [0x1F] = 'S',
    [0x20] = 'D',
    [0x21] = 'F',
    [0x22] = 'G',
    [0x23] = 'H',
    [0x24] = 'J',
    [0x25] = 'K',
    [0x26] = 'L',
    [0x27] = ':',
    [0x28] = '"',
    [0x29] = '~',

    [0x2B] = '|',
    [0x2C] = 'Z',
    [0x2D] = 'X',
    [0x2E] = 'C',
    [0x2F] = 'V',
    [0x30] = 'B',
    [0x31] = 'N',
    [0x32] = 'M',
    [0x33] = '<',
    [0x34] = '>',
    [0x35] = '?',
    [0x39] = ' ',

    [0x37] = '*',
    [0x4A] = '-',
    [0x4E] = '+',
    [0x53] = '.',
};

static const char azerty_table[128] = {
    [0x01] = 27,
    [0x02] = '&', [0x04] = '"', [0x05] = '\'', [0x06] = '(', [0x07] = '-',
    [0x09] = '_', [0x0C] = ')', [0x0D] = '=',
    [0x0E] = '\b', [0x0F] = '\t',
    [0x10] = 'a', [0x11] = 'z', [0x12] = 'e', [0x13] = 'r', [0x14] = 't',
    [0x15] = 'y', [0x16] = 'u', [0x17] = 'i', [0x18] = 'o', [0x19] = 'p',
    [0x1A] = '^', [0x1B] = '$', [0x1C] = '\n',
    [0x1E] = 'q', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f', [0x22] = 'g',
    [0x23] = 'h', [0x24] = 'j', [0x25] = 'k', [0x26] = 'l', [0x27] = 'm',
    [0x2B] = '*',
    [0x2C] = 'w', [0x2D] = 'x', [0x2E] = 'c', [0x2F] = 'v', [0x30] = 'b',
    [0x31] = 'n', [0x32] = ',', [0x33] = ';', [0x34] = ':', [0x35] = '!',
    [0x39] = ' ', [0x56] = '<',
    [0x37] = '*', [0x4A] = '-', [0x4E] = '+', [0x53] = '.',
};

static const char azerty_table_shift[128] = {
    [0x01] = 27,
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4', [0x06] = '5',
    [0x07] = '6', [0x08] = '7', [0x09] = '8', [0x0A] = '9', [0x0B] = '0',
    [0x0D] = '+',
    [0x0E] = '\b', [0x0F] = '\t',
    [0x10] = 'A', [0x11] = 'Z', [0x12] = 'E', [0x13] = 'R', [0x14] = 'T',
    [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I', [0x18] = 'O', [0x19] = 'P',
    [0x1C] = '\n',
    [0x1E] = 'Q', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F', [0x22] = 'G',
    [0x23] = 'H', [0x24] = 'J', [0x25] = 'K', [0x26] = 'L', [0x27] = 'M',
    [0x28] = '%',
    [0x2C] = 'W', [0x2D] = 'X', [0x2E] = 'C', [0x2F] = 'V', [0x30] = 'B',
    [0x31] = 'N', [0x32] = '?', [0x33] = '.', [0x34] = '/',
    [0x39] = ' ', [0x56] = '>',
    [0x37] = '*', [0x4A] = '-', [0x4E] = '+', [0x53] = '.',
};

static const char azerty_table_altgr[128] = {
    [0x03] = '~', [0x04] = '#', [0x05] = '{', [0x06] = '[', [0x07] = '|',
    [0x08] = '`', [0x09] = '\\', [0x0A] = '^', [0x0B] = '@', [0x0C] = ']',
    [0x0D] = '}',
};

static int  layout_azerty = 0;
static bool extended;
static bool ctrl;
static bool altgr;
static bool caps_lock;

void keyboard_set_layout(int azerty) {
    layout_azerty = azerty;
}

static char apply_caps(char c) {
    if (!caps_lock) return c;
    if (c >= 'a' && c <= 'z') return c - 'a' + 'A';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
    return c;
}

void irq1_handler(void) {
    uint8_t scancode = inb(0x60); // PS/2 data port

    if (scancode == 0xE0) {
        extended = true;
        return;
    }

    bool release = scancode & 0x80;
    uint8_t code = scancode & 0x7F;

    if (extended) {
        extended = false;
        if (code == 0x38) { altgr = !release; return; }
        if (code == 0x1D) { ctrl  = !release; return; }
        if (release) return;
        if (code == 0x1C) input_push('\n');
        else if (code == 0x35) input_push('/');
        return;
    }

    if (code == 0x2A || code == 0x36) { shift = !release; return; }
    if (code == 0x1D) { ctrl = !release; return; }
    if (code == 0x38) return;
    if (release) return;
    if (code == 0x3A) { caps_lock = !caps_lock; return; }
    if (ctrl) return;

    char c;
    if (layout_azerty) {
        if (altgr) c = azerty_table_altgr[code];
        else       c = shift ? azerty_table_shift[code] : azerty_table[code];
    } else {
        c = shift ? scancode_table_shift[code] : scancode_table[code];
    }
    c = apply_caps(c);
    if (c) input_push(c); // push to ring buffer if key is known
}
