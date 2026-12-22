#include <stdint.h>
#include "mouse/mouse.h"
#include "keyboard/keyboard.h"
#include "pic8089.h"

volatile uint64_t pit_ticks = 0;

void irq0_handler(void) {
    pit_ticks++;
}

void irq12_handler(void) {
    mouse_irq_handler();
}

void irq_dispatch(uint64_t irq) {
    if (irq == 7 || irq == 15) {
        if (!(pic_get_isr() & (1 << irq))) {
            if (irq == 15)
                pic_send_eoi(2);
            return;
        }
    }

    switch (irq) {
        case 0:  irq0_handler();  break;
        case 1:  irq1_handler();  break;
        case 12: irq12_handler(); break;
        default: break;
    }

    pic_send_eoi((uint8_t)irq);
}
