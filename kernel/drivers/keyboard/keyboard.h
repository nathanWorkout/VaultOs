#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

void irq1_handler(void);
void keyboard_set_layout(int azerty);

#endif
