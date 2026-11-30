/*
 * CoreMatrix User Demo — Pure Native ESP-IDF + EspHub SDK v9.1.0 + M5Unified 0.3.1
 *
 * Architecture:
 *   Layer 1 (Launcher): 12x12 pixel-art icon carousel + pagination bar + smooth slide transitions.
 *     - BtnA click : previous demo icon
 *     - BtnC click : next demo icon
 *     - BtnB click : launch active demo
 *     - BtnA hold  : cycle global brightness (low / mid / high)
 *     - BtnC hold  : toggle buzzer mute
 *
 *   Layer 2 (Active Demo): BtnA / BtnB / BtnC short clicks belong exclusively to the active demo.
 *     - BtnB hold (600 ms) : universal HOME / return to Launcher
 *
 *   Always-on EspHub remote control (devices_send JSON):
 *     - {"cmd":"app","name":"launcher|clock|sand|snake|life|board|status"}
 *     - {"cmd":"text","msg":"HELLO OKOU!"}
 *     - {"cmd":"bitmap","rows":[u16 x 16]}
 *     - {"cmd":"brightness","value":0..255}
 *     - {"cmd":"mute","value":true|false}
 *     - {"cmd":"tone","freq":880,"ms":120}
 *     - {"cmd":"ping"} -> replies with live telemetry JSON
 *
 * SPDX-License-Identifier: MIT
 */

#include <M5Unified.h>
#include "eh_agent.h"
#include "cJSON.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

static const char *TAG = "corematrix_demo";

// ---------------------------------------------------------------------------
// Time helper (milliseconds since boot)
// ---------------------------------------------------------------------------
static inline uint32_t millis()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000LL);
}

// ---------------------------------------------------------------------------
// 16x16 1-bit Framebuffer with dirty-check push to TM1680
// Bit 15 = x=0, Bit 0 = x=15
// ---------------------------------------------------------------------------
struct Canvas16 {
    uint16_t rows[16] = {};
    uint16_t prev[16] = {};
    bool first_push = true;

    void clear()
    {
        std::memset(rows, 0, sizeof(rows));
    }

    inline void set(int x, int y, bool on = true)
    {
        if (x < 0 || x >= 16 || y < 0 || y >= 16) return;
        uint16_t mask = static_cast<uint16_t>(0x8000u >> x);
        if (on) rows[y] |= mask;
        else rows[y] &= static_cast<uint16_t>(~mask);
    }

    inline bool get(int x, int y) const
    {
        if (x < 0 || x >= 16 || y < 0 || y >= 16) return false;
        return (rows[y] & static_cast<uint16_t>(0x8000u >> x)) != 0;
    }

    void fillRect(int x, int y, int w, int h, bool on = true)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i)
                set(i, j, on);
    }

    void drawRect(int x, int y, int w, int h)
    {
        for (int i = x; i < x + w; ++i) {
            set(i, y, true);
            set(i, y + h - 1, true);
        }
        for (int j = y; j < y + h; ++j) {
            set(x, j, true);
            set(x + w - 1, j, true);
        }
    }

    void blit12x12(const uint16_t icon[12], int ox, int oy)
    {
        for (int y = 0; y < 12; ++y) {
            uint16_t bits = icon[y];
            for (int x = 0; x < 12; ++x) {
                if (bits & (0x0800u >> x)) {
                    set(ox + x, oy + y, true);
                }
            }
        }
    }

    void blit16x16(const uint16_t bmp[16], int ox = 0, int oy = 0)
    {
        for (int y = 0; y < 16; ++y) {
            uint16_t bits = bmp[y];
            for (int x = 0; x < 16; ++x) {
                if (bits & (0x8000u >> x)) {
                    set(ox + x, oy + y, true);
                }
            }
        }
    }

    void present(bool force = false)
    {
        if (!force && !first_push && std::memcmp(rows, prev, sizeof(rows)) == 0) {
            return;
        }
        std::memcpy(prev, rows, sizeof(rows));
        first_push = false;

        M5.Display.startWrite();
        M5.Display.fillScreen(TFT_BLACK);
        for (int y = 0; y < 16; ++y) {
            uint16_t r = rows[y];
            if (!r) continue;
            for (int x = 0; x < 16; ++x) {
                if (r & (0x8000u >> x)) {
                    M5.Display.drawPixel(x, y, TFT_WHITE);
                }
            }
        }
        M5.Display.endWrite();
        M5.Display.display();
    }
};

static Canvas16 g_canvas;

// ---------------------------------------------------------------------------
// Compact 3x5 digits (0-9) and 4x6 uppercase/ASCII font for scrolling board
// ---------------------------------------------------------------------------
static const uint8_t FONT_3X5[10][5] = {
    {0b111, 0b101, 0b101, 0b101, 0b111}, // 0
    {0b010, 0b110, 0b010, 0b010, 0b111}, // 1
    {0b111, 0b001, 0b111, 0b100, 0b111}, // 2
    {0b111, 0b001, 0b111, 0b001, 0b111}, // 3
    {0b101, 0b101, 0b111, 0b001, 0b001}, // 4
    {0b111, 0b100, 0b111, 0b001, 0b111}, // 5
    {0b111, 0b100, 0b111, 0b101, 0b111}, // 6
    {0b111, 0b001, 0b010, 0b010, 0b010}, // 7
    {0b111, 0b101, 0b111, 0b101, 0b111}, // 8
    {0b111, 0b101, 0b111, 0b001, 0b111}, // 9
};

static void drawDigit3x5(Canvas16 &c, int digit, int x, int y)
{
    if (digit < 0 || digit > 9) return;
    for (int r = 0; r < 5; ++r) {
        uint8_t row = FONT_3X5[digit][r];
        for (int col = 0; col < 3; ++col) {
            if (row & (0x04u >> col)) c.set(x + col, y + r, true);
        }
    }
}

// 4x6 pixel glyphs (each row uses bits [3:0])
struct Glyph4x6 {
    char ch;
    uint8_t rows[6];
};

