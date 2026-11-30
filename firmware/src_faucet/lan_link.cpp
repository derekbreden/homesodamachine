#include "lan_link.h"

#include <Arduino.h>
#include <errno.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <fcntl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <mbedtls/gcm.h>
#include <mdns.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ble_link.h"
#include "lan_protocol.h"
#include "phone_trust.h"

namespace {

constexpr uint32_t    kTaskStackBytes      = 10240;
constexpr UBaseType_t kTaskPriority        = 3;
constexpr BaseType_t  kTaskCore            = 0;

constexpr uint8_t     kTxQueueSlots        = 20;
constexpr uint8_t     kClosePhoneQueueCap  = 4;
constexpr uint16_t    kMaxWireRecord       = 2 + LAN_MAX_FRAME + LAN_TAG_LEN;
constexpr uint32_t    kHandshakeTimeoutMs  = 5000;
constexpr uint32_t    kIdleTimeoutMs       = 45000;
constexpr uint32_t    kSelectActiveUs      = 3000;
constexpr uint32_t    kSelectIdleUs        = 40000;
constexpr uint8_t     kMaxRxBurstPerSelect = 4;
constexpr size_t      kDisplayNameCap      = 64;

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

struct LanClient {
  Phase phase;
  int fd;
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

  uint8_t txWireBuf[kMaxWireRecord];
  uint16_t txWireLen;
  uint16_t txWireOff;

  // Protected by txMux (written by Core 1 lanLinkSend, drained by Core 0).
  bool txOpen;
  uint32_t txGen;
  uint8_t txHead;
  uint8_t txTail;
  uint8_t txCount;
  TxFrame txRing[kTxQueueSlots];
};

portMUX_TYPE ctrlMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE idMux   = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE txMux   = portMUX_INITIALIZER_UNLOCKED;

// Task and lifecycle control (ctrlMux).
TaskHandle_t taskHandle   = nullptr;
bool         taskStarting = false;
bool         wantRun      = false;
bool         stopRequested = false;
bool         stopped      = true;
uint32_t     startSeq     = 0;
uint8_t      activeOpenCount = 0;
bool         closeAllPending = false;
PhoneId      closePhoneQueue[kClosePhoneQueueCap] = {};
uint8_t      closePhoneCount = 0;

// Cached machine identity for handshake + mDNS (idMux).
bool    idHave = false;
bool    idDirty = false;
uint8_t idUnit[3] = {0, 0, 0};
uint8_t idModel = 0;
char    idDisplayName[kDisplayNameCap] = {};

// Client table allocated once in PSRAM (fallback to heap) on first lanLinkStart.
LanClient *clients = nullptr;

// Core-0 task-owned socket and mDNS state.
int  listenFd = -1;
bool mdnsRunning = false;

void secureZero(void *ptr, size_t len) {
  volatile uint8_t *p = static_cast<volatile uint8_t *>(ptr);
  while (len--) *p++ = 0;
}

bool setNonBlocking(int fd) {
  const int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) return false;
  return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

void updateActiveOpenCount() {
  uint8_t count = 0;
  if (clients) {
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      if (clients[i].phase == Phase::OPEN) ++count;
    }
  }
  portENTER_CRITICAL(&ctrlMux);
  activeOpenCount = count;
  portEXIT_CRITICAL(&ctrlMux);
}

void resetClientSlot(LanClient &c, uint8_t slotIdx) {
  memset(&c, 0, sizeof(c));
  c.phase = Phase::EMPTY;
  c.fd = -1;
  c.handle = static_cast<uint16_t>(LAN_HANDLE_BASE + slotIdx);
}

bool ensureClientsAllocated() {
  LanClient *existing = nullptr;
  portENTER_CRITICAL(&txMux);
  existing = clients;
  portEXIT_CRITICAL(&txMux);
  if (existing) return true;

  const size_t bytes = sizeof(LanClient) * LAN_MAX_LINKS;
  void *mem = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = malloc(bytes);
  if (!mem) return false;

  LanClient *arr = static_cast<LanClient *>(mem);
  for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
    resetClientSlot(arr[i], i);
  }

  portENTER_CRITICAL(&txMux);
  if (!clients) {
    clients = arr;
    arr = nullptr;
  }
  portEXIT_CRITICAL(&txMux);

  if (arr) free(arr);
  return true;
}

