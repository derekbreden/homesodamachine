#include <unity.h>
#include <string.h>

#include "wifi_policy.h"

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

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(validates_ssid_and_password_bounds);
  RUN_TEST(scan_merge_dedups_filters_bench_and_pins_connected);
  RUN_TEST(scan_merge_caps_at_max_and_keeps_strongest);
  RUN_TEST(classifies_disconnect_reasons_and_signal_bars);
  RUN_TEST(coordinator_persists_only_on_connected_and_restores_on_cancel);
  return UNITY_END();
}
