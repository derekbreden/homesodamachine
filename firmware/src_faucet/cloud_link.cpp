#include "cloud_link.h"

// Include before <Arduino.h>, which defines a function-like `bit(b)` macro
// that collides with alert_policy::AlertTracker::bit(AlertId).
#include "alert_policy.h"

#include <Arduino.h>
#include <ctype.h>
#include <errno.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_tls.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <mbedtls/base64.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha1.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base_link.h"
#include "ble_link.h"
#include "cloud_auth_policy.h"
#include "cloud_identity.h"
#include "cloud_ota.h"
#include "fw_version.h"
#include "lan_protocol.h"
#include "phone_trust.h"

namespace {

constexpr const char *kCloudHost          = "homesodamachine.com";
constexpr int         kCloudPort          = 443;
constexpr const char *kCloudPath          = "/ws/relay";
constexpr const char *kWsAcceptGuid       = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

constexpr uint32_t    kTaskStackBytes     = 10240;
constexpr UBaseType_t kTaskPriority       = 3;
constexpr BaseType_t  kTaskCore           = 0;

constexpr uint8_t     kTxQueueSlots       = 20;
constexpr uint8_t     kClosePhoneQueueCap = 4;
constexpr uint8_t     kRevokeKeyQueueCap  = TRUST_MAX;
constexpr uint32_t    kRekeyAckTimeoutMs  = 5000;
constexpr uint16_t    kMaxWireRecord      = 2 + LAN_MAX_FRAME + LAN_TAG_LEN;
constexpr size_t      kWsRxRawCap         = 2048;
constexpr size_t      kWsMsgCap           = 2048;
constexpr size_t      kWsTxCap            = 1536;
constexpr size_t      kDisplayNameCap     = 64;
constexpr uint8_t     kAlertQueueSlots    = 32;

constexpr uint32_t    kConnectTimeoutMs   = 12000;
constexpr uint32_t    kUpgradeTimeoutMs   = 8000;
constexpr uint32_t    kAuthTimeoutMs      = 8000;
constexpr uint32_t    kWriteTimeoutMs     = 5000;
constexpr uint32_t    kWsPingIntervalMs   = 25000;
constexpr uint32_t    kWsDeadTimeoutMs    = 65000;
constexpr uint32_t    kHandshakeTimeoutMs = 10000;
constexpr uint32_t    kIdleTimeoutMs      = 45000;
constexpr uint32_t    kSelectActiveUs     = 5000;
constexpr uint32_t    kSelectIdleUs       = 40000;
constexpr uint32_t    kRtcUnsyncRetryMs   = 30000;

constexpr uint32_t    kBackoffTableMs[4]  = {3000, 6000, 15000, 30000};

constexpr uint8_t     kWsOpCont           = 0x0;
constexpr uint8_t     kWsOpText           = 0x1;
constexpr uint8_t     kWsOpBinary         = 0x2;
constexpr uint8_t     kWsOpClose          = 0x8;
constexpr uint8_t     kWsOpPing           = 0x9;
constexpr uint8_t     kWsOpPong           = 0xA;

enum class Phase : uint8_t {
  EMPTY = 0,
  HELLO,
  CLIENT_AUTH,
  OPEN,
};

struct TxFrame {
  uint16_t len;
  uint8_t  data[LAN_MAX_FRAME];
};

struct CloudClient {
  Phase phase;
  uint8_t sid;
  uint16_t handle;
  uint32_t gen;
  PhoneId phoneId;
  uint32_t phaseStartMs;
  uint32_t lastRxMs;

  uint8_t expectedClientMac[LAN_MAC_LEN];
  uint8_t pendingC2sKey[32];
  uint8_t pendingS2cKey[32];

  bool gcmReady;
  mbedtls_gcm_context rxGcm;
  mbedtls_gcm_context txGcm;
  uint64_t rxSeq;
  uint64_t txSeq;

  uint8_t rxBuf[kMaxWireRecord];
  uint16_t rxHave;
  uint16_t rxNeed;

  // Protected by txMux (written by Core 1 cloudLinkSend, drained by Core 0).
  bool txOpen;
  uint32_t txGen;
  uint8_t txHead;
  uint8_t txTail;
  uint8_t txCount;
  TxFrame txRing[kTxQueueSlots];
};

struct AlertEvent {
  uint8_t alertId;
  bool    active;
};

// Large runtime workspace allocated once in PSRAM on first cloudLinkStart().
struct CloudWorkspace {
  CloudClient clients[CLOUD_MAX_LINKS];

  uint8_t wsRxRaw[kWsRxRawCap];
  size_t  wsRxRawLen;

  uint8_t wsMsgBuf[kWsMsgCap];
  size_t  wsMsgLen;
  uint8_t wsFragOpcode;
  bool    wsFragActive;

  uint8_t wsTxBuf[kWsTxCap];
  char    authJson[1024];
  uint8_t gcmPlain[LAN_MAX_FRAME];
  uint8_t gcmCipher[LAN_MAX_FRAME];
  uint8_t hsmlOut[1 + kMaxWireRecord];

  AlertEvent alertQueue[kAlertQueueSlots];
  uint8_t    alertHead;
  uint8_t    alertTail;
  uint8_t    alertCount;
};

portMUX_TYPE ctrlMux  = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE idMux    = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE txMux    = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE alertMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE timeMux  = portMUX_INITIALIZER_UNLOCKED;

// Lifecycle & status (ctrlMux).
TaskHandle_t taskHandle      = nullptr;
bool         taskStarting    = false;
bool         wantRun         = false;
bool         stopRequested   = false;
bool         pauseRequested  = false;
bool         tlsActive       = false;
bool         stopped         = true;
bool         wsOnline        = false;
bool         reconnectNow    = false;
uint8_t      activeOpenCount = 0;
bool         closeAllPhonesPending = false;
PhoneId      closePhoneQueue[kClosePhoneQueueCap] = {};
uint8_t      closePhoneCount = 0;
bool         rekeyPending    = false;
uint32_t     ackedTokenSeq   = 0;
uint8_t      revokeKeyQueue[kRevokeKeyQueueCap][LAN_KEY_ID_LEN] = {};
uint8_t      revokeKeyHead   = 0;
uint8_t      revokeKeyTail   = 0;
uint8_t      revokeKeyCount  = 0;
uint8_t      ackedRevokeQueue[kRevokeKeyQueueCap][LAN_KEY_ID_LEN] = {};
uint8_t      ackedRevokeHead  = 0;
uint8_t      ackedRevokeTail  = 0;
uint8_t      ackedRevokeCount = 0;
bool         factoryResetPending = false;
bool         factoryResetDone    = false;
bool         factoryResetOk      = false;
bool         metaPending         = false;

// Cached machine identity & flavor names (idMux).
bool    idHave = false;
uint8_t idUnit[3] = {0, 0, 0};
uint8_t idModel = 0;
char    idDisplayName[kDisplayNameCap] = {};
char    idFlavorNames[2][FLAVOR_NAME_MAX + 1] = {{}, {}};

// Workspace pointer (txMux for safe Core 1 access).
CloudWorkspace *ws = nullptr;

// Alert state (alertMux for activeMask; alertTracker owned by Core 1).
alert_policy::AlertTracker alertTracker;
uint8_t                    activeAlertMask = 0;

// Clock sync state (timeMux for Core 0 -> Core 1 handoff).
bool     cloudTimeValid = false;
int64_t  cloudEpochSec  = 0;
int16_t  cloudTzMin     = 0;
uint32_t cloudSampleMs  = 0;
uint32_t cloudTimeSeq   = 0;
bool     rtcSyncedFlag  = false;

// Core-1 service state (loop() only).
uint32_t           seenTimeSeq        = 0;
bool               rtcSendPending     = false;
int64_t            lastSyncedEpoch    = 0;
uint32_t           lastSyncedAtMs     = 0;
int16_t            lastSyncedTzMin    = 0;
uint32_t           lastRtcAttemptMs   = 0;
bool               lastMainRtcValid   = true;
bool               sawTelemetry       = false;
uint32_t           lastBaseConnGen    = 0;
bool               sentCloudStatus    = false;
CloudStatusPayload lastCloudStatus{};

// Core-0 task-owned TLS/WebSocket state.
esp_tls_t *tlsConn            = nullptr;
int        tlsSockFd          = -1;
bool       wsAuthed           = false;
bool       wsAwaitingChallenge = false;
bool       wsAuthFailed       = false;
uint32_t   wsAuthedAtMs       = 0;
uint32_t   lastWsRxMs         = 0;
uint32_t   lastWsTxMs         = 0;
uint32_t   lastPingMs         = 0;
uint16_t   lastWsCloseCode    = 0;
uint32_t   authTokenSeq       = 0;
bool       authSentPrevToken  = false;
uint32_t   pendingRekeySeq    = 0;
uint32_t   pendingRekeyAtMs   = 0;
bool       awaitingFactoryReset = false;

void secureZero(void *ptr, size_t len) {
  volatile uint8_t *p = static_cast<volatile uint8_t *>(ptr);
  while (len--) *p++ = 0;
}

void wakeTask() {
  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&ctrlMux);
  h = taskHandle;
  portEXIT_CRITICAL(&ctrlMux);
  if (h) xTaskNotifyGive(h);
}

void resetClientSlot(CloudClient &c, uint8_t slotIdx) {
  memset(&c, 0, sizeof(c));
  c.phase = Phase::EMPTY;
  c.sid = static_cast<uint8_t>(slotIdx + 1);
  c.handle = static_cast<uint16_t>(CLOUD_HANDLE_BASE + slotIdx);
}

bool ensureWorkspaceAllocated() {
  CloudWorkspace *existing = nullptr;
  portENTER_CRITICAL(&txMux);
  existing = ws;
  portEXIT_CRITICAL(&txMux);
  if (existing) return true;

  void *mem = heap_caps_malloc(sizeof(CloudWorkspace), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = malloc(sizeof(CloudWorkspace));
  if (!mem) return false;

  CloudWorkspace *w = static_cast<CloudWorkspace *>(mem);
  memset(w, 0, sizeof(CloudWorkspace));
  for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
    resetClientSlot(w->clients[i], i);
  }

  portENTER_CRITICAL(&txMux);
  if (!ws) {
    ws = w;
    w = nullptr;
  }
  portEXIT_CRITICAL(&txMux);

  if (w) free(w);
  return true;
}

void updateActiveOpenCount() {
  uint8_t count = 0;
  if (ws) {
    for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
      if (ws->clients[i].phase == Phase::OPEN) ++count;
    }
  }
  portENTER_CRITICAL(&ctrlMux);
  activeOpenCount = count;
  portEXIT_CRITICAL(&ctrlMux);
}

bool shouldYieldTls() {
  bool abortNow = false;
  portENTER_CRITICAL(&ctrlMux);
  abortNow = stopRequested || pauseRequested || !wantRun;
  portEXIT_CRITICAL(&ctrlMux);
  return abortNow;
}

void jsonEscapeCopy(char *dst, size_t cap, const char *src) {
  if (!dst || cap == 0) return;
  size_t out = 0;
  if (src) {
    for (size_t i = 0; src[i] != '\0'; ++i) {
      const unsigned char ch = static_cast<unsigned char>(src[i]);
      if (ch < 0x20u || ch == 0x7Fu) continue;
      if (ch == '"' || ch == '\\') {
        if (out + 2 >= cap) break;
        dst[out++] = '\\';
        dst[out++] = static_cast<char>(ch);
      } else {
        if (out + 1 >= cap) break;
        dst[out++] = static_cast<char>(ch);
      }
    }
  }
  dst[out] = '\0';
}

