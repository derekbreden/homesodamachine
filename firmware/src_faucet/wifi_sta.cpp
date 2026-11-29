#include "wifi_sta.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_idf_version.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdlib.h>
#include <string.h>

#include "base_link.h"
#include "ble_link.h"
#include "cloud_link.h"
#include "lan_link.h"
#include "wifi_policy.h"

namespace {

constexpr uint32_t kWorkerStackBytes    = 12288;
constexpr UBaseType_t kWorkerPriority   = 3;
constexpr BaseType_t kWorkerCore        = 0;

constexpr uint32_t kScanMaxPerChanMs    = 150;
constexpr uint32_t kScanTimeoutMs       = 10000;
constexpr uint32_t kConnectTimeoutMs    = 15000;
constexpr uint32_t kFastAuthFailMs      = 6000;
constexpr uint32_t kPollSliceMs         = 50;
constexpr uint32_t kMonitorIntervalMs   = 2000;
constexpr uint32_t kRssiPeriodicMs      = 15000;
constexpr int8_t   kRssiReportDeltaDbm  = 6;

struct TargetCreds {
  bool configured = false;
  bool autoMode = false;
  uint32_t token = 0;
  char ssid[WIFI_SSID_MAX + 1] = {};
  char pass[WIFI_PASS_MAX + 1] = {};
};

struct StaState {
  // Public status snapshot
  uint8_t state = WIFI_STATE_OFF;
  uint8_t err = WIFI_ERR_NONE;
  bool scanning = false;
  bool reconnecting = false;
  int8_t rssi = 0;
  uint8_t channel = 0;
  uint32_t ip = 0;
  uint32_t attemptToken = 0;
  char activeSsid[WIFI_SSID_MAX + 1] = {};

  // Completed scan table
  uint8_t scanGen = 0;
  uint8_t scanCount = 0;
  wifi_policy::ScanNetwork scanList[WIFI_SCAN_MAX] = {};

  // Command / coordination state
  TargetCreds target{};
  uint32_t cmdSeq = 0;
  bool scanRequested = false;
  bool connectPending = false;
  bool forgetPending = false;
  bool suspended = false;
  bool suspendedReady = true;
  bool resumeAfterSuspend = false;
  bool resumeAutoReconnect = false;

  // Reconnect backoff state (owned by Core-0 worker except reset on new cmd)
  uint8_t backoffAttempt = 0;
  bool reconnectScheduled = false;
  uint32_t nextReconnectAtMs = 0;

  // Connected-link monitor timestamps
  uint32_t lastMonitorMs = 0;
  uint32_t lastRssiReportMs = 0;

  // Wi-Fi event tracking (written by Arduino network event task)
  bool attemptTracking = false;
  bool associatedThisAttempt = false;
  bool gotIpThisAttempt = false;
  uint8_t lastDisconnectReason = 0;
  uint32_t disconnectEventCount = 0;

  // J3 publication tracking (drained on Core 1 in wifiStaService)
  uint32_t statusSeq = 0;
  bool statusDirty = false;
  bool scanItemsDirty = false;
  uint8_t scanPublishGen = 0;
  uint8_t scanPublishIndex = 0;
};

portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
StaState s{};
TaskHandle_t workerHandle = nullptr;
bool workerStarting = false;
bool eventsRegistered = false;

// Last Wi-Fi reachability hint pushed to connected BLE peers (Core 1 only).
bool lastHintUp = false;
uint32_t lastHintIp = 0;

void markStatusDirtyLocked() {
  ++s.statusSeq;
  s.statusDirty = true;
}

void fillStatusLocked(WifiStatusPayload &out) {
  memset(&out, 0, sizeof(out));
  out.state = s.state;
  out.err = s.err;
  uint8_t flags = WIFI_ST_F_RADIO_UP;
  if (s.scanning) flags |= WIFI_ST_F_SCANNING;
  if (s.reconnecting) flags |= WIFI_ST_F_RECONNECT;
  out.flags = flags;
  if (s.state == WIFI_STATE_CONNECTED) {
    out.rssi = s.rssi;
    out.channel = s.channel;
    out.ip = s.ip;
  }
  out.scanGen = s.scanGen;
  out.scanCount = s.scanCount;
  out.attemptToken = s.attemptToken;
  wifi_policy::copyBounded(out.ssid, sizeof(out.ssid), s.activeSsid);
}

void wakeWorker() {
  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&stateMux);
  h = workerHandle;
  portEXIT_CRITICAL(&stateMux);
  if (h) xTaskNotifyGive(h);
}

uint8_t mapAuthMode(wifi_auth_mode_t mode) {
  switch (mode) {
    case WIFI_AUTH_OPEN:
      return WIFI_SEC_OPEN;
    case WIFI_AUTH_WPA2_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENT_192:
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 1, 0)
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA_ENTERPRISE:
#endif
      return WIFI_SEC_ENTERPRISE;
    default:
      return WIFI_SEC_PSK;
  }
}

