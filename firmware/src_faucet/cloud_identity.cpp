#include "cloud_identity.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>
#include <sodium.h>
#include <string.h>

#include "cloud_link.h"

namespace {

using cloud_auth_policy::kCloudProvisionPubKey;
using cloud_auth_policy::kEd25519PubLen;
using cloud_auth_policy::kEd25519SecLen;
using cloud_auth_policy::kEd25519SigLen;

Preferences  idPrefs;
bool         idPrefsOpen = false;
portMUX_TYPE idMux       = portMUX_INITIALIZER_UNLOCKED;

bool    snapKeyReady = false;
bool    snapHasCert  = false;
uint8_t snapSec[kEd25519SecLen]  = {};
uint8_t snapPub[kEd25519PubLen]  = {};
uint8_t snapCert[kEd25519SigLen] = {};

void secureZero(void *ptr, size_t len) {
  volatile uint8_t *p = static_cast<volatile uint8_t *>(ptr);
  while (len--) *p++ = 0;
}

bool bytesNonZero(const uint8_t *buf, size_t len) {
  uint8_t acc = 0;
  for (size_t i = 0; i < len; ++i) acc |= buf[i];
  return acc != 0;
}

bool verifyFactoryCert(const uint8_t pub[kEd25519PubLen],
                       const uint8_t cert[kEd25519SigLen]) {
  char msg[80] = {};
  const size_t msgLen = cloud_auth_policy::formatDeviceCertMessage(pub, msg);
  if (msgLen == 0) return false;
  return crypto_sign_ed25519_verify_detached(
             cert, reinterpret_cast<const uint8_t *>(msg), msgLen,
             kCloudProvisionPubKey) == 0;
}

}  // namespace

void cloudIdentityBegin() {
  if (sodium_init() < 0) return;

  idPrefsOpen = idPrefs.begin("cloud_id", false);

  uint8_t sec[kEd25519SecLen] = {};
  uint8_t pub[kEd25519PubLen] = {};
  uint8_t cert[kEd25519SigLen] = {};
  bool keyReady = false;
  bool hasCert = false;

  if (idPrefsOpen &&
      idPrefs.getBytesLength("sec") == sizeof(sec) &&
      idPrefs.getBytesLength("pub") == sizeof(pub) &&
      idPrefs.getBytes("sec", sec, sizeof(sec)) == sizeof(sec) &&
      idPrefs.getBytes("pub", pub, sizeof(pub)) == sizeof(pub) &&
      bytesNonZero(pub, sizeof(pub)) &&
      memcmp(sec + 32, pub, kEd25519PubLen) == 0) {
    keyReady = true;
  } else {
    uint8_t seed[crypto_sign_ed25519_SEEDBYTES] = {};
    esp_fill_random(seed, sizeof(seed));
    if (crypto_sign_ed25519_seed_keypair(pub, sec, seed) == 0) {
      keyReady = true;
      if (idPrefsOpen) {
        idPrefs.putBytes("sec", sec, sizeof(sec));
        idPrefs.putBytes("pub", pub, sizeof(pub));
        idPrefs.remove("cert");
      }
    }
    secureZero(seed, sizeof(seed));
  }

  if (keyReady && idPrefsOpen &&
      idPrefs.getBytesLength("cert") == sizeof(cert) &&
      idPrefs.getBytes("cert", cert, sizeof(cert)) == sizeof(cert) &&
      verifyFactoryCert(pub, cert)) {
    hasCert = true;
  }

  portENTER_CRITICAL(&idMux);
  snapKeyReady = keyReady;
  snapHasCert = hasCert;
  if (keyReady) {
    memcpy(snapSec, sec, sizeof(sec));
    memcpy(snapPub, pub, sizeof(pub));
  } else {
    memset(snapSec, 0, sizeof(snapSec));
    memset(snapPub, 0, sizeof(snapPub));
  }
  if (hasCert) {
    memcpy(snapCert, cert, sizeof(cert));
  } else {
    memset(snapCert, 0, sizeof(snapCert));
  }
  portEXIT_CRITICAL(&idMux);

  secureZero(sec, sizeof(sec));
  secureZero(cert, sizeof(cert));
}

bool cloudIdentityIsProvisioned() {
  bool ok = false;
  portENTER_CRITICAL(&idMux);
  ok = snapKeyReady && snapHasCert;
  portEXIT_CRITICAL(&idMux);
  return ok;
}

void cloudIdentityFillResp(CloudIdRespPayload &out, bool certRejected) {
  memset(&out, 0, sizeof(out));
  portENTER_CRITICAL(&idMux);
  if (snapKeyReady) {
    out.flags |= CLOUD_ID_F_KEY_READY;
    memcpy(out.devPub, snapPub, sizeof(out.devPub));
  }
  if (snapHasCert) {
    out.flags |= CLOUD_ID_F_CERT_VALID;
  }
  if (certRejected) {
    out.flags |= CLOUD_ID_F_CERT_REJECTED;
  }
  portEXIT_CRITICAL(&idMux);
}

bool cloudIdentitySetCert(const uint8_t cert[kEd25519SigLen]) {
  if (!cert) return false;

  uint8_t pub[kEd25519PubLen] = {};
  bool keyReady = false;
  portENTER_CRITICAL(&idMux);
  keyReady = snapKeyReady;
  if (keyReady) memcpy(pub, snapPub, sizeof(pub));
  portEXIT_CRITICAL(&idMux);

  if (!keyReady) return false;
  if (!verifyFactoryCert(pub, cert)) return false;

  if (idPrefsOpen) {
    if (idPrefs.putBytes("cert", cert, kEd25519SigLen) != kEd25519SigLen) {
      return false;
    }
  }

  portENTER_CRITICAL(&idMux);
  memcpy(snapCert, cert, sizeof(snapCert));
  snapHasCert = true;
  portEXIT_CRITICAL(&idMux);

  cloudLinkNotifyProvisioned();
  return true;
}

bool cloudIdentitySignMachineAuth(const char *nonceHex,
                                  const char *unitHexUpper,
                                  const char *tokenHexLower,
                                  const char *prevTokenHexLower,
                                  uint8_t outDevPub[kEd25519PubLen],
                                  uint8_t outCert[kEd25519SigLen],
                                  uint8_t outSig[kEd25519SigLen]) {
  if (!outDevPub || !outCert || !outSig) return false;

  uint8_t sec[kEd25519SecLen] = {};
  bool ready = false;
  portENTER_CRITICAL(&idMux);
  ready = snapKeyReady && snapHasCert;
  if (ready) {
    memcpy(sec, snapSec, sizeof(sec));
    memcpy(outDevPub, snapPub, kEd25519PubLen);
    memcpy(outCert, snapCert, kEd25519SigLen);
  }
  portEXIT_CRITICAL(&idMux);
  if (!ready) {
    secureZero(sec, sizeof(sec));
    return false;
  }

  char msg[256] = {};
  const size_t msgLen = cloud_auth_policy::formatMachineAuthMessage(
      nonceHex, unitHexUpper, tokenHexLower, prevTokenHexLower, msg);
  bool ok = false;
  if (msgLen > 0) {
    ok = crypto_sign_ed25519_detached(
             outSig, nullptr,
             reinterpret_cast<const uint8_t *>(msg), msgLen, sec) == 0;
  }
  secureZero(sec, sizeof(sec));
  secureZero(msg, sizeof(msg));
  return ok;
}