void copyDisplayNameEscaped(char *dst, size_t cap) {
  char raw[kDisplayNameCap] = {};
  portENTER_CRITICAL(&idMux);
  memcpy(raw, idDisplayName, sizeof(raw));
  portEXIT_CRITICAL(&idMux);
  jsonEscapeCopy(dst, cap, raw);
}

void copyFlavorNameEscaped(uint8_t ch, char *dst, size_t cap) {
  if (!dst || cap == 0) return;
  if (ch >= 2) {
    dst[0] = '\0';
    return;
  }
  char raw[FLAVOR_NAME_MAX + 1] = {};
  portENTER_CRITICAL(&idMux);
  memcpy(raw, idFlavorNames[ch], sizeof(raw));
  portEXIT_CRITICAL(&idMux);
  jsonEscapeCopy(dst, cap, raw);
}

// ── Minimal top-level JSON extractor (no heap, quote-aware) ──────────────

const char *jsonFindTopValue(const char *json, size_t len, const char *key) {
  const size_t keyLen = strlen(key);
  size_t i = 0;
  while (i < len && isspace(static_cast<unsigned char>(json[i]))) ++i;
  if (i >= len || json[i] != '{') return nullptr;
  ++i;

  int depth = 1;
  while (i < len && depth > 0) {
    while (i < len && (isspace(static_cast<unsigned char>(json[i])) || json[i] == ',')) ++i;
    if (i >= len) break;
    if (json[i] == '}') { --depth; ++i; break; }
    if (depth == 1 && json[i] == '"') {
      const size_t kStart = i + 1;
      ++i;
      while (i < len && json[i] != '"') {
        if (json[i] == '\\' && i + 1 < len) i += 2;
        else ++i;
      }
      if (i >= len) break;
      const size_t kEnd = i;
      ++i;  // closing quote
      while (i < len && isspace(static_cast<unsigned char>(json[i]))) ++i;
      if (i >= len || json[i] != ':') continue;
      ++i;
      while (i < len && isspace(static_cast<unsigned char>(json[i]))) ++i;
      if (i >= len) break;

      if ((kEnd - kStart) == keyLen && memcmp(json + kStart, key, keyLen) == 0) {
        return json + i;
      }

      // Skip this value cleanly.
      if (json[i] == '"') {
        ++i;
        while (i < len && json[i] != '"') {
          if (json[i] == '\\' && i + 1 < len) i += 2;
          else ++i;
        }
        if (i < len) ++i;
      } else if (json[i] == '{' || json[i] == '[') {
        const char openCh = json[i];
        const char closeCh = (openCh == '{') ? '}' : ']';
        int nest = 1;
        ++i;
        while (i < len && nest > 0) {
          if (json[i] == '"') {
            ++i;
            while (i < len && json[i] != '"') {
              if (json[i] == '\\' && i + 1 < len) i += 2;
              else ++i;
            }
            if (i < len) ++i;
          } else {
            if (json[i] == openCh) ++nest;
            else if (json[i] == closeCh) --nest;
            ++i;
          }
        }
      } else {
        while (i < len && json[i] != ',' && json[i] != '}' &&
               !isspace(static_cast<unsigned char>(json[i]))) {
          ++i;
        }
      }
    } else {
      ++i;
    }
  }
  return nullptr;
}

bool jsonExtractString(const char *json, size_t len, const char *key,
                       char *out, size_t outCap) {
  if (!out || outCap == 0) return false;
  out[0] = '\0';
  const char *v = jsonFindTopValue(json, len, key);
  if (!v) return false;
  const char *end = json + len;
  if (v >= end || *v != '"') return false;
  ++v;
  size_t o = 0;
  while (v < end && *v != '"') {
    char c = *v++;
    if (c == '\\' && v < end) {
      c = *v++;
    }
    if (o + 1 < outCap) out[o++] = c;
  }
  if (v >= end || *v != '"') return false;
  out[o] = '\0';
  return true;
}

bool jsonExtractInt64(const char *json, size_t len, const char *key, int64_t &out) {
  const char *v = jsonFindTopValue(json, len, key);
  if (!v) return false;
  const char *end = json + len;
  if (v >= end) return false;
  bool neg = false;
  if (*v == '-') {
    neg = true;
    ++v;
  }
  if (v >= end || !isdigit(static_cast<unsigned char>(*v))) return false;
  uint64_t acc = 0;
  while (v < end && isdigit(static_cast<unsigned char>(*v))) {
    acc = acc * 10u + static_cast<uint64_t>(*v - '0');
    ++v;
  }
  out = neg ? -static_cast<int64_t>(acc) : static_cast<int64_t>(acc);
  return true;
}

// ── TLS & RFC 6455 transport helpers (Core 0 only) ───────────────────────

bool tlsWriteAll(const uint8_t *buf, size_t len) {
  if (!tlsConn || len == 0) return len == 0;
  size_t sent = 0;
  const uint32_t t0 = millis();
  while (sent < len) {
    if (shouldYieldTls()) return false;
    const ssize_t n = esp_tls_conn_write(tlsConn, buf + sent, len - sent);
    if (n > 0) {
      sent += static_cast<size_t>(n);
      lastWsTxMs = millis();
      continue;
    }
    if (n == ESP_TLS_ERR_SSL_WANT_WRITE || n == ESP_TLS_ERR_SSL_WANT_READ) {
      if (millis() - t0 >= kWriteTimeoutMs) return false;
      vTaskDelay(pdMS_TO_TICKS(2));
      continue;
    }
    return false;
  }
  return true;
}

bool wsSendFrame(uint8_t opcode, const uint8_t *payload, size_t len) {
  if (!tlsConn || !ws) return false;
  size_t hdrLen = 2 + 4;  // FIN+op, MASK+len7, 4-byte mask
  if (len >= 126) hdrLen += 2;
  if (hdrLen + len > kWsTxCap) return false;

  uint8_t *out = ws->wsTxBuf;
  size_t o = 0;
  out[o++] = static_cast<uint8_t>(0x80u | (opcode & 0x0Fu));
  if (len < 126) {
    out[o++] = static_cast<uint8_t>(0x80u | len);
  } else {
    out[o++] = static_cast<uint8_t>(0x80u | 126u);
    out[o++] = static_cast<uint8_t>((len >> 8) & 0xFFu);
    out[o++] = static_cast<uint8_t>(len & 0xFFu);
  }

  const uint32_t r = esp_random();
  const uint8_t mask[4] = {
      static_cast<uint8_t>(r & 0xFFu),
      static_cast<uint8_t>((r >> 8) & 0xFFu),
      static_cast<uint8_t>((r >> 16) & 0xFFu),
      static_cast<uint8_t>((r >> 24) & 0xFFu),
  };
  memcpy(out + o, mask, 4);
  o += 4;

  for (size_t i = 0; i < len; ++i) {
    out[o + i] = static_cast<uint8_t>(payload[i] ^ mask[i & 3u]);
  }
  return tlsWriteAll(out, o + len);
}

bool wsSendText(const char *json) {
  if (!json) return false;
  return wsSendFrame(kWsOpText, reinterpret_cast<const uint8_t *>(json), strlen(json));
}

bool wsSendBinarySid(uint8_t sid, const uint8_t *data, size_t len) {
  if (!ws || 1 + len > sizeof(ws->hsmlOut)) return false;
  ws->hsmlOut[0] = sid;
  if (len > 0 && data) memcpy(ws->hsmlOut + 1, data, len);
  return wsSendFrame(kWsOpBinary, ws->hsmlOut, 1 + len);
}

void wsSendCloseSid(uint8_t sid) {
  if (!tlsConn || !wsAuthed) return;
  char msg[40];
  snprintf(msg, sizeof(msg), "{\"t\":\"close\",\"sid\":%u}", static_cast<unsigned>(sid));
  wsSendText(msg);
}

// ── Virtual HSML peer slots (Core 0) ─────────────────────────────────────

void closeSlot(CloudClient &c, bool notifyServer) {
  if (c.phase == Phase::EMPTY) return;

  const bool wasOpen = (c.phase == Phase::OPEN);
  const uint8_t sid = c.sid;
  const uint16_t handle = c.handle;
  const uint32_t gen = c.gen;

  portENTER_CRITICAL(&txMux);
  c.txOpen = false;
  c.txGen = 0;
  c.txHead = 0;
  c.txTail = 0;
  c.txCount = 0;
  portEXIT_CRITICAL(&txMux);

  if (c.gcmReady) {
    mbedtls_gcm_free(&c.rxGcm);
    mbedtls_gcm_free(&c.txGcm);
    c.gcmReady = false;
  }

  secureZero(c.expectedClientMac, sizeof(c.expectedClientMac));
  secureZero(c.pendingC2sKey, sizeof(c.pendingC2sKey));
  secureZero(c.pendingS2cKey, sizeof(c.pendingS2cKey));
  secureZero(c.rxBuf, sizeof(c.rxBuf));

  c.phase = Phase::EMPTY;
  c.gen = 0;
  c.phoneId = PhoneId{};
  c.phaseStartMs = 0;
  c.lastRxMs = 0;
  c.rxSeq = 0;
  c.txSeq = 0;
  c.rxHave = 0;
  c.rxNeed = 0;

  updateActiveOpenCount();
  if (notifyServer) {
    wsSendCloseSid(sid);
  }
  if (wasOpen) {
    bleLinkLanDown(handle, gen);
  }
}

void closeAllSlots(bool notifyServer) {
  if (!ws) return;
  for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
    closeSlot(ws->clients[i], notifyServer);
  }
}

void rejectAndCloseSlot(CloudClient &c, uint8_t code) {
  wsSendBinarySid(c.sid, &code, 1);
  closeSlot(c, true);
}

void handleSlotHello(CloudClient &c) {
  if (memcmp(c.rxBuf, LAN_MAGIC, 4) != 0 || c.rxBuf[4] != LAN_PROTO_VER) {
    rejectAndCloseSlot(c, LAN_HELLO_BAD_REQ);
    return;
  }

  uint8_t unit[3] = {0, 0, 0};
  bool ready = false;
  portENTER_CRITICAL(&idMux);
  ready = idHave && lan_policy::unitIsSet(idUnit);
  if (ready) memcpy(unit, idUnit, 3);
  portEXIT_CRITICAL(&idMux);

  if (!ready) {
    rejectAndCloseSlot(c, LAN_HELLO_NOT_READY);
    return;
  }

  const uint8_t *keyId = c.rxBuf + 5;
  const uint8_t *clientNonce = c.rxBuf + 5 + LAN_KEY_ID_LEN;

  PhoneId phoneId{};
  uint8_t secret[LAN_SECRET_LEN];
  if (!phoneTrustLookupLanKey(keyId, phoneId, secret)) {
    secureZero(secret, sizeof(secret));
    rejectAndCloseSlot(c, LAN_HELLO_AUTH_FAIL);
    return;
  }

  uint8_t serverNonce[LAN_NONCE_LEN];
  esp_fill_random(serverNonce, sizeof(serverNonce));

  uint8_t transcript[LAN_TRANSCRIPT_LEN];
  lan_policy::buildTranscript(transcript, unit, keyId, clientNonce, serverNonce);

  lan_policy::SessionKeys keys{};
  lan_policy::deriveSessionKeys(secret, unit, clientNonce, serverNonce, keys);

  uint8_t serverMac[LAN_MAC_LEN];
  lan_policy::computeAuthMac(keys.authKey, LAN_DIR_S2C, transcript, serverMac);
  lan_policy::computeAuthMac(keys.authKey, LAN_DIR_C2S, transcript, c.expectedClientMac);

  memcpy(c.pendingC2sKey, keys.c2sKey, 32);
  memcpy(c.pendingS2cKey, keys.s2cKey, 32);

  secureZero(secret, sizeof(secret));
  secureZero(&keys, sizeof(keys));
  secureZero(transcript, sizeof(transcript));

  uint8_t serverHello[LAN_SERVER_HELLO_LEN];
  serverHello[0] = LAN_HELLO_OK;
  memcpy(serverHello + 1, unit, 3);
  memcpy(serverHello + 4, serverNonce, LAN_NONCE_LEN);
  memcpy(serverHello + 4 + LAN_NONCE_LEN, serverMac, LAN_MAC_LEN);

  c.phoneId = phoneId;
  c.phase = Phase::CLIENT_AUTH;
  c.phaseStartMs = millis();
  c.lastRxMs = c.phaseStartMs;
  c.rxHave = 0;
  c.rxNeed = LAN_MAC_LEN;

  if (!wsSendBinarySid(c.sid, serverHello, sizeof(serverHello))) {
    closeSlot(c, false);
  }
}