void closeClient(LanClient &c) {
  if (c.phase == Phase::EMPTY && c.fd < 0) return;

  const bool wasOpen = (c.phase == Phase::OPEN);
  const uint16_t handle = c.handle;
  const uint32_t gen = c.gen;

  portENTER_CRITICAL(&txMux);
  c.txOpen = false;
  c.txGen = 0;
  c.txHead = 0;
  c.txTail = 0;
  c.txCount = 0;
  portEXIT_CRITICAL(&txMux);

  if (c.fd >= 0) {
    close(c.fd);
    c.fd = -1;
  }
  if (c.gcmReady) {
    mbedtls_gcm_free(&c.rxGcm);
    mbedtls_gcm_free(&c.txGcm);
    c.gcmReady = false;
  }

  secureZero(c.expectedClientMac, sizeof(c.expectedClientMac));
  secureZero(c.pendingC2sKey, sizeof(c.pendingC2sKey));
  secureZero(c.pendingS2cKey, sizeof(c.pendingS2cKey));
  secureZero(c.rxBuf, sizeof(c.rxBuf));
  secureZero(c.txWireBuf, sizeof(c.txWireBuf));

  c.phase = Phase::EMPTY;
  c.gen = 0;
  c.phoneId = PhoneId{};
  c.phaseStartMs = 0;
  c.lastRxMs = 0;
  c.rxSeq = 0;
  c.txSeq = 0;
  c.rxHave = 0;
  c.rxNeed = 0;
  c.txWireLen = 0;
  c.txWireOff = 0;

  updateActiveOpenCount();
  if (wasOpen) {
    bleLinkLanDown(handle, gen);
  }
}

void rejectAndCloseClient(LanClient &c, uint8_t code) {
  if (c.fd >= 0) {
    send(c.fd, &code, 1, MSG_DONTWAIT);
  }
  closeClient(c);
}

void flushWireTx(LanClient &c) {
  while (c.fd >= 0 && c.txWireOff < c.txWireLen) {
    const int n = send(c.fd, c.txWireBuf + c.txWireOff,
                       c.txWireLen - c.txWireOff, MSG_DONTWAIT);
    if (n > 0) {
      c.txWireOff = static_cast<uint16_t>(c.txWireOff + n);
      continue;
    }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
      return;
    }
    closeClient(c);
    return;
  }
  if (c.txWireOff == c.txWireLen) {
    c.txWireLen = 0;
    c.txWireOff = 0;
  }
}

bool popTxFrame(LanClient &c, uint8_t outPlain[LAN_MAX_FRAME], uint16_t &outLen) {
  bool have = false;
  portENTER_CRITICAL(&txMux);
  if (c.txOpen && c.txCount > 0) {
    const TxFrame &slot = c.txRing[c.txTail];
    outLen = slot.len;
    if (outLen > 0 && outLen <= LAN_MAX_FRAME) {
      memcpy(outPlain, slot.data, outLen);
      have = true;
    }
    c.txTail = static_cast<uint8_t>((c.txTail + 1) % kTxQueueSlots);
    --c.txCount;
  }
  portEXIT_CRITICAL(&txMux);
  return have;
}

