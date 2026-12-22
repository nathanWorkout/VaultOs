#include <stdint.h>
#include "gfx.h"
#include "2d_renderer.h"
#include "ssaa.h"
#include "sdf.h"
#include "rgba.h"
#include "wolf.h"
#include "font.h"
#include "2d_renderer.h"
#include "isr.h"
#include "idt.h"
#include "com1.h"
#include "framebuffer.h"
#include <stddef.h>


static void draw_hex(Canvas *cv, int x, int y, uint64_t val, uint32_t color) {
    char buf[19];
    buf[0] = '0'; buf[1] = 'x';
    const char hex[] = "0123456789ABCDEF";
    for (int i = 15; i >= 0; i--) {
        buf[2 + i] = hex[val & 0xF];
        val >>= 4;
    }
    buf[18] = '\0';
    draw_string(cv, buf, x, y, color, 1);
}

static void draw_dec(Canvas *cv, int x, int y, uint64_t val, uint32_t color) {
    char buf[12];
    int i = 10;
    buf[11] = '\0';
    if (val == 0) { 
        buf[i--] = '0';
    }
    else { 
        while (val > 0) { 
            buf[i--] = '0' + (val % 10); val /= 10; 
        } 
    }
    draw_string(cv, buf + i + 1, x, y, color, 2);
}

void draw_error_screen(Canvas *cv, const uint32_t *data, int w, int h) {
    for (int dy = 0; dy < (int)cv->height; dy++) {
        for (int dx = 0; dx < (int)cv->width; dx++) {
            int src_x = (int)((int64_t)dx * w / (int64_t)cv->width);
            int src_y = (int)((int64_t)dy * h / (int64_t)cv->height);
            put_pixel(cv, dx, dy, RGB(data[src_y * w + src_x]));
        }
    }
}


