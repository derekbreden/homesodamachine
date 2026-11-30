#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "proto_msg.h"

// ════════════════════════════════════════════════════════════
//  Authenticated Wi-Fi LAN phone transport — shared wire spec
// ════════════════════════════════════════════════════════════
//
// Carries the exact same [type:1][len:2 LE][payload] frames as BLE NUS over a
// mutually-authenticated, AES-256-GCM encrypted TCP stream on the local
// network. Credentials (keyId + 256-bit secret) are silently provisioned over
// an already-bonded BLE link so a phone already connected to the machine gains
// home-wide Wi-Fi reach as soon as Wi-Fi is configured on the enclosure.

// New BLE/LAN/Cloud control frames (same [type:1][len:2 LE][payload] framing).
constexpr uint8_t BLE_FRAME_LAN_CRED_REQ     = 0x28;  // phone → board (BLE bonded only): empty
constexpr uint8_t BLE_FRAME_LAN_CRED         = 0x29;  // board → phone: BleLanCredPayload
constexpr uint8_t BLE_FRAME_LAN_HINT         = 0x2A;  // board → phone: BleLanHintPayload
constexpr uint8_t BLE_FRAME_PING             = 0x2B;  // either → either: up to 16 B opaque echo
constexpr uint8_t BLE_FRAME_PONG             = 0x2C;  // either → either: echoes PING payload
constexpr uint8_t BLE_FRAME_CLOUD_CRED_REQ   = 0x2D;  // phone → board (bonded BLE / auth stream): empty
constexpr uint8_t BLE_FRAME_CLOUD_CRED       = 0x2E;  // board → phone: BleCloudCredPayload
constexpr uint8_t BLE_FRAME_DIRECT_OTA_START = 0x2F;  // phone → board (trusted): DirectOtaCmdPayload
constexpr uint8_t BLE_FRAME_DIRECT_OTA_STATUS= 0x30;  // board → phone: BleDirectOtaStatusPayload
constexpr uint8_t BLE_FRAME_DIRECT_OTA_QUERY = 0x31;  // phone → board: empty
constexpr uint8_t BLE_FRAME_PHONE_NAME       = 0x32;  // phone → board (BLE bonded/trusted): 1..24 B UTF-8 phone name
constexpr uint8_t BLE_FRAME_TRUST_LIST_REQ   = 0x33;  // phone → board (trusted): empty
constexpr uint8_t BLE_FRAME_TRUST_LIST_RESP  = 0x34;  // board → phone: BleTrustListEntryPayload (one per phone, or total=0)
constexpr uint8_t BLE_FRAME_TRUST_REVOKE     = 0x35;  // phone → board (trusted BLE): BleTrustRevokePayload
constexpr uint8_t BLE_FRAME_TRUST_REVOKE_RESP= 0x36;  // board → phone: BleTrustRevokeRespPayload
constexpr uint8_t BLE_FRAME_FACTORY_RESET    = 0x37;  // phone → board (trusted BLE only): FactoryResetPayload ("FRST")

constexpr uint8_t TRUST_REVOKE_BY_INDEX = 0;
constexpr uint8_t TRUST_REVOKE_BY_KEYID = 1;
constexpr uint8_t TRUST_REVOKE_ALL      = 2;

constexpr uint8_t TRUST_LIST_F_CURRENT  = 1 << 0;  // entry is the requesting phone
constexpr uint8_t TRUST_LIST_F_HAS_KEY  = 1 << 1;  // keyId[8] is valid (remote LAN/Cloud provisioned)

constexpr size_t  PHONE_NAME_MAX        = 24;

constexpr uint8_t LAN_CRED_F_VALID   = 0x01;
constexpr uint8_t LAN_CRED_F_WIFI_UP = 0x02;
constexpr uint8_t LAN_HINT_F_WIFI_UP = 0x01;

constexpr uint8_t CLOUD_CRED_F_VALID   = 0x01;
constexpr uint8_t CLOUD_CRED_F_ONLINE  = 0x02;
constexpr uint8_t CLOUD_CRED_F_WIFI_UP = 0x04;

constexpr size_t   CLOUD_TOKEN_LEN    = 32;
constexpr uint16_t CLOUD_HANDLE_BASE  = 0x0200;
constexpr uint8_t  CLOUD_MAX_LINKS    = 3;

