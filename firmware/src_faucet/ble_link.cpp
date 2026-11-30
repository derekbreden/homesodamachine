#include <Arduino.h>
#include <NimBLEDevice.h>
#include <esp_mac.h>

#include "ble_link.h"
#include "base_link.h"
#include "ble_ota.h"
#include "ble_image.h"
#include "cloud_link.h"
#include "cloud_ota.h"
#include "direct_ota_policy.h"
#include "fw_version.h"
#include "lan_link.h"
#include "lan_protocol.h"
#include "phone_bridge.h"
#include "phone_trust.h"
#include "wifi_sta.h"

// NimBLE's own permission for every subscription it registers.
extern "C" void ble_gatts_set_clt_cfg_perm_flags(uint8_t flags);

// ESP's connection reattempt restarts advertising from a field set this code
// never fills, and leaves an empty advertisement on air. platformio.ini
// compiles it out; a build that has it back does not build.
#if !defined(MYNEWT_VAL_BLE_ENABLE_CONN_REATTEMPT) || MYNEWT_VAL_BLE_ENABLE_CONN_REATTEMPT
#error "esp32s3_faucet needs -DMYNEWT_VAL_BLE_ENABLE_CONN_REATTEMPT=0 (platformio.ini)"
#endif

// Nordic UART Service — the same three UUIDs the iOS app already knows.
static const char *NUS_SERVICE = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
static const char *NUS_RX      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
static const char *NUS_TX      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

// 0xFFFF is the company id reserved for a device that has none.
static const uint16_t MFG_ID = 0xFFFF;

static const uint8_t BLE_TEXT = 0x01;

static NimBLEServer         *server = nullptr;
static NimBLECharacteristic *txChar = nullptr;
/// Any phone on (BLE or LAN). loop()'s, from the links below.
static bool                  anyConnected = false;
/// Any BLE phone on. Drives BLE advertising interval and status.
static bool                  bleConnected = false;
/// What `adv->start()` last said, which is not the same as the stack existing.
static bool                  advertising = false;
/// A radio-bench run has BLE off the air, and nothing here puts it back.
static bool                  quiet = false;
/// A phone let go. Set on the NimBLE task, acted on in loop().
static volatile bool         restartOwed = false;
/// When advertising was first found stopped with no phone on, or 0.
static uint32_t              offAirSinceMs = 0;
static uint32_t              offAirRestarts = 0;
static const uint32_t        OFF_AIR_GRACE_MS = 1000;

// How often the controller is told again what this board advertises.
static const uint32_t PAYLOAD_REASSERT_MS = 10000;
static uint32_t       payloadPushedAtMs = 0;
static uint32_t       payloadRefusals = 0;

static IdentityPayload identity{};
static bool            haveIdentity = false;
static uint32_t        identityAskedAtMs = 0;

static VersionsPayload versions{};
static bool            haveVersions = false;
static uint32_t        versionsAskedAtMs = 0;

// A write arrives on the NimBLE task; anything that touches flash, LVGL or J3
// has to happen in loop(). A ring rather than one slot, because one slot made
// the connection interval the transfer rate: the phone could not put a second
// frame on the air until this board had been round its whole loop once, so a
// picture crawled in at a frame per 15 ms no matter what the radio could do.
//
// Nothing is lost by dropping when it fills, either. Every frame carries its
// own offset, so a sender that overran this is told where the board actually
// got to and winds back — which is cheaper than making the phone wait for a
// board that is usually keeping up.
static const uint16_t RX_FRAME = 560;   // one full MTU's worth, and room over
static const uint8_t  RX_RING  = 12;
static_assert(RX_FRAME == LAN_MAX_FRAME, "RX_FRAME must match LAN_MAX_FRAME");
struct RxFrame {
  uint16_t len;
  uint16_t conn;   // the link it arrived on
  uint8_t  data[RX_FRAME];
};
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
static RxFrame ring[RX_RING];
static volatile uint8_t rxHead = 0;   // NimBLE and Core-0 LAN write here
static volatile uint8_t rxTail = 0;   // loop() reads from here
static uint32_t stageDrops = 0;

static bool stageRxFrame(uint16_t conn, const uint8_t *data, uint16_t len) {
  if ((len && !data) || len > RX_FRAME) {
    portENTER_CRITICAL(&rxMux);
    ++stageDrops;
    portEXIT_CRITICAL(&rxMux);
    return false;
  }
  bool ok = false;
  portENTER_CRITICAL(&rxMux);
  const uint8_t next = static_cast<uint8_t>((rxHead + 1) % RX_RING);
  if (next != rxTail) {
    if (len) memcpy(ring[rxHead].data, data, len);
    ring[rxHead].len = len;
    ring[rxHead].conn = conn;
    rxHead = next;
    ok = true;
  } else {
    ++stageDrops;
  }
  portEXIT_CRITICAL(&rxMux);
  return ok;
}

uint8_t bleLinkRxSpace() {
  portENTER_CRITICAL(&rxMux);
  const uint8_t used = static_cast<uint8_t>((rxHead + RX_RING - rxTail) % RX_RING);
  portEXIT_CRITICAL(&rxMux);
  const uint8_t cap = static_cast<uint8_t>(RX_RING - 1);
  return used < cap ? static_cast<uint8_t>(cap - used) : 0;
}

bool bleLinkLanStageRx(uint16_t handle, const uint8_t *data, uint16_t len) {
  if (!lan_policy::isStreamHandle(handle)) return false;
  return stageRxFrame(handle, data, len);
}

// ── The links, and the one that is the session ───────────────────────────
//
// NimBLE takes three at once, and this board advertises while there is room
// for another, so a second phone — or a laptop — can be on while the first is
// mid-transfer. The frame protocol has one phone in it at a time: one OTA
// session, one picture in flight. So one link is the session: a transfer's
// frames are sized to its MTU and go to it alone, and only its leaving ends
// what was in flight. A frame from another link makes that link the session
// when nothing is in flight. A reply goes back down the link that asked, a
// picture read back to the phone reading it, and what the machine holds to
// every link that can carry it — see notify.
//
// The NimBLE task only writes down which links exist and what each negotiated.
// loop() decides the session and tells the OTA and picture paths, which reach
// flash, J3 and the glass.
struct Link {
  uint16_t handle;   // BLE_HS_CONN_HANDLE_NONE when the row is empty
  uint16_t mtu;
  uint32_t gen;      // which connection, since a handle is used again
  bool     secured;  // encryption was settled, one way or the other
  bool     bonded;   // encrypted under a bond, so `id` names the phone
  PhoneId  id;       // the phone's identity address, which a bond resolves
};
static constexpr size_t MAX_LINKS =
    CONFIG_BT_NIMBLE_MAX_CONNECTIONS + LAN_MAX_LINKS + CLOUD_MAX_LINKS;
static portMUX_TYPE linksMux = portMUX_INITIALIZER_UNLOCKED;
static Link         links[MAX_LINKS];
static uint32_t     linkGen = 0;

static uint8_t  bleLinkCount = 0;    // loop()'s, BLE-only (for advertising room)
static uint8_t  totalLinkCount = 0;  // loop()'s, BLE + LAN + Cloud
static uint16_t session = BLE_HS_CONN_HANDLE_NONE;
static uint32_t sessionGen = 0;
/// The link whose frame is being handled, while dispatchFrame runs.
static uint16_t replyTo = BLE_HS_CONN_HANDLE_NONE;

// What the session's link has actually negotiated. A notification larger than
// that is truncated by the host stack rather than split — the phone gets a frame
// header promising more bytes than arrived, and nothing later can put that right.
static uint16_t linkMtu = 23;

static void linkUp(uint16_t handle) {
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links) {
    if (l.handle != BLE_HS_CONN_HANDLE_NONE) continue;
    uint32_t gen = ++linkGen;
    if (gen == 0) gen = ++linkGen;
    l = {handle, 23, gen, false, false, {}};
    break;
  }
  portEXIT_CRITICAL(&linksMux);
}

