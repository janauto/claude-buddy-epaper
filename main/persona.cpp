#include "persona.h"
#include <esp_timer.h>

// Upstream derive() (claude-desktop-buddy main.cpp): not-connected sleeps,
// a pending approval grabs attention, 3+ running sessions reads as busy,
// otherwise the buddy just hangs out idle.
PersonaState personaDerive(const TamaState& s) {
    if (!s.connected)           return P_SLEEP;
    if (s.sessionsWaiting > 0)  return P_ATTENTION;
    if (s.sessionsRunning >= 3) return P_BUSY;
    return P_IDLE;
}

static PersonaState s_oneShot = P_IDLE;
static int64_t      s_oneShotUntil = 0;   // microseconds (esp_timer)

void personaTriggerOneShot(PersonaState s, uint32_t durMs) {
    s_oneShot = s;
    s_oneShotUntil = esp_timer_get_time() + (int64_t)durMs * 1000;
}

PersonaState personaActive(const TamaState& s) {
    if (esp_timer_get_time() < s_oneShotUntil) return s_oneShot;
    return personaDerive(s);
}
