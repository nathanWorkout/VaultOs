#include "mouse.h"
#include "io.h"
#include "pic8089.h"
#include "framebuffer.h"
#include "../../serial/com1.h"
#include <stdint.h>

static volatile MouseState state;
static uint8_t packet[3];
static volatile uint8_t packet_idx = 0;
static int mouse_ready = 0;

#define PS2_TIMEOUT 1000000

static int ps2_wait_write(void) {
    for (int i = 0; i < PS2_TIMEOUT; i++)
        if (!(inb(PS2_STATUS) & 0x02)) return 0;
    return -1;
}

static int ps2_wait_read(void) {
    for (int i = 0; i < PS2_TIMEOUT; i++)
        if (inb(PS2_STATUS) & 0x01) return 0;
    return -1;
}

static int ps2_send_cmd(uint8_t cmd) {
    if (ps2_wait_write() != 0) return -1;
    outb(PS2_CMD, cmd);
    return 0;
}

static int ps2_send_data(uint8_t data) {
    if (ps2_wait_write() != 0) return -1;
    outb(PS2_DATA, data);
    return 0;
}

static int ps2_read(uint8_t *out) {
    if (ps2_wait_read() != 0) return -1;
    *out = inb(PS2_DATA);
    return 0;
}

static void ps2_flush(void) {
    int timeout = 1000;
    while ((inb(PS2_STATUS) & 0x01) && timeout--) {
        inb(PS2_DATA);
    }
}

static int mouse_cmd(uint8_t cmd) {
    uint8_t ack;
    if (ps2_send_cmd(0xD4) != 0) return -1;
    if (ps2_send_data(cmd) != 0) return -1;
    if (ps2_read(&ack) != 0) return -1;
    return ack == 0xFA ? 0 : -1;
}

static void mouse_fail(const char *step) {
    serial_print("[MOUSE] disabled, no answer at step: ");
    serial_print(step);
    serial_print("\n");
    ps2_send_cmd(0xAE);
    ps2_flush();
    __asm__ volatile ("sti");
}

void mouse_init(void) {
    serial_println("[MOUSE] init start");
    Canvas cv = fb_get_canvas();

    state.x = cv.width / 2;
    state.y = cv.height / 2;
    state.x_min = 0;
    state.y_min = 0;
    state.x_max = (int32_t)cv.width - 1;
    state.y_max = (int32_t)cv.height - 1;
    state.left = state.right = state.middle = 0;
    packet_idx = 0;

    __asm__ volatile ("cli");

    if (ps2_send_cmd(0xAD) != 0) { mouse_fail("disable keyboard"); return; }
    ps2_flush();

    if (ps2_send_cmd(0xA8) != 0) { mouse_fail("enable aux port"); return; }

    uint8_t config;
    if (ps2_send_cmd(0x20) != 0 || ps2_read(&config) != 0) { mouse_fail("read config"); return; }
    serial_print("[MOUSE] config byte : ");
    serial_print_hex(config);
    serial_print("\n");

    config |= 0x02;
    config &= ~0x20;
    if (ps2_send_cmd(0x60) != 0 || ps2_send_data(config) != 0) { mouse_fail("write config"); return; }

    if (mouse_cmd(0xFF) != 0) { mouse_fail("reset"); return; }
    uint8_t byte;
    if (ps2_read(&byte) != 0 || byte != 0xAA) { mouse_fail("self test"); return; }
    ps2_read(&byte);

    if (mouse_cmd(0xF6) != 0) { mouse_fail("set defaults"); return; }
    if (mouse_cmd(0xF4) != 0) { mouse_fail("enable reporting"); return; }

    ps2_send_cmd(0xAE);
    ps2_flush();

    mouse_ready = 1;
    pic_clear_mask(2);
    pic_clear_mask(12);

    __asm__ volatile ("sti");
    serial_println("[MOUSE] init done");
}

void mouse_irq_handler(void) {
    while ((inb(PS2_STATUS) & 0x21) == 0x21) {
        uint8_t byte = inb(PS2_DATA);
        if (!mouse_ready) continue;

        if (packet_idx == 0 && !(byte & 0x08))
            continue;

        packet[packet_idx++] = byte;
        if (packet_idx < 3) continue;
        packet_idx = 0;

        if (packet[0] & 0xC0)
            continue;

        state.left   = packet[0] & 1;
        state.right  = (packet[0] >> 1) & 1;
        state.middle = (packet[0] >> 2) & 1;

        int32_t dx = (int32_t)packet[1] - ((packet[0] & 0x10) ? 256 : 0);
        int32_t dy = (int32_t)packet[2] - ((packet[0] & 0x20) ? 256 : 0);

        int32_t x = state.x + dx;
        int32_t y = state.y - dy;

        if (x < state.x_min) x = state.x_min;
        if (x > state.x_max) x = state.x_max;
        if (y < state.y_min) y = state.y_min;
        if (y > state.y_max) y = state.y_max;

        state.x = x;
        state.y = y;
    }
}

volatile MouseState *mouse_get_state(void) {
    return &state;
}
