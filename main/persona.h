#pragma once
#include <stdint.h>
#include "tama_state.h"

// Persona states, same order/indices as the species state-function tables
// (buddy.h Species::states[7]).
enum PersonaState {
    P_SLEEP, P_IDLE, P_BUSY, P_ATTENTION, P_CELEBRATE, P_DIZZY, P_HEART
};

// Base state derived from the live snapshot.
PersonaState personaDerive(const TamaState& s);

// Briefly force a state (celebrate on level-up, heart on quick approve).
// Overrides the derived base until the duration elapses.
void personaTriggerOneShot(PersonaState s, uint32_t durMs);

// Effective state = active one-shot (if any) else the derived base.
PersonaState personaActive(const TamaState& s);
