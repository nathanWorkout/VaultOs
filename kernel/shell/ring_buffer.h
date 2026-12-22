#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdint.h>
#include "Graphic/gfx.h"

#define RING_BUFFER_SIZE 256

typedef struct {
    char buffer[RING_BUFFER_SIZE];
    volatile uint16_t head;
    volatile uint16_t tail;
} ring_buffer_t;

void input_push(char c);
char input_pop(void);
int input_has_data(void);
char get_key(void);
void shell_run(Canvas *cv);

#endif