void handleSlotClientAuth(CloudClient &c) {
  const bool match = lan_policy::ctEqual(c.rxBuf, c.expectedClientMac, LAN_MAC_LEN);
  secureZero(c.expectedClientMac, sizeof(c.expectedClientMac));
  if (!match) {
    closeSlot(c, true);
    return;
  }

  mbedtls_gcm_init(&c.rxGcm);
  mbedtls_gcm_init(&c.txGcm);
  const int rcRx = mbedtls_gcm_setkey(&c.rxGcm, MBEDTLS_CIPHER_ID_AES, c.pendingC2sKey, 256);
  const int rcTx = mbedtls_gcm_setkey(&c.txGcm, MBEDTLS_CIPHER_ID_AES, c.pendingS2cKey, 256);
  secureZero(c.pendingC2sKey, sizeof(c.pendingC2sKey));
  secureZero(c.pendingS2cKey, sizeof(c.pendingS2cKey));
  if (rcRx != 0 || rcTx != 0) {
    mbedtls_gcm_free(&c.rxGcm);
    mbedtls_gcm_free(&c.txGcm);
    closeSlot(c, true);
    return;
  }

  c.gcmReady = true;
  c.rxSeq = 0;
  c.txSeq = 0;

  const uint32_t gen = bleLinkLanUp(c.handle, c.phoneId);
  if (gen == 0) {
    closeSlot(c, true);
    return;
  }

  portENTER_CRITICAL(&txMux);
  c.txOpen = true;
  c.txGen = gen;
  c.txHead = 0;
  c.txTail = 0;
  c.txCount = 0;
  portEXIT_CRITICAL(&txMux);

  c.gen = gen;
  c.phase = Phase::OPEN;
  c.lastRxMs = millis();
  c.rxHave = 0;
  c.rxNeed = 2;
  updateActiveOpenCount();
}

void handleSlotOpenRecord(CloudClient &c) {
  if (!ws || c.rxSeq == UINT64_MAX) {
    closeSlot(c, true);
    return;
  }

  const uint16_t plainLen = lan_policy::readLe16(c.rxBuf);
  if (plainLen < 3 || plainLen > LAN_MAX_FRAME) {
    closeSlot(c, true);
    return;
  }

  uint8_t nonce[LAN_GCM_NONCE_LEN];
  uint8_t aad[LAN_GCM_AAD_LEN];
  uint8_t tag[LAN_TAG_LEN];

  lan_policy::buildGcmNonce(nonce, LAN_DIR_C2S, c.rxSeq);
  lan_policy::buildGcmAad(aad, LAN_DIR_C2S, c.rxSeq, plainLen);
  memcpy(ws->gcmCipher, c.rxBuf + 2, plainLen);
  memcpy(tag, c.rxBuf + 2 + plainLen, LAN_TAG_LEN);

  const int rc = mbedtls_gcm_auth_decrypt(
      &c.rxGcm, plainLen,
      nonce, sizeof(nonce),
      aad, sizeof(aad),
      tag, sizeof(tag),
      ws->gcmCipher, ws->gcmPlain);
  if (rc != 0) {
    closeSlot(c, true);
    return;
  }

  ++c.rxSeq;
  c.lastRxMs = millis();
  c.rxHave = 0;
  c.rxNeed = 2;

  // Stage into ble_link RX ring; briefly wait for Core 1 if a burst filled the ring.
  const uint32_t waitStart = millis();
  while (!bleLinkLanStageRx(c.handle, ws->gcmPlain, plainLen)) {
    if (shouldYieldTls() || millis() - waitStart >= 80) break;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

void feedSlotBytes(CloudClient &c, const uint8_t *data, size_t len) {
  size_t pos = 0;
  while (pos < len && c.phase != Phase::EMPTY) {
    if (c.phase == Phase::HELLO || c.phase == Phase::CLIENT_AUTH) {
      const size_t need = static_cast<size_t>(c.rxNeed - c.rxHave);
      const size_t take = (len - pos < need) ? (len - pos) : need;
      memcpy(c.rxBuf + c.rxHave, data + pos, take);
      c.rxHave = static_cast<uint16_t>(c.rxHave + take);
      pos += take;
      if (c.rxHave == c.rxNeed) {
        if (c.phase == Phase::HELLO) handleSlotHello(c);
        else handleSlotClientAuth(c);
      }
    } else if (c.phase == Phase::OPEN) {
      if (c.rxNeed == 2) {
        const size_t need = static_cast<size_t>(2 - c.rxHave);
        const size_t take = (len - pos < need) ? (len - pos) : need;
        memcpy(c.rxBuf + c.rxHave, data + pos, take);
        c.rxHave = static_cast<uint16_t>(c.rxHave + take);
        pos += take;
        if (c.rxHave < 2) break;

        const uint16_t plainLen = lan_policy::readLe16(c.rxBuf);
        if (plainLen < 3 || plainLen > LAN_MAX_FRAME) {
          closeSlot(c, true);
          return;
        }
        c.rxNeed = static_cast<uint16_t>(2 + plainLen + LAN_TAG_LEN);
      }

      const size_t need = static_cast<size_t>(c.rxNeed - c.rxHave);
      const size_t take = (len - pos < need) ? (len - pos) : need;
      memcpy(c.rxBuf + c.rxHave, data + pos, take);
      c.rxHave = static_cast<uint16_t>(c.rxHave + take);
      pos += take;
      if (c.rxHave == c.rxNeed) {
        handleSlotOpenRecord(c);
      }
    }
  }
}

bool popSlotTxFrame(CloudClient &c, uint8_t outPlain[LAN_MAX_FRAME], uint16_t &outLen) {
  bool have = false;
  portENTER_CRITICAL(&txMux);
  if (c.txOpen && c.txCount > 0) {
    const TxFrame &slot = c.txRing[c.txTail];
    outLen = slot.len;
    if (outLen >= 3 && outLen <= LAN_MAX_FRAME) {
      memcpy(outPlain, slot.data, outLen);
      have = true;
    }
    c.txTail = static_cast<uint8_t>((c.txTail + 1) % kTxQueueSlots);
    --c.txCount;
  }
  portEXIT_CRITICAL(&txMux);
  return have;
}

bool drainAllSlotsTx() {
  if (!ws || !tlsConn || !wsAuthed) return true;
  uint8_t nonce[LAN_GCM_NONCE_LEN];
  uint8_t aad[LAN_GCM_AAD_LEN];
  uint8_t tag[LAN_TAG_LEN];

  for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
    CloudClient &c = ws->clients[i];
    if (c.phase != Phase::OPEN) continue;

    for (uint8_t burst = 0; burst < 4 && c.phase == Phase::OPEN; ++burst) {
      uint16_t plainLen = 0;
      if (!popSlotTxFrame(c, ws->gcmPlain, plainLen)) break;
      if (c.txSeq == UINT64_MAX) {
        closeSlot(c, true);
        break;
      }

      lan_policy::buildGcmNonce(nonce, LAN_DIR_S2C, c.txSeq);
      lan_policy::buildGcmAad(aad, LAN_DIR_S2C, c.txSeq, plainLen);

      const int rc = mbedtls_gcm_crypt_and_tag(
          &c.txGcm, MBEDTLS_GCM_ENCRYPT, plainLen,
          nonce, sizeof(nonce),
          aad, sizeof(aad),
          ws->gcmPlain, ws->gcmCipher,
          sizeof(tag), tag);
      if (rc != 0) {
        closeSlot(c, true);
        break;
      }
      ++c.txSeq;

      uint8_t *rec = ws->hsmlOut + 1;
      ws->hsmlOut[0] = c.sid;
      lan_policy::writeLe16(rec, plainLen);
      memcpy(rec + 2, ws->gcmCipher, plainLen);
      memcpy(rec + 2 + plainLen, tag, LAN_TAG_LEN);
      const size_t totalLen = static_cast<size_t>(1 + 2 + plainLen + LAN_TAG_LEN);
      if (!wsSendFrame(kWsOpBinary, ws->hsmlOut, totalLen)) {
        return false;
      }
    }
  }
  return true;
}

bool anySlotTxPending() {
  if (!ws) return false;
  bool any = false;
  portENTER_CRITICAL(&txMux);
  for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
    if (ws->clients[i].txOpen && ws->clients[i].txCount > 0) {
      any = true;
      break;
    }
  }
  portEXIT_CRITICAL(&txMux);
  return any;
}

// ── Alert queue helpers ──────────────────────────────────────────────────

void enqueueAlertEvent(uint8_t alertId, bool active) {
  if (!ws || alertId >= alert_policy::ALERT_COUNT) return;
  portENTER_CRITICAL(&alertMux);
  if (ws->alertCount >= kAlertQueueSlots) {
    ws->alertTail = static_cast<uint8_t>((ws->alertTail + 1) % kAlertQueueSlots);
    --ws->alertCount;
  }
  ws->alertQueue[ws->alertHead] = AlertEvent{alertId, active};
  ws->alertHead = static_cast<uint8_t>((ws->alertHead + 1) % kAlertQueueSlots);
  ++ws->alertCount;
  portEXIT_CRITICAL(&alertMux);
}

void enqueueActiveAlertsSnapshot() {
  uint8_t mask = 0;
  portENTER_CRITICAL(&alertMux);
  mask = activeAlertMask;
  portEXIT_CRITICAL(&alertMux);

  for (uint8_t i = 0; i < alert_policy::ALERT_COUNT; ++i) {
    if ((mask & (1u << i)) != 0) {
      enqueueAlertEvent(i, true);
    }
  }
}

bool popAlertEvent(AlertEvent &ev) {
  if (!ws) return false;
  bool have = false;
  portENTER_CRITICAL(&alertMux);
  if (ws->alertCount > 0) {
    ev = ws->alertQueue[ws->alertTail];
    ws->alertTail = static_cast<uint8_t>((ws->alertTail + 1) % kAlertQueueSlots);
    --ws->alertCount;
    have = true;
  }
  portEXIT_CRITICAL(&alertMux);
  return have;
}

bool anyAlertPending() {
  if (!ws) return false;
  bool any = false;
  portENTER_CRITICAL(&alertMux);
  any = (ws->alertCount > 0);
  portEXIT_CRITICAL(&alertMux);
  return any;
}