static const Glyph4x6 FONT_4X6[] = {
    {' ', {0x0, 0x0, 0x0, 0x0, 0x0, 0x0}},
    {'!', {0x4, 0x4, 0x4, 0x4, 0x0, 0x4}},
    {'-', {0x0, 0x0, 0xE, 0x0, 0x0, 0x0}},
    {'.', {0x0, 0x0, 0x0, 0x0, 0x0, 0x4}},
    {':', {0x0, 0x4, 0x0, 0x0, 0x4, 0x0}},
    {'/', {0x1, 0x2, 0x2, 0x4, 0x4, 0x8}},
    {'?', {0xE, 0x1, 0x6, 0x4, 0x0, 0x4}},
    {'%', {0x9, 0x2, 0x2, 0x4, 0x4, 0x9}},
    {'+', {0x0, 0x4, 0xE, 0x4, 0x0, 0x0}},
    {'0', {0x6, 0x9, 0x9, 0x9, 0x9, 0x6}},
    {'1', {0x2, 0x6, 0x2, 0x2, 0x2, 0x7}},
    {'2', {0x6, 0x9, 0x2, 0x4, 0x8, 0xF}},
    {'3', {0xE, 0x1, 0x6, 0x1, 0x1, 0xE}},
    {'4', {0x2, 0x6, 0xA, 0xF, 0x2, 0x2}},
    {'5', {0xF, 0x8, 0xE, 0x1, 0x1, 0xE}},
    {'6', {0x6, 0x8, 0xE, 0x9, 0x9, 0x6}},
    {'7', {0xF, 0x1, 0x2, 0x4, 0x4, 0x4}},
    {'8', {0x6, 0x9, 0x6, 0x9, 0x9, 0x6}},
    {'9', {0x6, 0x9, 0x7, 0x1, 0x2, 0xC}},
    {'A', {0x6, 0x9, 0x9, 0xF, 0x9, 0x9}},
    {'B', {0xE, 0x9, 0xE, 0x9, 0x9, 0xE}},
    {'C', {0x6, 0x9, 0x8, 0x8, 0x9, 0x6}},
    {'D', {0xE, 0x9, 0x9, 0x9, 0x9, 0xE}},
    {'E', {0xF, 0x8, 0xE, 0x8, 0x8, 0xF}},
    {'F', {0xF, 0x8, 0xE, 0x8, 0x8, 0x8}},
    {'G', {0x6, 0x8, 0xB, 0x9, 0x9, 0x6}},
    {'H', {0x9, 0x9, 0xF, 0x9, 0x9, 0x9}},
    {'I', {0xE, 0x4, 0x4, 0x4, 0x4, 0xE}},
    {'J', {0x7, 0x2, 0x2, 0x2, 0xA, 0x4}},
    {'K', {0x9, 0xA, 0xC, 0xA, 0x9, 0x9}},
    {'L', {0x8, 0x8, 0x8, 0x8, 0x8, 0xF}},
    {'M', {0x9, 0xF, 0xF, 0x9, 0x9, 0x9}},
    {'N', {0x9, 0xD, 0xF, 0xB, 0x9, 0x9}},
    {'O', {0x6, 0x9, 0x9, 0x9, 0x9, 0x6}},
    {'P', {0xE, 0x9, 0x9, 0xE, 0x8, 0x8}},
    {'Q', {0x6, 0x9, 0x9, 0xB, 0x6, 0x1}},
    {'R', {0xE, 0x9, 0x9, 0xE, 0xA, 0x9}},
    {'S', {0x7, 0x8, 0x6, 0x1, 0x1, 0xE}},
    {'T', {0xE, 0x4, 0x4, 0x4, 0x4, 0x4}},
    {'U', {0x9, 0x9, 0x9, 0x9, 0x9, 0x6}},
    {'V', {0x9, 0x9, 0x9, 0x9, 0x6, 0x6}},
    {'W', {0x9, 0x9, 0x9, 0xF, 0xF, 0x9}},
    {'X', {0x9, 0x9, 0x6, 0x6, 0x9, 0x9}},
    {'Y', {0xA, 0xA, 0x4, 0x4, 0x4, 0x4}},
    {'Z', {0xF, 0x1, 0x2, 0x4, 0x8, 0xF}},
};

static const uint8_t *findGlyph4x6(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    for (const auto &g : FONT_4X6) {
        if (g.ch == ch) return g.rows;
    }
    return FONT_4X6[0].rows;
}

static void drawChar4x6(Canvas16 &c, char ch, int x, int y)
{
    const uint8_t *rows = findGlyph4x6(ch);
    for (int r = 0; r < 6; ++r) {
        uint8_t bits = rows[r];
        for (int col = 0; col < 4; ++col) {
            if (bits & (0x08u >> col)) c.set(x + col, y + r, true);
        }
    }
}

// ---------------------------------------------------------------------------
// 12x12 Launcher Icons (bits 11..0)
// ---------------------------------------------------------------------------
enum DemoId : int {
    DEMO_CLOCK = 0,
    DEMO_SAND,
    DEMO_SNAKE,
    DEMO_LIFE,
    DEMO_BOARD,
    DEMO_STATUS,
    DEMO_COUNT
};

static const char *DEMO_NAMES[DEMO_COUNT] = {
    "clock", "sand", "snake", "life", "board", "status"
};

static const uint16_t LAUNCHER_ICONS[DEMO_COUNT][12] = {
    // 0: Clock (round clock face with 10:10 hands)
    {
        0b000011110000,
        0b001100001100,
        0b010000000010,
        0b010001000010,
        0b100001000001,
        0b100001110001,
        0b100000000001,
        0b100000000001,
        0b010000000010,
        0b010000000010,
        0b001100001100,
        0b000011110000,
    },
    // 1: Sand (hourglass)
    {
        0b011111111110,
        0b010000000010,
        0b001011110100,
        0b000101101000,
        0b000010010000,
        0b000001100000,
        0b000001100000,
        0b000010010000,
        0b000100101000,
        0b001001110100,
        0b010111111010,
        0b011111111110,
    },
    // 2: Snake (S-shaped snake + apple)
    {
        0b000000000000,
        0b001111110000,
        0b001100011000,
        0b000000011000,
        0b000000011000,
        0b001111111000,
        0b001100000000,
        0b001100000110,
        0b001100000110,
        0b001111110000,
        0b000000000000,
        0b000000000000,
    },
    // 3: Life (Conway Glider + framing stars)
    {
        0b000000000000,
        0b000001100000,
        0b000001100000,
        0b000000011000,
        0b000000011000,
        0b001101111000,
        0b001101111000,
        0b000000000000,
        0b010000000010,
        0b000001000000,
        0b000000000100,
        0b000000000000,
    },
    // 4: Board (speech bubble with heart/dot)
    {
        0b001111111100,
        0b010000000010,
        0b100110011001,
        0b101111111101,
        0b100111111001,
        0b100011110001,
        0b100001100001,
        0b010000000010,
        0b001110011100,
        0b000100100000,
        0b000111000000,
        0b000000000000,
    },
    // 5: Status (battery / hardware gauge)
    {
        0b000011110000,
        0b001111111100,
        0b001000000100,
        0b001011110100,
        0b001011110100,
        0b001000000100,
        0b001011110100,
        0b001011110100,
        0b001000000100,
        0b001011110100,
        0b001000000100,
        0b001111111100,
    },
};

// Built-in 16x16 pixel art gallery for Board demo
static const uint16_t GALLERY_ARTS[][16] = {
    // Heart
    {
        0b0000000000000000,
        0b0000011001100000,
        0b0001111111111000,
        0b0011111111111100,
        0b0111111111111110,
        0b0111111111111110,
        0b0111111111111110,
        0b0011111111111100,
        0b0001111111111000,
        0b0000111111110000,
        0b0000011111100000,
        0b0000001111000000,
        0b0000000110000000,
        0b0000000000000000,
        0b0000000000000000,
        0b0000000000000000,
    },
    // Smile
    {
        0b0000111111110000,
        0b0011000000001100,
        0b0100000000000010,
        0b0100000000000010,
        0b1000110000110001,
        0b1000110000110001,
        0b1000000000000001,
        0b1000000000000001,
        0b1000000000000001,
        0b1001000000001001,
        0b1000100000010001,
        0b1000011111100001,
        0b0100000000000010,
        0b0100000000000010,
        0b0011000000001100,
        0b0000111111110000,
    },
    // Space Invader
    {
        0b0000000000000000,
        0b0000000000000000,
        0b0000100000010000,
        0b0000010000100000,
        0b0000111111110000,
        0b0001101111011000,
        0b0011111111111100,
        0b0010111111110100,
        0b0010100000010100,
        0b0000011001100000,
        0b0000000000000000,
        0b0000000000000000,
        0b0000000000000000,
        0b0000000000000000,
        0b0000000000000000,
        0b0000000000000000,
    },
    // Star
    {
        0b0000000110000000,
        0b0000000110000000,
        0b0000001111000000,
        0b0000001111000000,
        0b0000011111100000,
        0b1111111111111111,
        0b0111111111111110,
        0b0011111111111100,
        0b0001111111111000,
        0b0000111111110000,
        0b0001111111111000,
        0b0001111001111000,
        0b0011100000011100,
        0b0011000000001100,
        0b0100000000000010,
        0b0000000000000000,
    },
};
static constexpr int GALLERY_COUNT = static_cast<int>(sizeof(GALLERY_ARTS) / sizeof(GALLERY_ARTS[0]));

