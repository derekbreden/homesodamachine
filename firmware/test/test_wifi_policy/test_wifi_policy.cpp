#include <unity.h>
#include <string.h>

#include "alert_policy.h"
#include "cloud_auth_policy.h"
#include "lan_protocol.h"
#include "ota_verify.h"
#include "wifi_policy.h"
#include "../../src_faucet/direct_ota_policy.h"

using namespace wifi_policy;

static ScanNetwork mkNet(const char *ssid, int8_t rssi, uint8_t auth = WIFI_SEC_PSK, uint8_t ch = 6) {
  ScanNetwork n{};
  copyBounded(n.ssid, sizeof(n.ssid), ssid);
  n.rssi = rssi;
  n.auth = auth;
  n.channel = ch;
  return n;
}

static void validates_ssid_and_password_bounds(void) {
  TEST_ASSERT_FALSE(validSsid(nullptr));
  TEST_ASSERT_FALSE(validSsid(""));
  TEST_ASSERT_FALSE(validSsid("Bad\nName"));
  TEST_ASSERT_TRUE(validSsid("Home-2.4G"));
  TEST_ASSERT_TRUE(validSsid("12345678901234567890123456789012"));   // 32 chars
  TEST_ASSERT_FALSE(validSsid("123456789012345678901234567890123")); // 33 chars

  TEST_ASSERT_TRUE(validPassword(nullptr));
  TEST_ASSERT_TRUE(validPassword(""));
  TEST_ASSERT_TRUE(validPassword("correcthorsebatterystaple"));
  TEST_ASSERT_FALSE(validPassword("tab\tbad"));
  char max63[64];
  memset(max63, 'a', 63);
  max63[63] = '\0';
  TEST_ASSERT_TRUE(validPassword(max63));
  char tooLong[65];
  memset(tooLong, 'a', 64);
  tooLong[64] = '\0';
  TEST_ASSERT_FALSE(validPassword(tooLong));
}

static void scan_merge_dedups_filters_bench_and_pins_connected(void) {
  ScanNetwork list[WIFI_SCAN_MAX];
  uint8_t count = 0;

  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet("", -30), "Kitchen");
  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet(WIFI_BENCH_SSID, -25), "Kitchen");
  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet("NeighborA", -52), "Kitchen");
  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet("Kitchen", -68, WIFI_SEC_PSK, 1), "Kitchen");
  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet("NeighborA", -44, WIFI_SEC_PSK, 11), "Kitchen");
  mergeScanCandidate(list, count, WIFI_SCAN_MAX, mkNet("Guest", -75, WIFI_SEC_OPEN, 6), "Kitchen");

  TEST_ASSERT_EQUAL_UINT8(3, count);
  TEST_ASSERT_EQUAL_STRING("Kitchen", list[0].ssid);
  TEST_ASSERT_EQUAL_INT8(-68, list[0].rssi);
  TEST_ASSERT_EQUAL_STRING("NeighborA", list[1].ssid);
  TEST_ASSERT_EQUAL_INT8(-44, list[1].rssi);
  TEST_ASSERT_EQUAL_UINT8(11, list[1].channel);
  TEST_ASSERT_EQUAL_STRING("Guest", list[2].ssid);
  TEST_ASSERT_EQUAL_UINT8(WIFI_SEC_OPEN, list[2].auth);
}

static void scan_merge_caps_at_max_and_keeps_strongest(void) {
  ScanNetwork list[4];
  uint8_t count = 0;
  mergeScanCandidate(list, count, 4, mkNet("Weak1", -85), "");
  mergeScanCandidate(list, count, 4, mkNet("Weak2", -80), "");
  mergeScanCandidate(list, count, 4, mkNet("Mid", -65), "");
  mergeScanCandidate(list, count, 4, mkNet("Strong", -42), "");
  mergeScanCandidate(list, count, 4, mkNet("VeryStrong", -35), "");
  mergeScanCandidate(list, count, 4, mkNet("TooWeak", -92), "");

  TEST_ASSERT_EQUAL_UINT8(4, count);
  TEST_ASSERT_EQUAL_STRING("VeryStrong", list[0].ssid);
  TEST_ASSERT_EQUAL_STRING("Strong", list[1].ssid);
  TEST_ASSERT_EQUAL_STRING("Mid", list[2].ssid);
  TEST_ASSERT_EQUAL_STRING("Weak2", list[3].ssid);
}

static void classifies_disconnect_reasons_and_signal_bars(void) {
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_NOT_FOUND, classifyDisconnectReason(201));
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_WRONG_PASSWORD, classifyDisconnectReason(202));
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_WRONG_PASSWORD, classifyDisconnectReason(15));
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_WRONG_PASSWORD, classifyDisconnectReason(204));
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_UNSUPPORTED, classifyDisconnectReason(23));
  TEST_ASSERT_EQUAL_UINT8(WIFI_ERR_JOIN_FAILED, classifyDisconnectReason(1));

  TEST_ASSERT_EQUAL_UINT8(0, signalBars(0));
  TEST_ASSERT_EQUAL_UINT8(3, signalBars(-45));
  TEST_ASSERT_EQUAL_UINT8(2, signalBars(-62));
  TEST_ASSERT_EQUAL_UINT8(1, signalBars(-81));
  TEST_ASSERT_EQUAL_UINT32(5000, reconnectBackoffMs(0));
  TEST_ASSERT_EQUAL_UINT32(60000, reconnectBackoffMs(9));
}

