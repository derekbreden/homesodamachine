#include "cloud_ota.h"

#include <Arduino.h>
#include <ctype.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <sodium.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base_link.h"
#include "ble_image.h"
#include "ble_link.h"
#include "ble_ota.h"
#include "cloud_auth_policy.h"
#include "cloud_link.h"
#include "direct_ota_policy.h"
#include "fw_version.h"
#include "ota_receiver.h"
#include "ota_verify.h"
#include "wifi_sta.h"

namespace {

constexpr const char *kManifestUrl         = "https://homesodamachine.com/api/firmware";
constexpr const char *kOriginPrefix        = "https://homesodamachine.com";

constexpr uint32_t    kWorkerStackBytes    = 10240;
constexpr UBaseType_t kWorkerPriority      = 2;
constexpr BaseType_t  kWorkerCore          = 0;

constexpr size_t      kManifestBufCap      = 8192;
constexpr size_t      kHttpReadChunk       = 4096;
constexpr uint32_t    kMaxImageBytes       = 5u * 1024u * 1024u;  // fits easily in 8 MB PSRAM
constexpr uint16_t    kLocalFlashChunk     = 4096;

constexpr uint32_t    kAutoCheckFirstMs    = 20000;
constexpr uint32_t    kAutoCheckPeriodMs   = 6UL * 3600UL * 1000UL;
constexpr uint32_t    kLocalRebootDelayMs  = 800;
constexpr uint32_t    kPostTargetWaitMs    = 12000;
constexpr uint32_t    kPostTargetMaxWaitMs = 25000;
constexpr uint32_t    kRemoteBeginRetryMs  = 1500;
constexpr uint32_t    kRemoteBeginGiveupMs = 20000;
constexpr uint32_t    kRemoteStallMs       = 90000;
constexpr uint32_t    kProgressBroadcastMs = 250;

// Safe install order: art -> enclosure -> appliance -> faucet.
enum TargetSlot : uint8_t {
  SLOT_ART       = 0,
  SLOT_ENCLOSURE = 1,
  SLOT_APPLIANCE = 2,
  SLOT_FAUCET    = 3,
  SLOT_COUNT     = 4,
};

struct ManifestImage {
  bool     present;
  bool     available;
  bool     sigValid;
  uint8_t  otaTarget;
  uint8_t  otaKind;
  uint8_t  maskBit;
  uint16_t estimatedSeconds;
  uint32_t bytes;
  uint32_t crc32;
  uint32_t artCrc32;
  uint32_t buildEpoch;
  uint8_t  sha256[32];
  uint8_t  signature[ota_verify::kSignatureLen];
  char     targetName[16];
  char     version[FW_VERSION_MAX + 1];
  char     url[192];
};

struct ManifestMeta {
  uint16_t estimatedMinutes;
  char     summary[72];
};

enum class WorkerJob : uint8_t {
  NONE = 0,
  FETCH_MANIFEST,
  DOWNLOAD_TARGET,
};

enum class InternalState : uint8_t {
  IDLE = 0,
  WAIT_MANIFEST,
  WAIT_DOWNLOAD,
  INSTALL_LOCAL,
  REBOOT_LOCAL,
  INSTALL_REMOTE,
  WAIT_RECOVERY,
};

// Large workspace allocated in PSRAM.
struct CloudOtaWork {
  ManifestImage manifest[SLOT_COUNT];
  ManifestImage parsedManifest[SLOT_COUNT];
  ManifestMeta  manifestMeta;
  ManifestMeta  parsedMeta;
  char          manifestBuf[kManifestBufCap];
  uint8_t       srcFrameBuf[4 + OTA_CHUNK_J3];
};

// RAII guard ensures cloud_link is ALWAYS resumed after any HTTPS attempt.
struct CloudLinkPauseGuard {
  CloudLinkPauseGuard() { cloudLinkPauseSync(true, 2500); }
  ~CloudLinkPauseGuard() { cloudLinkPauseSync(false); }
};

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

CloudOtaWork *work          = nullptr;
TaskHandle_t  workerHandle  = nullptr;
bool          workerStarting = false;

// Worker handoff (protected by mux).
WorkerJob     reqJob        = WorkerJob::NONE;
ManifestImage reqTarget{};
bool          workerBusy    = false;
bool          workerDone    = false;
uint8_t       workerErr     = DIRECT_OTA_ERR_NONE;
uint8_t       workerPhase   = DIRECT_OTA_PHASE_IDLE;
uint8_t       workerPercent = 0;
uint32_t      workerBytes   = 0;
uint8_t      *workerImgBuf  = nullptr;

// Core-1 state machine (loop() only).
InternalState   state            = InternalState::IDLE;
bool            silentAutoCheck  = false;
bool            installAfterCheck = false;
uint8_t         installMask      = DIRECT_OTA_MASK_ALL;

uint8_t         planSlots[SLOT_COUNT] = {};
uint8_t         planCount        = 0;
uint8_t         planIdx          = 0;

uint8_t        *imgBuf           = nullptr;
uint32_t        imgSize          = 0;
uint32_t        imgCrc32         = 0;
uint8_t         imgTarget        = OTA_TGT_NONE;
uint8_t         imgKind          = OTA_KIND_APP;

OtaReceiver     localRx;
uint8_t         localLastUiPct   = 0xFF;
uint32_t        rebootAtMs       = 0;

bool            remoteSawNeed    = false;
uint32_t        remoteBeginAtMs  = 0;
uint32_t        remoteStartAtMs  = 0;
uint32_t        remoteProgressMs = 0;
uint32_t        pendingNeedOff   = 0;
uint32_t        pendingNeedRem   = 0;

uint32_t        recoveryStartMs  = 0;
bool            recoveryQueried  = false;

VersionsPayload cachedVersions{};
bool            haveVersions     = false;

CloudTelemetryPayload lastTelemetry{};
bool            haveTelemetry    = false;
bool            autoUpdateEnabled        = false;
bool            autoUpdateCooldownActive = false;
uint32_t        autoUpdateCooldownAtMs   = 0;
bool            autoInstallRun           = false;

// Public status fields (mirrored under mux so any caller can read safely).
uint8_t         pubPhase         = DIRECT_OTA_PHASE_IDLE;
uint8_t         pubTarget        = OTA_TGT_NONE;
uint8_t         pubKind          = OTA_KIND_APP;
uint8_t         pubPercent       = 0;
uint8_t         pubStepDone      = 0;
uint8_t         pubStepTotal     = 0;
uint8_t         pubErr           = DIRECT_OTA_ERR_NONE;
bool            pubUpdateAvail   = false;
uint32_t        pubBytesDone     = 0;
char            pubAvailVer[20]  = {};
uint16_t        pubEstSeconds    = 0;
bool            pubAutoUpdate    = false;
char            pubSummary[72]   = {};

// Broadcast / auto-check tracking (Core 1 only).
bool                  lastWifiUp            = false;
uint32_t              nextAutoCheckAtMs     = 0;
uint32_t              lastBaseConnGen       = 0;
uint32_t              lastBroadcastMs       = 0;
bool                  haveLastBroadcast     = false;
DirectOtaStatePayload lastSentState{};
bool                  haveLastInfoBroadcast = false;
DirectOtaInfoPayload  lastSentInfo{};
bool                  lastCloudOnline       = false;
uint8_t               lastCloudPhones       = 0;

bool isWifiConnected() {
  WifiStatusPayload wst{};
  wifiStaFillStatus(wst);
  return wst.state == WIFI_STATE_CONNECTED && wst.ip != 0;
}

bool isCapable() {
  return OtaReceiver::slotAvailable() &&
         heap_caps_get_total_size(MALLOC_CAP_SPIRAM) >= (4u * 1024u * 1024u);
}

bool ensureWorkAllocated() {
  if (work) return true;
  void *mem = heap_caps_malloc(sizeof(CloudOtaWork), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = malloc(sizeof(CloudOtaWork));
  if (!mem) return false;
  memset(mem, 0, sizeof(CloudOtaWork));
  work = static_cast<CloudOtaWork *>(mem);
  return true;
}

void freeActiveImage() {
  if (imgBuf) {
    free(imgBuf);
    imgBuf = nullptr;
  }
  imgSize = 0;
  imgCrc32 = 0;
  pendingNeedOff = 0;
  pendingNeedRem = 0;
}

void setPublicState(uint8_t phase, uint8_t target, uint8_t kind, uint8_t percent,
                    uint8_t stepDone, uint8_t stepTotal, uint8_t err, uint32_t bytesDone) {
  portENTER_CRITICAL(&mux);
  pubPhase = phase;
  pubTarget = target;
  pubKind = kind;
  pubPercent = percent > 100 ? 100 : percent;
  pubStepDone = stepDone;
  pubStepTotal = stepTotal;
  pubErr = err;
  pubBytesDone = bytesDone;
  portEXIT_CRITICAL(&mux);
}

void setPublicAvailability(bool avail, const char *verStr) {
  char clean[20] = {};
  if (avail && verStr && verStr[0]) {
    strncpy(clean, verStr, sizeof(clean) - 1);
  }
  portENTER_CRITICAL(&mux);
  pubUpdateAvail = avail;
  memcpy(pubAvailVer, clean, sizeof(pubAvailVer));
  portEXIT_CRITICAL(&mux);
}

void setPublicInfo(uint16_t estSeconds, const char *summary) {
  char clean[72] = {};
  if (summary && summary[0]) {
    strncpy(clean, summary, sizeof(clean) - 1);
  }
  portENTER_CRITICAL(&mux);
  pubEstSeconds = estSeconds;
  memcpy(pubSummary, clean, sizeof(pubSummary));
  portEXIT_CRITICAL(&mux);
}

void broadcastInfoNow(bool force) {
  DirectOtaInfoPayload info{};
  cloudOtaFillInfo(info);
  if (!force && haveLastInfoBroadcast &&
      memcmp(&info, &lastSentInfo, sizeof(info)) == 0) {
    return;
  }
  if (baseLinkSendDirectOtaInfo(info)) {
    lastSentInfo = info;
    haveLastInfoBroadcast = true;
  }
}

void broadcastStatusNow(bool force) {
  DirectOtaStatePayload st{};
  cloudOtaFillState(st);

  const uint32_t now = millis();
  const bool structuralChange =
      !haveLastBroadcast ||
      st.phase != lastSentState.phase ||
      st.target != lastSentState.target ||
      st.kind != lastSentState.kind ||
      st.stepDone != lastSentState.stepDone ||
      st.stepTotal != lastSentState.stepTotal ||
      st.err != lastSentState.err ||
      st.flags != lastSentState.flags ||
      strcmp(st.availVersion, lastSentState.availVersion) != 0;

  const int pctDiff = abs(static_cast<int>(st.percent) - static_cast<int>(lastSentState.percent));
  const bool progressChange =
      (pctDiff >= 2 || (st.percent != lastSentState.percent && (st.percent == 0 || st.percent == 100))) &&
      (now - lastBroadcastMs >= kProgressBroadcastMs);

  if (!force && !structuralChange && !progressChange) return;

  BleDirectOtaStatusPayload bleSt{};
  cloudOtaFillBleStatus(bleSt);
  bleLinkBroadcastDirectOtaStatus(bleSt);

  // J3 send may fail briefly while TinyProto's window is full; retry next tick
  // for structural changes if J3 didn't take it.
  const bool j3Sent = baseLinkSendDirectOtaState(st);
  if (j3Sent || !structuralChange) {
    lastSentState = st;
    haveLastBroadcast = true;
    lastBroadcastMs = now;
  }
}

// ── Hex / JSON parsing helpers (zero heap, quote-aware) ──────────────────

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

bool parseHex32(const char *hex, uint8_t out[32]) {
  if (!hex || strlen(hex) != 64) return false;
  for (size_t i = 0; i < 32; ++i) {
    const int hi = hexVal(hex[i * 2]);
    const int lo = hexVal(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

const char *skipJsonValue(const char *p, const char *end) {
  while (p < end && isspace(static_cast<unsigned char>(*p))) ++p;
  if (p >= end) return end;
  if (*p == '"') {
    ++p;
    while (p < end && *p != '"') {
      if (*p == '\\' && p + 1 < end) p += 2;
      else ++p;
    }
    return (p < end) ? (p + 1) : end;
  }
  if (*p == '{' || *p == '[') {
    const char openCh = *p;
    const char closeCh = (openCh == '{') ? '}' : ']';
    int depth = 1;
    ++p;
    while (p < end && depth > 0) {
      if (*p == '"') {
        p = skipJsonValue(p, end);
      } else {
        if (*p == openCh) ++depth;
        else if (*p == closeCh) --depth;
        ++p;
      }
    }
    return p;
  }
  while (p < end && *p != ',' && *p != '}' && *p != ']' &&
         !isspace(static_cast<unsigned char>(*p))) {
    ++p;
  }
  return p;
}

const char *findObjField(const char *obj, const char *objEnd, const char *key) {
  const size_t keyLen = strlen(key);
  const char *p = obj;
  while (p < objEnd && isspace(static_cast<unsigned char>(*p))) ++p;
  if (p >= objEnd || *p != '{') return nullptr;
  ++p;

  while (p < objEnd) {
    while (p < objEnd && (isspace(static_cast<unsigned char>(*p)) || *p == ',')) ++p;
    if (p >= objEnd || *p == '}') break;
    if (*p != '"') { ++p; continue; }

    const char *kStart = p + 1;
    ++p;
    while (p < objEnd && *p != '"') {
      if (*p == '\\' && p + 1 < objEnd) p += 2;
      else ++p;
    }
    if (p >= objEnd) break;
    const char *kEnd = p;
    ++p;  // closing quote

    while (p < objEnd && isspace(static_cast<unsigned char>(*p))) ++p;
    if (p >= objEnd || *p != ':') continue;
    ++p;
    while (p < objEnd && isspace(static_cast<unsigned char>(*p))) ++p;
    if (p >= objEnd) break;

    if (static_cast<size_t>(kEnd - kStart) == keyLen &&
        memcmp(kStart, key, keyLen) == 0) {
      return p;
    }
    p = skipJsonValue(p, objEnd);
  }
  return nullptr;
}

bool objReadString(const char *obj, const char *objEnd, const char *key,
                   char *out, size_t cap) {
  if (!out || cap == 0) return false;
  out[0] = '\0';
  const char *v = findObjField(obj, objEnd, key);
  if (!v || v >= objEnd || *v != '"') return false;
  ++v;
  size_t o = 0;
  while (v < objEnd && *v != '"') {
    char c = *v++;
    if (c == '\\' && v < objEnd) {
      c = *v++;
    }
    if (o + 1 < cap) out[o++] = c;
  }
  if (v >= objEnd || *v != '"') return false;
  out[o] = '\0';
  return true;
}

bool objReadUint32(const char *obj, const char *objEnd, const char *key, uint32_t &out) {
  out = 0;
  const char *v = findObjField(obj, objEnd, key);
  if (!v || v >= objEnd || !isdigit(static_cast<unsigned char>(*v))) return false;
  uint64_t acc = 0;
  while (v < objEnd && isdigit(static_cast<unsigned char>(*v))) {
    acc = acc * 10u + static_cast<uint64_t>(*v - '0');
    if (acc > UINT32_MAX) return false;
    ++v;
  }
  out = static_cast<uint32_t>(acc);
  return true;
}

bool objReadBool(const char *obj, const char *objEnd, const char *key, bool &out) {
  out = false;
  const char *v = findObjField(obj, objEnd, key);
  if (!v) return false;
  if (objEnd - v >= 4 && memcmp(v, "true", 4) == 0) {
    out = true;
    return true;
  }
  if (objEnd - v >= 5 && memcmp(v, "false", 5) == 0) {
    out = false;
    return true;
  }
  return false;
}

bool verifyImageSignature(const char *targetName,
                          uint8_t otaKind,
                          const char *version,
                          uint32_t buildEpoch,
                          uint32_t bytes,
                          uint32_t crc32,
                          uint32_t artCrc32,
                          const uint8_t sha256[32],
                          const uint8_t signature[ota_verify::kSignatureLen]) {
  const char *kindStr = (otaKind == OTA_KIND_ART) ? "art" : "app";
  char msg[ota_verify::kMaxMsgCap] = {};
  const size_t msgLen = ota_verify::formatImageSigningMessage(
      "appliance", targetName, kindStr, version,
      buildEpoch, bytes, crc32, artCrc32, sha256, msg);
  if (msgLen == 0) return false;
  return crypto_sign_ed25519_verify_detached(
             signature, reinterpret_cast<const uint8_t *>(msg), msgLen,
             ota_verify::kOtaSigningPubKey) == 0;
}

uint8_t parseManifestJson(const char *json, size_t len, ManifestImage out[SLOT_COUNT],
                          ManifestMeta &outMeta) {
  memset(out, 0, sizeof(ManifestImage) * SLOT_COUNT);
  memset(&outMeta, 0, sizeof(outMeta));
  const char *end = json + len;

  objReadString(json, end, "summary", outMeta.summary, sizeof(outMeta.summary));
  uint32_t estMin = 0;
  if (objReadUint32(json, end, "estimatedMinutes", estMin)) {
    outMeta.estimatedMinutes =
        estMin > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(estMin);
  }

  const char *arr = findObjField(json, end, "images");
  if (!arr || arr >= end || *arr != '[') return DIRECT_OTA_ERR_HTTP;

  const char *p = arr + 1;
  uint8_t foundAny = 0;
  uint8_t claimedAvail = 0;
  uint8_t verifiedAvail = 0;
  while (p < end) {
    while (p < end && (isspace(static_cast<unsigned char>(*p)) || *p == ',')) ++p;
    if (p >= end || *p == ']') break;
    if (*p != '{') {
      p = skipJsonValue(p, end);
      continue;
    }

    const char *objStart = p;
    const char *objEnd = skipJsonValue(p, end);
    p = objEnd;

    char machine[24] = {};
    if (!objReadString(objStart, objEnd, "machine", machine, sizeof(machine)) ||
        strcmp(machine, "appliance") != 0) {
      continue;
    }

    char targetName[24] = {};
    if (!objReadString(objStart, objEnd, "target", targetName, sizeof(targetName))) {
      continue;
    }

    uint8_t slot = SLOT_COUNT;
    uint8_t otaTarget = OTA_TGT_NONE;
    uint8_t otaKind = OTA_KIND_APP;
    uint8_t maskBit = 0;
    if (strcmp(targetName, "art") == 0) {
      slot = SLOT_ART;
      otaTarget = OTA_TGT_ENCLOSURE;
      otaKind = OTA_KIND_ART;
      maskBit = DIRECT_OTA_MASK_ART;
    } else if (strcmp(targetName, "enclosure") == 0) {
      slot = SLOT_ENCLOSURE;
      otaTarget = OTA_TGT_ENCLOSURE;
      otaKind = OTA_KIND_APP;
      maskBit = DIRECT_OTA_MASK_ENCLOSURE;
    } else if (strcmp(targetName, "appliance") == 0) {
      slot = SLOT_APPLIANCE;
      otaTarget = OTA_TGT_SELF;
      otaKind = OTA_KIND_APP;
      maskBit = DIRECT_OTA_MASK_SELF;
    } else if (strcmp(targetName, "faucet") == 0) {
      slot = SLOT_FAUCET;
      otaTarget = OTA_TGT_FAUCET;
      otaKind = OTA_KIND_APP;
      maskBit = DIRECT_OTA_MASK_FAUCET;
    } else {
      continue;
    }

    ManifestImage img{};
    img.otaTarget = otaTarget;
    img.otaKind = otaKind;
    img.maskBit = maskBit;
    strncpy(img.targetName, targetName, sizeof(img.targetName) - 1);

    bool avail = false;
    objReadBool(objStart, objEnd, "available", avail);
    objReadUint32(objStart, objEnd, "bytes", img.bytes);
    objReadUint32(objStart, objEnd, "crc32", img.crc32);
    objReadUint32(objStart, objEnd, "artCrc32", img.artCrc32);
    objReadUint32(objStart, objEnd, "buildEpoch", img.buildEpoch);
    uint32_t estSec = 0;
    if (objReadUint32(objStart, objEnd, "estimatedSeconds", estSec)) {
      img.estimatedSeconds =
          estSec > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(estSec);
    }
    objReadString(objStart, objEnd, "version", img.version, sizeof(img.version));

    char shaHex[72] = {};
    const bool shaOk = objReadString(objStart, objEnd, "sha256", shaHex, sizeof(shaHex)) &&
                       parseHex32(shaHex, img.sha256);

    char sigHex[ota_verify::kSignatureLen * 2 + 4] = {};
    const bool sigHexOk =
        objReadString(objStart, objEnd, "signature", sigHex, sizeof(sigHex)) &&
        cloud_auth_policy::parseHexBytes(sigHex, img.signature, sizeof(img.signature));
    img.sigValid = shaOk && sigHexOk &&
                   verifyImageSignature(img.targetName, img.otaKind, img.version,
                                        img.buildEpoch, img.bytes, img.crc32,
                                        img.artCrc32, img.sha256, img.signature);

    char rawUrl[192] = {};
    bool urlOk = false;
    if (objReadString(objStart, objEnd, "url", rawUrl, sizeof(rawUrl))) {
      if (strncmp(rawUrl, "https://", 8) == 0) {
        strncpy(img.url, rawUrl, sizeof(img.url) - 1);
        urlOk = true;
      } else if (rawUrl[0] == '/') {
        snprintf(img.url, sizeof(img.url), "%s%s", kOriginPrefix, rawUrl);
        urlOk = true;
      }
    }

    img.present = true;
    if (avail) ++claimedAvail;
    img.available = avail && shaOk && img.sigValid && urlOk &&
                    img.bytes > 0 && img.bytes <= kMaxImageBytes;
    if (img.available) ++verifiedAvail;
    out[slot] = img;
    ++foundAny;
  }
  if (foundAny == 0) return DIRECT_OTA_ERR_HTTP;
  if (claimedAvail > 0 && verifiedAvail == 0) return DIRECT_OTA_ERR_VERIFY;
  return DIRECT_OTA_ERR_NONE;
}

// ── Version comparison (matches iOS UpdateAssessment) ────────────────────

bool parseBuildDate(const char *ver, uint32_t &outDate) {
  if (!ver || !ver[0]) return false;
  unsigned y = 0, m = 0, d = 0;
  if (sscanf(ver, "%u.%u.%u", &y, &m, &d) != 3) return false;
  if (y < 2020 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return false;
  outDate = y * 10000u + m * 100u + d;
  return true;
}

bool findRunningBoard(uint8_t board, char outVer[FW_VERSION_MAX + 1],
                      uint32_t &outArtCrc, uint32_t &outEpoch) {
  outVer[0] = '\0';
  outArtCrc = 0;
  outEpoch = 0;

  if (haveVersions) {
    const uint8_t cnt = cachedVersions.count < VERSIONS_MAX ? cachedVersions.count : VERSIONS_MAX;
    for (uint8_t i = 0; i < cnt; ++i) {
      const VersionPayload &e = cachedVersions.entries[i];
      if (e.board != board) continue;
      memcpy(outVer, e.version, FW_VERSION_MAX);
      outVer[FW_VERSION_MAX] = '\0';
      outArtCrc = e.artCrc32;
      outEpoch = e.buildEpoch;
      if (outVer[0] != '\0' || outArtCrc != 0 || outEpoch != 0) return true;
    }
  }

  // Fallback for faucet itself before main board answers MSG_RESP_VERSIONS.
  if (board == OTA_TGT_FAUCET) {
    strncpy(outVer, FW_VERSION, FW_VERSION_MAX);
    outVer[FW_VERSION_MAX] = '\0';
    outEpoch = FW_BUILD_EPOCH;
    return true;
  }
  return false;
}

bool isManifestImageBehind(const ManifestImage &img) {
  if (!img.present || !img.available) return false;

  char runVer[FW_VERSION_MAX + 1] = {};
  uint32_t runArtCrc = 0;
  uint32_t runEpoch = 0;
  if (!findRunningBoard(img.otaTarget, runVer, runArtCrc, runEpoch)) {
    return false;
  }

  if (img.otaKind == OTA_KIND_ART) {
    if (runArtCrc == 0 || img.artCrc32 == 0) return false;
    return runArtCrc != img.artCrc32;
  }

  if (runVer[0] == '\0' || img.version[0] == '\0') return false;
  if (strcmp(runVer, img.version) == 0) return false;

  if (runEpoch != 0 && img.buildEpoch != 0) {
    return img.buildEpoch > runEpoch;
  }

  uint32_t runDate = 0, pubDate = 0;
  if (parseBuildDate(runVer, runDate) && parseBuildDate(img.version, pubDate) &&
      runDate != pubDate) {
    return pubDate > runDate;
  }
  return false;
}

void refreshAvailabilityFromManifest() {
  if (!work) return;
  bool anyBehind = false;
  const char *verLabel = "";
  const char *fallbackAppVer = "";
  uint32_t estSecSum = 0;

  for (uint8_t s = 0; s < SLOT_COUNT; ++s) {
    const ManifestImage &img = work->manifest[s];
    if (img.present && img.available && img.otaKind == OTA_KIND_APP &&
        img.version[0] != '\0' && fallbackAppVer[0] == '\0') {
      fallbackAppVer = img.version;
    }
    if (isManifestImageBehind(img)) {
      anyBehind = true;
      estSecSum += img.estimatedSeconds;
      if (verLabel[0] == '\0' && img.version[0] != '\0') {
        verLabel = img.version;
      }
    }
  }
  if (anyBehind && verLabel[0] == '\0') {
    verLabel = fallbackAppVer[0] != '\0' ? fallbackAppVer : "Artwork";
  }
  if (!anyBehind) {
    estSecSum = 0;
  } else if (estSecSum == 0 && work->manifestMeta.estimatedMinutes > 0) {
    estSecSum = static_cast<uint32_t>(work->manifestMeta.estimatedMinutes) * 60u;
  }
  if (estSecSum > UINT16_MAX) estSecSum = UINT16_MAX;

  setPublicAvailability(anyBehind, verLabel);
  setPublicInfo(static_cast<uint16_t>(estSecSum),
                anyBehind ? work->manifestMeta.summary : "");
  broadcastInfoNow(false);
}

// ── Core-0 HTTPS download helper (single TLS socket via CloudLinkPauseGuard) ──

esp_http_client_handle_t openHttpsGet(const char *url, int timeoutMs, int &outStatus) {
  outStatus = -1;
  esp_http_client_config_t cfg{};
  cfg.url = url;
  cfg.method = HTTP_METHOD_GET;
  cfg.timeout_ms = timeoutMs;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.buffer_size = 2048;
  cfg.buffer_size_tx = 1024;
  cfg.keep_alive_enable = false;

  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (!client) return nullptr;

  for (uint8_t hop = 0; hop < 4; ++hop) {
    if (esp_http_client_open(client, 0) != ESP_OK) {
      esp_http_client_cleanup(client);
      return nullptr;
    }
    const int64_t hdrLen = esp_http_client_fetch_headers(client);
    if (hdrLen < 0) {
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      return nullptr;
    }
    const int status = esp_http_client_get_status_code(client);
    outStatus = status;
    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
      if (esp_http_client_set_redirection(client) == ESP_OK) {
        esp_http_client_close(client);
        continue;
      }
    }
    return client;
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return nullptr;
}

uint8_t runFetchManifestJob() {
  if (!work) return DIRECT_OTA_ERR_NO_MEM;
  if (!isWifiConnected()) return DIRECT_OTA_ERR_NO_WIFI;

  // Release cloud_link's persistent TLS socket before opening HTTPS.
  CloudLinkPauseGuard pauseGuard;

  int status = -1;
  esp_http_client_handle_t client = openHttpsGet(kManifestUrl, 12000, status);
  if (!client) return DIRECT_OTA_ERR_HTTP;

  size_t got = 0;
  bool readErr = false;
  if (status == 200) {
    while (got + 1 < kManifestBufCap) {
      const int r = esp_http_client_read(
          client, work->manifestBuf + got, static_cast<int>(kManifestBufCap - 1 - got));
      if (r > 0) {
        got += static_cast<size_t>(r);
      } else if (r == 0) {
        break;
      } else {
        readErr = true;
        break;
      }
    }
    work->manifestBuf[got] = '\0';
  } else {
    readErr = true;
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  if (readErr || got == 0) return DIRECT_OTA_ERR_HTTP;
  return parseManifestJson(work->manifestBuf, got, work->parsedManifest, work->parsedMeta);
}

uint8_t runDownloadTargetJob(const ManifestImage &target, uint8_t *&outBuf) {
  outBuf = nullptr;
  if (!target.available || target.bytes == 0 || target.bytes > kMaxImageBytes) {
    return DIRECT_OTA_ERR_VERIFY;
  }
  if (!isWifiConnected()) return DIRECT_OTA_ERR_NO_WIFI;

  // Let cloud_link flush the DOWNLOADING status frame to remote phones before
  // tearing down the persistent TLS WebSocket for HTTPS download.
  if (cloudLinkActiveCount() > 0) {
    cloudLinkFlushTxSync(250);
  }

  // Release cloud_link's persistent TLS socket before allocating TLS for HTTPS.
  CloudLinkPauseGuard pauseGuard;

  uint8_t *buf = static_cast<uint8_t *>(
      heap_caps_malloc(target.bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!buf) {
    return DIRECT_OTA_ERR_NO_MEM;
  }

  portENTER_CRITICAL(&mux);
  workerPhase = DIRECT_OTA_PHASE_DOWNLOADING;
  workerPercent = 0;
  workerBytes = 0;
  portEXIT_CRITICAL(&mux);

  int status = -1;
  esp_http_client_handle_t client = openHttpsGet(target.url, 20000, status);
  if (!client || status != 200) {
    if (client) {
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
    }
    free(buf);
    return DIRECT_OTA_ERR_HTTP;
  }

  lan_policy::Sha256 sha;
  sha.init();
  uint32_t crc = 0;
  uint32_t got = 0;
  uint8_t err = DIRECT_OTA_ERR_NONE;

  while (got < target.bytes) {
    const uint32_t remain = target.bytes - got;
    const size_t want = remain < kHttpReadChunk ? static_cast<size_t>(remain) : kHttpReadChunk;
    const int r = esp_http_client_read(client, reinterpret_cast<char *>(buf + got),
                                       static_cast<int>(want));
    if (r > 0) {
      const size_t n = static_cast<size_t>(r);
      sha.update(buf + got, n);
      crc = uartCrc32Update(crc, buf + got, n);
      got += static_cast<uint32_t>(n);

      const uint8_t pct = static_cast<uint8_t>((static_cast<uint64_t>(got) * 100u) / target.bytes);
      portENTER_CRITICAL(&mux);
      workerBytes = got;
      workerPercent = pct > 100 ? 100 : pct;
      portEXIT_CRITICAL(&mux);
      continue;
    }
    if (r == 0) {
      break;  // EOF before expected bytes -> caught below
    }
    err = isWifiConnected() ? DIRECT_OTA_ERR_HTTP : DIRECT_OTA_ERR_NO_WIFI;
    break;
  }

  // Drain/check for any unexpected trailing byte past target.bytes.
  if (err == DIRECT_OTA_ERR_NONE && got == target.bytes) {
    char extra = 0;
    if (esp_http_client_read(client, &extra, 1) > 0) {
      err = DIRECT_OTA_ERR_VERIFY;
    }
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  if (err != DIRECT_OTA_ERR_NONE) {
    free(buf);
    return err;
  }

  portENTER_CRITICAL(&mux);
  workerPhase = DIRECT_OTA_PHASE_VERIFYING;
  workerPercent = 100;
  workerBytes = got;
  portEXIT_CRITICAL(&mux);

  uint8_t digest[32];
  sha.finish(digest);

  uint32_t computedArtCrc32 = 0;
  if (target.otaKind == OTA_KIND_ART) {
    if (got < 20) {
      free(buf);
      return DIRECT_OTA_ERR_VERIFY;
    }
    computedArtCrc32 =
        static_cast<uint32_t>(buf[16]) |
        (static_cast<uint32_t>(buf[17]) << 8) |
        (static_cast<uint32_t>(buf[18]) << 16) |
        (static_cast<uint32_t>(buf[19]) << 24);
  }

  if (got != target.bytes ||
      crc != target.crc32 ||
      computedArtCrc32 != target.artCrc32 ||
      !lan_policy::ctEqual(digest, target.sha256, sizeof(digest)) ||
      !target.sigValid ||
      !verifyImageSignature(target.targetName, target.otaKind, target.version,
                            target.buildEpoch, got, crc, computedArtCrc32,
                            digest, target.signature)) {
    free(buf);
    return DIRECT_OTA_ERR_VERIFY;
  }

  outBuf = buf;
  return DIRECT_OTA_ERR_NONE;
}

void workerTaskFn(void *) {
  for (;;) {
    WorkerJob job = WorkerJob::NONE;
    ManifestImage target{};

    portENTER_CRITICAL(&mux);
    job = reqJob;
    if (job != WorkerJob::NONE) {
      reqJob = WorkerJob::NONE;
      workerBusy = true;
      workerDone = false;
      workerErr = DIRECT_OTA_ERR_NONE;
      workerImgBuf = nullptr;
      if (job == WorkerJob::DOWNLOAD_TARGET) {
        target = reqTarget;
      }
    }
    portEXIT_CRITICAL(&mux);

    if (job == WorkerJob::NONE) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }

    uint8_t err = DIRECT_OTA_ERR_NONE;
    uint8_t *downloaded = nullptr;

    if (job == WorkerJob::FETCH_MANIFEST) {
      err = runFetchManifestJob();
    } else if (job == WorkerJob::DOWNLOAD_TARGET) {
      err = runDownloadTargetJob(target, downloaded);
    }

    portENTER_CRITICAL(&mux);
    workerErr = err;
    workerImgBuf = downloaded;
    workerBusy = false;
    workerDone = true;
    portEXIT_CRITICAL(&mux);
  }
}

bool ensureWorkerStarted() {
  bool shouldCreate = false;
  bool alreadyUp = false;

  portENTER_CRITICAL(&mux);
  if (workerHandle != nullptr) {
    alreadyUp = true;
  } else if (!workerStarting) {
    workerStarting = true;
    shouldCreate = true;
  }
  portEXIT_CRITICAL(&mux);

  if (alreadyUp) return true;
  if (!shouldCreate) return false;

  TaskHandle_t h = nullptr;
  BaseType_t ok = xTaskCreatePinnedToCoreWithCaps(
      workerTaskFn, "cloudota", kWorkerStackBytes, nullptr, kWorkerPriority,
      &h, kWorkerCore, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ok != pdPASS || h == nullptr) {
    ok = xTaskCreatePinnedToCore(
        workerTaskFn, "cloudota", kWorkerStackBytes, nullptr, kWorkerPriority,
        &h, kWorkerCore);
  }

  portENTER_CRITICAL(&mux);
  if (ok == pdPASS && h != nullptr) {
    workerHandle = h;
  }
  workerStarting = false;
  portEXIT_CRITICAL(&mux);

  return ok == pdPASS && h != nullptr;
}

bool dispatchWorkerJob(WorkerJob job, const ManifestImage *target) {
  if (!ensureWorkAllocated() || !ensureWorkerStarted()) return false;

  TaskHandle_t h = nullptr;
  portENTER_CRITICAL(&mux);
  if (workerBusy || reqJob != WorkerJob::NONE) {
    portEXIT_CRITICAL(&mux);
    return false;
  }
  reqJob = job;
  if (target) reqTarget = *target;
  workerDone = false;
  workerErr = DIRECT_OTA_ERR_NONE;
  workerImgBuf = nullptr;
  workerPhase = (job == WorkerJob::DOWNLOAD_TARGET)
                    ? DIRECT_OTA_PHASE_DOWNLOADING
                    : DIRECT_OTA_PHASE_CHECKING;
  workerPercent = 0;
  workerBytes = 0;
  h = workerHandle;
  portEXIT_CRITICAL(&mux);

  if (h) xTaskNotifyGive(h);
  return true;
}

// ── Core-1 install flow helpers ──────────────────────────────────────────

void failOta(uint8_t err) {
  freeActiveImage();
  if (state == InternalState::INSTALL_LOCAL) {
    localRx.abort();
    faucetApplyOta(false, 0);
  } else if (state == InternalState::INSTALL_REMOTE) {
    baseLinkSendOtaSrc(MSG_OTA_ABORT, nullptr, 0);
  }
  state = InternalState::IDLE;
  installAfterCheck = false;
  silentAutoCheck = false;
  autoInstallRun = false;
  autoUpdateCooldownActive = true;
  autoUpdateCooldownAtMs = millis();
  setPublicState(DIRECT_OTA_PHASE_FAILED, pubTarget, pubKind, pubPercent,
                 pubStepDone, pubStepTotal, err, pubBytesDone);
  broadcastStatusNow(true);
}

void startNextPlanDownload() {
  if (!work || planIdx >= planCount) {
    state = InternalState::IDLE;
    autoInstallRun = false;
    setPublicState(DIRECT_OTA_PHASE_DONE, OTA_TGT_NONE, OTA_KIND_APP, 100,
                   planCount, planCount, DIRECT_OTA_ERR_NONE, 0);
    setPublicAvailability(false, "");
    setPublicInfo(0, "");
    baseLinkSendOtaSrc(MSG_VERSIONS_QUERY, nullptr, 0);
    broadcastStatusNow(true);
    broadcastInfoNow(false);
    return;
  }

  const uint8_t slot = planSlots[planIdx];
  const ManifestImage &img = work->manifest[slot];
  imgTarget = img.otaTarget;
  imgKind = img.otaKind;
  imgSize = img.bytes;
  imgCrc32 = img.crc32;

  if (!isWifiConnected()) {
    failOta(DIRECT_OTA_ERR_NO_WIFI);
    return;
  }

  setPublicState(DIRECT_OTA_PHASE_DOWNLOADING, imgTarget, imgKind, 0,
                 planIdx, planCount, DIRECT_OTA_ERR_NONE, 0);
  broadcastStatusNow(true);

  if (!dispatchWorkerJob(WorkerJob::DOWNLOAD_TARGET, &img)) {
    failOta(DIRECT_OTA_ERR_NO_MEM);
    return;
  }
  state = InternalState::WAIT_DOWNLOAD;
}

void beginInstallAfterManifest() {
  if (!work) {
    failOta(DIRECT_OTA_ERR_NO_MEM);
    return;
  }

  if (haveTelemetry && direct_ota_policy::isMachineBusy(lastTelemetry)) {
    if (autoInstallRun) {
      state = InternalState::IDLE;
      autoInstallRun = false;
      return;
    }
    failOta(DIRECT_OTA_ERR_MACHINE_BUSY);
    return;
  }

  const uint8_t mask = (installMask == 0) ? DIRECT_OTA_MASK_ALL : installMask;
  const bool behindOnly = (mask == DIRECT_OTA_MASK_ALL);

  planCount = 0;
  planIdx = 0;
  for (uint8_t s = 0; s < SLOT_COUNT; ++s) {
    const ManifestImage &img = work->manifest[s];
    if (!img.present || !img.available) continue;
    if ((img.maskBit & mask) == 0) continue;
    if (behindOnly && !isManifestImageBehind(img)) continue;
    planSlots[planCount++] = s;
  }

  if (planCount == 0) {
    state = InternalState::IDLE;
    autoInstallRun = false;
    setPublicState(DIRECT_OTA_PHASE_DONE, OTA_TGT_NONE, OTA_KIND_APP, 100,
                   0, 0, DIRECT_OTA_ERR_NONE, 0);
    broadcastStatusNow(true);
    return;
  }

  startNextPlanDownload();
}

void startLocalFlash() {
  if (!imgBuf || imgSize == 0) {
    failOta(DIRECT_OTA_ERR_FLASH);
    return;
  }
  faucetApplyOta(true, 0);
  localLastUiPct = 0;
  if (!localRx.begin(imgSize, imgCrc32, OTA_KIND_APP)) {
    faucetApplyOta(false, 0);
    failOta(DIRECT_OTA_ERR_FLASH);
    return;
  }
  setPublicState(DIRECT_OTA_PHASE_INSTALLING, OTA_TGT_FAUCET, OTA_KIND_APP, 0,
                 planIdx, planCount, DIRECT_OTA_ERR_NONE, 0);
  broadcastStatusNow(true);
  state = InternalState::INSTALL_LOCAL;
}

void sendRemoteBegin() {
  OtaSrcBeginPayload src{};
  src.size = imgSize;
  src.crc32 = imgCrc32;
  src.chunk = (imgTarget == OTA_TGT_ENCLOSURE) ? OTA_CHUNK_J9 : OTA_CHUNK_J3;
  src.kind = imgKind;
  src.target = imgTarget;
  baseLinkSendOtaSrc(MSG_OTA_SRC_BEGIN, &src, sizeof(src));
  remoteBeginAtMs = millis();
}

void startRemoteFlash() {
  if (!imgBuf || imgSize == 0) {
    failOta(DIRECT_OTA_ERR_FLASH);
    return;
  }
  remoteSawNeed = false;
  pendingNeedOff = 0;
  pendingNeedRem = 0;
  remoteStartAtMs = millis();
  remoteProgressMs = remoteStartAtMs;

  setPublicState(DIRECT_OTA_PHASE_INSTALLING, imgTarget, imgKind, 0,
                 planIdx, planCount, DIRECT_OTA_ERR_NONE, 0);
  broadcastStatusNow(true);

  state = InternalState::INSTALL_REMOTE;
  sendRemoteBegin();
}

void pumpRemoteSrcData() {
  if (!work || !imgBuf || state != InternalState::INSTALL_REMOTE) return;
  while (pendingNeedRem > 0) {
    const uint16_t chunk =
        pendingNeedRem > OTA_CHUNK_J3 ? OTA_CHUNK_J3 : static_cast<uint16_t>(pendingNeedRem);
    if (pendingNeedOff + chunk > imgSize) {
      pendingNeedRem = 0;
      return;
    }
    memcpy(work->srcFrameBuf, &pendingNeedOff, 4);
    memcpy(work->srcFrameBuf + 4, imgBuf + pendingNeedOff, chunk);
    if (!baseLinkSendOtaSrc(MSG_OTA_SRC_DATA, work->srcFrameBuf,
                            static_cast<uint16_t>(4 + chunk))) {
      return;  // TinyProto TX window momentarily full; retry next loop pass
    }
    pendingNeedOff += chunk;
    pendingNeedRem -= chunk;

    const uint32_t done = pendingNeedOff;
    const uint8_t pct = imgSize > 0
                            ? static_cast<uint8_t>((static_cast<uint64_t>(done) * 100u) / imgSize)
                            : 0;
    setPublicState(DIRECT_OTA_PHASE_INSTALLING, imgTarget, imgKind, pct,
                   planIdx, planCount, DIRECT_OTA_ERR_NONE, done);
    remoteProgressMs = millis();
  }
}

void launchManifestCheck(bool isInstall, uint8_t mask, bool isSilentAuto) {
  if (!isWifiConnected()) {
    if (!isSilentAuto) {
      setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                     0, 0, DIRECT_OTA_ERR_NO_WIFI, 0);
      broadcastStatusNow(true);
    }
    return;
  }
  if (!isCapable()) {
    if (!isSilentAuto) {
      setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                     0, 0, DIRECT_OTA_ERR_NO_MEM, 0);
      broadcastStatusNow(true);
    }
    return;
  }
  if (cloudOtaActive() || bleOtaTarget() != OTA_TGT_NONE || bleImageBusy()) {
    if (!isSilentAuto) {
      // Only report BUSY if another subsystem owns OTA; if cloudOta itself is
      // already running, broadcast its live status instead of clobbering it.
      if (!cloudOtaActive()) {
        setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                       0, 0, DIRECT_OTA_ERR_BUSY, 0);
      }
      broadcastStatusNow(true);
    }
    return;
  }

  silentAutoCheck = isSilentAuto;
  installAfterCheck = isInstall;
  installMask = mask;

  if (!isSilentAuto) {
    setPublicState(DIRECT_OTA_PHASE_CHECKING, OTA_TGT_NONE, OTA_KIND_APP, 0,
                   0, 0, DIRECT_OTA_ERR_NONE, 0);
    broadcastStatusNow(true);
  }

  if (!dispatchWorkerJob(WorkerJob::FETCH_MANIFEST, nullptr)) {
    silentAutoCheck = false;
    installAfterCheck = false;
    if (!isSilentAuto) {
      setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                     0, 0, DIRECT_OTA_ERR_NO_MEM, 0);
      broadcastStatusNow(true);
    }
    return;
  }

  state = InternalState::WAIT_MANIFEST;
}

}  // namespace

void cloudOtaBegin() {
  ensureWorkAllocated();
  setPublicState(DIRECT_OTA_PHASE_IDLE, OTA_TGT_NONE, OTA_KIND_APP, 0,
                 0, 0, DIRECT_OTA_ERR_NONE, 0);
  setPublicAvailability(false, "");
}

bool cloudOtaActive() {
  return state != InternalState::IDLE;
}

bool cloudOtaUpdateAvailable() {
  bool avail = false;
  portENTER_CRITICAL(&mux);
  avail = pubUpdateAvail;
  portEXIT_CRITICAL(&mux);
  return avail;
}

void cloudOtaOnVersions(const VersionsPayload &v) {
  cachedVersions = v;
  haveVersions = true;
  if (work) {
    refreshAvailabilityFromManifest();
  }
}

void cloudOtaOnTelemetry(const CloudTelemetryPayload &t) {
  lastTelemetry = t;
  haveTelemetry = true;
}

void cloudOtaSetAutoUpdate(bool enabled) {
  autoUpdateEnabled = enabled;
  portENTER_CRITICAL(&mux);
  pubAutoUpdate = enabled;
  portEXIT_CRITICAL(&mux);
  broadcastInfoNow(false);
}

void cloudOtaOnCmd(uint8_t action, uint8_t targetMask) {
  if (action == DIRECT_OTA_ACT_QUERY) {
    broadcastStatusNow(true);
    broadcastInfoNow(true);
    return;
  }
  if (action == DIRECT_OTA_ACT_CHECK) {
    if (cloudOtaActive()) {
      broadcastStatusNow(true);
      return;
    }
    launchManifestCheck(false, DIRECT_OTA_MASK_ALL, false);
    return;
  }
  if (action == DIRECT_OTA_ACT_INSTALL) {
    if (cloudOtaActive()) {
      broadcastStatusNow(true);
      return;
    }
    if (haveTelemetry && direct_ota_policy::isMachineBusy(lastTelemetry)) {
      setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                     0, 0, DIRECT_OTA_ERR_MACHINE_BUSY, 0);
      broadcastStatusNow(true);
      return;
    }
    autoInstallRun = false;
    const uint8_t mask = (targetMask == 0) ? DIRECT_OTA_MASK_ALL : targetMask;
    launchManifestCheck(true, mask, false);
    return;
  }
}

bool cloudOtaOnSrcNeed(uint32_t offset, uint16_t len) {
  if (state != InternalState::INSTALL_REMOTE || !imgBuf) return false;
  if (offset >= imgSize || len == 0) return true;
  const uint32_t avail = imgSize - offset;
  const uint32_t take = static_cast<uint32_t>(len) < avail ? static_cast<uint32_t>(len) : avail;
  remoteSawNeed = true;
  remoteProgressMs = millis();
  pendingNeedOff = offset;
  pendingNeedRem = take;
  pumpRemoteSrcData();
  return true;
}

bool cloudOtaOnSrcEnd(const OtaStatePayload &st) {
  if (state != InternalState::INSTALL_REMOTE) return false;

  freeActiveImage();
  if (st.state != OTA_STATE_DONE) {
    failOta(DIRECT_OTA_ERR_FLASH);
    return true;
  }

  ++planIdx;
  setPublicState(DIRECT_OTA_PHASE_INSTALLING, imgTarget, imgKind, 100,
                 planIdx, planCount, DIRECT_OTA_ERR_NONE, 0);
  broadcastStatusNow(true);

  baseLinkSendOtaSrc(MSG_VERSIONS_QUERY, nullptr, 0);

  if (planIdx < planCount) {
    recoveryStartMs = millis();
    recoveryQueried = false;
    state = InternalState::WAIT_RECOVERY;
  } else {
    state = InternalState::IDLE;
    autoInstallRun = false;
    setPublicState(DIRECT_OTA_PHASE_DONE, OTA_TGT_NONE, OTA_KIND_APP, 100,
                   planCount, planCount, DIRECT_OTA_ERR_NONE, 0);
    setPublicAvailability(false, "");
    setPublicInfo(0, "");
    broadcastStatusNow(true);
    broadcastInfoNow(false);
  }
  return true;
}

void cloudOtaFillState(DirectOtaStatePayload &out) {
  memset(&out, 0, sizeof(out));
  portENTER_CRITICAL(&mux);
  out.phase = pubPhase;
  out.target = pubTarget;
  out.kind = pubKind;
  out.percent = pubPercent;
  out.stepDone = pubStepDone;
  out.stepTotal = pubStepTotal;
  out.err = pubErr;
  out.bytesDone = pubBytesDone;
  if (pubUpdateAvail) out.flags |= DIRECT_OTA_F_UPDATE_AVAIL;
  memcpy(out.availVersion, pubAvailVer, sizeof(out.availVersion));
  portEXIT_CRITICAL(&mux);

  if (isCapable()) out.flags |= DIRECT_OTA_F_CAPABLE;
  if (isWifiConnected()) out.flags |= DIRECT_OTA_F_WIFI_UP;
}

void cloudOtaFillBleStatus(BleDirectOtaStatusPayload &out) {
  DirectOtaStatePayload full{};
  cloudOtaFillState(full);
  out.phase = full.phase;
  out.target = full.target;
  out.kind = full.kind;
  out.percent = full.percent;
  out.stepDone = full.stepDone;
  out.stepTotal = full.stepTotal;
  out.err = full.err;
  out.flags = full.flags;
  out.bytesDone = full.bytesDone;
}

void cloudOtaFillInfo(DirectOtaInfoPayload &out) {
  memset(&out, 0, sizeof(out));
  portENTER_CRITICAL(&mux);
  out.estSeconds = pubEstSeconds;
  out.autoUpdate = pubAutoUpdate ? 1 : 0;
  memcpy(out.summary, pubSummary, sizeof(out.summary));
  out.summary[sizeof(out.summary) - 1] = '\0';
  portEXIT_CRITICAL(&mux);
}

void cloudOtaService() {
  const uint32_t now = millis();

  // Track J3 reconnects so enclosure Settings -> Updates always gets fresh status & info.
  BaseLinkStatus link{};
  baseLinkReadStatus(link);
  if (link.connectionGeneration != lastBaseConnGen) {
    lastBaseConnGen = link.connectionGeneration;
    haveLastBroadcast = false;
    haveLastInfoBroadcast = false;
  }

  // Re-broadcast OTA status as soon as cloud_link resumes or a remote phone
  // attaches after the download pause.
  const bool cloudOnline = cloudLinkConnected();
  const uint8_t cloudPhones = cloudLinkActiveCount();
  if (((cloudOnline && !lastCloudOnline) || (cloudPhones > lastCloudPhones)) &&
      (cloudOtaActive() || pubPhase != DIRECT_OTA_PHASE_IDLE)) {
    BleDirectOtaStatusPayload bleSt{};
    cloudOtaFillBleStatus(bleSt);
    bleLinkBroadcastDirectOtaStatus(bleSt);
  }
  lastCloudOnline = cloudOnline;
  lastCloudPhones = cloudPhones;

  // Track home Wi-Fi connectivity for auto-check scheduling & WIFI_UP flag updates.
  const bool wifiUp = isWifiConnected();
  if (wifiUp && !lastWifiUp) {
    nextAutoCheckAtMs = now + kAutoCheckFirstMs;
  } else if (!wifiUp && lastWifiUp) {
    nextAutoCheckAtMs = 0;
  }
  lastWifiUp = wifiUp;

  if (autoUpdateCooldownActive &&
      static_cast<uint32_t>(now - autoUpdateCooldownAtMs) >=
          direct_ota_policy::kAutoUpdateFailCooldownMs) {
    autoUpdateCooldownActive = false;
  }

  // ── State machine ───────────────────────────────────────────────────────
  switch (state) {
    case InternalState::IDLE: {
      if (wifiUp && isCapable() && autoUpdateEnabled && cloudOtaUpdateAvailable() &&
          bleOtaTarget() == OTA_TGT_NONE && !bleImageBusy()) {
        RtcSetPayload localNow{};
        const bool timeValid = cloudLinkLocalTime(localNow);
        if (direct_ota_policy::shouldTriggerAutoUpdate(
                autoUpdateEnabled, cloudOtaUpdateAvailable(),
                true, haveTelemetry, lastTelemetry,
                timeValid, localNow.hour, autoUpdateCooldownActive)) {
          autoInstallRun = true;
          launchManifestCheck(true, DIRECT_OTA_MASK_ALL, true);
          if (state == InternalState::IDLE) {
            autoInstallRun = false;
            autoUpdateCooldownActive = true;
            autoUpdateCooldownAtMs = now;
          }
          break;
        }
      }
      if (wifiUp && nextAutoCheckAtMs != 0 &&
          static_cast<int32_t>(now - nextAutoCheckAtMs) >= 0 &&
          bleOtaTarget() == OTA_TGT_NONE && !bleImageBusy() &&
          (pubPhase == DIRECT_OTA_PHASE_IDLE || pubPhase == DIRECT_OTA_PHASE_DONE)) {
        nextAutoCheckAtMs = now + kAutoCheckPeriodMs;
        launchManifestCheck(false, DIRECT_OTA_MASK_ALL, true);
      }
      break;
    }

    case InternalState::WAIT_MANIFEST: {
      bool done = false;
      uint8_t err = DIRECT_OTA_ERR_NONE;
      portENTER_CRITICAL(&mux);
      done = workerDone;
      err = workerErr;
      if (done) workerDone = false;
      portEXIT_CRITICAL(&mux);

      if (!done) break;

      if (err != DIRECT_OTA_ERR_NONE) {
        const bool wasSilent = silentAutoCheck;
        const bool wasInstall = installAfterCheck;
        state = InternalState::IDLE;
        silentAutoCheck = false;
        installAfterCheck = false;
        autoInstallRun = false;
        if (wasInstall) {
          autoUpdateCooldownActive = true;
          autoUpdateCooldownAtMs = now;
        }
        if (!wasSilent) {
          setPublicState(DIRECT_OTA_PHASE_FAILED, OTA_TGT_NONE, OTA_KIND_APP, 0,
                         0, 0, err, 0);
          broadcastStatusNow(true);
        }
        break;
      }

      if (work) {
        memcpy(work->manifest, work->parsedManifest, sizeof(work->manifest));
        work->manifestMeta = work->parsedMeta;
      }
      refreshAvailabilityFromManifest();

      const bool doInstall = installAfterCheck;
      const bool wasSilent = silentAutoCheck;
      installAfterCheck = false;
      silentAutoCheck = false;

      if (doInstall) {
        beginInstallAfterManifest();
      } else {
        state = InternalState::IDLE;
        if (!wasSilent) {
          setPublicState(DIRECT_OTA_PHASE_IDLE, OTA_TGT_NONE, OTA_KIND_APP, 0,
                         0, 0, DIRECT_OTA_ERR_NONE, 0);
        }
        broadcastStatusNow(true);
      }
      break;
    }

    case InternalState::WAIT_DOWNLOAD: {
      bool done = false;
      uint8_t err = DIRECT_OTA_ERR_NONE;
      uint8_t wPhase = DIRECT_OTA_PHASE_DOWNLOADING;
      uint8_t wPct = 0;
      uint32_t wBytes = 0;
      uint8_t *buf = nullptr;

      portENTER_CRITICAL(&mux);
      done = workerDone;
      err = workerErr;
      wPhase = workerPhase;
      wPct = workerPercent;
      wBytes = workerBytes;
      if (done) {
        buf = workerImgBuf;
        workerImgBuf = nullptr;
        workerDone = false;
      }
      portEXIT_CRITICAL(&mux);

      setPublicState(wPhase, imgTarget, imgKind, wPct,
                     planIdx, planCount, DIRECT_OTA_ERR_NONE, wBytes);

      if (!done) break;

      if (err != DIRECT_OTA_ERR_NONE || !buf) {
        if (buf) free(buf);
        failOta(err != DIRECT_OTA_ERR_NONE ? err : DIRECT_OTA_ERR_VERIFY);
        break;
      }

      imgBuf = buf;
      if (imgTarget == OTA_TGT_FAUCET) {
        startLocalFlash();
      } else {
        startRemoteFlash();
      }
      break;
    }

    case InternalState::INSTALL_LOCAL: {
      if (!imgBuf || !localRx.active()) {
        failOta(DIRECT_OTA_ERR_FLASH);
        break;
      }
      const uint32_t off = localRx.nextOffset();
      const uint32_t rem = imgSize - off;
      const uint16_t chunk = rem > kLocalFlashChunk ? kLocalFlashChunk : static_cast<uint16_t>(rem);
      if (!localRx.write(off, imgBuf + off, chunk)) {
        faucetApplyOta(false, 0);
        failOta(DIRECT_OTA_ERR_FLASH);
        break;
      }

      const uint32_t doneBytes = localRx.nextOffset();
      const uint8_t pct =
          static_cast<uint8_t>((static_cast<uint64_t>(doneBytes) * 100u) / imgSize);
      if (pct != localLastUiPct) {
        localLastUiPct = pct;
        faucetApplyOta(true, pct);
      }
      setPublicState(DIRECT_OTA_PHASE_INSTALLING, OTA_TGT_FAUCET, OTA_KIND_APP, pct,
                     planIdx, planCount, DIRECT_OTA_ERR_NONE, doneBytes);

      if (doneBytes >= imgSize) {
        const bool ok = localRx.finish();
        freeActiveImage();
        if (!ok) {
          faucetApplyOta(false, 0);
          failOta(DIRECT_OTA_ERR_FLASH);
          break;
        }
        faucetApplyOta(true, 100);
        ++planIdx;
        setPublicState(DIRECT_OTA_PHASE_REBOOTING, OTA_TGT_FAUCET, OTA_KIND_APP, 100,
                       planIdx, planCount, DIRECT_OTA_ERR_NONE, doneBytes);
        setPublicAvailability(false, "");
        broadcastStatusNow(true);
        rebootAtMs = millis() + kLocalRebootDelayMs;
        state = InternalState::REBOOT_LOCAL;
      }
      break;
    }

    case InternalState::REBOOT_LOCAL: {
      if (static_cast<int32_t>(now - rebootAtMs) >= 0) {
        Serial.println("CLOUD:OTA rebooting faucet into new image");
        delay(50);
        ESP.restart();
      }
      break;
    }

    case InternalState::INSTALL_REMOTE: {
      pumpRemoteSrcData();
      if (!remoteSawNeed) {
        if (now - remoteStartAtMs >= kRemoteBeginGiveupMs) {
          failOta(DIRECT_OTA_ERR_FLASH);
          break;
        }
        if (now - remoteBeginAtMs >= kRemoteBeginRetryMs) {
          sendRemoteBegin();
        }
      } else if (now - remoteProgressMs >= kRemoteStallMs) {
        failOta(DIRECT_OTA_ERR_FLASH);
        break;
      }
      break;
    }

    case InternalState::WAIT_RECOVERY: {
      const uint32_t elapsed = now - recoveryStartMs;
      if (!recoveryQueried && elapsed >= 6000 && link.connected) {
        recoveryQueried = true;
        baseLinkSendOtaSrc(MSG_VERSIONS_QUERY, nullptr, 0);
      }
      const bool nextNeedsJ3 = (planIdx < planCount) && (planSlots[planIdx] != SLOT_FAUCET);
      const bool readyTime = elapsed >= kPostTargetWaitMs;
      const bool j3Ready = !nextNeedsJ3 || link.connected || (elapsed >= kPostTargetMaxWaitMs);
      if (readyTime && j3Ready) {
        if (link.connected) {
          baseLinkSendOtaSrc(MSG_VERSIONS_QUERY, nullptr, 0);
        }
        startNextPlanDownload();
      }
      break;
    }
  }

  broadcastStatusNow(false);
  broadcastInfoNow(false);
}
