#include "tss.h"
#include "gdt.h"
#include <stdint.h>

// TSS placed in its own section so the linker can align it properly
__attribute__((section(".tss"))) static tss_t tss;

static uint8_t rsp0_stack[8192] __attribute__((aligned(16)));
static uint8_t df_stack[8192]   __attribute__((aligned(16)));
static uint8_t nmi_stack[8192]  __attribute__((aligned(16)));

void tss_init(void) {
    tss.rsp0 = (uint64_t)(rsp0_stack + sizeof(rsp0_stack)); // kernel stack from ring 0 to ring 3 (switching)
    tss.ist1 = (uint64_t)(df_stack + sizeof(df_stack));
    tss.ist2 = (uint64_t)(nmi_stack + sizeof(nmi_stack));
    gdt_set_tss_entry((uint64_t)&tss, sizeof(tss) - 1);
    tss.io_map_base = sizeof(tss); // io_map_base = sizeof(tss) means no I/O allowed from ring 3
    __asm__ volatile ("ltr %%ax" : : "a"(0x28)); // load TSS, selector 0x28 is GDT entry 5
}

uint64_t tss_get_addr(void) {
    return (uint64_t)&tss;
}

uint64_t tss_get_size(void) {
    return sizeof(tss);
}
