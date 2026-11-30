#include "phone_trust.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <esp_random.h>
#include <string.h>

#include "base_link.h"
#include "ble_link.h"
#include "cloud_link.h"
#include "direct_ota_policy.h"
#include "lan_link.h"
#include "trust_policy.h"

namespace {

Preferences store;
bool        storeOpen = false;

// A trusted phone and the pairing it was trusted under.
struct Trusted {
  PhoneId  id;
  uint32_t pairing;   // pairingOf() when it was trusted
};

Trusted  trusted[TRUST_MAX];   // oldest first
uint8_t  trustedCount = 0;
uint32_t generation = 1;

// Per-bond LAN credentials live under "lankeys" in NVS, separate from "phones".
// Core 1 mutates `lanKeys` and mirrors it into `lanKeysSnap` for Core-0 handshakes.
lan_policy::LanKeyTable<TRUST_MAX> lanKeys;
lan_policy::LanKeyTable<TRUST_MAX> lanKeysSnap;
portMUX_TYPE lanKeysMux = portMUX_INITIALIZER_UNLOCKED;

// Optional per-phone display names live under "pnames" in NVS, separate from
// "phones" (12 B/row) and "lankeys" (52 B/row). Core-1 owned.
lan_policy::PhoneNameTable<TRUST_MAX> phoneNames;

// Per-machine cloud relay / push token lives under "cloudtok" (plus optional
// "prevtok" across offline rotations) in NVS. Core 1 mutates them and mirrors
// both into snapshots so Core 0 never touches NVS.
uint8_t      cloudTokenSnap[CLOUD_TOKEN_LEN]     = {};
bool         cloudTokenReady                     = false;
uint8_t      prevCloudTokenSnap[CLOUD_TOKEN_LEN] = {};
bool         hasPrevCloudToken                   = false;
uint32_t     cloudTokenSeq                       = 1;
portMUX_TYPE cloudTokenMux = portMUX_INITIALIZER_UNLOCKED;

// Pending single-phone cloud revocations live under "revkeys" in NVS until the
// relay replies `revoke_ok`. Core 1 mutates `pendingRevokes` and mirrors it into
// `pendingRevokesSnap` so Core 0 can flush them after reconnect/reboot.
uint8_t      pendingRevokes[TRUST_MAX][LAN_KEY_ID_LEN]     = {};
uint8_t      pendingRevokeCount                            = 0;
uint8_t      pendingRevokesSnap[TRUST_MAX][LAN_KEY_ID_LEN] = {};
uint8_t      pendingRevokeSnapCount                        = 0;
portMUX_TYPE pendingRevokesMux = portMUX_INITIALIZER_UNLOCKED;

bool tokenIsNonZero(const uint8_t tok[CLOUD_TOKEN_LEN]) {
  uint8_t acc = 0;
  for (size_t i = 0; i < CLOUD_TOKEN_LEN; ++i) acc |= tok[i];
  return acc != 0;
}

bool keyIdIsNonZero(const uint8_t keyId[LAN_KEY_ID_LEN]) {
  if (!keyId) return false;
  uint8_t acc = 0;
  for (size_t i = 0; i < LAN_KEY_ID_LEN; ++i) acc |= keyId[i];
  return acc != 0;
}

void publishCloudTokenSnapshots(const uint8_t tok[CLOUD_TOKEN_LEN], bool valid,
                                const uint8_t prev[CLOUD_TOKEN_LEN], bool hasPrev,
                                bool bumpSeq) {
  portENTER_CRITICAL(&cloudTokenMux);
  if (valid && tok) {
    memcpy(cloudTokenSnap, tok, CLOUD_TOKEN_LEN);
    cloudTokenReady = true;
  } else {
    memset(cloudTokenSnap, 0, CLOUD_TOKEN_LEN);
    cloudTokenReady = false;
  }
  if (hasPrev && prev) {
    memcpy(prevCloudTokenSnap, prev, CLOUD_TOKEN_LEN);
    hasPrevCloudToken = true;
  } else {
    memset(prevCloudTokenSnap, 0, CLOUD_TOKEN_LEN);
    hasPrevCloudToken = false;
  }
  if (bumpSeq) {
    ++cloudTokenSeq;
    if (cloudTokenSeq == 0) ++cloudTokenSeq;
  }
  portEXIT_CRITICAL(&cloudTokenMux);
}

void secureZero(void *ptr, size_t len) {
  volatile uint8_t *p = static_cast<volatile uint8_t *>(ptr);
  while (len--) *p++ = 0;
}

void publishLanKeysSnapshot() {
  portENTER_CRITICAL(&lanKeysMux);
  lanKeysSnap = lanKeys;
  portEXIT_CRITICAL(&lanKeysMux);
}

void saveLanKeys() {
  if (!storeOpen) return;
  if (lanKeys.count()) {
    store.putBytes("lankeys", lanKeys.data(), lanKeys.byteSize());
  } else {
    store.remove("lankeys");
  }
}

void savePhoneNames() {
  if (!storeOpen) return;
  if (phoneNames.count()) {
    store.putBytes("pnames", phoneNames.data(), phoneNames.byteSize());
  } else {
    store.remove("pnames");
  }
}

void publishPendingRevokesSnapshot() {
  portENTER_CRITICAL(&pendingRevokesMux);
  pendingRevokeSnapCount = pendingRevokeCount;
  if (pendingRevokeCount > 0) {
    memcpy(pendingRevokesSnap, pendingRevokes, pendingRevokeCount * LAN_KEY_ID_LEN);
  }
  portEXIT_CRITICAL(&pendingRevokesMux);
}

void savePendingRevokes() {
  if (!storeOpen) return;
  if (pendingRevokeCount > 0) {
    store.putBytes("revkeys", pendingRevokes, pendingRevokeCount * LAN_KEY_ID_LEN);
  } else {
    store.remove("revkeys");
  }
}

void addPendingRevoke(const uint8_t keyId[LAN_KEY_ID_LEN]) {
  if (!keyIdIsNonZero(keyId)) return;
  for (uint8_t i = 0; i < pendingRevokeCount; ++i) {
    if (memcmp(pendingRevokes[i], keyId, LAN_KEY_ID_LEN) == 0) return;
  }
  if (pendingRevokeCount >= TRUST_MAX) {
    memmove(pendingRevokes[0], pendingRevokes[1], (TRUST_MAX - 1) * LAN_KEY_ID_LEN);
    pendingRevokeCount = TRUST_MAX - 1;
  }
  memcpy(pendingRevokes[pendingRevokeCount++], keyId, LAN_KEY_ID_LEN);
  savePendingRevokes();
  publishPendingRevokesSnapshot();
}

void clearPendingRevokes() {
  pendingRevokeCount = 0;
  memset(pendingRevokes, 0, sizeof(pendingRevokes));
  savePendingRevokes();
  publishPendingRevokesSnapshot();
}

const lan_policy::LanKeyRecord *findLanKeyByAddr(const PhoneId &id) {
  const lan_policy::LanKeyRecord *rows = lanKeys.data();
  const uint8_t n = lanKeys.count();
  for (uint8_t i = 0; i < n; ++i) {
    if (rows[i].addrType == id.type && memcmp(rows[i].addr, id.addr, 6) == 0) {
      return &rows[i];
    }
  }
  return nullptr;
}

bool generateFreshCloudToken(uint8_t out[CLOUD_TOKEN_LEN], const uint8_t *avoid) {
  memset(out, 0, CLOUD_TOKEN_LEN);
  for (uint8_t tries = 0; tries < 8; ++tries) {
    esp_fill_random(out, CLOUD_TOKEN_LEN);
    if (!tokenIsNonZero(out)) continue;
    if (avoid && memcmp(out, avoid, CLOUD_TOKEN_LEN) == 0) continue;
    return true;
  }
  return tokenIsNonZero(out);
}

struct Ask {
  uint8_t  id;       // 0 while no ask is up
  uint16_t link;
  uint32_t gen;
  PhoneId  phone;
  uint8_t clientTag;
  uint8_t reason, channel, kind;
  uint32_t shownAtMs;
};
Ask     ask{};
uint8_t lastAskId = 0;
phone_trust_policy::RequestWindow requestWindow;
phone_trust_policy::RateLimit rateLimit;

uint64_t phoneKey(const PhoneId &id) {
  uint64_t key = id.type;
  for (uint8_t b : id.addr) key = (key << 8) | b;
  return key;
}

void showAsk() {
  TrustShowPayload show{ask.id, ask.reason, ask.channel, ask.kind};
  faucetTrustShow(show);
  baseLinkSendTrust(MSG_TRUST_SHOW, &show, sizeof(show));
  ask.shownAtMs = millis();
}

bool same(const PhoneId &a, const PhoneId &b) {
  return a.type == b.type && memcmp(a.addr, b.addr, sizeof(a.addr)) == 0;
}

void say(const char *what, const PhoneId &id) {
  char line[64];
  snprintf(line, sizeof(line), "trust: phone %02X%02X%02X%02X%02X%02X %s",
           id.addr[5], id.addr[4], id.addr[3], id.addr[2], id.addr[1], id.addr[0], what);
  baseLinkSay(line);
}

// The key of the phone's bond, digested. Each pairing makes a new key, so a
// phone that forgot the machine and paired again no longer matches.
uint32_t pairingOf(const PhoneId &id) {
  ble_store_key_sec key{};
  key.peer_addr.type = id.type;
  memcpy(key.peer_addr.val, id.addr, sizeof(id.addr));
  ble_store_value_sec bond;
  if (ble_store_read_peer_sec(&key, &bond) != 0 || !bond.ltk_present) return 0;
  uint32_t h = 2166136261u;   // FNV-1a
  for (uint8_t b : bond.ltk) h = (h ^ b) * 16777619u;
  return h;
}

void save() {
  if (!storeOpen) return;
  if (trustedCount) store.putBytes("phones", trusted, sizeof(Trusted) * trustedCount);
  else store.remove("phones");
}

void drop(uint8_t i) {
  memmove(trusted + i, trusted + i + 1, sizeof(Trusted) * (trustedCount - i - 1));
  --trustedCount;
}

void add(const PhoneId &id) {
  if (phoneTrustKnows(id)) return;
  if (trustedCount == TRUST_MAX) drop(0);   // the oldest goes first, as its bond does
  trusted[trustedCount++] = Trusted{id, pairingOf(id)};
  ++generation;
  save();
}

// Every ask ends here: both displays let go of it, and the phone, if it is
// still on, hears how.
void end(uint8_t outcome, bool tellPhone) {
  if (!ask.id) return;
  const Ask done = ask;
  ask = Ask{};
  requestWindow.close();
  const uint32_t now = millis();
  if (outcome == TRUST_OUTCOME_TRUSTED) rateLimit.approved(phoneKey(done.phone), now);
  else if (outcome == TRUST_OUTCOME_DECLINED) rateLimit.declined(phoneKey(done.phone), now);
  else rateLimit.unsuccessful(now);
  faucetTrustHide();
  TrustClosePayload close{done.id};
  baseLinkSendTrust(MSG_TRUST_CLOSE, &close, sizeof(close));
  if (tellPhone) bleLinkTrustEnded(done.link, done.gen, outcome);
  static const char *const kEnd[] = {"left", "trusted", "not trusted", "not answered",
                                     "busy", "not paired", "withdrawn"};
  say(outcome < sizeof(kEnd) / sizeof(kEnd[0]) ? kEnd[outcome] : "ended", done.phone);
}

}  // namespace

