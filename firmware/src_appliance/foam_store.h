#pragma once

#include "foam_health_policy.h"

// Persists cold-core foam health calibration and rolling warm-up state in NVS.
void foamStoreLoad(machine_policy::FoamSnapshot &out);
void foamStoreSave(const machine_policy::FoamSnapshot &snap);