uint32_t bleLinkLanUp(uint16_t handle, const PhoneId &id) {
  if (!lan_policy::isStreamHandle(handle)) return 0;
  uint32_t gen = 0;
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links) {
    if (l.handle == handle) l.handle = BLE_HS_CONN_HANDLE_NONE;
  }
  for (Link &l : links) {
    if (l.handle != BLE_HS_CONN_HANDLE_NONE) continue;
    gen = ++linkGen;
    if (gen == 0) gen = ++linkGen;
    l = {handle, LAN_LINK_MTU, gen, true, true, id};
    break;
  }
  portEXIT_CRITICAL(&linksMux);
  return gen;
}

void bleLinkLanDown(uint16_t handle, uint32_t gen) {
  if (!lan_policy::isStreamHandle(handle)) return;
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links) {
    if (l.handle == handle && l.gen == gen) {
      l.handle = BLE_HS_CONN_HANDLE_NONE;
    }
  }
  portEXIT_CRITICAL(&linksMux);
}

static void linkMtuIs(uint16_t handle, uint16_t mtu) {
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links)
    if (l.handle == handle) l.mtu = mtu;
  portEXIT_CRITICAL(&linksMux);
}

static void linkSecured(uint16_t handle, bool bonded, uint8_t idType, const uint8_t *id) {
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links) {
    if (l.handle != handle || (l.secured && l.bonded == bonded)) continue;
    l.secured = true;
    l.bonded = bonded;
    l.id.type = idType;
    memcpy(l.id.addr, id, sizeof(l.id.addr));
  }
  portEXIT_CRITICAL(&linksMux);
}

static void linkDown(uint16_t handle) {
  portENTER_CRITICAL(&linksMux);
  for (Link &l : links)
    if (l.handle == handle) l.handle = BLE_HS_CONN_HANDLE_NONE;
  portEXIT_CRITICAL(&linksMux);
}

static bool linkFind(uint16_t handle, Link &out) {
  bool found = false;
  portENTER_CRITICAL(&linksMux);
  for (const Link &l : links) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE || l.handle != handle) continue;
    out = l;
    found = true;
  }
  portEXIT_CRITICAL(&linksMux);
  return found;
}

static void useMtu(uint16_t mtu) {
  if (mtu == linkMtu) return;
  linkMtu = mtu;
  bleOtaSetMtu(mtu);
  Serial.printf("BLE: MTU %u\n", mtu);
}

static void adopt(const Link &l) {
  session = l.handle;
  sessionGen = l.gen;
  useMtu(l.mtu);
}

// ── Where each phone stands ──────────────────────────────────────────────
// loop()'s own view, one row per link: worked out again when the link bonds
// or the trusted phones change, and sent to the phone when it moves. A phone
// also hears it each time it asks who the machine is, which it does once its
// notifications are on — a move before that has no one listening.
struct Standing {
  uint16_t handle;
  uint32_t gen;
  bool     secured;
  bool     bonded;
  uint32_t trustGen;
  uint8_t  state;     // TRUST_STATE_*
  uint32_t sinceMs;   // when this connection came up
  uint8_t  trustTag;  // its last admitted client attempt, for unsolicited state
};
static Standing standing[MAX_LINKS];

static uint8_t standingOf(uint16_t handle, uint32_t gen) {
  for (const Standing &s : standing)
    if (s.handle == handle && s.gen == gen) return s.state;
  return TRUST_STATE_UNPAIRED;
}

static bool fits(uint16_t len, uint16_t mtu);

static bool sendFrameToLink(const Link &l, const uint8_t *frame, uint16_t frameLen) {
  if (l.handle == BLE_HS_CONN_HANDLE_NONE || frameLen < 3) return false;
  if (!fits(static_cast<uint16_t>(frameLen - 3), l.mtu)) return false;
  if (lan_policy::isLanHandle(l.handle)) {
    return lanLinkSend(l.handle, l.gen, frame, frameLen);
  }
  if (lan_policy::isCloudHandle(l.handle)) {
    return cloudLinkSend(l.handle, l.gen, frame, frameLen);
  }
  if (!txChar) return false;
  txChar->setValue(frame, frameLen);
  return txChar->notify(l.handle);
}

// One frame to one link, while it is still the same connection.
static bool notifyLink(uint16_t handle, uint32_t gen, uint8_t type, const void *data, uint16_t len) {
  Link l;
  if (!linkFind(handle, l) || l.gen != gen) return false;
  uint8_t frame[3 + 64];
  if (len > sizeof(frame) - 3) return false;
  frame[0] = type;
  frame[1] = (uint8_t)(len & 0xFF);
  frame[2] = (uint8_t)(len >> 8);
  if (len) memcpy(frame + 3, data, len);
  return sendFrameToLink(l, frame, (uint16_t)(3 + len));
}

static void sendLanHintTo(uint16_t handle, uint32_t gen, bool wifiUp, uint32_t ip) {
  BleLanHintPayload hint{};
  hint.flags = (wifiUp && ip != 0) ? LAN_HINT_F_WIFI_UP : 0;
  hint.protoVer = LAN_PROTO_VER;
  hint.port = LAN_TCP_PORT;
  hint.ip = (wifiUp && ip != 0) ? ip : 0;
  notifyLink(handle, gen, BLE_FRAME_LAN_HINT, &hint, sizeof(hint));
}

void bleLinkOnWifiHint(bool wifiUp, uint32_t ip) {
  Link now[MAX_LINKS];
  portENTER_CRITICAL(&linksMux);
  memcpy(now, links, sizeof(now));
  portEXIT_CRITICAL(&linksMux);
  for (const Link &l : now) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) continue;
    if (lan_policy::isStreamHandle(l.handle)) continue;
    sendLanHintTo(l.handle, l.gen, wifiUp, ip);
  }
}

void bleLinkBroadcastDirectOtaStatus(const BleDirectOtaStatusPayload &st) {
  Link now[MAX_LINKS];
  portENTER_CRITICAL(&linksMux);
  memcpy(now, links, sizeof(now));
  portEXIT_CRITICAL(&linksMux);
  for (const Link &l : now) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) continue;
    notifyLink(l.handle, l.gen, BLE_FRAME_DIRECT_OTA_STATUS, &st, sizeof(st));
  }
}

static void rememberTrustTag(uint16_t handle, uint32_t gen, uint8_t tag) {
  for (Standing &s : standing)
    if (s.handle == handle && s.gen == gen) s.trustTag = tag;
}

static void sendTrust(uint16_t handle, uint32_t gen, uint8_t outcome, int incomingTag = -1) {
  Link l;
  if (!linkFind(handle, l) || l.gen != gen) return;
  uint8_t tag = 0;
  for (const Standing &s : standing)
    if (s.handle == handle && s.gen == gen) tag = s.trustTag;
  if (incomingTag >= 0) tag = (uint8_t)incomingTag;
  const bool asking = phoneTrustAsking(handle, gen) && phoneTrustClientTag(handle, gen) == tag;
  const uint8_t state = standingOf(handle, gen);
  const uint16_t retry = state == TRUST_STATE_TRUSTED ? 0 : phoneTrustRetryAfter(handle, gen, l.id, tag);
  const uint16_t remaining = phoneTrustRemaining(handle, gen, tag);
  // The original three bytes stay at the front. Legacy apps ignore this
  // optional timing/tag suffix; every multibyte value is explicitly LE.
  const uint8_t body[] = {state, (uint8_t)(asking ? 1 : 0), outcome,
                         (uint8_t)retry, (uint8_t)(retry >> 8),
                         (uint8_t)remaining, (uint8_t)(remaining >> 8), tag};
  notifyLink(handle, gen, BLE_FRAME_TRUST, body, sizeof(body));
}

