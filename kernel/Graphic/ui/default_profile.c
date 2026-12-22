#include <stdint.h>
#include <stddef.h>
#include "app_bar.h"
#include "rgba.h"
#include "framebuffer.h"
#include "2d_renderer.h"
#include "tty.h"
#include "gfx.h"
#include "sdf.h"
#include "ssaa.h"
#include "io.h"

#define SCALE 1
#define CHAR_W (8 * SCALE)
#define CHAR_H (16 * SCALE)

#include "wallpaper/png.h"

void default_profile_init(Canvas cv, PngContext wallpaper) {
    tty_clear();

    if (wallpaper.pixels != NULL && wallpaper.bytes_per_pixel != 0) {
        uint32_t bpp = wallpaper.bytes_per_pixel;
        uint64_t stride = (uint64_t)wallpaper.width * bpp + 1;

        for (uint32_t y = 0; y < wallpaper.height && y < (uint32_t)cv.height; y++) {
            uint64_t row_start = y * stride + 1;
            for (uint32_t x = 0; x < wallpaper.width && x < (uint32_t)cv.width; x++) {
                const uint8_t *px = wallpaper.pixels + row_start + (uint64_t)x * bpp;
                uint8_t r, g, b, a = 255;
                if (bpp >= 3) {
                    r = px[0]; g = px[1]; b = px[2];
                    if (bpp == 4) a = px[3];
                } else {
                    r = g = b = px[0];
                    if (bpp == 2) a = px[1];
                }
                put_pixel(&cv, x, y, rgba(r, g, b, a));
            }
        }
    } else {
        color_screen(&cv, rgba(13, 137, 203, 255));
    }
}