void drainClientTx(LanClient &c) {
  if (c.phase == Phase::EMPTY || c.fd < 0) return;

  if (c.txWireOff < c.txWireLen) {
    flushWireTx(c);
    if (c.phase == Phase::EMPTY || c.txWireOff < c.txWireLen) return;
  }

  if (c.phase != Phase::OPEN) return;

  uint8_t plain[LAN_MAX_FRAME];
  uint8_t cipher[LAN_MAX_FRAME];
  uint8_t nonce[LAN_GCM_NONCE_LEN];
  uint8_t aad[LAN_GCM_AAD_LEN];
  uint8_t tag[LAN_TAG_LEN];

  while (c.phase == Phase::OPEN && c.txWireOff == c.txWireLen) {
    uint16_t plainLen = 0;
    if (!popTxFrame(c, plain, plainLen)) break;
    if (plainLen < 3 || plainLen > LAN_MAX_FRAME || c.txSeq == UINT64_MAX) {
      closeClient(c);
      break;
    }

    lan_policy::buildGcmNonce(nonce, LAN_DIR_S2C, c.txSeq);
    lan_policy::buildGcmAad(aad, LAN_DIR_S2C, c.txSeq, plainLen);

    const int rc = mbedtls_gcm_crypt_and_tag(
        &c.txGcm, MBEDTLS_GCM_ENCRYPT, plainLen,
        nonce, sizeof(nonce),
        aad, sizeof(aad),
        plain, cipher,
        sizeof(tag), tag);
    if (rc != 0) {
      closeClient(c);
      break;
    }
    ++c.txSeq;

    lan_policy::writeLe16(c.txWireBuf, plainLen);
    memcpy(c.txWireBuf + 2, cipher, plainLen);
    memcpy(c.txWireBuf + 2 + plainLen, tag, LAN_TAG_LEN);
    c.txWireLen = static_cast<uint16_t>(2 + plainLen + LAN_TAG_LEN);
    c.txWireOff = 0;

    flushWireTx(c);
    if (c.phase == Phase::EMPTY || c.txWireOff < c.txWireLen) break;
  }
}

