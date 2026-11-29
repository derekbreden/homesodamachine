#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "proto_msg.h"

// Home 2.4 GHz Wi-Fi station manager running off a Core-0 worker task.
// Keeps the Wi-Fi radio powered off at boot until a scan or connect command
// arrives so BLE runs unshared on unconfigured machines, and yields the driver
// cleanly whenever wifi_bench transfers custom artwork over hsm-bench.

void wifiStaBegin();
void wifiStaService();

void wifiStaRequestScan();
void wifiStaConnect(const WifiConnectPayload &req);
void wifiStaForget();

// Suspend home Wi-Fi around a wifi_bench / custom-image transfer.
// Safe to call from Core 0 (wifi_bench pushLoop) or Core 1 (wifiBenchRelease).
void wifiStaSuspend(bool suspend);
bool wifiStaIsSuspendedReady();

void wifiStaFillStatus(WifiStatusPayload &out);
bool wifiStaGetScanItem(uint8_t index, WifiScanItemPayload &out);

// Immediate status push / reconnect notification for base_link on Core 1.
void wifiStaPushStatusNow();
void wifiStaOnLinkConnected();
