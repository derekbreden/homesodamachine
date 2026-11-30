#pragma once

#include <stdint.h>

#include "proto_msg.h"

// Main-board home Wi-Fi credential store, faucet radio cache, and console views.
void wifiStoreBegin();
void wifiStoreService(bool mayWriteFlash);

void wifiStoreFillStatus(WifiStatusPayload &out);
bool wifiStoreRequestScan();
bool wifiStoreGetScanItem(uint8_t index, WifiScanItemPayload &out);
bool wifiStoreConnect(const WifiConnectPayload &req);
void wifiStoreForget(uint8_t mode);
bool wifiStoreFlushNow();
bool wifiStoreUserBusy();

void wifiStoreOnRadioStatus(const WifiStatusPayload &st);
void wifiStoreOnScanItem(const WifiScanItemPayload &item);

void wifiStorePrintStatus();
void wifiStoreConsoleScan();