// ---------------------------------------------------------------------------
// Global UI / Audio / Hardware State
// ---------------------------------------------------------------------------
static constexpr uint8_t BRIGHT_LEVELS[3] = {40, 128, 240};
static int g_bright_idx = 1;
static uint8_t g_brightness = 128;
static bool g_muted = false;

static bool g_in_launcher = true;
static DemoId g_selected = DEMO_CLOCK;

// Slide animation state in launcher
static bool g_sliding = false;
static DemoId g_slide_from = DEMO_CLOCK;
static int g_slide_dir = 1; // +1 = moving to next (slide left), -1 = prev (slide right)
static uint32_t g_slide_start_ms = 0;
static constexpr uint32_t SLIDE_DURATION_MS = 160;

// Short HUD overlay toast (brightness / mute)
enum OverlayKind { OVERLAY_NONE, OVERLAY_BRIGHT, OVERLAY_MUTE };
static OverlayKind g_overlay = OVERLAY_NONE;
static uint32_t g_overlay_until_ms = 0;

// Shared IMU readings
static float g_ax = 0.0f, g_ay = 0.0f, g_az = 1.0f;
static uint32_t g_last_imu_ms = 0;
static uint32_t g_last_shake_ms = 0;

// Shared SNTP state
static bool g_sntp_started = false;

// Buzzer sequencer (non-blocking)
struct Note {
    float freq;
    uint16_t dur_ms;
};
static Note g_melody[8] = {};
static int g_melody_len = 0;
static int g_melody_pos = 0;
static uint32_t g_melody_next_ms = 0;

static void beep(float freq, uint32_t dur_ms)
{
    if (g_muted || !M5.Buzzer.isEnabled()) return;
    M5.Buzzer.tone(freq, dur_ms);
}

static void playMelody(const Note *notes, int count)
{
    if (g_muted || !M5.Buzzer.isEnabled()) return;
    g_melody_len = std::min(count, 8);
    for (int i = 0; i < g_melody_len; ++i) g_melody[i] = notes[i];
    g_melody_pos = 0;
    g_melody_next_ms = 0;
}

static void updateMelody(uint32_t now)
{
    if (g_melody_pos >= g_melody_len) return;
    if (now >= g_melody_next_ms) {
        const Note &n = g_melody[g_melody_pos++];
        if (n.freq > 0.0f) {
            beep(n.freq, n.dur_ms);
        }
        g_melody_next_ms = now + n.dur_ms + 25;
    }
}

static void setBrightnessValue(uint8_t val)
{
    g_brightness = val;
    M5.Display.setBrightness(val);
}

static void showOverlay(OverlayKind kind, uint32_t duration_ms = 850)
{
    g_overlay = kind;
    g_overlay_until_ms = millis() + duration_ms;
}

// ---------------------------------------------------------------------------
// Demo 0: Clock (Digital HH/MM + Binary BCD + Pomodoro 25/5 min)
// ---------------------------------------------------------------------------
struct ClockState {
    int submode = 0; // 0=digital, 1=binary, 2=pomodoro
    bool mode_12h = false;
    bool pomo_short = false; // false=25m, true=5m
    bool pomo_running = false;
    uint32_t pomo_rem_sec = 25 * 60;
    uint32_t pomo_last_tick_ms = 0;
};
static ClockState g_clock;

static bool isTimeSynced()
{
    time_t now = time(nullptr);
    return now > 1704067200; // 2024-01-01
}

static void clockEnter()
{
    g_clock.pomo_last_tick_ms = millis();
}

static void clockUpdate(uint32_t now, bool clickA, bool clickB, bool clickC)
{
    if (clickB) {
        g_clock.submode = (g_clock.submode + 1) % 3;
        beep(880, 25);
    }

    if (g_clock.submode == 2) {
        if (clickA) {
            g_clock.pomo_short = !g_clock.pomo_short;
            g_clock.pomo_running = false;
            g_clock.pomo_rem_sec = g_clock.pomo_short ? (5 * 60) : (25 * 60);
            beep(660, 25);
        }
        if (clickC) {
            if (g_clock.pomo_rem_sec == 0) {
                g_clock.pomo_rem_sec = g_clock.pomo_short ? (5 * 60) : (25 * 60);
            }
            g_clock.pomo_running = !g_clock.pomo_running;
            g_clock.pomo_last_tick_ms = now;
            beep(g_clock.pomo_running ? 988 : 523, 30);
        }
        if (g_clock.pomo_running && now - g_clock.pomo_last_tick_ms >= 1000) {
            g_clock.pomo_last_tick_ms += 1000;
            if (g_clock.pomo_rem_sec > 0) {
                g_clock.pomo_rem_sec--;
                if (g_clock.pomo_rem_sec == 0) {
                    g_clock.pomo_running = false;
                    static const Note done[] = {{1046, 90}, {1318, 90}, {1568, 160}};
                    playMelody(done, 3);
                }
            }
        }
    } else {
        if (clickA) {
            g_clock.mode_12h = !g_clock.mode_12h;
            beep(740, 25);
        }
        if (clickC) {
            static const Note chime[] = {{1046, 70}, {1318, 120}};
            playMelody(chime, 2);
        }
    }

    g_canvas.clear();

    if (g_clock.submode == 2) {
        // Pomodoro countdown MM / SS
        int mm = static_cast<int>(g_clock.pomo_rem_sec / 60);
        int ss = static_cast<int>(g_clock.pomo_rem_sec % 60);
        drawDigit3x5(g_canvas, mm / 10, 4, 1);
        drawDigit3x5(g_canvas, mm % 10, 9, 1);
        drawDigit3x5(g_canvas, ss / 10, 4, 9);
        drawDigit3x5(g_canvas, ss % 10, 9, 9);
        // Progress bar on row 15
        uint32_t total = g_clock.pomo_short ? (5 * 60) : (25 * 60);
        int bars = static_cast<int>((g_clock.pomo_rem_sec * 16 + total - 1) / total);
        for (int i = 0; i < bars; ++i) g_canvas.set(i, 15, true);
        // Running pulse dot
        if (g_clock.pomo_running && ((now / 400) & 1)) {
            g_canvas.set(7, 7, true);
            g_canvas.set(8, 7, true);
        }
        return;
    }

    int hh = 0, mm = 0, ss = 0;
    bool synced = isTimeSynced();
    if (synced) {
        time_t t = time(nullptr);
        struct tm ti = {};
        localtime_r(&t, &ti);
        hh = ti.tm_hour;
        mm = ti.tm_min;
        ss = ti.tm_sec;
        if (g_clock.mode_12h) {
            hh = hh % 12;
            if (hh == 0) hh = 12;
        }
    } else {
        // Fallback uptime MM:SS until NTP completes
        uint32_t up = now / 1000;
        hh = static_cast<int>((up / 60) % 100);
        mm = static_cast<int>(up % 60);
        ss = static_cast<int>((now / 100) % 60);
    }

    if (g_clock.submode == 0) {
        // Digital HH (top) / MM (bottom)
        drawDigit3x5(g_canvas, hh / 10, 4, 1);
        drawDigit3x5(g_canvas, hh % 10, 9, 1);
        drawDigit3x5(g_canvas, mm / 10, 4, 9);
        drawDigit3x5(g_canvas, mm % 10, 9, 9);
        // Pulsing center dots + bottom seconds bar
        if ((now / 500) & 1) {
            g_canvas.set(7, 7, true);
            g_canvas.set(8, 7, true);
        }
        int sec_px = (ss * 16) / 60;
        for (int i = 0; i <= sec_px && i < 16; ++i) g_canvas.set(i, 15, true);
        if (!synced && ((now / 300) & 1)) g_canvas.set(15, 0, true);
    } else {
        // Binary BCD clock: 4 columns (H10, H1, M10, M1)
        int cols[4] = {hh / 10, hh % 10, mm / 10, mm % 10};
        for (int c = 0; c < 4; ++c) {
            int cx = 1 + c * 4;
            for (int bit = 0; bit < 4; ++bit) {
                int cy = 10 - bit * 3;
                if (cols[c] & (1 << bit)) {
                    g_canvas.fillRect(cx, cy, 2, 2, true);
                } else {
                    g_canvas.set(cx, cy, true);
                }
            }
        }
        int sec_px = (ss * 16) / 60;
        for (int i = 0; i <= sec_px && i < 16; ++i) g_canvas.set(i, 15, true);
    }
}

