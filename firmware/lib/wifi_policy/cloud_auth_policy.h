#pragma once

// Canonical signing-message builders and public keys for Ed25519 cloud device
// provisioning and WebSocket challenge-response authentication. Pure C++11,
// no Arduino dependencies, shared by firmware and native unit tests.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lan_protocol.h"

namespace cloud_auth_policy {

constexpr size_t kEd25519PubLen     = 32;
constexpr size_t kEd25519SecLen     = 64;  // libsodium seed(32) || pub(32)
constexpr size_t kEd25519SigLen     = 64;
constexpr size_t kChallengeNonceHex = 32;  // 16 random bytes, lowercase hex

// Offline Device Provisioning CA Ed25519 public key (keyId a95dc6a81b6ddbc9).
// Private key lives outside the repository at
// ~/.config/homesodamachine/cloud-provision-key.pem.
constexpr uint8_t kCloudProvisionPubKey[kEd25519PubLen] = {
    0x8f, 0x25, 0xdb, 0x9d, 0x44, 0xca, 0xca, 0x9a,
    0xb7, 0xce, 0x6a, 0x6c, 0x24, 0x8e, 0x0b, 0x3b,
    0xc2, 0x27, 0x37, 0xd8, 0x5a, 0x89, 0xe8, 0x13,
    0x5f, 0xd6, 0xee, 0xd9, 0x6b, 0x1f, 0x2b, 0xb2,
};

inline bool isLowerHexStr(const char *s, size_t expectedLen) {
  if (!s) return false;
  for (size_t i = 0; i < expectedLen; ++i) {
    const char c = s[i];
    const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    if (!ok) return false;
  }
  return s[expectedLen] == '\0';
}

inline bool isUpperHexUnit(const char *s) {
  if (!s) return false;
  bool anyNonZero = false;
  for (size_t i = 0; i < 6; ++i) {
    const char c = s[i];
    const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
    if (!ok) return false;
    if (c != '0') anyNonZero = true;
  }
  return s[6] == '\0' && anyNonZero;
}

inline bool parseHexBytes(const char *hex, uint8_t *out, size_t outLen) {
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

// Canonical factory certificate message: "hsm-device-v1:<64-lowercase-hex-devPub>"
inline size_t formatDeviceCertMessage(const uint8_t devPub[kEd25519PubLen],
                                      char out[80]) {
  if (!devPub || !out) return 0;
  char pubHex[kEd25519PubLen * 2 + 1];
  lan_policy::formatHexLower(devPub, kEd25519PubLen, pubHex);
  const int n = snprintf(out, 80, "hsm-device-v1:%s", pubHex);
  if (n <= 0 || static_cast<size_t>(n) >= 80) return 0;
  return static_cast<size_t>(n);
}

// Canonical live WebSocket machine-auth challenge message:
//   "hsm-auth-v1:<32-hex-nonce>:<6-upper-unit>:<64-hex-token>:<0-or-64-hex-prevToken>"
inline size_t formatMachineAuthMessage(const char *nonceHex,
                                       const char *unitHexUpper,
                                       const char *tokenHexLower,
                                       const char *prevTokenHexLower,
                                       char out[256]) {
  if (!out) return 0;
  out[0] = '\0';
  if (!isLowerHexStr(nonceHex, kChallengeNonceHex)) return 0;
  if (!isUpperHexUnit(unitHexUpper)) return 0;
  if (!isLowerHexStr(tokenHexLower, 64)) return 0;
  const char *prev = prevTokenHexLower ? prevTokenHexLower : "";
  if (prev[0] != '\0' && !isLowerHexStr(prev, 64)) return 0;

  const int n = snprintf(out, 256, "hsm-auth-v1:%s:%s:%s:%s",
                         nonceHex, unitHexUpper, tokenHexLower, prev);
  if (n <= 0 || static_cast<size_t>(n) >= 256) {
    out[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(n);
}

}  // namespace cloud_auth_policy