static void coordinator_persists_only_on_connected_and_restores_on_cancel(void) {
  CredentialCoordinator c;
  c.loadSaved("Home-2.4G", "oldpass123");
  TEST_ASSERT_TRUE(c.saved().configured);
  TEST_ASSERT_FALSE(c.dirty());

  // Switching to a new network with wrong password does NOT overwrite saved creds.
  TEST_ASSERT_TRUE(c.beginConnect(42, 0, "Office-2.4G", "wrongpass"));
  TEST_ASSERT_TRUE(c.attemptActive());
  TEST_ASSERT_TRUE(c.attemptUserInitiated());

  WifiStatusPayload st{};
  st.state = WIFI_STATE_FAILED;
  st.err = WIFI_ERR_WRONG_PASSWORD;
  st.attemptToken = 42;
  TEST_ASSERT_EQUAL_INT((int)RadioOutcome::UserFailed, (int)c.onRadioStatus(st));
  TEST_ASSERT_FALSE(c.attemptActive());
  TEST_ASSERT_FALSE(c.dirty());
  TEST_ASSERT_EQUAL_STRING("Home-2.4G", c.saved().ssid);
  TEST_ASSERT_EQUAL_STRING("oldpass123", c.saved().pass);

  // Canceling returns RestoreSaved when a working network was previously saved.
  TEST_ASSERT_EQUAL_INT((int)ForgetAction::RestoreSaved, (int)c.forget(WIFI_FORGET_CANCEL_ONLY));

  // Successful user connect promotes new creds and marks dirty for NVS persist.
  TEST_ASSERT_TRUE(c.beginConnect(43, 0, "Office-2.4G", "goodpass99"));
  st.state = WIFI_STATE_CONNECTED;
  st.err = WIFI_ERR_NONE;
  st.attemptToken = 43;
  TEST_ASSERT_EQUAL_INT((int)RadioOutcome::UserConnected, (int)c.onRadioStatus(st));
  TEST_ASSERT_TRUE(c.dirty());
  TEST_ASSERT_EQUAL_STRING("Office-2.4G", c.saved().ssid);
  TEST_ASSERT_EQUAL_STRING("goodpass99", c.saved().pass);
  c.markPersisted();
  TEST_ASSERT_FALSE(c.dirty());

  // Silent boot auto-connect does NOT trigger a user chime.
  TEST_ASSERT_TRUE(c.beginConnect(0, WIFI_CONN_F_AUTO, "Office-2.4G", "goodpass99"));
  st.attemptToken = 0;
  TEST_ASSERT_EQUAL_INT((int)RadioOutcome::None, (int)c.onRadioStatus(st));
  TEST_ASSERT_FALSE(c.dirty());

  // Explicit forget clears saved creds and powers radio off.
  TEST_ASSERT_EQUAL_INT((int)ForgetAction::PowerOff, (int)c.forget(WIFI_FORGET_ALL));
  TEST_ASSERT_FALSE(c.saved().configured);
  TEST_ASSERT_TRUE(c.dirty());
  TEST_ASSERT_EQUAL_INT((int)ForgetAction::PowerOff, (int)c.forget(WIFI_FORGET_CANCEL_ONLY));
}

static uint8_t hexNibble(char c) {
  if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
  if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(10 + (c - 'a'));
  if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(10 + (c - 'A'));
  TEST_FAIL_MESSAGE("invalid hex character");
  return 0;
}

static void assertHexEquals(const char *expectedHex, const uint8_t *actual, size_t len) {
  TEST_ASSERT_EQUAL_UINT(len * 2, strlen(expectedHex));
  for (size_t i = 0; i < len; ++i) {
    const uint8_t exp = static_cast<uint8_t>((hexNibble(expectedHex[i * 2]) << 4) |
                                             hexNibble(expectedHex[i * 2 + 1]));
    TEST_ASSERT_EQUAL_UINT8(exp, actual[i]);
  }
}

static void lan_sha256_and_hkdf_rfc5869_case1(void) {
  uint8_t digest[32];

  // FIPS 180-4 SHA-256("")
  lan_policy::Sha256 h;
  h.init();
  h.finish(digest);
  assertHexEquals("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", digest, 32);

  // FIPS 180-4 SHA-256("abc")
  const uint8_t abc[3] = {'a', 'b', 'c'};
  h.init();
  h.update(abc, sizeof(abc));
  h.finish(digest);
  assertHexEquals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", digest, 32);

  // Multi-block streaming SHA-256 ("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")
  const char *msg56 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  h.init();
  h.update(reinterpret_cast<const uint8_t *>(msg56), 20);
  h.update(reinterpret_cast<const uint8_t *>(msg56 + 20), 36);
  h.finish(digest);
  assertHexEquals("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", digest, 32);

  // RFC 5869 Test Case 1 (SHA-256)
  uint8_t ikm[22];
  memset(ikm, 0x0b, sizeof(ikm));
  const uint8_t salt[13] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c
  };
  const uint8_t info[10] = {
    0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9
  };
  uint8_t okm[42];
  lan_policy::hkdfSha256(ikm, sizeof(ikm), salt, sizeof(salt), info, sizeof(info), okm, sizeof(okm));
  assertHexEquals(
      "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865",
      okm, sizeof(okm));
}

static void lan_golden_handshake_vector(void) {
  uint8_t secret[LAN_SECRET_LEN];
  uint8_t clientNonce[LAN_NONCE_LEN];
  uint8_t serverNonce[LAN_NONCE_LEN];
  for (size_t i = 0; i < 32; ++i) {
    secret[i] = static_cast<uint8_t>(i);
    clientNonce[i] = static_cast<uint8_t>(0x20u + i);
    serverNonce[i] = static_cast<uint8_t>(0x40u + i);
  }
  const uint8_t unit[3] = {0x7A, 0xFC, 0x20};
  const uint8_t keyId[LAN_KEY_ID_LEN] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};

  uint8_t transcript[LAN_TRANSCRIPT_LEN];
  lan_policy::buildTranscript(transcript, unit, keyId, clientNonce, serverNonce);

  lan_policy::SessionKeys keys{};
  lan_policy::deriveSessionKeys(secret, unit, clientNonce, serverNonce, keys);

  uint8_t serverMac[LAN_MAC_LEN];
  uint8_t clientMac[LAN_MAC_LEN];
  lan_policy::computeAuthMac(keys.authKey, LAN_DIR_S2C, transcript, serverMac);
  lan_policy::computeAuthMac(keys.authKey, LAN_DIR_C2S, transcript, clientMac);

  assertHexEquals("e2f551e9bba06c51bfc94e26a4e52e5fa86c1b2123e19027c7d0d4694828aec3", keys.c2sKey, 32);
  assertHexEquals("19769cd01117b1eab79476b6fdb0e62c00fbab0428f6992f64123c639e61b503", keys.s2cKey, 32);
  assertHexEquals("85a897eb4ea37ca7efac92d9753b6ab319978a5c83371919a5ccfc7d5b5256a9", keys.authKey, 32);
  assertHexEquals("a9d99b044077852f86ed74686d152e397b226b9d1655137b68459a34fca10091", serverMac, 32);
  assertHexEquals("a530e59b4612827540faa3dfaba4b68284cefd17022ad1cc7c2102f44588eb4f", clientMac, 32);

  TEST_ASSERT_TRUE(lan_policy::ctEqual(serverMac, serverMac, LAN_MAC_LEN));
  TEST_ASSERT_FALSE(lan_policy::ctEqual(serverMac, clientMac, LAN_MAC_LEN));
}

