#include <Arduino.h>
#include <Preferences.h>
#include <stdio.h>
#include <string.h>

#include "wifi_store.h"
#include "faucet_link.h"
#include "sound.h"
#include "wifi_policy.h"

namespace {

constexpr const char *kNamespace = "hsmwifi";
constexpr uint32_t kPersistDelayMs = 500;
constexpr uint32_t kPersistRetryMs = 5000;
constexpr uint32_t kConsoleScanTimeoutMs = 8000;
constexpr uint32_t kUserConnectBusyMaxMs = 45000;
constexpr uint32_t kScanBusyMaxMs = 20000;
constexpr uint32_t kOptimisticGraceMs = 1500;
constexpr uint32_t kScanItemsGraceMs = 2000;

Preferences prefs;
wifi_policy::CredentialCoordinator coord;
bool storeOpen = false;
bool storageError = false;
uint32_t persistDueMs = 0;

bool radioOnline = false;
uint32_t syncedGen = 0;
bool syncStatusPending = false;
bool syncConnectPending = false;
bool pendingForget = false;

WifiStatusPayload lastRadioStatus{};
bool haveRadioStatus = false;
uint32_t lastRadioStatusMs = 0;
uint32_t lastRadioStatusGen = 0;

uint32_t attemptStartedMs = 0;
uint32_t scanStartedMs = 0;
bool scanRequestPendingAck = false;
uint32_t scanRequestAtMs = 0;
uint8_t scanRequestStartGen = 0;

// Completed scan snapshot served to J9 and the console, plus staging slots so
// a multi-frame J3 scan burst commits atomically.
static_assert(WIFI_SCAN_MAX <= 8, "scan bitmask requires at most 8 slots");
WifiScanItemPayload scanItems[WIFI_SCAN_MAX]{};
uint8_t scanGen = 0;
uint8_t scanCount = 0;

WifiScanItemPayload rxScanItems[WIFI_SCAN_MAX]{};
uint8_t rxScanGen = 0;
uint8_t rxScanCount = 0;
uint8_t rxScanMask = 0;

bool consoleScanPending = false;
uint32_t consoleScanAtMs = 0;
uint8_t consoleScanStartGen = 0;

uint8_t fullScanMask(uint8_t count) {
    if (count == 0) return 0;
    if (count >= 8) return 0xFFu;
    return static_cast<uint8_t>((1u << count) - 1u);
}

void formatIpv4(uint32_t ipNetOrder, char *out, size_t outSize) {
    if (!out || outSize == 0) return;
    if (ipNetOrder == 0) {
        out[0] = '\0';
        return;
    }
    snprintf(out, outSize, "%u.%u.%u.%u",
             static_cast<unsigned>(ipNetOrder & 0xFFu),
             static_cast<unsigned>((ipNetOrder >> 8) & 0xFFu),
             static_cast<unsigned>((ipNetOrder >> 16) & 0xFFu),
             static_cast<unsigned>((ipNetOrder >> 24) & 0xFFu));
}

const char *stateName(uint8_t state, uint8_t flags) {
    switch (state) {
        case WIFI_STATE_OFF:        return "off";
        case WIFI_STATE_CONNECTING: return (flags & WIFI_ST_F_RECONNECT) ? "reconnecting" : "connecting";
        case WIFI_STATE_CONNECTED:  return "connected";
        case WIFI_STATE_FAILED:     return "failed";
        case WIFI_STATE_SUSPENDED:  return "paused (image relay)";
        default:                    return "unknown";
    }
}

const char *authName(uint8_t auth) {
    switch (auth) {
        case WIFI_SEC_OPEN:       return "open";
        case WIFI_SEC_PSK:        return "WPA";
        case WIFI_SEC_ENTERPRISE: return "802.1X";
        default:                   return "?";
    }
}

bool flushNvs() {
    if (!storeOpen) {
        storeOpen = prefs.begin(kNamespace, false);
        if (!storeOpen) return false;
    }

    const wifi_policy::Credentials &saved = coord.saved();
    if (!saved.configured) {
        bool ok = prefs.putBool("cfg", false) == 1;
        if (prefs.isKey("ssid")) ok = ok && prefs.remove("ssid");
        if (prefs.isKey("pass")) ok = ok && prefs.remove("pass");
        return ok;
    }

    const size_t ssidLen = strlen(saved.ssid);
    const size_t passLen = strlen(saved.pass);
    bool ok = ssidLen > 0 && prefs.putString("ssid", saved.ssid) == ssidLen;
    if (passLen > 0) {
        ok = ok && (prefs.putString("pass", saved.pass) == passLen);
    } else if (prefs.isKey("pass")) {
        // Preferences::putString returns strlen(value) == 0 for empty strings,
        // so removing the key both verifies success and clears any prior PSK.
        ok = ok && prefs.remove("pass");
    }
    ok = ok && (prefs.putBool("cfg", true) == 1);
    return ok;
}

bool pushAutoConnectSaved() {
    const wifi_policy::Credentials &saved = coord.saved();
    if (!saved.configured) return false;

    WifiConnectPayload req{};
    req.token = 0;
    req.flags = WIFI_CONN_F_AUTO;
    wifi_policy::copyBounded(req.ssid, sizeof(req.ssid), saved.ssid);
    wifi_policy::copyBounded(req.pass, sizeof(req.pass), saved.pass);

    if (!faucetLinkSendWifiConnect(req)) return false;

    coord.beginConnect(0, WIFI_CONN_F_AUTO, req.ssid, req.pass);
    attemptStartedMs = millis();
    const bool alreadyConnectedToSaved =
        haveRadioStatus &&
        lastRadioStatus.state == WIFI_STATE_CONNECTED &&
        strcmp(lastRadioStatus.ssid, saved.ssid) == 0;
    if (!alreadyConnectedToSaved) {
        lastRadioStatus.state = WIFI_STATE_CONNECTING;
        lastRadioStatus.err = WIFI_ERR_NONE;
        lastRadioStatus.flags |= WIFI_ST_F_RECONNECT;
        lastRadioStatus.ip = 0;
        lastRadioStatus.rssi = 0;
        lastRadioStatus.channel = 0;
        lastRadioStatus.attemptToken = 0;
        wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), req.ssid);
    }
    return true;
}

