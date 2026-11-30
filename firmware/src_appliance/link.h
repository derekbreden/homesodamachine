#pragma once

#include <stdint.h>

#include "proto_msg.h"

// ════════════════════════════════════════════════════════════
//  J9 — the pair to the enclosure display
// ════════════════════════════════════════════════════════════
//
// A finger on the display's glass arrives here as a message. Every frame this
// file understands becomes a call in machine.h, and every answer it sends is
// something the machine announced.

// The most payload bytes one queued announcement carries. Everything the main
// board volunteers waits here for the enclosure's next turn, so a payload that
// outgrows this is silently truncated on the way out — hence the asserts at
// every site that queues one.
constexpr uint8_t LINK_ANNOUNCE_MAX = 96;

void linkBegin();

// Publish the shared idle state to the enclosure at its next turn.
void linkPublishIdle();
void linkService();       // call every loop
void linkReport();        // one console block: frames, bytes, echo, last rx

// Put a frame on the pair and read the echo back. /RE is tied to GND, so the
// echo returning through U7 to IO34 walks IO32 -> U7 -> the A/B pair and R6's
// termination -> U7 -> IO34 without the far end taking any part.
void linkPing();

// Volunteer an OTA frame to the enclosure. Queued like any announcement and
// flushed inside a turn, because the main board does not interrupt the pair.
void linkQueueOta(uint8_t type, const void *data, uint8_t len);

// Answer an OTA request from inside its own dispatch, spending that turn's one
// reply. Illegal anywhere else.
bool linkReplyOta(uint8_t type, const void *data, uint16_t len);

// Raise or drop the radio bench's access point on the enclosure display, which
// is the sink for it.
bool linkWifiAp(bool on);

// 1 raises it with the panel taken down, 3 leaves the panel running, 4 takes
// the panel down for a picture — same teardown as 1, and the banner someone
// who chose a photograph reads instead of the bench's.
// Which of those the radio actually survives is the question `wifi live`
// exists to answer.
bool linkWifiApMode(uint8_t mode);

// What pictures the enclosure is holding. Both boards' answers land in
// imagesReport(), which prints them only when a person asked.
void linkImagesQuery(uint8_t verbose);

// One store's account of itself, from either link. Defined in main.cpp, which
// is the only place that can hold the two of them against each other.
void imagesReport(const ImagesPayload &im);

// Take a picture back off the enclosure.
void linkImageErase(uint8_t slot);

// What the sink has counted. False if the display did not answer.
bool linkWifiApState(WifiApStatePayload &out);

// Make an externally-powered enclosure display present a fresh USB attach. An application
// that knows MSG_DISPLAY_USB_REATTACH briefly deep-sleeps its USB PHY.
bool linkDisplayUsbReattach();

// The camera's test screen on the enclosure display for this many seconds, 0
// to end it now. True when the display answered.
bool linkTestScreen(uint16_t seconds);

// A message from the faucet for the enclosure, announced on its next poll: a
// trust ask showing or closing, and what forgetting the trusted phones found.
void linkRelay(uint8_t type, const void *data, uint8_t len);

// Queue MSG_FACTORY_RESET for the enclosure display and report once it has left J9.
void linkQueueFactoryReset();
bool linkFactoryResetFlushed();

// Factory reset entry point (defined in main.cpp), triggerable from J9, J3, or console.
bool factoryResetRequest(const char *origin);
bool factoryResetActive();

// A customer page on the enclosure display, from the console — and, with act,
// that page's one commitment pressed, through the handlers a finger reaches.
// True when the display answered that it showed it.
bool linkUiShow(uint8_t rail, uint8_t channel, uint8_t act);

// The same page, asked for without waiting. The ask returns a mark, and the
// answer is whichever one the display gives after it.
uint32_t linkUiShowAsk(uint8_t rail, uint8_t channel, uint8_t act);
bool linkUiShowAnswered(uint32_t askedAt, bool &shown);

// What the enclosure is told, built for whichever link is asking: the main
// board's status, its compact cloud telemetry, its sound settings, and the
// fill's and the clean cycle's complete state.
void linkFillStatus(StatusPayload &s);
void linkFillCloudTelemetry(CloudTelemetryPayload &t);
void linkFillProtection(ProtectionPayload &p);
void linkFillSoundCfg(SoundCfgPayload &c);
void linkReadFillState(FillStatePayload &p);
void linkReadCleanState(CleanStatePayload &p);