void handleClientHello(LanClient &c) {
  if (memcmp(c.rxBuf, LAN_MAGIC, 4) != 0 || c.rxBuf[4] != LAN_PROTO_VER) {
    rejectAndCloseClient(c, LAN_HELLO_BAD_REQ);
    return;
  }

  uint8_t unit[3] = {0, 0, 0};
  bool ready = false;
  portENTER_CRITICAL(&idMux);
  ready = idHave && lan_policy::unitIsSet(idUnit);
  if (ready) memcpy(unit, idUnit, 3);
  portEXIT_CRITICAL(&idMux);

  if (!ready) {
    rejectAndCloseClient(c, LAN_HELLO_NOT_READY);
    return;
  }

  const uint8_t *keyId = c.rxBuf + 5;
  const uint8_t *clientNonce = c.rxBuf + 5 + LAN_KEY_ID_LEN;

  PhoneId phoneId{};
  uint8_t secret[LAN_SECRET_LEN];
  if (!phoneTrustLookupLanKey(keyId, phoneId, secret)) {
    secureZero(secret, sizeof(secret));
    rejectAndCloseClient(c, LAN_HELLO_AUTH_FAIL);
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

  c.txWireBuf[0] = LAN_HELLO_OK;
  memcpy(c.txWireBuf + 1, unit, 3);
  memcpy(c.txWireBuf + 4, serverNonce, LAN_NONCE_LEN);
  memcpy(c.txWireBuf + 4 + LAN_NONCE_LEN, serverMac, LAN_MAC_LEN);
  c.txWireLen = LAN_SERVER_HELLO_LEN;
  c.txWireOff = 0;

  c.phoneId = phoneId;
  c.phase = Phase::CLIENT_AUTH;
  c.phaseStartMs = millis();
  c.rxHave = 0;
  c.rxNeed = LAN_MAC_LEN;

  flushWireTx(c);
}

void handleClientAuth(LanClient &c) {
  const bool match = lan_policy::ctEqual(c.rxBuf, c.expectedClientMac, LAN_MAC_LEN);
  secureZero(c.expectedClientMac, sizeof(c.expectedClientMac));
  if (!match) {
    closeClient(c);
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
    closeClient(c);
    return;
  }

  c.gcmReady = true;
  c.rxSeq = 0;
  c.txSeq = 0;

  const uint32_t gen = bleLinkLanUp(c.handle, c.phoneId);
  if (gen == 0) {
    closeClient(c);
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

void processOpenRxRecord(LanClient &c) {
  if (c.rxSeq == UINT64_MAX) {
    closeClient(c);
    return;
  }

  const uint16_t plainLen = lan_policy::readLe16(c.rxBuf);
  if (plainLen < 3 || plainLen > LAN_MAX_FRAME) {
    closeClient(c);
    return;
  }

  uint8_t nonce[LAN_GCM_NONCE_LEN];
  uint8_t aad[LAN_GCM_AAD_LEN];
  uint8_t cipher[LAN_MAX_FRAME];
  uint8_t tag[LAN_TAG_LEN];
  uint8_t plain[LAN_MAX_FRAME];

  lan_policy::buildGcmNonce(nonce, LAN_DIR_C2S, c.rxSeq);
  lan_policy::buildGcmAad(aad, LAN_DIR_C2S, c.rxSeq, plainLen);
  memcpy(cipher, c.rxBuf + 2, plainLen);
  memcpy(tag, c.rxBuf + 2 + plainLen, LAN_TAG_LEN);

  const int rc = mbedtls_gcm_auth_decrypt(
      &c.rxGcm, plainLen,
      nonce, sizeof(nonce),
      aad, sizeof(aad),
      tag, sizeof(tag),
      cipher, plain);
  if (rc != 0) {
    closeClient(c);
    return;
  }

  ++c.rxSeq;
  c.lastRxMs = millis();
  c.rxHave = 0;
  c.rxNeed = 2;

  bleLinkLanStageRx(c.handle, plain, plainLen);
}

void readClient(LanClient &c) {
  if (c.phase == Phase::HELLO || c.phase == Phase::CLIENT_AUTH) {
    const int n = recv(c.fd, c.rxBuf + c.rxHave, c.rxNeed - c.rxHave, 0);
    if (n == 0) {
      closeClient(c);
      return;
    }
    if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
      closeClient(c);
      return;
    }
    c.rxHave = static_cast<uint16_t>(c.rxHave + n);
    if (c.rxHave == c.rxNeed) {
      if (c.phase == Phase::HELLO) handleClientHello(c);
      else handleClientAuth(c);
    }
    return;
  }

  if (c.phase != Phase::OPEN) return;

  for (uint8_t burst = 0; burst < kMaxRxBurstPerSelect; ++burst) {
    if (c.phase != Phase::OPEN || bleLinkRxSpace() < 2) break;

    if (c.rxNeed == 2) {
      const int n = recv(c.fd, c.rxBuf + c.rxHave, 2 - c.rxHave, 0);
      if (n == 0) { closeClient(c); return; }
      if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
        closeClient(c);
        return;
      }
      c.rxHave = static_cast<uint16_t>(c.rxHave + n);
      if (c.rxHave < 2) return;

      const uint16_t plainLen = lan_policy::readLe16(c.rxBuf);
      if (plainLen < 3 || plainLen > LAN_MAX_FRAME) {
        closeClient(c);
        return;
      }
      c.rxNeed = static_cast<uint16_t>(2 + plainLen + LAN_TAG_LEN);
    }

    const int n = recv(c.fd, c.rxBuf + c.rxHave, c.rxNeed - c.rxHave, 0);
    if (n == 0) { closeClient(c); return; }
    if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
      closeClient(c);
      return;
    }
    c.rxHave = static_cast<uint16_t>(c.rxHave + n);
    if (c.rxHave < c.rxNeed) return;

    processOpenRxRecord(c);
  }
}