static void settleStanding(const Link *now) {
  const uint32_t trustGen = phoneTrustGeneration();
  for (size_t i = 0; i < MAX_LINKS; i++) {
    const Link &l = now[i];
    Standing &s = standing[i];
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) {
      s = Standing{BLE_HS_CONN_HANDLE_NONE, 0, false, false, 0, TRUST_STATE_UNPAIRED, 0, 0};
      continue;
    }
    const bool fresh = s.handle != l.handle || s.gen != l.gen;
    if (!fresh && s.secured == l.secured && s.bonded == l.bonded && s.trustGen == trustGen) continue;
    const bool isStream = lan_policy::isStreamHandle(l.handle);
    if (!isStream && l.secured && l.bonded && (fresh || !s.secured || !s.bonded)) {
      phoneTrustSyncBond(l.id);
    }
    if (l.secured && (fresh || !s.secured)) {
      char line[64];
      if (lan_policy::isCloudHandle(l.handle)) {
        snprintf(line, sizeof(line), "Cloud: phone %02X%02X%02X%02X%02X%02X connected",
                 l.id.addr[5], l.id.addr[4], l.id.addr[3], l.id.addr[2], l.id.addr[1], l.id.addr[0]);
      } else if (lan_policy::isLanHandle(l.handle)) {
        snprintf(line, sizeof(line), "LAN: phone %02X%02X%02X%02X%02X%02X connected",
                 l.id.addr[5], l.id.addr[4], l.id.addr[3], l.id.addr[2], l.id.addr[1], l.id.addr[0]);
      } else {
        snprintf(line, sizeof(line), "BLE: phone %02X%02X%02X%02X%02X%02X %s after %lu ms",
                 l.id.addr[5], l.id.addr[4], l.id.addr[3], l.id.addr[2], l.id.addr[1], l.id.addr[0],
                 l.bonded ? "bonded" : "did not bond",
                 (unsigned long)(fresh ? 0 : millis() - s.sinceMs));
      }
      baseLinkSay(line);
    }
    const uint8_t state = !l.bonded ? TRUST_STATE_UNPAIRED
                        : phoneTrustKnows(l.id) ? TRUST_STATE_TRUSTED
                        : TRUST_STATE_VIEWER;
    const bool moved = !fresh && state != s.state;
    s = Standing{l.handle, l.gen, l.secured, l.bonded, trustGen, state,
                 fresh ? millis() : s.sinceMs, (uint8_t)(fresh ? 0 : s.trustTag)};
    if (moved || (fresh && l.bonded)) sendTrust(l.handle, l.gen, TRUST_OUTCOME_NONE);
  }
}

bool bleLinkUp(uint16_t handle, uint32_t gen) {
  Link l;
  return linkFind(handle, l) && l.gen == gen;
}

void bleLinkTrustEnded(uint16_t handle, uint32_t gen, uint8_t outcome) {
  if (outcome == TRUST_OUTCOME_TRUSTED) {
    for (Standing &s : standing) {
      if (s.handle != handle || s.gen != gen) continue;
      s.state = TRUST_STATE_TRUSTED;
      s.trustGen = phoneTrustGeneration();
    }
  }
  sendTrust(handle, gen, outcome);
}

// Once a pass, before anything is sent: which links are up, whether the
// session is still one of them, and the MTU frames are sized to.
static void settleLinks() {
  Link now[MAX_LINKS];
  portENTER_CRITICAL(&linksMux);
  memcpy(now, links, sizeof(now));
  portEXIT_CRITICAL(&linksMux);

  const Link *first = nullptr;
  const Link *held = nullptr;
  bleLinkCount = 0;
  totalLinkCount = 0;
  for (const Link &l : now) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) continue;
    ++totalLinkCount;
    if (!lan_policy::isStreamHandle(l.handle)) ++bleLinkCount;
    if (!first) first = &l;
    if (l.handle == session && l.gen == sessionGen) held = &l;
  }
  bleConnected = bleLinkCount > 0;
  anyConnected = totalLinkCount > 0;

  if (session != BLE_HS_CONN_HANDLE_NONE && !held) {
    // What was in flight was the phone's that left, and no one else's.
    session = BLE_HS_CONN_HANDLE_NONE;
    bleOtaDisconnected();
    bleImageDisconnected();
  }
  if (held) useMtu(held->mtu);
  else if (first) adopt(*first);
  else useMtu(23);   // the next phone negotiates its own

  settleStanding(now);
}

// A frame from a link that is not the session makes it the session, unless the
// session has something in flight. Whether the link is the session once heard.
static bool heardFrom(uint16_t handle) {
  if (handle == session) return true;
  if (bleOtaTarget() != OTA_TGT_NONE || bleImageBusy()) return false;
  Link l;
  if (!linkFind(handle, l)) return false;
  adopt(l);
  return true;
}

// A TRANSFER BELONGS TO THE SESSION. The OTA and picture paths each hold one
// transfer's state, so a second phone's frames would write into the first
// one's: its picture into the middle of another slot, its BEGIN ending an
// update it never started. While the session has one in flight, another
// link's BEGIN is told the board is busy and the rest of what it sends toward
// a transfer is not heard.
static bool transferFrame(uint8_t type) {
  return type == BLE_FRAME_OTA_BEGIN || type == BLE_FRAME_OTA_DATA ||
         type == BLE_FRAME_IMG_BEGIN || type == BLE_FRAME_IMG_DATA ||
         type == BLE_FRAME_IMG_END || type == BLE_FRAME_IMG_ABORT ||
         type == BLE_FRAME_IMG_ERASE;
}

// What the transfer in flight says, which only the phone running it is asking
// for: the OTA's asks and its end, a picture's acks and its read-back.
static bool sessionFrame(uint8_t type) {
  return type == BLE_FRAME_OTA_NEED || type == BLE_FRAME_OTA_END || type == BLE_FRAME_IMG_ACK;
}

// What the machine holds is every phone's news, whoever's frame changed it: a
// phone that did not hear a slot fill would offer it as free.
static bool everyoneFrame(uint8_t type) {
  return type == BLE_FRAME_IMG_STATE || type == BLE_FRAME_ART_STATE ||
         type == BLE_FRAME_VERSIONS;
}

// A PICTURE READ BACK GOES TO THE PHONE THAT ASKED FOR IT, at that link's own
// MTU. Reading is no transfer in flight — any phone may ask while another
// updates — so it is not the session's.
static uint16_t reader = BLE_HS_CONN_HANDLE_NONE;
static uint32_t readerGen = 0;

static void readAskedOn(uint16_t handle) {
  Link l;
  if (!linkFind(handle, l)) return;
  reader = l.handle;
  readerGen = l.gen;
  bleImageSetMtu(l.mtu);
}

// A picture read back out of flash is the largest thing sent this way now, and
// it is sent a full MTU at a time — so this carries one, and says whether the
// stack took it. A reader that cannot tell has no way to pace itself, and this
// used to answer an oversized frame by silently dropping it.
//
// A FRAME THE LINK CANNOT CARRY IS NOT SENT AT ALL. Refusing it here is the
// difference between a caller that knows to ask again and a phone handed a
// header for bytes that were cut off in the radio.
//
// A reply goes down the link that asked, and what that link took is the
// answer. What a transfer says goes to the session alone, and a picture read
// back to the phone reading it. What the machine holds, and anything else,
// goes to every link that can carry it, and what the session took is the answer.
static bool fits(uint16_t len, uint16_t mtu) { return (uint32_t)len + 3 <= (uint32_t)mtu - 3; }

