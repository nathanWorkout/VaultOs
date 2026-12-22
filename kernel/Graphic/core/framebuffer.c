#include <stddef.h>
#include <limine.h>
#include "gfx.h"
#include "framebuffer.h"
#include "rgba.h"

static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST,
    .revision = 0
};

uint8_t fb_red_shift   = 16;
uint8_t fb_green_shift = 8;
uint8_t fb_blue_shift  = 0;

int fb_available(void) {
    if (fb_request.response == NULL || fb_request.response->framebuffer_count == 0)
        return 0;
    struct limine_framebuffer *fb = fb_request.response->framebuffers[0];
    if (fb->bpp != 32 || fb->memory_model != LIMINE_FRAMEBUFFER_RGB)
        return 0;
    if (fb->red_mask_size != 8 || fb->green_mask_size != 8 || fb->blue_mask_size != 8)
        return 0;
    return 1;
}

Canvas fb_get_canvas(void) {
    struct limine_framebuffer *fb = fb_request.response->framebuffers[0];
    fb_red_shift   = fb->red_mask_shift;
    fb_green_shift = fb->green_mask_shift;
    fb_blue_shift  = fb->blue_mask_shift;
    Canvas cv = {
        .address = (uint32_t *)fb->address,
        .width   = fb->width,
        .height  = fb->height,
        .pitch   = fb->pitch,
    };
    return cv;
}