bool drainAlertsTx() {
  if (!tlsConn || !wsAuthed) return true;
  AlertEvent ev{};
  while (popAlertEvent(ev)) {
    const char *code = alert_policy::alertCode(static_cast<alert_policy::AlertId>(ev.alertId));
    if (!code || !code[0]) continue;
    char cleanName[kDisplayNameCap * 2];
    copyDisplayNameEscaped(cleanName, sizeof(cleanName));
    char json[320];
    if (ev.alertId == alert_policy::ALERT_LOW_FLAVOR_A ||
        ev.alertId == alert_policy::ALERT_LOW_FLAVOR_B) {
      const uint8_t ch = (ev.alertId == alert_policy::ALERT_LOW_FLAVOR_A) ? 0 : 1;
      char cleanFlavor[FLAVOR_NAME_MAX * 2 + 1];
      copyFlavorNameEscaped(ch, cleanFlavor, sizeof(cleanFlavor));
      snprintf(json, sizeof(json),
               "{\"t\":\"alert\",\"code\":\"%s\",\"active\":%s,\"name\":\"%s\",\"flavor\":\"%s\"}",
               code, ev.active ? "true" : "false", cleanName, cleanFlavor);
    } else {
      snprintf(json, sizeof(json),
               "{\"t\":\"alert\",\"code\":\"%s\",\"active\":%s,\"name\":\"%s\"}",
               code, ev.active ? "true" : "false", cleanName);
    }
    if (!wsSendText(json)) return false;
  }
  return true;
}

bool anyControlPending() {
  bool any = false;
  portENTER_CRITICAL(&ctrlMux);
  any = closeAllPhonesPending || closePhoneCount > 0 ||
        (wsAuthed && (factoryResetPending || rekeyPending || metaPending || revokeKeyCount > 0));
  portEXIT_CRITICAL(&ctrlMux);
  return any;
}

bool drainControlTx() {
  if (!ws || !tlsConn) return true;

  bool doCloseAll = false;
  PhoneId closeTargets[kClosePhoneQueueCap] = {};
  uint8_t closeCount = 0;
  bool doFactoryReset = false;
  bool doRekey = false;
  bool doMeta = false;

  portENTER_CRITICAL(&ctrlMux);
  doCloseAll = closeAllPhonesPending;
  closeAllPhonesPending = false;
  closeCount = closePhoneCount;
  if (closeCount > 0) {
    memcpy(closeTargets, closePhoneQueue, sizeof(PhoneId) * closeCount);
    closePhoneCount = 0;
  }
  if (wsAuthed) {
    if (factoryResetPending) {
      doFactoryReset = true;
      factoryResetPending = false;
      rekeyPending = false;
      metaPending = false;
      revokeKeyHead = revokeKeyTail = revokeKeyCount = 0;
    } else {
      if (rekeyPending) {
        doRekey = true;
        rekeyPending = false;
      }
      if (metaPending) {
        doMeta = true;
        metaPending = false;
      }
    }
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (doCloseAll || doFactoryReset) {
    closeAllSlots(wsAuthed);
  } else {
    for (uint8_t t = 0; t < closeCount; ++t) {
      for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
        CloudClient &c = ws->clients[i];
        if (c.phase == Phase::EMPTY) continue;
        if (c.phoneId.type == closeTargets[t].type &&
            memcmp(c.phoneId.addr, closeTargets[t].addr, sizeof(c.phoneId.addr)) == 0) {
          closeSlot(c, wsAuthed);
        }
      }
    }
  }

  if (!wsAuthed) return true;

  if (doFactoryReset) {
    awaitingFactoryReset = true;
    if (!wsSendText("{\"t\":\"factory_reset\"}")) return false;
    return true;
  }

  if (doMeta) {
    char cleanName[96];
    copyDisplayNameEscaped(cleanName, sizeof(cleanName));
    char cleanFlavor0[FLAVOR_NAME_MAX * 2 + 1];
    char cleanFlavor1[FLAVOR_NAME_MAX * 2 + 1];
    copyFlavorNameEscaped(0, cleanFlavor0, sizeof(cleanFlavor0));
    copyFlavorNameEscaped(1, cleanFlavor1, sizeof(cleanFlavor1));
    char metaJson[320];
    snprintf(metaJson, sizeof(metaJson),
             "{\"t\":\"meta\",\"name\":\"%s\",\"flavorNames\":[\"%s\",\"%s\"]}",
             cleanName, cleanFlavor0, cleanFlavor1);
    if (!wsSendText(metaJson)) return false;
  }

  if (doRekey) {
    uint8_t curTok[CLOUD_TOKEN_LEN] = {};
    uint8_t prevTok[CLOUD_TOKEN_LEN] = {};
    bool hasPrev = false;
    uint32_t tokSeq = 0;
    if (phoneTrustCloudTokens(curTok, prevTok, hasPrev, tokSeq)) {
      char newHex[CLOUD_TOKEN_LEN * 2 + 1];
      lan_policy::formatHexLower(curTok, CLOUD_TOKEN_LEN, newHex);
      char msg[128];
      snprintf(msg, sizeof(msg), "{\"t\":\"rekey\",\"newToken\":\"%s\"}", newHex);
      secureZero(newHex, sizeof(newHex));
      secureZero(curTok, sizeof(curTok));
      secureZero(prevTok, sizeof(prevTok));
      const bool sent = wsSendText(msg);
      secureZero(msg, sizeof(msg));
      if (!sent) return false;
      pendingRekeySeq = tokSeq;
      pendingRekeyAtMs = millis();
    } else {
      secureZero(curTok, sizeof(curTok));
      secureZero(prevTok, sizeof(prevTok));
    }
  }

  for (;;) {
    uint8_t keyId[LAN_KEY_ID_LEN] = {};
    bool haveKey = false;
    portENTER_CRITICAL(&ctrlMux);
    if (revokeKeyCount > 0) {
      memcpy(keyId, revokeKeyQueue[revokeKeyTail], LAN_KEY_ID_LEN);
      revokeKeyTail = static_cast<uint8_t>((revokeKeyTail + 1) % kRevokeKeyQueueCap);
      --revokeKeyCount;
      haveKey = true;
    }
    portEXIT_CRITICAL(&ctrlMux);
    if (!haveKey) break;

    char keyHex[LAN_KEY_ID_LEN * 2 + 1];
    lan_policy::formatHexLower(keyId, LAN_KEY_ID_LEN, keyHex);
    char msg[64];
    snprintf(msg, sizeof(msg), "{\"t\":\"revoke_phone\",\"keyId\":\"%s\"}", keyHex);
    if (!wsSendText(msg)) return false;
  }

  return true;
}

// ── Relay message dispatch (Core 0) ──────────────────────────────────────

void recordCloudTime(int64_t epoch, int16_t tzMin) {
  if (epoch < 1700000000LL) return;
  if (tzMin < -720 || tzMin > 840) tzMin = 0;
  portENTER_CRITICAL(&timeMux);
  cloudEpochSec = epoch;
  cloudTzMin = tzMin;
  cloudSampleMs = millis();
  cloudTimeValid = true;
  ++cloudTimeSeq;
  portEXIT_CRITICAL(&timeMux);
}

