#include <Preferences.h>

#include "foam_store.h"

namespace {
const char *const kNamespace = "foam";
const char *const kBaseKey   = "base";
const char *const kCurKey    = "cur";
const char *const kCntKey    = "cnt";
const char *const kStrkKey   = "strk";
const char *const kDegKey    = "deg";
const char *const kOffKey    = "off";
}  // namespace

void foamStoreLoad(machine_policy::FoamSnapshot &out) {
    out = machine_policy::FoamSnapshot();
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) return;
    out.sampleCount        = prefs.getUShort(kCntKey, 0);
    out.baselineRateCPerHr = prefs.getFloat(kBaseKey, 0.0f);
    out.currentRateCPerHr  = prefs.getFloat(kCurKey, 0.0f);
    out.degradedStreak     = prefs.getUChar(kStrkKey, 0);
    out.degraded           = prefs.getBool(kDegKey, false);
    out.lastOffS           = prefs.getULong(kOffKey, 0);
    prefs.end();
}

void foamStoreSave(const machine_policy::FoamSnapshot &snap) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    prefs.putUShort(kCntKey, snap.sampleCount);
    prefs.putFloat(kBaseKey, snap.baselineRateCPerHr);
    prefs.putFloat(kCurKey, snap.currentRateCPerHr);
    prefs.putUChar(kStrkKey, snap.degradedStreak);
    prefs.putBool(kDegKey, snap.degraded);
    prefs.putULong(kOffKey, snap.lastOffS);
    prefs.end();
}
