#pragma once

#include "leak_policy.h"

// Persists the latched sump leak fault across power cycles in NVS so unplugging
// the machine cannot silently clear an active leak lockout.
machine_policy::LeakState leakLatchLoad();
void                      leakLatchSave(machine_policy::LeakState state);