void printScanResults() {
    if (scanCount == 0) {
        Serial.println("\n[wifi] scan found no 2.4 GHz networks");
        return;
    }
    Serial.printf("\n[wifi] scan found %u network%s:\n",
                  static_cast<unsigned>(scanCount), scanCount == 1 ? "" : "s");
    for (uint8_t i = 0; i < scanCount && i < WIFI_SCAN_MAX; ++i) {
        const WifiScanItemPayload &it = scanItems[i];
        const char *sig = wifi_policy::signalWord(it.rssi);
        Serial.printf("  %u. %-32s %4d dBm %-6s ch%-2u %s\n",
                      static_cast<unsigned>(i + 1),
                      it.ssid,
                      static_cast<int>(it.rssi),
                      sig[0] ? sig : "",
                      static_cast<unsigned>(it.channel),
                      authName(it.auth));
    }
}

void maybePrintConsoleScan() {
    if (!consoleScanPending || !haveRadioStatus) return;
    if ((lastRadioStatus.flags & WIFI_ST_F_SCANNING) != 0) return;
    if (lastRadioStatus.err == WIFI_ERR_BUSY && lastRadioStatus.scanGen == consoleScanStartGen) {
        consoleScanPending = false;
        Serial.println("\n[wifi] scan refused — radio busy");
        return;
    }
    if (lastRadioStatus.scanGen == consoleScanStartGen) return;
    if (lastRadioStatus.scanCount > 0 && scanGen != lastRadioStatus.scanGen) return;

    consoleScanPending = false;
    printScanResults();
}

}  // namespace

