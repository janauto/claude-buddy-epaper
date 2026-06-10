#include "epd_driver.h"
#include "font5x8.h"
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <esp_log.h>

#define TAG "epd"

// Pin definitions (Waveshare ESP32-S3-ePaper-1.54G)
#define EPD_DC_PIN      GPIO_NUM_10
#define EPD_CS_PIN      GPIO_NUM_11
#define EPD_SCK_PIN     GPIO_NUM_12
#define EPD_MOSI_PIN    GPIO_NUM_13
#define EPD_RST_PIN     GPIO_NUM_9
#define EPD_BUSY_PIN    GPIO_NUM_8
#define EPD_PWR_PIN     GPIO_NUM_6
#define Audio_PWR_PIN   GPIO_NUM_42
#define VBAT_PWR_PIN    GPIO_NUM_17
#define BOOT_BTN_PIN    GPIO_NUM_0
#define EPD_SPI_NUM     SPI2_HOST

uint8_t g_fb[EPD_FB_SIZE];

static spi_device_handle_t s_spi;

#define rst_1 gpio_set_level(EPD_RST_PIN, 1)
#define rst_0 gpio_set_level(EPD_RST_PIN, 0)
#define cs_1  gpio_set_level(EPD_CS_PIN, 1)
#define cs_0  gpio_set_level(EPD_CS_PIN, 0)
#define dc_1  gpio_set_level(EPD_DC_PIN, 1)
#define dc_0  gpio_set_level(EPD_DC_PIN, 0)
#define ReadBusy gpio_get_level(EPD_BUSY_PIN)

// ──────────────── low-level SPI (from verified Test driver) ────────────────
static void epd_readbusyh(void) {
    vTaskDelay(pdMS_TO_TICKS(100));
    int cnt = 0;
    while (1) {
        if (ReadBusy) return;
        vTaskDelay(pdMS_TO_TICKS(100));
        if (++cnt > 300) { ESP_LOGE(TAG, "BUSY timeout"); return; }
    }
}

static void spi_send_byte(uint8_t b) {
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.length = 8;
    t.tx_buffer = &b;
    spi_device_polling_transmit(s_spi, &t);
}

static void epd_cmd(uint8_t reg)  { dc_0; cs_0; spi_send_byte(reg); cs_1; }
static void epd_data(uint8_t d)   { dc_1; cs_0; spi_send_byte(d);   cs_1; }

static void epd_send_buf(const uint8_t* data, int len) {
    dc_1; cs_0;
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    int chunks = len / 5000, rem = len % 5000;
    const uint8_t* p = data;
    while (chunks--) {
        t.length = 8 * 5000; t.tx_buffer = p;
        spi_device_polling_transmit(s_spi, &t);
        p += 5000;
    }
    if (rem > 0) {
        t.length = 8 * rem; t.tx_buffer = p;
        spi_device_polling_transmit(s_spi, &t);
    }
    cs_1;
}

static void epd_reset(void) {
    rst_1; vTaskDelay(pdMS_TO_TICKS(200));
    rst_0; vTaskDelay(pdMS_TO_TICKS(20));
    rst_1; vTaskDelay(pdMS_TO_TICKS(200));
}

static void epd_turn_on(void) {
    epd_cmd(0x12); epd_data(0x00);
    epd_readbusyh();
}

// ──────────────── public panel API ────────────────
void epd_power_on() {
    gpio_config_t gc = {};
    gc.intr_type = GPIO_INTR_DISABLE;
    gc.mode = GPIO_MODE_OUTPUT;
    gc.pin_bit_mask = (1ULL<<EPD_PWR_PIN)|(1ULL<<Audio_PWR_PIN)|(1ULL<<VBAT_PWR_PIN);
    gc.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&gc);
    gpio_set_level(EPD_PWR_PIN, 0);
    gpio_set_level(Audio_PWR_PIN, 0);
    gpio_set_level(VBAT_PWR_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    // BOOT button input, active low
    gc.mode = GPIO_MODE_INPUT;
    gc.pin_bit_mask = (1ULL<<BOOT_BTN_PIN);
    gc.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&gc);

    spi_bus_config_t bus = {};
    bus.miso_io_num = -1;
    bus.mosi_io_num = EPD_MOSI_PIN;
    bus.sclk_io_num = EPD_SCK_PIN;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 65536;
    spi_bus_initialize(EPD_SPI_NUM, &bus, SPI_DMA_CH_AUTO);

    spi_device_interface_config_t dev = {};
    dev.spics_io_num = -1;
    dev.clock_speed_hz = 20 * 1000 * 1000;
    dev.mode = 0;
    dev.queue_size = 1;
    spi_bus_add_device(EPD_SPI_NUM, &dev, &s_spi);
}