void powerOffRadio() {
  cloudLinkStopSync();
  lanLinkStopSync();
  if (WiFi.getMode() != WIFI_OFF) {
    esp_wifi_scan_stop();
    WiFi.scanDelete();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}

void onWifiEvent(arduino_event_t *ev) {
  if (!ev) return;

  bool shouldWake = false;
  portENTER_CRITICAL(&stateMux);
  if (!s.suspended) {
    switch (ev->event_id) {
      case ARDUINO_EVENT_WIFI_STA_CONNECTED:
        if (s.attemptTracking) {
          s.associatedThisAttempt = true;
        }
        break;
      case ARDUINO_EVENT_WIFI_STA_GOT_IP:
        if (s.attemptTracking) {
          s.gotIpThisAttempt = true;
          shouldWake = true;
        }
        break;
      case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
        const uint8_t reason = ev->event_info.wifi_sta_disconnected.reason;
        if (s.attemptTracking && reason != WIFI_REASON_ASSOC_LEAVE) {
          s.lastDisconnectReason = reason;
          ++s.disconnectEventCount;
          shouldWake = true;
        } else if (s.state == WIFI_STATE_CONNECTED) {
          s.lastDisconnectReason = reason;
          shouldWake = true;
        }
        break;
      }
      case ARDUINO_EVENT_WIFI_STA_LOST_IP:
        if (s.state == WIFI_STATE_CONNECTED) {
          shouldWake = true;
        }
        break;
      default:
        break;
    }
  }
  portEXIT_CRITICAL(&stateMux);

  if (shouldWake) wakeWorker();
}

void runScan() {
  uint32_t startSeq = 0;
  char connectedSsid[WIFI_SSID_MAX + 1] = {};

  portENTER_CRITICAL(&stateMux);
  startSeq = s.cmdSeq;
  s.scanning = true;
  if (s.state == WIFI_STATE_CONNECTED) {
    wifi_policy::copyBounded(connectedSsid, sizeof(connectedSsid), s.activeSsid);
  }
  portEXIT_CRITICAL(&stateMux);

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  if (WiFi.getMode() != WIFI_STA) {
    WiFi.mode(WIFI_STA);
  }
  WiFi.setSleep(WIFI_PS_MIN_MODEM);
  WiFi.scanDelete();

  int16_t startRc = WiFi.scanNetworks(true, false, false, kScanMaxPerChanMs);
  if (startRc == WIFI_SCAN_FAILED) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(150));
    bool aborted = false;
    portENTER_CRITICAL(&stateMux);
    aborted = s.suspended || s.forgetPending || s.connectPending || (s.cmdSeq != startSeq);
    portEXIT_CRITICAL(&stateMux);
    if (!aborted) {
      WiFi.scanDelete();
      startRc = WiFi.scanNetworks(true, false, false, kScanMaxPerChanMs);
    }
  }

  int16_t found = startRc;
  if (startRc == WIFI_SCAN_RUNNING) {
    const uint32_t t0 = millis();
    while (millis() - t0 < kScanTimeoutMs) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kPollSliceMs));

      bool aborted = false;
      portENTER_CRITICAL(&stateMux);
      aborted = s.suspended || s.forgetPending || s.connectPending || (s.cmdSeq != startSeq);
      portEXIT_CRITICAL(&stateMux);
      if (aborted) {
        esp_wifi_scan_stop();
        WiFi.scanDelete();
        portENTER_CRITICAL(&stateMux);
        s.scanning = false;
        s.scanRequested = false;
        markStatusDirtyLocked();
        portEXIT_CRITICAL(&stateMux);
        return;
      }

      found = WiFi.scanComplete();
      if (found != WIFI_SCAN_RUNNING) break;
    }
    if (found == WIFI_SCAN_RUNNING) {
      esp_wifi_scan_stop();
      found = WIFI_SCAN_FAILED;
    }
  }

  wifi_policy::ScanNetwork merged[WIFI_SCAN_MAX];
  uint8_t mergedCount = 0;

  if (found >= 0) {
    const int16_t limit = found > 255 ? 255 : found;
    for (int16_t i = 0; i < limit; ++i) {
      wifi_policy::ScanNetwork cand{};
      const String rawSsid = WiFi.SSID(static_cast<uint8_t>(i));
      wifi_policy::copyBounded(cand.ssid, sizeof(cand.ssid), rawSsid.c_str());
      int32_t rssi32 = WiFi.RSSI(static_cast<uint8_t>(i));
      if (rssi32 < -127) rssi32 = -127;
      if (rssi32 > 127) rssi32 = 127;
      cand.rssi = static_cast<int8_t>(rssi32);
      int32_t ch32 = WiFi.channel(static_cast<uint8_t>(i));
      if (ch32 < 0) ch32 = 0;
      if (ch32 > 255) ch32 = 255;
      cand.channel = static_cast<uint8_t>(ch32);
      cand.auth = mapAuthMode(WiFi.encryptionType(static_cast<uint8_t>(i)));
      wifi_policy::mergeScanCandidate(merged, mergedCount, WIFI_SCAN_MAX, cand, connectedSsid);
    }
  }
  WiFi.scanDelete();

  bool shouldPowerOff = false;
  portENTER_CRITICAL(&stateMux);
  if (found >= 0) {
    for (uint8_t i = 0; i < mergedCount; ++i) {
      s.scanList[i] = merged[i];
    }
    s.scanCount = mergedCount;
    s.scanGen = (s.scanGen == 0 || s.scanGen == 255) ? 1 : static_cast<uint8_t>(s.scanGen + 1);
    s.scanPublishGen = s.scanGen;
    s.scanPublishIndex = 0;
    s.scanItemsDirty = true;
  }
  s.scanning = false;
  s.scanRequested = false;
  markStatusDirtyLocked();

  const bool keepRadioOn =
      (s.state == WIFI_STATE_CONNECTED) || s.connectPending || s.suspended;
  shouldPowerOff = !keepRadioOn;
  portEXIT_CRITICAL(&stateMux);

  if (shouldPowerOff) {
    powerOffRadio();
  }
}

