#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
#include "Graphic/gfx.h"
#include "Graphic/core/font.h"
#include "Graphic/renderer/2d_renderer.h"
#include "../io/io.h"
#include "../memory/kmalloc.h"
#include "../lib/string.h"

#define SCALE 1
#define CHAR_W (8 * SCALE) // character width in pixels
#define CHAR_H (16 * SCALE) // character height in pixels

static Canvas cv;
static int cursor_x = 0;
static int cursor_y = 0;
static uint32_t color = 0xFFFFFFFF;
static int TTY_COLS;
static int TTY_ROWS;

typedef struct {
    char     ch;
    uint32_t color;
} tty_cell_t;

static tty_cell_t *cells = NULL;

int tty_get_cols(void) { return TTY_COLS; }
int tty_get_rows(void) { return TTY_ROWS; }

void tty_init(Canvas c) {
    cv = c;
    TTY_COLS = cv.width  / CHAR_W;
    TTY_ROWS = cv.height / CHAR_H;
    cursor_x = 0;
    cursor_y = 0;
    cells = kmalloc((uint64_t)TTY_COLS * TTY_ROWS * sizeof(tty_cell_t));
    color_screen(&cv, 0x00000000);
}

static void cell_set(int x, int y, char ch, uint32_t col) {
    if (!cells) return;
    cells[y * TTY_COLS + x].ch    = ch;
    cells[y * TTY_COLS + x].color = col;
}

static void tty_scroll(void) {
    if (!cells) {
        color_screen(&cv, 0x00000000);
        return;
    }
    uint64_t row_bytes = (uint64_t)TTY_COLS * sizeof(tty_cell_t);
    memcpy(cells, cells + TTY_COLS, row_bytes * (TTY_ROWS - 1));
    memset(cells + (uint64_t)(TTY_ROWS - 1) * TTY_COLS, 0, row_bytes);

    color_screen(&cv, 0x00000000);
    for (int y = 0; y < TTY_ROWS - 1; y++) {
        for (int x = 0; x < TTY_COLS; x++) {
            tty_cell_t *c = &cells[y * TTY_COLS + x];
            if (c->ch && c->ch != ' ')
                draw_char(&cv, c->ch, x * CHAR_W, y * CHAR_H, c->color, SCALE);
        }
    }
}

// Print a character, handle special chars (\n \r \t \b) and scroll when reaching bottom
void putchar(char c) {
    switch(c) {
        case '\n': cursor_y++; cursor_x = 0; break;
        case '\r': cursor_x = 0; break;
        case '\t': cursor_x += 4; break;
        case '\b':
            if (cursor_x > 0) {
                cursor_x--;
            } else if (cursor_y > 0) {
                cursor_y--;
                cursor_x = TTY_COLS - 1;
            } else {
                break;
            }
            draw_rectangle(&cv, cursor_x * CHAR_W, cursor_y * CHAR_H, CHAR_W, CHAR_H, 0x000000);
            cell_set(cursor_x, cursor_y, 0, 0);
            break;
        default:
            draw_char(&cv, c, cursor_x * CHAR_W, cursor_y * CHAR_H, color, SCALE);
            cell_set(cursor_x, cursor_y, c, color);
            cursor_x++;
            break;
    }

    if (cursor_x >= TTY_COLS) {
        cursor_x = 0;
        cursor_y++;
    }

    if (cursor_y >= TTY_ROWS) {
        tty_scroll();
        cursor_y = TTY_ROWS - 1;
        cursor_x = 0;
    }
}

// Print a string followed by a newline
void puts(const char *s) {
    while (*s != '\0') {
        putchar(*s);
        s++;
    }
    putchar('\n');
}

static int print_str(const char *s) {
    int count = 0;
    if (s == NULL) s = "(null)";
    while (*s) { putchar(*s++); count++; }
    return count;
}

static int print_unsigned(uint64_t n, int base, int prefix) {
    char buf[24];
    const char digits[] = "0123456789ABCDEF";
    int i = 0, count = 0;
    if (prefix) { putchar('0'); putchar('x'); count += 2; }
    do { buf[i++] = digits[n % base]; n /= base; } while (n);
    while (i > 0) { putchar(buf[--i]); count++; }
    return count;
}

static int print_signed(int64_t n) {
    int count = 0;
    uint64_t u = (uint64_t)n;
    if (n < 0) { putchar('-'); count++; u = (uint64_t)0 - u; }
    return count + print_unsigned(u, 10, 0);
}

// support %c, %s, %d, %u, %x, %p, %%, with l for 64 bits
int printk(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int count = 0;

    while (*fmt) {
        if (*fmt != '%') {
            putchar(*fmt++);
            count++;
            continue;
        }

        fmt++;
        int is_long = 0;
        while (*fmt == 'l') { is_long = 1; fmt++; }

        switch (*fmt) {
            case '\0':
                putchar('%');
                count++;
                va_end(args);
                return count;
            case '%':
                putchar('%');
                count++;
                break;
            case 'c':
                putchar((char)va_arg(args, int));
                count++;
                break;
            case 's':
                count += print_str(va_arg(args, const char *));
                break;
            case 'd':
            case 'i':
                count += print_signed(is_long ? va_arg(args, int64_t) : va_arg(args, int));
                break;
            case 'u':
                count += print_unsigned(is_long ? va_arg(args, uint64_t) : va_arg(args, unsigned int), 10, 0);
                break;
            case 'x':
                count += print_unsigned(is_long ? va_arg(args, uint64_t) : va_arg(args, unsigned int), 16, 1);
                break;
            case 'p':
                count += print_unsigned((uint64_t)va_arg(args, void *), 16, 1);
                break;
            default:
                putchar('%');
                putchar(*fmt);
                count += 2;
                break;
        }
        fmt++;
    }

    va_end(args);
    return count;
}

void tty_set_color(uint32_t c) {
    color = c;
}

void tty_clear(void) {
    color_screen(&cv, 0x00000000);
    if (cells)
        memset(cells, 0, (uint64_t)TTY_COLS * TTY_ROWS * sizeof(tty_cell_t));
    cursor_x = 0;
    cursor_y = 0;
}


// work only in vm
void tty_reboot(void) {
    __asm__ volatile ("cli");

    for (int i = 0; i < 100000 && (inb(0x64) & 0x02); i++)
        io_wait();
    outb(0x64, 0xFE);
    for (int i = 0; i < 100000; i++)
        io_wait();

    outb(0xCF9, 0x02);
    io_wait();
    outb(0xCF9, 0x06);
    for (int i = 0; i < 100000; i++)
        io_wait();

    static const struct __attribute__((packed)) {
        uint16_t limit;
        uint64_t base;
    } null_idt = { 0, 0 };
    __asm__ volatile ("lidt %0\n\tint3" : : "m"(null_idt));

    while (1) __asm__ volatile("hlt");
}

void tty_draw_cursor(int visible) {
    uint32_t col = visible ? color : 0x000000;
    draw_rectangle(&cv, cursor_x * CHAR_W, cursor_y * CHAR_H, CHAR_W, CHAR_H, col);
}