static void lan_wire_helpers_and_wake_policy(void) {
  uint8_t nonce[LAN_GCM_NONCE_LEN];
  lan_policy::buildGcmNonce(nonce, LAN_DIR_C2S, 0x0102030405060708ULL);
  const uint8_t expNonce[LAN_GCM_NONCE_LEN] = {
    'C', 0, 0, 0, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01
  };
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expNonce, nonce, LAN_GCM_NONCE_LEN);

  uint8_t aad[LAN_GCM_AAD_LEN];
  lan_policy::buildGcmAad(aad, LAN_DIR_S2C, 0x1122334455667788ULL, 0x0210u);
  const uint8_t expAad[LAN_GCM_AAD_LEN] = {
    'S', 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x10, 0x02
  };
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expAad, aad, LAN_GCM_AAD_LEN);

  const uint8_t unit[3] = {0x7A, 0xFC, 0x20};
  const uint8_t zeroUnit[3] = {0, 0, 0};
  TEST_ASSERT_TRUE(lan_policy::unitIsSet(unit));
  TEST_ASSERT_FALSE(lan_policy::unitIsSet(zeroUnit));

  char unitHex[7];
  lan_policy::formatUnitHexUpper(unit, unitHex);
  TEST_ASSERT_EQUAL_STRING("7AFC20", unitHex);

  char host[20];
  lan_policy::formatMdnsHostname(unit, host);
  TEST_ASSERT_EQUAL_STRING("sodamachine-7afc20", host);

  TEST_ASSERT_FALSE(lan_policy::isLanHandle(0x0000));
  TEST_ASSERT_FALSE(lan_policy::isLanHandle(static_cast<uint16_t>(LAN_HANDLE_BASE - 1)));
  TEST_ASSERT_TRUE(lan_policy::isLanHandle(LAN_HANDLE_BASE));
  TEST_ASSERT_TRUE(lan_policy::isLanHandle(static_cast<uint16_t>(LAN_HANDLE_BASE + LAN_MAX_LINKS - 1)));
  TEST_ASSERT_FALSE(lan_policy::isLanHandle(static_cast<uint16_t>(LAN_HANDLE_BASE + LAN_MAX_LINKS)));
  TEST_ASSERT_FALSE(lan_policy::isLanHandle(0xFFFF));

  const uint8_t kTrustAsk = 0x27;
  const uint8_t kImgAbort = 0x20;
  TEST_ASSERT_FALSE(lan_policy::shouldWakeDisplayOnLan(0x23, false, kTrustAsk, kImgAbort));
  TEST_ASSERT_FALSE(lan_policy::shouldWakeDisplayOnLan(BLE_FRAME_PING, false, kTrustAsk, kImgAbort));
  TEST_ASSERT_TRUE(lan_policy::shouldWakeDisplayOnLan(0x23, true, kTrustAsk, kImgAbort));
  TEST_ASSERT_TRUE(lan_policy::shouldWakeDisplayOnLan(kTrustAsk, false, kTrustAsk, kImgAbort));
  TEST_ASSERT_TRUE(lan_policy::shouldWakeDisplayOnLan(kImgAbort, false, kTrustAsk, kImgAbort));
}

static void lan_key_table_crud_eviction_load_and_prune(void) {
  lan_policy::LanKeyTable<3> tbl;
  const uint8_t addrA[6] = {0xA1, 0x00, 0x00, 0x00, 0x00, 0x01};
  const uint8_t addrB[6] = {0xB2, 0x00, 0x00, 0x00, 0x00, 0x02};
  const uint8_t addrC[6] = {0xC3, 0x00, 0x00, 0x00, 0x00, 0x03};
  const uint8_t addrD[6] = {0xD4, 0x00, 0x00, 0x00, 0x00, 0x04};
  const uint8_t k1[LAN_KEY_ID_LEN] = {1, 0, 0, 0, 0, 0, 0, 1};
  const uint8_t k2[LAN_KEY_ID_LEN] = {2, 0, 0, 0, 0, 0, 0, 2};
  const uint8_t k3[LAN_KEY_ID_LEN] = {3, 0, 0, 0, 0, 0, 0, 3};
  const uint8_t k4[LAN_KEY_ID_LEN] = {4, 0, 0, 0, 0, 0, 0, 4};
  const uint8_t k5[LAN_KEY_ID_LEN] = {5, 0, 0, 0, 0, 0, 0, 5};
  uint8_t s1[LAN_SECRET_LEN], s2[LAN_SECRET_LEN], s3[LAN_SECRET_LEN];
  uint8_t s4[LAN_SECRET_LEN], s5[LAN_SECRET_LEN];
  memset(s1, 0x11, sizeof(s1));
  memset(s2, 0x22, sizeof(s2));
  memset(s3, 0x33, sizeof(s3));
  memset(s4, 0x44, sizeof(s4));
  memset(s5, 0x55, sizeof(s5));

  // Pairing 0 is rejected.
  TEST_ASSERT_FALSE(tbl.upsert(0, addrA, 0, k1, s1));
  TEST_ASSERT_EQUAL_UINT8(0, tbl.count());

  // Basic insert + lookup.
  TEST_ASSERT_TRUE(tbl.upsert(0, addrA, 100u, k1, s1));
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
  TEST_ASSERT_NULL(tbl.findByPhone(0, addrA, 0));
  const lan_policy::LanKeyRecord *r = tbl.findByPhone(0, addrA, 100u);
  TEST_ASSERT_NOT_NULL(r);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(k1, r->keyId, LAN_KEY_ID_LEN);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(s1, r->secret, LAN_SECRET_LEN);
  TEST_ASSERT_EQUAL_PTR(r, tbl.findByKeyId(k1));

  // Updating same address with new pairing replaces stale row in place of duplicating.
  TEST_ASSERT_TRUE(tbl.upsert(0, addrA, 200u, k2, s2));
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
  TEST_ASSERT_NULL(tbl.findByPhone(0, addrA, 100u));
  TEST_ASSERT_NULL(tbl.findByKeyId(k1));
  TEST_ASSERT_NOT_NULL(tbl.findByPhone(0, addrA, 200u));
  TEST_ASSERT_NOT_NULL(tbl.findByKeyId(k2));

  // Fill to capacity (3), then insert 4th -> FIFO evicts oldest (addrA).
  TEST_ASSERT_TRUE(tbl.upsert(1, addrB, 300u, k3, s3));
  TEST_ASSERT_TRUE(tbl.upsert(0, addrC, 400u, k4, s4));
  TEST_ASSERT_EQUAL_UINT8(3, tbl.count());
  TEST_ASSERT_TRUE(tbl.upsert(1, addrD, 500u, k5, s5));
  TEST_ASSERT_EQUAL_UINT8(3, tbl.count());
  TEST_ASSERT_NULL(tbl.findByPhone(0, addrA, 200u));
  TEST_ASSERT_NULL(tbl.findByKeyId(k2));
  TEST_ASSERT_NOT_NULL(tbl.findByPhone(1, addrB, 300u));
  TEST_ASSERT_NOT_NULL(tbl.findByPhone(0, addrC, 400u));
  TEST_ASSERT_NOT_NULL(tbl.findByPhone(1, addrD, 500u));

  // load() validation: valid round-trip, empty, misaligned, and oversized.
  lan_policy::LanKeyTable<3> copy;
  TEST_ASSERT_TRUE(copy.load(tbl.data(), tbl.byteSize()));
  TEST_ASSERT_EQUAL_UINT8(3, copy.count());
  TEST_ASSERT_NOT_NULL(copy.findByKeyId(k3));
  TEST_ASSERT_NOT_NULL(copy.findByKeyId(k4));
  TEST_ASSERT_NOT_NULL(copy.findByKeyId(k5));

  TEST_ASSERT_TRUE(copy.load(nullptr, 0));
  TEST_ASSERT_EQUAL_UINT8(0, copy.count());

  uint8_t badBytes[sizeof(lan_policy::LanKeyRecord) + 1];
  memset(badBytes, 0, sizeof(badBytes));
  TEST_ASSERT_FALSE(copy.load(badBytes, sizeof(badBytes)));
  TEST_ASSERT_EQUAL_UINT8(0, copy.count());

  lan_policy::LanKeyRecord tooMany[4];
  memset(tooMany, 0, sizeof(tooMany));
  TEST_ASSERT_FALSE(copy.load(tooMany, sizeof(tooMany)));
  TEST_ASSERT_EQUAL_UINT8(0, copy.count());

  // pruneStale: B keeps matching pairing (300), C changed pairing (400 -> 401), D unbonded (0).
  const bool changed = tbl.pruneStale([&](uint8_t addrType, const uint8_t addr[6]) -> uint32_t {
    if (addrType == 1 && memcmp(addr, addrB, 6) == 0) return 300u;
    if (addrType == 0 && memcmp(addr, addrC, 6) == 0) return 401u;
    return 0u;
  });
  TEST_ASSERT_TRUE(changed);
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
  TEST_ASSERT_NOT_NULL(tbl.findByPhone(1, addrB, 300u));
  TEST_ASSERT_NULL(tbl.findByKeyId(k4));
  TEST_ASSERT_NULL(tbl.findByKeyId(k5));

  // Second prune with same live bonds makes no changes.
  const bool changedAgain = tbl.pruneStale([&](uint8_t addrType, const uint8_t addr[6]) -> uint32_t {
    if (addrType == 1 && memcmp(addr, addrB, 6) == 0) return 300u;
    return 0u;
  });
  TEST_ASSERT_FALSE(changedAgain);
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
}