void wifiStoreBegin() {
    storeOpen = prefs.begin(kNamespace, false);
    storageError = !storeOpen;
    if (storeOpen) {
        if (prefs.isKey("cfg") && prefs.getBool("cfg", false)) {
            const String ssid = prefs.isKey("ssid") ? prefs.getString("ssid", "") : String("");
            const String pass = prefs.isKey("pass") ? prefs.getString("pass", "") : String("");
            coord.loadSaved(ssid.c_str(), pass.c_str());
        } else {
            coord.loadSaved("", "");
        }
    } else {
        coord.loadSaved("", "");
    }

    persistDueMs = 0;
    radioOnline = false;
    syncedGen = 0;
    syncStatusPending = false;
    syncConnectPending = false;
    pendingForget = false;
    lastRadioStatus = WifiStatusPayload{};
    haveRadioStatus = false;
    lastRadioStatusMs = 0;
    lastRadioStatusGen = 0;
    scanGen = 0;
    scanCount = 0;
    rxScanGen = 0;
    rxScanCount = 0;
    rxScanMask = 0;
    scanRequestPendingAck = false;
    consoleScanPending = false;

    if (storageError) {
        Serial.println("\n[wifi] NVS unavailable — credentials will not persist");
    } else if (coord.saved().configured) {
        Serial.printf("\n[wifi] saved network '%s'\n", coord.saved().ssid);
    }
}

void wifiStoreService(bool mayWriteFlash) {
    const uint32_t now = millis();

    if (coord.dirty() && mayWriteFlash && static_cast<int32_t>(now - persistDueMs) >= 0) {
        const bool ok = flushNvs();
        if (ok) {
            coord.markPersisted();
            storageError = false;
            persistDueMs = now + kPersistDelayMs;
            Serial.printf("\n[wifi] %s\n",
                          coord.saved().configured ? "credentials persisted" : "credentials cleared");
        } else {
            storageError = true;
            persistDueMs = now + kPersistRetryMs;
            Serial.println("\n[wifi] NVS write failed — retrying in 5 s");
        }
    }

    const bool connected = faucetLinkConnected();
    const uint32_t gen = faucetLinkConnectionGeneration();

    if (!connected) {
        if (radioOnline) {
            radioOnline = false;
            haveRadioStatus = false;
            lastRadioStatus = WifiStatusPayload{};
            syncStatusPending = false;
            syncConnectPending = false;
            pendingForget = false;
            scanRequestPendingAck = false;
            if (coord.attemptActive()) {
                // Cancel in-flight attempt without touching saved credentials.
                coord.forget(WIFI_FORGET_CANCEL_ONLY);
            }
            if (consoleScanPending) {
                consoleScanPending = false;
                Serial.println("\n[wifi] scan aborted — faucet radio offline");
            }
        }
    } else {
        if (!radioOnline || gen != syncedGen) {
            radioOnline = true;
            syncedGen = gen;
            if (lastRadioStatusGen != gen) {
                haveRadioStatus = false;
                lastRadioStatus = WifiStatusPayload{};
            }
            scanRequestPendingAck = false;
            pendingForget = false;
            syncStatusPending = true;
            syncConnectPending = coord.saved().configured;
        }

        if (syncStatusPending && faucetLinkSendWifiStatusReq()) {
            syncStatusPending = false;
        }
        if (pendingForget) {
            if (faucetLinkSendWifiForget(WIFI_FORGET_ALL)) {
                pendingForget = false;
            }
        } else if (syncConnectPending) {
            if (!coord.saved().configured) {
                syncConnectPending = false;
            } else if (pushAutoConnectSaved()) {
                syncConnectPending = false;
            }
        }
    }

    if (consoleScanPending &&
        static_cast<uint32_t>(now - consoleScanAtMs) >= kConsoleScanTimeoutMs) {
        consoleScanPending = false;
        Serial.println("\n[wifi] scan timed out");
    }
}

