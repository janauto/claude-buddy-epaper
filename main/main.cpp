#include <stdio.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <esp_timer.h>
#include "epd_driver.h"
#include "buddy.h"
#include "persona.h"
#include "stats.h"

#define TAG "buddy"

static const char* STATE_NAMES[7] = {
    "sleep", "idle", "busy", "attention", "celebrate", "dizzy", "heart"
};

// ── Demo: step through all 7 persona states, one per panel refresh ──
// (A 4-color full refresh takes ~20s, so we advance one state per render
//  rather than on a wall clock the panel can't keep up with.)
static const char* DEMO_MSG[7] = {
    "No Claude connected", "idle", "running tests", "approve: Bash",
    "turn complete", "shaken", "approved!"
};

// Render the home screen: pet for `state` + a status line.
static void renderHome(const char* msg, PersonaState state) {
    fbClear(EPD_WHITE);
    buddyRenderFrame(state);

    fbHLine(0, 176, EPD_WIDTH, EPD_BLACK);
    fbText(4, 182, msg, EPD_BLACK, 1);
    fbText(4, 192, STATE_NAMES[state], EPD_RED, 1);
    char idx[24];
    snprintf(idx, sizeof(idx), "%s %u/%u", buddySpeciesName(),
             buddySpeciesIdx() + 1, buddySpeciesCount());
    fbText(EPD_WIDTH - fbTextWidth(idx, 1) - 2, 192, idx, EPD_BLACK, 1);

    epd_display_fb();
    ESP_LOGI(TAG, "render: %s / %s", STATE_NAMES[state], msg);
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Phase 3: persona state machine + demo (~20s/refresh)");
    epd_power_on();
    epd_init();
    statsInit();
    buddyInit();

    uint8_t state = 0;
    while (1) {
        renderHome(DEMO_MSG[state], (PersonaState)state);
        state = (state + 1) % 7;

        // brief window to let BOOT pick a different species before next refresh
        for (int i = 0; i < 40; i++) {
            if (epd_boot_pressed()) {
                while (epd_boot_pressed()) vTaskDelay(pdMS_TO_TICKS(10));
                buddyNextSpecies();
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