static bool notify(uint8_t type, const void *data, uint16_t len) {
  uint8_t frame[3 + 560];
  if (len > sizeof(frame) - 3) return false;
  frame[0] = type;
  frame[1] = (uint8_t)(len & 0xFF);
  frame[2] = (uint8_t)(len >> 8);
  if (len) memcpy(frame + 3, data, len);
  const uint16_t frameLen = (uint16_t)(3 + len);

  if (replyTo != BLE_HS_CONN_HANDLE_NONE && !everyoneFrame(type)) {
    Link l;
    if (!linkFind(replyTo, l)) return false;
    return sendFrameToLink(l, frame, frameLen);
  }

  if (type == BLE_FRAME_IMG_PIX) {
    Link l;
    if (!linkFind(reader, l) || l.gen != readerGen) return false;
    return sendFrameToLink(l, frame, frameLen);
  }

  if (sessionFrame(type)) {
    if (session == BLE_HS_CONN_HANDLE_NONE) return false;
    Link l;
    if (!linkFind(session, l) || l.gen != sessionGen) return false;
    return sendFrameToLink(l, frame, frameLen);
  }

  Link now[MAX_LINKS];
  portENTER_CRITICAL(&linksMux);
  memcpy(now, links, sizeof(now));
  portEXIT_CRITICAL(&linksMux);
  bool took = false;
  for (const Link &l : now) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) continue;
    const bool sent = sendFrameToLink(l, frame, frameLen);
    if (l.handle == session && l.gen == sessionGen) took = sent;
  }
  return took;
}

// One line to the phone, in the text vocabulary it already reads.
static void sayToPhone(const char *text) { notify(BLE_TEXT, text, (uint16_t)strlen(text)); }

bool bleLinkDeliver(uint16_t handle, uint32_t gen, uint8_t reqId, uint8_t type,
                    const void *body, uint16_t len) {
  uint8_t frame[3 + sizeof(BridgeHeader) + 64];
  if (len > sizeof(frame) - 3 - sizeof(BridgeHeader)) return false;
  const uint16_t plen = (uint16_t)(sizeof(BridgeHeader) + len);
  const uint16_t frameLen = (uint16_t)(3 + plen);
  frame[0] = BLE_FRAME_MACHINE;
  frame[1] = (uint8_t)(plen & 0xFF);
  frame[2] = (uint8_t)(plen >> 8);
  frame[3] = reqId;
  frame[4] = type;
  if (len) memcpy(frame + 3 + sizeof(BridgeHeader), body, len);

  if (handle != BLE_LINK_EVERY) {
    Link l;
    if (!linkFind(handle, l) || l.gen != gen) return false;
    return sendFrameToLink(l, frame, frameLen);
  }

  Link now[MAX_LINKS];
  portENTER_CRITICAL(&linksMux);
  memcpy(now, links, sizeof(now));
  portEXIT_CRITICAL(&linksMux);
  bool took = false;
  for (const Link &l : now) {
    if (l.handle == BLE_HS_CONN_HANDLE_NONE) continue;
    took = sendFrameToLink(l, frame, frameLen) || took;
  }
  return took;
}

// Which bridge this board carries. A phone that hears none is talking to a
// faucet that predates it.
static void sendBridgeVersion() {
  const uint8_t version = BRIDGE_VERSION;
  notify(BLE_FRAME_BRIDGE, &version, sizeof(version));
}

static void sendIdentity() {
  // Everything a picker needs on one screen: which machine, which unit, what it
  // is called, and what this display is running.
  uint8_t body[1 + 3 + (MACHINE_NAME_MAX + 1) + 32];
  size_t n = 0;
  body[n++] = haveIdentity ? identity.model : 0;
  memcpy(body + n, haveIdentity ? identity.unit : (const uint8_t *)"\0\0\0", 3); n += 3;
  memset(body + n, 0, MACHINE_NAME_MAX + 1);
  if (haveIdentity) strncpy((char *)(body + n), identity.name, MACHINE_NAME_MAX);
  n += MACHINE_NAME_MAX + 1;
  size_t vlen = strlen(FW_VERSION);
  if (vlen > 31) vlen = 31;
  memcpy(body + n, FW_VERSION, vlen); n += vlen;
  body[n++] = 0;
  notify(BLE_FRAME_IDENTITY, body, (uint16_t)n);
}

// A phone asking whether a machine is current is asking about every board on
// it. An entry the main board has not been told about carries an empty string,
// which the phone reads as "has not said" rather than as current.
static void sendVersions() {
  if (!haveVersions) return;
  notify(BLE_FRAME_VERSIONS, &versions, sizeof(versions));
}

void bleLinkOnVersions(const VersionsPayload &all) {
  versions = all;
  haveVersions = true;
  cloudOtaOnVersions(all);
  // Sent on every answer rather than on a change. This frame is larger than the
  // default MTU carries, so the first one after a connection may not fit; the
  // poll behind it is what makes that heal instead of stranding the phone on a
  // machine whose versions it never learned.
  sendVersions();
}

// ── What this board advertises ────────────────────────────────────────────
static void advertisedName(char *out, size_t cap) {
  if (haveIdentity && identity.name[0]) {
    snprintf(out, cap, "%s", identity.name);
    return;
  }
  uint8_t unit[3];
  if (haveIdentity) {
    memcpy(unit, identity.unit, 3);
  } else {
    // Until the main board answers, this display's own MAC names the board.
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    unit[0] = mac[3]; unit[1] = mac[4]; unit[2] = mac[5];
  }
  snprintf(out, cap, "SodaMachine %02X-%02X", unit[1], unit[2]);
}

// WHICH MACHINE THIS IS RIDES THE SAME PACKET AS THE SERVICE UUID.
//
// A phone scans for one service and iOS hands the app only the packets that
// carry it. The scan response arrives as its own report with no service UUID in
// it, so a filtered scan drops it whole and everything written there is unread.
//
// The primary advertisement holds all three: 3 bytes of flags, 18 for the
// 128-bit service UUID, 8 for the manufacturer block — 29 of the 31 there are.
// The name is what the scan response carries, and nothing the phone needs to
// find this machine depends on that report arriving.
//
// THE CONTROLLER IS TOLD AGAIN, EVERY TEN SECONDS, WHAT TO SAY. It keeps its own
// copy of both payloads and nothing on this side can read that copy back.
// Anything in the stack that writes the advertisement behind this code — ESP's
// connection reattempt is one, and platformio.ini compiles it out — leaves the
// controller advertising whatever it wrote: connectable, on air,
// ble_gap_adv_active() true. An empty one leaves the scan response alone on
// air: a name, no flags, no service, no unit. A phone filtering on the service
// never sees one of those packets, and every check on this board says
// advertising. Writing both payloads again is one HCI command each, legal while
// advertising runs, and it bounds that state to ten seconds whatever wrote it.
static bool pushPayloads() {
  char name[32];
  advertisedName(name, sizeof(name));

  uint8_t mfg[6];
  mfg[0] = (uint8_t)(MFG_ID & 0xFF);
  mfg[1] = (uint8_t)(MFG_ID >> 8);
  mfg[2] = haveIdentity ? identity.model : 0;
  memcpy(mfg + 3, haveIdentity ? identity.unit : (const uint8_t *)"\0\0\0", 3);

  NimBLEAdvertisementData primary;
  primary.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  primary.addServiceUUID(NimBLEUUID(NUS_SERVICE));
  primary.setManufacturerData(mfg, sizeof(mfg));

  NimBLEAdvertisementData scan;
  scan.setName(name);

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  const bool primaryTaken = adv->setAdvertisementData(primary);
  const bool scanTaken = adv->setScanResponseData(scan);
  payloadPushedAtMs = millis();
  if (primaryTaken && scanTaken) return true;

  ++payloadRefusals;
  char line[80];
  snprintf(line, sizeof(line), "BLE: the controller refused the %s (%lu so far)",
           !primaryTaken ? "advertisement" : "scan response", (unsigned long)payloadRefusals);
  Serial.println(line);
  baseLinkSay(line);
  return false;
}

