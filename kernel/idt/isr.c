#include "isr.h"
#include "idt.h"
#include "kernel_panic.h"
#include "framebuffer.h"
#include "gfx.h"
#include <stdint.h>
#include "com1.h"

// Registers the assembly stubs in the IDT and defines the C handler called by isr_common during a CPU exception

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

/*
 * kernel code segment : segment used to execute interrupt handlers
 * idt gate interrupt  : 64 bit interrupt gate (disables interrupts on entry, ring 0 only)
 */
#define KERNEL_CODE_SEGMENT 0x08 // kernel code, GDT, ring 0
#define IDT_GATE_INTERRUPT 0x8E // present, ring 0, not a segment descriptor, 64 bits interrupt gate

void isr_init(void) {
    static void (*isr_table[32])() = {
        isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7,
        isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };

    static void (*irq_table[16])(void) = {
        irq0,  irq1,  irq2,  irq3,  irq4,  irq5,  irq6,  irq7,
        irq8,  irq9,  irq10, irq11, irq12, irq13, irq14, irq15
    };

    for (int i = 0; i < 32; i++) {
        uint8_t ist = IST_NONE;
        if (i == 8)            ist = IST_DF;
        if (i == 2 || i == 18) ist = IST_NMI;
        idt_set_entry(i, (uint64_t)isr_table[i], KERNEL_CODE_SEGMENT, IDT_GATE_INTERRUPT, ist);
    }

    for (int i = 0; i < 16; i++)
        idt_set_entry(32 + i, (uint64_t)irq_table[i], KERNEL_CODE_SEGMENT, IDT_GATE_INTERRUPT, IST_NONE);
}

// called by isr_commun (assembbly) on any COPU exeption
void isr_handler(interrupt_frame_t* frame) {
    if (frame->num == 1 || frame->num == 3) {
        serial_print(frame->num == 3 ? "[ISR] breakpoint at " : "[ISR] debug trap at ");
        serial_print_hex(frame->rip);
        serial_print("\n");
        return;
    }
    Canvas cv = fb_get_canvas();
    kernel_panic_init(&cv, frame);
}