void acceptClients() {
  if (listenFd < 0 || !clients) return;

  for (;;) {
    sockaddr_in peer{};
    socklen_t peerLen = sizeof(peer);
    const int cfd = accept(listenFd, reinterpret_cast<sockaddr *>(&peer), &peerLen);
    if (cfd < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
      return;
    }

    if (!setNonBlocking(cfd)) {
      close(cfd);
      continue;
    }

    LanClient *slot = nullptr;
    uint8_t slotIdx = 0;
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      if (clients[i].phase == Phase::EMPTY) {
        slot = &clients[i];
        slotIdx = i;
        break;
      }
    }

    if (!slot) {
      const uint8_t busy = LAN_HELLO_BUSY;
      send(cfd, &busy, 1, MSG_DONTWAIT);
      close(cfd);
      continue;
    }

    const int one = 1;
    const int keepIdle = 10;
    const int keepIntvl = 3;
    const int keepCnt = 3;
    setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(cfd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
    setsockopt(cfd, IPPROTO_TCP, TCP_KEEPIDLE, &keepIdle, sizeof(keepIdle));
    setsockopt(cfd, IPPROTO_TCP, TCP_KEEPINTVL, &keepIntvl, sizeof(keepIntvl));
    setsockopt(cfd, IPPROTO_TCP, TCP_KEEPCNT, &keepCnt, sizeof(keepCnt));

    resetClientSlot(*slot, slotIdx);
    slot->phase = Phase::HELLO;
    slot->fd = cfd;
    slot->phaseStartMs = millis();
    slot->lastRxMs = slot->phaseStartMs;
    slot->rxHave = 0;
    slot->rxNeed = LAN_CLIENT_HELLO_LEN;
  }
}

bool openListenSocket() {
  const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) return false;

  const int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  if (!setNonBlocking(fd)) {
    close(fd);
    return false;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(LAN_TCP_PORT);

  if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 ||
      listen(fd, 4) != 0) {
    close(fd);
    return false;
  }

  listenFd = fd;
  return true;
}

void stopMdns() {
  if (!mdnsRunning) return;
  mdns_free();
  mdnsRunning = false;
}

void refreshMdnsIfNeeded() {
  uint8_t unit[3] = {0, 0, 0};
  uint8_t model = 0;
  char name[kDisplayNameCap] = {};
  bool shouldApply = false;

  portENTER_CRITICAL(&idMux);
  if (idHave && lan_policy::unitIsSet(idUnit) && (!mdnsRunning || idDirty)) {
    memcpy(unit, idUnit, 3);
    model = idModel;
    memcpy(name, idDisplayName, sizeof(name));
    idDirty = false;
    shouldApply = true;
  }
  portEXIT_CRITICAL(&idMux);

  if (!shouldApply) return;

  stopMdns();

  char host[20];
  lan_policy::formatMdnsHostname(unit, host);
  char unitHex[7];
  lan_policy::formatUnitHexUpper(unit, unitHex);
  char modelStr[8];
  snprintf(modelStr, sizeof(modelStr), "%u", static_cast<unsigned>(model));
  char verStr[8];
  snprintf(verStr, sizeof(verStr), "%u", static_cast<unsigned>(LAN_PROTO_VER));

  const char *instance = name[0] ? name : host;

  if (mdns_init() != ESP_OK) return;

  mdns_txt_item_t txt[3] = {
    {"u", unitHex},
    {"m", modelStr},
    {"v", verStr},
  };

  if (mdns_hostname_set(host) == ESP_OK &&
      mdns_instance_name_set(instance) == ESP_OK &&
      mdns_service_add(instance, "_sodamachine", "_tcp", LAN_TCP_PORT, txt, 3) == ESP_OK) {
    mdnsRunning = true;
  } else {
    mdns_free();
    mdnsRunning = false;
  }
}

void stopTransport() {
  if (clients) {
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      closeClient(clients[i]);
    }
  }
  if (listenFd >= 0) {
    close(listenFd);
    listenFd = -1;
  }
  stopMdns();
}

void processPendingCloses() {
  if (!clients) return;
  bool doAll = false;
  PhoneId targets[kClosePhoneQueueCap] = {};
  uint8_t targetCount = 0;

  portENTER_CRITICAL(&ctrlMux);
  doAll = closeAllPending;
  closeAllPending = false;
  targetCount = closePhoneCount;
  if (targetCount > 0) {
    memcpy(targets, closePhoneQueue, sizeof(PhoneId) * targetCount);
    closePhoneCount = 0;
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (doAll) {
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      closeClient(clients[i]);
    }
    return;
  }
  for (uint8_t t = 0; t < targetCount; ++t) {
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      LanClient &c = clients[i];
      if (c.phase == Phase::EMPTY) continue;
      if (c.phoneId.type == targets[t].type &&
          memcmp(c.phoneId.addr, targets[t].addr, sizeof(c.phoneId.addr)) == 0) {
        closeClient(c);
      }
    }
  }
}