bool parseHexBytesExact(const char *hex, uint8_t *out, size_t outLen) {
  if (!hex || !out) return false;
  for (size_t i = 0; i < outLen; ++i) {
    auto nib = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
      if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
      return -1;
    };
    const int hi = nib(hex[i * 2]);
    const int lo = nib(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return hex[outLen * 2] == '\0';
}

void enqueuePendingRevokesSnapshot() {
  uint8_t pending[TRUST_MAX][LAN_KEY_ID_LEN] = {};
  const uint8_t n = phoneTrustPendingRevokes(pending, TRUST_MAX);
  if (n == 0) return;
  portENTER_CRITICAL(&ctrlMux);
  for (uint8_t i = 0; i < n; ++i) {
    bool dup = false;
    for (uint8_t j = 0; j < revokeKeyCount; ++j) {
      const uint8_t slot = static_cast<uint8_t>((revokeKeyTail + j) % kRevokeKeyQueueCap);
      if (memcmp(revokeKeyQueue[slot], pending[i], LAN_KEY_ID_LEN) == 0) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    if (revokeKeyCount >= kRevokeKeyQueueCap) {
      revokeKeyTail = static_cast<uint8_t>((revokeKeyTail + 1) % kRevokeKeyQueueCap);
      --revokeKeyCount;
    }
    memcpy(revokeKeyQueue[revokeKeyHead], pending[i], LAN_KEY_ID_LEN);
    revokeKeyHead = static_cast<uint8_t>((revokeKeyHead + 1) % kRevokeKeyQueueCap);
    ++revokeKeyCount;
  }
  portEXIT_CRITICAL(&ctrlMux);
}

void handleWsText(const char *msg, size_t len) {
  char type[24] = {};
  if (!jsonExtractString(msg, len, "t", type, sizeof(type))) return;

  if (strcmp(type, "challenge") == 0) {
    if (wsAuthed || !wsAwaitingChallenge || !ws) return;
    wsAwaitingChallenge = false;

    char nonceHex[40] = {};
    if (!jsonExtractString(msg, len, "nonce", nonceHex, sizeof(nonceHex)) ||
        !cloud_auth_policy::isLowerHexStr(nonceHex, cloud_auth_policy::kChallengeNonceHex)) {
      wsAuthFailed = true;
      return;
    }

    uint8_t unit[3] = {0, 0, 0};
    bool readyId = false;
    portENTER_CRITICAL(&idMux);
    readyId = idHave && lan_policy::unitIsSet(idUnit);
    if (readyId) memcpy(unit, idUnit, 3);
    portEXIT_CRITICAL(&idMux);
    if (!readyId) {
      wsAuthFailed = true;
      return;
    }

    // Clear any queued live rekey/meta before snapshotting: this auth frame
    // carries the newest token, optional prevToken, display name, and flavor names.
    portENTER_CRITICAL(&ctrlMux);
    rekeyPending = false;
    metaPending = false;
    portEXIT_CRITICAL(&ctrlMux);

    uint8_t token[CLOUD_TOKEN_LEN] = {};
    uint8_t prevToken[CLOUD_TOKEN_LEN] = {};
    bool hasPrevToken = false;
    uint32_t tokenSeq = 0;
    if (!phoneTrustCloudTokens(token, prevToken, hasPrevToken, tokenSeq)) {
      secureZero(token, sizeof(token));
      secureZero(prevToken, sizeof(prevToken));
      wsAuthFailed = true;
      return;
    }

    char unitHex[7];
    lan_policy::formatUnitHexUpper(unit, unitHex);
    char tokHex[CLOUD_TOKEN_LEN * 2 + 1];
    lan_policy::formatHexLower(token, CLOUD_TOKEN_LEN, tokHex);
    secureZero(token, sizeof(token));

    char prevTokHex[CLOUD_TOKEN_LEN * 2 + 1];
    if (hasPrevToken) {
      lan_policy::formatHexLower(prevToken, CLOUD_TOKEN_LEN, prevTokHex);
    } else {
      prevTokHex[0] = '\0';
    }
    secureZero(prevToken, sizeof(prevToken));

    uint8_t devPub[cloud_auth_policy::kEd25519PubLen] = {};
    uint8_t cert[cloud_auth_policy::kEd25519SigLen] = {};
    uint8_t sig[cloud_auth_policy::kEd25519SigLen] = {};
    const bool signedOk = cloudIdentitySignMachineAuth(
        nonceHex, unitHex, tokHex, hasPrevToken ? prevTokHex : "",
        devPub, cert, sig);
    if (!signedOk) {
      secureZero(tokHex, sizeof(tokHex));
      secureZero(prevTokHex, sizeof(prevTokHex));
      wsAuthFailed = true;
      return;
    }

    char devPubHex[cloud_auth_policy::kEd25519PubLen * 2 + 1];
    char certHex[cloud_auth_policy::kEd25519SigLen * 2 + 1];
    char sigHex[cloud_auth_policy::kEd25519SigLen * 2 + 1];
    lan_policy::formatHexLower(devPub, sizeof(devPub), devPubHex);
    lan_policy::formatHexLower(cert, sizeof(cert), certHex);
    lan_policy::formatHexLower(sig, sizeof(sig), sigHex);

    char cleanName[96];
    copyDisplayNameEscaped(cleanName, sizeof(cleanName));
    char cleanFlavor0[FLAVOR_NAME_MAX * 2 + 1];
    char cleanFlavor1[FLAVOR_NAME_MAX * 2 + 1];
    copyFlavorNameEscaped(0, cleanFlavor0, sizeof(cleanFlavor0));
    copyFlavorNameEscaped(1, cleanFlavor1, sizeof(cleanFlavor1));

    int n = 0;
    if (hasPrevToken) {
      n = snprintf(ws->authJson, sizeof(ws->authJson),
                   "{\"t\":\"auth\",\"role\":\"machine\",\"unit\":\"%s\",\"token\":\"%s\","
                   "\"prevToken\":\"%s\",\"devPub\":\"%s\",\"cert\":\"%s\",\"sig\":\"%s\","
                   "\"fw\":\"%s\",\"name\":\"%s\",\"flavorNames\":[\"%s\",\"%s\"]}",
                   unitHex, tokHex, prevTokHex, devPubHex, certHex, sigHex,
                   FW_VERSION, cleanName, cleanFlavor0, cleanFlavor1);
    } else {
      n = snprintf(ws->authJson, sizeof(ws->authJson),
                   "{\"t\":\"auth\",\"role\":\"machine\",\"unit\":\"%s\",\"token\":\"%s\","
                   "\"devPub\":\"%s\",\"cert\":\"%s\",\"sig\":\"%s\","
                   "\"fw\":\"%s\",\"name\":\"%s\",\"flavorNames\":[\"%s\",\"%s\"]}",
                   unitHex, tokHex, devPubHex, certHex, sigHex,
                   FW_VERSION, cleanName, cleanFlavor0, cleanFlavor1);
    }
    secureZero(tokHex, sizeof(tokHex));
    secureZero(prevTokHex, sizeof(prevTokHex));

    const bool sentAuth =
        (n > 0 && static_cast<size_t>(n) < sizeof(ws->authJson)) &&
        wsSendText(ws->authJson);
    secureZero(ws->authJson, sizeof(ws->authJson));
    if (!sentAuth) {
      wsAuthFailed = true;
      return;
    }

    authTokenSeq = tokenSeq;
    authSentPrevToken = hasPrevToken;
    return;
  }

  if (strcmp(type, "ok") == 0) {
    if (wsAwaitingChallenge) return;
    const bool freshAuth = !wsAuthed;
    wsAuthed = true;
    wsAuthedAtMs = millis();
    portENTER_CRITICAL(&ctrlMux);
    wsOnline = true;
    if (authTokenSeq != 0 && authTokenSeq > ackedTokenSeq) {
      ackedTokenSeq = authTokenSeq;
    }
    portEXIT_CRITICAL(&ctrlMux);
    authSentPrevToken = false;

    int64_t epoch = 0;
    int64_t tz = 0;
    if (jsonExtractInt64(msg, len, "epoch", epoch) &&
        jsonExtractInt64(msg, len, "tzMin", tz)) {
      recordCloudTime(epoch, static_cast<int16_t>(tz));
    }
    if (freshAuth) {
      enqueueActiveAlertsSnapshot();
      enqueuePendingRevokesSnapshot();
    }
    return;
  }

  if (strcmp(type, "revoke_ok") == 0) {
    char keyHex[LAN_KEY_ID_LEN * 2 + 2] = {};
    uint8_t keyId[LAN_KEY_ID_LEN] = {};
    if (jsonExtractString(msg, len, "keyId", keyHex, sizeof(keyHex)) &&
        parseHexBytesExact(keyHex, keyId, LAN_KEY_ID_LEN)) {
      portENTER_CRITICAL(&ctrlMux);
      if (ackedRevokeCount >= kRevokeKeyQueueCap) {
        ackedRevokeTail = static_cast<uint8_t>((ackedRevokeTail + 1) % kRevokeKeyQueueCap);
        --ackedRevokeCount;
      }
      memcpy(ackedRevokeQueue[ackedRevokeHead], keyId, LAN_KEY_ID_LEN);
      ackedRevokeHead = static_cast<uint8_t>((ackedRevokeHead + 1) % kRevokeKeyQueueCap);
      ++ackedRevokeCount;
      portEXIT_CRITICAL(&ctrlMux);
    }
    return;
  }

  if (strcmp(type, "rekey_ok") == 0) {
    if (pendingRekeySeq != 0) {
      const uint32_t seq = pendingRekeySeq;
      pendingRekeySeq = 0;
      portENTER_CRITICAL(&ctrlMux);
      if (seq > ackedTokenSeq) ackedTokenSeq = seq;
      portEXIT_CRITICAL(&ctrlMux);
    }
    return;
  }

  if (strcmp(type, "factory_reset_ok") == 0) {
    awaitingFactoryReset = false;
    portENTER_CRITICAL(&ctrlMux);
    factoryResetDone = true;
    factoryResetOk = true;
    portEXIT_CRITICAL(&ctrlMux);
    return;
  }

  if (strcmp(type, "time") == 0) {
    int64_t epoch = 0;
    int64_t tz = 0;
    if (jsonExtractInt64(msg, len, "epoch", epoch) &&
        jsonExtractInt64(msg, len, "tzMin", tz)) {
      recordCloudTime(epoch, static_cast<int16_t>(tz));
    }
    return;
  }

  if (strcmp(type, "ping") == 0) {
    wsSendText("{\"t\":\"pong\"}");
    return;
  }

  if (strcmp(type, "pong") == 0) {
    return;
  }

  if (!wsAuthed || !ws) return;

  if (strcmp(type, "open") == 0) {
    int64_t sid64 = 0;
    if (!jsonExtractInt64(msg, len, "sid", sid64)) return;
    if (sid64 < 1 || sid64 > CLOUD_MAX_LINKS) return;
    const uint8_t idx = static_cast<uint8_t>(sid64 - 1);
    CloudClient &c = ws->clients[idx];
    if (c.phase != Phase::EMPTY) {
      closeSlot(c, false);
    }
    resetClientSlot(c, idx);
    c.phase = Phase::HELLO;
    c.phaseStartMs = millis();
    c.lastRxMs = c.phaseStartMs;
    c.rxHave = 0;
    c.rxNeed = LAN_CLIENT_HELLO_LEN;
    return;
  }

  if (strcmp(type, "close") == 0) {
    int64_t sid64 = 0;
    if (!jsonExtractInt64(msg, len, "sid", sid64)) return;
    if (sid64 < 1 || sid64 > CLOUD_MAX_LINKS) return;
    const uint8_t idx = static_cast<uint8_t>(sid64 - 1);
    closeSlot(ws->clients[idx], false);
    return;
  }
}

void handleWsBinary(const uint8_t *msg, size_t len) {
  if (!wsAuthed || !ws || len < 2) return;
  const uint8_t sid = msg[0];
  if (sid < 1 || sid > CLOUD_MAX_LINKS) return;
  CloudClient &c = ws->clients[sid - 1];
  if (c.phase == Phase::EMPTY) {
    wsSendCloseSid(sid);
    return;
  }
  feedSlotBytes(c, msg + 1, len - 1);
}

// ── RFC 6455 incremental frame parser (Core 0) ───────────────────────────

bool processWsRxBuffer() {
  if (!ws || !tlsConn) return false;

  for (;;) {
    if (ws->wsRxRawLen < 2) return true;

    const uint8_t b0 = ws->wsRxRaw[0];
    const uint8_t b1 = ws->wsRxRaw[1];
    const bool fin = (b0 & 0x80u) != 0;
    const uint8_t opcode = static_cast<uint8_t>(b0 & 0x0Fu);
    const bool masked = (b1 & 0x80u) != 0;
    const uint8_t len7 = static_cast<uint8_t>(b1 & 0x7Fu);

    size_t hdrLen = 2;
    uint64_t payLen64 = len7;
    if (len7 == 126) {
      if (ws->wsRxRawLen < 4) return true;
      payLen64 = (static_cast<uint64_t>(ws->wsRxRaw[2]) << 8) |
                 static_cast<uint64_t>(ws->wsRxRaw[3]);
      hdrLen = 4;
    } else if (len7 == 127) {
      if (ws->wsRxRawLen < 10) return true;
      payLen64 = 0;
      for (int i = 0; i < 8; ++i) {
        payLen64 = (payLen64 << 8) | static_cast<uint64_t>(ws->wsRxRaw[2 + i]);
      }
      hdrLen = 10;
    }

    uint8_t maskKey[4] = {0, 0, 0, 0};
    if (masked) {
      if (ws->wsRxRawLen < hdrLen + 4) return true;
      memcpy(maskKey, ws->wsRxRaw + hdrLen, 4);
      hdrLen += 4;
    }

    if (payLen64 > kWsMsgCap || hdrLen + payLen64 > kWsRxRawCap) {
      return false;  // oversized frame; drop and reconnect
    }
    const size_t payLen = static_cast<size_t>(payLen64);
    const size_t frameTotal = hdrLen + payLen;
    if (ws->wsRxRawLen < frameTotal) return true;

    const bool isControl = (opcode & 0x08u) != 0;
    if (!isControl && (opcode == kWsOpBinary || (opcode == kWsOpCont && ws->wsFragOpcode == kWsOpBinary))) {
      // Hold back binary HSML dispatch if ble_link's RX ring is nearly full.
      if (bleLinkRxSpace() < 2) return true;
    }

    uint8_t *payload = ws->wsRxRaw + hdrLen;
    if (masked) {
      for (size_t i = 0; i < payLen; ++i) {
        payload[i] = static_cast<uint8_t>(payload[i] ^ maskKey[i & 3u]);
      }
    }

    if (isControl) {
      uint8_t ctrlCopy[125];
      const size_t ctrlLen = payLen <= sizeof(ctrlCopy) ? payLen : sizeof(ctrlCopy);
      if (ctrlLen > 0) memcpy(ctrlCopy, payload, ctrlLen);

      const size_t rem = ws->wsRxRawLen - frameTotal;
      if (rem > 0) memmove(ws->wsRxRaw, ws->wsRxRaw + frameTotal, rem);
      ws->wsRxRawLen = rem;

      if (opcode == kWsOpPing) {
        if (!wsSendFrame(kWsOpPong, ctrlCopy, ctrlLen)) return false;
      } else if (opcode == kWsOpClose) {
        lastWsCloseCode = (ctrlLen >= 2)
            ? static_cast<uint16_t>((static_cast<uint16_t>(ctrlCopy[0]) << 8) | ctrlCopy[1])
            : 0;
        wsSendFrame(kWsOpClose, nullptr, 0);
        return false;
      }
      // Pong: lastWsRxMs already updated on read.
      continue;
    }

    // Data frame (Text / Binary / Continuation).
    if (opcode == kWsOpText || opcode == kWsOpBinary) {
      ws->wsFragOpcode = opcode;
      ws->wsMsgLen = 0;
      ws->wsFragActive = !fin;
    } else if (opcode == kWsOpCont) {
      if (!ws->wsFragActive) return false;
    } else {
      return false;
    }

    if (ws->wsMsgLen + payLen > kWsMsgCap) return false;
    if (payLen > 0) {
      memcpy(ws->wsMsgBuf + ws->wsMsgLen, payload, payLen);
      ws->wsMsgLen += payLen;
    }

    const size_t rem = ws->wsRxRawLen - frameTotal;
    if (rem > 0) memmove(ws->wsRxRaw, ws->wsRxRaw + frameTotal, rem);
    ws->wsRxRawLen = rem;

    if (fin) {
      const uint8_t doneOp = ws->wsFragOpcode;
      const size_t doneLen = ws->wsMsgLen;
      ws->wsMsgLen = 0;
      ws->wsFragActive = false;

      if (doneOp == kWsOpText) {
        handleWsText(reinterpret_cast<const char *>(ws->wsMsgBuf), doneLen);
      } else if (doneOp == kWsOpBinary) {
        handleWsBinary(ws->wsMsgBuf, doneLen);
      }
    }
  }
}

bool readFromTlsOnce() {
  if (!ws || !tlsConn) return false;
  if (ws->wsRxRawLen >= kWsRxRawCap) return true;
  if (bleLinkRxSpace() < 2 && ws->wsRxRawLen > 0) return true;

  const ssize_t n = esp_tls_conn_read(
      tlsConn, ws->wsRxRaw + ws->wsRxRawLen, kWsRxRawCap - ws->wsRxRawLen);
  if (n > 0) {
    ws->wsRxRawLen += static_cast<size_t>(n);
    lastWsRxMs = millis();
    return true;
  }
  if (n == 0) {
    return false;  // peer closed cleanly
  }
  if (n == ESP_TLS_ERR_SSL_WANT_READ || n == ESP_TLS_ERR_SSL_WANT_WRITE) {
    return true;
  }
  return false;
}

// ── Connection setup & teardown (Core 0) ─────────────────────────────────

void closeWsConnection() {
  closeAllSlots(false);
  wsAuthed = false;
  wsAwaitingChallenge = false;
  wsAuthFailed = false;
  wsAuthedAtMs = 0;
  tlsSockFd = -1;
  authTokenSeq = 0;
  authSentPrevToken = false;
  pendingRekeySeq = 0;
  pendingRekeyAtMs = 0;

  const bool wasWaitingReset = awaitingFactoryReset;
  awaitingFactoryReset = false;

  portENTER_CRITICAL(&ctrlMux);
  wsOnline = false;
  if (wasWaitingReset || factoryResetPending) {
    factoryResetPending = false;
    factoryResetDone = true;
    factoryResetOk = false;
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (ws) {
    ws->wsRxRawLen = 0;
    ws->wsMsgLen = 0;
    ws->wsFragActive = false;
  }

  if (tlsConn) {
    esp_tls_conn_destroy(tlsConn);
    tlsConn = nullptr;
  }

  portENTER_CRITICAL(&ctrlMux);
  tlsActive = false;
  portEXIT_CRITICAL(&ctrlMux);
}

bool headerLineHasAccept(const char *headers, size_t len, const char *expected) {
  const char *p = headers;
  const char *end = headers + len;
  while (p < end) {
    const char *eol = static_cast<const char *>(memchr(p, '\n', static_cast<size_t>(end - p)));
    const char *lineEnd = eol ? eol : end;
    size_t lineLen = static_cast<size_t>(lineEnd - p);
    if (lineLen > 0 && p[lineLen - 1] == '\r') --lineLen;

    static const char kName[] = "sec-websocket-accept:";
    const size_t kNameLen = sizeof(kName) - 1;
    if (lineLen >= kNameLen) {
      bool matchName = true;
      for (size_t i = 0; i < kNameLen; ++i) {
        if (tolower(static_cast<unsigned char>(p[i])) != kName[i]) {
          matchName = false;
          break;
        }
      }
      if (matchName) {
        size_t v = kNameLen;
        while (v < lineLen && (p[v] == ' ' || p[v] == '\t')) ++v;
        size_t vEnd = lineLen;
        while (vEnd > v && (p[vEnd - 1] == ' ' || p[vEnd - 1] == '\t')) --vEnd;
        const size_t expLen = strlen(expected);
        if ((vEnd - v) == expLen && memcmp(p + v, expected, expLen) == 0) {
          return true;
        }
      }
    }
    p = eol ? (eol + 1) : end;
  }
  return false;
}

bool openWsConnection() {
  if (!ws) return false;
  if (!cloudIdentityIsProvisioned()) return false;

  bool readyId = false;
  portENTER_CRITICAL(&idMux);
  readyId = idHave && lan_policy::unitIsSet(idUnit);
  portEXIT_CRITICAL(&idMux);
  if (!readyId) return false;

  lastWsCloseCode = 0;

  // Mark TLS active BEFORE esp_tls_init() so cloudLinkPauseSync() waits until
  // esp_tls_conn_destroy() has returned its ~40 KB internal DRAM.
  portENTER_CRITICAL(&ctrlMux);
  if (stopRequested || pauseRequested || !wantRun) {
    portEXIT_CRITICAL(&ctrlMux);
    return false;
  }
  tlsActive = true;
  portEXIT_CRITICAL(&ctrlMux);

  esp_tls_t *tls = esp_tls_init();
  if (!tls) {
    closeWsConnection();
    return false;
  }
  tlsConn = tls;

  tls_keep_alive_cfg_t ka{};
  ka.keep_alive_enable = true;
  ka.keep_alive_idle = 15;
  ka.keep_alive_interval = 5;
  ka.keep_alive_count = 3;

  esp_tls_cfg_t cfg{};
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.timeout_ms = static_cast<int>(kConnectTimeoutMs);
  cfg.non_block = true;
  cfg.keep_alive_cfg = &ka;

  const uint32_t tConnect = millis();
  int connRc = 0;
  while (connRc == 0) {
    if (shouldYieldTls() || millis() - tConnect >= kConnectTimeoutMs) {
      closeWsConnection();
      return false;
    }
    connRc = esp_tls_conn_new_async(kCloudHost, static_cast<int>(strlen(kCloudHost)),
                                    kCloudPort, &cfg, tlsConn);
    if (connRc == 0) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(15));
    }
  }
  if (connRc != 1) {
    closeWsConnection();
    return false;
  }

  int fd = -1;
  if (esp_tls_get_conn_sockfd(tlsConn, &fd) == ESP_OK && fd >= 0) {
    tlsSockFd = fd;
    const int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  }

  // RFC 6455 Sec-WebSocket-Key & expected Sec-WebSocket-Accept.
  uint8_t keyRaw[16];
  esp_fill_random(keyRaw, sizeof(keyRaw));
  unsigned char keyB64[32] = {};
  size_t keyB64Len = 0;
  mbedtls_base64_encode(keyB64, sizeof(keyB64) - 1, &keyB64Len, keyRaw, sizeof(keyRaw));
  keyB64[keyB64Len] = '\0';

  char acceptInput[96];
  snprintf(acceptInput, sizeof(acceptInput), "%s%s",
           reinterpret_cast<const char *>(keyB64), kWsAcceptGuid);
  uint8_t sha1Out[20];
  mbedtls_sha1(reinterpret_cast<const unsigned char *>(acceptInput),
               strlen(acceptInput), sha1Out);
  unsigned char expectedAccept[36] = {};
  size_t expectedAcceptLen = 0;
  mbedtls_base64_encode(expectedAccept, sizeof(expectedAccept) - 1, &expectedAcceptLen,
                        sha1Out, sizeof(sha1Out));
  expectedAccept[expectedAcceptLen] = '\0';

  {
    char req[320];
    const int reqLen = snprintf(
        req, sizeof(req),
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: %s\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "\r\n",
        kCloudPath, kCloudHost, reinterpret_cast<const char *>(keyB64));
    if (reqLen <= 0 || !tlsWriteAll(reinterpret_cast<const uint8_t *>(req), static_cast<size_t>(reqLen))) {
      closeWsConnection();
      return false;
    }
  }

  // Read HTTP 101 Switching Protocols response, preserving any trailing WS bytes.
  ws->wsRxRawLen = 0;
  const uint32_t tUpgrade = millis();
  size_t hdrEnd = 0;
  while (hdrEnd == 0) {
    if (shouldYieldTls() || millis() - tUpgrade >= kUpgradeTimeoutMs) {
      closeWsConnection();
      return false;
    }
    if (ws->wsRxRawLen < kWsRxRawCap) {
      const ssize_t n = esp_tls_conn_read(
          tlsConn, ws->wsRxRaw + ws->wsRxRawLen, kWsRxRawCap - ws->wsRxRawLen);
      if (n > 0) {
        ws->wsRxRawLen += static_cast<size_t>(n);
        for (size_t i = 0; i + 3 < ws->wsRxRawLen; ++i) {
          if (ws->wsRxRaw[i] == '\r' && ws->wsRxRaw[i + 1] == '\n' &&
              ws->wsRxRaw[i + 2] == '\r' && ws->wsRxRaw[i + 3] == '\n') {
            hdrEnd = i + 4;
            break;
          }
        }
        continue;
      }
      if (n == 0 || (n < 0 && n != ESP_TLS_ERR_SSL_WANT_READ && n != ESP_TLS_ERR_SSL_WANT_WRITE)) {
        closeWsConnection();
        return false;
      }
    } else {
      closeWsConnection();
      return false;
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
  }

  const char *hdrStr = reinterpret_cast<const char *>(ws->wsRxRaw);
  const bool status101 = (hdrEnd >= 12) &&
                         (memcmp(hdrStr, "HTTP/1.1 101", 12) == 0 ||
                          memcmp(hdrStr, "HTTP/1.0 101", 12) == 0);
  const bool acceptOk = status101 &&
                        headerLineHasAccept(hdrStr, hdrEnd,
                                            reinterpret_cast<const char *>(expectedAccept));
  if (!acceptOk) {
    closeWsConnection();
    return false;
  }

  const size_t extra = ws->wsRxRawLen - hdrEnd;
  if (extra > 0) memmove(ws->wsRxRaw, ws->wsRxRaw + hdrEnd, extra);
  ws->wsRxRawLen = extra;
  ws->wsMsgLen = 0;
  ws->wsFragActive = false;

  // Step 1 of Ed25519 challenge-response machine auth: request a fresh nonce.
  if (!wsSendText("{\"t\":\"hello\",\"role\":\"machine\"}")) {
    closeWsConnection();
    return false;
  }

  const uint32_t now = millis();
  wsAuthed = false;
  wsAwaitingChallenge = true;
  wsAuthFailed = false;
  wsAuthedAtMs = now;
  authTokenSeq = 0;
  authSentPrevToken = false;
  lastWsRxMs = now;
  lastWsTxMs = now;
  lastPingMs = now;
  return true;
}

bool serviceWsOnce() {
  if (!tlsConn || !ws) return false;

  // Drain control requests (revocations, rekey, factory reset), HSML frames, and alerts.
  if (!drainControlTx()) return false;
  if (!drainAllSlotsTx()) return false;
  if (!drainAlertsTx()) return false;

  // Parse any already-buffered WS bytes.
  if (ws->wsRxRawLen > 0) {
    if (!processWsRxBuffer()) return false;
  }

  // If mbedTLS already decrypted bytes into its record buffer, read immediately.
  if (esp_tls_get_bytes_avail(tlsConn) > 0) {
    if (!readFromTlsOnce()) return false;
    if (!processWsRxBuffer()) return false;
  } else if (tlsSockFd >= 0) {
    const bool hasPendingTx = anyControlPending() || anySlotTxPending() || anyAlertPending();
    if (!hasPendingTx) {
      fd_set readfds;
      fd_set errfds;
      FD_ZERO(&readfds);
      FD_ZERO(&errfds);
      if (bleLinkRxSpace() >= 2 || ws->wsRxRawLen == 0) {
        FD_SET(tlsSockFd, &readfds);
      }
      FD_SET(tlsSockFd, &errfds);

      bool anySlot = !wsAuthed || pendingRekeySeq != 0 || awaitingFactoryReset;
      for (uint8_t i = 0; i < CLOUD_MAX_LINKS && !anySlot; ++i) {
        if (ws->clients[i].phase != Phase::EMPTY) anySlot = true;
      }
      timeval tv{};
      tv.tv_sec = 0;
      tv.tv_usec = anySlot ? kSelectActiveUs : kSelectIdleUs;

      const int ready = select(tlsSockFd + 1, &readfds, nullptr, &errfds, &tv);
      if (ready > 0) {
        if (FD_ISSET(tlsSockFd, &errfds)) return false;
        if (FD_ISSET(tlsSockFd, &readfds)) {
          if (!readFromTlsOnce()) return false;
          if (!processWsRxBuffer()) return false;
        }
      }
    }
  } else {
    if (!readFromTlsOnce()) return false;
    if (!processWsRxBuffer()) return false;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
  }

  const uint32_t now = millis();

  if (wsAuthFailed) {
    return false;
  }
  if (!wsAuthed && now - wsAuthedAtMs >= kAuthTimeoutMs) {
    return false;
  }
  if (pendingRekeySeq != 0 && now - pendingRekeyAtMs >= kRekeyAckTimeoutMs) {
    pendingRekeySeq = 0;
    return false;  // reconnect and rekey via auth prevToken
  }
  if (now - lastWsRxMs >= kWsDeadTimeoutMs) {
    return false;
  }
  if (wsAuthed && now - lastWsTxMs >= kWsPingIntervalMs && now - lastPingMs >= kWsPingIntervalMs) {
    lastPingMs = now;
    if (!wsSendText("{\"t\":\"ping\"}")) return false;
  }

  // Enforce per-slot handshake & idle timeouts.
  for (uint8_t i = 0; i < CLOUD_MAX_LINKS; ++i) {
    CloudClient &c = ws->clients[i];
    if (c.phase == Phase::EMPTY) continue;
    if (c.phase == Phase::HELLO || c.phase == Phase::CLIENT_AUTH) {
      if (now - c.phaseStartMs >= kHandshakeTimeoutMs) {
        closeSlot(c, true);
      }
    } else if (c.phase == Phase::OPEN) {
      if (now - c.lastRxMs >= kIdleTimeoutMs) {
        closeSlot(c, true);
      }
    }
  }
  return true;
}

void cloudTaskFn(void *) {
  uint8_t backoffIdx = 0;
  uint32_t nextAttemptAtMs = 0;

  for (;;) {
    bool shouldStop = false;
    bool shouldPause = false;
    bool forceNow = false;

    portENTER_CRITICAL(&ctrlMux);
    shouldStop = stopRequested || !wantRun;
    shouldPause = pauseRequested;
    forceNow = reconnectNow;
    reconnectNow = false;
    portEXIT_CRITICAL(&ctrlMux);

    if (shouldStop || shouldPause) {
      closeWsConnection();
      bool stayIdle = false;
      portENTER_CRITICAL(&ctrlMux);
      if (stopRequested || !wantRun) {
        stopRequested = false;
        stopped = true;
        stayIdle = !wantRun;
      } else if (pauseRequested) {
        stayIdle = true;
      }
      portEXIT_CRITICAL(&ctrlMux);
      backoffIdx = 0;
      nextAttemptAtMs = 0;
      if (stayIdle) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));
      }
      continue;
    }

    if (forceNow) {
      backoffIdx = 0;
      nextAttemptAtMs = 0;
    }

    if (!tlsConn) {
      const uint32_t now = millis();
      if (nextAttemptAtMs != 0 && static_cast<int32_t>(nextAttemptAtMs - now) > 0) {
        const uint32_t rem = nextAttemptAtMs - now;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(rem > 200 ? 200 : rem));
        continue;
      }

      // Wait until unit identity and factory Ed25519 certificate are present
      // before burning a TLS handshake.
      bool haveId = false;
      portENTER_CRITICAL(&idMux);
      haveId = idHave && lan_policy::unitIsSet(idUnit);
      portEXIT_CRITICAL(&idMux);
      if (!haveId || !cloudIdentityIsProvisioned()) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250));
        continue;
      }

      if (!openWsConnection()) {
        const uint32_t delayMs = kBackoffTableMs[backoffIdx < 4 ? backoffIdx : 3];
        if (backoffIdx < 3) ++backoffIdx;
        nextAttemptAtMs = millis() + delayMs;
        continue;
      }
    }

    if (!serviceWsOnce()) {
      const bool wasAuthed = wsAuthed;
      const uint16_t closeCode = lastWsCloseCode;
      lastWsCloseCode = 0;
      closeWsConnection();
      if (closeCode == 1012 || closeCode == 1001) {
        backoffIdx = 0;
        const uint32_t jitterMs = 1000u + (esp_random() % 2000u);
        nextAttemptAtMs = millis() + jitterMs;
      } else {
        if (wasAuthed) backoffIdx = 0;
        const uint32_t delayMs = kBackoffTableMs[backoffIdx < 4 ? backoffIdx : 3];
        if (backoffIdx < 3) ++backoffIdx;
        nextAttemptAtMs = millis() + delayMs;
      }
    } else if (wsAuthed) {
      backoffIdx = 0;
    }
  }
}