// ---------------------------------------------------------------------------
// Demo 1: Sand (BMI270 Gravity Sand + Bouncy Ball)
// ---------------------------------------------------------------------------
struct SandState {
    int submode = 0; // 0=sand, 1=ball
    int grain_target = 72;
    uint8_t grid[16][16] = {};
    uint32_t last_step_ms = 0;
    // Ball physics
    float bx = 7.5f, by = 7.5f;
    float vx = 0.0f, vy = 0.0f;
};
static SandState g_sand;

static void sandSeed(int count)
{
    std::memset(g_sand.grid, 0, sizeof(g_sand.grid));
    int placed = 0;
    int guard = 0;
    while (placed < count && guard < 2000) {
        ++guard;
        int x = static_cast<int>(esp_random() % 16);
        int y = static_cast<int>(esp_random() % 16);
        if (!g_sand.grid[y][x]) {
            g_sand.grid[y][x] = 1;
            ++placed;
        }
    }
}

static void sandEnter()
{
    sandSeed(g_sand.grain_target);
    g_sand.bx = 7.5f;
    g_sand.by = 7.5f;
    g_sand.vx = 0.0f;
    g_sand.vy = 0.0f;
    g_sand.last_step_ms = millis();
}

static void sandUpdate(uint32_t now, bool clickA, bool clickB, bool clickC, bool shaken)
{
    if (clickB) {
        g_sand.submode = (g_sand.submode + 1) % 2;
        beep(880, 25);
        if (g_sand.submode == 0) sandSeed(g_sand.grain_target);
        else { g_sand.bx = 7.5f; g_sand.by = 7.5f; g_sand.vx = 0.0f; g_sand.vy = 0.0f; }
    }

    // Map BMI270 accel (M5Unified >= 0.2.29) to display-space gravity (rotation=1):
    // +ay -> screen right (+x), +ax -> screen down (+y)
    float gx = g_ay;
    float gy = g_ax;
    if (std::fabs(gx) < 0.08f && std::fabs(gy) < 0.08f) {
        gy = 0.5f;
    }

    if (g_sand.submode == 0) {
        if (clickA) {
            g_sand.grain_target = std::max(16, g_sand.grain_target - 16);
            sandSeed(g_sand.grain_target);
            beep(587, 25);
        }
        if (clickC) {
            g_sand.grain_target = std::min(144, g_sand.grain_target + 16);
            sandSeed(g_sand.grain_target);
            beep(988, 25);
        }
        if (shaken) {
            sandSeed(g_sand.grain_target);
            beep(1200, 20);
        }

        if (now - g_sand.last_step_ms >= 40) {
            g_sand.last_step_ms = now;
            int dx = (gx > 0.18f) ? 1 : ((gx < -0.18f) ? -1 : 0);
            int dy = (gy > 0.18f) ? 1 : ((gy < -0.18f) ? -1 : 0);
            if (dx == 0 && dy == 0) dy = 1;

            // Process cells against gravity so grains stack cleanly
            int y_start = (dy > 0) ? 15 : 0;
            int y_end = (dy > 0) ? -1 : 16;
            int y_step = (dy > 0) ? -1 : 1;
            int x_start = (dx > 0) ? 15 : 0;
            int x_end = (dx > 0) ? -1 : 16;
            int x_step = (dx > 0) ? -1 : 1;

            for (int y = y_start; y != y_end; y += y_step) {
                for (int x = x_start; x != x_end; x += x_step) {
                    if (!g_sand.grid[y][x]) continue;
                    int nx = x + dx;
                    int ny = y + dy;
                    if (nx >= 0 && nx < 16 && ny >= 0 && ny < 16 && !g_sand.grid[ny][nx]) {
                        g_sand.grid[ny][nx] = 1;
                        g_sand.grid[y][x] = 0;
                        continue;
                    }
                    // Slide diagonally / sideways
                    int s1x, s1y, s2x, s2y;
                    if (dx != 0 && dy != 0) {
                        s1x = x + dx; s1y = y;
                        s2x = x;      s2y = y + dy;
                    } else if (dy != 0) {
                        s1x = x - 1;  s1y = y + dy;
                        s2x = x + 1;  s2y = y + dy;
                    } else {
                        s1x = x + dx; s1y = y - 1;
                        s2x = x + dx; s2y = y + 1;
                    }
                    if (esp_random() & 1) {
                        std::swap(s1x, s2x);
                        std::swap(s1y, s2y);
                    }
                    if (s1x >= 0 && s1x < 16 && s1y >= 0 && s1y < 16 && !g_sand.grid[s1y][s1x]) {
                        g_sand.grid[s1y][s1x] = 1;
                        g_sand.grid[y][x] = 0;
                    } else if (s2x >= 0 && s2x < 16 && s2y >= 0 && s2y < 16 && !g_sand.grid[s2y][s2x]) {
                        g_sand.grid[s2y][s2x] = 1;
                        g_sand.grid[y][x] = 0;
                    }
                }
            }
        }

        g_canvas.clear();
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                if (g_sand.grid[y][x]) g_canvas.set(x, y, true);
    } else {
        // Gravity Bouncy Ball
        if (clickA) {
            g_sand.bx = 7.5f; g_sand.by = 7.5f; g_sand.vx = 0.0f; g_sand.vy = 0.0f;
            beep(660, 20);
        }
        if (clickC || shaken) {
            g_sand.vx += (static_cast<float>(static_cast<int>(esp_random() % 200) - 100)) * 0.015f;
            g_sand.vy += (static_cast<float>(static_cast<int>(esp_random() % 200) - 100)) * 0.015f;
            beep(988, 20);
        }
        if (now - g_sand.last_step_ms >= 25) {
            g_sand.last_step_ms = now;
            g_sand.vx = g_sand.vx * 0.96f + gx * 0.25f;
            g_sand.vy = g_sand.vy * 0.96f + gy * 0.25f;
            g_sand.bx += g_sand.vx;
            g_sand.by += g_sand.vy;
            bool hit = false;
            if (g_sand.bx < 0.0f) { g_sand.bx = 0.0f; if (std::fabs(g_sand.vx) > 0.25f) hit = true; g_sand.vx = -g_sand.vx * 0.72f; }
            if (g_sand.bx > 14.0f) { g_sand.bx = 14.0f; if (std::fabs(g_sand.vx) > 0.25f) hit = true; g_sand.vx = -g_sand.vx * 0.72f; }
            if (g_sand.by < 0.0f) { g_sand.by = 0.0f; if (std::fabs(g_sand.vy) > 0.25f) hit = true; g_sand.vy = -g_sand.vy * 0.72f; }
            if (g_sand.by > 14.0f) { g_sand.by = 14.0f; if (std::fabs(g_sand.vy) > 0.25f) hit = true; g_sand.vy = -g_sand.vy * 0.72f; }
            if (hit) beep(520, 15);
        }
        g_canvas.clear();
        g_canvas.fillRect(static_cast<int>(std::lround(g_sand.bx)),
                          static_cast<int>(std::lround(g_sand.by)), 2, 2, true);
    }
}