void runConnect() {
  uint32_t startSeq = 0;
  TargetCreds creds{};

  portENTER_CRITICAL(&stateMux);
  if (!s.target.configured || s.suspended || s.forgetPending) {
    s.connectPending = false;
    portEXIT_CRITICAL(&stateMux);
    return;
  }
  startSeq = s.cmdSeq;
  creds = s.target;
  s.connectPending = false;
  s.reconnectScheduled = false;
  s.state = WIFI_STATE_CONNECTING;
  s.err = WIFI_ERR_NONE;
  s.ip = 0;
  s.rssi = 0;
  s.channel = 0;
  s.attemptToken = creds.token;
  wifi_policy::copyBounded(s.activeSsid, sizeof(s.activeSsid), creds.ssid);
  s.attemptTracking = false;
  s.associatedThisAttempt = false;
  s.gotIpThisAttempt = false;
  s.lastDisconnectReason = 0;
  s.disconnectEventCount = 0;
  markStatusDirtyLocked();
  portEXIT_CRITICAL(&stateMux);

  cloudLinkStopSync();
  lanLinkStopSync();

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(WIFI_PS_MIN_MODEM);
  WiFi.setMinSecurity(creds.pass[0] != '\0' ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN);

  if (WiFi.status() == WL_CONNECTED || WiFi.status() == WL_IDLE_STATUS) {
    WiFi.disconnect(false, false);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
  }

  bool aborted = false;
  portENTER_CRITICAL(&stateMux);
  aborted = s.suspended || s.forgetPending || (s.cmdSeq != startSeq);
  if (!aborted) {
    s.associatedThisAttempt = false;
    s.gotIpThisAttempt = false;
    s.lastDisconnectReason = 0;
    s.disconnectEventCount = 0;
    s.attemptTracking = true;
  }
  portEXIT_CRITICAL(&stateMux);
  if (aborted) return;

  WiFi.begin(creds.ssid, creds.pass[0] != '\0' ? creds.pass : nullptr);

  const uint32_t t0 = millis();
  uint32_t prevDiscCount = 0;
  bool connectedOk = false;

  while (millis() - t0 < kConnectTimeoutMs) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kPollSliceMs));

    uint8_t reason = 0;
    uint32_t discCount = 0;
    bool gotIp = false;
    portENTER_CRITICAL(&stateMux);
    aborted = s.suspended || s.forgetPending || (s.cmdSeq != startSeq);
    reason = s.lastDisconnectReason;
    discCount = s.disconnectEventCount;
    gotIp = s.gotIpThisAttempt;
    portEXIT_CRITICAL(&stateMux);

    if (aborted) {
      portENTER_CRITICAL(&stateMux);
      s.attemptTracking = false;
      portEXIT_CRITICAL(&stateMux);
      return;
    }

    const wl_status_t st = WiFi.status();
    const uint32_t ip = static_cast<uint32_t>(WiFi.localIP());
    if ((st == WL_CONNECTED || gotIp) && ip != 0) {
      connectedOk = true;
      break;
    }

    if (discCount > prevDiscCount) {
      prevDiscCount = discCount;
      const uint32_t elapsed = millis() - t0;
      const uint8_t errCls = wifi_policy::classifyDisconnectReason(reason);

      if (errCls == WIFI_ERR_UNSUPPORTED) {
        break;
      }
      if (errCls == WIFI_ERR_WRONG_PASSWORD || errCls == WIFI_ERR_NOT_FOUND) {
        if (discCount >= 2 || elapsed >= kFastAuthFailMs) {
          break;
        }
        // Allow one retry for transient handshake or beacon misses while keeping
        // wrong-password / missing-SSID feedback well under the 15 s ceiling.
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250));
        portENTER_CRITICAL(&stateMux);
        aborted = s.suspended || s.forgetPending || (s.cmdSeq != startSeq);
        portEXIT_CRITICAL(&stateMux);
        if (aborted) {
          portENTER_CRITICAL(&stateMux);
          s.attemptTracking = false;
          portEXIT_CRITICAL(&stateMux);
          return;
        }
        if (WiFi.status() != WL_CONNECTED && WiFi.status() != WL_IDLE_STATUS) {
          esp_wifi_connect();
        }
      } else {
        if (discCount >= 3 || elapsed >= 8000) {
          break;
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(400));
        portENTER_CRITICAL(&stateMux);
        aborted = s.suspended || s.forgetPending || (s.cmdSeq != startSeq);
        portEXIT_CRITICAL(&stateMux);
        if (aborted) {
          portENTER_CRITICAL(&stateMux);
          s.attemptTracking = false;
          portEXIT_CRITICAL(&stateMux);
          return;
        }
        if (WiFi.status() != WL_CONNECTED && WiFi.status() != WL_IDLE_STATUS) {
          esp_wifi_connect();
        }
      }
    }
  }

  if (connectedOk) {
    const uint32_t ip = static_cast<uint32_t>(WiFi.localIP());
    const int8_t rssi = static_cast<int8_t>(WiFi.RSSI());
    const uint8_t ch = static_cast<uint8_t>(WiFi.channel());
    const uint32_t now = millis();

    bool enteredConnected = false;
    portENTER_CRITICAL(&stateMux);
    s.attemptTracking = false;
    if (!s.suspended && !s.forgetPending && s.cmdSeq == startSeq) {
      s.state = WIFI_STATE_CONNECTED;
      s.err = WIFI_ERR_NONE;
      s.reconnecting = false;
      s.ip = ip;
      s.rssi = rssi;
      s.channel = ch;
      s.backoffAttempt = 0;
      s.reconnectScheduled = false;
      s.lastMonitorMs = now;
      s.lastRssiReportMs = now;
      markStatusDirtyLocked();
      enteredConnected = true;
    }
    portEXIT_CRITICAL(&stateMux);
    if (enteredConnected && ip != 0) {
      lanLinkStart(ip);
      cloudLinkStart(ip);
    }
    return;
  }

  // Attempt failed: classify reason and decide whether to schedule auto-backoff.
  bool scanWaiting = false;
  bool shouldPowerOff = false;
  const bool associatedNow = (WiFi.status() == WL_IDLE_STATUS);

  portENTER_CRITICAL(&stateMux);
  s.attemptTracking = false;
  const uint8_t reason = s.lastDisconnectReason;
  const bool associated = s.associatedThisAttempt || associatedNow;
  if (!s.suspended && !s.forgetPending && s.cmdSeq == startSeq) {
    uint8_t errCode = WIFI_ERR_JOIN_FAILED;
    if (reason != 0) {
      errCode = wifi_policy::classifyDisconnectReason(reason);
    } else if (associated) {
      errCode = WIFI_ERR_NO_IP;
    }

    s.state = WIFI_STATE_FAILED;
    s.err = errCode;
    s.ip = 0;
    s.rssi = 0;
    s.channel = 0;

    if (creds.autoMode) {
      const uint32_t backoffMs = wifi_policy::reconnectBackoffMs(s.backoffAttempt);
      if (s.backoffAttempt < 255) ++s.backoffAttempt;
      s.reconnecting = true;
      s.reconnectScheduled = true;
      s.nextReconnectAtMs = millis() + backoffMs;
    } else {
      // User-initiated attempt stops here; wait for user retry or main board
      // cancel/restore while keeping ssid and attemptToken in status.
      s.reconnecting = false;
      s.reconnectScheduled = false;
      s.target.configured = false;
    }

    scanWaiting = s.scanRequested;
    shouldPowerOff = !scanWaiting;
    markStatusDirtyLocked();
  }
  portEXIT_CRITICAL(&stateMux);

  if (shouldPowerOff) {
    powerOffRadio();
  } else if (scanWaiting) {
    WiFi.disconnect(false, false);
  }
}