void phoneTrustBegin() {
  storeOpen = store.begin("trust");
  if (!storeOpen) {
    lanKeys.clear();
    phoneNames.clear();
    publishLanKeysSnapshot();
    publishCloudTokenSnapshots(nullptr, false, nullptr, false, false);
    return;
  }
  const size_t n = store.getBytesLength("phones");
  if (n && n % sizeof(Trusted) == 0 && n <= sizeof(trusted)) {
    store.getBytes("phones", trusted, n);
    trustedCount = (uint8_t)(n / sizeof(Trusted));
  }

  lanKeys.clear();
  const size_t ln = store.getBytesLength("lankeys");
  if (ln && ln % sizeof(lan_policy::LanKeyRecord) == 0 &&
      ln <= sizeof(lan_policy::LanKeyRecord) * TRUST_MAX) {
    lan_policy::LanKeyRecord buf[TRUST_MAX];
    if (store.getBytes("lankeys", buf, ln) == ln) {
      if (!lanKeys.load(buf, ln)) lanKeys.clear();
    }
    secureZero(buf, sizeof(buf));
  }
  if (NimBLEDevice::isInitialized()) {
    const bool pruned = lanKeys.pruneStale([](uint8_t addrType, const uint8_t addr[6]) -> uint32_t {
      PhoneId id{};
      id.type = addrType;
      memcpy(id.addr, addr, sizeof(id.addr));
      return pairingOf(id);
    });
    if (pruned) saveLanKeys();
  }
  publishLanKeysSnapshot();

  phoneNames.clear();
  const size_t pn = store.getBytesLength("pnames");
  if (pn && pn % sizeof(lan_policy::PhoneNameRecord) == 0 &&
      pn <= sizeof(lan_policy::PhoneNameRecord) * TRUST_MAX) {
    lan_policy::PhoneNameRecord buf[TRUST_MAX];
    if (store.getBytes("pnames", buf, pn) == pn) {
      if (!phoneNames.load(buf, pn)) phoneNames.clear();
    }
  }

  pendingRevokeCount = 0;
  memset(pendingRevokes, 0, sizeof(pendingRevokes));
  const size_t rn = store.getBytesLength("revkeys");
  if (rn && rn % LAN_KEY_ID_LEN == 0 && rn <= sizeof(pendingRevokes)) {
    if (store.getBytes("revkeys", pendingRevokes, rn) == rn) {
      pendingRevokeCount = static_cast<uint8_t>(rn / LAN_KEY_ID_LEN);
    }
  }
  publishPendingRevokesSnapshot();

  uint8_t tok[CLOUD_TOKEN_LEN] = {};
  bool haveTok = false;
  if (store.getBytesLength("cloudtok") == CLOUD_TOKEN_LEN &&
      store.getBytes("cloudtok", tok, CLOUD_TOKEN_LEN) == CLOUD_TOKEN_LEN &&
      tokenIsNonZero(tok)) {
    haveTok = true;
  }
  if (!haveTok) {
    if (generateFreshCloudToken(tok, nullptr) &&
        store.putBytes("cloudtok", tok, CLOUD_TOKEN_LEN) == CLOUD_TOKEN_LEN) {
      haveTok = true;
    }
  }

  uint8_t prevTok[CLOUD_TOKEN_LEN] = {};
  bool havePrev = false;
  if (haveTok &&
      store.getBytesLength("prevtok") == CLOUD_TOKEN_LEN &&
      store.getBytes("prevtok", prevTok, CLOUD_TOKEN_LEN) == CLOUD_TOKEN_LEN &&
      tokenIsNonZero(prevTok) &&
      memcmp(prevTok, tok, CLOUD_TOKEN_LEN) != 0) {
    havePrev = true;
  }

  publishCloudTokenSnapshots(tok, haveTok, prevTok, havePrev, false);
  secureZero(tok, sizeof(tok));
  secureZero(prevTok, sizeof(prevTok));
}