constexpr uint16_t LAN_TCP_PORT       = 47382;
constexpr uint8_t  LAN_PROTO_VER      = 1;
constexpr uint8_t  LAN_MAGIC[4]       = {'H', 'S', 'M', 'L'};
constexpr size_t   LAN_KEY_ID_LEN     = 8;
constexpr size_t   LAN_SECRET_LEN     = 32;
constexpr size_t   LAN_NONCE_LEN      = 32;
constexpr size_t   LAN_MAC_LEN        = 32;
constexpr size_t   LAN_TAG_LEN        = 16;
constexpr size_t   LAN_GCM_NONCE_LEN  = 12;
constexpr size_t   LAN_GCM_AAD_LEN    = 11;
constexpr size_t   LAN_TRANSCRIPT_LEN = 80;  // 4 + 1 + 3 + 8 + 32 + 32
constexpr size_t   LAN_HKDF_INFO_LEN  = 13;  // "hsm-lan-v1" (10) + unit (3)
constexpr size_t   LAN_CLIENT_HELLO_LEN = 45; // 4 + 1 + 8 + 32
constexpr size_t   LAN_SERVER_HELLO_LEN = 68; // 1 + 3 + 32 + 32

constexpr uint8_t  LAN_DIR_C2S        = 'C';  // 0x43 client → server
constexpr uint8_t  LAN_DIR_S2C        = 'S';  // 0x53 server → client

constexpr uint8_t  LAN_HELLO_OK        = 0;
constexpr uint8_t  LAN_HELLO_BAD_REQ   = 1;
constexpr uint8_t  LAN_HELLO_AUTH_FAIL = 2;
constexpr uint8_t  LAN_HELLO_NOT_READY = 3;
constexpr uint8_t  LAN_HELLO_BUSY      = 4;

constexpr uint16_t LAN_MAX_FRAME      = 560;  // matches ble_link RX_FRAME
constexpr uint16_t LAN_LINK_MTU       = 517;  // virtual ATT MTU for LAN peers
constexpr uint16_t LAN_HANDLE_BASE    = 0x0100;
constexpr uint8_t  LAN_MAX_LINKS      = 3;

struct __attribute__((packed)) BleLanCredPayload {
  uint8_t  flags;                    // LAN_CRED_F_*
  uint8_t  protoVer;                 // LAN_PROTO_VER
  uint16_t port;                     // LE, LAN_TCP_PORT
  uint32_t ip;                       // IPv4 octets [a,b,c,d] in memory (LE uint32)
  uint8_t  keyId[LAN_KEY_ID_LEN];
  uint8_t  secret[LAN_SECRET_LEN];
};

struct __attribute__((packed)) BleLanHintPayload {
  uint8_t  flags;                    // LAN_HINT_F_*
  uint8_t  protoVer;                 // LAN_PROTO_VER
  uint16_t port;                     // LE, LAN_TCP_PORT
  uint32_t ip;                       // IPv4 octets [a,b,c,d] in memory (LE uint32)
};

struct __attribute__((packed)) BleCloudCredPayload {
  uint8_t  flags;                         // CLOUD_CRED_F_*
  uint8_t  protoVer;                      // LAN_PROTO_VER
  uint16_t reserved;
  uint8_t  cloudToken[CLOUD_TOKEN_LEN];   // per-machine relay/push token
};

struct __attribute__((packed)) BleDirectOtaStatusPayload {
  uint8_t  phase;      // DIRECT_OTA_PHASE_*
  uint8_t  target;     // OTA_TGT_*
  uint8_t  kind;       // OTA_KIND_*
  uint8_t  percent;    // 0..100
  uint8_t  stepDone;
  uint8_t  stepTotal;
  uint8_t  err;        // DIRECT_OTA_ERR_*
  uint8_t  flags;      // DIRECT_OTA_F_*
  uint32_t bytesDone;  // LE
};

struct __attribute__((packed)) BleTrustListEntryPayload {
  uint8_t index;                    // 0..TRUST_MAX-1
  uint8_t total;                    // total trusted phones (0 => empty list)
  uint8_t flags;                    // TRUST_LIST_F_*
  uint8_t keyId[LAN_KEY_ID_LEN];    // valid when TRUST_LIST_F_HAS_KEY set
  uint8_t nameLen;                  // 0..PHONE_NAME_MAX
  char    name[PHONE_NAME_MAX];     // UTF-8 bytes, NUL-padded
};