bool ensureTaskStarted() {
  bool shouldCreate = false;
  bool alreadyUp = false;

  portENTER_CRITICAL(&ctrlMux);
  if (taskHandle != nullptr) {
    alreadyUp = true;
  } else if (!taskStarting) {
    taskStarting = true;
    shouldCreate = true;
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (alreadyUp) return true;
  if (!shouldCreate) {
    for (uint8_t i = 0; i < 50; ++i) {
      bool done = false;
      bool up = false;
      portENTER_CRITICAL(&ctrlMux);
      done = !taskStarting;
      up = (taskHandle != nullptr);
      portEXIT_CRITICAL(&ctrlMux);
      if (done) return up;
      vTaskDelay(1);
    }
    return false;
  }

  TaskHandle_t handle = nullptr;
  BaseType_t ok = xTaskCreatePinnedToCoreWithCaps(
      cloudTaskFn, "cloudlink", kTaskStackBytes, nullptr, kTaskPriority,
      &handle, kTaskCore, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ok != pdPASS || handle == nullptr) {
    ok = xTaskCreatePinnedToCore(
        cloudTaskFn, "cloudlink", kTaskStackBytes, nullptr, kTaskPriority,
        &handle, kTaskCore);
  }

  portENTER_CRITICAL(&ctrlMux);
  if (ok == pdPASS && handle != nullptr) {
    taskHandle = handle;
  }
  taskStarting = false;
  portEXIT_CRITICAL(&ctrlMux);

  return ok == pdPASS && handle != nullptr;
}

}  // namespace

