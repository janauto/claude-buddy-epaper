#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>

#define TAG "buddy"

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Claude Buddy ePaper - skeleton boot");
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