void monitorConnected() {
  const wl_status_t st = WiFi.status();
  const uint32_t ip = static_cast<uint32_t>(WiFi.localIP());
  const uint32_t now = millis();

  if (st != WL_CONNECTED || ip == 0) {
    bool dropped = false;
    portENTER_CRITICAL(&stateMux);
    if (s.state == WIFI_STATE_CONNECTED && !s.suspended && !s.forgetPending && !s.connectPending) {
      dropped = true;
      s.target.autoMode = true;
      s.target.token = 0;
      s.attemptToken = 0;
      s.state = WIFI_STATE_CONNECTING;
      s.err = WIFI_ERR_NONE;
      s.reconnecting = true;
      s.ip = 0;
      s.rssi = 0;
      s.channel = 0;
      const uint32_t backoffMs = wifi_policy::reconnectBackoffMs(s.backoffAttempt);
      if (s.backoffAttempt < 255) ++s.backoffAttempt;
      s.reconnectScheduled = true;
      s.nextReconnectAtMs = now + backoffMs;
      markStatusDirtyLocked();
    }
    portEXIT_CRITICAL(&stateMux);

    if (dropped) {
      cloudLinkStopSync();
      lanLinkStopSync();
      powerOffRadio();
    }
    return;
  }

  const int8_t newRssi = static_cast<int8_t>(WiFi.RSSI());
  const uint8_t newCh = static_cast<uint8_t>(WiFi.channel());

  bool ipChanged = false;
  portENTER_CRITICAL(&stateMux);
  if (s.state == WIFI_STATE_CONNECTED) {
    s.lastMonitorMs = now;
    ipChanged = (ip != s.ip && ip != 0);
    const int delta = abs(static_cast<int>(newRssi) - static_cast<int>(s.rssi));
    if (delta >= kRssiReportDeltaDbm || newCh != s.channel || ip != s.ip ||
        (now - s.lastRssiReportMs >= kRssiPeriodicMs)) {
      s.rssi = newRssi;
      s.channel = newCh;
      s.ip = ip;
      s.lastRssiReportMs = now;
      markStatusDirtyLocked();
    }
  }
  portEXIT_CRITICAL(&stateMux);
  if (ipChanged) {
    lanLinkStart(ip);
    cloudLinkStart(ip);
  }
}

