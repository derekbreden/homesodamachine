#pragma once

#include "tube_care_policy.h"

// Persists per-channel recirculation jog phase/activity timestamp and
// reed-to-reed pump tube wear baselines in NVS.
void tubeCareStoreLoad(machine_policy::TubeCareSnapshot &out);
void tubeCareStoreSave(const machine_policy::TubeCareSnapshot &snap);
