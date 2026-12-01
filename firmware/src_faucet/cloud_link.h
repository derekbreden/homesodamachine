#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lan_protocol.h"
#include "phone_trust.h"
#include "proto_msg.h"

// ════════════════════════════════════════════════════════════
//  Outbound Zero-Knowledge Cloud Relay Client (Core 0)
// ════════════════════════════════════════════════════════════
//
// Maintains a single outbound TLS WebSocket to homesodamachine.com/ws/relay
// while home Wi-Fi is up, multiplexing up to CLOUD_MAX_LINKS virtual HSML
// E2E-encrypted phone sessions, machine alert notifications, and UTC + local
// timezone clock sync for the main board's DS3231 RTC.
//
// Only ONE TLS socket may exist on the ESP32-S3 at any time (mbedTLS internal
// DRAM budget). cloud_ota calls cloudLinkPauseSync(true) before HTTPS requests
// and cloudLinkPauseSync(false) once the HTTP client is closed.

void cloudLinkStart(uint32_t ip);
void cloudLinkStopSync(uint32_t timeoutMs = 1500);
void cloudLinkPauseSync(bool pause, uint32_t timeoutMs = 1500);
void cloudLinkFlushTxSync(uint32_t timeoutMs = 250);
void cloudLinkUpdateIdentity(const uint8_t unit[3], uint8_t model, const char *displayName);
void cloudLinkNotifyProvisioned();
bool cloudLinkSend(uint16_t handle, uint32_t gen, const uint8_t *frame, uint16_t frameLen);

// Revocation, token rotation & factory reset controls (safe from Core 1).
void cloudLinkCloseAllPhones();
void cloudLinkClosePhone(const PhoneId &id);
void cloudLinkRequestRekey();
void cloudLinkRevokePhone(const uint8_t keyId[LAN_KEY_ID_LEN]);
bool cloudLinkRequestFactoryReset();
bool cloudLinkFactoryResetResult(bool &outDone, bool &outOk);

// Core-1 hooks driven from base_link, cloud_ota, and loop().
void cloudLinkOnTelemetry(const CloudTelemetryPayload &t);
void cloudLinkOnFlavorName(uint8_t ch, const char *name);
bool cloudLinkLocalTime(RtcSetPayload &out);
void cloudLinkService();

bool    cloudLinkConnected();
uint8_t cloudLinkActiveCount();
bool    cloudLinkRtcSynced();