void workerTask(void *) {
  for (;;) {
    bool isSuspended = false;
    bool needSuspendCleanup = false;
    bool doForget = false;
    bool doConnect = false;
    bool doScan = false;
    bool isConnected = false;
    bool reconnectScheduled = false;
    uint32_t nextReconnectAtMs = 0;
    uint32_t lastMonitorMs = 0;

    portENTER_CRITICAL(&stateMux);
    isSuspended = s.suspended;
    needSuspendCleanup = s.suspended && !s.suspendedReady;
    if (!isSuspended) {
      if (s.forgetPending) {
        doForget = true;
        s.forgetPending = false;
      } else if (s.connectPending && s.target.configured) {
        doConnect = true;
      } else if (s.scanRequested) {
        doScan = true;
      } else if (s.state == WIFI_STATE_CONNECTED) {
        isConnected = true;
        lastMonitorMs = s.lastMonitorMs;
      } else if (s.target.configured && s.target.autoMode && s.reconnectScheduled) {
        reconnectScheduled = true;
        nextReconnectAtMs = s.nextReconnectAtMs;
      }
    }
    portEXIT_CRITICAL(&stateMux);

    if (isSuspended) {
      if (needSuspendCleanup) {
        cloudLinkStopSync();
        lanLinkStopSync();
        if (WiFi.getMode() != WIFI_OFF) {
          esp_wifi_scan_stop();
          WiFi.scanDelete();
          WiFi.disconnect(false, false);
        }
        portENTER_CRITICAL(&stateMux);
        if (s.suspended) {
          s.state = WIFI_STATE_SUSPENDED;
          s.scanning = false;
          s.scanRequested = false;
          s.reconnecting = false;
          s.ip = 0;
          s.rssi = 0;
          s.channel = 0;
          s.attemptTracking = false;
          s.suspendedReady = true;
          markStatusDirtyLocked();
        }
        portEXIT_CRITICAL(&stateMux);
      }
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
      continue;
    }

    if (doForget) {
      powerOffRadio();
      continue;
    }

    if (doConnect) {
      runConnect();
      continue;
    }

    if (doScan) {
      runScan();
      continue;
    }

    if (isConnected) {
      const uint32_t now = millis();
      const uint32_t elapsed = now - lastMonitorMs;
      if (elapsed >= kMonitorIntervalMs || WiFi.status() != WL_CONNECTED) {
        monitorConnected();
        continue;
      }
      const uint32_t waitMs = kMonitorIntervalMs - elapsed;
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(waitMs));
      continue;
    }

    if (reconnectScheduled) {
      const int32_t remaining = static_cast<int32_t>(nextReconnectAtMs - millis());
      if (remaining <= 0) {
        portENTER_CRITICAL(&stateMux);
        if (s.target.configured && s.target.autoMode && s.reconnectScheduled && !s.suspended) {
          s.reconnectScheduled = false;
          s.connectPending = true;
          s.reconnecting = true;
        }
        portEXIT_CRITICAL(&stateMux);
        continue;
      }
      const uint32_t waitMs = remaining > 1000 ? 1000u : static_cast<uint32_t>(remaining);
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(waitMs));
      continue;
    }

    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
  }
}