// Stopped, both payloads written, started. A payload the controller would not
// take is not advertised over: the start waits for the next service pass to
// write it again.
//
// At the stack's own pace with no phone on — 30 to 60 ms — and every 400 to
// 500 ms beside one, so a phone arriving still finds the machine in a second or
// so and the one already on keeps the air for its transfer.
static void applyAdvertising() {
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->stop();
  adv->setMinInterval(bleConnected ? 640 : 0);   // 0.625 ms units; 0 is the stack's default
  adv->setMaxInterval(bleConnected ? 800 : 0);

  char name[32];
  advertisedName(name, sizeof(name));
  NimBLEDevice::setDeviceName(name);

  advertising = pushPayloads() && adv->start();
  Serial.printf("BLE: %s as '%s'\n",
                advertising ? "advertising" : "ADVERTISING REFUSED", name);
}

void bleLinkOnIdentity(const IdentityPayload &id) {
  const bool changed = !haveIdentity || memcmp(&identity, &id, sizeof(id)) != 0;
  identity = id;
  haveIdentity = true;
  if (changed) {
    Serial.printf("IDENTITY model=%u unit=%02X%02X%02X name=%s\n",
                  id.model, id.unit[0], id.unit[1], id.unit[2],
                  id.name[0] ? id.name : "(unset)");
    applyAdvertising();
    char advName[32];
    advertisedName(advName, sizeof(advName));
    lanLinkUpdateIdentity(id.unit, id.model, advName);
    cloudLinkUpdateIdentity(id.unit, id.model, advName);
  }
  // Every answer reaches the phone, not only a changed one: a name it just sent
  // is confirmed whether or not it differs from the one the machine had.
  sendIdentity();
}

void bleLinkOnSrcNeed(uint32_t offset, uint16_t len) {
  if (cloudOtaActive() && cloudOtaOnSrcNeed(offset, len)) return;
  bleOtaOnSrcNeed(offset, len);
}

void bleLinkOnSrcEnd(const OtaStatePayload &state) {
  if (cloudOtaActive() && cloudOtaOnSrcEnd(state)) return;
  bleOtaOnSrcEnd(state);
}

// ── NimBLE callbacks ──────────────────────────────────────────────────────
// Whatever a link carries says how it is secured, so a phone is known by its
// bond from the first frame it sends encrypted, whether or not the stack's own
// word that encryption changed arrived for this connection.
static void secureFrom(NimBLEConnInfo &info) {
  if (!info.isEncrypted()) return;
  const NimBLEAddress id = info.getIdAddress();
  linkSecured(info.getConnHandle(), info.isBonded(), id.getType(), id.getVal());
}

class TxCB : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic *, NimBLEConnInfo &info, uint16_t sub) override {
    if (sub) secureFrom(info);
  }
};

class RxCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *chr, NimBLEConnInfo &info) override {
    secureFrom(info);
    NimBLEAttValue raw = chr->getValue();
    stageRxFrame(info.getConnHandle(), raw.data(), (uint16_t)raw.length());
  }
};

// Everything here runs on the NimBLE task. It writes down what happened to
// which link and leaves the rest to loop(): see settleLinks.
class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    linkUp(info.getConnHandle());
    Serial.println("BLE: connected");
    versionsAskedAtMs = 0;
    restartOwed = true;   // taking the connection stopped advertising
    // The pull costs one round trip per frame, so the connection interval is
    // the transfer rate. Ask for the shortest iOS grants.
    server->updateConnParams(info.getConnHandle(), 12, 24, 0, 200);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    const NimBLEAddress id = info.getIdAddress();
    linkSecured(info.getConnHandle(), info.isBonded() && info.isEncrypted(),
                id.getType(), id.getVal());
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &info, int reason) override {
    linkDown(info.getConnHandle());
    Serial.printf("BLE: disconnected, reason 0x%x\n", reason);
    // ADVERTISING IS loop()'S ALONE. This runs on the NimBLE task, and a start
    // from here races whatever loop() is doing to the same advertising object —
    // so this only says it is owed, and the next service pass writes both
    // payloads and starts.
    restartOwed = true;
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo &info) override {
    linkMtuIs(info.getConnHandle(), mtu);
  }
};

void bleLinkBegin() {
  for (Link &l : links) l.handle = BLE_HS_CONN_HANDLE_NONE;
  for (Standing &s : standing) s.handle = BLE_HS_CONN_HANDLE_NONE;

  char name[32];
  advertisedName(name, sizeof(name));
  NimBLEDevice::init(name);
  // Load trusted phones and prune stale LAN keys only after NimBLE's bond store is live.
  phoneTrustBegin();
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  // Bonded, Secure Connections, and no passkey: the faucet has no keypad and
  // the phone is in the hand of whoever just set it up. A bond is what lets a
  // phone be known again on its next connection.
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  // Subscribing to TX takes an encrypted link. iOS meets the refusal by
  // encrypting under the phone's bond, or, for a phone with none, by asking
  // its owner to pair — the way Apple's accessory guidelines have pairing
  // begin.
  ble_gatts_set_clt_cfg_perm_flags(BLE_ATT_F_READ | BLE_ATT_F_WRITE | BLE_ATT_F_WRITE_ENC);

  server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCB());
  server->advertiseOnDisconnect(false);   // loop() restarts it: see onDisconnect

  // On for good, so a start NimBLE makes on its own after a host reset writes
  // the scan response back along with the advertisement.
  NimBLEDevice::getAdvertising()->enableScanResponse(true);

  NimBLEService *svc = server->createService(NUS_SERVICE);
  txChar = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  txChar->setCallbacks(new TxCB());
  NimBLECharacteristic *rx =
      svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCB());

  BleOtaSeams seams{};
  seams.notify = notify;
  seams.sendSrc = baseLinkSendOtaSrc;
  seams.onLocalProgress = faucetApplyOta;
  seams.self = OTA_TGT_FAUCET;
  bleOtaBegin(seams);

  BleImageSeams img{};
  img.notify = notify;
  img.onProgress = faucetApplyImage;
  img.onStoreMoved = faucetRebindLogos;
  img.setArt = faucetSetFlavorArt;
  img.readArt = faucetReadFlavorArt;
  img.onStored = faucetRequestRelay;
  img.onRead = faucetSayRead;
  img.onReadAsked = faucetSayReadAsked;
  img.onErased = faucetRequestErase;
  bleImageBegin(img);

  applyAdvertising();
  Serial.printf("BLE: advertising as '%s'\n", name);
}

static uint32_t lastTouchTxMs = 0;

// What a phone may ask over the bridge without being trusted: to read. Any
// other request changes the machine.
static bool bridgeReads(uint8_t type) {
  return type == MSG_STATUS_REQ || type == MSG_FLAVOR_QUERY || type == MSG_RATIO_QUERY ||
         type == MSG_FILL_QUERY || type == MSG_CLEAN_QUERY || type == MSG_SOUND_CFG_GET ||
         type == MSG_PRIME_SESSION_QUERY || type == MSG_SETTING_GET ||
         type == MSG_PROTECTION_REQ;
}

static bool changesMachine(uint8_t type, const uint8_t *payload, uint16_t plen) {
  switch (type) {
    case BLE_FRAME_OTA_BEGIN:
    case BLE_FRAME_OTA_DATA:
    case BLE_FRAME_IMG_BEGIN:
    case BLE_FRAME_IMG_DATA:
    case BLE_FRAME_IMG_END:
    case BLE_FRAME_IMG_ERASE:
    case BLE_FRAME_ART_SET:
    case BLE_FRAME_DIRECT_OTA_START:
    case BLE_FRAME_TRUST_REVOKE:
    case BLE_FRAME_FACTORY_RESET:
      return true;
    case BLE_FRAME_MACHINE_REQ:
      return plen < sizeof(BridgeHeader) || !bridgeReads(payload[1]);
    default:
      return type == BLE_TEXT && plen >= 9 && !memcmp(payload, "IDENTITY ", 9);
  }
}

