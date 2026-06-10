#pragma once
#include "tama_state.h"

// Poll BLE for newline-delimited JSON from the Claude desktop bridge and
// update `ts`. Handles heartbeat snapshots, prompt, time sync, owner, and
// simple command acks (status/owner/name/unpair). Sets ts.connected based
// on recency of the last live packet.
void dataInit();
void dataPoll(TamaState* ts);

// Send a permission decision back to the desktop. decision: "once" | "deny".
void dataSendPermission(const char* id, const char* decision);

// True if a live packet arrived within the staleness window.
bool dataConnected();