bool phoneTrustKnows(const PhoneId &id) {
  for (uint8_t i = 0; i < trustedCount; i++) {
    if (!same(trusted[i].id, id)) continue;
    if (trusted[i].pairing == pairingOf(id)) return true;
    drop(i);   // trusted under a pairing the phone has since let go of
    save();
    return false;
  }
  return false;
}

uint32_t phoneTrustGeneration() { return generation; }

bool phoneTrustAsk(uint16_t link, uint32_t gen, const PhoneId &id, const BleTrustAskPayload &req) {
  phoneTrustService();
  const uint32_t now = millis();
  if (ask.id) {
    if (ask.link != link || ask.gen != gen || ask.clientTag != req.clientTag) return false;
    // A heartbeat preserves the same question, touch targets and first-show
    // deadline. Replaying its state lets an unavailable display catch up.
    if (!requestWindow.renew(now)) return false;
    if (now - ask.shownAtMs >= 1000) showAsk();
    return true;
  }
  if (!rateLimit.check(phoneKey(id), now).allowed()) return false;
  lastAskId = (uint8_t)(lastAskId + 1);
  if (!lastAskId) lastAskId = 1;
  ask = Ask{lastAskId, link, gen, id, req.clientTag,
            req.reason, req.channel, req.kind, now};
  requestWindow.open(now, (req.flags & BLE_TRUST_ASK_LEASED) && req.clientTag != 0);
  rateLimit.admitted(phoneKey(id), now);
  say("asked", id);
  showAsk();
  return true;
}