static CloudTelemetryPayload healthyTelemetry() {
  CloudTelemetryPayload t{};
  t.statusFlags = 0;
  t.refillState = 1;  // Normal / Idle
  t.coldState = 2;    // Ready / Cooling
  t.notice = NOTICE_NONE;
  t.tankCx10 = 35;    // 3.5 C
  t.startupCoolingS = 0;
  t.level[0] = 4;
  t.level[1] = 4;
  t.levelFlags = LEVEL_F_VALID;
  t.rtcFlags = 1;
  return t;
}

static inline uint8_t alertBit(alert_policy::AlertId id) {
  return static_cast<uint8_t>(1u << static_cast<uint8_t>(id));
}

static void alert_gas_no_water_refill_and_cold_fault(void) {
  alert_policy::AlertTracker tr;
  CloudTelemetryPayload t = healthyTelemetry();

  alert_policy::AlertEvalResult r = tr.evaluate(t, 1000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyActiveMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyClearedMask);

  // Gas alarm triggers and clears immediately.
  t.statusFlags = STATUS_F_GAS_TRIP;
  r = tr.evaluate(t, 2000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_GAS), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_GAS), r.newlyActiveMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyClearedMask);
  TEST_ASSERT_EQUAL_STRING("gas_alarm", alert_policy::alertCode(alert_policy::ALERT_GAS));

  t.statusFlags = 0;
  r = tr.evaluate(t, 3000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_GAS), r.newlyClearedMask);

  // No-water notice collapses refill timeout / fault (never duplicates refill_fault).
  t.notice = NOTICE_NO_WATER;
  t.refillState = 4;
  r = tr.evaluate(t, 4000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_NO_WATER), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_NO_WATER), r.newlyActiveMask);

  // Refill timeout (state 3) alone also maps to no_water.
  t.notice = NOTICE_NONE;
  t.refillState = 3;
  r = tr.evaluate(t, 5000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_NO_WATER), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyActiveMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyClearedMask);

  // Dedicated refill_fault when refillState == 4 without no_water.
  t.refillState = 4;
  r = tr.evaluate(t, 6000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_REFILL_FAULT), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_REFILL_FAULT), r.newlyActiveMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_NO_WATER), r.newlyClearedMask);

  t.refillState = 1;
  r = tr.evaluate(t, 7000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);

  // Cold fault (coldState == 0) and freeze cutoff (coldState == 4).
  t.coldState = 0;
  r = tr.evaluate(t, 8000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_COLD_FAULT), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_COLD_FAULT), r.newlyActiveMask);

  t.coldState = 4;
  r = tr.evaluate(t, 9000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_COLD_FAULT), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyActiveMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyClearedMask);

  t.coldState = 2;
  r = tr.evaluate(t, 10000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_COLD_FAULT), r.newlyClearedMask);

  // Sump leak and unexplained-refill lockout raise water_leak immediately.
  t.notice = NOTICE_LEAK;
  r = tr.evaluate(t, 11000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.newlyActiveMask);
  TEST_ASSERT_EQUAL_STRING("water_leak", alert_policy::alertCode(alert_policy::ALERT_WATER_LEAK));
  TEST_ASSERT_FALSE(alert_policy::isOptionalLowFlavor(alert_policy::ALERT_WATER_LEAK));

  t.notice = NOTICE_REFILL_LEAK;
  r = tr.evaluate(t, 12000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyActiveMask);

  t.notice = NOTICE_NONE;
  r = tr.evaluate(t, 13000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.newlyClearedMask);
}

static void alert_warm_tank_hold_and_hysteresis(void) {
  alert_policy::AlertTracker tr;
  CloudTelemetryPayload t = healthyTelemetry();

  // Warm temperature during startup cooling must NOT arm the timer.
  t.tankCx10 = 120;
  t.startupCoolingS = 300;
  alert_policy::AlertEvalResult r = tr.evaluate(t, 1000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 1000u + alert_policy::kWarmTankHoldMs + 1000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);

  // Once startupCoolingS == 0, >= 9.0 C must hold for full 10 min (600000 ms).
  t.startupCoolingS = 0;
  t.tankCx10 = 90;
  r = tr.evaluate(t, 10000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 10000u + alert_policy::kWarmTankHoldMs - 1u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 10000u + alert_policy::kWarmTankHoldMs);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WARM_TANK), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WARM_TANK), r.newlyActiveMask);

  // Hysteresis: stays active above 5.5 C (56), clears at <= 5.5 C (55).
  t.tankCx10 = 56;
  r = tr.evaluate(t, 700000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WARM_TANK), r.activeMask);

  t.tankCx10 = 55;
  r = tr.evaluate(t, 701000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WARM_TANK), r.newlyClearedMask);
}