void wifiStoreFillStatus(WifiStatusPayload &out) {
    out = lastRadioStatus;
    out.reserved = 0;
    out.ssid[WIFI_SSID_MAX] = '\0';
    out.flags &= static_cast<uint8_t>(~(WIFI_ST_F_RADIO_UP | WIFI_ST_F_CONFIGURED | WIFI_ST_F_STORAGE_ERR));

    const bool up = faucetLinkConnected();
    if (up) out.flags |= WIFI_ST_F_RADIO_UP;
    if (coord.saved().configured) out.flags |= WIFI_ST_F_CONFIGURED;
    if (storageError) out.flags |= WIFI_ST_F_STORAGE_ERR;

    if (!up) {
        const bool keepOfflineFailure =
            lastRadioStatus.state == WIFI_STATE_FAILED &&
            lastRadioStatus.err == WIFI_ERR_NO_RADIO &&
            lastRadioStatus.attemptToken != 0;
        out.state = keepOfflineFailure ? WIFI_STATE_FAILED : WIFI_STATE_OFF;
        out.err = WIFI_ERR_NO_RADIO;
        out.flags &= static_cast<uint8_t>(~(WIFI_ST_F_SCANNING | WIFI_ST_F_RECONNECT));
        out.ip = 0;
        out.rssi = 0;
        out.channel = 0;
        if (!keepOfflineFailure) {
            out.attemptToken = 0;
            if (coord.saved().configured) {
                wifi_policy::copyBounded(out.ssid, sizeof(out.ssid), coord.saved().ssid);
            } else {
                out.ssid[0] = '\0';
            }
        }
    } else {
        if (out.ssid[0] == '\0' && coord.saved().configured) {
            wifi_policy::copyBounded(out.ssid, sizeof(out.ssid), coord.saved().ssid);
        }
        // Hold SCANNING briefly if status announced a new non-empty scanGen whose
        // item frames are still streaming in over J3.
        if (haveRadioStatus &&
            (out.flags & WIFI_ST_F_SCANNING) == 0 &&
            lastRadioStatus.scanCount > 0 &&
            lastRadioStatus.scanGen != scanGen &&
            static_cast<uint32_t>(millis() - lastRadioStatusMs) < kScanItemsGraceMs) {
            out.flags |= WIFI_ST_F_SCANNING;
        }
    }

    out.scanGen = scanGen;
    out.scanCount = scanCount;
}

bool wifiStoreRequestScan() {
    if (!faucetLinkConnected()) return false;
    if (!faucetLinkSendWifiScan()) return false;
    lastRadioStatus.flags |= WIFI_ST_F_SCANNING;
    scanStartedMs = millis();
    scanRequestPendingAck = true;
    scanRequestAtMs = scanStartedMs;
    scanRequestStartGen = haveRadioStatus ? lastRadioStatus.scanGen : scanGen;
    return true;
}

bool wifiStoreGetScanItem(uint8_t index, WifiScanItemPayload &out) {
    if (index < scanCount && index < WIFI_SCAN_MAX) {
        out = scanItems[index];
        out.scanGen = scanGen;
        out.index = index;
        out.count = scanCount;
        out.ssid[WIFI_SSID_MAX] = '\0';
        return true;
    }
    out = WifiScanItemPayload{};
    out.scanGen = scanGen;
    out.index = index;
    out.count = scanCount;
    return false;
}