bool phoneTrustAsking(uint16_t link, uint32_t gen) {
  return ask.id && ask.link == link && ask.gen == gen;
}

uint8_t phoneTrustClientTag(uint16_t link, uint32_t gen) {
  return phoneTrustAsking(link, gen) ? ask.clientTag : 0;
}

uint8_t phoneTrustRefusal(const PhoneId &id) {
  return rateLimit.check(phoneKey(id), millis()).refusal == phone_trust_policy::Refusal::declined
             ? TRUST_OUTCOME_DECLINED : TRUST_OUTCOME_BUSY;
}

uint16_t phoneTrustRetryAfter(uint16_t link, uint32_t gen, const PhoneId &id, uint8_t clientTag) {
  const uint32_t now = millis();
  if (phoneTrustAsking(link, gen) && ask.clientTag == clientTag) return 0;
  uint32_t wait = rateLimit.check(phoneKey(id), now).retryMs;
  if (ask.id) {
    const uint32_t owner = requestWindow.remaining(now) + phone_trust_policy::kQuietMs;
    if (owner > wait) wait = owner;
  }
  return phone_trust_policy::seconds(wait);
}

uint16_t phoneTrustRemaining(uint16_t link, uint32_t gen, uint8_t clientTag) {
  return phoneTrustAsking(link, gen) && ask.clientTag == clientTag
             ? phone_trust_policy::seconds(requestWindow.remaining(millis())) : 0;
}