// A change from a phone the machine does not trust, answered as refused in the
// form that change's own answer takes. The rest of a transfer whose start was
// refused is dropped.
static void refuseUntrusted(const Link &l, uint8_t type, const uint8_t *payload, uint16_t plen) {
  switch (type) {
    case BLE_FRAME_MACHINE_REQ:
      if (plen >= 1) bleLinkDeliver(l.handle, l.gen, payload[0], BRIDGE_ERR_UNTRUSTED, nullptr, 0);
      return;
    case BLE_FRAME_IMG_BEGIN:
    case BLE_FRAME_IMG_ERASE: {
      BleImgAck ack{plen ? payload[0] : (uint8_t)0, BLE_IMG_FAILED, BLE_IMG_ERR_UNTRUSTED, 0};
      notify(BLE_FRAME_IMG_ACK, &ack, sizeof(ack));
      return;
    }
    case BLE_FRAME_ART_SET:
      bleImagePublishArt();   // the faces as they stand, which the phone settles back to
      return;
    case BLE_FRAME_OTA_BEGIN: {
      OtaStatePayload st{OTA_STATE_FAILED, OTA_ERR_UNTRUSTED, 0};
      notify(BLE_FRAME_OTA_END, &st, sizeof(st));
      return;
    }
    case BLE_FRAME_DIRECT_OTA_START: {
      BleDirectOtaStatusPayload st{};
      cloudOtaFillBleStatus(st);
      st.phase = DIRECT_OTA_PHASE_FAILED;
      st.err = DIRECT_OTA_ERR_UNTRUSTED;
      notifyLink(l.handle, l.gen, BLE_FRAME_DIRECT_OTA_STATUS, &st, sizeof(st));
      return;
    }
    case BLE_FRAME_TRUST_REVOKE: {
      BleTrustRevokeRespPayload resp{0, 0};
      notifyLink(l.handle, l.gen, BLE_FRAME_TRUST_REVOKE_RESP, &resp, sizeof(resp));
      return;
    }
    case BLE_FRAME_FACTORY_RESET:
      sendTrust(l.handle, l.gen, TRUST_OUTCOME_NONE);
      baseLinkSay("factory-reset refused: untrusted phone");
      return;
    case BLE_TEXT:
      sayToPhone("ERR:IDENTITY:UNTRUSTED");
      return;
    default:
      return;
  }
}

// A phone asking to be trusted, or withdrawing its ask. A link not encrypted
// under a bond has nothing to keep the phone by.
static void onTrustAsk(const Link &l, const BleTrustAskPayload &req) {
  if (req.reason == TRUST_CANCEL) {
    if (!phoneTrustWithdraw(l.handle, l.gen, req.clientTag))
      sendTrust(l.handle, l.gen, TRUST_OUTCOME_CANCELED, req.clientTag);
    return;
  }
  if (standingOf(l.handle, l.gen) == TRUST_STATE_TRUSTED) {
    rememberTrustTag(l.handle, l.gen, req.clientTag);
    sendTrust(l.handle, l.gen, TRUST_OUTCOME_TRUSTED, req.clientTag);
    return;
  }
  if (!l.bonded) {
    rememberTrustTag(l.handle, l.gen, req.clientTag);
    sendTrust(l.handle, l.gen, TRUST_OUTCOME_UNPAIRED, req.clientTag);
    return;
  }
  if (!phoneTrustAsk(l.handle, l.gen, l.id, req)) {
    sendTrust(l.handle, l.gen, phoneTrustRefusal(l.id), req.clientTag);
    return;
  }
  rememberTrustTag(l.handle, l.gen, req.clientTag);
  sendTrust(l.handle, l.gen, TRUST_OUTCOME_NONE, req.clientTag);
}

