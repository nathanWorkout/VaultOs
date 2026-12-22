#include <stdint.h>
#include "gfx.h"
#include "ssaa.h"
#include "sqrt.h"
#include "rgba.h"
#include "wolf.h"

int64_t clamp(int64_t x, int64_t min, int64_t max) {
    if (x < min) return min;
    if (x > max) return max;
    return x;
}

void draw_circle_sdf(Canvas *cv, int xc, int yc, int R, uint32_t color) {
    uint8_t cr = rgba_red(color);
    uint8_t cg = rgba_green(color);
    uint8_t cb = rgba_blue(color);

    for (int y = yc - R - 1; y <= yc + R + 1; y++) {
        for (int x = xc - R - 1; x <= xc + R + 1; x++) {
            int64_t dx = (x-xc);
            int64_t dy = (y-yc);


            int64_t distance = isqrt_milli(dx*dx + dy*dy);
            int64_t d = distance - R * 1000;
            
            int64_t coverage = clamp(500 - d/4, 0, 1000);

            if (coverage <= 0) continue;
            if (x < 0 || y < 0 || (uint64_t)x >= cv->width || (uint64_t)y >= cv->height) continue;
            uint64_t index = ((uint64_t)y * (cv->pitch / 4)) + (uint64_t)x;
            uint32_t bg = cv->address[index];
            uint8_t br  = rgba_red(bg);
            uint8_t bg_ = rgba_green(bg);
            uint8_t bb  = rgba_blue(bg);
            uint8_t r = (uint8_t)((cr * coverage + br * (1000 - coverage)) / 1000);
            uint8_t g = (uint8_t)((cg * coverage + bg_ * (1000 - coverage)) / 1000);
            uint8_t b = (uint8_t)((cb * coverage + bb * (1000 - coverage)) / 1000);

            put_pixel(cv, x, y, rgba(r, g, b, 0xFF));
        }
    }
}

void draw_trait(Canvas *cv, int px, int py, int64_t dist, int64_t thickness, uint32_t color) {
    int64_t coverage = clamp(1000 - (dist - thickness) * 1000 / thickness, 0, 1000);
    if (coverage <= 0) return;
    if (px < 0 || py < 0 || (uint64_t)px >= cv->width || (uint64_t)py >= cv->height) return;

    uint8_t cr = rgba_red(color);
    uint8_t cg = rgba_green(color);
    uint8_t cb = rgba_blue(color);

    uint32_t bg = cv->address[(uint64_t)py * (cv->pitch / 4) + (uint64_t)px];
    uint8_t br  = rgba_red(bg);
    uint8_t bg_ = rgba_green(bg);
    uint8_t bb  = rgba_blue(bg);

    uint8_t r = (cr * coverage + br * (1000 - coverage)) / 1000;
    uint8_t g = (cg * coverage + bg_ * (1000 - coverage)) / 1000;
    uint8_t b = (cb * coverage + bb * (1000 - coverage)) / 1000;

    put_pixel(cv, px, py, rgba(r, g, b, 0xFF));
}