bool phoneTrustWithdraw(uint16_t link, uint32_t gen, uint8_t clientTag) {
  if (!phoneTrustAsking(link, gen) || ask.clientTag != clientTag) return false;
  end(TRUST_OUTCOME_CANCELED, true);
  return true;
}

void phoneTrustAnswer(uint8_t askId, bool trust) {
  phoneTrustService();
  if (!ask.id || (askId && askId != ask.id)) return;
  if (trust) add(ask.phone);
  end(trust ? TRUST_OUTCOME_TRUSTED : TRUST_OUTCOME_DECLINED, true);
}

void phoneTrustService() {
  const uint32_t now = millis();
  rateLimit.service(now);
  if (!ask.id) return;
  if (requestWindow.expired(now)) end(TRUST_OUTCOME_TIMED_OUT, true);
  else if (!bleLinkUp(ask.link, ask.gen)) end(TRUST_OUTCOME_NONE, false);
  else if (now - ask.shownAtMs >= 5000) showAsk();
}

uint8_t phoneTrustCount() { return trustedCount; }

void phoneTrustDeleteBleBond(const PhoneId &id) {
  if (!NimBLEDevice::isInitialized()) return;
  const bool wasAdv = NimBLEDevice::getAdvertising()->isAdvertising();
  if (wasAdv) NimBLEDevice::stopAdvertising();
  ble_addr_t ba{};
  ba.type = id.type;
  memcpy(ba.val, id.addr, sizeof(ba.val));
  NimBLEDevice::deleteBond(NimBLEAddress(ba));
  if (wasAdv) bleLinkRequestReAdvertise();
}

void phoneTrustDeleteAllBleBonds() {
  if (!NimBLEDevice::isInitialized()) return;
  const bool wasAdv = NimBLEDevice::getAdvertising()->isAdvertising();
  if (wasAdv) NimBLEDevice::stopAdvertising();
  NimBLEDevice::deleteAllBonds();
  if (wasAdv) bleLinkRequestReAdvertise();
}

uint8_t phoneTrustForget(bool deferBleUnpair) {
  if (ask.id) end(TRUST_OUTCOME_CANCELED, false);
  const uint8_t n = trustedCount;
  trustedCount = 0;
  ++generation;
  save();

  lanKeys.clear();
  saveLanKeys();
  publishLanKeysSnapshot();

  phoneNames.clear();
  savePhoneNames();
  clearPendingRevokes();

  phoneTrustRotateCloudToken();

  lanLinkCloseAll();
  cloudLinkCloseAllPhones();
  cloudLinkRequestRekey();

  if (!deferBleUnpair) {
    phoneTrustDeleteAllBleBonds();
  }

  char line[64];
  snprintf(line, sizeof(line), "trust: forgot %u phone%s (bonds & keys cleared)",
           n, n == 1 ? "" : "s");
  baseLinkSay(line);
  return n;
}

bool phoneTrustRevokeOne(uint8_t index,
                         const uint8_t keyId[LAN_KEY_ID_LEN],
                         uint8_t outRevokedKeyId[LAN_KEY_ID_LEN],
                         bool &outHasKeyId,
                         PhoneId *outRevokedId,
                         bool deferBleUnpair) {
  if (outRevokedKeyId) memset(outRevokedKeyId, 0, LAN_KEY_ID_LEN);
  outHasKeyId = false;

  int foundIdx = -1;
  if (keyIdIsNonZero(keyId)) {
    const lan_policy::LanKeyRecord *lk = lanKeys.findByKeyId(keyId);
    if (!lk) return false;
    for (uint8_t i = 0; i < trustedCount; ++i) {
      if (trusted[i].id.type == lk->addrType &&
          memcmp(trusted[i].id.addr, lk->addr, sizeof(lk->addr)) == 0) {
        foundIdx = static_cast<int>(i);
        break;
      }
    }
    if (foundIdx < 0) return false;
  } else {
    if (index >= trustedCount) return false;
    foundIdx = static_cast<int>(index);
  }

  const PhoneId targetId = trusted[foundIdx].id;
  if (outRevokedId) *outRevokedId = targetId;

  uint8_t capturedKeyId[LAN_KEY_ID_LEN] = {};
  if (const lan_policy::LanKeyRecord *lk = findLanKeyByAddr(targetId)) {
    memcpy(capturedKeyId, lk->keyId, LAN_KEY_ID_LEN);
    outHasKeyId = true;
    if (outRevokedKeyId) memcpy(outRevokedKeyId, capturedKeyId, LAN_KEY_ID_LEN);
  }

  if (ask.id && same(ask.phone, targetId)) {
    end(TRUST_OUTCOME_CANCELED, false);
  }

  drop(static_cast<uint8_t>(foundIdx));
  ++generation;
  save();

  if (lanKeys.removeByAddr(targetId.type, targetId.addr)) {
    saveLanKeys();
    publishLanKeysSnapshot();
  }
  if (phoneNames.removeByAddr(targetId.type, targetId.addr)) {
    savePhoneNames();
  }

  lanLinkClosePhone(targetId);
  cloudLinkClosePhone(targetId);
  if (outHasKeyId) {
    addPendingRevoke(capturedKeyId);
    cloudLinkRevokePhone(capturedKeyId);
  }

  if (!deferBleUnpair) {
    phoneTrustDeleteBleBond(targetId);
  }

  say("revoked", targetId);
  return true;
}

