#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cloud_auth_policy.h"
#include "proto_msg.h"

// Persistent per-device Ed25519 identity and offline-CA provisioning certificate.
// Stored in its own NVS namespace ("cloud_id") so factory reset never erases
// hardware identity. Core 1 owns NVS and mirrors a RAM snapshot protected by a
// spinlock so Core 0 (cloud_link) can sign live challenges without touching NVS.

void cloudIdentityBegin();
bool cloudIdentityIsProvisioned();
void cloudIdentityFillResp(CloudIdRespPayload &out, bool certRejected = false);
bool cloudIdentitySetCert(const uint8_t cert[cloud_auth_policy::kEd25519SigLen]);

// Core-0 safe: signs the canonical challenge message and returns devPub/cert/sig.
bool cloudIdentitySignMachineAuth(
    const char *nonceHex,
    const char *unitHexUpper,
    const char *tokenHexLower,
    const char *prevTokenHexLower,
    uint8_t outDevPub[cloud_auth_policy::kEd25519PubLen],
    uint8_t outCert[cloud_auth_policy::kEd25519SigLen],
    uint8_t outSig[cloud_auth_policy::kEd25519SigLen]);
