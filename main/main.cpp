#include <stdio.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include "epd_driver.h"
#include "buddy.h"
#include "persona.h"
#include "stats.h"
#include "ble_bridge.h"
#include "data.h"

#define TAG "buddy"
#define LED_PIN GPIO_NUM_3

static const char* STATE_NAMES[7] = {
    "sleep", "idle", "busy", "attention", "celebrate", "dizzy", "heart"
};

// ── word-wrap a string into the framebuffer at 1x, returns next y ──
static int fbWrapped(int x, int y, const char* s, int maxChars, uint8_t ink, int maxLines) {
    char line[64];
    int lines = 0;
    while (*s && lines < maxLines) {
        int n = 0;
        while (s[n] && n < maxChars) n++;
        // back up to a space if we cut mid-word
        if (s[n] && n == maxChars) {
            int b = n;
            while (b > 0 && s[b] != ' ') b--;
            if (b > 0) n = b;
        }
        memcpy(line, s, n); line[n] = 0;
        fbText(x, y, line, ink, 1);
        y += 10; lines++;
        s += n;
        while (*s == ' ') s++;
    }
    return y;
}

// ── home screen: pet + status line ──
static void renderHome(const TamaState& ts, PersonaState state) {
    fbClear(EPD_WHITE);
    buddyRenderFrame(state);
    fbHLine(0, 174, EPD_WIDTH, EPD_BLACK);

    const char* greet = ts.msg;
    fbText(4, 180, greet, EPD_BLACK, 1);
    fbText(4, 190, STATE_NAMES[state], EPD_RED, 1);
    char idx[24];
    snprintf(idx, sizeof(idx), "%s %u/%u", buddySpeciesName(),
             buddySpeciesIdx() + 1, buddySpeciesCount());
    fbText(EPD_WIDTH - fbTextWidth(idx, 1) - 2, 190, idx, EPD_BLACK, 1);
    epd_display_fb();
    ESP_LOGI(TAG, "home: %s / %s", STATE_NAMES[state], greet);
}

// ── approval screen: big prompt + A=approve / hold=deny ──
static void renderApproval(const TamaState& ts) {
    fbClear(EPD_WHITE);
    fbRect(0, 0, EPD_WIDTH, 22, EPD_RED);
    fbText(6, 7, "PERMISSION", EPD_WHITE, 1);
    fbText(110, 7, "needed", EPD_WHITE, 1);

    fbText(6, 34, "tool:", EPD_BLACK, 1);
    fbText(48, 30, ts.promptTool, EPD_BLACK, 2);

    int y = fbWrapped(6, 64, ts.promptHint[0] ? ts.promptHint : "(no detail)",
                      32, EPD_BLACK, 6);
    (void)y;

    fbHLine(0, 168, EPD_WIDTH, EPD_BLACK);
    fbText(6, 176, "BOOT tap  = APPROVE", EPD_BLACK, 1);
    fbText(6, 188, "BOOT hold = DENY", EPD_RED, 1);
    epd_display_fb();
    ESP_LOGI(TAG, "approval: %s / %s", ts.promptTool, ts.promptHint);
}

static void ledSetLevel(bool on) { gpio_set_level(LED_PIN, on ? 1 : 0); }

// Returns: 0 none, 1 short tap, 2 long hold (>800ms). Blocks until release.
static int readButton() {
    if (!epd_boot_pressed()) return 0;
    vTaskDelay(pdMS_TO_TICKS(40));
    if (!epd_boot_pressed()) return 0;
    int held = 0;
    while (epd_boot_pressed()) { vTaskDelay(pdMS_TO_TICKS(20)); held += 20; }
    return held >= 800 ? 2 : 1;
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Claude Buddy ePaper");
    epd_power_on();
    epd_init();
    statsInit();
    buddyInit();
    dataInit();

    gpio_config_t led = {};
    led.mode = GPIO_MODE_OUTPUT;
    led.pin_bit_mask = (1ULL << LED_PIN);
    gpio_config(&led);
    ledSetLevel(false);

    bleInit("Claude");

    TamaState ts;
    memset(&ts, 0, sizeof(ts));
    strncpy(ts.msg, "No Claude connected", sizeof(ts.msg) - 1);

    PersonaState shownState = (PersonaState)0xFF;
    uint8_t      shownSpecies = 0xFF;
    bool         shownApproval = false;
    char         shownPromptId[40] = "";
    int64_t      promptShownAt = 0;
    bool         celebratedLevel = false;

    while (1) {
        dataPoll(&ts);

        if (statsPollLevelUp()) personaTriggerOneShot(P_CELEBRATE, 6000);

        bool hasPrompt = ts.promptId[0] != 0;
        PersonaState active = personaActive(ts);

        // LED blinks while an approval is pending (instant feedback the
        // slow panel can't give).
        ledSetLevel(hasPrompt && ledEnabled() && ((esp_timer_get_time() / 300000) & 1));

        // ── input ──
        int btn = readButton();
        if (hasPrompt && btn == 1) {                 // approve
            dataSendPermission(ts.promptId, "once");
            statsOnApproval();
            personaTriggerOneShot(P_HEART, 5000);
            ts.promptId[0] = 0; hasPrompt = false;
        } else if (hasPrompt && btn == 2) {          // deny
            dataSendPermission(ts.promptId, "deny");
            statsOnDenial();
            ts.promptId[0] = 0; hasPrompt = false;
        } else if (!hasPrompt && btn) {              // idle: switch species
            buddyNextSpecies();
        }

        // ── render, only when something visible changed ──
        if (hasPrompt) {
            if (!shownApproval || strcmp(shownPromptId, ts.promptId) != 0) {
                renderApproval(ts);
                shownApproval = true;
                strncpy(shownPromptId, ts.promptId, sizeof(shownPromptId) - 1);
                promptShownAt = esp_timer_get_time();
                shownState = (PersonaState)0xFF;
            }
        } else {
            active = personaActive(ts);
            if (shownApproval || active != shownState || buddySpeciesIdx() != shownSpecies) {
                renderHome(ts, active);
                shownState = active;
                shownSpecies = buddySpeciesIdx();
                shownApproval = false;
                shownPromptId[0] = 0;
            }
        }
        (void)promptShownAt; (void)celebratedLevel;

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