void phoneTrustFactoryReset(bool cloudAcked) {
  if (ask.id) end(TRUST_OUTCOME_CANCELED, false);
  trustedCount = 0;
  ++generation;
  save();

  lanKeys.clear();
  saveLanKeys();
  publishLanKeysSnapshot();

  phoneNames.clear();
  savePhoneNames();
  clearPendingRevokes();

  if (cloudAcked) {
    if (storeOpen) store.remove("prevtok");
    uint8_t curTok[CLOUD_TOKEN_LEN] = {};
    uint8_t newTok[CLOUD_TOKEN_LEN] = {};
    portENTER_CRITICAL(&cloudTokenMux);
    if (cloudTokenReady) memcpy(curTok, cloudTokenSnap, CLOUD_TOKEN_LEN);
    portEXIT_CRITICAL(&cloudTokenMux);
    bool haveNew = generateFreshCloudToken(newTok, curTok) &&
                   (!storeOpen ||
                    store.putBytes("cloudtok", newTok, CLOUD_TOKEN_LEN) == CLOUD_TOKEN_LEN);
    publishCloudTokenSnapshots(newTok, haveNew, nullptr, false, true);
    secureZero(curTok, sizeof(curTok));
    secureZero(newTok, sizeof(newTok));
  } else {
    phoneTrustRotateCloudToken();
  }

  lanLinkCloseAll();
  cloudLinkCloseAllPhones();
  phoneTrustDeleteAllBleBonds();
}

bool phoneTrustSetName(const PhoneId &id, const char *name, size_t len) {
  if (!name || len == 0) return false;
  if (len > PHONE_NAME_MAX) len = PHONE_NAME_MAX;
  if (phoneNames.upsert(id.type, id.addr, name, len)) {
    savePhoneNames();
  }
  return true;
}

void phoneTrustFillList(uint8_t offset, TrustListRespPayload &out) {
  memset(&out, 0, sizeof(out));
  out.total = trustedCount;
  out.offset = offset;
  uint8_t n = 0;
  for (uint8_t i = offset; i < trustedCount && n < TRUST_LIST_PAGE_MAX; ++i) {
    TrustListEntry &e = out.entries[n++];
    e.index = i;
    e.flags = 0;
    if (const lan_policy::LanKeyRecord *lk = findLanKeyByAddr(trusted[i].id)) {
      e.flags |= TRUST_ENTRY_F_HAS_KEY;
      memcpy(e.keyId, lk->keyId, sizeof(e.keyId));
    }
    if (const lan_policy::PhoneNameRecord *pn =
            phoneNames.find(trusted[i].id.type, trusted[i].id.addr)) {
      if (pn->nameLen > 0) {
        const size_t safeLen = direct_ota_policy::sanitizeUtf8Name(
            reinterpret_cast<const uint8_t *>(pn->name), pn->nameLen,
            e.name, TRUST_NAME_MAX);
        (void)safeLen;
      }
    }
  }
  out.count = n;
}