void cloudLinkStart(uint32_t ip) {
  if (ip == 0) return;
  if (!ensureWorkspaceAllocated()) return;

  portENTER_CRITICAL(&ctrlMux);
  wantRun = true;
  stopRequested = false;
  stopped = false;
  reconnectNow = true;
  portEXIT_CRITICAL(&ctrlMux);

  if (!ensureTaskStarted()) {
    portENTER_CRITICAL(&ctrlMux);
    wantRun = false;
    stopped = true;
    portEXIT_CRITICAL(&ctrlMux);
    return;
  }
  wakeTask();
}

void cloudLinkStopSync(uint32_t timeoutMs) {
  TaskHandle_t h = nullptr;
  bool alreadyStopped = false;
  bool starting = false;

  portENTER_CRITICAL(&ctrlMux);
  wantRun = false;
  stopRequested = true;
  h = taskHandle;
  starting = taskStarting;
  if (h == nullptr && !starting) {
    stopRequested = false;
    stopped = true;
    tlsActive = false;
    alreadyStopped = true;
  } else {
    alreadyStopped = stopped && !tlsActive;
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (alreadyStopped) return;
  if (h) xTaskNotifyGive(h);

  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    bool done = false;
    portENTER_CRITICAL(&ctrlMux);
    done = (stopped && !tlsActive) || (taskHandle == nullptr && !taskStarting);
    if (!h && taskHandle != nullptr) h = taskHandle;
    portEXIT_CRITICAL(&ctrlMux);
    if (done) return;
    if (h) xTaskNotifyGive(h);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void cloudLinkPauseSync(bool pause, uint32_t timeoutMs) {
  TaskHandle_t h = nullptr;
  bool alreadyFree = false;

  portENTER_CRITICAL(&ctrlMux);
  pauseRequested = pause;
  if (!pause) {
    reconnectNow = true;
  }
  h = taskHandle;
  alreadyFree = !tlsActive;
  portEXIT_CRITICAL(&ctrlMux);

  if (h) xTaskNotifyGive(h);
  if (!pause || alreadyFree) return;

  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    bool freed = false;
    portENTER_CRITICAL(&ctrlMux);
    freed = !tlsActive;
    if (!h && taskHandle != nullptr) h = taskHandle;
    portEXIT_CRITICAL(&ctrlMux);
    if (freed) return;
    if (h) xTaskNotifyGive(h);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void cloudLinkFlushTxSync(uint32_t timeoutMs) {
  if (!cloudLinkConnected() || !anySlotTxPending()) return;
  wakeTask();
  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (!cloudLinkConnected() || !anySlotTxPending()) return;
    wakeTask();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void cloudLinkCloseAllPhones() {
  portENTER_CRITICAL(&ctrlMux);
  closeAllPhonesPending = true;
  closePhoneCount = 0;
  portEXIT_CRITICAL(&ctrlMux);
  wakeTask();
}

void cloudLinkClosePhone(const PhoneId &id) {
  portENTER_CRITICAL(&ctrlMux);
  if (!closeAllPhonesPending) {
    if (closePhoneCount < kClosePhoneQueueCap) {
      closePhoneQueue[closePhoneCount++] = id;
    } else {
      closeAllPhonesPending = true;
      closePhoneCount = 0;
    }
  }
  portEXIT_CRITICAL(&ctrlMux);
  wakeTask();
}

void cloudLinkRequestRekey() {
  portENTER_CRITICAL(&ctrlMux);
  rekeyPending = true;
  if (!wsOnline) reconnectNow = true;
  portEXIT_CRITICAL(&ctrlMux);
  wakeTask();
}

void cloudLinkRevokePhone(const uint8_t keyId[LAN_KEY_ID_LEN]) {
  if (!keyId) return;
  portENTER_CRITICAL(&ctrlMux);
  if (revokeKeyCount >= kRevokeKeyQueueCap) {
    revokeKeyTail = static_cast<uint8_t>((revokeKeyTail + 1) % kRevokeKeyQueueCap);
    --revokeKeyCount;
  }
  memcpy(revokeKeyQueue[revokeKeyHead], keyId, LAN_KEY_ID_LEN);
  revokeKeyHead = static_cast<uint8_t>((revokeKeyHead + 1) % kRevokeKeyQueueCap);
  ++revokeKeyCount;
  portEXIT_CRITICAL(&ctrlMux);
  wakeTask();
}

bool cloudLinkRequestFactoryReset() {
  bool online = false;
  portENTER_CRITICAL(&ctrlMux);
  online = wsOnline;
  if (online) {
    factoryResetPending = true;
    factoryResetDone = false;
    factoryResetOk = false;
  } else {
    factoryResetPending = false;
    factoryResetDone = true;
    factoryResetOk = false;
  }
  portEXIT_CRITICAL(&ctrlMux);
  if (online) wakeTask();
  return online;
}

bool cloudLinkFactoryResetResult(bool &outDone, bool &outOk) {
  portENTER_CRITICAL(&ctrlMux);
  outDone = factoryResetDone;
  outOk = factoryResetOk;
  portEXIT_CRITICAL(&ctrlMux);
  return outDone;
}

void cloudLinkOnFlavorName(uint8_t ch, const char *name) {
  if (ch >= 2) return;
  char clean[FLAVOR_NAME_MAX + 1] = {};
  if (name && name[0]) {
    strncpy(clean, name, FLAVOR_NAME_MAX);
    clean[FLAVOR_NAME_MAX] = '\0';
  }
  bool changed = false;
  portENTER_CRITICAL(&idMux);
  if (strcmp(idFlavorNames[ch], clean) != 0) {
    memcpy(idFlavorNames[ch], clean, sizeof(idFlavorNames[ch]));
    changed = true;
  }
  portEXIT_CRITICAL(&idMux);
  if (changed && cloudLinkConnected()) {
    portENTER_CRITICAL(&ctrlMux);
    metaPending = true;
    portEXIT_CRITICAL(&ctrlMux);
    wakeTask();
  }
}

bool cloudLinkLocalTime(RtcSetPayload &out) {
  bool haveTime = false;
  int64_t epochSample = 0;
  int16_t tzSample = 0;
  uint32_t sampleMs = 0;

  portENTER_CRITICAL(&timeMux);
  haveTime = cloudTimeValid;
  epochSample = cloudEpochSec;
  tzSample = cloudTzMin;
  sampleMs = cloudSampleMs;
  portEXIT_CRITICAL(&timeMux);

  if (!haveTime) return false;
  const int64_t curEpoch =
      epochSample + static_cast<int64_t>((millis() - sampleMs) / 1000u);
  return alert_policy::utcEpochToCivilLocal(curEpoch, tzSample, out);
}

void cloudLinkUpdateIdentity(const uint8_t unit[3], uint8_t model, const char *displayName) {
  if (!unit) return;
  char cleanName[kDisplayNameCap] = {};
  if (displayName && displayName[0]) {
    strncpy(cleanName, displayName, sizeof(cleanName) - 1);
  }
  const bool validUnit = lan_policy::unitIsSet(unit);

  bool becameReady = false;
  bool nameChanged = false;
  portENTER_CRITICAL(&idMux);
  const bool wasReady = idHave && lan_policy::unitIsSet(idUnit);
  nameChanged = (strcmp(idDisplayName, cleanName) != 0);
  idHave = validUnit;
  memcpy(idUnit, unit, 3);
  idModel = model;
  memcpy(idDisplayName, cleanName, sizeof(idDisplayName));
  becameReady = !wasReady && validUnit;
  portEXIT_CRITICAL(&idMux);

  if (nameChanged && cloudLinkConnected()) {
    portENTER_CRITICAL(&ctrlMux);
    metaPending = true;
    portEXIT_CRITICAL(&ctrlMux);
    wakeTask();
  } else if (becameReady) {
    wakeTask();
  }
}

void cloudLinkNotifyProvisioned() {
  portENTER_CRITICAL(&ctrlMux);
  reconnectNow = true;
  portEXIT_CRITICAL(&ctrlMux);
  wakeTask();
}

bool cloudLinkSend(uint16_t handle, uint32_t gen, const uint8_t *frame, uint16_t frameLen) {
  if (!lan_policy::isCloudHandle(handle) || !frame ||
      frameLen < 3 || frameLen > LAN_MAX_FRAME) {
    return false;
  }
  const size_t idx = static_cast<size_t>(handle - CLOUD_HANDLE_BASE);
  if (idx >= CLOUD_MAX_LINKS) return false;

  bool ok = false;
  portENTER_CRITICAL(&txMux);
  if (ws != nullptr) {
    CloudClient &c = ws->clients[idx];
    if (c.txOpen && c.txGen == gen && c.txCount < kTxQueueSlots) {
      TxFrame &slot = c.txRing[c.txHead];
      slot.len = frameLen;
      memcpy(slot.data, frame, frameLen);
      c.txHead = static_cast<uint8_t>((c.txHead + 1) % kTxQueueSlots);
      ++c.txCount;
      ok = true;
    }
  }
  portEXIT_CRITICAL(&txMux);

  if (ok) wakeTask();
  return ok;
}

void cloudLinkOnTelemetry(const CloudTelemetryPayload &t) {
  const uint32_t now = millis();
  const alert_policy::AlertEvalResult r = alertTracker.evaluate(t, now);

  portENTER_CRITICAL(&alertMux);
  activeAlertMask = r.activeMask;
  portEXIT_CRITICAL(&alertMux);

  bool queuedAny = false;
  for (uint8_t i = 0; i < alert_policy::ALERT_COUNT; ++i) {
    const uint8_t bit = static_cast<uint8_t>(1u << i);
    if ((r.newlyActiveMask & bit) != 0) {
      enqueueAlertEvent(i, true);
      queuedAny = true;
    } else if ((r.newlyClearedMask & bit) != 0) {
      enqueueAlertEvent(i, false);
      queuedAny = true;
    }
  }
  if (queuedAny) wakeTask();

  sawTelemetry = true;
  lastMainRtcValid = (t.rtcFlags & 0x01u) != 0;
}

void cloudLinkService() {
  // 0. Clear persisted prevtok on Core 1 once Core 0 confirms server accepted auth/rekey.
  uint32_t ackSeq = 0;
  portENTER_CRITICAL(&ctrlMux);
  ackSeq = ackedTokenSeq;
  ackedTokenSeq = 0;
  portEXIT_CRITICAL(&ctrlMux);
  if (ackSeq != 0) {
    phoneTrustClearPrevCloudTokenIfSeq(ackSeq);
  }
  for (;;) {
    uint8_t ackKey[LAN_KEY_ID_LEN] = {};
    bool haveAck = false;
    portENTER_CRITICAL(&ctrlMux);
    if (ackedRevokeCount > 0) {
      memcpy(ackKey, ackedRevokeQueue[ackedRevokeTail], LAN_KEY_ID_LEN);
      ackedRevokeTail = static_cast<uint8_t>((ackedRevokeTail + 1) % kRevokeKeyQueueCap);
      --ackedRevokeCount;
      haveAck = true;
    }
    portEXIT_CRITICAL(&ctrlMux);
    if (!haveAck) break;
    phoneTrustAckRevoke(ackKey);
  }

  BaseLinkStatus link{};
  baseLinkReadStatus(link);
  const bool connChanged = (link.connectionGeneration != lastBaseConnGen);
  if (connChanged) {
    lastBaseConnGen = link.connectionGeneration;
    sentCloudStatus = false;
  }

  // 1. Drain any pending cloud UTC + timezone sync -> DS3231 RTC on main board.
  bool haveTime = false;
  int64_t epochSample = 0;
  int16_t tzSample = 0;
  uint32_t sampleMs = 0;
  uint32_t seq = 0;

  portENTER_CRITICAL(&timeMux);
  haveTime = cloudTimeValid;
  epochSample = cloudEpochSec;
  tzSample = cloudTzMin;
  sampleMs = cloudSampleMs;
  seq = cloudTimeSeq;
  portEXIT_CRITICAL(&timeMux);

  const uint32_t nowMs = millis();
  if (haveTime) {
    if (seq != seenTimeSeq) {
      seenTimeSeq = seq;
      if (!rtcSyncedFlag || tzSample != lastSyncedTzMin) {
        rtcSendPending = true;
      } else {
        const int64_t extrapolated =
            lastSyncedEpoch + static_cast<int64_t>((nowMs - lastSyncedAtMs) / 1000u);
        const int64_t diff = epochSample - extrapolated;
        if (diff > 60 || diff < -60) {
          rtcSendPending = true;
        }
      }
    }
    if (connChanged && link.connected) {
      rtcSendPending = true;
    } else if (sawTelemetry && !lastMainRtcValid && link.connected &&
               (nowMs - lastRtcAttemptMs >= kRtcUnsyncRetryMs)) {
      rtcSendPending = true;
    }

    if (rtcSendPending && link.connected) {
      const int64_t curEpoch =
          epochSample + static_cast<int64_t>((nowMs - sampleMs) / 1000u);
      RtcSetPayload rtc{};
      if (alert_policy::utcEpochToCivilLocal(curEpoch, tzSample, rtc)) {
        lastRtcAttemptMs = nowMs;
        if (baseLinkSendRtcSet(rtc)) {
          rtcSendPending = false;
          lastSyncedEpoch = curEpoch;
          lastSyncedAtMs = nowMs;
          lastSyncedTzMin = tzSample;
          portENTER_CRITICAL(&timeMux);
          rtcSyncedFlag = true;
          portEXIT_CRITICAL(&timeMux);
        }
      } else {
        rtcSendPending = false;
      }
    }
  }

  // 2. Push MSG_CLOUD_STATUS over J3 whenever connectivity, update availability,
  //    RTC sync state, or active cloud phone count moves (or on J3 reconnect).
  if (link.connected) {
    CloudStatusPayload st{};
    if (cloudLinkConnected())         st.flags |= CLOUD_ST_F_CONNECTED;
    if (cloudOtaUpdateAvailable())    st.flags |= CLOUD_ST_F_UPDATE_AVAIL;
    if (cloudLinkRtcSynced())         st.flags |= CLOUD_ST_F_RTC_SYNCED;
    if (cloudIdentityIsProvisioned()) st.flags |= CLOUD_ST_F_PROVISIONED;
    st.activePhones = cloudLinkActiveCount();

    if (!sentCloudStatus || memcmp(&st, &lastCloudStatus, sizeof(st)) != 0) {
      if (baseLinkSendCloudStatus(st)) {
        lastCloudStatus = st;
        sentCloudStatus = true;
      }
    }
  }
}

bool cloudLinkConnected() {
  bool up = false;
  portENTER_CRITICAL(&ctrlMux);
  up = wsOnline;
  portEXIT_CRITICAL(&ctrlMux);
  return up;
}

uint8_t cloudLinkActiveCount() {
  uint8_t count = 0;
  portENTER_CRITICAL(&ctrlMux);
  count = activeOpenCount;
  portEXIT_CRITICAL(&ctrlMux);
  return count;
}

bool cloudLinkRtcSynced() {
  bool synced = false;
  portENTER_CRITICAL(&timeMux);
  synced = rtcSyncedFlag;
  portEXIT_CRITICAL(&timeMux);
  return synced;
}
