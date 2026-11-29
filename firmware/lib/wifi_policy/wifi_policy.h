#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "proto_msg.h"

// Pure host-testable home Wi-Fi policy shared across faucet radio, main board
// credential authority, and enclosure Settings UI.
namespace wifi_policy {

struct ScanNetwork {
  char ssid[WIFI_SSID_MAX + 1] = {};
  int8_t rssi = -127;
  uint8_t auth = WIFI_SEC_OPEN;
  uint8_t channel = 0;
};

inline void copyBounded(char *dst, size_t dstSize, const char *src) {
  if (!dst || dstSize == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t i = 0;
  while (i + 1 < dstSize && src[i] != '\0') {
    dst[i] = src[i];
    ++i;
  }
  dst[i] = '\0';
}

inline size_t boundedLen(const char *s, size_t maxLen) {
  if (!s) return 0;
  size_t n = 0;
  while (n < maxLen && s[n] != '\0') ++n;
  return n;
}

inline bool validSsid(const char *ssid) {
  const size_t n = boundedLen(ssid, WIFI_SSID_MAX + 1);
  if (n == 0 || n > WIFI_SSID_MAX) return false;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = static_cast<unsigned char>(ssid[i]);
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

inline bool validPassword(const char *pass) {
  if (!pass) return true;
  const size_t n = boundedLen(pass, WIFI_PASS_MAX + 1);
  if (n > WIFI_PASS_MAX) return false;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = static_cast<unsigned char>(pass[i]);
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

inline bool isInternalBenchSsid(const char *ssid) {
  return ssid && strcmp(ssid, WIFI_BENCH_SSID) == 0;
}

inline uint8_t signalBars(int8_t rssi) {
  if (rssi == 0) return 0;
  if (rssi >= -55) return 3;
  if (rssi >= -70) return 2;
  return 1;
}

inline const char *signalWord(int8_t rssi) {
  if (rssi == 0) return "";
  if (rssi >= -55) return "Strong";
  if (rssi >= -67) return "Good";
  if (rssi >= -78) return "Fair";
  return "Weak";
}

inline const char *errorText(uint8_t err) {
  switch (err) {
    case WIFI_ERR_WRONG_PASSWORD: return "Wrong password";
    case WIFI_ERR_NOT_FOUND:      return "Network not found";
    case WIFI_ERR_NO_IP:          return "No IP address";
    case WIFI_ERR_UNSUPPORTED:    return "Unsupported security";
    case WIFI_ERR_NO_RADIO:       return "Faucet radio offline";
    case WIFI_ERR_BUSY:           return "Radio busy";
    case WIFI_ERR_JOIN_FAILED:    return "Could not connect";
    default:                      return "";
  }
}

// Maps ESP-IDF wifi_err_reason_t numeric disconnect codes to user-facing errors.
inline uint8_t classifyDisconnectReason(uint8_t reason) {
  switch (reason) {
    case 201:  // WIFI_REASON_NO_AP_FOUND
      return WIFI_ERR_NOT_FOUND;
    case 2:    // WIFI_REASON_AUTH_EXPIRE
    case 14:   // WIFI_REASON_MIC_FAILURE
    case 15:   // WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
    case 202:  // WIFI_REASON_AUTH_FAIL
    case 204:  // WIFI_REASON_HANDSHAKE_TIMEOUT
    case 211:  // WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD
      return WIFI_ERR_WRONG_PASSWORD;
    case 23:   // WIFI_REASON_802_1X_AUTH_FAILED
    case 210:  // WIFI_REASON_NO_AP_FOUND_WITH_COMPATIBLE_SECURITY
      return WIFI_ERR_UNSUPPORTED;
    default:
      return WIFI_ERR_JOIN_FAILED;
  }
}

inline uint32_t reconnectBackoffMs(uint8_t attempt) {
  switch (attempt) {
    case 0:  return 5000;
    case 1:  return 10000;
    case 2:  return 30000;
    default: return 60000;
  }
}

inline bool scanBefore(const ScanNetwork &a, const ScanNetwork &b, const char *connectedSsid) {
  const bool aConn = connectedSsid && connectedSsid[0] != '\0' && strcmp(a.ssid, connectedSsid) == 0;
  const bool bConn = connectedSsid && connectedSsid[0] != '\0' && strcmp(b.ssid, connectedSsid) == 0;
  if (aConn != bConn) return aConn;
  if (a.rssi != b.rssi) return a.rssi > b.rssi;
  return strcmp(a.ssid, b.ssid) < 0;
}

inline void sortScanList(ScanNetwork *list, uint8_t count, const char *connectedSsid) {
  for (uint8_t i = 1; i < count; ++i) {
    const ScanNetwork key = list[i];
    uint8_t j = i;
    while (j > 0 && scanBefore(key, list[j - 1], connectedSsid)) {
      list[j] = list[j - 1];
      --j;
    }
    list[j] = key;
  }
}

// Deduplicates by SSID (keeping strongest AP per SSID), filters invalid/bench
// SSIDs, keeps the top `maxCount` networks, and pins `connectedSsid` first.
inline void mergeScanCandidate(ScanNetwork *list, uint8_t &count, uint8_t maxCount,
                               const ScanNetwork &cand, const char *connectedSsid) {
  if (!list || maxCount == 0) return;
  if (!validSsid(cand.ssid) || isInternalBenchSsid(cand.ssid)) return;

  for (uint8_t i = 0; i < count; ++i) {
    if (strcmp(list[i].ssid, cand.ssid) == 0) {
      if (cand.rssi > list[i].rssi) {
        list[i].rssi = cand.rssi;
        list[i].channel = cand.channel;
        list[i].auth = cand.auth;
      }
      sortScanList(list, count, connectedSsid);
      return;
    }
  }

  if (count < maxCount) {
    list[count++] = cand;
    sortScanList(list, count, connectedSsid);
    return;
  }

  sortScanList(list, count, connectedSsid);
  if (scanBefore(cand, list[count - 1], connectedSsid)) {
    list[count - 1] = cand;
    sortScanList(list, count, connectedSsid);
  }
}

struct Credentials {
  bool configured = false;
  char ssid[WIFI_SSID_MAX + 1] = {};
  char pass[WIFI_PASS_MAX + 1] = {};

  void clear() {
    configured = false;
    ssid[0] = '\0';
    pass[0] = '\0';
  }
};

enum class RadioOutcome : uint8_t { None, UserConnected, UserFailed };
enum class ForgetAction : uint8_t { PowerOff, RestoreSaved };

// Main-board credential coordinator: validates attempts, persists credentials
// only once the radio confirms a connection, and restores a working saved
// network if the user cancels a failed switch attempt.
class CredentialCoordinator {
 public:
  void loadSaved(const char *ssid, const char *pass) {
    saved_.clear();
    if (validSsid(ssid) && validPassword(pass)) {
      saved_.configured = true;
      copyBounded(saved_.ssid, sizeof(saved_.ssid), ssid);
      copyBounded(saved_.pass, sizeof(saved_.pass), pass);
    }
    dirty_ = false;
  }

  bool beginConnect(uint32_t token, uint8_t flags, const char *ssid, const char *pass) {
    if (!validSsid(ssid) || !validPassword(pass)) return false;
    attemptActive_ = true;
    attemptUser_ = (flags & WIFI_CONN_F_AUTO) == 0 && token != 0;
    attemptToken_ = token;
    copyBounded(attemptSsid_, sizeof(attemptSsid_), ssid);
    copyBounded(attemptPass_, sizeof(attemptPass_), pass);
    return true;
  }

  RadioOutcome onRadioStatus(const WifiStatusPayload &st) {
    if (!attemptActive_ || st.attemptToken != attemptToken_) return RadioOutcome::None;
    if (st.state == WIFI_STATE_CONNECTED) {
      const bool changed = !saved_.configured ||
                           strcmp(saved_.ssid, attemptSsid_) != 0 ||
                           strcmp(saved_.pass, attemptPass_) != 0;
      saved_.configured = true;
      copyBounded(saved_.ssid, sizeof(saved_.ssid), attemptSsid_);
      copyBounded(saved_.pass, sizeof(saved_.pass), attemptPass_);
      if (changed) dirty_ = true;
      const bool wasUser = attemptUser_;
      clearAttempt();
      return wasUser ? RadioOutcome::UserConnected : RadioOutcome::None;
    }
    if (st.state == WIFI_STATE_FAILED) {
      const bool wasUser = attemptUser_;
      clearAttempt();
      return wasUser ? RadioOutcome::UserFailed : RadioOutcome::None;
    }
    return RadioOutcome::None;
  }

  ForgetAction forget(uint8_t mode) {
    clearAttempt();
    if (mode == WIFI_FORGET_CANCEL_ONLY && saved_.configured) {
      return ForgetAction::RestoreSaved;
    }
    if (saved_.configured) dirty_ = true;
    saved_.clear();
    return ForgetAction::PowerOff;
  }

  const Credentials &saved() const { return saved_; }
  bool attemptActive() const { return attemptActive_; }
  bool attemptUserInitiated() const { return attemptActive_ && attemptUser_; }
  uint32_t attemptToken() const { return attemptToken_; }
  const char *attemptSsid() const { return attemptSsid_; }
  const char *attemptPass() const { return attemptPass_; }

  bool dirty() const { return dirty_; }
  void markPersisted() { dirty_ = false; }

 private:
  void clearAttempt() {
    attemptActive_ = false;
    attemptUser_ = false;
    attemptToken_ = 0;
    attemptSsid_[0] = '\0';
    attemptPass_[0] = '\0';
  }

  Credentials saved_{};
  bool dirty_ = false;
  bool attemptActive_ = false;
  bool attemptUser_ = false;
  uint32_t attemptToken_ = 0;
  char attemptSsid_[WIFI_SSID_MAX + 1] = {};
  char attemptPass_[WIFI_PASS_MAX + 1] = {};
};

}  // namespace wifi_policy
