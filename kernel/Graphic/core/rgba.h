#ifndef COLOR_H
#define COLOR_H
#include <stdint.h>

extern uint8_t fb_red_shift;
extern uint8_t fb_green_shift;
extern uint8_t fb_blue_shift;

#define RGB(color) rgba(((color) >> 16) & 0xFF, ((color) >> 8) & 0xFF, (color) & 0xFF, 0xFF)

static inline uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    (void)a;
    return ((uint32_t)r << fb_red_shift) | ((uint32_t)g << fb_green_shift) | ((uint32_t)b << fb_blue_shift);
}

static inline uint8_t rgba_red(uint32_t c)   { return (c >> fb_red_shift)   & 0xFF; }
static inline uint8_t rgba_green(uint32_t c) { return (c >> fb_green_shift) & 0xFF; }
static inline uint8_t rgba_blue(uint32_t c)  { return (c >> fb_blue_shift)  & 0xFF; }

#endif