void serviceSocketsOnce() {
  if (!clients || listenFd < 0) return;

  processPendingCloses();

  bool anyActive = false;
  for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
    LanClient &c = clients[i];
    if (c.phase == Phase::EMPTY) continue;
    drainClientTx(c);
    if (c.phase != Phase::EMPTY) anyActive = true;
  }

  fd_set readfds;
  fd_set writefds;
  fd_set errfds;
  FD_ZERO(&readfds);
  FD_ZERO(&writefds);
  FD_ZERO(&errfds);

  FD_SET(listenFd, &readfds);
  int maxFd = listenFd;

  const bool rxHasRoom = bleLinkRxSpace() >= 2;
  for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
    const LanClient &c = clients[i];
    if (c.phase == Phase::EMPTY || c.fd < 0) continue;
    if (c.phase != Phase::OPEN || rxHasRoom) {
      FD_SET(c.fd, &readfds);
    }
    if (c.txWireOff < c.txWireLen) {
      FD_SET(c.fd, &writefds);
    }
    FD_SET(c.fd, &errfds);
    if (c.fd > maxFd) maxFd = c.fd;
  }

  timeval tv{};
  tv.tv_sec = 0;
  tv.tv_usec = anyActive ? kSelectActiveUs : kSelectIdleUs;

  const int ready = select(maxFd + 1, &readfds, &writefds, &errfds, &tv);
  processPendingCloses();
  if (ready > 0) {
    if (FD_ISSET(listenFd, &readfds)) {
      acceptClients();
    }
    for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
      LanClient &c = clients[i];
      if (c.phase == Phase::EMPTY || c.fd < 0) continue;
      if (FD_ISSET(c.fd, &errfds)) {
        closeClient(c);
        continue;
      }
      if (FD_ISSET(c.fd, &writefds)) {
        drainClientTx(c);
        if (c.phase == Phase::EMPTY) continue;
      }
      if (FD_ISSET(c.fd, &readfds)) {
        readClient(c);
      }
    }
  }

  const uint32_t now = millis();
  for (uint8_t i = 0; i < LAN_MAX_LINKS; ++i) {
    LanClient &c = clients[i];
    if (c.phase == Phase::EMPTY) continue;
    if (c.phase == Phase::HELLO || c.phase == Phase::CLIENT_AUTH) {
      if (now - c.phaseStartMs >= kHandshakeTimeoutMs) {
        closeClient(c);
      }
    } else if (c.phase == Phase::OPEN) {
      if (now - c.lastRxMs >= kIdleTimeoutMs) {
        closeClient(c);
      }
    }
  }
}

void lanTaskFn(void *) {
  uint32_t seenStartSeq = 0;
  for (;;) {
    bool shouldStop = false;
    uint32_t curStartSeq = 0;

    portENTER_CRITICAL(&ctrlMux);
    shouldStop = stopRequested || !wantRun;
    curStartSeq = startSeq;
    portEXIT_CRITICAL(&ctrlMux);

    if (shouldStop) {
      stopTransport();
      bool stayStopped = false;
      portENTER_CRITICAL(&ctrlMux);
      if (!wantRun || stopRequested) {
        stopRequested = false;
        stopped = true;
        stayStopped = !wantRun;
      }
      portEXIT_CRITICAL(&ctrlMux);
      if (stayStopped) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250));
      }
      continue;
    }

    if (curStartSeq != seenStartSeq) {
      seenStartSeq = curStartSeq;
      portENTER_CRITICAL(&idMux);
      idDirty = true;
      portEXIT_CRITICAL(&idMux);
    }

    if (listenFd < 0) {
      if (!openListenSocket()) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
        continue;
      }
    }

    refreshMdnsIfNeeded();
    serviceSocketsOnce();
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
  const BaseType_t ok = xTaskCreatePinnedToCore(
      lanTaskFn, "lanlink", kTaskStackBytes, nullptr, kTaskPriority, &handle, kTaskCore);

  portENTER_CRITICAL(&ctrlMux);
  if (ok == pdPASS && handle != nullptr) {
    taskHandle = handle;
  }
  taskStarting = false;
  portEXIT_CRITICAL(&ctrlMux);

  return ok == pdPASS && handle != nullptr;
}

}  // namespace