bool wifiStoreConnect(const WifiConnectPayload &req) {
    WifiConnectPayload clean = req;
    clean.ssid[WIFI_SSID_MAX] = '\0';
    clean.pass[WIFI_PASS_MAX] = '\0';

    if (!wifi_policy::validSsid(clean.ssid) || !wifi_policy::validPassword(clean.pass)) {
        return false;
    }

    if (!faucetLinkConnected()) {
        lastRadioStatus.state = WIFI_STATE_FAILED;
        lastRadioStatus.err = WIFI_ERR_NO_RADIO;
        lastRadioStatus.flags &= static_cast<uint8_t>(~(WIFI_ST_F_SCANNING | WIFI_ST_F_RECONNECT));
        lastRadioStatus.ip = 0;
        lastRadioStatus.rssi = 0;
        lastRadioStatus.channel = 0;
        lastRadioStatus.attemptToken = clean.token;
        wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), clean.ssid);
        return false;
    }

    if (!faucetLinkSendWifiConnect(clean)) {
        lastRadioStatus.state = WIFI_STATE_FAILED;
        lastRadioStatus.err = WIFI_ERR_BUSY;
        lastRadioStatus.attemptToken = clean.token;
        wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), clean.ssid);
        return false;
    }

    coord.beginConnect(clean.token, clean.flags, clean.ssid, clean.pass);
    attemptStartedMs = millis();
    syncConnectPending = false;
    pendingForget = false;

    lastRadioStatus.state = WIFI_STATE_CONNECTING;
    lastRadioStatus.err = WIFI_ERR_NONE;
    if (clean.flags & WIFI_CONN_F_AUTO) {
        lastRadioStatus.flags |= WIFI_ST_F_RECONNECT;
    } else {
        lastRadioStatus.flags &= static_cast<uint8_t>(~WIFI_ST_F_RECONNECT);
    }
    lastRadioStatus.ip = 0;
    lastRadioStatus.rssi = 0;
    lastRadioStatus.channel = 0;
    lastRadioStatus.attemptToken = clean.token;
    wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), clean.ssid);
    return true;
}

void wifiStoreForget(uint8_t mode) {
    const wifi_policy::ForgetAction action = coord.forget(mode);
    if (coord.dirty()) {
        persistDueMs = millis() + kPersistDelayMs;
    }
    syncConnectPending = false;
    pendingForget = false;

    if (action == wifi_policy::ForgetAction::RestoreSaved) {
        if (faucetLinkConnected()) {
            if (!pushAutoConnectSaved()) {
                syncConnectPending = true;
                lastRadioStatus.state = WIFI_STATE_CONNECTING;
                lastRadioStatus.err = WIFI_ERR_NONE;
                lastRadioStatus.flags |= WIFI_ST_F_RECONNECT;
                lastRadioStatus.ip = 0;
                lastRadioStatus.rssi = 0;
                lastRadioStatus.channel = 0;
                lastRadioStatus.attemptToken = 0;
                wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), coord.saved().ssid);
            }
        } else {
            lastRadioStatus.state = WIFI_STATE_OFF;
            lastRadioStatus.err = WIFI_ERR_NO_RADIO;
            lastRadioStatus.flags &= static_cast<uint8_t>(~(WIFI_ST_F_SCANNING | WIFI_ST_F_RECONNECT));
            lastRadioStatus.ip = 0;
            lastRadioStatus.rssi = 0;
            lastRadioStatus.channel = 0;
            lastRadioStatus.attemptToken = 0;
            wifi_policy::copyBounded(lastRadioStatus.ssid, sizeof(lastRadioStatus.ssid), coord.saved().ssid);
        }
        return;
    }

    scanRequestPendingAck = false;
    consoleScanPending = false;
    if (faucetLinkConnected()) {
        if (!faucetLinkSendWifiForget(WIFI_FORGET_ALL)) {
            pendingForget = true;
        }
    }
    lastRadioStatus.state = WIFI_STATE_OFF;
    lastRadioStatus.err = WIFI_ERR_NONE;
    lastRadioStatus.flags &= static_cast<uint8_t>(~(WIFI_ST_F_SCANNING | WIFI_ST_F_RECONNECT));
    lastRadioStatus.ip = 0;
    lastRadioStatus.rssi = 0;
    lastRadioStatus.channel = 0;
    lastRadioStatus.attemptToken = 0;
    lastRadioStatus.ssid[0] = '\0';
}

bool wifiStoreFlushNow() {
    const bool ok = flushNvs();
    if (ok) {
        coord.markPersisted();
        storageError = false;
    } else {
        storageError = true;
    }
    return ok;
}

bool wifiStoreUserBusy() {
    if (!faucetLinkConnected()) return false;
    const uint32_t now = millis();
    if (coord.attemptUserInitiated() &&
        static_cast<uint32_t>(now - attemptStartedMs) < kUserConnectBusyMaxMs) {
        return true;
    }
    if ((lastRadioStatus.flags & WIFI_ST_F_SCANNING) != 0 &&
        static_cast<uint32_t>(now - scanStartedMs) < kScanBusyMaxMs) {
        return true;
    }
    return false;
}