// ---------------------------------------------------------------------------
// Demo 2: Snake (3-button relative turn: A=Left, C=Right, B=Pause/Restart)
// ---------------------------------------------------------------------------
struct SnakeState {
    uint8_t sx[256] = {};
    uint8_t sy[256] = {};
    int len = 3;
    int dir = 0; // 0=R, 1=D, 2=L, 3=U
    int pending_turn = 0; // -1=left, +1=right
    int fx = 10, fy = 7;
    int score = 0;
    bool paused = false;
    bool game_over = false;
    uint32_t last_step_ms = 0;
};
static SnakeState g_snake;

static void snakeSpawnFood()
{
    for (int tries = 0; tries < 300; ++tries) {
        int x = static_cast<int>(esp_random() % 16);
        int y = static_cast<int>(esp_random() % 16);
        bool on_body = false;
        for (int i = 0; i < g_snake.len; ++i) {
            if (g_snake.sx[i] == x && g_snake.sy[i] == y) {
                on_body = true;
                break;
            }
        }
        if (!on_body) {
            g_snake.fx = x;
            g_snake.fy = y;
            return;
        }
    }
}

static void snakeEnter()
{
    g_snake.len = 3;
    g_snake.sx[0] = 6; g_snake.sy[0] = 7;
    g_snake.sx[1] = 5; g_snake.sy[1] = 7;
    g_snake.sx[2] = 4; g_snake.sy[2] = 7;
    g_snake.dir = 0;
    g_snake.pending_turn = 0;
    g_snake.score = 0;
    g_snake.paused = false;
    g_snake.game_over = false;
    g_snake.last_step_ms = millis();
    snakeSpawnFood();
}

static void snakeUpdate(uint32_t now, bool clickA, bool clickB, bool clickC)
{
    if (g_snake.game_over) {
        if (clickA || clickB || clickC) {
            beep(880, 30);
            snakeEnter();
        }
        g_canvas.clear();
        g_canvas.drawRect(0, 0, 16, 16);
        int sc = std::min(99, g_snake.score);
        drawDigit3x5(g_canvas, sc / 10, 4, 5);
        drawDigit3x5(g_canvas, sc % 10, 9, 5);
        return;
    }

    if (clickB) {
        g_snake.paused = !g_snake.paused;
        beep(g_snake.paused ? 523 : 784, 25);
    }
    if (!g_snake.paused) {
        if (clickA) { g_snake.pending_turn = -1; beep(660, 12); }
        if (clickC) { g_snake.pending_turn = +1; beep(784, 12); }
    }

    uint32_t interval = static_cast<uint32_t>(std::max(105, 240 - g_snake.score * 6));
    if (!g_snake.paused && now - g_snake.last_step_ms >= interval) {
        g_snake.last_step_ms = now;
        if (g_snake.pending_turn != 0) {
            g_snake.dir = (g_snake.dir + g_snake.pending_turn + 4) % 4;
            g_snake.pending_turn = 0;
        }
        static const int DX[4] = {1, 0, -1, 0};
        static const int DY[4] = {0, 1, 0, -1};
        int nx = static_cast<int>(g_snake.sx[0]) + DX[g_snake.dir];
        int ny = static_cast<int>(g_snake.sy[0]) + DY[g_snake.dir];

        bool hit = (nx < 0 || nx >= 16 || ny < 0 || ny >= 16);
        for (int i = 0; !hit && i < g_snake.len - 1; ++i) {
            if (g_snake.sx[i] == nx && g_snake.sy[i] == ny) hit = true;
        }
        if (hit) {
            g_snake.game_over = true;
            static const Note over[] = {{440, 80}, {349, 80}, {261, 160}};
            playMelody(over, 3);
        } else {
            bool ate = (nx == g_snake.fx && ny == g_snake.fy);
            if (ate && g_snake.len < 255) {
                g_snake.len++;
                g_snake.score++;
                static const Note eat[] = {{880, 35}, {1174, 55}};
                playMelody(eat, 2);
            }
            for (int i = g_snake.len - 1; i > 0; --i) {
                g_snake.sx[i] = g_snake.sx[i - 1];
                g_snake.sy[i] = g_snake.sy[i - 1];
            }
            g_snake.sx[0] = static_cast<uint8_t>(nx);
            g_snake.sy[0] = static_cast<uint8_t>(ny);
            if (ate) snakeSpawnFood();
        }
    }

    g_canvas.clear();
    for (int i = 0; i < g_snake.len; ++i) {
        g_canvas.set(g_snake.sx[i], g_snake.sy[i], true);
    }
    if ((now / 180) & 1) {
        g_canvas.set(g_snake.fx, g_snake.fy, true);
    }
}

// ---------------------------------------------------------------------------
// Demo 3: Conway's Game of Life (auto-reseed + shake to reseed)
// ---------------------------------------------------------------------------
struct LifeState {
    uint16_t cur[16] = {};
    uint32_t hist[4] = {};
    int hist_idx = 0;
    int stagnant = 0;
    int speed_idx = 1; // 0=slow(280), 1=med(140), 2=fast(65)
    uint32_t last_step_ms = 0;
};
static LifeState g_life;

static void lifeSeed()
{
    for (int y = 0; y < 16; ++y) {
        uint16_t r = 0;
        uint32_t rnd = esp_random();
        for (int x = 0; x < 16; ++x) {
            if (((rnd >> (x & 15)) & 1u) && (esp_random() % 100) < 42) {
                r |= static_cast<uint16_t>(0x8000u >> x);
            }
        }
        g_life.cur[y] = r;
    }
    std::memset(g_life.hist, 0, sizeof(g_life.hist));
    g_life.stagnant = 0;
}

static uint32_t lifeHash()
{
    uint32_t h = 2166136261u;
    for (int y = 0; y < 16; ++y) {
        h ^= g_life.cur[y];
        h *= 16777619u;
    }
    return h;
}

static void lifeEnter()
{
    lifeSeed();
    g_life.last_step_ms = millis();
}

static void lifeUpdate(uint32_t now, bool clickA, bool clickB, bool clickC, bool shaken)
{
    static const uint32_t SPEEDS[3] = {280, 140, 65};
    if (clickA) { g_life.speed_idx = std::max(0, g_life.speed_idx - 1); beep(587, 20); }
    if (clickC) { g_life.speed_idx = std::min(2, g_life.speed_idx + 1); beep(988, 20); }
    if (clickB || shaken) { lifeSeed(); beep(880, 25); }

    if (now - g_life.last_step_ms >= SPEEDS[g_life.speed_idx]) {
        g_life.last_step_ms = now;
        uint16_t next[16] = {};
        int alive_total = 0;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    int ny = (y + dy + 16) & 15;
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        int nx = (x + dx + 16) & 15;
                        if (g_life.cur[ny] & (0x8000u >> nx)) ++n;
                    }
                }
                bool self = (g_life.cur[y] & (0x8000u >> x)) != 0;
                if (n == 3 || (self && n == 2)) {
                    next[y] |= static_cast<uint16_t>(0x8000u >> x);
                    ++alive_total;
                }
            }
        }
        std::memcpy(g_life.cur, next, sizeof(next));
        uint32_t h = lifeHash();
        bool repeat = (alive_total == 0);
        for (int i = 0; i < 4; ++i) {
            if (g_life.hist[i] == h) repeat = true;
        }
        g_life.hist[g_life.hist_idx] = h;
        g_life.hist_idx = (g_life.hist_idx + 1) & 3;
        if (repeat) {
            g_life.stagnant++;
            if (g_life.stagnant >= 10) lifeSeed();
        } else {
            g_life.stagnant = 0;
        }
    }

    g_canvas.clear();
    g_canvas.blit16x16(g_life.cur);
}

