#pragma once

#include <stdint.h>

#include "proto_msg.h"   // the wire payloads a caller reads a result out of

struct FaucetLinkStatus {
    bool connected;
    bool synchronized;
    uint32_t framesRx;
    uint32_t framesTx;
    uint32_t heartbeatPublications;
    uint32_t duplicateRequests;
    uint32_t invalidRequests;
    uint32_t lastRxAgoMs;
    uint32_t primeStatePublications;
    uint32_t primeHeartbeatPublications;
};

void faucetLinkBegin();
void faucetLinkService();
bool faucetLinkConnected();
uint32_t faucetLinkConnectionGeneration();

// Publish the shared idle state to the faucet.
void faucetLinkPublishIdle();
// State that moved, for every phone on the faucet's radio: a MSG_RESP_* frame
// and its payload, volunteered inside MSG_BRIDGE_RESP with request id 0.
void faucetLinkPublish(uint8_t type, const void *data, uint16_t len);
bool faucetLinkTryPublish(uint8_t type, const void *data, uint16_t len);
// Put one OTA frame on J3. Full duplex, so this has none of J9's turn rule.
bool faucetLinkSendOta(uint8_t type, const void *data, uint16_t len);

// A message for the faucet from the enclosure or the console: a tap on a trust
// ask, forgetting every trusted phone, the console's trust report.
bool faucetLinkRelay(uint8_t type, const void *data, uint16_t len);

// What the display at the far end is doing with its radio.
void faucetLinkBleReport();

// Home Wi-Fi control over J3 to the faucet display's 2.4 GHz radio.
bool faucetLinkSendWifiStatusReq();
bool faucetLinkSendWifiScan();
bool faucetLinkSendWifiConnect(const WifiConnectPayload &req);
bool faucetLinkSendWifiForget(uint8_t mode);

// Cloud relay telemetry, direct-to-machine OTA bridging, and RTC sync status.
bool faucetLinkSendCloudTelemetry(const CloudTelemetryPayload &telemetry);
bool faucetLinkSendCloudIdQuery();
bool faucetLinkSendCloudCertSet(const uint8_t cert[64]);
bool faucetLinkSendDirectOtaCmd(uint8_t action, uint8_t targetMask = DIRECT_OTA_MASK_ALL);
bool faucetLinkReadDirectOtaState(DirectOtaStatePayload &out);
bool faucetLinkReadDirectOtaInfo(DirectOtaInfoPayload &out);
bool faucetLinkReadCloudStatus(CloudStatusPayload &out);
bool faucetLinkDirectOtaBusy();
uint32_t faucetLinkLastRtcSyncMs();
const char *faucetLinkDirectOtaPhaseName(uint8_t phase);
const char *faucetLinkDirectOtaErrName(uint8_t err);

// Factory reset coordination over J3 with the faucet display.
bool faucetLinkSendFactoryReset();
void faucetLinkClearFactoryResetAck();
bool faucetLinkTakeFactoryResetAck(FactoryResetAckPayload &out);

// Ask the faucet to join the enclosure's bench AP and push this many bytes to
// it. The answer arrives asynchronously and prints itself; this only says
// whether J3 took the request.
bool faucetLinkWifiPush(uint32_t bytes, bool quietBle);

// Push this many bytes at J3 as fast as TinyProto's window will take them,
// writing nothing to flash. The wire's own ceiling, for the radio to be
// measured against. Blocks for the length of the run.
bool faucetLinkBenchPush(uint32_t bytes);

// What pictures the faucet is holding. The answer prints itself when it lands.
bool faucetLinkImagesQuery(uint8_t verbose);

// Have the faucet make itself a picture, so the store and everything reading
// it can be exercised with no phone in the room.
bool faucetLinkImageSynth(uint8_t slot);

// Tell the faucet the enclosure's radio is standing and it may send.
bool faucetLinkImageRelayGo(uint8_t slot);

// A slot the faucet has asked to have carried to the enclosure, or 0xFF for
// none. Taking it clears it, so the loop runs one hop per request.
uint8_t faucetLinkTakeRelayRequest();

// A slot the phone removed, or 0xFF for none. Taking it clears it.
uint8_t faucetLinkTakeEraseRequest();

// The outcome of the last radio push, once. A relay waits on this rather than
// on a clock: the transfer takes a second or two and the fixed minute it used
// to wait was a minute of dark glass on the enclosure. False until one lands.
bool faucetLinkTakePushResult(WifiPushResultPayload &out);

// Drop any result still standing, so a wait cannot be satisfied by the last run.
void faucetLinkForgetPushResult();

// What a WIFI_BENCH_ERR_* means, in words.
const char *faucetLinkPushError(uint8_t err);

// Take a picture back off the faucet.
bool faucetLinkImageErase(uint8_t slot);

void faucetLinkReport();
void faucetLinkReadStatus(FaucetLinkStatus &status);