static void alert_low_flavor_validity_hold_and_clear(void) {
  alert_policy::AlertTracker tr;
  CloudTelemetryPayload t = healthyTelemetry();

  // Invalid level flags must not trigger low-flavor alerts.
  t.levelFlags = 0;
  t.level[0] = 0;
  t.level[1] = 1;
  alert_policy::AlertEvalResult r = tr.evaluate(t, 1000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 20000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);

  // Valid levels <= 1 must be sustained for 15 s.
  t.levelFlags = LEVEL_F_VALID;
  t.level[0] = 1;
  t.level[1] = 0;
  r = tr.evaluate(t, 30000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 30000u + alert_policy::kLowFlavorHoldMs - 1u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  r = tr.evaluate(t, 30000u + alert_policy::kLowFlavorHoldMs);
  const uint8_t bothLow =
      static_cast<uint8_t>(alertBit(alert_policy::ALERT_LOW_FLAVOR_A) |
                           alertBit(alert_policy::ALERT_LOW_FLAVOR_B));
  TEST_ASSERT_EQUAL_UINT8(bothLow, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(bothLow, r.newlyActiveMask);
  TEST_ASSERT_TRUE(alert_policy::isOptionalLowFlavor(alert_policy::ALERT_LOW_FLAVOR_A));
  TEST_ASSERT_TRUE(alert_policy::isOptionalLowFlavor(alert_policy::ALERT_LOW_FLAVOR_B));
  TEST_ASSERT_FALSE(alert_policy::isOptionalLowFlavor(alert_policy::ALERT_GAS));

  // Transient unread holds active state instead of clearing prematurely.
  t.level[0] = LEVEL_UNKNOWN;
  r = tr.evaluate(t, 50000u);
  TEST_ASSERT_EQUAL_UINT8(bothLow, r.activeMask);

  // Refilling flavor A to >= 2 clears only A; B stays active at 1 until >= 2.
  t.level[0] = 2;
  t.level[1] = 1;
  r = tr.evaluate(t, 51000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_B), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_A), r.newlyClearedMask);

  t.level[1] = 2;
  r = tr.evaluate(t, 52000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_B), r.newlyClearedMask);
}

static void cloud_utc_epoch_to_civil_local_and_helpers(void) {
  RtcSetPayload rtc{};

  // Reject invalid epoch / timezone bounds.
  TEST_ASSERT_FALSE(alert_policy::utcEpochToCivilLocal(1600000000LL, 0, rtc));
  TEST_ASSERT_FALSE(alert_policy::utcEpochToCivilLocal(1709164800LL, -721, rtc));
  TEST_ASSERT_FALSE(alert_policy::utcEpochToCivilLocal(1709164800LL, 841, rtc));

  // Leap day 2024-02-29 23:30:00 UTC -> UTC, UTC+1, UTC+5:30.
  const int64_t leapLate = 1709249400LL;
  TEST_ASSERT_TRUE(alert_policy::utcEpochToCivilLocal(leapLate, 0, rtc));
  TEST_ASSERT_EQUAL_UINT16(2024, rtc.year);
  TEST_ASSERT_EQUAL_UINT8(2, rtc.month);
  TEST_ASSERT_EQUAL_UINT8(29, rtc.day);
  TEST_ASSERT_EQUAL_UINT8(23, rtc.hour);
  TEST_ASSERT_EQUAL_UINT8(30, rtc.minute);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.second);

  TEST_ASSERT_TRUE(alert_policy::utcEpochToCivilLocal(leapLate, 60, rtc));
  TEST_ASSERT_EQUAL_UINT16(2024, rtc.year);
  TEST_ASSERT_EQUAL_UINT8(3, rtc.month);
  TEST_ASSERT_EQUAL_UINT8(1, rtc.day);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.hour);
  TEST_ASSERT_EQUAL_UINT8(30, rtc.minute);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.second);

  TEST_ASSERT_TRUE(alert_policy::utcEpochToCivilLocal(leapLate, 330, rtc));
  TEST_ASSERT_EQUAL_UINT16(2024, rtc.year);
  TEST_ASSERT_EQUAL_UINT8(3, rtc.month);
  TEST_ASSERT_EQUAL_UINT8(1, rtc.day);
  TEST_ASSERT_EQUAL_UINT8(5, rtc.hour);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.minute);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.second);

  // 2024-03-01 02:15:30 UTC in UTC-6 (CST) rolls back into leap day 2024-02-29 20:15:30.
  TEST_ASSERT_TRUE(alert_policy::utcEpochToCivilLocal(1709259330LL, -360, rtc));
  TEST_ASSERT_EQUAL_UINT16(2024, rtc.year);
  TEST_ASSERT_EQUAL_UINT8(2, rtc.month);
  TEST_ASSERT_EQUAL_UINT8(29, rtc.day);
  TEST_ASSERT_EQUAL_UINT8(20, rtc.hour);
  TEST_ASSERT_EQUAL_UINT8(15, rtc.minute);
  TEST_ASSERT_EQUAL_UINT8(30, rtc.second);

  // Non-leap 2025-02-28 23:00:00 UTC in UTC+2 rolls straight to 2025-03-01 01:00:00.
  TEST_ASSERT_TRUE(alert_policy::utcEpochToCivilLocal(1740783600LL, 120, rtc));
  TEST_ASSERT_EQUAL_UINT16(2025, rtc.year);
  TEST_ASSERT_EQUAL_UINT8(3, rtc.month);
  TEST_ASSERT_EQUAL_UINT8(1, rtc.day);
  TEST_ASSERT_EQUAL_UINT8(1, rtc.hour);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.minute);
  TEST_ASSERT_EQUAL_UINT8(0, rtc.second);

  // isCloudHandle / isStreamHandle / formatHexLower.
  TEST_ASSERT_FALSE(lan_policy::isCloudHandle(static_cast<uint16_t>(CLOUD_HANDLE_BASE - 1)));
  TEST_ASSERT_TRUE(lan_policy::isCloudHandle(CLOUD_HANDLE_BASE));
  TEST_ASSERT_TRUE(lan_policy::isCloudHandle(static_cast<uint16_t>(CLOUD_HANDLE_BASE + CLOUD_MAX_LINKS - 1)));
  TEST_ASSERT_FALSE(lan_policy::isCloudHandle(static_cast<uint16_t>(CLOUD_HANDLE_BASE + CLOUD_MAX_LINKS)));
  TEST_ASSERT_FALSE(lan_policy::isCloudHandle(LAN_HANDLE_BASE));

  TEST_ASSERT_FALSE(lan_policy::isStreamHandle(0x0000));
  TEST_ASSERT_TRUE(lan_policy::isStreamHandle(LAN_HANDLE_BASE));
  TEST_ASSERT_TRUE(lan_policy::isStreamHandle(CLOUD_HANDLE_BASE));
  TEST_ASSERT_FALSE(lan_policy::isStreamHandle(0xFFFF));

  const uint8_t sample[4] = {0x00, 0x0A, 0xBC, 0xFF};
  char hex[9];
  lan_policy::formatHexLower(sample, sizeof(sample), hex);
  TEST_ASSERT_EQUAL_STRING("000abcff", hex);
}