// ---------------------------------------------------------------------------
// Demo 4: Board (EspHub Remote Text Marquee / Custom Bitmap / Built-in Gallery)
// ---------------------------------------------------------------------------
enum BoardMode { BOARD_GALLERY, BOARD_TEXT, BOARD_BITMAP };
struct BoardState {
    BoardMode mode = BOARD_GALLERY;
    int gallery_idx = 0;
    char text[96] = "HELLO ESPHUB!";
    int scroll_x = 16;
    bool paused = false;
    uint16_t custom_bmp[16] = {};
    uint32_t last_scroll_ms = 0;
};
static BoardState g_board;

static void boardEnter()
{
    g_board.last_scroll_ms = millis();
}

static void boardUpdate(uint32_t now, bool clickA, bool clickB, bool clickC)
{
    if (clickA) {
        g_board.mode = BOARD_GALLERY;
        g_board.gallery_idx = (g_board.gallery_idx - 1 + GALLERY_COUNT) % GALLERY_COUNT;
        beep(740, 20);
    }
    if (clickC) {
        g_board.mode = BOARD_GALLERY;
        g_board.gallery_idx = (g_board.gallery_idx + 1) % GALLERY_COUNT;
        beep(880, 20);
    }
    if (clickB) {
        if (g_board.mode == BOARD_TEXT) {
            g_board.paused = !g_board.paused;
        } else {
            g_board.mode = BOARD_TEXT;
            g_board.scroll_x = 16;
            g_board.paused = false;
        }
        beep(988, 25);
    }

    g_canvas.clear();
    if (g_board.mode == BOARD_GALLERY) {
        g_canvas.blit16x16(GALLERY_ARTS[g_board.gallery_idx]);
    } else if (g_board.mode == BOARD_BITMAP) {
        g_canvas.blit16x16(g_board.custom_bmp);
    } else {
        int len = static_cast<int>(std::strlen(g_board.text));
        int total_w = len * 5;
        if (!g_board.paused && now - g_board.last_scroll_ms >= 85) {
            g_board.last_scroll_ms = now;
            g_board.scroll_x--;
            if (g_board.scroll_x < -total_w) {
                g_board.scroll_x = 16;
            }
        }
        for (int i = 0; i < len; ++i) {
            int cx = g_board.scroll_x + i * 5;
            if (cx > -5 && cx < 16) {
                drawChar4x6(g_canvas, g_board.text[i], cx, 5);
            }
        }
        // Subtle top/bottom marquee rail
        for (int x = 0; x < 16; x += 2) {
            g_canvas.set(x, 1, true);
            g_canvas.set(x, 14, true);
        }
    }
}

// ---------------------------------------------------------------------------
// Demo 5: Status (Battery % -> IMU Bubble Level -> Hub/Wi-Fi & Key Tester)
// ---------------------------------------------------------------------------
struct StatusState {
    int page = 0; // 0=battery, 1=level, 2=hub+keys
    int last_bat = -1;
    bool last_chg = false;
    uint32_t last_bat_ms = 0;
};
static StatusState g_status;

static void statusEnter()
{
    g_status.last_bat_ms = 0;
}

static void statusUpdate(uint32_t now, bool clickA, bool clickB, bool clickC)
{
    if (clickA) { g_status.page = (g_status.page + 2) % 3; beep(740, 20); }
    if (clickC) { g_status.page = (g_status.page + 1) % 3; beep(880, 20); }
    if (clickB) {
        static const Note scale[] = {{523, 60}, {659, 60}, {784, 60}, {1046, 110}};
        playMelody(scale, 4);
    }

    if (g_status.last_bat_ms == 0 || now - g_status.last_bat_ms >= 1000) {
        g_status.last_bat_ms = now;
        g_status.last_bat = static_cast<int>(M5.Power.getBatteryLevel());
        g_status.last_chg = M5.Power.isCharging();
    }

    g_canvas.clear();
    if (g_status.page == 0) {
        // Battery % + gauge bar
        int pct = std::clamp(g_status.last_bat, 0, 100);
        if (pct >= 100) {
            drawDigit3x5(g_canvas, 1, 2, 2);
            drawDigit3x5(g_canvas, 0, 6, 2);
            drawDigit3x5(g_canvas, 0, 10, 2);
        } else {
            drawDigit3x5(g_canvas, pct / 10, 4, 2);
            drawDigit3x5(g_canvas, pct % 10, 9, 2);
        }
        // Battery outline at y=9..14
        g_canvas.drawRect(1, 9, 13, 6);
        g_canvas.fillRect(14, 11, 1, 2, true);
        int fill = (pct * 11) / 100;
        if (g_status.last_chg) {
            int anim = static_cast<int>((now / 250) % 12);
            fill = std::max(fill, anim);
        }
        if (fill > 0) g_canvas.fillRect(2, 10, std::min(11, fill), 4, true);
    } else if (g_status.page == 1) {
        // IMU Bubble Level
        g_canvas.drawRect(0, 0, 16, 16);
        // Crosshair
        g_canvas.set(7, 5, true); g_canvas.set(8, 5, true);
        g_canvas.set(7, 10, true); g_canvas.set(8, 10, true);
        g_canvas.set(5, 7, true); g_canvas.set(5, 8, true);
        g_canvas.set(10, 7, true); g_canvas.set(10, 8, true);
        float gx = g_ay;
        float gy = g_ax;
        // Spirit level bubble floats opposite to gravity (toward the raised side)
        int bx = std::clamp(static_cast<int>(std::lround(7.0f - gx * 8.0f)), 1, 13);
        int by = std::clamp(static_cast<int>(std::lround(7.0f - gy * 8.0f)), 1, 13);
        g_canvas.fillRect(bx, by, 2, 2, true);
    } else {
        // Wi-Fi / EspHub connectivity + live 3-button tester
        bool hub = eh_connected();
        if (hub) {
            // Wi-Fi arcs + OK dot
            for (int x = 3; x <= 12; ++x) g_canvas.set(x, 1, true);
            g_canvas.set(2, 2, true); g_canvas.set(13, 2, true);
            for (int x = 5; x <= 10; ++x) g_canvas.set(x, 4, true);
            g_canvas.set(4, 5, true); g_canvas.set(11, 5, true);
            g_canvas.fillRect(7, 7, 2, 2, true);
        } else {
            // Animated scanning bar
            int wave = static_cast<int>((now / 250) % 3);
            if (wave >= 0) g_canvas.fillRect(7, 7, 2, 2, true);
            if (wave >= 1) { for (int x = 5; x <= 10; ++x) g_canvas.set(x, 4, true); }
            if (wave >= 2) { for (int x = 3; x <= 12; ++x) g_canvas.set(x, 1, true); }
        }
        // Bottom 3 physical button indicators (A / B / C)
        const bool down[3] = {M5.BtnA.isPressed(), M5.BtnB.isPressed(), M5.BtnC.isPressed()};
        for (int i = 0; i < 3; ++i) {
            int bx = 1 + i * 5;
            g_canvas.drawRect(bx, 11, 4, 4);
            if (down[i]) g_canvas.fillRect(bx + 1, 12, 2, 2, true);
        }
    }
}

