#include "stats.h"
#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"

#define NS "buddy"
static const uint32_t TOKENS_PER_LEVEL = 50000;

static uint32_t s_tokens = 0;
static uint8_t  s_level = 0;
static uint16_t s_approvals = 0, s_denials = 0;
static char     s_owner[32] = "";
static bool     s_led = true;

static uint32_t s_lastBridgeTokens = 0;
static bool     s_tokensSynced = false;
static bool     s_levelUpPending = false;

static nvs_handle_t openNvs(bool rw) {
    nvs_handle_t h = 0;
    nvs_open(NS, rw ? NVS_READWRITE : NVS_READONLY, &h);
    return h;
}
static uint8_t  getU8 (nvs_handle_t h, const char* k, uint8_t d)  { uint8_t v;  return nvs_get_u8(h,k,&v)==ESP_OK?v:d; }
static uint16_t getU16(nvs_handle_t h, const char* k, uint16_t d) { uint16_t v; return nvs_get_u16(h,k,&v)==ESP_OK?v:d; }
static uint32_t getU32(nvs_handle_t h, const char* k, uint32_t d) { uint32_t v; return nvs_get_u32(h,k,&v)==ESP_OK?v:d; }

void statsInit() {
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    nvs_handle_t h = openNvs(false);
    if (!h) return;
    s_tokens    = getU32(h, "tok", 0);
    s_level     = getU8 (h, "lvl", 0);
    s_approvals = getU16(h, "appr", 0);
    s_denials   = getU16(h, "deny", 0);
    s_led       = getU8 (h, "s_led", 1) != 0;
    size_t len = sizeof(s_owner);
    if (nvs_get_str(h, "owner", s_owner, &len) != ESP_OK) s_owner[0] = 0;
    nvs_close(h);
    if (s_tokens == 0 && s_level > 0) s_tokens = (uint32_t)s_level * TOKENS_PER_LEVEL;
}

uint8_t speciesIdxLoad() {
    nvs_handle_t h = openNvs(false);
    if (!h) return 0xFF;
    uint8_t v = getU8(h, "species", 0xFF);
    nvs_close(h);
    return v;
}
void speciesIdxSave(uint8_t idx) {
    nvs_handle_t h = openNvs(true);
    if (!h) return;
    nvs_set_u8(h, "species", idx);
    nvs_commit(h);
    nvs_close(h);
}

void statsOnBridgeTokens(uint32_t bridgeTotal) {
    if (!s_tokensSynced) { s_lastBridgeTokens = bridgeTotal; s_tokensSynced = true; return; }
    if (bridgeTotal < s_lastBridgeTokens) { s_lastBridgeTokens = bridgeTotal; return; }  // bridge restart
    uint32_t delta = bridgeTotal - s_lastBridgeTokens;
    s_lastBridgeTokens = bridgeTotal;
    if (delta == 0) return;

    uint8_t before = (uint8_t)(s_tokens / TOKENS_PER_LEVEL);
    s_tokens += delta;
    uint8_t after = (uint8_t)(s_tokens / TOKENS_PER_LEVEL);
    if (after > before) {
        s_level = after;
        s_levelUpPending = true;
        nvs_handle_t h = openNvs(true);
        if (h) { nvs_set_u32(h, "tok", s_tokens); nvs_set_u8(h, "lvl", s_level); nvs_commit(h); nvs_close(h); }
    }
}

bool     statsPollLevelUp() { bool r = s_levelUpPending; s_levelUpPending = false; return r; }
uint8_t  statsLevel()   { return s_level; }
uint32_t statsTokens()  { return s_tokens; }
uint16_t statsApprovals() { return s_approvals; }
uint16_t statsDenials()   { return s_denials; }

static void putU16(const char* k, uint16_t v) {
    nvs_handle_t h = openNvs(true);
    if (h) { nvs_set_u16(h, k, v); nvs_commit(h); nvs_close(h); }
}
void statsOnApproval() { s_approvals++; putU16("appr", s_approvals); }
void statsOnDenial()   { s_denials++;   putU16("deny", s_denials); }

const char* ownerName() { return s_owner; }
void ownerSet(const char* name) {
    // strip control/JSON-breaking chars
    size_t j = 0;
    for (size_t i = 0; name[i] && j < sizeof(s_owner) - 1; i++) {
        char c = name[i];
        if (c != '"' && c != '\\' && (uint8_t)c >= 0x20) s_owner[j++] = c;
    }
    s_owner[j] = 0;
    nvs_handle_t h = openNvs(true);
    if (h) { nvs_set_str(h, "owner", s_owner); nvs_commit(h); nvs_close(h); }
}

bool ledEnabled() { return s_led; }
void ledSet(bool on) {
    s_led = on;
    nvs_handle_t h = openNvs(true);
    if (h) { nvs_set_u8(h, "s_led", on ? 1 : 0); nvs_commit(h); nvs_close(h); }
}