static void phone_name_table_crud_eviction_and_sanitization(void) {
  lan_policy::PhoneNameTable<3> tbl;
  const uint8_t addrA[6] = {0x10, 0, 0, 0, 0, 1};
  const uint8_t addrB[6] = {0x20, 0, 0, 0, 0, 2};
  const uint8_t addrC[6] = {0x30, 0, 0, 0, 0, 3};
  const uint8_t addrD[6] = {0x40, 0, 0, 0, 0, 4};

  TEST_ASSERT_EQUAL_UINT8(0, tbl.count());
  TEST_ASSERT_TRUE(tbl.upsert(0, addrA, "Derek's iPhone", 14));
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
  // Re-upserting identical name reports no change.
  TEST_ASSERT_FALSE(tbl.upsert(0, addrA, "Derek's iPhone", 14));
  // Updating to a new name replaces in place.
  TEST_ASSERT_TRUE(tbl.upsert(0, addrA, "Kitchen iPad", 12));
  TEST_ASSERT_EQUAL_UINT8(1, tbl.count());
  const lan_policy::PhoneNameRecord *r = tbl.find(0, addrA);
  TEST_ASSERT_NOT_NULL(r);
  TEST_ASSERT_EQUAL_UINT8(12, r->nameLen);
  TEST_ASSERT_EQUAL_MEMORY("Kitchen iPad", r->name, 12);

  // Fill to capacity (3), then 4th FIFO-evicts oldest (addrA).
  TEST_ASSERT_TRUE(tbl.upsert(1, addrB, "Phone B", 7));
  TEST_ASSERT_TRUE(tbl.upsert(0, addrC, "Phone C", 7));
  TEST_ASSERT_EQUAL_UINT8(3, tbl.count());
  TEST_ASSERT_TRUE(tbl.upsert(1, addrD, "Phone D", 7));
  TEST_ASSERT_EQUAL_UINT8(3, tbl.count());
  TEST_ASSERT_NULL(tbl.find(0, addrA));
  TEST_ASSERT_NOT_NULL(tbl.find(1, addrB));
  TEST_ASSERT_NOT_NULL(tbl.find(0, addrC));
  TEST_ASSERT_NOT_NULL(tbl.find(1, addrD));

  // Serialization round-trip & corruption/bounds checks.
  lan_policy::PhoneNameTable<3> copy;
  TEST_ASSERT_TRUE(copy.load(tbl.data(), tbl.byteSize()));
  TEST_ASSERT_EQUAL_UINT8(3, copy.count());
  TEST_ASSERT_NOT_NULL(copy.find(1, addrD));

  uint8_t badBytes[sizeof(lan_policy::PhoneNameRecord) + 1];
  memset(badBytes, 0, sizeof(badBytes));
  TEST_ASSERT_FALSE(copy.load(badBytes, sizeof(badBytes)));
  TEST_ASSERT_EQUAL_UINT8(0, copy.count());

  lan_policy::PhoneNameRecord tooMany[4];
  memset(tooMany, 0, sizeof(tooMany));
  TEST_ASSERT_FALSE(copy.load(tooMany, sizeof(tooMany)));

  // Oversized nameLen in loaded blob is clamped to PHONE_NAME_MAX.
  lan_policy::PhoneNameRecord raw{};
  raw.addrType = 0;
  memcpy(raw.addr, addrA, 6);
  raw.nameLen = 99;
  memset(raw.name, 'x', PHONE_NAME_MAX);
  TEST_ASSERT_TRUE(copy.load(&raw, sizeof(raw)));
  TEST_ASSERT_EQUAL_UINT8(PHONE_NAME_MAX, copy.find(0, addrA)->nameLen);

  // removeByAddr deletes matching entry cleanly.
  TEST_ASSERT_TRUE(tbl.removeByAddr(0, addrC));
  TEST_ASSERT_FALSE(tbl.removeByAddr(0, addrC));
  TEST_ASSERT_EQUAL_UINT8(2, tbl.count());
  TEST_ASSERT_NULL(tbl.find(0, addrC));

  // UTF-8 name sanitizer strips ASCII control chars and avoids splitting multibyte sequences.
  char clean[PHONE_NAME_MAX + 1] = {};
  const uint8_t dirty[] = {'A', '\n', 'B', 0x7F, 'C', '\t', 'D'};
  const size_t n1 = direct_ota_policy::sanitizeUtf8Name(dirty, sizeof(dirty), clean, PHONE_NAME_MAX);
  clean[n1] = '\0';
  TEST_ASSERT_EQUAL_UINT(4, n1);
  TEST_ASSERT_EQUAL_STRING("ABCD", clean);

  // Only control chars -> 0 bytes.
  const uint8_t onlyCtrl[] = {'\r', '\n', 0x01, 0x7F};
  TEST_ASSERT_EQUAL_UINT(0, direct_ota_policy::sanitizeUtf8Name(onlyCtrl, sizeof(onlyCtrl), clean, PHONE_NAME_MAX));

  // Truncating inside a 3-byte UTF-8 sequence (e.g. '€' = E2 82 AC) trims cleanly before it.
  const uint8_t utf8[] = {'1', '2', '3', 0xE2, 0x82, 0xAC};
  const size_t n2 = direct_ota_policy::sanitizeUtf8Name(utf8, sizeof(utf8), clean, 5);
  TEST_ASSERT_EQUAL_UINT(3, n2);
  TEST_ASSERT_EQUAL_MEMORY("123", clean, 3);
}

