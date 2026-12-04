#include <Preferences.h>

#include "leak_store.h"

namespace {
const char *const kNamespace = "leak";
const char *const kLatchKey  = "latch";
}  // namespace

machine_policy::LeakState leakLatchLoad() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) return machine_policy::LeakState::Unknown;
    const uint8_t raw = prefs.getUChar(kLatchKey, 0);
    prefs.end();
    if (raw == static_cast<uint8_t>(machine_policy::LeakState::Leak)) {
        return machine_policy::LeakState::Leak;
    }
    if (raw == static_cast<uint8_t>(machine_policy::LeakState::DeepFlood)) {
        return machine_policy::LeakState::DeepFlood;
    }
    return machine_policy::LeakState::Unknown;
}

void leakLatchSave(machine_policy::LeakState state) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    const uint8_t raw =
        (state == machine_policy::LeakState::Leak ||
         state == machine_policy::LeakState::DeepFlood)
            ? static_cast<uint8_t>(state)
            : 0;
    prefs.putUChar(kLatchKey, raw);
    prefs.end();
}