// ---------------------------------------------------------------------------
// Demo Lifecycle Helpers
// ---------------------------------------------------------------------------
static void enterDemo(DemoId id)
{
    g_selected = id;
    g_in_launcher = false;
    g_sliding = false;
    switch (id) {
        case DEMO_CLOCK:  clockEnter();  break;
        case DEMO_SAND:   sandEnter();   break;
        case DEMO_SNAKE:  snakeEnter();  break;
        case DEMO_LIFE:   lifeEnter();   break;
        case DEMO_BOARD:  boardEnter();  break;
        case DEMO_STATUS: statusEnter(); break;
        default: break;
    }
}

static void returnToLauncher()
{
    g_in_launcher = true;
    g_sliding = false;
    static const Note back[] = {{880, 35}, {523, 55}};
    playMelody(back, 2);
}

// ---------------------------------------------------------------------------
// Launcher Rendering (12x12 Icon + Slide Transition + Pagination Dots)
// ---------------------------------------------------------------------------
static void renderLauncher(uint32_t now)
{
    g_canvas.clear();

    if (g_sliding) {
        uint32_t elapsed = now - g_slide_start_ms;
        if (elapsed >= SLIDE_DURATION_MS) {
            g_sliding = false;
            g_canvas.blit12x12(LAUNCHER_ICONS[g_selected], 2, 1);
        } else {
            int shift = static_cast<int>((elapsed * 16) / SLIDE_DURATION_MS);
            if (g_slide_dir > 0) {
                g_canvas.blit12x12(LAUNCHER_ICONS[g_slide_from], 2 - shift, 1);
                g_canvas.blit12x12(LAUNCHER_ICONS[g_selected], 18 - shift, 1);
            } else {
                g_canvas.blit12x12(LAUNCHER_ICONS[g_slide_from], 2 + shift, 1);
                g_canvas.blit12x12(LAUNCHER_ICONS[g_selected], -14 + shift, 1);
            }
        }
    } else {
        g_canvas.blit12x12(LAUNCHER_ICONS[g_selected], 2, 1);
    }

    // Pagination bar on rows 14..15 for DEMO_COUNT=6
    static const int DOT_X[DEMO_COUNT] = {2, 4, 6, 9, 11, 13};
    for (int i = 0; i < DEMO_COUNT; ++i) {
        g_canvas.set(DOT_X[i], 15, true);
        if (i == g_selected) {
            g_canvas.set(DOT_X[i], 14, true);
        }
    }
    // Tiny top-right corner dot when EspHub is connected
    if (eh_connected()) {
        g_canvas.set(15, 0, true);
    }
}

// ---------------------------------------------------------------------------
// Overlay Toast (Brightness bar / Mute icon)
// ---------------------------------------------------------------------------
static void renderOverlay()
{
    g_canvas.clear();
    if (g_overlay == OVERLAY_BRIGHT) {
        // Sun icon top + 14px brightness bar bottom
        g_canvas.fillRect(6, 3, 4, 4, true);
        g_canvas.set(7, 1, true); g_canvas.set(8, 1, true);
        g_canvas.set(7, 8, true); g_canvas.set(8, 8, true);
        g_canvas.set(4, 4, true); g_canvas.set(4, 5, true);
        g_canvas.set(11, 4, true); g_canvas.set(11, 5, true);
        g_canvas.drawRect(1, 11, 14, 4);
        int fill = (static_cast<int>(g_brightness) * 12) / 255;
        if (fill > 0) g_canvas.fillRect(2, 12, std::min(12, fill), 2, true);
    } else if (g_overlay == OVERLAY_MUTE) {
        // Speaker cone
        g_canvas.fillRect(2, 6, 3, 4, true);
        g_canvas.fillRect(5, 5, 2, 6, true);
        g_canvas.fillRect(7, 3, 2, 10, true);
        if (g_muted) {
            // X mark
            for (int i = 0; i < 5; ++i) {
                g_canvas.set(10 + i, 6 + i, true);
                g_canvas.set(14 - i, 6 + i, true);
            }
        } else {
            // Sound waves
            g_canvas.fillRect(11, 6, 1, 4, true);
            g_canvas.fillRect(13, 4, 1, 8, true);
        }
    }
}

// ---------------------------------------------------------------------------
// EspHub Always-On JSON Message Handler
// ---------------------------------------------------------------------------
static void sendTelemetryReply(const char *reply_to, bool ok, const char *note = nullptr)
{
    cJSON *out = cJSON_CreateObject();
    if (!out) return;
    cJSON_AddBoolToObject(out, "ok", ok);
    cJSON_AddStringToObject(out, "app", g_in_launcher ? "launcher" : DEMO_NAMES[g_selected]);
    cJSON_AddStringToObject(out, "selected", DEMO_NAMES[g_selected]);
    cJSON_AddBoolToObject(out, "launcher", g_in_launcher);
    cJSON_AddNumberToObject(out, "battery", static_cast<int>(M5.Power.getBatteryLevel()));
    cJSON_AddBoolToObject(out, "charging", M5.Power.isCharging());
    cJSON_AddNumberToObject(out, "mv", static_cast<int>(M5.Power.getBatteryVoltage()));
    cJSON_AddNumberToObject(out, "brightness", g_brightness);
    cJSON_AddBoolToObject(out, "mute", g_muted);
    cJSON_AddBoolToObject(out, "hub", eh_connected());
    cJSON_AddBoolToObject(out, "time_synced", isTimeSynced());
    cJSON_AddNumberToObject(out, "ax", std::round(g_ax * 100.0f) / 100.0f);
    cJSON_AddNumberToObject(out, "ay", std::round(g_ay * 100.0f) / 100.0f);
    cJSON_AddNumberToObject(out, "az", std::round(g_az * 100.0f) / 100.0f);
    if (note) cJSON_AddStringToObject(out, "note", note);

    char *js = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    if (js) {
        eh_message_send(js, reply_to);
        free(js);
    }
}