static void trust_wire_sizes_and_proximity_boundary(void) {
  TEST_ASSERT_EQUAL_UINT(36, sizeof(BleTrustListEntryPayload));
  TEST_ASSERT_EQUAL_UINT(9, sizeof(BleTrustRevokePayload));
  TEST_ASSERT_EQUAL_UINT(2, sizeof(BleTrustRevokeRespPayload));
  TEST_ASSERT_EQUAL_UINT(32, sizeof(lan_policy::PhoneNameRecord));
  TEST_ASSERT_EQUAL_UINT(1, sizeof(TrustListReqPayload));
  TEST_ASSERT_EQUAL_UINT(30, sizeof(TrustListEntry));
  TEST_ASSERT_EQUAL_UINT(93, sizeof(TrustListRespPayload));
  TEST_ASSERT_EQUAL_UINT(9, sizeof(TrustRevokeOnePayload));
  TEST_ASSERT_EQUAL_UINT(4, sizeof(FactoryResetPayload));
  TEST_ASSERT_EQUAL_UINT(2, sizeof(FactoryResetAckPayload));
  TEST_ASSERT_EQUAL_UINT(76, sizeof(DirectOtaInfoPayload));

  TEST_ASSERT_EQUAL_UINT8(0x32, BLE_FRAME_PHONE_NAME);
  TEST_ASSERT_EQUAL_UINT8(0x33, BLE_FRAME_TRUST_LIST_REQ);
  TEST_ASSERT_EQUAL_UINT8(0x34, BLE_FRAME_TRUST_LIST_RESP);
  TEST_ASSERT_EQUAL_UINT8(0x35, BLE_FRAME_TRUST_REVOKE);
  TEST_ASSERT_EQUAL_UINT8(0x36, BLE_FRAME_TRUST_REVOKE_RESP);
  TEST_ASSERT_EQUAL_UINT8(0x37, BLE_FRAME_FACTORY_RESET);
  TEST_ASSERT_EQUAL_UINT8(0xD6, BRIDGE_ERR_PROXIMITY);
  TEST_ASSERT_EQUAL_UINT8(8, DIRECT_OTA_ERR_MACHINE_BUSY);

  // Physical/wet cycle starts & factory reset require BLE proximity; stops/cancels & reads stay allowed remotely.
  TEST_ASSERT_TRUE(direct_ota_policy::requiresBleProximity(MSG_FILL_START));
  TEST_ASSERT_TRUE(direct_ota_policy::requiresBleProximity(MSG_CLEAN_START));
  TEST_ASSERT_TRUE(direct_ota_policy::requiresBleProximity(MSG_PRIME_OPEN));
  TEST_ASSERT_TRUE(direct_ota_policy::requiresBleProximity(MSG_FACTORY_RESET));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_FILL_STOP));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_CLEAN_STOP));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_PRIME_SESSION_SET));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_STATUS_REQ));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_FLAVOR_SELECT));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_SETTING_SET_IF));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_PROTECTION_REQ));
  TEST_ASSERT_FALSE(direct_ota_policy::requiresBleProximity(MSG_LEAK_CLEAR));
}

static void alert_water_leak_and_low_flavor_interaction(void) {
  alert_policy::AlertTracker tr;
  CloudTelemetryPayload t = healthyTelemetry();

  TEST_ASSERT_EQUAL_STRING("water_leak", alert_policy::alertCode(alert_policy::ALERT_WATER_LEAK));
  TEST_ASSERT_FALSE(alert_policy::isOptionalLowFlavor(alert_policy::ALERT_WATER_LEAK));

  // NOTICE_LEAK fires water_leak immediately.
  t.notice = NOTICE_LEAK;
  alert_policy::AlertEvalResult r = tr.evaluate(t, 1000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.newlyActiveMask);

  // Transition to NOTICE_REFILL_LEAK keeps water_leak active without re-firing.
  t.notice = NOTICE_REFILL_LEAK;
  r = tr.evaluate(t, 2000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(0, r.newlyActiveMask);

  // CLOUD_TEL_F_LEAK_FAULT alone also holds water_leak active; coexist with low_flavor_a.
  t.notice = NOTICE_NONE;
  t.rtcFlags |= CLOUD_TEL_F_LEAK_FAULT;
  t.level[0] = 1;
  r = tr.evaluate(t, 3000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.activeMask);
  r = tr.evaluate(t, 3000u + alert_policy::kLowFlavorHoldMs);
  const uint8_t leakAndLowA = static_cast<uint8_t>(
      alertBit(alert_policy::ALERT_WATER_LEAK) | alertBit(alert_policy::ALERT_LOW_FLAVOR_A));
  TEST_ASSERT_EQUAL_UINT8(leakAndLowA, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_A), r.newlyActiveMask);

  // Clearing leak fault leaves low_flavor_a active until level >= 2.
  t.rtcFlags &= static_cast<uint8_t>(~CLOUD_TEL_F_LEAK_FAULT);
  r = tr.evaluate(t, 25000u);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_A), r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_WATER_LEAK), r.newlyClearedMask);

  t.level[0] = 3;
  r = tr.evaluate(t, 26000u);
  TEST_ASSERT_EQUAL_UINT8(0, r.activeMask);
  TEST_ASSERT_EQUAL_UINT8(alertBit(alert_policy::ALERT_LOW_FLAVOR_A), r.newlyClearedMask);
}

static void direct_ota_busy_guard_and_overnight_window(void) {
  CloudTelemetryPayload t = healthyTelemetry();
  t.rtcFlags = CLOUD_TEL_F_RTC_VALID | CLOUD_TEL_F_IDLE_ASLEEP;

  // Idle machine (even with compressor running) is not busy.
  TEST_ASSERT_FALSE(direct_ota_policy::isMachineBusy(t));
  t.statusFlags = STATUS_F_COMPRESSOR;
  TEST_ASSERT_FALSE(direct_ota_policy::isMachineBusy(t));
  t.statusFlags = 0;

  // Every active wet/dispense/gas flag marks machine busy.
  const uint8_t busyFlags[] = {
    STATUS_F_PRIMING, STATUS_F_FILLING, STATUS_F_CLEANING,
    STATUS_F_AIRING, STATUS_F_POURING, STATUS_F_REFILL, STATUS_F_GAS_TRIP
  };
  for (size_t i = 0; i < sizeof(busyFlags); ++i) {
    CloudTelemetryPayload b = t;
    b.statusFlags = busyFlags[i];
    TEST_ASSERT_TRUE(direct_ota_policy::isMachineBusy(b));
  }

  // Sweep, move, sump leak, and unexplained-refill lockout notices all block install.
  const uint8_t busyNotices[] = {NOTICE_SWEEP, NOTICE_MOVE, NOTICE_LEAK, NOTICE_REFILL_LEAK};
  for (size_t i = 0; i < sizeof(busyNotices); ++i) {
    CloudTelemetryPayload b = t;
    b.notice = busyNotices[i];
    TEST_ASSERT_TRUE(direct_ota_policy::isMachineBusy(b));
  }

  // Overnight window: 02:00..04:59 always; 22:00..05:59 when QUIET_NOW is set.
  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(1, 0));
  TEST_ASSERT_TRUE(direct_ota_policy::isOvernightWindow(2, 0));
  TEST_ASSERT_TRUE(direct_ota_policy::isOvernightWindow(4, 0));
  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(5, 0));
  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(23, 0));

  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(21, CLOUD_TEL_F_QUIET_NOW));
  TEST_ASSERT_TRUE(direct_ota_policy::isOvernightWindow(22, CLOUD_TEL_F_QUIET_NOW));
  TEST_ASSERT_TRUE(direct_ota_policy::isOvernightWindow(0, CLOUD_TEL_F_QUIET_NOW));
  TEST_ASSERT_TRUE(direct_ota_policy::isOvernightWindow(5, CLOUD_TEL_F_QUIET_NOW));
  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(6, CLOUD_TEL_F_QUIET_NOW));
  TEST_ASSERT_FALSE(direct_ota_policy::isOvernightWindow(14, CLOUD_TEL_F_QUIET_NOW));

  // Full auto-update trigger gating.
  TEST_ASSERT_TRUE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, t, true, 3, false));
  // Missing autoUpdate / avail / idle / telemetry / localTime / cooldown blocks it.
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      false, true, true, true, t, true, 3, false));
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, false, true, true, t, true, 3, false));
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, false, true, t, true, 3, false));
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, false, t, true, 3, false));
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, t, false, 3, false));
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, t, true, 3, true));

  // Must be asleep (IDLE_ASLEEP set).
  CloudTelemetryPayload awake = t;
  awake.rtcFlags = CLOUD_TEL_F_RTC_VALID;
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, awake, true, 3, false));

  // Active pour or safety fault (leak / no-water / cold fault) blocks overnight update.
  CloudTelemetryPayload pouring = t;
  pouring.statusFlags = STATUS_F_POURING;
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, pouring, true, 3, false));

  CloudTelemetryPayload leak = t;
  leak.rtcFlags |= CLOUD_TEL_F_LEAK_FAULT;
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, leak, true, 3, false));

  CloudTelemetryPayload coldFault = t;
  coldFault.coldState = 0;
  TEST_ASSERT_FALSE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, coldFault, true, 3, false));

  // Quiet hours at 23:00 while asleep triggers auto-update.
  CloudTelemetryPayload quietAsleep = t;
  quietAsleep.rtcFlags |= CLOUD_TEL_F_QUIET_NOW;
  TEST_ASSERT_TRUE(direct_ota_policy::shouldTriggerAutoUpdate(
      true, true, true, true, quietAsleep, true, 23, false));
}

