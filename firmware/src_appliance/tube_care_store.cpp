#include <Preferences.h>

#include "tube_care_store.h"

namespace {
const char *const kNamespace = "tubecare";

struct ChannelKeys {
    const char *jogIndex;
    const char *jogCount;
    const char *lastClock;
    const char *wearBase;
    const char *wearSmooth;
    const char *wearSamples;
    const char *wearStreak;
    const char *wearWorn;
};

const ChannelKeys kKeys[machine_policy::kTubeCareChannels] = {
    {"ji0", "jc0", "ck0", "wb0", "ws0", "wn0", "wk0", "ww0"},
    {"ji1", "jc1", "ck1", "wb1", "ws1", "wn1", "wk1", "ww1"},
};
}  // namespace

void tubeCareStoreLoad(machine_policy::TubeCareSnapshot &out) {
    out = machine_policy::TubeCareSnapshot();
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) return;
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        const ChannelKeys &k = kKeys[ch];
        out.recirc[ch].jogIndex           = prefs.getUChar(k.jogIndex, 0);
        out.recirc[ch].jogCount           = prefs.getULong(k.jogCount, 0);
        out.recirc[ch].lastActivityClockS = prefs.getULong(k.lastClock, 0);
        out.wear[ch].baselineMs           = prefs.getULong(k.wearBase, 0);
        out.wear[ch].smoothedMs           = prefs.getULong(k.wearSmooth, 0);
        out.wear[ch].sampleCount          = prefs.getUShort(k.wearSamples, 0);
        out.wear[ch].slowStreak           = prefs.getUChar(k.wearStreak, 0);
        out.wear[ch].worn                 = prefs.getBool(k.wearWorn, false);
    }
    prefs.end();
}

void tubeCareStoreSave(const machine_policy::TubeCareSnapshot &snap) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        const ChannelKeys &k = kKeys[ch];
        prefs.putUChar(k.jogIndex, snap.recirc[ch].jogIndex);
        prefs.putULong(k.jogCount, snap.recirc[ch].jogCount);
        prefs.putULong(k.lastClock, snap.recirc[ch].lastActivityClockS);
        prefs.putULong(k.wearBase, snap.wear[ch].baselineMs);
        prefs.putULong(k.wearSmooth, snap.wear[ch].smoothedMs);
        prefs.putUShort(k.wearSamples, snap.wear[ch].sampleCount);
        prefs.putUChar(k.wearStreak, snap.wear[ch].slowStreak);
        prefs.putBool(k.wearWorn, snap.wear[ch].worn);
    }
    prefs.end();
}
