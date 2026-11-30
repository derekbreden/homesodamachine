#pragma once

#include <stdint.h>

// Non-blocking hardware PCNT driver for HSM-0589 (SIG-13).
// Alternates SEL=LOW (U1B reference comb) and SEL=HIGH (U1A sump sense comb),
// settling between toggles and gating pulses on PIN_LEAK_FREQ.
void leakSensorBegin();
bool leakSensorService(uint32_t nowMs, uint32_t &refHz, uint32_t &senseHz);
bool leakSensorReady();