void draw_string_panic(Canvas *cv) {
    int x = 40; 
    int y = 40;
    draw_string(cv, "888     888                  888 888          .d88888b.   .d8888b. ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "888     888                  888 888         d88P\"Y88b d88P  Y88b ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "Y88b   d88P 8888b.  888  888 888 888888      888     888  \"Y888b.   ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "Y88b d88P     \"88b 888  888 888 888         888     888     \"Y88b. ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "  Y88o88P  .d888888 888  888 888 888  888888 888     888       \"888 ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "   Y888P   888  888 Y88b 888 888 Y88b.       Y88b. .d88P Y88b  d88P ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
    draw_string(cv, "    Y8P    \"Y888888  \"Y88888 888  \"Y888       \"Y88888P\"   \"Y8888P\"  ", x, y, rgba(255, 220, 50, 255), 1); y += 16;
}

static volatile int panic_depth = 0;

static const char *exception_name(uint64_t num) {
    switch (num) {
        case 0:  return "Division by zero";
        case 1:  return "Debug";
        case 2:  return "NMI";
        case 3:  return "Breakpoint";
        case 4:  return "Overflow";
        case 5:  return "Bound range exceeded";
        case 6:  return "Invalid operation";
        case 7:  return "Device not available";
        case 8:  return "Double fault";
        case 10: return "Invalid TSS";
        case 11: return "Segment not present";
        case 12: return "Stack segment fault";
        case 13: return "General protection fault";
        case 14: return "Page fault";
        case 16: return "x87 FPU exception";
        case 17: return "Alignment check";
        case 18: return "Machine check";
        case 19: return "SIMD FP exception";
        case 20: return "Virtualization exception";
        case 21: return "Control protection";
        case 29: return "VMM communication";
        case 30: return "Security exception";
        default: return "Unknown exception";
    }
}

static void serial_reg(const char *name, uint64_t value) {
    serial_print(name);
    serial_print_hex(value);
    serial_print("\n");
}

static void panic_serial(const char *msg, interrupt_frame_t *frame, uint64_t cr2) {
    serial_print("\n[PANIC] ");
    serial_print(msg);
    serial_print("\n");
    if (frame == NULL) return;
    serial_reg("[PANIC] vector  = ", frame->num);
    serial_reg("[PANIC] errcode = ", frame->error_code);
    serial_reg("[PANIC] CR2     = ", cr2);
    serial_reg("[PANIC] RIP     = ", frame->rip);
    serial_reg("[PANIC] RSP     = ", frame->rsp);
    serial_reg("[PANIC] RFLAGS  = ", frame->rflags);
    serial_reg("[PANIC] CS      = ", frame->cs);
    serial_reg("[PANIC] RAX     = ", frame->rax);
    serial_reg("[PANIC] RBX     = ", frame->rbx);
    serial_reg("[PANIC] RCX     = ", frame->rcx);
    serial_reg("[PANIC] RDX     = ", frame->rdx);
    serial_reg("[PANIC] RSI     = ", frame->rsi);
    serial_reg("[PANIC] RDI     = ", frame->rdi);
    serial_reg("[PANIC] RBP     = ", frame->rbp);
}

static void panic_halt(void) {
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

static void panic_draw(Canvas *cv, const char *msg, interrupt_frame_t *frame, uint64_t cr2) {
    draw_error_screen(cv, wolf_data, WOLF_W, WOLF_H);
    draw_string_panic(cv);

    int x = 40;
    int y = 40 + 8 * 16 + 8;

    draw_rectangle(cv, x, y, 8 * 12 * 2, 16 * 2, rgba(255, 0, 0, 255));
    draw_string(cv, "KERNEL PANIC", x, y, rgba(255, 255, 255, 255), 2);
    y += 16 * 2 + 8;

    draw_string(cv, "You broke the system. Congrats.", x, y, rgba(255, 255, 255, 255), 1);
    y += 16 + 4;

    int rx = cv->width / 2 - 20;
    int ry = 30;
    int rw = cv->width / 2 + 10;
    int rh = frame ? 400 : 120;

    draw_rectangle(cv, rx,           ry,          rw, 1,  rgba(80, 255, 200, 255));
    draw_rectangle(cv, rx,           ry + rh - 1, rw, 1,  rgba(80, 255, 200, 255));
    draw_rectangle(cv, rx,           ry,          1,  rh, rgba(80, 255, 200, 255));
    draw_rectangle(cv, rx + rw - 1,  ry,          1,  rh, rgba(80, 255, 200, 255));
    draw_rectangle(cv, rx + 8, ry - 4, 8 * 16 * 2, 9, rgba(10, 10, 30, 255));
    draw_string(cv, " Exception info ", rx + 8, ry - 4, rgba(80, 255, 200, 255), 1);

    int tx = rx + 16;
    int ty = ry + 16;

    if (frame == NULL) {
        draw_string(cv, "Reason    :", tx, ty, rgba(150, 150, 150, 255), 2);
        ty += 28;
        draw_string(cv, msg, tx, ty, rgba(255, 80, 80, 255), 2);
        return;
    }

    draw_string(cv, "Exception :", tx, ty, rgba(150, 150, 150, 255), 2);
    draw_dec(cv, tx + 12 * 8 * 2, ty, frame->num, rgba(255, 80, 80, 255));
    ty += 28;

    draw_string(cv, "Error     :", tx, ty, rgba(150, 150, 150, 255), 2);
    draw_string(cv, msg, tx + 12 * 8 * 2, ty, rgba(255, 80, 80, 255), 2);
    ty += 28;

    draw_string(cv, "Err code  :", tx, ty, rgba(150, 150, 150, 255), 2);
    draw_hex(cv, tx + 12 * 8 * 2, ty, frame->error_code, rgba(255, 220, 50, 255));
    ty += 28 + 8;

    draw_rectangle(cv, tx, ty, rw - 32, 1, rgba(80, 255, 200, 150));
    ty += 12;

    const char *names[] = { "RIP    :", "RSP    :", "RFLAGS :", "CS     :", "CR2    :",
                            "RAX    :", "RBX    :", "RCX    :", "RDX    :", "RSI    :", "RDI    :" };
    uint64_t values[] = { frame->rip, frame->rsp, frame->rflags, frame->cs, cr2,
                          frame->rax, frame->rbx, frame->rcx, frame->rdx, frame->rsi, frame->rdi };

    for (int i = 0; i < 11; i++) {
        draw_string(cv, names[i], tx, ty, rgba(150, 150, 150, 255), 2);
        draw_hex(cv, tx + 9 * 8 * 2, ty, values[i], rgba(255, 220, 50, 255));
        ty += 24;
    }
}

void kernel_panic_init(Canvas *cv, interrupt_frame_t *frame) {
    __asm__ volatile ("cli");
    int depth = ++panic_depth;

    uint64_t cr2;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));

    const char *msg = frame ? exception_name(frame->num) : "Kernel panic";
    panic_serial(msg, frame, cr2);

    if (depth == 1)
        panic_draw(cv, msg, frame, cr2);
    else
        serial_print("[PANIC] nested panic, screen not redrawn\n");

    serial_print("[PANIC] end\n");
    panic_halt();
}

void kernel_panic_msg(const char *msg) {
    __asm__ volatile ("cli");
    int depth = ++panic_depth;

    panic_serial(msg, NULL, 0);

    if (depth == 1) {
        Canvas cv = fb_get_canvas();
        panic_draw(&cv, msg, NULL, 0);
    }

    serial_print("[PANIC] end\n");
    panic_halt();
}
