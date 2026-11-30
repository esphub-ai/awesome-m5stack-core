#pragma once
#include "lvgl.h"
#define BSP_CAPS_IMU 0
#define BSP_LCD_V_RES 240
static inline lv_display_t *bsp_display_start(void) { return lv_display_get_default(); }
static inline void bsp_display_lock(int timeout) { (void)timeout; }
static inline void bsp_display_unlock(void) {}
static inline void bsp_display_backlight_on(void) {}
static inline lv_indev_t *bsp_display_get_input_dev(void) { return lv_indev_get_next(NULL); }
static inline void bsp_display_rotate(lv_display_t *d, lv_display_rotation_t r) { lv_display_set_rotation(d, r); }