uint8_t phoneTrustFillBleList(const PhoneId &requesterId,
                              BleTrustListEntryPayload *out,
                              uint8_t cap) {
  if (!out || cap == 0) return trustedCount;
  const uint8_t n = trustedCount < cap ? trustedCount : cap;
  for (uint8_t i = 0; i < n; ++i) {
    BleTrustListEntryPayload &e = out[i];
    memset(&e, 0, sizeof(e));
    e.index = i;
    e.total = trustedCount;
    if (same(trusted[i].id, requesterId)) {
      e.flags |= TRUST_LIST_F_CURRENT;
    }
    if (const lan_policy::LanKeyRecord *lk = findLanKeyByAddr(trusted[i].id)) {
      e.flags |= TRUST_LIST_F_HAS_KEY;
      memcpy(e.keyId, lk->keyId, LAN_KEY_ID_LEN);
    }
    if (const lan_policy::PhoneNameRecord *pn =
            phoneNames.find(trusted[i].id.type, trusted[i].id.addr)) {
      const uint8_t nlen = pn->nameLen <= PHONE_NAME_MAX ? pn->nameLen : PHONE_NAME_MAX;
      e.nameLen = nlen;
      if (nlen > 0) memcpy(e.name, pn->name, nlen);
    }
  }
  return trustedCount;
}

void phoneTrustReport() {
  char line[104];
  const uint8_t lk = lanKeys.count();
  snprintf(line, sizeof(line), "trust: %u trusted phone%s, %d bonded, %u lan key%s%s",
           trustedCount, trustedCount == 1 ? "" : "s",
           NimBLEDevice::getNumBonds(),
           lk, lk == 1 ? "" : "s",
           ask.id ? "; an ask is up" : "");
  baseLinkSay(line);
}

bool phoneTrustLanKeyForBond(const PhoneId &id,
                             uint8_t outKeyId[LAN_KEY_ID_LEN],
                             uint8_t outSecret[LAN_SECRET_LEN]) {
  const uint32_t p = pairingOf(id);
  if (p == 0) return false;
  if (const lan_policy::LanKeyRecord *existing = lanKeys.findByPhone(id.type, id.addr, p)) {
    memcpy(outKeyId, existing->keyId, LAN_KEY_ID_LEN);
    memcpy(outSecret, existing->secret, LAN_SECRET_LEN);
    return true;
  }

  uint8_t keyId[LAN_KEY_ID_LEN];
  uint8_t secret[LAN_SECRET_LEN];
  for (uint8_t tries = 0; tries < 8; ++tries) {
    esp_fill_random(keyId, sizeof(keyId));
    if (keyIdIsNonZero(keyId) && !lanKeys.findByKeyId(keyId)) break;
  }
  esp_fill_random(secret, sizeof(secret));

  if (!lanKeys.upsert(id.type, id.addr, p, keyId, secret)) {
    secureZero(secret, sizeof(secret));
    return false;
  }
  saveLanKeys();
  publishLanKeysSnapshot();
  memcpy(outKeyId, keyId, LAN_KEY_ID_LEN);
  memcpy(outSecret, secret, LAN_SECRET_LEN);
  secureZero(secret, sizeof(secret));
  return true;
}

void phoneTrustSyncBond(const PhoneId &id) {
  const uint32_t p = pairingOf(id);
  if (p != 0 && lanKeys.findByPhone(id.type, id.addr, p)) return;
  if (lanKeys.removeByAddr(id.type, id.addr)) {
    saveLanKeys();
    publishLanKeysSnapshot();
  }
}

bool phoneTrustLookupLanKey(const uint8_t keyId[LAN_KEY_ID_LEN],
                            PhoneId &outId,
                            uint8_t outSecret[LAN_SECRET_LEN]) {
  bool found = false;
  portENTER_CRITICAL(&lanKeysMux);
  if (const lan_policy::LanKeyRecord *r = lanKeysSnap.findByKeyId(keyId)) {
    outId.type = r->addrType;
    memcpy(outId.addr, r->addr, sizeof(outId.addr));
    memcpy(outSecret, r->secret, LAN_SECRET_LEN);
    found = true;
  }
  portEXIT_CRITICAL(&lanKeysMux);
  return found;
}

bool phoneTrustCloudToken(uint8_t out[CLOUD_TOKEN_LEN]) {
  if (!out) return false;
  bool ok = false;
  portENTER_CRITICAL(&cloudTokenMux);
  if (cloudTokenReady) {
    memcpy(out, cloudTokenSnap, CLOUD_TOKEN_LEN);
    ok = true;
  }
  portEXIT_CRITICAL(&cloudTokenMux);
  return ok;
}

bool phoneTrustCloudTokens(uint8_t outCur[CLOUD_TOKEN_LEN],
                           uint8_t outPrev[CLOUD_TOKEN_LEN],
                           bool &outHasPrev,
                           uint32_t &outSeq) {
  outHasPrev = false;
  outSeq = 0;
  if (!outCur) return false;
  bool ok = false;
  portENTER_CRITICAL(&cloudTokenMux);
  if (cloudTokenReady) {
    memcpy(outCur, cloudTokenSnap, CLOUD_TOKEN_LEN);
    if (hasPrevCloudToken && outPrev) {
      memcpy(outPrev, prevCloudTokenSnap, CLOUD_TOKEN_LEN);
      outHasPrev = true;
    }
    outSeq = cloudTokenSeq;
    ok = true;
  }
  portEXIT_CRITICAL(&cloudTokenMux);
  return ok;
}

