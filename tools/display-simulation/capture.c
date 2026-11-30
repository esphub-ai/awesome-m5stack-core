// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "lvgl.h"
#include "main.c" // pinned esp-bsp example chosen by the build script

static uint8_t draw_buffer[320 * 240 * 4];
static const char *snapshot;

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    if (snapshot) {
        FILE *out = fopen(snapshot, "wb");
        if (!out) exit(1);
        int width = lv_area_get_width(area), height = lv_area_get_height(area);
        if (width * height != 320 * 240) exit(2);
        fprintf(out, "P6\n%d %d\n255\n", width, height);
        for (int i = 0; i < width * height; ++i) {
            fputc(pixels[4*i+2], out);
            fputc(pixels[4*i+1], out);
            fputc(pixels[4*i], out);
        }
        fclose(out);
        snapshot = NULL;
    }
    lv_display_flush_ready(display);
}

static void save(const char *filename)
{
    snapshot = filename;
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    if (snapshot) exit(3);
}

static void advance(int ms)
{
    for (int i = 0; i < ms; i += 5) {
        lv_tick_inc(5);
        lv_timer_handler();
    }
}

int main(void)
{
    lv_init();
    lv_display_t *d = lv_display_create(320, 240);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_buffers(d, draw_buffer, NULL, sizeof(draw_buffer), LV_DISPLAY_RENDER_MODE_FULL);
    lv_indev_set_type(lv_indev_create(), LV_INDEV_TYPE_ENCODER);
    app_main();
#ifdef ROTATION_DEMO
    advance(100);
    save("rotation-0.ppm");
    lv_obj_t *controls = lv_obj_get_child(lv_screen_active(), -1);
    lv_obj_t *right = lv_obj_get_child(controls, -1);
    lv_obj_send_event(right, LV_EVENT_CLICKED, NULL);
    advance(100);
    save("rotation-90.ppm");
    lv_obj_send_event(right, LV_EVENT_CLICKED, NULL);
    advance(100);
    save("rotation-180.ppm");
#else
    advance(120);
    save("arc-animation.ppm");
    advance(400);
    save("arc-sweep.ppm");
    advance(350);
    save("wordmark-fade.ppm");
    advance(700);
    save("wordmark-complete.ppm");
#endif
    return 0;
}
