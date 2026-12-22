#ifndef COM1_H
#define COM1_H
#include <stdint.h>

void serial_init(void);
void serial_putchar(char c);
void serial_print(const char *str);
void serial_println(const char *str);
void serial_print_hex(uint64_t n); 

#endif
