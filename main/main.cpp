#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include "epd_driver.h"
#include "buddy.h"

#define TAG "buddy"

static const char* STATE_NAMES[7] = {
    "sleep", "idle", "busy", "attention", "celebrate", "dizzy", "heart"
};

// Render current species in `state` with a label, push to panel.
static void show(uint8_t state) {
    fbClear(EPD_WHITE);
    buddyRenderFrame(state);

    // bottom label: "<species>  <state>"
    char label[40];
    snprintf(label, sizeof(label), "%s", buddySpeciesName());
    fbText(4, 182, label, EPD_RED, 1);
    fbText(4, 192, STATE_NAMES[state], EPD_BLACK, 1);
    char idx[16];
    snprintf(idx, sizeof(idx), "%u/%u", buddySpeciesIdx() + 1, buddySpeciesCount());
    fbText(EPD_WIDTH - fbTextWidth(idx, 1) - 2, 192, idx, EPD_BLACK, 1);

    epd_display_fb();
    ESP_LOGI(TAG, "%s / %s", buddySpeciesName(), STATE_NAMES[state]);
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Phase 2: species browser (BOOT = next state/species)");
    epd_power_on();
    epd_init();
    buddyInit();

    uint8_t state = 0;
    show(state);

    // BOOT short-press cycles through 7 states, then advances to next species.
    while (1) {
        if (epd_boot_pressed()) {
            vTaskDelay(pdMS_TO_TICKS(50));
            if (epd_boot_pressed()) {
                while (epd_boot_pressed()) vTaskDelay(pdMS_TO_TICKS(10));
                vTaskDelay(pdMS_TO_TICKS(50));

                state++;
                if (state >= 7) { state = 0; buddyNextSpecies(); }
                show(state);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}