static void dispatchFrame(const uint8_t *work, uint16_t len) {
  if (len < 3) return;
  const uint8_t type = work[0];
  const uint16_t plen = (uint16_t)(work[1] | (work[2] << 8));
  if (3 + plen > len) return;
  const uint8_t *payload = work + 3;

  Link from;
  if (!linkFind(replyTo, from)) return;
  const bool fromStream = lan_policy::isStreamHandle(from.handle);

  // Keepalive echo on any transport; never wakes the kitchen displays.
  if (type == BLE_FRAME_PING) {
    const uint16_t echoLen = plen > 16 ? 16 : plen;
    notifyLink(from.handle, from.gen, BLE_FRAME_PONG, payload, echoLen);
    return;
  }

  // Trust prompts require Bluetooth proximity; drop over LAN & Cloud.
  if (type == BLE_FRAME_TRUST_ASK && fromStream) {
    return;
  }

  const bool mutates = changesMachine(type, payload, plen);
  const bool proximityRefused =
      fromStream && type == BLE_FRAME_MACHINE_REQ &&
      plen >= sizeof(BridgeHeader) &&
      direct_ota_policy::requiresBleProximity(payload[1]);

  // THE PHONE IS A FINGER ON THIS MACHINE. Over BLE anything it says holds both
  // glasses lit; over LAN or Cloud only interactive mutations and trust prompts
  // wake the kitchen displays so passive reads leave them dim.
  const bool shouldWake = !fromStream ||
      (!proximityRefused &&
       lan_policy::shouldWakeDisplayOnLan(type, mutates, BLE_FRAME_TRUST_ASK, BLE_FRAME_IMG_ABORT));
  if (shouldWake) {
    const uint32_t now = millis();
    if (now - lastTouchTxMs >= 1000) {
      lastTouchTxMs = now;
      baseLinkTouched();
    }
  }

  const uint8_t trustState = standingOf(from.handle, from.gen);

  // Provision per-bond LAN credentials exclusively over an encrypted, bonded,
  // trusted BLE link so forgotten/untrusted phones cannot re-fetch LAN keys.
  if (type == BLE_FRAME_LAN_CRED_REQ) {
    if (fromStream) return;
    BleLanCredPayload resp{};
    resp.protoVer = LAN_PROTO_VER;
    resp.port = LAN_TCP_PORT;
    if (from.secured && from.bonded && trustState == TRUST_STATE_TRUSTED &&
        phoneTrustLanKeyForBond(from.id, resp.keyId, resp.secret)) {
      resp.flags = LAN_CRED_F_VALID;
      WifiStatusPayload wst{};
      wifiStaFillStatus(wst);
      if (wst.state == WIFI_STATE_CONNECTED && wst.ip != 0) {
        resp.flags |= LAN_CRED_F_WIFI_UP;
        resp.ip = wst.ip;
      }
    }
    notifyLink(from.handle, from.gen, BLE_FRAME_LAN_CRED, &resp, sizeof(resp));
    volatile uint8_t *p = reinterpret_cast<volatile uint8_t *>(&resp);
    for (size_t i = 0; i < sizeof(resp); ++i) p[i] = 0;
    return;
  }

  // Provision per-machine cloud relay token only to trusted, bonded/authenticated phones.
  if (type == BLE_FRAME_CLOUD_CRED_REQ) {
    BleCloudCredPayload resp{};
    resp.protoVer = LAN_PROTO_VER;
    if (from.secured && from.bonded && trustState == TRUST_STATE_TRUSTED &&
        phoneTrustCloudToken(resp.cloudToken)) {
      resp.flags = CLOUD_CRED_F_VALID;
      if (cloudLinkConnected()) resp.flags |= CLOUD_CRED_F_ONLINE;
      WifiStatusPayload wst{};
      wifiStaFillStatus(wst);
      if (wst.state == WIFI_STATE_CONNECTED && wst.ip != 0) {
        resp.flags |= CLOUD_CRED_F_WIFI_UP;
      }
    }
    notifyLink(from.handle, from.gen, BLE_FRAME_CLOUD_CRED, &resp, sizeof(resp));
    volatile uint8_t *p = reinterpret_cast<volatile uint8_t *>(&resp);
    for (size_t i = 0; i < sizeof(resp); ++i) p[i] = 0;
    return;
  }

  if (type == BLE_FRAME_PHONE_NAME) {
    const bool allowed = fromStream
        ? (trustState == TRUST_STATE_TRUSTED)
        : (from.secured && from.bonded);
    if (allowed && plen >= 1) {
      char clean[PHONE_NAME_MAX] = {};
      const size_t cleanLen =
          direct_ota_policy::sanitizeUtf8Name(payload, plen, clean, PHONE_NAME_MAX);
      if (cleanLen >= 1) {
        phoneTrustSetName(from.id, clean, cleanLen);
      }
    }
    return;
  }

  if (type == BLE_FRAME_TRUST_LIST_REQ) {
    if (trustState != TRUST_STATE_TRUSTED) return;
    BleTrustListEntryPayload entries[TRUST_MAX];
    const uint8_t total = phoneTrustFillBleList(from.id, entries, TRUST_MAX);
    if (total == 0) {
      BleTrustListEntryPayload empty{};
      notifyLink(from.handle, from.gen, BLE_FRAME_TRUST_LIST_RESP, &empty, sizeof(empty));
    } else {
      const uint8_t sendN = total < TRUST_MAX ? total : TRUST_MAX;
      for (uint8_t i = 0; i < sendN; ++i) {
        notifyLink(from.handle, from.gen, BLE_FRAME_TRUST_LIST_RESP,
                   &entries[i], sizeof(entries[i]));
      }
    }
    return;
  }

  if (type == BLE_FRAME_DIRECT_OTA_QUERY) {
    BleDirectOtaStatusPayload st{};
    cloudOtaFillBleStatus(st);
    notifyLink(from.handle, from.gen, BLE_FRAME_DIRECT_OTA_STATUS, &st, sizeof(st));
    return;
  }

  if (mutates && trustState != TRUST_STATE_TRUSTED) {
    refuseUntrusted(from, type, payload, plen);
    return;
  }

  if (type == BLE_FRAME_TRUST_REVOKE) {
    if (fromStream || plen < sizeof(BleTrustRevokePayload)) {
      BleTrustRevokeRespPayload resp{0, phoneTrustCount()};
      notifyLink(from.handle, from.gen, BLE_FRAME_TRUST_REVOKE_RESP, &resp, sizeof(resp));
      return;
    }
    BleTrustRevokePayload req{};
    memcpy(&req, payload, sizeof(req));
    if (req.mode == TRUST_REVOKE_ALL) {
      phoneTrustForget(true /* deferBleUnpair */);
      BleTrustRevokeRespPayload resp{1, 0};
      notifyLink(from.handle, from.gen, BLE_FRAME_TRUST_REVOKE_RESP, &resp, sizeof(resp));
      delay(30);
      phoneTrustDeleteAllBleBonds();
      return;
    }
    bool ok = false;
    uint8_t revokedKey[LAN_KEY_ID_LEN] = {};
    bool hasKey = false;
    PhoneId revokedId{};
    if (req.mode == TRUST_REVOKE_BY_INDEX) {
      ok = phoneTrustRevokeOne(req.arg[0], nullptr, revokedKey, hasKey, &revokedId, true);
    } else if (req.mode == TRUST_REVOKE_BY_KEYID) {
      uint8_t acc = 0;
      for (size_t i = 0; i < LAN_KEY_ID_LEN; ++i) acc |= req.arg[i];
      if (acc != 0) {
        ok = phoneTrustRevokeOne(0xFF, req.arg, revokedKey, hasKey, &revokedId, true);
      }
    }
    BleTrustRevokeRespPayload resp{static_cast<uint8_t>(ok ? 1 : 0), phoneTrustCount()};
    notifyLink(from.handle, from.gen, BLE_FRAME_TRUST_REVOKE_RESP, &resp, sizeof(resp));
    if (ok) {
      if (revokedId.type == from.id.type &&
          memcmp(revokedId.addr, from.id.addr, sizeof(revokedId.addr)) == 0) {
        delay(30);
      }
      phoneTrustDeleteBleBond(revokedId);
    }
    return;
  }

  if (type == BLE_FRAME_FACTORY_RESET) {
    if (fromStream || plen < sizeof(FactoryResetPayload)) return;
    FactoryResetPayload req{};
    memcpy(&req, payload, sizeof(req));
    if (req.magic == FACTORY_RESET_MAGIC) {
      baseLinkSendFactoryReset(req);
    }
    return;
  }

  if (type == BLE_FRAME_DIRECT_OTA_START) {
    if (plen >= sizeof(DirectOtaCmdPayload)) {
      DirectOtaCmdPayload cmd{};
      memcpy(&cmd, payload, sizeof(cmd));
      cloudOtaOnCmd(cmd.action, cmd.targetMask);
    }
    BleDirectOtaStatusPayload st{};
    cloudOtaFillBleStatus(st);
    notifyLink(from.handle, from.gen, BLE_FRAME_DIRECT_OTA_STATUS, &st, sizeof(st));
    return;
  }
  if (type == BLE_FRAME_TRUST_ASK && plen >= BLE_TRUST_ASK_PREFIX) {
    BleTrustAskPayload req{};
    memcpy(&req, payload, plen < sizeof(req) ? plen : sizeof(req));
    onTrustAsk(from, req);
    return;
  }

  if (type == BLE_FRAME_OTA_BEGIN && cloudOtaActive()) {
    OtaStatePayload st{OTA_STATE_FAILED, OTA_ERR_BUSY, 0};
    notify(BLE_FRAME_OTA_END, &st, sizeof(st));
    return;
  }
  if (bleOtaHandleFrame(type, payload, plen)) return;
  if (bleImageHandleFrame(type, payload, plen)) return;
  if (type == BLE_TEXT && plen == 8 && !memcmp(payload, "IDENTITY", 8)) {
    sendIdentity();
    sendVersions();
    sendBridgeVersion();
    sendTrust(from.handle, from.gen, TRUST_OUTCOME_NONE);
    WifiStatusPayload wst{};
    wifiStaFillStatus(wst);
    if (wst.state == WIFI_STATE_CONNECTED && wst.ip != 0) {
      sendLanHintTo(from.handle, from.gen, true, wst.ip);
    }
    BleDirectOtaStatusPayload otaSt{};
    cloudOtaFillBleStatus(otaSt);
    notifyLink(from.handle, from.gen, BLE_FRAME_DIRECT_OTA_STATUS, &otaSt, sizeof(otaSt));
    versionsAskedAtMs = 0;   // and ask the main board again, in case it has news
    return;
  }

  // What the phone asks of the machine, for the main board to answer.
  if (type == BLE_FRAME_MACHINE_REQ) {
    if (proximityRefused) {
      bleLinkDeliver(from.handle, from.gen, payload[0], BRIDGE_ERR_PROXIMITY, nullptr, 0);
      return;
    }
    Link l;
    if (linkFind(replyTo, l)) phoneBridgeRequest(l.handle, l.gen, payload, plen);
    return;
  }

  // `IDENTITY <name>`: the console's own verb, from the phone. The name is the
  // main board's to keep, so it crosses J3 as MSG_IDENTITY_SET and comes back
  // as the MSG_RESP_IDENTITY a query gets — which re-advertises and sends the
  // phone its identity frame. The bytes after the space are the name, as they
  // are, clipped to MACHINE_NAME_MAX; none of them clears it. A machine the
  // phone cannot name is told so, rather than left waiting for a frame.
  if (type == BLE_TEXT && plen >= 9 && !memcmp(payload, "IDENTITY ", 9)) {
    IdentityNamePayload req{};
    const uint16_t n = plen - 9 < MACHINE_NAME_MAX ? (uint16_t)(plen - 9) : MACHINE_NAME_MAX;
    memcpy(req.name, payload + 9, n);
    BaseLinkStatus st;
    baseLinkReadStatus(st);
    if (!st.connected) sayToPhone("ERR:IDENTITY:LINK_DOWN");
    else if (!baseLinkSendOtaSrc(MSG_IDENTITY_SET, &req, sizeof(req))) sayToPhone("ERR:IDENTITY:BUSY");
    return;
  }

  // Anything else the phone says goes to the main board's console. The phone is
  // the half of this machine with no wire on it, and its own log is not
  // reachable from a bench — so a decision it made silently, like declining to
  // ask for a picture, had no way of being seen at all.
  if (type == BLE_TEXT && plen) {
    char text[80];
    const uint16_t n = plen < sizeof(text) - 1 ? plen : (uint16_t)(sizeof(text) - 1);
    memcpy(text, payload, n);
    text[n] = '\0';
    char line[96];
    snprintf(line, sizeof(line), "[phone] %s", text);
    baseLinkSay(line);
  }
}

