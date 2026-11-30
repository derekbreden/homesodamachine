#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "phone_trust.h"

// ════════════════════════════════════════════════════════════
//  Authenticated Wi-Fi LAN phone transport (Core 0)
// ════════════════════════════════════════════════════════════
//
// Listens on LAN_TCP_PORT and advertises `_sodamachine._tcp` over mDNS while
// home Wi-Fi is up. Spawns its FreeRTOS task lazily on the first connection so
// unconfigured machines spend zero RAM or CPU.

void lanLinkStart(uint32_t ip);
void lanLinkStopSync(uint32_t timeoutMs = 1500);
void lanLinkUpdateIdentity(const uint8_t unit[3], uint8_t model, const char *displayName);
bool lanLinkSend(uint16_t handle, uint32_t gen, const uint8_t *frame, uint16_t frameLen);
void lanLinkCloseAll();
void lanLinkClosePhone(const PhoneId &id);
uint8_t lanLinkActiveCount();
