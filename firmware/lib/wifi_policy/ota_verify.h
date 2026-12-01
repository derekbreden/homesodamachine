#pragma once

// Canonical Ed25519 signing-message builder and embedded release-signing public
// key for cloud OTA firmware manifests and binaries. Pure C++11, no Arduino
// dependencies, shared by firmware and native unit tests.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lan_protocol.h"

namespace ota_verify {

constexpr size_t kPubKeyLen    = 32;
constexpr size_t kSignatureLen = 64;
constexpr size_t kMaxMsgCap    = 320;

// Offline OTA Release Signing Ed25519 public key (keyId f7031b36f2a0db8b).
// Private key lives outside the repository at
// ~/.config/homesodamachine/ota-signing-key.pem.
constexpr uint8_t kOtaSigningPubKey[kPubKeyLen] = {
    0xc2, 0x64, 0xc2, 0xb3, 0x6f, 0x80, 0xe2, 0xa8,
    0x78, 0x83, 0x34, 0x03, 0x06, 0x0c, 0x3b, 0xd9,
    0xb3, 0xbd, 0x93, 0x28, 0xb2, 0x97, 0x9a, 0x35,
    0xcb, 0xc2, 0x34, 0x09, 0x86, 0x40, 0x91, 0x50,
};

inline bool isSafeSingleLine(const char *s, bool allowEmpty) {
  if (!s) return allowEmpty;
  if (!allowEmpty && s[0] == '\0') return false;
  for (size_t i = 0; s[i] != '\0'; ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x20u || c == 0x7Fu) return false;
  }
  return true;
}

// Canonical per-image Ed25519 message signed at publish time by
// hsm-publish-firmware and verified on the faucet both at manifest parse time
// and over the computed digest/size/CRC32 of the downloaded image bytes:
//
//   hsm-ota-v1\n
//   machine=<machine>\n
//   target=<target>\n
//   kind=<kind>\n
//   version=<version or empty>\n
//   build_epoch=<u32 or 0>\n
//   bytes=<u32>\n
//   crc32=<u32>\n
//   art_crc32=<u32 or 0>\n
//   sha256=<64-lowercase-hex>\n
inline size_t formatImageSigningMessage(const char *machine,
                                        const char *target,
                                        const char *kind,
                                        const char *version,
                                        uint32_t buildEpoch,
                                        uint32_t bytes,
                                        uint32_t crc32,
                                        uint32_t artCrc32,
                                        const uint8_t sha256[32],
                                        char out[kMaxMsgCap]) {
  if (!out || !sha256 || bytes == 0) return 0;
  out[0] = '\0';
  if (!isSafeSingleLine(machine, false)) return 0;
  if (!isSafeSingleLine(target, false)) return 0;
  if (!isSafeSingleLine(kind, false)) return 0;
  const char *ver = version ? version : "";
  if (!isSafeSingleLine(ver, true)) return 0;

  char shaHex[65];
  lan_policy::formatHexLower(sha256, 32, shaHex);
  const int n = snprintf(
      out, kMaxMsgCap,
      "hsm-ota-v1\n"
      "machine=%s\n"
      "target=%s\n"
      "kind=%s\n"
      "version=%s\n"
      "build_epoch=%lu\n"
      "bytes=%lu\n"
      "crc32=%lu\n"
      "art_crc32=%lu\n"
      "sha256=%s\n",
      machine,
      target,
      kind,
      ver,
      static_cast<unsigned long>(buildEpoch),
      static_cast<unsigned long>(bytes),
      static_cast<unsigned long>(crc32),
      static_cast<unsigned long>(artCrc32),
      shaHex);
  if (n <= 0 || static_cast<size_t>(n) >= kMaxMsgCap) {
    out[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(n);
}

}  // namespace ota_verify