void epd_init() {
    gpio_config_t gc = {};
    gc.intr_type = GPIO_INTR_DISABLE;
    gc.mode = GPIO_MODE_OUTPUT;
    gc.pin_bit_mask = (1ULL<<EPD_RST_PIN)|(1ULL<<EPD_DC_PIN)|(1ULL<<EPD_CS_PIN);
    gc.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&gc);

    gc.mode = GPIO_MODE_INPUT;
    gc.pin_bit_mask = (1ULL<<EPD_BUSY_PIN);
    gc.pull_up_en = GPIO_PULLUP_DISABLE;
    gpio_config(&gc);

    rst_1;
    epd_reset();

    epd_cmd(0x4D); epd_data(0x78);
    epd_cmd(0x00); epd_data(0x0F); epd_data(0x29);       // PSR
    epd_cmd(0x06); epd_data(0x0D); epd_data(0x12); epd_data(0x30);
                   epd_data(0x20); epd_data(0x19); epd_data(0x2A); epd_data(0x22);
    epd_cmd(0x50); epd_data(0x37);                        // CDI
    epd_cmd(0x61); epd_data(EPD_WIDTH/256); epd_data(EPD_WIDTH%256);
                   epd_data(EPD_HEIGHT/256); epd_data(EPD_HEIGHT%256);
    epd_cmd(0xE9); epd_data(0x01);
    epd_cmd(0x30); epd_data(0x08);
    epd_cmd(0x04);                                        // power on
    epd_readbusyh();
    ESP_LOGI(TAG, "init done");
}

void epd_display(const uint8_t* img) {
    epd_cmd(0x10);
    epd_send_buf(img, EPD_FB_SIZE);
    epd_turn_on();
}

void epd_display_fb() { epd_display(g_fb); }

void epd_clear(uint8_t level) {
    uint8_t byte = (level<<6)|(level<<4)|(level<<2)|level;
    memset(g_fb, byte, EPD_FB_SIZE);
    epd_display_fb();
}

void epd_sleep() {
    epd_cmd(0x02); epd_data(0x00);
    epd_readbusyh();
    epd_cmd(0x07); epd_data(0xA5);
}

bool epd_boot_pressed() { return gpio_get_level(BOOT_BTN_PIN) == 0; }

// ──────────────── framebuffer drawing ────────────────
void fbClear(uint8_t level) {
    uint8_t byte = (level<<6)|(level<<4)|(level<<2)|level;
    memset(g_fb, byte, EPD_FB_SIZE);
}

void fbSetPixel(int x, int y, uint8_t level) {
    if (x < 0 || x >= EPD_WIDTH || y < 0 || y >= EPD_HEIGHT) return;
    int idx = y * (EPD_WIDTH / 4) + (x >> 2);
    int shift = (3 - (x & 3)) * 2;          // MSB = leftmost pixel
    g_fb[idx] = (g_fb[idx] & ~(0x3 << shift)) | ((level & 0x3) << shift);
}

void fbRect(int x, int y, int w, int h, uint8_t level) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            fbSetPixel(x + i, y + j, level);
}

void fbHLine(int x, int y, int w, uint8_t level) {
    for (int i = 0; i < w; i++) fbSetPixel(x + i, y, level);
}

void fbChar(int x, int y, char c, uint8_t level, uint8_t scale) {
    const uint8_t* g = &FONT5X8[(uint8_t)c * 5];
    for (int cx = 0; cx < 5; cx++) {
        uint8_t col = g[cx];
        for (int ry = 0; ry < 8; ry++) {
            if (col & (1 << ry)) {
                if (scale == 1) fbSetPixel(x + cx, y + ry, level);
                else fbRect(x + cx*scale, y + ry*scale, scale, scale, level);
            }
        }
    }
}

void fbText(int x, int y, const char* s, uint8_t level, uint8_t scale) {
    int cw = 6 * scale;
    for (const char* p = s; *p; p++, x += cw) fbChar(x, y, *p, level, scale);
}

int fbTextWidth(const char* s, uint8_t scale) {
    return (int)strlen(s) * 6 * scale;
}

uint8_t rgb565ToInk(uint16_t c) {
    int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
    int R = r * 255 / 31, G = g * 255 / 63, B = b * 255 / 31;
    int lum = (R * 3 + G * 6 + B) / 10;
    if (lum < 24) return EPD_BLACK;          // near-black ink stays black
    if (R > 150 && G > 150 && B < 130) return EPD_YELLOW;
    if (R > 150 && G < 110)            return EPD_RED;
    return EPD_BLACK;                         // white/cyan/green/etc -> black on white
}