void wifiStoreOnRadioStatus(const WifiStatusPayload &st) {
    const uint32_t now = millis();
    const bool wasScanning = (lastRadioStatus.flags & WIFI_ST_F_SCANNING) != 0;

    WifiStatusPayload clean = st;
    clean.ssid[WIFI_SSID_MAX] = '\0';

    char attemptedSsid[WIFI_SSID_MAX + 1] = {};
    if (coord.attemptActive()) {
        wifi_policy::copyBounded(attemptedSsid, sizeof(attemptedSsid), coord.attemptSsid());
    }

    const bool staleBeforeConnect =
        coord.attemptActive() &&
        clean.attemptToken != coord.attemptToken() &&
        static_cast<uint32_t>(now - attemptStartedMs) < kOptimisticGraceMs;

    if (staleBeforeConnect) {
        // Keep optimistic CONNECTING state while a pre-request J3 status frame drains,
        // while still accepting fresh scan flags/metadata from the radio.
        lastRadioStatus.scanGen = clean.scanGen;
        lastRadioStatus.scanCount = clean.scanCount;
        if (clean.flags & WIFI_ST_F_SCANNING) {
            lastRadioStatus.flags |= WIFI_ST_F_SCANNING;
        } else if (!scanRequestPendingAck) {
            lastRadioStatus.flags &= static_cast<uint8_t>(~WIFI_ST_F_SCANNING);
        }
    } else {
        lastRadioStatus = clean;
    }

    if (scanRequestPendingAck) {
        if ((clean.flags & WIFI_ST_F_SCANNING) != 0 ||
            clean.scanGen != scanRequestStartGen ||
            clean.err == WIFI_ERR_BUSY ||
            static_cast<uint32_t>(now - scanRequestAtMs) >= kOptimisticGraceMs) {
            scanRequestPendingAck = false;
        } else {
            lastRadioStatus.flags |= WIFI_ST_F_SCANNING;
        }
    }

    if (!wasScanning && (lastRadioStatus.flags & WIFI_ST_F_SCANNING) != 0) {
        scanStartedMs = now;
    }

    haveRadioStatus = true;
    lastRadioStatusMs = now;
    lastRadioStatusGen = faucetLinkConnectionGeneration();

    // A scan that finds zero networks sends no scan items; commit empty cache here.
    if (clean.scanCount == 0 &&
        (clean.flags & WIFI_ST_F_SCANNING) == 0 &&
        clean.scanGen != scanGen) {
        scanGen = clean.scanGen;
        scanCount = 0;
        rxScanGen = clean.scanGen;
        rxScanCount = 0;
        rxScanMask = 0;
    }

    const wifi_policy::RadioOutcome outcome = coord.onRadioStatus(clean);
    if (outcome == wifi_policy::RadioOutcome::UserConnected) {
        if (coord.dirty()) {
            persistDueMs = now + kPersistDelayMs;
        }
        soundPlay(SND_ACK);
        const char *name = clean.ssid[0] ? clean.ssid : coord.saved().ssid;
        Serial.printf("\n[wifi] connected to '%s' (%u.%u.%u.%u, %d dBm)\n",
                      name,
                      static_cast<unsigned>(clean.ip & 0xFFu),
                      static_cast<unsigned>((clean.ip >> 8) & 0xFFu),
                      static_cast<unsigned>((clean.ip >> 16) & 0xFFu),
                      static_cast<unsigned>((clean.ip >> 24) & 0xFFu),
                      static_cast<int>(clean.rssi));
    } else if (outcome == wifi_policy::RadioOutcome::UserFailed) {
        soundPlay(SND_REFUSE);
        const char *name = clean.ssid[0] ? clean.ssid : attemptedSsid;
        const char *reason = wifi_policy::errorText(clean.err);
        Serial.printf("\n[wifi] failed to join '%s' — %s\n",
                      name, (reason && reason[0]) ? reason : "Could not connect");
    }

    maybePrintConsoleScan();
}