struct __attribute__((packed)) BleTrustRevokePayload {
  uint8_t mode;                     // TRUST_REVOKE_*
  uint8_t arg[LAN_KEY_ID_LEN];      // arg[0]=index for BY_INDEX; keyId[8] for BY_KEYID; 0s for ALL
};

struct __attribute__((packed)) BleTrustRevokeRespPayload {
  uint8_t ok;                       // 1 = succeeded, 0 = rejected/not found
  uint8_t remaining;                // trusted phone count after revoke
};

static_assert(sizeof(BleLanCredPayload) == 48, "BleLanCredPayload size");
static_assert(sizeof(BleLanHintPayload) == 8, "BleLanHintPayload size");
static_assert(sizeof(BleCloudCredPayload) == 36, "BleCloudCredPayload size");
static_assert(sizeof(BleDirectOtaStatusPayload) == 12, "BleDirectOtaStatusPayload size");
static_assert(sizeof(BleTrustListEntryPayload) == 36, "BleTrustListEntryPayload size");
static_assert(sizeof(BleTrustRevokePayload) == 9, "BleTrustRevokePayload size");
static_assert(sizeof(BleTrustRevokeRespPayload) == 2, "BleTrustRevokeRespPayload size");

namespace lan_policy {

inline bool isLanHandle(uint16_t handle) {
  return handle >= LAN_HANDLE_BASE &&
         handle < static_cast<uint16_t>(LAN_HANDLE_BASE + LAN_MAX_LINKS);
}

inline bool isCloudHandle(uint16_t handle) {
  return handle >= CLOUD_HANDLE_BASE &&
         handle < static_cast<uint16_t>(CLOUD_HANDLE_BASE + CLOUD_MAX_LINKS);
}

inline bool isStreamHandle(uint16_t handle) {
  return isLanHandle(handle) || isCloudHandle(handle);
}

inline void formatHexLower(const uint8_t *bytes, size_t len, char *out) {
  static const char kHex[] = "0123456789abcdef";
  for (size_t i = 0; i < len; ++i) {
    out[i * 2]     = kHex[(bytes[i] >> 4) & 0x0Fu];
    out[i * 2 + 1] = kHex[bytes[i] & 0x0Fu];
  }
  out[len * 2] = '\0';
}

inline bool ctEqual(const uint8_t *a, const uint8_t *b, size_t len) {
  uint8_t diff = 0;
  for (size_t i = 0; i < len; ++i) {
    diff |= static_cast<uint8_t>(a[i] ^ b[i]);
  }
  return diff == 0;
}

inline void writeLe16(uint8_t *dst, uint16_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFFu);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline uint16_t readLe16(const uint8_t *src) {
  return static_cast<uint16_t>(src[0]) |
         (static_cast<uint16_t>(src[1]) << 8);
}

inline void writeLe64(uint8_t *dst, uint64_t v) {
  for (size_t i = 0; i < 8; ++i) {
    dst[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
  }
}

inline void buildTranscript(uint8_t out[LAN_TRANSCRIPT_LEN],
                            const uint8_t unit[3],
                            const uint8_t keyId[LAN_KEY_ID_LEN],
                            const uint8_t clientNonce[LAN_NONCE_LEN],
                            const uint8_t serverNonce[LAN_NONCE_LEN]) {
  size_t o = 0;
  memcpy(out + o, LAN_MAGIC, 4); o += 4;
  out[o++] = LAN_PROTO_VER;
  memcpy(out + o, unit, 3); o += 3;
  memcpy(out + o, keyId, LAN_KEY_ID_LEN); o += LAN_KEY_ID_LEN;
  memcpy(out + o, clientNonce, LAN_NONCE_LEN); o += LAN_NONCE_LEN;
  memcpy(out + o, serverNonce, LAN_NONCE_LEN); o += LAN_NONCE_LEN;
}

inline void buildHkdfInfo(uint8_t out[LAN_HKDF_INFO_LEN], const uint8_t unit[3]) {
  static const uint8_t kPrefix[10] = {'h', 's', 'm', '-', 'l', 'a', 'n', '-', 'v', '1'};
  memcpy(out, kPrefix, 10);
  memcpy(out + 10, unit, 3);
}

inline void buildGcmNonce(uint8_t out[LAN_GCM_NONCE_LEN], uint8_t dir, uint64_t seq) {
  out[0] = dir;
  out[1] = 0;
  out[2] = 0;
  out[3] = 0;
  writeLe64(out + 4, seq);
}

inline void buildGcmAad(uint8_t out[LAN_GCM_AAD_LEN], uint8_t dir, uint64_t seq, uint16_t plainLen) {
  out[0] = dir;
  writeLe64(out + 1, seq);
  writeLe16(out + 9, plainLen);
}

inline bool unitIsSet(const uint8_t unit[3]) {
  return (unit[0] | unit[1] | unit[2]) != 0;
}

inline void formatUnitHexUpper(const uint8_t unit[3], char out[7]) {
  static const char kHex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < 3; ++i) {
    out[i * 2] = kHex[(unit[i] >> 4) & 0x0Fu];
    out[i * 2 + 1] = kHex[unit[i] & 0x0Fu];
  }
  out[6] = '\0';
}

inline void formatMdnsHostname(const uint8_t unit[3], char out[20]) {
  static const char kPrefix[] = "sodamachine-";
  static const char kHex[] = "0123456789abcdef";
  memcpy(out, kPrefix, 12);
  for (size_t i = 0; i < 3; ++i) {
    out[12 + i * 2] = kHex[(unit[i] >> 4) & 0x0Fu];
    out[12 + i * 2 + 1] = kHex[unit[i] & 0x0Fu];
  }
  out[18] = '\0';
}

// Over LAN, passive status/history/settings reads should not wake the kitchen
// displays, while interactive mutations and trust prompts do.
inline bool shouldWakeDisplayOnLan(uint8_t frameType, bool isMachineMutation,
                                   uint8_t trustAskType, uint8_t imgAbortType) {
  if (isMachineMutation) return true;
  if (frameType == trustAskType || frameType == imgAbortType) return true;
  return false;
}

// ── Portable FIPS 180-4 SHA-256, RFC 2104 HMAC-SHA256, RFC 5869 HKDF-SHA256 ──

struct Sha256 {
  uint32_t state[8];
  uint64_t totalBits;
  uint8_t  buf[64];
  size_t   bufLen;