void bleLinkService() {
  settleLinks();
  bleOtaService();
  bleImageService();   // whatever a read-back still owes the phone
  phoneBridgeService();
  phoneTrustService();

  // A RADIO THAT HAS STOPPED IS A MACHINE NO PHONE CAN FIND, and nothing else
  // on this board reads it. It advertises whenever there is room for another
  // phone: one already on — mid-update, or just open — does not hide the
  // machine from the next. Advertising goes back on the moment
  // a phone arrives or leaves, and a second after it is found stopped with room
  // — except through a bench run, whose whole point is BLE off the air.
  //
  // The second is what a phone whose connection broke while it was being set up
  // leaves behind: the controller stopped advertising to take the connection,
  // and the host told nobody about either the connection or its end.
  if (!quiet) {
    const bool room = bleLinkCount < CONFIG_BT_NIMBLE_MAX_CONNECTIONS;
    const bool onAir = !room || NimBLEDevice::getAdvertising()->isAdvertising();
    if (onAir) offAirSinceMs = 0;
    else if (!offAirSinceMs) offAirSinceMs = millis() | 1;

    const bool stranded = offAirSinceMs && millis() - offAirSinceMs >= OFF_AIR_GRACE_MS;
    if (restartOwed || stranded) {
      restartOwed = false;
      offAirSinceMs = 0;
      // Through applyAdvertising even when already on air: a phone arriving or
      // leaving changes the pace it advertises at.
      if (room) applyAdvertising();
      if (room && stranded && !bleConnected) {
        char line[64];
        snprintf(line, sizeof(line), "BLE: found off air with no phone, advertising again (%lu)",
                 (unsigned long)++offAirRestarts);
        baseLinkSay(line);
      }
    }
    if (millis() - payloadPushedAtMs >= PAYLOAD_REASSERT_MS) pushPayloads();
  }

  // Until the main board answers, this board is advertising its own MAC rather
  // than the machine's. Ask again until it does.
  if (!haveIdentity && millis() - identityAskedAtMs >= 2000) {
    identityAskedAtMs = millis();
    baseLinkSendOtaSrc(MSG_IDENTITY_QUERY, nullptr, 0);
  }

  // Boards reboot into new images, so this is asked for again rather than once.
  if (millis() - versionsAskedAtMs >= (anyConnected ? 5000UL : 30000UL)) {
    versionsAskedAtMs = millis();
    baseLinkSendOtaSrc(MSG_VERSIONS_QUERY, nullptr, 0);
  }

  // Everything the radio or LAN left, not one frame. Draining one per pass is what
  // made this board's own loop the ceiling on how fast a picture could arrive.
  // Re-settle links right before draining so a Core-0 LAN client that finished
  // authentication since line 1062 already has its standing settled before its
  // first frame (e.g. IDENTITY) is dispatched.
  {
    bool hasRx = false;
    portENTER_CRITICAL(&rxMux);
    hasRx = (rxTail != rxHead);
    portEXIT_CRITICAL(&rxMux);
    if (hasRx) settleLinks();
  }
  for (;;) {
    static uint8_t work[RX_FRAME];
    uint16_t conn = BLE_HS_CONN_HANDLE_NONE;
    uint16_t flen = 0;
    bool have = false;
    portENTER_CRITICAL(&rxMux);
    if (rxTail != rxHead) {
      const RxFrame &f = ring[rxTail];
      conn = f.conn;
      flen = f.len;
      if (flen) memcpy(work, f.data, flen);
      rxTail = static_cast<uint8_t>((rxTail + 1) % RX_RING);
      have = true;
    }
    portEXIT_CRITICAL(&rxMux);
    if (!have) break;

    const bool owns = heardFrom(conn);
    replyTo = conn;
    if (owns || flen < 3 || !transferFrame(work[0])) {
      // A read the board refused leaves the one already running where it was.
      const uint32_t readsBefore = bleImageReadsBegun();
      dispatchFrame(work, flen);
      if (bleImageReadsBegun() != readsBefore) readAskedOn(conn);
    } else if (work[0] == BLE_FRAME_IMG_BEGIN && flen >= 4) {
      // FAILED rather than TAKING: the phone reads TAKING as "send from here".
      BleImgAck ack{work[3], BLE_IMG_FAILED, BLE_IMG_ERR_BUSY, 0};
      notify(BLE_FRAME_IMG_ACK, &ack, sizeof(ack));
    } else if (work[0] == BLE_FRAME_OTA_BEGIN) {
      OtaStatePayload st{OTA_STATE_FAILED, OTA_ERR_BUSY, 0};
      notify(BLE_FRAME_OTA_END, &st, sizeof(st));
    }
    replyTo = BLE_HS_CONN_HANDLE_NONE;
  }
}

void bleLinkQuiet(bool off) {
  quiet = off;
  if (off) {
    NimBLEDevice::stopAdvertising();
    advertising = false;
  } else {
    // Through applyAdvertising: it puts the payloads on again and keeps what
    // start() said.
    applyAdvertising();
  }
}

void bleLinkRequestReAdvertise() {
  restartOwed = true;
}

bool bleLinkConnected() { return anyConnected; }

void bleLinkFillStatus(BleStatusPayload &out) {
  // ON AIR, which is what a phone in the room can act on. A stack that exists
  // is not a radio that is advertising.
  const bool onAir = bleConnected || (server && NimBLEDevice::getAdvertising()->isAdvertising());
  out.flags = (uint8_t)((onAir ? BLE_ST_UP : 0) |
                        (anyConnected ? BLE_ST_CONNECTED : 0) |
                        (haveIdentity ? BLE_ST_IDENTITY : 0));
  out.target = bleOtaTarget();
  out.owed = bleOtaOwed();
  portENTER_CRITICAL(&rxMux);
  const uint32_t drops = stageDrops;
  portEXIT_CRITICAL(&rxMux);
  out.dropped = bleOtaDropped() + drops;
  memset(out.advertised, 0, sizeof(out.advertised));
  char name[32];
  advertisedName(name, sizeof(name));
  strncpy(out.advertised, name, MACHINE_NAME_MAX);
}

void bleLinkReport() {
  char name[32];
  advertisedName(name, sizeof(name));
  portENTER_CRITICAL(&rxMux);
  const uint32_t drops = stageDrops;
  portEXIT_CRITICAL(&rxMux);
  Serial.printf("BLE: %s as '%s', identity %s, session target=%u owed=%u dropped=%lu\n",
                bleConnected ? "connected"
                             : NimBLEDevice::getAdvertising()->isAdvertising() ? "advertising"
                                                                               : "OFF AIR",
                name,
                haveIdentity ? "known" : "unanswered",
                bleOtaTarget(), bleOtaOwed(), (unsigned long)(bleOtaDropped() + drops));
  Serial.printf("     payloads written %lu ms ago, refused %lu times%s\n",
                (unsigned long)(millis() - payloadPushedAtMs), (unsigned long)payloadRefusals,
                quiet ? ", quiet for a bench run" : "");
  const uint8_t lanCount = lanLinkActiveCount();
  const uint8_t cloudCount = cloudLinkActiveCount();
  Serial.printf("LAN: %u client%s; Cloud: %s, %u client%s\n",
                lanCount, lanCount == 1 ? "" : "s",
                cloudLinkConnected() ? "online" : "offline",
                cloudCount, cloudCount == 1 ? "" : "s");
}