bool ensureWorkerStarted() {
  bool shouldCreate = false;
  bool alreadyUp = false;

  portENTER_CRITICAL(&stateMux);
  if (workerHandle != nullptr) {
    alreadyUp = true;
  } else if (!workerStarting) {
    workerStarting = true;
    shouldCreate = true;
  }
  portEXIT_CRITICAL(&stateMux);

  if (alreadyUp) return true;
  if (!shouldCreate) {
    for (uint8_t i = 0; i < 50; ++i) {
      bool done = false;
      bool up = false;
      portENTER_CRITICAL(&stateMux);
      done = !workerStarting;
      up = (workerHandle != nullptr);
      portEXIT_CRITICAL(&stateMux);
      if (done) return up;
      vTaskDelay(1);
    }
    return false;
  }

  TaskHandle_t handle = nullptr;
  const BaseType_t ok = xTaskCreatePinnedToCore(
      workerTask, "wifista", kWorkerStackBytes, nullptr, kWorkerPriority, &handle, kWorkerCore);

  portENTER_CRITICAL(&stateMux);
  if (ok == pdPASS && handle != nullptr) {
    workerHandle = handle;
  }
  workerStarting = false;
  portEXIT_CRITICAL(&stateMux);

  return ok == pdPASS && handle != nullptr;
}

}  // namespace

void wifiStaBegin() {
  // Configure Arduino Wi-Fi flags without initializing or powering on the radio.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);

  if (!eventsRegistered) {
    eventsRegistered = true;
    WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_CONNECTED);
    WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_LOST_IP);
  }
}

void wifiStaRequestScan() {
  bool needWorker = false;
  portENTER_CRITICAL(&stateMux);
  if (s.suspended) {
    s.err = WIFI_ERR_BUSY;
    markStatusDirtyLocked();
  } else {
    if (!s.scanning) {
      s.scanRequested = true;
      s.scanning = true;
    }
    if (s.err == WIFI_ERR_BUSY) {
      s.err = WIFI_ERR_NONE;
    }
    markStatusDirtyLocked();
    needWorker = true;
  }
  portEXIT_CRITICAL(&stateMux);

  if (needWorker) {
    if (ensureWorkerStarted()) {
      wakeWorker();
    } else {
      portENTER_CRITICAL(&stateMux);
      s.scanning = false;
      s.scanRequested = false;
      s.err = WIFI_ERR_JOIN_FAILED;
      markStatusDirtyLocked();
      portEXIT_CRITICAL(&stateMux);
    }
  }
}

void wifiStaConnect(const WifiConnectPayload &req) {
  char ssid[WIFI_SSID_MAX + 1];
  char pass[WIFI_PASS_MAX + 1];
  memcpy(ssid, req.ssid, WIFI_SSID_MAX);
  ssid[WIFI_SSID_MAX] = '\0';
  memcpy(pass, req.pass, WIFI_PASS_MAX);
  pass[WIFI_PASS_MAX] = '\0';

  if (!wifi_policy::validSsid(ssid) || !wifi_policy::validPassword(pass)) {
    bool wake = false;
    portENTER_CRITICAL(&stateMux);
    s.target = TargetCreds{};
    s.connectPending = false;
    s.reconnectScheduled = false;
    ++s.cmdSeq;
    s.state = WIFI_STATE_FAILED;
    s.err = WIFI_ERR_JOIN_FAILED;
    s.reconnecting = false;
    s.ip = 0;
    s.rssi = 0;
    s.channel = 0;
    s.attemptToken = req.token;
    wifi_policy::copyBounded(s.activeSsid, sizeof(s.activeSsid), ssid);
    if (workerHandle != nullptr && !s.suspended) {
      s.forgetPending = true;
      wake = true;
    }
    markStatusDirtyLocked();
    portEXIT_CRITICAL(&stateMux);
    if (wake) wakeWorker();
    return;
  }

  const bool autoMode = (req.flags & WIFI_CONN_F_AUTO) != 0;
  bool shouldStart = false;

  portENTER_CRITICAL(&stateMux);
  s.target.configured = true;
  s.target.autoMode = autoMode;
  s.target.token = req.token;
  wifi_policy::copyBounded(s.target.ssid, sizeof(s.target.ssid), ssid);
  wifi_policy::copyBounded(s.target.pass, sizeof(s.target.pass), pass);

  s.forgetPending = false;
  s.connectPending = true;
  s.backoffAttempt = 0;
  s.reconnectScheduled = false;
  s.nextReconnectAtMs = 0;
  ++s.cmdSeq;

  s.attemptToken = req.token;
  wifi_policy::copyBounded(s.activeSsid, sizeof(s.activeSsid), ssid);
  s.ip = 0;
  s.rssi = 0;
  s.channel = 0;

  if (s.suspended) {
    // Hold the request until wifi_bench releases the driver, then connect.
    s.state = WIFI_STATE_SUSPENDED;
    s.err = WIFI_ERR_NONE;
    s.reconnecting = false;
  } else {
    s.state = WIFI_STATE_CONNECTING;
    s.err = WIFI_ERR_NONE;
    s.reconnecting = autoMode;
    shouldStart = true;
  }
  markStatusDirtyLocked();
  portEXIT_CRITICAL(&stateMux);

  if (shouldStart) {
    if (ensureWorkerStarted()) {
      wakeWorker();
    } else {
      portENTER_CRITICAL(&stateMux);
      s.connectPending = false;
      s.state = WIFI_STATE_FAILED;
      s.err = WIFI_ERR_JOIN_FAILED;
      s.reconnecting = false;
      markStatusDirtyLocked();
      portEXIT_CRITICAL(&stateMux);
    }
  }
}