  static inline uint32_t rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
  }

  void init() {
    state[0] = 0x6a09e667u; state[1] = 0xbb67ae85u;
    state[2] = 0x3c6ef372u; state[3] = 0xa54ff53au;
    state[4] = 0x510e527fu; state[5] = 0x9b05688cu;
    state[6] = 0x1f83d9abu; state[7] = 0x5be0cd19u;
    totalBits = 0;
    bufLen = 0;
  }

  void compress(const uint8_t block[64]) {
    static const uint32_t k[64] = {
      0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
      0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
      0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
      0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
      0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
      0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
      0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
      0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
      0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
      0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
      0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
      0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
      0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
      0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
      0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
      0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
             (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
             static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t t1 = h + S1 + ch + k[i] + w[i];
      const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = S0 + maj;
      h = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
  }

  void update(const uint8_t *data, size_t len) {
    totalBits += static_cast<uint64_t>(len) * 8u;
    size_t i = 0;
    if (bufLen > 0) {
      const size_t take = (64 - bufLen < len) ? (64 - bufLen) : len;
      memcpy(buf + bufLen, data, take);
      bufLen += take;
      i += take;
      if (bufLen == 64) {
        compress(buf);
        bufLen = 0;
      }
    }
    while (i + 64 <= len) {
      compress(data + i);
      i += 64;
    }
    if (i < len) {
      bufLen = len - i;
      memcpy(buf, data + i, bufLen);
    }
  }

  void finish(uint8_t out[32]) {
    buf[bufLen++] = 0x80u;
    if (bufLen > 56) {
      memset(buf + bufLen, 0, 64 - bufLen);
      compress(buf);
      bufLen = 0;
    }
    memset(buf + bufLen, 0, 56 - bufLen);
    for (int i = 0; i < 8; ++i) {
      buf[56 + i] = static_cast<uint8_t>((totalBits >> ((7 - i) * 8)) & 0xFFu);
    }
    compress(buf);
    for (int i = 0; i < 8; ++i) {
      out[i * 4]     = static_cast<uint8_t>((state[i] >> 24) & 0xFFu);
      out[i * 4 + 1] = static_cast<uint8_t>((state[i] >> 16) & 0xFFu);
      out[i * 4 + 2] = static_cast<uint8_t>((state[i] >> 8) & 0xFFu);
      out[i * 4 + 3] = static_cast<uint8_t>(state[i] & 0xFFu);
    }
  }
};

inline void hmacSha256(const uint8_t *key, size_t keyLen,
                       const uint8_t *msg, size_t msgLen,
                       uint8_t out[32]) {
  uint8_t kBlock[64];
  memset(kBlock, 0, sizeof(kBlock));
  if (keyLen > 64) {
    Sha256 h;
    h.init();
    h.update(key, keyLen);
    h.finish(kBlock);
  } else if (keyLen > 0) {
    memcpy(kBlock, key, keyLen);
  }
  uint8_t pad[64];
  for (size_t i = 0; i < 64; ++i) pad[i] = static_cast<uint8_t>(kBlock[i] ^ 0x36u);
  Sha256 inner;
  inner.init();
  inner.update(pad, 64);
  if (msgLen > 0) inner.update(msg, msgLen);
  uint8_t innerDigest[32];
  inner.finish(innerDigest);

  for (size_t i = 0; i < 64; ++i) pad[i] = static_cast<uint8_t>(kBlock[i] ^ 0x5cu);
  Sha256 outer;
  outer.init();
  outer.update(pad, 64);
  outer.update(innerDigest, 32);
  outer.finish(out);
}

inline void hkdfSha256(const uint8_t *ikm, size_t ikmLen,
                       const uint8_t *salt, size_t saltLen,
                       const uint8_t *info, size_t infoLen,
                       uint8_t *okm, size_t okmLen) {
  uint8_t zeroSalt[32];
  if (!salt || saltLen == 0) {
    memset(zeroSalt, 0, sizeof(zeroSalt));
    salt = zeroSalt;
    saltLen = sizeof(zeroSalt);
  }
  uint8_t prk[32];
  hmacSha256(salt, saltLen, ikm, ikmLen, prk);

  uint8_t t[32];
  size_t tLen = 0;
  size_t produced = 0;
  uint8_t counter = 1;
  while (produced < okmLen) {
    // HMAC(prk, t || info || counter)
    uint8_t kBlock[64];
    memset(kBlock, 0, sizeof(kBlock));
    memcpy(kBlock, prk, 32);
    uint8_t pad[64];
    for (size_t i = 0; i < 64; ++i) pad[i] = static_cast<uint8_t>(kBlock[i] ^ 0x36u);
    Sha256 inner;
    inner.init();
    inner.update(pad, 64);
    if (tLen > 0) inner.update(t, tLen);
    if (infoLen > 0) inner.update(info, infoLen);
    inner.update(&counter, 1);
    uint8_t innerDigest[32];
    inner.finish(innerDigest);

    for (size_t i = 0; i < 64; ++i) pad[i] = static_cast<uint8_t>(kBlock[i] ^ 0x5cu);
    Sha256 outer;
    outer.init();
    outer.update(pad, 64);
    outer.update(innerDigest, 32);
    outer.finish(t);
    tLen = 32;

    const size_t take = (okmLen - produced < 32) ? (okmLen - produced) : 32;
    memcpy(okm + produced, t, take);
    produced += take;
    ++counter;
  }
}

struct SessionKeys {
  uint8_t c2sKey[32];
  uint8_t s2cKey[32];
  uint8_t authKey[32];
};

inline void deriveSessionKeys(const uint8_t secret[LAN_SECRET_LEN],
                              const uint8_t unit[3],
                              const uint8_t clientNonce[LAN_NONCE_LEN],
                              const uint8_t serverNonce[LAN_NONCE_LEN],
                              SessionKeys &out) {
  uint8_t salt[LAN_NONCE_LEN * 2];
  memcpy(salt, clientNonce, LAN_NONCE_LEN);
  memcpy(salt + LAN_NONCE_LEN, serverNonce, LAN_NONCE_LEN);
  uint8_t info[LAN_HKDF_INFO_LEN];
  buildHkdfInfo(info, unit);
  uint8_t okm[96];
  hkdfSha256(secret, LAN_SECRET_LEN, salt, sizeof(salt), info, sizeof(info), okm, sizeof(okm));
  memcpy(out.c2sKey, okm, 32);
  memcpy(out.s2cKey, okm + 32, 32);
  memcpy(out.authKey, okm + 64, 32);
}

inline void computeAuthMac(const uint8_t authKey[32],
                           uint8_t role,
                           const uint8_t transcript[LAN_TRANSCRIPT_LEN],
                           uint8_t outMac[LAN_MAC_LEN]) {
  uint8_t msg[1 + LAN_TRANSCRIPT_LEN];
  msg[0] = role;
  memcpy(msg + 1, transcript, LAN_TRANSCRIPT_LEN);
  hmacSha256(authKey, 32, msg, sizeof(msg), outMac);
}

// ── Host-testable per-bond LAN key store table ──────────────────────────────
// Stored under a separate NVS key ("lankeys") in namespace "trust" so existing
// trusted phones in "phones" survive firmware updates untouched.
struct LanKeyRecord {
  uint8_t  addrType;
  uint8_t  addr[6];
  uint8_t  reserved;
  uint32_t pairing;
  uint8_t  keyId[LAN_KEY_ID_LEN];
  uint8_t  secret[LAN_SECRET_LEN];
};

static_assert(sizeof(LanKeyRecord) == 52, "LanKeyRecord packed/aligned size");

template <size_t Capacity>
class LanKeyTable {
 public:
  void clear() { count_ = 0; }
  uint8_t count() const { return count_; }
  const LanKeyRecord *data() const { return rows_; }

  bool load(const void *bytes, size_t len) {
    count_ = 0;
    if (!bytes || len == 0) return true;
    if (len % sizeof(LanKeyRecord) != 0) return false;
    const size_t n = len / sizeof(LanKeyRecord);
    if (n > Capacity) return false;
    memcpy(rows_, bytes, len);
    count_ = static_cast<uint8_t>(n);
    return true;
  }

  size_t byteSize() const { return static_cast<size_t>(count_) * sizeof(LanKeyRecord); }

  const LanKeyRecord *findByPhone(uint8_t addrType, const uint8_t addr[6], uint32_t pairing) const {
    if (pairing == 0) return nullptr;
    for (uint8_t i = 0; i < count_; ++i) {
      if (sameAddr(rows_[i], addrType, addr) && rows_[i].pairing == pairing) {
        return &rows_[i];
      }
    }
    return nullptr;
  }

  const LanKeyRecord *findByKeyId(const uint8_t keyId[LAN_KEY_ID_LEN]) const {
    for (uint8_t i = 0; i < count_; ++i) {
      if (ctEqual(rows_[i].keyId, keyId, LAN_KEY_ID_LEN)) {
        return &rows_[i];
      }
    }
    return nullptr;
  }

  // Upserts a key for (addrType, addr, pairing), removing any stale entry for
  // the same phone address and evicting the oldest row if full.
  bool upsert(uint8_t addrType, const uint8_t addr[6], uint32_t pairing,
              const uint8_t keyId[LAN_KEY_ID_LEN], const uint8_t secret[LAN_SECRET_LEN]) {
    if (pairing == 0) return false;
    removeByAddr(addrType, addr);
    if (count_ == Capacity) dropAt(0);
    LanKeyRecord &r = rows_[count_++];
    memset(&r, 0, sizeof(r));
    r.addrType = addrType;
    memcpy(r.addr, addr, 6);
    r.pairing = pairing;
    memcpy(r.keyId, keyId, LAN_KEY_ID_LEN);
    memcpy(r.secret, secret, LAN_SECRET_LEN);
    return true;
  }

  bool removeByAddr(uint8_t addrType, const uint8_t addr[6]) {
    bool removed = false;
    for (uint8_t i = 0; i < count_; ) {
      if (sameAddr(rows_[i], addrType, addr)) {
        dropAt(i);
        removed = true;
      } else {
        ++i;
      }
    }
    return removed;
  }

  template <typename PairingFn>
  bool pruneStale(PairingFn pairingOf) {
    bool changed = false;
    for (uint8_t i = 0; i < count_; ) {
      const uint32_t live = pairingOf(rows_[i].addrType, rows_[i].addr);
      if (live == 0 || live != rows_[i].pairing) {
        dropAt(i);
        changed = true;
      } else {
        ++i;
      }
    }
    return changed;
  }

 private:
  static bool sameAddr(const LanKeyRecord &r, uint8_t addrType, const uint8_t addr[6]) {
    return r.addrType == addrType && memcmp(r.addr, addr, 6) == 0;
  }

  void dropAt(uint8_t idx) {
    if (idx >= count_) return;
    if (idx + 1 < count_) {
      memmove(rows_ + idx, rows_ + idx + 1, sizeof(LanKeyRecord) * (count_ - idx - 1));
    }
    --count_;
  }

  LanKeyRecord rows_[Capacity] = {};
  uint8_t count_ = 0;
};

// ── Host-testable per-phone optional display name table ─────────────────────
// Stored under a separate NVS key ("pnames") in namespace "trust" so existing
// "phones" (12 B/row) and "lankeys" (52 B/row) blobs survive firmware updates.
struct PhoneNameRecord {
  uint8_t addrType;
  uint8_t addr[6];
  uint8_t nameLen;
  char    name[PHONE_NAME_MAX];
};

static_assert(sizeof(PhoneNameRecord) == 32, "PhoneNameRecord packed/aligned size");

template <size_t Capacity>
class PhoneNameTable {
 public:
  void clear() { count_ = 0; }
  uint8_t count() const { return count_; }
  const PhoneNameRecord *data() const { return rows_; }
  size_t byteSize() const { return static_cast<size_t>(count_) * sizeof(PhoneNameRecord); }

  bool load(const void *bytes, size_t len) {
    count_ = 0;
    if (!bytes || len == 0) return true;
    if (len % sizeof(PhoneNameRecord) != 0) return false;
    const size_t n = len / sizeof(PhoneNameRecord);
    if (n > Capacity) return false;
    memcpy(rows_, bytes, len);
    count_ = static_cast<uint8_t>(n);
    for (uint8_t i = 0; i < count_; ++i) {
      if (rows_[i].nameLen > PHONE_NAME_MAX) rows_[i].nameLen = PHONE_NAME_MAX;
    }
    return true;
  }

  const PhoneNameRecord *find(uint8_t addrType, const uint8_t addr[6]) const {
    for (uint8_t i = 0; i < count_; ++i) {
      if (rows_[i].addrType == addrType && memcmp(rows_[i].addr, addr, 6) == 0) {
        return &rows_[i];
      }
    }
    return nullptr;
  }

  bool upsert(uint8_t addrType, const uint8_t addr[6], const char *name, size_t len) {
    if (!name) len = 0;
    if (len > PHONE_NAME_MAX) len = PHONE_NAME_MAX;
    for (uint8_t i = 0; i < count_; ++i) {
      if (rows_[i].addrType == addrType && memcmp(rows_[i].addr, addr, 6) == 0) {
        if (rows_[i].nameLen == len && (len == 0 || memcmp(rows_[i].name, name, len) == 0)) {
          return false;
        }
        memset(rows_[i].name, 0, PHONE_NAME_MAX);
        if (len) memcpy(rows_[i].name, name, len);
        rows_[i].nameLen = static_cast<uint8_t>(len);
        return true;
      }
    }
    if (count_ == Capacity) {
      memmove(rows_, rows_ + 1, sizeof(PhoneNameRecord) * (Capacity - 1));
      --count_;
    }
    PhoneNameRecord &r = rows_[count_++];
    memset(&r, 0, sizeof(r));
    r.addrType = addrType;
    memcpy(r.addr, addr, 6);
    if (len) memcpy(r.name, name, len);
    r.nameLen = static_cast<uint8_t>(len);
    return true;
  }

  bool removeByAddr(uint8_t addrType, const uint8_t addr[6]) {
    bool removed = false;
    for (uint8_t i = 0; i < count_; ) {
      if (rows_[i].addrType == addrType && memcmp(rows_[i].addr, addr, 6) == 0) {
        if (i + 1 < count_) {
          memmove(rows_ + i, rows_ + i + 1, sizeof(PhoneNameRecord) * (count_ - i - 1));
        }
        --count_;
        removed = true;
      } else {
        ++i;
      }
    }
    return removed;
  }

 private:
  PhoneNameRecord rows_[Capacity] = {};
  uint8_t count_ = 0;
};

}  // namespace lan_policy
