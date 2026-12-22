#ifndef IDT_H
#define IDT_H

#include <stdint.h>

typedef struct __attribute__((packed)) {
    uint16_t offset_low;     // bits 0-15
    uint16_t selector;       // segment selector (CS)
    uint8_t  ist;            // bits 0-2 = IST. rest at 0
    uint8_t  type_attr;      // type + flags
    uint16_t offset_mid;     // bits 16-31
    uint32_t offset_high;    // bits 32-63
    uint32_t zero;           // reserved (must be equal to 0 by intel)
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idtr_t;

extern idt_entry_t idt[256];

#define IST_NONE 0
#define IST_DF   1
#define IST_NMI  2

void idt_set_entry(uint8_t num, uint64_t base, uint16_t selector, uint8_t flags, uint8_t ist);
void idt_init(void);

#endif