void wifiStaForget() {
  bool wake = false;
  portENTER_CRITICAL(&stateMux);
  s.target = TargetCreds{};
  s.connectPending = false;
  s.backoffAttempt = 0;
  s.reconnectScheduled = false;
  s.nextReconnectAtMs = 0;
  s.resumeAfterSuspend = false;
  s.resumeAutoReconnect = false;
  s.scanning = false;
  s.scanRequested = false;
  ++s.cmdSeq;

  s.reconnecting = false;
  s.ip = 0;
  s.rssi = 0;
  s.channel = 0;
  s.attemptToken = 0;
  s.activeSsid[0] = '\0';

  if (s.suspended) {
    s.state = WIFI_STATE_SUSPENDED;
    s.err = WIFI_ERR_NONE;
  } else {
    s.state = WIFI_STATE_OFF;
    s.err = WIFI_ERR_NONE;
    if (workerHandle != nullptr) {
      s.forgetPending = true;
      wake = true;
    }
  }
  markStatusDirtyLocked();
  portEXIT_CRITICAL(&stateMux);

  if (wake) wakeWorker();
}

void wifiStaSuspend(bool suspend) {
  if (suspend) {
    bool wake = false;
    portENTER_CRITICAL(&stateMux);
    if (!s.suspended) {
      s.suspended = true;
      s.resumeAfterSuspend =
          s.target.configured &&
          (s.state == WIFI_STATE_CONNECTED || s.state == WIFI_STATE_CONNECTING ||
           s.connectPending || (s.state == WIFI_STATE_FAILED && s.target.autoMode));
      s.resumeAutoReconnect = (s.state == WIFI_STATE_CONNECTED) || s.target.autoMode;
      ++s.cmdSeq;
      s.attemptTracking = false;

      if (workerHandle == nullptr) {
        s.state = WIFI_STATE_SUSPENDED;
        s.scanning = false;
        s.scanRequested = false;
        s.reconnecting = false;
        s.ip = 0;
        s.rssi = 0;
        s.channel = 0;
        s.suspendedReady = true;
        markStatusDirtyLocked();
      } else {
        s.suspendedReady = false;
        wake = true;
      }
    }
    portEXIT_CRITICAL(&stateMux);

    if (wake) wakeWorker();
    return;
  }

  bool startWorker = false;
  bool wake = false;
  portENTER_CRITICAL(&stateMux);
  if (s.suspended) {
    s.suspended = false;
    s.suspendedReady = true;
    if (s.target.configured && (s.resumeAfterSuspend || s.connectPending)) {
      const bool hadPendingConnect = s.connectPending;
      const bool autoResume = s.resumeAutoReconnect;
      s.resumeAfterSuspend = false;
      s.resumeAutoReconnect = false;
      if (!hadPendingConnect) {
        s.connectPending = true;
        if (autoResume) {
          s.target.autoMode = true;
          s.target.token = 0;
          s.attemptToken = 0;
        }
        s.reconnecting = s.target.autoMode;
      } else {
        s.reconnecting = s.target.autoMode;
      }
      s.state = WIFI_STATE_CONNECTING;
      s.err = WIFI_ERR_NONE;
      s.backoffAttempt = 0;
      s.reconnectScheduled = false;
      s.nextReconnectAtMs = 0;
      startWorker = true;
    } else {
      s.resumeAfterSuspend = false;
      s.resumeAutoReconnect = false;
      s.state = WIFI_STATE_OFF;
      s.err = WIFI_ERR_NONE;
      s.reconnecting = false;
      s.ip = 0;
      s.rssi = 0;
      s.channel = 0;
      wake = (workerHandle != nullptr);
    }
    markStatusDirtyLocked();
  }
  portEXIT_CRITICAL(&stateMux);

  if (startWorker) {
    if (ensureWorkerStarted()) {
      wakeWorker();
    }
  } else if (wake) {
    wakeWorker();
  }
}

