#pragma once
#include <stdint.h>

// Live snapshot of Claude desktop state. Populated by the BLE data layer
// (Phase 5); for now the demo driver fills it directly. Mirrors the upstream
// claude-desktop-buddy TamaState so the data parser can be ported verbatim.
struct TamaState {
    uint8_t  sessionsTotal;
    uint8_t  sessionsRunning;
    uint8_t  sessionsWaiting;
    bool     recentlyCompleted;
    uint32_t tokensToday;
    uint32_t lastUpdated;
    char     msg[24];
    bool     connected;
    char     lines[8][92];
    uint8_t  nLines;
    uint16_t lineGen;
    char     promptId[40];      // pending permission request; empty = none
    char     promptTool[20];
    char     promptHint[44];
};