void lanLinkStart(uint32_t ip) {
  if (ip == 0) return;
  if (!ensureClientsAllocated()) return;

  portENTER_CRITICAL(&ctrlMux);
  wantRun = true;
  stopRequested = false;
  stopped = false;
  ++startSeq;
  portEXIT_CRITICAL(&ctrlMux);

  if (!ensureTaskStarted()) {
    portENTER_CRITICAL(&ctrlMux);
    wantRun = false;
    stopped = true;
    portEXIT_CRITICAL(&ctrlMux);
    return;
  }

  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&ctrlMux);
  h = taskHandle;
  portEXIT_CRITICAL(&ctrlMux);
  if (h) xTaskNotifyGive(h);
}

void lanLinkStopSync(uint32_t timeoutMs) {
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
    alreadyStopped = true;
  } else {
    alreadyStopped = stopped;
  }
  portEXIT_CRITICAL(&ctrlMux);

  if (alreadyStopped) return;
  if (h) xTaskNotifyGive(h);

  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    bool isStopped = false;
    portENTER_CRITICAL(&ctrlMux);
    isStopped = stopped || (taskHandle == nullptr && !taskStarting);
    if (!h && taskHandle != nullptr) h = taskHandle;
    portEXIT_CRITICAL(&ctrlMux);
    if (isStopped) return;
    if (h) xTaskNotifyGive(h);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void lanLinkUpdateIdentity(const uint8_t unit[3], uint8_t model, const char *displayName) {
  if (!unit) return;
  char cleanName[kDisplayNameCap] = {};
  if (displayName && displayName[0]) {
    strncpy(cleanName, displayName, sizeof(cleanName) - 1);
  }
  const bool validUnit = lan_policy::unitIsSet(unit);

  portENTER_CRITICAL(&idMux);
  const bool changed = (idHave != validUnit) ||
                       (memcmp(idUnit, unit, 3) != 0) ||
                       (idModel != model) ||
                       (strcmp(idDisplayName, cleanName) != 0);
  if (changed) {
    idHave = validUnit;
    memcpy(idUnit, unit, 3);
    idModel = model;
    memcpy(idDisplayName, cleanName, sizeof(idDisplayName));
    idDirty = true;
  }
  portEXIT_CRITICAL(&idMux);
}

bool lanLinkSend(uint16_t handle, uint32_t gen, const uint8_t *frame, uint16_t frameLen) {
  if (!lan_policy::isLanHandle(handle) || !frame ||
      frameLen < 3 || frameLen > LAN_MAX_FRAME) {
    return false;
  }
  const size_t idx = static_cast<size_t>(handle - LAN_HANDLE_BASE);
  if (idx >= LAN_MAX_LINKS) return false;

  bool ok = false;
  portENTER_CRITICAL(&txMux);
  if (clients != nullptr) {
    LanClient &c = clients[idx];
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
  return ok;
}

void lanLinkCloseAll() {
  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&ctrlMux);
  closeAllPending = true;
  closePhoneCount = 0;
  h = taskHandle;
  portEXIT_CRITICAL(&ctrlMux);
  if (h) xTaskNotifyGive(h);
}

void lanLinkClosePhone(const PhoneId &id) {
  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&ctrlMux);
  if (!closeAllPending) {
    if (closePhoneCount < kClosePhoneQueueCap) {
      closePhoneQueue[closePhoneCount++] = id;
    } else {
      closeAllPending = true;
      closePhoneCount = 0;
    }
  }
  h = taskHandle;
  portEXIT_CRITICAL(&ctrlMux);
  if (h) xTaskNotifyGive(h);
}

uint8_t lanLinkActiveCount() {
  uint8_t count = 0;
  portENTER_CRITICAL(&ctrlMux);
  count = activeOpenCount;
  portEXIT_CRITICAL(&ctrlMux);
  return count;
}