static void cloud_auth_and_ota_canonical_signing_messages() {
  uint8_t pub[cloud_auth_policy::kEd25519PubLen];
  for (size_t i = 0; i < sizeof(pub); ++i) pub[i] = static_cast<uint8_t>(i);
  char certMsg[80] = {};
  const size_t certLen = cloud_auth_policy::formatDeviceCertMessage(pub, certMsg);
  TEST_ASSERT_EQUAL_UINT32(78u, static_cast<uint32_t>(certLen));
  TEST_ASSERT_EQUAL_STRING(
      "hsm-device-v1:000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
      certMsg);

  const char *nonce = "0123456789abcdef0123456789abcdef";
  const char *tok = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  const char *prev = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
  char authMsg[256] = {};
  const size_t authLen = cloud_auth_policy::formatMachineAuthMessage(
      nonce, "7AFC20", tok, "", authMsg);
  TEST_ASSERT_GREATER_THAN_UINT32(0u, static_cast<uint32_t>(authLen));
  TEST_ASSERT_EQUAL_STRING(
      "hsm-auth-v1:0123456789abcdef0123456789abcdef:7AFC20:"
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:",
      authMsg);

  char authRekey[256] = {};
  TEST_ASSERT_GREATER_THAN_UINT32(
      0u,
      static_cast<uint32_t>(cloud_auth_policy::formatMachineAuthMessage(
          nonce, "7AFC20", tok, prev, authRekey)));
  TEST_ASSERT_EQUAL_STRING(
      "hsm-auth-v1:0123456789abcdef0123456789abcdef:7AFC20:"
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:"
      "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
      authRekey);

  // Reject malformed nonces, zero unit, and non-hex tokens.
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(cloud_auth_policy::formatMachineAuthMessage(
              "short", "7AFC20", tok, "", authMsg)));
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(cloud_auth_policy::formatMachineAuthMessage(
              nonce, "000000", tok, "", authMsg)));
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(cloud_auth_policy::formatMachineAuthMessage(
              nonce, "7afc20", tok, "", authMsg)));
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(cloud_auth_policy::formatMachineAuthMessage(
              nonce, "7AFC20", tok, "bad", authMsg)));

  uint8_t sha[32];
  for (size_t i = 0; i < 32; ++i) sha[i] = static_cast<uint8_t>(0xA0u + i);
  char otaMsg[ota_verify::kMaxMsgCap] = {};
  const size_t otaLen = ota_verify::formatImageSigningMessage(
      "appliance", "faucet", "app", "2026.11.30 18de84110",
      1796027782u, 1877248u, 3229995006u, 0u, sha, otaMsg);
  TEST_ASSERT_GREATER_THAN_UINT32(0u, static_cast<uint32_t>(otaLen));
  TEST_ASSERT_EQUAL_STRING(
      "hsm-ota-v1\n"
      "machine=appliance\n"
      "target=faucet\n"
      "kind=app\n"
      "version=2026.11.30 18de84110\n"
      "build_epoch=1796027782\n"
      "bytes=1877248\n"
      "crc32=3229995006\n"
      "art_crc32=0\n"
      "sha256=a0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebf\n",
      otaMsg);

  // Reject newline injection and zero byte length.
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(ota_verify::formatImageSigningMessage(
              "appliance", "faucet\nkind=art", "app", "1.0", 1u, 100u, 1u, 0u, sha, otaMsg)));
  TEST_ASSERT_EQUAL_UINT32(
      0u, static_cast<uint32_t>(ota_verify::formatImageSigningMessage(
              "appliance", "faucet", "app", "1.0", 1u, 0u, 1u, 0u, sha, otaMsg)));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(validates_ssid_and_password_bounds);
  RUN_TEST(scan_merge_dedups_filters_bench_and_pins_connected);
  RUN_TEST(scan_merge_caps_at_max_and_keeps_strongest);
  RUN_TEST(classifies_disconnect_reasons_and_signal_bars);
  RUN_TEST(coordinator_persists_only_on_connected_and_restores_on_cancel);
  RUN_TEST(lan_sha256_and_hkdf_rfc5869_case1);
  RUN_TEST(lan_golden_handshake_vector);
  RUN_TEST(lan_wire_helpers_and_wake_policy);
  RUN_TEST(lan_key_table_crud_eviction_load_and_prune);
  RUN_TEST(alert_gas_no_water_refill_and_cold_fault);
  RUN_TEST(alert_warm_tank_hold_and_hysteresis);
  RUN_TEST(alert_low_flavor_validity_hold_and_clear);
  RUN_TEST(cloud_utc_epoch_to_civil_local_and_helpers);
  RUN_TEST(phone_name_table_crud_eviction_and_sanitization);
  RUN_TEST(trust_wire_sizes_and_proximity_boundary);
  RUN_TEST(alert_water_leak_and_low_flavor_interaction);
  RUN_TEST(direct_ota_busy_guard_and_overnight_window);
  RUN_TEST(cloud_auth_and_ota_canonical_signing_messages);
  return UNITY_END();
}
