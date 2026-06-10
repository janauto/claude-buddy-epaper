#pragma once
#include <stdint.h>

// Lean NVS-backed persistence for the e-paper buddy. (The upstream stats.h
// also tracked mood/energy/velocity for the M5 HUD, which this board's UI
// doesn't render, so those are omitted.)

void statsInit();

// Chosen species (persists across reboots). 0xFF = never set.
uint8_t speciesIdxLoad();
void    speciesIdxSave(uint8_t idx);

// Output-token accounting → level. Bridge sends a cumulative total; we add
// deltas and persist only on level-up to spare NVS wear.
void    statsOnBridgeTokens(uint32_t bridgeTotal);
bool    statsPollLevelUp();          // true once after each level-up
uint8_t statsLevel();
uint32_t statsTokens();

void     statsOnApproval();
void     statsOnDenial();
uint16_t statsApprovals();
uint16_t statsDenials();

// Owner first name, pushed by the desktop bridge ({"cmd":"owner",...}).
const char* ownerName();
void        ownerSet(const char* name);

// LED-on-attention preference (default true).
bool ledEnabled();
void ledSet(bool on);
