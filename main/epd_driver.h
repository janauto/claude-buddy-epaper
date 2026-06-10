#pragma once
#include <stdint.h>

// ── Waveshare ESP32-S3-ePaper-1.54G: 200x200, 4-gray, 2bpp framebuffer ──
// SPI driver lifted from the verified Test project; framebuffer + 5x8 font
// renderer replaces TFT_eSPI for the buddy.

#define EPD_WIDTH   200
#define EPD_HEIGHT  200
#define EPD_FB_SIZE (EPD_WIDTH * EPD_HEIGHT / 4)   // 10000 bytes, 4 px/byte

// 2-bit palette. This panel is 4-COLOR (not grayscale): verified on hardware
// that value 0=black, 1=white, 2=yellow, 3=red.
#define EPD_BLACK   0
#define EPD_WHITE   1
#define EPD_YELLOW  2
#define EPD_RED     3

// Shared framebuffer the buddy renders into.
extern uint8_t g_fb[EPD_FB_SIZE];

// ── Panel control ──
void epd_power_on();        // power rails + SPI bus + BOOT button input
void epd_init();            // panel init sequence (call after power_on)
void epd_display(const uint8_t* img);  // push a full 10000-byte 2bpp frame
void epd_display_fb();      // push g_fb
void epd_clear(uint8_t level);
void epd_sleep();

// ── Framebuffer drawing (operates on g_fb) ──
void fbClear(uint8_t level);
void fbSetPixel(int x, int y, uint8_t level);
void fbRect(int x, int y, int w, int h, uint8_t level);      // filled
void fbHLine(int x, int y, int w, uint8_t level);
// Draw one glyph / string at scale (integer). Advance is 6*scale px/char.
void fbChar(int x, int y, char c, uint8_t level, uint8_t scale);
void fbText(int x, int y, const char* s, uint8_t level, uint8_t scale);
int  fbTextWidth(const char* s, uint8_t scale);              // pixels

// Map an RGB565 ink color (buddy art is bright-on-black) to the 4-color
// palette: reds->RED, yellows->YELLOW, everything else bright->BLACK ink.
uint8_t rgb565ToInk(uint16_t c);

// BOOT button (GPIO0, active low). Returns true while pressed.
bool epd_boot_pressed();