bool wifiStaIsSuspendedReady() {
  bool ready = false;
  portENTER_CRITICAL(&stateMux);
  ready = s.suspended && s.suspendedReady;
  portEXIT_CRITICAL(&stateMux);
  return ready;
}

void wifiStaFillStatus(WifiStatusPayload &out) {
  portENTER_CRITICAL(&stateMux);
  fillStatusLocked(out);
  portEXIT_CRITICAL(&stateMux);
}

bool wifiStaGetScanItem(uint8_t index, WifiScanItemPayload &out) {
  bool valid = false;
  portENTER_CRITICAL(&stateMux);
  if (s.scanGen != 0 && index < s.scanCount && index < WIFI_SCAN_MAX) {
    memset(&out, 0, sizeof(out));
    out.scanGen = s.scanGen;
    out.index = index;
    out.count = s.scanCount;
    out.auth = s.scanList[index].auth;
    out.rssi = s.scanList[index].rssi;
    out.channel = s.scanList[index].channel;
    wifi_policy::copyBounded(out.ssid, sizeof(out.ssid), s.scanList[index].ssid);
    valid = true;
  }
  portEXIT_CRITICAL(&stateMux);
  return valid;
}

void wifiStaPushStatusNow() {
  WifiStatusPayload st{};
  uint32_t seqBefore = 0;
  portENTER_CRITICAL(&stateMux);
  markStatusDirtyLocked();
  seqBefore = s.statusSeq;
  fillStatusLocked(st);
  portEXIT_CRITICAL(&stateMux);

  if (baseLinkSendWifiStatus(st)) {
    portENTER_CRITICAL(&stateMux);
    if (s.statusSeq == seqBefore) {
      s.statusDirty = false;
    }
    portEXIT_CRITICAL(&stateMux);
  }
}

void wifiStaOnLinkConnected() {
  portENTER_CRITICAL(&stateMux);
  markStatusDirtyLocked();
  portEXIT_CRITICAL(&stateMux);
}

void wifiStaService() {
  {
    WifiStatusPayload cur{};
    wifiStaFillStatus(cur);
    const bool wifiUp = (cur.state == WIFI_STATE_CONNECTED && cur.ip != 0);
    const uint32_t curIp = wifiUp ? cur.ip : 0;
    if (wifiUp != lastHintUp || curIp != lastHintIp) {
      lastHintUp = wifiUp;
      lastHintIp = curIp;
      bleLinkOnWifiHint(wifiUp, curIp);
    }
  }

  // Drain completed scan items before publishing the status frame that carries
  // the matching scanGen, retrying across ticks if TinyProto's window fills.
  for (;;) {
    WifiScanItemPayload item{};
    uint8_t publishGen = 0;
    uint8_t publishIdx = 0;
    bool hasItem = false;

    portENTER_CRITICAL(&stateMux);
    if (s.scanItemsDirty) {
      if (s.scanPublishGen != s.scanGen) {
        s.scanPublishGen = s.scanGen;
        s.scanPublishIndex = 0;
      }
      publishGen = s.scanPublishGen;
      publishIdx = s.scanPublishIndex;
      if (publishGen != 0 && publishIdx < s.scanCount && publishIdx < WIFI_SCAN_MAX) {
        item.scanGen = publishGen;
        item.index = publishIdx;
        item.count = s.scanCount;
        item.auth = s.scanList[publishIdx].auth;
        item.rssi = s.scanList[publishIdx].rssi;
        item.channel = s.scanList[publishIdx].channel;
        wifi_policy::copyBounded(item.ssid, sizeof(item.ssid), s.scanList[publishIdx].ssid);
        hasItem = true;
      } else {
        s.scanItemsDirty = false;
      }
    }
    portEXIT_CRITICAL(&stateMux);

    if (!hasItem) break;
    if (!baseLinkSendWifiScanItem(item)) return;

    portENTER_CRITICAL(&stateMux);
    if (s.scanItemsDirty && s.scanPublishGen == publishGen && s.scanPublishIndex == publishIdx) {
      ++s.scanPublishIndex;
      if (s.scanPublishIndex >= s.scanCount || s.scanPublishIndex >= WIFI_SCAN_MAX) {
        s.scanItemsDirty = false;
      }
    }
    portEXIT_CRITICAL(&stateMux);
  }

  WifiStatusPayload st{};
  uint32_t seqBefore = 0;
  bool dirty = false;

  portENTER_CRITICAL(&stateMux);
  if (s.statusDirty) {
    dirty = true;
    seqBefore = s.statusSeq;
    fillStatusLocked(st);
  }
  portEXIT_CRITICAL(&stateMux);

  if (!dirty) return;
  if (!baseLinkSendWifiStatus(st)) return;

  portENTER_CRITICAL(&stateMux);
  if (s.statusSeq == seqBefore) {
    s.statusDirty = false;
  }
  portEXIT_CRITICAL(&stateMux);
}
