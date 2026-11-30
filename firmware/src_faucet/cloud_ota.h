#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lan_protocol.h"
#include "proto_msg.h"

// ════════════════════════════════════════════════════════════
//  Direct-to-Machine HTTPS OTA Updates
// ════════════════════════════════════════════════════════════
//
// Core 0 worker downloads the manifest and one firmware image at a time into
// PSRAM after pausing cloud_link (so only one TLS socket ever exists in
// internal DRAM), verifies exact byte length, SHA-256, and CRC32, and resumes
// cloud_link. Core 1 then flashes faucet locally via OtaReceiver or streams
// appliance / enclosure / art images out of PSRAM over J3.

void cloudOtaBegin();
void cloudOtaService();

bool cloudOtaActive();
bool cloudOtaUpdateAvailable();

void cloudOtaOnVersions(const VersionsPayload &v);
void cloudOtaOnTelemetry(const CloudTelemetryPayload &t);
void cloudOtaSetAutoUpdate(bool enabled);
void cloudOtaOnCmd(uint8_t action, uint8_t targetMask);
bool cloudOtaOnSrcNeed(uint32_t offset, uint16_t len);
bool cloudOtaOnSrcEnd(const OtaStatePayload &st);

void cloudOtaFillState(DirectOtaStatePayload &out);
void cloudOtaFillBleStatus(BleDirectOtaStatusPayload &out);
void cloudOtaFillInfo(DirectOtaInfoPayload &out);