bool phoneTrustRotateCloudToken() {
  uint8_t curTok[CLOUD_TOKEN_LEN] = {};
  uint8_t prevTok[CLOUD_TOKEN_LEN] = {};
  bool curReady = false;
  bool prevReady = false;

  portENTER_CRITICAL(&cloudTokenMux);
  curReady = cloudTokenReady;
  if (curReady) memcpy(curTok, cloudTokenSnap, CLOUD_TOKEN_LEN);
  prevReady = hasPrevCloudToken;
  if (prevReady) memcpy(prevTok, prevCloudTokenSnap, CLOUD_TOKEN_LEN);
  portEXIT_CRITICAL(&cloudTokenMux);

  uint8_t newTok[CLOUD_TOKEN_LEN] = {};
  if (!generateFreshCloudToken(newTok, curReady ? curTok : nullptr)) {
    secureZero(curTok, sizeof(curTok));
    secureZero(prevTok, sizeof(prevTok));
    secureZero(newTok, sizeof(newTok));
    return false;
  }

  // Preserve the server-known token in "prevtok" across repeated offline rotations.
  if (!prevReady && curReady && tokenIsNonZero(curTok)) {
    memcpy(prevTok, curTok, CLOUD_TOKEN_LEN);
    prevReady = true;
    if (storeOpen) {
      store.putBytes("prevtok", prevTok, CLOUD_TOKEN_LEN);
    }
  }

  bool ok = true;
  if (storeOpen) {
    ok = (store.putBytes("cloudtok", newTok, CLOUD_TOKEN_LEN) == CLOUD_TOKEN_LEN);
  }
  if (ok) {
    publishCloudTokenSnapshots(newTok, true, prevTok, prevReady, true);
  }

  secureZero(curTok, sizeof(curTok));
  secureZero(prevTok, sizeof(prevTok));
  secureZero(newTok, sizeof(newTok));
  return ok;
}

void phoneTrustClearPrevCloudToken() {
  if (storeOpen) store.remove("prevtok");
  portENTER_CRITICAL(&cloudTokenMux);
  memset(prevCloudTokenSnap, 0, CLOUD_TOKEN_LEN);
  hasPrevCloudToken = false;
  portEXIT_CRITICAL(&cloudTokenMux);
}

void phoneTrustClearPrevCloudTokenIfSeq(uint32_t seq) {
  bool shouldClear = false;
  portENTER_CRITICAL(&cloudTokenMux);
  shouldClear = hasPrevCloudToken && (cloudTokenSeq == seq);
  portEXIT_CRITICAL(&cloudTokenMux);
  if (shouldClear) {
    phoneTrustClearPrevCloudToken();
  }
}

uint8_t phoneTrustPendingRevokes(uint8_t out[][LAN_KEY_ID_LEN], uint8_t cap) {
  if (!out || cap == 0) return 0;
  uint8_t n = 0;
  portENTER_CRITICAL(&pendingRevokesMux);
  n = pendingRevokeSnapCount < cap ? pendingRevokeSnapCount : cap;
  if (n > 0) memcpy(out, pendingRevokesSnap, n * LAN_KEY_ID_LEN);
  portEXIT_CRITICAL(&pendingRevokesMux);
  return n;
}

void phoneTrustAckRevoke(const uint8_t keyId[LAN_KEY_ID_LEN]) {
  if (!keyIdIsNonZero(keyId)) return;
  bool changed = false;
  for (uint8_t i = 0; i < pendingRevokeCount; ) {
    if (memcmp(pendingRevokes[i], keyId, LAN_KEY_ID_LEN) == 0) {
      const uint8_t tail = static_cast<uint8_t>(pendingRevokeCount - 1 - i);
      if (tail > 0) {
        memmove(pendingRevokes[i], pendingRevokes[i + 1], tail * LAN_KEY_ID_LEN);
      }
      --pendingRevokeCount;
      memset(pendingRevokes[pendingRevokeCount], 0, LAN_KEY_ID_LEN);
      changed = true;
    } else {
      ++i;
    }
  }
  if (changed) {
    savePendingRevokes();
    publishPendingRevokesSnapshot();
  }
}