void wifiStoreOnScanItem(const WifiScanItemPayload &item) {
    const uint8_t clampedCount = item.count > WIFI_SCAN_MAX ? WIFI_SCAN_MAX : item.count;
    if (clampedCount == 0) {
        scanGen = item.scanGen;
        scanCount = 0;
        rxScanGen = item.scanGen;
        rxScanCount = 0;
        rxScanMask = 0;
        maybePrintConsoleScan();
        return;
    }
    if (item.index >= clampedCount) return;

    if (item.scanGen != rxScanGen || clampedCount != rxScanCount) {
        rxScanGen = item.scanGen;
        rxScanCount = clampedCount;
        rxScanMask = 0;
        memset(rxScanItems, 0, sizeof(rxScanItems));
    }

    rxScanItems[item.index] = item;
    rxScanItems[item.index].count = clampedCount;
    rxScanItems[item.index].ssid[WIFI_SSID_MAX] = '\0';
    rxScanMask |= static_cast<uint8_t>(1u << item.index);

    const uint8_t targetMask = fullScanMask(rxScanCount);
    if ((rxScanMask & targetMask) == targetMask) {
        memcpy(scanItems, rxScanItems, sizeof(scanItems));
        scanGen = rxScanGen;
        scanCount = rxScanCount;
        maybePrintConsoleScan();
    }
}

void wifiStorePrintStatus() {
    WifiStatusPayload st{};
    wifiStoreFillStatus(st);

    Serial.printf("\n[wifi] state    %s", stateName(st.state, st.flags));
    if (st.err != WIFI_ERR_NONE) {
        const char *errStr = wifi_policy::errorText(st.err);
        if (errStr && errStr[0]) Serial.printf(" (%s)", errStr);
    }
    if (st.flags & WIFI_ST_F_SCANNING) Serial.print(", scanning");
    Serial.println();

    Serial.printf("       radio    %s\n",
                  (st.flags & WIFI_ST_F_RADIO_UP) ? "online (faucet on J3)"
                                                  : "offline (faucet not connected on J3)");
    Serial.printf("       saved    %s%s\n",
                  coord.saved().configured ? coord.saved().ssid : "(none)",
                  storageError ? " (NVS error)" : coord.dirty() ? " (save pending)" : "");

    if (st.state == WIFI_STATE_CONNECTED) {
        char ipStr[20] = {};
        formatIpv4(st.ip, ipStr, sizeof(ipStr));
        const char *sig = wifi_policy::signalWord(st.rssi);
        Serial.printf("       network  %s\n", st.ssid);
        Serial.printf("       address  %s\n", ipStr[0] ? ipStr : "(none)");
        Serial.printf("       signal   %d dBm (%s), channel %u\n",
                      static_cast<int>(st.rssi),
                      sig[0] ? sig : "?",
                      static_cast<unsigned>(st.channel));
    } else if (st.ssid[0] != '\0' &&
               (!coord.saved().configured || strcmp(st.ssid, coord.saved().ssid) != 0)) {
        Serial.printf("       target   %s\n", st.ssid);
    }

    Serial.printf("       scan     %u network%s cached (gen %u)\n",
                  static_cast<unsigned>(st.scanCount),
                  st.scanCount == 1 ? "" : "s",
                  static_cast<unsigned>(st.scanGen));
}

void wifiStoreConsoleScan() {
    if (!faucetLinkConnected()) {
        Serial.println("\n[wifi] faucet radio offline — cannot scan");
        return;
    }
    consoleScanStartGen = haveRadioStatus ? lastRadioStatus.scanGen : scanGen;
    if (!wifiStoreRequestScan()) {
        Serial.println("\n[wifi] J3 would not take scan request");
        return;
    }
    consoleScanPending = true;
    consoleScanAtMs = millis();
    Serial.println("\n[wifi] scanning 2.4 GHz networks...");
}