static void pollEspHubMessages()
{
    char *raw = eh_message_receive();
    if (!raw) return;

    cJSON *env = cJSON_Parse(raw);
    free(raw);
    if (!env) return;

    const char *msg_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(env, "id"));
    const cJSON *payload = cJSON_GetObjectItemCaseSensitive(env, "payload");
    bool ok = true;
    const char *note = nullptr;

    if (cJSON_IsObject(payload)) {
        const char *cmd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "cmd"));
        if (cmd && std::strcmp(cmd, "app") == 0) {
            const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "name"));
            if (name && std::strcmp(name, "launcher") == 0) {
                returnToLauncher();
            } else if (name) {
                bool found = false;
                for (int i = 0; i < DEMO_COUNT; ++i) {
                    if (std::strcmp(name, DEMO_NAMES[i]) == 0) {
                        enterDemo(static_cast<DemoId>(i));
                        static const Note go[] = {{660, 35}, {990, 55}};
                        playMelody(go, 2);
                        found = true;
                        break;
                    }
                }
                if (!found) { ok = false; note = "unknown app"; }
            }
        } else if (cmd && std::strcmp(cmd, "text") == 0) {
            const char *msg = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "msg"));
            if (msg && msg[0]) {
                strlcpy(g_board.text, msg, sizeof(g_board.text));
                g_board.mode = BOARD_TEXT;
                g_board.scroll_x = 16;
                g_board.paused = false;
                enterDemo(DEMO_BOARD);
                static const Note notif[] = {{880, 45}, {1174, 70}};
                playMelody(notif, 2);
            } else {
                ok = false; note = "missing msg";
            }
        } else if (cmd && std::strcmp(cmd, "bitmap") == 0) {
            const cJSON *rows = cJSON_GetObjectItemCaseSensitive(payload, "rows");
            if (cJSON_IsArray(rows) && cJSON_GetArraySize(rows) == 16) {
                for (int y = 0; y < 16; ++y) {
                    const cJSON *item = cJSON_GetArrayItem(rows, y);
                    g_board.custom_bmp[y] = cJSON_IsNumber(item) ? static_cast<uint16_t>(item->valueint & 0xFFFF) : 0;
                }
                g_board.mode = BOARD_BITMAP;
                enterDemo(DEMO_BOARD);
                static const Note notif[] = {{784, 45}, {1046, 70}};
                playMelody(notif, 2);
            } else {
                ok = false; note = "rows must be 16 uint16s";
            }
        } else if (cmd && std::strcmp(cmd, "brightness") == 0) {
            const cJSON *val = cJSON_GetObjectItemCaseSensitive(payload, "value");
            if (cJSON_IsNumber(val)) {
                setBrightnessValue(static_cast<uint8_t>(std::clamp(val->valueint, 0, 255)));
                showOverlay(OVERLAY_BRIGHT, 700);
            } else {
                ok = false; note = "missing value";
            }
        } else if (cmd && std::strcmp(cmd, "mute") == 0) {
            const cJSON *val = cJSON_GetObjectItemCaseSensitive(payload, "value");
            if (cJSON_IsBool(val)) {
                g_muted = cJSON_IsTrue(val);
                if (g_muted) M5.Buzzer.stop();
                showOverlay(OVERLAY_MUTE, 700);
            } else {
                ok = false; note = "missing value";
            }
        } else if (cmd && std::strcmp(cmd, "tone") == 0) {
            const cJSON *freq = cJSON_GetObjectItemCaseSensitive(payload, "freq");
            const cJSON *ms = cJSON_GetObjectItemCaseSensitive(payload, "ms");
            if (cJSON_IsNumber(freq)) {
                uint32_t dur = cJSON_IsNumber(ms) ? static_cast<uint32_t>(std::clamp(ms->valueint, 10, 2000)) : 120u;
                beep(static_cast<float>(std::clamp(freq->valueint, 100, 8000)), dur);
            }
        }
    }

    sendTelemetryReply(msg_id, ok, note);
    cJSON_Delete(env);
}

// ---------------------------------------------------------------------------
// Main Entrypoint
// ---------------------------------------------------------------------------
extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Starting CoreMatrix User Demo");

    // 1. Start EspHub Agent & SDK-managed Wi-Fi (SDK v9.1.0)
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());

    // 2. Configure timezone (CST-8) for SNTP clock
    setenv("TZ", "CST-8", 1);
    tzset();

    // 3. Initialize M5Unified (Display, Buttons, IMU, Power, IOE1 PWM Buzzer)
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setColorDepth(8);
    M5.Display.setRotation(1);
    setBrightnessValue(BRIGHT_LEVELS[g_bright_idx]);

    M5.BtnA.setHoldThresh(600);
    M5.BtnB.setHoldThresh(600);
    M5.BtnC.setHoldThresh(600);

    // Boot chime
    static const Note boot_jingle[] = {{523, 50}, {659, 50}, {784, 90}};
    playMelody(boot_jingle, 3);

    // 4. Main single-threaded I2C/UI loop
    for (;;) {
        uint32_t now = millis();
        M5.update();
        updateMelody(now);

        // Lazily start SNTP once Hub/Wi-Fi is up
        if (!g_sntp_started && eh_connected()) {
            esp_sntp_config_t sntp_cfg = {};
            sntp_cfg.start = true;
            sntp_cfg.num_of_servers = 2;
            sntp_cfg.servers[0] = "ntp.aliyun.com";
            sntp_cfg.servers[1] = "pool.ntp.org";
            if (esp_netif_sntp_init(&sntp_cfg) == ESP_OK) {
                g_sntp_started = true;
                ESP_LOGI(TAG, "SNTP initialized");
            }
        }

        // Poll EspHub remote JSON commands
        pollEspHubMessages();

        // Sample BMI270 IMU at ~40 Hz
        bool shaken = false;
        if (M5.Imu.isEnabled() && now - g_last_imu_ms >= 25) {
            g_last_imu_ms = now;
            if (M5.Imu.update()) {
                M5.Imu.getAccel(&g_ax, &g_ay, &g_az);
                float mag = std::sqrt(g_ax * g_ax + g_ay * g_ay + g_az * g_az);
                if (mag > 2.25f && now - g_last_shake_ms > 550) {
                    g_last_shake_ms = now;
                    shaken = true;
                }
            }
        }

        // Read button events
        bool clickA = M5.BtnA.wasClicked();
        bool clickB = M5.BtnB.wasClicked();
        bool clickC = M5.BtnC.wasClicked();
        bool holdA  = M5.BtnA.wasHold();
        bool holdB  = M5.BtnB.wasHold();
        bool holdC  = M5.BtnC.wasHold();

        if (g_in_launcher) {
            if (holdA) {
                g_bright_idx = (g_bright_idx + 1) % 3;
                setBrightnessValue(BRIGHT_LEVELS[g_bright_idx]);
                showOverlay(OVERLAY_BRIGHT);
                beep(784, 30);
            } else if (holdC) {
                g_muted = !g_muted;
                if (g_muted) M5.Buzzer.stop();
                else beep(988, 35);
                showOverlay(OVERLAY_MUTE);
            } else if (clickA) {
                g_slide_from = g_selected;
                g_selected = static_cast<DemoId>((static_cast<int>(g_selected) - 1 + DEMO_COUNT) % DEMO_COUNT);
                g_slide_dir = -1;
                g_sliding = true;
                g_slide_start_ms = now;
                beep(740, 22);
            } else if (clickC) {
                g_slide_from = g_selected;
                g_selected = static_cast<DemoId>((static_cast<int>(g_selected) + 1) % DEMO_COUNT);
                g_slide_dir = +1;
                g_sliding = true;
                g_slide_start_ms = now;
                beep(880, 22);
            } else if (clickB) {
                static const Note enter_jingle[] = {{660, 35}, {990, 55}};
                playMelody(enter_jingle, 2);
                enterDemo(g_selected);
            }
        } else {
            // Universal exit to Launcher: hold BtnB (600 ms)
            if (holdB) {
                returnToLauncher();
            } else {
                switch (g_selected) {
                    case DEMO_CLOCK:  clockUpdate(now, clickA, clickB, clickC); break;
                    case DEMO_SAND:   sandUpdate(now, clickA, clickB, clickC, shaken); break;
                    case DEMO_SNAKE:  snakeUpdate(now, clickA, clickB, clickC); break;
                    case DEMO_LIFE:   lifeUpdate(now, clickA, clickB, clickC, shaken); break;
                    case DEMO_BOARD:  boardUpdate(now, clickA, clickB, clickC); break;
                    case DEMO_STATUS: statusUpdate(now, clickA, clickB, clickC); break;
                    default: break;
                }
            }
        }

        // Render active view (or temporary HUD overlay)
        if (g_overlay != OVERLAY_NONE && now < g_overlay_until_ms) {
            renderOverlay();
        } else {
            g_overlay = OVERLAY_NONE;
            if (g_in_launcher) {
                renderLauncher(now);
            }
        }

        g_canvas.present();
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}
