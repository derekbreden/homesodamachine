#pragma once

#include <stdint.h>
#include <string.h>

// ════════════════════════════════════════════════════════════
//  Message type constants for inter-MCU protocol over TinyProto
// ════════════════════════════════════════════════════════════
//
// Each message is sent as a frame with the message type in payload[0] and
// application data in payload[1..N]. J9 carries them as bare HDLC between the
// main board and the enclosure display; J3 carries them inside TinyProto Fd
// between the main board and the faucet display.

// Commands a display puts to the main board
// 0x01..0x09 reserved
constexpr uint8_t MSG_PUMP_RUN         = 0x0A;  // PumpRunPayload: run one pump now
constexpr uint8_t MSG_PRIME_START      = 0x0B;  // ChannelPayload: begin priming, finger down
constexpr uint8_t MSG_PRIME_TICK       = 0x0C;  // ChannelPayload: still held (every PRIME_TICK_MS)
constexpr uint8_t MSG_PRIME_STOP       = 0x0D;  // ChannelPayload: finger up
constexpr uint8_t MSG_STATUS_REQ       = 0x0E;  // no payload: answer with StatusPayload
constexpr uint8_t MSG_CLEAN_START      = 0x0F;  // ChannelPayload: run the clean cycle

// What the main board answers with
// 0x10..0x15 reserved
constexpr uint8_t MSG_RESP_PUMP_DONE   = 0x16;  // ResponsePayload: the channel that ran
constexpr uint8_t MSG_RESP_PRIME       = 0x17;  // PrimeStatePayload: every prime state change
constexpr uint8_t MSG_RESP_STATUS      = 0x18;  // StatusPayload

// Error responses. 0xE1..0xE9 is the whole range and a receiver tests against
// it; the gaps inside are reserved.
constexpr uint8_t MSG_ERR_SLOT_INVALID   = 0xE1;
// 0xE2 reserved
constexpr uint8_t MSG_ERR_BUSY           = 0xE3;
// 0xE4..0xE8 reserved
constexpr uint8_t MSG_ERR_UNSUPPORTED    = 0xE9;  // this main board has no such subsystem

// ── Sound (0x20..) ────────────────────────────────────────────────────────
// The buzzer is U8 on the main board. Neither display carries a sounder of
// its own, so every click a finger makes on glass crosses this pair.
constexpr uint8_t MSG_SOUND_PLAY     = 0x20;  // SoundPlayPayload: make this sound now
constexpr uint8_t MSG_SOUND_CFG_GET  = 0x21;  // no payload: answer with SoundCfgPayload
constexpr uint8_t MSG_SOUND_CFG_SET  = 0x22;  // SoundCfgPayload: write volume / quiet hours
constexpr uint8_t MSG_RESP_SOUND_CFG = 0x23;  // SoundCfgPayload, after a GET or a SET

// Display development control (0x24..)
//
// The enclosure display can remain powered from J9 while its USB cable is reconnected. A
// normal ESP.restart() does not guarantee that the host sees a detach, but a brief
// deep-sleep does: the S3 powers down its USB Serial/JTAG PHY and drops the D+ pull-up,
// then timer-wakes into the application. This is sent only by an explicit controller
// console command; no production boot path sends it.
constexpr uint8_t MSG_DISPLAY_USB_REATTACH      = 0x24;  // no payload: detach USB PHY, then timer-wake
constexpr uint8_t MSG_RESP_DISPLAY_USB_REATTACH = 0x25;  // ResponsePayload: accepted

// Main-board-owned flavor selection (0x26..)
//
// A display sends an absolute selection, never a toggle. An application retry
// can therefore be handled idempotently instead of turning one tap into two
// flips. SYNC carries the faucet's saved choice as a migration candidate: a
// main board with no saved selection adopts it; an established main board
// answers with its own authoritative value.
constexpr uint8_t MSG_FLAVOR_SYNC        = 0x26;  // FlavorRequestPayload: boot/reconnect candidate
constexpr uint8_t MSG_FLAVOR_SELECT      = 0x27;  // FlavorRequestPayload: a new absolute selection
constexpr uint8_t MSG_RESP_FLAVOR_STATE  = 0x28;  // FlavorStatePayload: main board's resulting truth
constexpr uint8_t MSG_FLAVOR_QUERY       = 0x29;  // enclosure poll: request main board truth

// Main-board-owned prime-ready session (0x2A..0x2F). 0x0B..0x0D above is the
// one-byte hold the bench console drives; session holds carry tokens and take
// distinct ids so the two payload shapes can never be read for each other.
constexpr uint8_t MSG_PRIME_SESSION_SET        = 0x2A;  // PrimeSessionRequestPayload
constexpr uint8_t MSG_PRIME_SESSION_QUERY      = 0x2B;  // PrimeSessionQueryPayload
constexpr uint8_t MSG_RESP_PRIME_SESSION       = 0x2C;  // PrimeSessionStatePayload
constexpr uint8_t MSG_PRIME_SESSION_HOLD_START = 0x2D;  // PrimeHoldPayload: finger down
constexpr uint8_t MSG_PRIME_SESSION_HOLD_TICK  = 0x2E;  // PrimeHoldPayload: still held
constexpr uint8_t MSG_PRIME_SESSION_HOLD_STOP  = 0x2F;  // PrimeHoldPayload: lift/lost press

// Funnel fill (0x30). Concentrate is poured into the funnel on the enclosure's
// top face; this draws it down the channel's own path into the chilled
// reservoir. Sequenced by the main board, like the clean cycle.
constexpr uint8_t MSG_FILL_START       = 0x30;  // ChannelPayload: draw funnel → reservoir

// ── Which logo a channel wears ────────────────────────────────────────────
// The logo is a channel's identity on every glass: it fills the faucet display,
// and the enclosure wears it on a Choose card, a detail page and a picker tile.
// The main board owns the assignment and persists it beside the selection, so a
// channel that changes contents changes face everywhere rather than on the
// surface that happened to set it.
constexpr uint8_t MSG_FLAVOR_ART_SET   = 0x31;  // FlavorArtPayload: both channels
constexpr uint8_t MSG_FLAVOR_ART_QUERY = 0x32;  // no payload: answer with the pair
constexpr uint8_t MSG_RESP_FLAVOR_ART  = 0x33;  // FlavorArtPayload: resulting truth

// ── Idle, owned by the main board (0x34..) ───────────────────────────────
// Two glasses, one appliance, one clock. A finger on either is activity for
// both, so the pair sleeps and wakes together instead of each keeping its own
// idea of whether anyone is here. A display reports a touch that put no other
// frame on its link — a press that already sent a command is a touch the main
// board can see — and renders whatever state comes back. Nothing sleeps on a
// display's own timer: a pair left lit is a link that stopped talking, and is
// meant to be visible as such.
constexpr uint8_t MSG_TOUCH          = 0x34;  // no payload: a finger landed on this glass
constexpr uint8_t MSG_IDLE_QUERY     = 0x35;  // no payload: answer with the current state
constexpr uint8_t MSG_RESP_IDLE      = 0x36;  // IdlePayload: awake or asleep, and for how long

// ── Firmware over the link (0x37..) ──────────────────────────────────────
// A board takes its new image over the wire it already talks on, so a machine
// in a kitchen is updated from the phone rather than from a cable. The
// receiver pulls: it asks for the offset it is ready to write, and whoever
// holds the image answers with those bytes. That inverts cleanly onto J9,
// where the main board only ever speaks inside the turn after one arrives,
// and costs J3 nothing it cannot afford.
//
// The image lands in the OTA slot that is not running. Nothing is committed
// until the whole of it is written and its CRC32 matches what BEGIN promised;
// a receiver that never gets there keeps running what it booted.
constexpr uint8_t MSG_OTA_BEGIN = 0x37;  // OtaBeginPayload: size, crc32, chunk
constexpr uint8_t MSG_OTA_REQ   = 0x38;  // OtaReqPayload: receiver wants this offset
constexpr uint8_t MSG_OTA_DATA  = 0x39;  // OtaDataPayload: offset, then the bytes
constexpr uint8_t MSG_OTA_ABORT = 0x3A;  // no payload: drop the session
constexpr uint8_t MSG_RESP_OTA  = 0x3B;  // OtaStatePayload: where the receiver is

// ── The board holding the image, when it is not the relay (0x3C..) ───────
// The relay stores nothing. Where the image arrives from a phone rather than a
// cable, the board with the radio is upstream of the relay and the same pull
// runs one link further: the receiver asks the relay, the relay asks the
// source, the source asks the phone. One chunk is in flight anywhere on the
// path.
constexpr uint8_t MSG_OTA_SRC_BEGIN = 0x3C;  // OtaSrcBeginPayload: which target, and the image
constexpr uint8_t MSG_OTA_SRC_NEED  = 0x3D;  // OtaSrcNeedPayload: offset and how much
constexpr uint8_t MSG_OTA_SRC_DATA  = 0x3E;  // offset, then the bytes
constexpr uint8_t MSG_OTA_SRC_END   = 0x3F;  // OtaStatePayload: how the session finished

// ── What a machine is, asked of the board that knows (0x40..) ────────────
// The main board is the only one that knows which machine it is in. A display
// asks at boot and carries the answer into whatever it advertises. A phone
// names it through MSG_IDENTITY_SET (0x66), answered the same way.
constexpr uint8_t MSG_IDENTITY_QUERY = 0x40;  // no payload
constexpr uint8_t MSG_RESP_IDENTITY  = 0x41;  // IdentityPayload

// The radio is on a display, so the main board's console cannot see it
// directly. This is how it asks.
constexpr uint8_t MSG_BLE_STATUS_REQ  = 0x42;  // no payload
constexpr uint8_t MSG_RESP_BLE_STATUS = 0x43;  // BleStatusPayload

// ── What each board is running (0x44..) ──────────────────────────────────
// A phone asking whether a machine is current is asking about every board on
// it, not the one it happens to be talking to. The main board reaches them
// all, so it is where the answer is assembled: it knows its own and asks each
// display for theirs.
constexpr uint8_t MSG_VERSION_QUERY   = 0x44;  // no payload: a display's own
constexpr uint8_t MSG_RESP_VERSION    = 0x45;  // VersionPayload
constexpr uint8_t MSG_VERSIONS_QUERY  = 0x46;  // no payload: the whole machine
constexpr uint8_t MSG_RESP_VERSIONS   = 0x47;  // VersionsPayload

// ── The radio bench (0x48..) ─────────────────────────────────────────────
// Both displays carry a WiFi radio that no product path uses. These four
// frames stand a link up directly between them, push bytes across it, and
// report what it carried — so the wired links have a number to be compared
// against. The main board drives it from its console and is not on the path.
constexpr uint8_t MSG_WIFI_BENCH_AP   = 0x48;  // WifiApPayload: raise or drop the SoftAP
constexpr uint8_t MSG_RESP_WIFI_AP    = 0x49;  // WifiApStatePayload
constexpr uint8_t MSG_WIFI_BENCH_PUSH = 0x4A;  // WifiPushPayload: join it and send this much
constexpr uint8_t MSG_RESP_WIFI_PUSH  = 0x4B;  // WifiPushResultPayload

// The same question asked of the wire instead of the radio. The OTA path pulls
// one chunk at a time and pays a round trip per kilobyte, so what it measures
// is that discipline, not J3. These three frames push into TinyProto's window
// as fast as it will take them and write nothing to flash, which is the wire's
// own ceiling and the number the radio has to beat.
constexpr uint8_t MSG_BENCH_BEGIN     = 0x4C;  // BenchBeginPayload: this many bytes follow
constexpr uint8_t MSG_BENCH_DATA      = 0x4D;  // raw bytes, counted and dropped
constexpr uint8_t MSG_RESP_BENCH      = 0x4E;  // BenchResultPayload

// ── What pictures a display is holding (0x4F..) ──────────────────────────
// Neither display has a console inside the appliance, and both hold a store
// the user can fill and empty from a phone. This is how the main board's
// console — and through it the factory and a service visit — sees what is
// actually on each board.
constexpr uint8_t MSG_IMAGES_QUERY    = 0x4F;  // no payload
constexpr uint8_t MSG_RESP_IMAGES     = 0x50;  // ImagesPayload

// A picture the machine makes for itself, so the store, the picker and the
// hop to the enclosure can be exercised with no phone in the room. It goes in
// through the same write path a real one does — erase, chunks, crc, header
// last — so what it proves is the path and not a shortcut around it.
constexpr uint8_t MSG_IMAGE_SYNTH     = 0x51;  // ImageSlotPayload

// Carrying one picture the last hop, to the display that cannot receive it
// itself. The faucet holds every rendition and has the radio; the enclosure
// has neither a phone nor a store it can fill on its own. The main board is
// not on the path — it only stands the enclosure's radio up, says go, and
// takes it down again, because it is the only board that can reach both.
constexpr uint8_t MSG_IMAGE_RELAY_REQ = 0x52;  // faucet -> main: ImageSlotPayload
constexpr uint8_t MSG_IMAGE_RELAY_GO  = 0x53;  // main -> faucet: ImageSlotPayload
constexpr uint8_t MSG_IMAGE_ERASE     = 0x54;  // main -> either: ImageSlotPayload

// ── The camera's test screen (0x55..) ────────────────────────────────────
// A bench camera reads the enclosure display, and reads it best when the
// panel shows a known picture: a frame on its outermost pixels and four
// fiducials at known pixel coordinates, so a photograph can be mapped back
// onto the panel's own grid. The main board's console asks for it; the
// enclosure shows it over whatever is up, for the seconds asked, then puts
// the page back. Nothing in a product path sends it.
constexpr uint8_t MSG_TEST_SCREEN      = 0x55;  // TestScreenPayload: seconds to hold it; 0 ends it
constexpr uint8_t MSG_RESP_TEST_SCREEN = 0x56;  // ResponsePayload: 1 showing, 0 not

// ── The funnel fill, as the main board runs it (0x57..) ──────────────────
// Concentrate is poured into the funnel on the enclosure's top face, and
// MSG_FILL_START (0x30) asks the main board to draw it down the channel's own
// path into the chilled reservoir. The main board answers that request, and
// every change after it, with its complete fill state; a query gets the same
// answer, which is how a display that missed a turn — or that booted into a
// fill the console started — catches up. STOP ends a run early and is
// answered the same way.
constexpr uint8_t MSG_FILL_QUERY = 0x57;  // no payload: answer with FillStatePayload
constexpr uint8_t MSG_RESP_FILL  = 0x58;  // FillStatePayload: to START, QUERY and STOP, and on every change
constexpr uint8_t MSG_FILL_STOP  = 0x59;  // no payload: end the run now

// ── A customer page, asked for by the main board (0x5A..) ────────────────
// The enclosure display has no console inside the appliance, and the bench
// camera reads its panel. This puts a customer page up — and, when asked,
// presses that page's one commitment — through the same handlers a finger
// reaches, so what the camera photographs is the real path. The console sends
// it, and so does a phone's Prime (MSG_PRIME_OPEN), which only ever opens the
// page and presses nothing.
constexpr uint8_t MSG_UI_SHOW      = 0x5A;  // UiShowPayload
constexpr uint8_t MSG_RESP_UI_SHOW = 0x5B;  // ResponsePayload: 1 shown, 0 not

// ── The clean cycle, as the main board runs it (0x5C..) ──────────────────
// MSG_CLEAN_START (0x0F) asks the main board to draw the funnel through the
// channel and out through the faucet, then put tap water through the channel
// the way concentrate goes: rounds of a pumped tap-water fill
// into the reservoir, then a pumped flush out through the faucet.
// The main board answers that request, every step it moves to, and every
// ending with its complete clean state; a query gets the same answer, and
// STOP ends a cycle early and is answered the same way.
constexpr uint8_t MSG_CLEAN_QUERY = 0x5C;  // no payload: answer with CleanStatePayload
constexpr uint8_t MSG_RESP_CLEAN  = 0x5D;  // CleanStatePayload: to START, QUERY and STOP, and on every change
constexpr uint8_t MSG_CLEAN_STOP  = 0x5E;  // no payload: end the cycle now

// ── The air cycles (0x5F..) ──────────────────────────────────────────────
// Air in at the funnel, carried along the flavor path by a pump. Dry, the
// bench and factory command that dries the flavor lines, sweeps both channels
// in then through to the faucet and draws on no reservoir; Purge airs one
// channel's reservoir and draws it out the faucet. The main board answers
// START, every step and every ending with its complete air state; QUERY gets
// the same, and STOP ends the cycle.
constexpr uint8_t MSG_AIR_START  = 0x5F;  // AirRequestPayload
constexpr uint8_t MSG_AIR_QUERY  = 0x60;  // no payload: answer with AirStatePayload
constexpr uint8_t MSG_RESP_AIR   = 0x61;  // AirStatePayload
constexpr uint8_t MSG_AIR_STOP   = 0x62;  // no payload: end the cycle now

// ── What a channel pours at (0x63..) ─────────────────────────────────────
// The ratio of carbonated water to concentrate, one per channel, owned and
// persisted by the main board beside the selection and the artwork, and read
// by the dispense. A SET states both channels and SET_ONE (0x69) one; the
// answer is what the main board now holds, and StatusPayload carries the pair
// on every poll.
constexpr uint8_t MSG_RATIO_SET   = 0x63;  // RatioPayload: both channels
constexpr uint8_t MSG_RATIO_QUERY = 0x64;  // no payload: answer with the pair
constexpr uint8_t MSG_RESP_RATIO  = 0x65;  // RatioPayload: resulting truth

// ── Naming a machine, from the phone (0x66) ──────────────────────────────
// The name is the main board's, in its NVS, and a phone reaches it through
// the display holding the radio: BLE text `IDENTITY <name>` becomes this
// frame on that display's link. The main board stores what arrives and
// answers as it answers MSG_IDENTITY_QUERY (0x40) — with MSG_RESP_IDENTITY —
// so the display re-advertises and tells the phone what the machine is now
// called.
constexpr uint8_t MSG_IDENTITY_SET = 0x66;  // IdentityNamePayload; empty clears the stored name

// ── The phone, through the faucet (0x67..) ───────────────────────────────
// A phone reaches the main board through the radio on the faucet display. The
// faucet puts what the phone asks for on J3 inside MSG_BRIDGE_REQ, and the main
// board answers inside MSG_BRIDGE_RESP with the same request id — the answer
// the same request gets on J9, as the same MSG_RESP_* frame. What a phone may
// ask is the main board's list (faucet_link.cpp): status, the selection, a
// channel's ratio, the fill and the clean cycle, sound, Prime's session, and
// the machine's record. Anything else is answered BRIDGE_ERR_REFUSED.
//
// An id of zero is the main board volunteering state that moved — a fill or a
// clean cycle stepping or ending, whoever started it — and the faucet passes
// it to every phone on the air.
constexpr uint8_t MSG_BRIDGE_REQ  = 0x67;  // BridgeHeader, then the request's own payload
constexpr uint8_t MSG_BRIDGE_RESP = 0x68;  // BridgeHeader, then the answer's own payload

// One flavor's ratio, from either glass's step or a phone; the main board keeps
// the other channel at what it holds.
constexpr uint8_t MSG_RATIO_SET_ONE = 0x69;  // RatioOnePayload: answered with MSG_RESP_RATIO

// A phone's Prime opens that flavor's Prime page on the enclosure, which leases
// the session; a finger on either display's pad runs the pump. Answered once
// the enclosure says whether the page went up.
constexpr uint8_t MSG_PRIME_OPEN      = 0x6A;  // ChannelPayload
constexpr uint8_t MSG_RESP_PRIME_OPEN = 0x6B;  // PrimeOpenPayload

// ── Trusted phones ────────────────────────────────────────────────────────
// Any phone reads the machine. Changing it takes a phone the faucet trusts,
// and a phone is trusted by a tap on either display. The faucet keeps the
// trusted phones and runs the ask; the main board carries the ask out to the
// enclosure and its answer back, and keeps none of it.
constexpr uint8_t MSG_TRUST_SHOW        = 0x6C;  // TrustShowPayload: faucet → main board → enclosure
constexpr uint8_t MSG_TRUST_CLOSE       = 0x6D;  // TrustClosePayload: faucet → main board → enclosure
constexpr uint8_t MSG_TRUST_ANSWER      = 0x6E;  // TrustAnswerPayload: enclosure → main board → faucet
constexpr uint8_t MSG_TRUST_FORGET      = 0x6F;  // no payload: enclosure or console → faucet
constexpr uint8_t MSG_RESP_TRUST_FORGET = 0x70;  // TrustForgotPayload: faucet → main board → enclosure
constexpr uint8_t MSG_TRUST_REPORT      = 0x71;  // no payload: console → faucet, answered on the console

// Main-board setting authority. Revisions are opaque little-endian uint64s;
// equality is the only operation a client performs on them. A boot epoch is
// durably advanced before writes are enabled, and every accepted write advances
// its field's counter, including a write of the value already held.
constexpr uint8_t MSG_SETTING_GET    = 0x72;  // [kind,channel]
constexpr uint8_t MSG_SETTING_SET_IF = 0x73;  // [kind,channel,expected:u64LE,length,value...]
constexpr uint8_t MSG_SETTING_STATE  = 0x74;  // [kind,channel,result,revision:u64LE,length,value...]
// A physical display changes only the channel its finger is editing. This is
// a standalone J9/J3 intent, not a permitted legacy phone-bridge command.
constexpr uint8_t MSG_FLAVOR_ART_SET_ONE = 0x75;  // FlavorArtOnePayload; answers with the authoritative pair
constexpr uint8_t SETTING_RATIO     = 0;
constexpr uint8_t SETTING_SOUND     = 1;
constexpr uint8_t SETTING_NAME      = 2;
constexpr uint8_t SETTING_SELECTION = 3;
constexpr uint8_t SETTING_ART       = 4;
constexpr uint8_t SETTING_TEMPERATURE_UNIT = 5;  // global, one byte; probe telemetry is always tenths Celsius
constexpr uint8_t SETTING_FLAVOR_NAME      = 6;  // per-channel (0/1), optional 0..20 B UTF-8 drink name ("" = default)
constexpr uint8_t SETTING_AUTO_UPDATE      = 7;  // global, one byte (0 = manual, 1 = automatic overnight when idle)
constexpr uint8_t TEMP_UNIT_FAHRENHEIT = 0;
constexpr uint8_t TEMP_UNIT_CELSIUS    = 1;
constexpr uint8_t SETTING_GLOBAL    = 0xFF;
constexpr uint8_t SETTING_OK              = 0;
constexpr uint8_t SETTING_CONFLICT        = 1;
constexpr uint8_t SETTING_INVALID         = 2;
constexpr uint8_t SETTING_STORAGE_FAILURE = 3;
constexpr uint8_t SETTING_VALUE_MAX = 20;
constexpr uint8_t FLAVOR_NAME_MAX   = SETTING_VALUE_MAX;
constexpr uint8_t SETTING_SET_HEADER_SIZE = 11;
constexpr uint8_t SETTING_STATE_HEADER_SIZE = 12;

// What the phone wants to do, so the ask can say so. TRUST_FOR_ANYTHING is the
// ask a phone makes as it is set up.
constexpr uint8_t TRUST_FOR_ANYTHING = 0;
constexpr uint8_t TRUST_FOR_FLAVOR   = 1;  // put a flavor on tap
constexpr uint8_t TRUST_FOR_RATIO    = 2;
constexpr uint8_t TRUST_FOR_IMAGE    = 3;
constexpr uint8_t TRUST_FOR_FILL     = 4;
constexpr uint8_t TRUST_FOR_CLEAN    = 5;
constexpr uint8_t TRUST_FOR_PRIME    = 6;
constexpr uint8_t TRUST_FOR_SOUND    = 7;
constexpr uint8_t TRUST_FOR_NAME     = 8;
constexpr uint8_t TRUST_FOR_UPDATE   = 9;

constexpr uint8_t TRUST_KIND_PHONE  = 0;  // asked as "this iPhone"
constexpr uint8_t TRUST_KIND_TABLET = 1;  // asked as "this iPad"

struct __attribute__((packed)) TrustShowPayload {
  uint8_t askId;    // never 0; a close or an answer names the ask it belongs to
  uint8_t reason;   // TRUST_FOR_*
  uint8_t channel;  // PUMP_CHANNEL_*, or UI_CHANNEL_NONE
  uint8_t kind;     // TRUST_KIND_*
};

struct __attribute__((packed)) TrustClosePayload {
  uint8_t askId;
};

struct __attribute__((packed)) TrustAnswerPayload {
  uint8_t askId;    // 0, from the main board's console: whichever ask is up
  uint8_t trusted;  // 1 Trust, 0 Don't Trust
};

struct __attribute__((packed)) TrustForgotPayload {
  uint8_t count;    // phones that were trusted
};

// Fixed transport capacities are part of the replay contract. Keeping the
// values beside the shared wire protocol lets each actual queue assert that a
// future depth/window change still fits inside the main board's token ledger.
constexpr uint8_t PRIME_J9_APP_QUEUE_DEPTH       = 8;
constexpr uint8_t PRIME_J9_IN_FLIGHT_DEPTH       = 1;
constexpr uint8_t PRIME_J3_APP_QUEUE_DEPTH       = 8;
constexpr uint8_t PRIME_PROTO_LINK_WINDOW_DEPTH  = 4;
constexpr uint8_t PRIME_SESSION_REPLAY_HISTORY   = 16;
constexpr uint8_t PRIME_HOLD_REPLAY_HISTORY      = 16;

// Text wrapper
constexpr uint8_t MSG_TEXT = 0xFE;

// ════════════════════════════════════════════════════════════
//  Payload structs (packed, little-endian)
// ════════════════════════════════════════════════════════════

struct __attribute__((packed)) ResponsePayload {
  uint8_t value;
};

struct __attribute__((packed)) TestScreenPayload {
  uint16_t seconds;
};

// ── The funnel fill ───────────────────────────────────────────────────────
constexpr uint8_t FILL_PHASE_OFF     = 0;
constexpr uint8_t FILL_PHASE_RUNNING = 1;

// How the last run ended, kept while OFF. NONE while running, and before any run.
constexpr uint8_t FILL_OUTCOME_NONE    = 0;
constexpr uint8_t FILL_OUTCOME_DONE    = 1;  // drew for its planned time
constexpr uint8_t FILL_OUTCOME_FULL    = 2;  // the reservoir's full reed closed
constexpr uint8_t FILL_OUTCOME_STOPPED = 3;  // ended on request
constexpr uint8_t FILL_OUTCOME_BUSY    = 4;  // refused: something else was running
constexpr uint8_t FILL_OUTCOME_NO_IO   = 5;  // refused: the expanders are not verified
constexpr uint8_t FILL_OUTCOME_FAULT   = 6;  // ended: a valve write or reed read failed; everything parked
constexpr uint8_t FILL_OUTCOME_GAS     = 7;  // refused or ended: the gas alarm

// The main board's complete fill truth. Small enough for an announcement.
struct __attribute__((packed)) FillStatePayload {
  uint8_t  phase;       // FILL_PHASE_*
  uint8_t  channel;     // PUMP_CHANNEL_*
  uint8_t  outcome;     // FILL_OUTCOME_*
  uint32_t elapsedMs;   // how long it has been, or was, drawing
  uint32_t plannedMs;   // how long a run draws unless the reservoir fills first
  uint8_t  reeds;       // the reservoir's closed reeds, bit 0 empty .. bit 3 full; 0xFF unread
};

static_assert(sizeof(FillStatePayload) == 12, "fill wire layout drift");

// ── The clean cycle ───────────────────────────────────────────────────────
constexpr uint8_t CLEAN_PHASE_OFF     = 0;
constexpr uint8_t CLEAN_PHASE_RUNNING = 1;

constexpr uint8_t CLEAN_STEP_WATER_FILL = 0;  // tap water pumped into the reservoir
constexpr uint8_t CLEAN_STEP_FLUSH      = 1;  // pumped out through the faucet
constexpr uint8_t CLEAN_STEP_FUNNEL     = 2;  // the funnel pumped through to the faucet, before round 1

// How the last cycle ended, kept while OFF. NONE while running, and before any.
constexpr uint8_t CLEAN_OUTCOME_NONE    = 0;
constexpr uint8_t CLEAN_OUTCOME_DONE    = 1;  // every round ran
constexpr uint8_t CLEAN_OUTCOME_STOPPED = 2;  // ended on request
constexpr uint8_t CLEAN_OUTCOME_BUSY    = 3;  // refused: something else was running
constexpr uint8_t CLEAN_OUTCOME_NO_IO   = 4;  // refused: the expanders are not verified
constexpr uint8_t CLEAN_OUTCOME_FAULT   = 5;  // ended: a valve write or reed read failed; everything parked
constexpr uint8_t CLEAN_OUTCOME_GAS     = 6;  // refused or ended: the gas alarm

// The main board's complete clean truth. Small enough for an announcement.
struct __attribute__((packed)) CleanStatePayload {
  uint8_t  phase;          // CLEAN_PHASE_*
  uint8_t  channel;        // PUMP_CHANNEL_*
  uint8_t  outcome;        // CLEAN_OUTCOME_*
  uint8_t  step;           // CLEAN_STEP_*: running now, or when the cycle ended
  uint8_t  round;          // 1..rounds; 0 for the funnel
  uint8_t  rounds;         // how many rounds this cycle is
  uint32_t stepElapsedMs;  // how long this step has been, or was, running
  uint32_t stepPlannedMs;  // how long it runs unless its reed ends it first
  uint32_t cycleLeftMs;    // the main board's estimate of what is left of the whole cycle
  uint8_t  reeds;          // the reservoir's closed reeds, bit 0 empty .. bit 3 full; 0xFF unread
};

static_assert(sizeof(CleanStatePayload) == 19, "clean wire layout drift");

// ── The air cycles ────────────────────────────────────────────────────────
constexpr uint8_t AIR_MODE_DRY   = 0;  // both channels, in then through to the faucet
constexpr uint8_t AIR_MODE_PURGE = 1;  // one channel, in then its reservoir out the faucet

constexpr uint8_t AIR_PHASE_OFF     = 0;
constexpr uint8_t AIR_PHASE_RUNNING = 1;

constexpr uint8_t AIR_STEP_IN      = 0;  // funnel to the reservoir's fill bore
constexpr uint8_t AIR_STEP_THROUGH = 1;  // funnel to the faucet, past the reservoir
constexpr uint8_t AIR_STEP_OUT     = 2;  // the reservoir out the faucet

constexpr uint8_t AIR_OUTCOME_NONE    = 0;
constexpr uint8_t AIR_OUTCOME_DONE    = 1;
constexpr uint8_t AIR_OUTCOME_STOPPED = 2;
constexpr uint8_t AIR_OUTCOME_BUSY    = 3;
constexpr uint8_t AIR_OUTCOME_NO_IO   = 4;
constexpr uint8_t AIR_OUTCOME_FAULT   = 5;
constexpr uint8_t AIR_OUTCOME_GAS     = 6;

struct __attribute__((packed)) AirRequestPayload {
  uint8_t mode;     // AIR_MODE_*
  uint8_t channel;  // PUMP_CHANNEL_*, for Purge; Dry runs both
};

// The main board's complete air-cycle truth. Small enough for an announcement.
struct __attribute__((packed)) AirStatePayload {
  uint8_t  phase;          // AIR_PHASE_*
  uint8_t  mode;           // AIR_MODE_*
  uint8_t  channel;        // the channel whose pump the running step turns
  uint8_t  outcome;        // AIR_OUTCOME_*
  uint8_t  step;           // AIR_STEP_*: running now, or when the cycle ended
  uint8_t  stepIndex;      // 0-based, of steps
  uint8_t  steps;          // how many steps this cycle is
  uint32_t stepElapsedMs;
  uint32_t stepPlannedMs;
  uint32_t cycleLeftMs;
  uint8_t  reeds;          // that channel's reservoir reeds, bit 0 empty .. bit 3 full; 0xFF unread
};

static_assert(sizeof(AirStatePayload) == 20, "air wire layout drift");

// ── What a channel pours at ───────────────────────────────────────────────
// 1:ratio, water to concentrate. 20 is the SodaStream-compatible bottle;
// 6 is bag-in-box syrup.
constexpr uint8_t FLAVOR_RATIO_MIN     = 6;
constexpr uint8_t FLAVOR_RATIO_MAX     = 24;
constexpr uint8_t FLAVOR_RATIO_DEFAULT = 20;

struct __attribute__((packed)) RatioPayload {
  uint8_t ratio[2];
};

struct __attribute__((packed)) RatioOnePayload {
  uint8_t channel;  // PUMP_CHANNEL_*
  uint8_t ratio;    // FLAVOR_RATIO_MIN..FLAVOR_RATIO_MAX
};

static_assert(sizeof(RatioPayload) == 2, "ratio wire layout drift");

// ── Reservoir level, as StatusPayload carries it ─────────────────────────
// Four segments per reservoir from the reed column and the float's motion
// (machine_policy::ReservoirLevel); LEVEL_UNKNOWN before any reed has been
// seen. The raw closed masks ride beside them for the bench.
constexpr uint8_t LEVEL_SEGMENTS = 4;
constexpr uint8_t LEVEL_UNKNOWN  = 0xFF;
constexpr uint8_t LEVEL_F_VALID     = 1 << 0;  // the reeds were read within the last few seconds
constexpr uint8_t LEVEL_F_CARB_LOW  = 1 << 1;  // the carbonator's low reed is closed
constexpr uint8_t LEVEL_F_CARB_HIGH = 1 << 2;  // its high reed is closed
constexpr uint8_t LEVEL_F_SIMULATED = 1 << 3;  // a reading injected from the main board's
                                               // console, not read off a probe or an expander
constexpr uint8_t LEVEL_F_CARB_BELOW = 1 << 4; // while the machine is moving: the carbonator's
                                               // float has passed down through its low reed.
                                               // Below that reed both read open, as they do
                                               // between the two, so the reeds alone cannot say it

// ── A page asked for by the console ──────────────────────────────────────
constexpr uint8_t UI_RAIL_CHOOSE   = 0;
constexpr uint8_t UI_RAIL_PRIME    = 1;
constexpr uint8_t UI_RAIL_FILL     = 2;
constexpr uint8_t UI_RAIL_CLEAN    = 3;
constexpr uint8_t UI_RAIL_SETTINGS = 4;      // the corner: the system status
constexpr uint8_t UI_RAIL_NOTICE   = 5;      // the notice standing: no water, or the welcome while a sweep is owed
constexpr uint8_t UI_RAIL_SENSORS  = 6;      // Settings -> Water & sensors
constexpr uint8_t UI_CHANNEL_NONE  = 0xFF;   // the rail's own page rather than a channel's

constexpr uint8_t UI_ACT_NONE    = 0;        // show the page and press nothing
constexpr uint8_t UI_ACT_COMMIT  = 1;        // also press its commitment: START FILL, START CLEAN CYCLE, Try again,
                                             // the welcome's OK, or Skip on its confirmation
constexpr uint8_t UI_ACT_DECLINE = 2;        // also press the notice's Not now, the welcome's Skip, or Cancel on
                                             // Skip's confirmation

struct __attribute__((packed)) UiShowPayload {
  uint8_t rail;      // UI_RAIL_*
  uint8_t channel;   // PUMP_CHANNEL_*, or UI_CHANNEL_NONE
  uint8_t act;       // UI_ACT_*
};

// Whether a phone's Prime reached the glass. SHOWN is the page; the session's
// own state follows as MSG_RESP_PRIME_SESSION.
constexpr uint8_t PRIME_OPEN_SHOWN     = 0;
constexpr uint8_t PRIME_OPEN_REFUSED   = 1;  // the enclosure would not: locked, mid-hold, or not up
constexpr uint8_t PRIME_OPEN_NO_ANSWER = 2;  // the enclosure did not answer in time

struct __attribute__((packed)) PrimeOpenPayload {
  uint8_t channel;  // PUMP_CHANNEL_*
  uint8_t result;   // PRIME_OPEN_*
};

constexpr uint8_t PUMP_CHANNEL_A = 0;  // U11 -> J13.AM2/AM1, the two WEST pins
constexpr uint8_t PUMP_CHANNEL_B = 1;  // U12 -> J13.BM2/BM1, the two EAST pins

// Run one pump at full power for this long.
struct __attribute__((packed)) PumpRunPayload {
  uint8_t  channel;
  uint16_t ms;
};

// Which pump/flavor an open-ended operation acts on.
struct __attribute__((packed)) ChannelPayload {
  uint8_t channel;
};

// Whether the appliance considers anyone present, and the window it is counting
// against — the window widens while an offered action is waiting to be taken.
struct __attribute__((packed)) IdlePayload {
  uint8_t  asleep;      // 0 awake, 1 asleep
  uint32_t windowMs;    // how long the current quiet stretch may run
};

static_assert(sizeof(IdlePayload) == 5, "idle wire layout drift");

// One logo index per channel, low channel first. Legacy SET explicitly states
// both; current physical controls send SET_ONE and the authority merges it.
struct __attribute__((packed)) FlavorArtPayload {
  uint8_t art[2];
};

struct __attribute__((packed)) FlavorArtOnePayload {
  uint8_t channel;
  uint8_t art;
};

static_assert(sizeof(FlavorArtPayload) == 2, "flavor art wire layout drift");

// Logos a channel can be given. The low FLAVOR_ART_FACTORY are compiled into
// every image and cannot be removed; the rest are the user's own, held in each
// display's image store and empty until a phone puts one there. A value at or
// above the total is refused rather than clamped, so a newer glass cannot
// silently show the wrong face.
//
// A custom index whose slot is empty is a real state, not an error: a picture
// can be removed while a channel is wearing it. Each display falls back to the
// factory logo of the same channel rather than drawing nothing.
constexpr uint8_t FLAVOR_ART_FACTORY = 4;
constexpr uint8_t FLAVOR_ART_CUSTOM  = 4;
constexpr uint8_t FLAVOR_ART_COUNT   = FLAVOR_ART_FACTORY + FLAVOR_ART_CUSTOM;

// Which custom slot an art index names, or FLAVOR_ART_CUSTOM if it names a
// factory logo instead.
inline uint8_t flavorArtCustomSlot(uint8_t art) {
  return art >= FLAVOR_ART_FACTORY ? (uint8_t)(art - FLAVOR_ART_FACTORY) : FLAVOR_ART_CUSTOM;
}

// Where a factory logo is kept, in the same store the custom ones are in.
// Above the custom slots, so a slot number a phone cached a picture under still
// names that picture, and the reconcile covers exactly the four a person can
// change. A store spans 35 slots on the enclosure and 51 on the faucet.
inline uint8_t flavorArtFactorySlot(uint8_t art) {
  return art < FLAVOR_ART_FACTORY ? (uint8_t)(FLAVOR_ART_CUSTOM + art) : FLAVOR_ART_CUSTOM;
}

// ── What one custom picture is ───────────────────────────────────────────
// Every size either glass draws it at, resampled on the phone, in this order.
// Nothing on either board scales anything at draw time, so a custom face is as
// sharp as a factory one.
//
// ONE SHAPE, AT THREE SIZES. Every rendition is 43:80 — the faucet's glass —
// so a photograph gives the machine one rectangle and every surface that shows
// it shows the same picture. A face composed for the tall glass is the face the
// enclosure's card wears and the face its picker previews, at three scales of
// one crop rather than three framings of one photograph.
//
// BOTH BOARDS KEEP ALL THREE. The faucet is the master copy — it has the radio,
// so an enclosure display can be replaced and re-provisioned from it without the
// phone ever being involved — and it now holds byte for byte what the enclosure
// holds, so one crc is both boards' answer for what a slot contains.

struct __attribute__((packed)) ImageRenditionSpec {
  uint16_t w;
  uint16_t h;
};

constexpr uint8_t IMAGE_BUNDLE_COUNT = 3;

// index 0: the faucet's whole glass, and the enclosure's detail anchor — the
//          picture at the size the faucet will wear it, standing under the back
//          button to say which flavor the page is about.
// index 1: the enclosure's Choose card, and the face on a prime/fill/clean pick.
// index 2: its picker tile.
constexpr ImageRenditionSpec IMAGE_BUNDLE[IMAGE_BUNDLE_COUNT] = {
    {172, 320},
    {129, 240},
    { 86, 160},
};

// 43:80 exactly, all of them — the glass at four, three and two. A rendition
// that is not the faucet's shape is a second crop of the photograph, and there
// is only one.
static_assert(IMAGE_BUNDLE[0].w == 43 * 4 && IMAGE_BUNDLE[0].h == 80 * 4, "43:80");
static_assert(IMAGE_BUNDLE[1].w == 43 * 3 && IMAGE_BUNDLE[1].h == 80 * 3, "43:80");
static_assert(IMAGE_BUNDLE[2].w == 43 * 2 && IMAGE_BUNDLE[2].h == 80 * 2, "43:80");

inline uint32_t imageBundleBytes() {
  uint32_t n = 0;
  for (uint8_t i = 0; i < IMAGE_BUNDLE_COUNT; i++)
    n += (uint32_t)IMAGE_BUNDLE[i].w * IMAGE_BUNDLE[i].h * 2;
  return n;
}

// ── Faucet flavor selection ──────────────────────────────────────────────
// token is generated by the faucet and retained across an application-level
// retry. The main board echoes it and suppresses duplicate user feedback for
// an already-handled token. Token zero is reserved for an unsolicited state
// update after main board persistence completes or a console change.
struct __attribute__((packed)) FlavorRequestPayload {
  uint8_t  flavor;  // PUMP_CHANNEL_A / PUMP_CHANNEL_B
  uint8_t  flags;   // FLAVOR_REQ_F_*
  uint32_t token;
};

constexpr uint8_t FLAVOR_REQ_F_AUDIBLE = 1 << 0;  // fresh connected tap: make one UI tick

struct __attribute__((packed)) FlavorStatePayload {
  uint8_t  flavor;  // main-board-authoritative selection
  uint8_t  flags;   // FLAVOR_STATE_F_*
  uint32_t token;   // request token, or zero for an unsolicited update
};

static_assert(sizeof(FlavorRequestPayload) == 6, "flavor request wire layout drift");
static_assert(sizeof(FlavorStatePayload) == 6, "flavor state wire layout drift");

constexpr uint8_t FLAVOR_STATE_F_ESTABLISHED   = 1 << 0;
constexpr uint8_t FLAVOR_STATE_F_PERSISTED     = 1 << 1;
constexpr uint8_t FLAVOR_STATE_F_PERSIST_ERROR = 1 << 2;

// ── Main-board-owned prime-ready session ────────────────────────────────
// The enclosure creates a fresh nonzero sessionToken when it enters either
// flavor's prime hold screen. The main board snapshots that valid service
// channel as session truth. Either display may then own one physical hold;
// holdToken is fresh for each press and is retained across that press's START
// retry and ticks.
// Source identity is never trusted from a payload: the main board infers
// ENCLOSURE from J9 and FAUCET from J3.
struct __attribute__((packed)) PrimeSessionRequestPayload {
  uint8_t  action;        // PRIME_SESSION_ACTIVATE / PRIME_SESSION_CANCEL
  uint8_t  channel;       // selected channel; CANCEL is matched by sessionToken
  uint32_t sessionToken;
};

struct __attribute__((packed)) PrimeSessionQueryPayload {
  uint32_t sessionToken;  // only the current token renews the enclosure lease
};

struct __attribute__((packed)) PrimeHoldPayload {
  uint8_t  channel;
  uint32_t sessionToken;
  uint32_t holdToken;
};

constexpr uint8_t PRIME_SESSION_ACTIVATE = 0;
constexpr uint8_t PRIME_SESSION_CANCEL   = 1;

constexpr uint8_t PRIME_SESSION_OFF     = 0;
constexpr uint8_t PRIME_SESSION_READY   = 1;
constexpr uint8_t PRIME_SESSION_RUNNING = 2;

constexpr uint8_t PRIME_OWNER_NONE      = 0;
constexpr uint8_t PRIME_OWNER_ENCLOSURE = 1;
constexpr uint8_t PRIME_OWNER_FAUCET    = 2;

constexpr uint8_t PRIME_OUTCOME_NONE    = 0;
constexpr uint8_t PRIME_OUTCOME_STOPPED = 1;
constexpr uint8_t PRIME_OUTCOME_TIMEOUT = 2;
constexpr uint8_t PRIME_OUTCOME_LIMIT   = 3;
constexpr uint8_t PRIME_OUTCOME_REFUSED = 4;
constexpr uint8_t PRIME_OUTCOME_CANCELED = 5;
constexpr uint8_t PRIME_OUTCOME_LEASE_EXPIRED = 6;

// The main board's complete truth. READY retains the last hold's outcome,
// elapsed time, and holdToken for correlation. OFF retains the canceled
// sessionToken, which makes a missed cancellation harmless on the next
// absolute J3 heartbeat.
struct __attribute__((packed)) PrimeSessionStatePayload {
  uint8_t  phase;         // PRIME_SESSION_*
  uint8_t  channel;       // pump selected when the session was activated
  uint8_t  owner;         // PRIME_OWNER_*; NONE unless RUNNING
  uint8_t  outcome;       // PRIME_OUTCOME_*; terminal detail while READY/OFF
  uint32_t elapsedMs;
  uint32_t revision;
  uint32_t sessionToken;
  uint32_t holdToken;
};

// A display may miss READY/H1 after sending STOP/H1 and next observe H2. A
// newer revision in the same session proves H1 is terminal unless H1 itself is
// still the authoritative RUNNING hold. Signed subtraction preserves ordering
// across the main board's uint32_t revision wrap.
inline bool primeStateSupersedesPendingStop(
    const PrimeSessionStatePayload &state,
    uint32_t sessionToken,
    uint32_t holdToken,
    uint8_t owner,
    uint32_t revisionAtStop) {
  const bool sameRun = state.phase == PRIME_SESSION_RUNNING &&
                       state.owner == owner && state.holdToken == holdToken;
  return sessionToken != 0 && state.sessionToken == sessionToken &&
         static_cast<int32_t>(state.revision - revisionAtStop) > 0 &&
         !sameRun;
}

static_assert(sizeof(PrimeSessionRequestPayload) == 6, "prime session request wire layout drift");
static_assert(sizeof(PrimeSessionQueryPayload) == 4, "prime session query wire layout drift");
static_assert(sizeof(PrimeHoldPayload) == 9, "prime hold wire layout drift");
static_assert(sizeof(PrimeSessionStatePayload) == 20, "prime session state wire layout drift");

// ── Prime ─────────────────────────────────────────────────────────────────
// A hold is a heartbeat: MSG_PRIME_START on finger down, MSG_PRIME_TICK every
// PRIME_TICK_MS while it stays down, MSG_PRIME_STOP on lift. The main board stops the
// pump when a tick runs later than PRIME_TICK_GRACE_MS, and at PRIME_MAX_MS however well
// the hold is fed.
constexpr uint16_t PRIME_TICK_MS       = 500;
constexpr uint16_t PRIME_TICK_GRACE_MS = 2000;
constexpr uint32_t PRIME_MAX_MS        = 60000;

constexpr uint8_t PRIME_RUNNING = 0;  // pump is turning
constexpr uint8_t PRIME_STOPPED = 1;  // MSG_PRIME_STOP arrived
constexpr uint8_t PRIME_TIMEOUT = 2;  // ticks stopped coming
constexpr uint8_t PRIME_LIMIT   = 3;  // PRIME_MAX_MS reached
constexpr uint8_t PRIME_REFUSED = 4;  // blocked hold, or a running hold became unsafe

static_assert(PRIME_OUTCOME_STOPPED == PRIME_STOPPED, "prime stopped outcome drift");
static_assert(PRIME_OUTCOME_TIMEOUT == PRIME_TIMEOUT, "prime timeout outcome drift");
static_assert(PRIME_OUTCOME_LIMIT == PRIME_LIMIT, "prime limit outcome drift");
static_assert(PRIME_OUTCOME_REFUSED == PRIME_REFUSED, "prime refused outcome drift");

// Sent on every state change, not on a tick.
struct __attribute__((packed)) PrimeStatePayload {
  uint8_t  state;
  uint8_t  channel;
  uint32_t ms;       // how long the pump has been, or was, turning
};

// What a main board reads about itself without touching a bus or anything it
// drives. The thermal fields are the cold loop's last pass of the 1-wire bus
// and the two relay pins as they stand, read out of what machine.cpp holds.
struct __attribute__((packed)) StatusPayload {
  uint32_t uptimeS;
  uint32_t freeHeap;
  uint32_t framesRx;
  uint32_t framesTx;
  uint16_t gasMv;         // MQ-6 divider, 0 with no sensor fitted
  uint8_t  flags;         // see STATUS_F_* below
  uint8_t  primeChannel;  // the channel of whatever operation the flags name
  uint8_t  j9ReplyHighWater;  // maximum replies emitted for one received J9 turn
  uint32_t j9ReplyOverruns;   // turns that emitted more than one reply
  uint8_t  reeds[2];      // each reservoir's closed reeds, bit 0 empty .. bit 3 full
  uint8_t  level[2];      // each reservoir's gauge, 0..LEVEL_SEGMENTS, or LEVEL_UNKNOWN
  uint8_t  levelFlags;    // LEVEL_F_*
  uint8_t  ratio[2];      // what each channel pours at
  int16_t  tankCx10;      // carbonator wall, tenths of a degree C; TEMP_UNREAD when not read
  int16_t  coilCx10;      // suction line, tenths of a degree C; TEMP_UNREAD when not read
  uint8_t  coldState;     // machine_policy::ColdState
  uint8_t  refillState;   // machine_policy::RefillState
  uint8_t  probeCount;    // devices found on the 1-wire bus
  uint8_t  notice;        // NOTICE_*: what stops the machine making soda, 0 from a board built before it
  uint16_t startupCoolingS; // warm restart: seconds until cooling, STARTUP_COOLING_RUNNING, or 0 when hidden
};

constexpr uint16_t STARTUP_COOLING_RUNNING = UINT16_MAX;
static_assert(sizeof(StatusPayload) == 42, "main board status wire layout drift");

// A probe whose reading failed its CRC, whose family code is not the one that
// station carries, or that is not on the bus at all.
constexpr int16_t TEMP_UNREAD = INT16_MIN;

constexpr uint8_t STATUS_F_GAS_TRIP = 1 << 0;  // the LM393 comparator has tripped
constexpr uint8_t STATUS_F_PRIMING  = 1 << 1;  // a prime hold is live
constexpr uint8_t STATUS_F_FILLING  = 1 << 2;  // a funnel fill is drawing
constexpr uint8_t STATUS_F_CLEANING = 1 << 3;  // a clean cycle is running
constexpr uint8_t STATUS_F_AIRING   = 1 << 4;  // an air cycle is running
constexpr uint8_t STATUS_F_POURING  = 1 << 5;  // carbonated water is flowing and primeChannel's pump injects
// The pins themselves, not what the two states above want: a state and its
// relay that disagree are two readings a console can hold side by side.
constexpr uint8_t STATUS_F_COMPRESSOR = 1 << 6;  // relay #1 is energised
constexpr uint8_t STATUS_F_REFILL     = 1 << 7;  // relay #2 is energised

// ── Sound ─────────────────────────────────────────────────────────────────
// Wire-level sound ids. These mirror SoundId in lib/sound/sound.h, which is the
// definition; the main board static_asserts in link.cpp that the two still agree,
// so a sound added there without a number here does not compile.
constexpr uint8_t SND_WIRE_TICK   = 1;  // a touch was registered — not "it worked"
constexpr uint8_t SND_WIRE_ACK    = 2;  // something was committed
constexpr uint8_t SND_WIRE_CHIME  = 3;  // an operation finished
constexpr uint8_t SND_WIRE_REFUSE = 4;  // the machine said no
constexpr uint8_t SND_WIRE_WELCOME = 5;  // the machine waking up — the boot chime
constexpr uint8_t SND_WIRE_FAULT  = 6;  // needs attention
constexpr uint8_t SND_WIRE_ALARM  = 7;  // gas trip — cannot be silenced

struct __attribute__((packed)) SoundPlayPayload {
  uint8_t id;   // SND_WIRE_*
};

// Volume and quiet hours. The main board owns these and persists them in NVS;
// the glass reads them with a GET and writes them with a SET, and both are
// answered with the main board's resulting state rather than an echo.
//
// None of it reaches SND_WIRE_ALARM. A gas alarm a volume setting could mute
// would be a safety defect, so the main board exempts it before any of these
// fields are consulted.
struct __attribute__((packed)) SoundCfgPayload {
  uint8_t volume;       // 0..100; 0 mutes everything but the alarm
  uint8_t quietOn;      // 0 / 1
  uint8_t quietStart;   // hour, 0..23
  uint8_t quietEnd;     // hour, 0..23; start > end wraps midnight
  uint8_t quietVolume;  // 0..100, the ceiling while quiet hours are in force
  uint8_t flags;        // SOUND_CFG_F_*, main board → glass only
};

constexpr uint8_t SOUND_CFG_F_CLOCK_OK  = 1 << 0;  // U6 answers and its time is believed
constexpr uint8_t SOUND_CFG_F_QUIET_NOW = 1 << 1;  // quiet hours are in force right now

// ── Firmware over the link ────────────────────────────────────────────────
// OTA_DATA carries a 4-byte offset then the bytes, so a reply that arrives
// after a retry is written where it belongs or discarded, never appended.
struct __attribute__((packed)) OtaBeginPayload {
  uint32_t size;    // bytes in the image
  uint32_t crc32;   // over the whole image
  uint16_t chunk;   // most bytes the sender will put in one OTA_DATA
  uint8_t  kind;    // OTA_KIND_*
};

// What is arriving. Firmware goes into the OTA slot that is not running and
// moves the boot partition; a named data partition is erased and rewritten in
// place. Both are verified against the promised CRC32 before anything counts.
constexpr uint8_t OTA_KIND_APP = 0;
constexpr uint8_t OTA_KIND_ART = 1;  // the enclosure display's `art` partition
// The factory logos, into the store slots above the custom ones. Written
// through the store's per-slot write, which erases one slot and leaves its
// neighbours alone.
constexpr uint8_t OTA_KIND_LOGOS = 2;

struct __attribute__((packed)) OtaReqPayload {
  uint32_t offset;  // where the receiver is ready to write
};

struct __attribute__((packed)) OtaStatePayload {
  uint8_t  state;    // OTA_STATE_*
  uint8_t  err;      // OTA_ERR_*, meaningful when state is FAILED
  uint32_t received; // bytes written so far
};

constexpr uint8_t OTA_STATE_IDLE    = 0;
constexpr uint8_t OTA_STATE_READY   = 1;  // slot open, waiting on bytes
constexpr uint8_t OTA_STATE_WRITING = 2;
constexpr uint8_t OTA_STATE_DONE    = 3;  // verified and set to boot
constexpr uint8_t OTA_STATE_FAILED  = 4;

constexpr uint8_t OTA_ERR_NONE      = 0;
constexpr uint8_t OTA_ERR_NO_SLOT   = 1;  // single-slot table: nothing to write into
constexpr uint8_t OTA_ERR_TOO_BIG   = 2;  // image will not fit the slot
constexpr uint8_t OTA_ERR_WRITE     = 3;
constexpr uint8_t OTA_ERR_CRC       = 4;  // whole-image CRC32 did not match BEGIN
constexpr uint8_t OTA_ERR_VERIFY    = 5;  // esp_ota_end / set_boot_partition refused
constexpr uint8_t OTA_ERR_SEQUENCE  = 6;  // bytes arrived for the wrong offset
constexpr uint8_t OTA_ERR_BUSY      = 7;  // another phone's transfer is in flight
constexpr uint8_t OTA_ERR_UNTRUSTED = 8;  // from a phone the machine does not trust

// Which board an image is for. The relay reaches every one of these; a source
// upstream of it names one here rather than knowing which link it lives on.
constexpr uint8_t OTA_TGT_NONE      = 0;
constexpr uint8_t OTA_TGT_SELF      = 1;  // the relay's own spare slot
constexpr uint8_t OTA_TGT_FAUCET    = 2;
constexpr uint8_t OTA_TGT_ENCLOSURE = 3;

// A phone's MTU is a few hundred bytes and a relay chunk is 1 KB, so the source
// answers one NEED with several DATA frames. The length is here because the
// source is what has to divide it.
struct __attribute__((packed)) OtaSrcNeedPayload {
  uint32_t offset;
  uint16_t len;
};

struct __attribute__((packed)) OtaSrcBeginPayload {
  uint32_t size;
  uint32_t crc32;
  uint16_t chunk;
  uint8_t  kind;    // OTA_KIND_*
  uint8_t  target;  // OTA_TGT_*
};

// Which machine this is and which unit of it. `model` decides what a phone
// shows; `unit` is the low three bytes of the main board's MAC, which is what
// distinguishes two machines standing next to each other.
constexpr uint8_t MACHINE_APPLIANCE = 1;
constexpr uint8_t MACHINE_PROTOTYPE = 2;

constexpr uint8_t MACHINE_NAME_MAX = 20;

struct __attribute__((packed)) IdentityPayload {
  uint8_t  model;                       // MACHINE_*
  uint8_t  unit[3];                     // low three bytes of the main board's MAC
  char     name[MACHINE_NAME_MAX + 1];  // NUL-terminated; empty until someone sets one
};

// What a phone calls this machine. The bytes are the phone's own, clipped to
// MACHINE_NAME_MAX on its side; the main board reads them up to the first NUL.
struct __attribute__((packed)) IdentityNamePayload {
  char name[MACHINE_NAME_MAX + 1];  // NUL-terminated; empty clears the stored one
};

static_assert(sizeof(IdentityNamePayload) == MACHINE_NAME_MAX + 1, "identity name wire layout drift");

struct __attribute__((packed)) BleStatusPayload {
  uint8_t  flags;        // BLE_ST_*
  uint8_t  target;       // OTA_TGT_* of the session passing through, if any
  uint16_t owed;         // bytes of the current ask the phone still owes
  uint32_t dropped;      // frames this board could not take or forward
  char     advertised[MACHINE_NAME_MAX + 1];
};

constexpr uint8_t FW_VERSION_MAX = 23;

struct __attribute__((packed)) VersionPayload {
  uint8_t  board;                        // OTA_TGT_*
  char     version[FW_VERSION_MAX + 1];  // NUL-terminated; empty until asked
  // The art partition carries no version. It carries a crc32 over its pixels,
  // and the manifest carries the same one, so that is what says whether the
  // pictures on this board are the published pictures. Zero where the board has
  // no art partition, or has not mapped one.
  uint32_t artCrc32;
  // HEAD's commit time, and the only field two builds are ordered by.
  //
  // THE STRING ABOVE IS READ BY A PERSON AND THIS IS READ BY THE PHONE. A date
  // is all a screen has room for, and two builds made on one day are not
  // ordered by one — so the ordering rides beside the display string instead of
  // being crammed into it, exact to the second, and neither constrains the
  // other. Which of two builds is newer is the question the phone has to get
  // right: it is the only place a machine can be refused its own past, because
  // the receiver downstream holds the image to its crc32 and moves its boot
  // partition without ever asking what it came from.
  //
  // Zero from a board built before this field, and from one whose build could
  // not reach git. Zero is "did not say" and never "the epoch" — a reader that
  // has it on one side and not the other falls back to the dates in the strings.
  uint32_t buildEpoch;
};

// What every board has always sent. A frame at or above this is read: the bytes
// that arrived are taken and the fields behind them stand at zero, so a display
// built before `buildEpoch` still reports its version rather than being dropped
// for being the wrong length.
constexpr uint8_t VERSION_CORE_BYTES = 1 + FW_VERSION_MAX + 1 + 4;

static_assert(sizeof(VersionPayload) == VERSION_CORE_BYTES + 4,
              "version wire layout drift");

// Every board on this machine that can take an image. An entry whose version is
// empty is a board that has not answered — which is not the same as one running
// nothing, and the phone says so rather than calling the machine current.
constexpr uint8_t VERSIONS_MAX = 3;

struct __attribute__((packed)) VersionsPayload {
  uint8_t count;
  VersionPayload entries[VERSIONS_MAX];
};

constexpr uint8_t BLE_ST_UP        = 1 << 0;  // on air: advertising, or a phone is on it
constexpr uint8_t BLE_ST_CONNECTED = 1 << 1;
constexpr uint8_t BLE_ST_IDENTITY  = 1 << 2;  // the main board answered

// ── The phone's bridge ────────────────────────────────────────────────────
// What leads every MSG_BRIDGE_REQ and MSG_BRIDGE_RESP on J3, and every
// BLE_FRAME_MACHINE_REQ and BLE_FRAME_MACHINE between the faucet and a phone.
// The request's or the answer's own payload follows, exactly as J9 carries it.
struct __attribute__((packed)) BridgeHeader {
  uint8_t reqId;  // the request this answers; 0 for state the main board volunteers
  uint8_t type;   // a MSG_* request; a MSG_RESP_*, MSG_ERR_* or BRIDGE_ERR_* answer
};

// Answers that say the request was not carried out, and why. The faucet makes
// all but REFUSED itself; none carries a payload.
constexpr uint8_t BRIDGE_ERR_REFUSED   = 0xD0;  // not something a phone may ask, or malformed
constexpr uint8_t BRIDGE_ERR_LINK_DOWN = 0xD1;  // J3 is down: the main board never heard it
constexpr uint8_t BRIDGE_ERR_BUSY      = 0xD2;  // the faucet holds as many requests as it can
constexpr uint8_t BRIDGE_ERR_NO_ANSWER = 0xD3;  // asked, and the main board did not answer in time
constexpr uint8_t BRIDGE_ERR_NO_BRIDGE = 0xD4;  // the main board's firmware predates the bridge
constexpr uint8_t BRIDGE_ERR_UNTRUSTED = 0xD5;  // a change from a phone the machine does not trust
constexpr uint8_t BRIDGE_ERR_PROXIMITY = 0xD6;  // physical/wet action requires Bluetooth proximity

// What the faucet tells a phone about the bridge when the phone asks who the
// machine is. A faucet that predates it never sends one.
constexpr uint8_t BRIDGE_VERSION = 2;  // stamped settings GET / conditional SET

// ── The machine's record, an entry at a time ─────────────────────────────
// A phone names an entry by its number, or zero for the newest, and the main
// board answers with that entry exactly as machine_log::encode() lays it out,
// beside the number the next entry will be given — which is how a reader
// learns how far the record goes and walks back through it. An entry the ring
// no longer holds, or never held, answers with `seq` zero. The faucet carries
// it only for a phone the machine trusts: the record is when a household
// pours.
constexpr uint8_t MSG_LOG_READ = 0x76;  // LogReadPayload
constexpr uint8_t MSG_RESP_LOG = 0x77;  // LogEntryPayload

constexpr uint8_t LOG_ENTRY_BYTES = 32;  // machine_log::kEntryBytes; faucet_link.cpp holds them equal

struct __attribute__((packed)) LogReadPayload {
  uint32_t seq;      // the entry asked for; 0 for the newest
};

struct __attribute__((packed)) LogEntryPayload {
  uint32_t seq;      // the entry answered with; 0 when the ring does not hold the one asked for
  uint32_t nextSeq;  // the number the next entry will be given
  uint8_t  entry[LOG_ENTRY_BYTES];
};

static_assert(sizeof(LogEntryPayload) <= sizeof(StatusPayload),
              "a record answer must fit in the status reply buffer");

// ── Why there is no soda (0x78..) ─────────────────────────────────────────
// A refill that spends its pumping ceiling stands latched: the machine cannot tell a supply
// that is shut off from a line that has come off, so it stops until someone has looked.
// The main board names the reason and both glasses say it. The faucet's is told by
// MSG_NOTICE, absolute and on its heartbeat, and points at the machine. The machine's own
// display reads the same reason in the status it polls (StatusPayload::notice); it is where
// the looking is done, so it alone offers Try again, and MSG_REFILL_RETRY is what that
// sends.
//
// A carbonator that was drained and opened owes a sweep before its first fill: the lever at
// the faucet lets CO2 carry the tank's air out, and the main board counts it on the meter.
// The faucet's glass is where the hand is, so its notice carries how far the sweep has got
// and whether gas is moving now. The machine's own display sends the person to the faucet,
// and MSG_SWEEP_SKIP is its way to have the tank filled without a sweep.
//
// A machine that is to be moved is told so at its own display before the plug comes out
// (MSG_MOVE_BEGIN): the board cannot see a tank emptied with the power off. While it is
// moving it starts no refill and opens no pour, the faucet's glass says to hold the lever
// until nothing comes out, and MSG_MOVE_CANCEL calls it off. The power going is what ends
// it, and the board that starts next owes a sweep: the same first start as a new machine's.
constexpr uint8_t MSG_NOTICE       = 0x78;  // NoticePayload: main board → faucet
constexpr uint8_t MSG_REFILL_RETRY = 0x79;  // no payload: enclosure → main board, answered with StatusPayload
constexpr uint8_t MSG_SWEEP_SKIP   = 0x7A;  // no payload: enclosure → main board, answered with StatusPayload
constexpr uint8_t MSG_MOVE_BEGIN   = 0x7B;  // no payload: enclosure → main board, answered with StatusPayload
constexpr uint8_t MSG_MOVE_CANCEL  = 0x7C;  // no payload: enclosure → main board, answered with StatusPayload

constexpr uint8_t NOTICE_NONE        = 0;
constexpr uint8_t NOTICE_NO_WATER    = 1;  // a refill stands latched at its pumping ceiling
constexpr uint8_t NOTICE_SWEEP       = 2;  // the dry tank's air goes out at the faucet before its first fill
constexpr uint8_t NOTICE_SWEEP_DONE  = 3;  // that sweep has met its target: let go of the lever
constexpr uint8_t NOTICE_MOVE        = 4;  // the machine is moving: its tank is being emptied at the faucet
constexpr uint8_t NOTICE_LEAK        = 5;  // sump leak stick tripped — water shut off and latched
constexpr uint8_t NOTICE_REFILL_LEAK = 6;  // consecutive unexplained refills — carbonator refill locked out

constexpr uint8_t NOTICE_F_FLOWING = 1 << 0;  // NOTICE_SWEEP, NOTICE_MOVE: the meter is turning now
constexpr uint8_t NOTICE_F_BELOW   = 1 << 1;  // NOTICE_MOVE: the float has passed down through the low reed

// The kind comes first and a glass reads the bytes it knows, so a reason that needs more
// than its name appends them. A glass takes bytes that do not arrive as zero.
struct __attribute__((packed)) NoticePayload {
  uint8_t kind;      // NOTICE_*
  uint8_t progress;  // NOTICE_SWEEP: percent of the sweep counted
  uint8_t flags;     // NOTICE_F_*
};

constexpr uint8_t NOTICE_CORE_BYTES = 1;   // the kind
static_assert(sizeof(NoticePayload) == 3, "notice wire layout drift");

// ── Ratio, open on both glasses (0x7D..) ──────────────────────────────────
// While the machine display has a flavor's Ratio page up, the faucet shows that flavor's ratio
// with More flavor and Lighter. The machine display names one visit to the page with a token,
// states it on its poll for as long as the page stands, and closes it when the page goes; the
// main board holds the visit open for a lease after each statement (ratio_session_policy.h).
// The answer, and on J3 every change and a heartbeat, is the state as it stands, with both
// ratios. The faucet only reads it.
constexpr uint8_t MSG_RATIO_SESSION_SET  = 0x7D;  // RatioSessionRequestPayload
constexpr uint8_t MSG_RESP_RATIO_SESSION = 0x7E;  // RatioSessionStatePayload

constexpr uint8_t RATIO_SESSION_OPEN  = 0;  // open this visit, or keep it open
constexpr uint8_t RATIO_SESSION_CLOSE = 1;

struct __attribute__((packed)) RatioSessionRequestPayload {
  uint8_t  action;   // RATIO_SESSION_*
  uint8_t  channel;  // PUMP_CHANNEL_*: the flavor the page is for
  uint32_t token;    // never 0: one visit to the page
};

struct __attribute__((packed)) RatioSessionStatePayload {
  uint8_t  open;      // 1 while the visit stands
  uint8_t  channel;   // the visit's flavor
  uint8_t  ratio[2];  // what each channel pours at
  uint32_t token;     // the visit; 0 while none has been stated since it closed
};

static_assert(sizeof(RatioSessionRequestPayload) == 6, "ratio session request wire layout drift");
static_assert(sizeof(RatioSessionStatePayload) == 8, "ratio session state wire layout drift");

// ── Home Wi-Fi ───────────────────────────────────────────────────────────
// The faucet display carries the 2.4 GHz radio in open air above the counter.
// The main board keeps the durable credentials in NVS, caches radio state and
// scan results, and bridges J9 (enclosure Settings UI) to J3 (faucet radio).
constexpr uint8_t MSG_WIFI_STATUS_REQ     = 0x7F;  // empty: request WifiStatusPayload
constexpr uint8_t MSG_RESP_WIFI_STATUS    = 0x80;  // WifiStatusPayload
constexpr uint8_t MSG_WIFI_SCAN_REQ       = 0x81;  // empty: start fresh 2.4 GHz scan
constexpr uint8_t MSG_WIFI_SCAN_GET       = 0x82;  // WifiScanGetPayload: fetch scan item i
constexpr uint8_t MSG_RESP_WIFI_SCAN_ITEM = 0x83;  // WifiScanItemPayload
constexpr uint8_t MSG_WIFI_CONNECT        = 0x84;  // WifiConnectPayload
constexpr uint8_t MSG_WIFI_FORGET         = 0x85;  // WifiForgetPayload

constexpr uint8_t WIFI_SSID_MAX = 32;
constexpr uint8_t WIFI_PASS_MAX = 63;
constexpr uint8_t WIFI_SCAN_MAX = 8;

constexpr uint8_t WIFI_STATE_OFF        = 0;  // unconfigured / radio powered off
constexpr uint8_t WIFI_STATE_CONNECTING = 1;  // associating or waiting for DHCP
constexpr uint8_t WIFI_STATE_CONNECTED  = 2;  // associated with IPv4 address
constexpr uint8_t WIFI_STATE_FAILED     = 3;  // attempt failed (see err)
constexpr uint8_t WIFI_STATE_SUSPENDED  = 4;  // paused briefly for custom-image relay

constexpr uint8_t WIFI_ERR_NONE           = 0;
constexpr uint8_t WIFI_ERR_WRONG_PASSWORD = 1;
constexpr uint8_t WIFI_ERR_NOT_FOUND      = 2;
constexpr uint8_t WIFI_ERR_NO_IP          = 3;
constexpr uint8_t WIFI_ERR_UNSUPPORTED    = 4;
constexpr uint8_t WIFI_ERR_JOIN_FAILED    = 5;
constexpr uint8_t WIFI_ERR_NO_RADIO       = 6;  // faucet display offline on J3
constexpr uint8_t WIFI_ERR_BUSY           = 7;  // radio busy with picture transfer

constexpr uint8_t WIFI_SEC_OPEN       = 0;
constexpr uint8_t WIFI_SEC_PSK        = 1;  // WPA / WPA2 / WPA3-PSK
constexpr uint8_t WIFI_SEC_ENTERPRISE = 2;  // 802.1X enterprise (unsupported)

constexpr uint8_t WIFI_ST_F_RADIO_UP    = 1 << 0;  // faucet radio reachable on J3
constexpr uint8_t WIFI_ST_F_CONFIGURED  = 1 << 1;  // main board holds saved credentials
constexpr uint8_t WIFI_ST_F_SCANNING    = 1 << 2;  // 2.4 GHz scan running
constexpr uint8_t WIFI_ST_F_RECONNECT   = 1 << 3;  // auto-reconnecting saved network
constexpr uint8_t WIFI_ST_F_STORAGE_ERR = 1 << 4;  // main board NVS write failed

constexpr uint8_t WIFI_CONN_F_AUTO = 1 << 0;  // silent boot/reconnect push from main board

constexpr uint8_t WIFI_FORGET_ALL         = 0;  // clear saved creds & power off Wi-Fi
constexpr uint8_t WIFI_FORGET_CANCEL_ONLY = 1;  // cancel active attempt; restore saved if any

struct __attribute__((packed)) WifiStatusPayload {
  uint8_t  state;                     // WIFI_STATE_*
  uint8_t  err;                       // WIFI_ERR_*
  uint8_t  flags;                     // WIFI_ST_F_*
  int8_t   rssi;                      // dBm when connected, else 0
  uint8_t  channel;                   // 1..14 when connected, else 0
  uint8_t  scanGen;                   // increments on each completed scan
  uint8_t  scanCount;                 // 0..WIFI_SCAN_MAX valid items for scanGen
  uint8_t  reserved;
  uint32_t ip;                        // IPv4 address (network order, as IPAddress uint32_t)
  uint32_t attemptToken;              // echoes WifiConnectPayload::token
  char     ssid[WIFI_SSID_MAX + 1];   // active/connected/saved SSID, NUL-terminated
};

struct __attribute__((packed)) WifiScanGetPayload {
  uint8_t index;
};

struct __attribute__((packed)) WifiScanItemPayload {
  uint8_t scanGen;
  uint8_t index;
  uint8_t count;
  uint8_t auth;                       // WIFI_SEC_*
  int8_t  rssi;
  uint8_t channel;
  char    ssid[WIFI_SSID_MAX + 1];    // NUL-terminated
};

struct __attribute__((packed)) WifiConnectPayload {
  uint32_t token;                     // non-zero user attempt id; 0 for silent auto-connect
  uint8_t  flags;                     // WIFI_CONN_F_*
  uint8_t  reserved[3];
  char     ssid[WIFI_SSID_MAX + 1];   // NUL-terminated
  char     pass[WIFI_PASS_MAX + 1];   // NUL-terminated (empty for open networks)
};

struct __attribute__((packed)) WifiForgetPayload {
  uint8_t mode;                       // WIFI_FORGET_*
};

static_assert(sizeof(WifiStatusPayload) == 49, "wifi status wire layout drift");
static_assert(sizeof(WifiScanGetPayload) == 1, "wifi scan get wire layout drift");
static_assert(sizeof(WifiScanItemPayload) == 39, "wifi scan item wire layout drift");
static_assert(sizeof(WifiConnectPayload) == 105, "wifi connect wire layout drift");
static_assert(sizeof(WifiForgetPayload) == 1, "wifi forget wire layout drift");

// ── Cloud relay, direct-to-machine OTA, alerts & RTC sync (0x86..) ────────
// The faucet display maintains an outbound TLS WebSocket to homesodamachine.com
// when home Wi-Fi is up. The main board pushes compact alert telemetry over J3,
// accepts civil local time updates for its DS3231 RTC, and relays direct-OTA
// commands/status between the enclosure Settings UI and the faucet.
constexpr uint8_t MSG_CLOUD_TELEMETRY  = 0x86;  // CloudTelemetryPayload: main → faucet
constexpr uint8_t MSG_RTC_SET          = 0x87;  // RtcSetPayload: faucet → main
constexpr uint8_t MSG_DIRECT_OTA_CMD   = 0x88;  // DirectOtaCmdPayload: enclosure → main → faucet
constexpr uint8_t MSG_DIRECT_OTA_STATE = 0x89;  // DirectOtaStatePayload: faucet → main → enclosure
constexpr uint8_t MSG_CLOUD_STATUS     = 0x8A;  // CloudStatusPayload: faucet → main → enclosure

constexpr uint8_t DIRECT_OTA_ACT_QUERY   = 0;
constexpr uint8_t DIRECT_OTA_ACT_CHECK   = 1;
constexpr uint8_t DIRECT_OTA_ACT_INSTALL = 2;

constexpr uint8_t DIRECT_OTA_MASK_SELF      = 1 << 0;  // appliance
constexpr uint8_t DIRECT_OTA_MASK_FAUCET    = 1 << 1;  // esp32s3_faucet
constexpr uint8_t DIRECT_OTA_MASK_ENCLOSURE = 1 << 2;  // esp32s3_front
constexpr uint8_t DIRECT_OTA_MASK_ART       = 1 << 3;  // enclosure art partition
constexpr uint8_t DIRECT_OTA_MASK_ALL       = 0x0F;

constexpr uint8_t DIRECT_OTA_PHASE_IDLE        = 0;
constexpr uint8_t DIRECT_OTA_PHASE_CHECKING    = 1;
constexpr uint8_t DIRECT_OTA_PHASE_DOWNLOADING = 2;
constexpr uint8_t DIRECT_OTA_PHASE_VERIFYING   = 3;
constexpr uint8_t DIRECT_OTA_PHASE_INSTALLING  = 4;
constexpr uint8_t DIRECT_OTA_PHASE_REBOOTING   = 5;
constexpr uint8_t DIRECT_OTA_PHASE_DONE        = 6;
constexpr uint8_t DIRECT_OTA_PHASE_FAILED      = 7;

constexpr uint8_t DIRECT_OTA_ERR_NONE          = 0;
constexpr uint8_t DIRECT_OTA_ERR_NO_WIFI       = 1;
constexpr uint8_t DIRECT_OTA_ERR_HTTP          = 2;
constexpr uint8_t DIRECT_OTA_ERR_VERIFY        = 3;
constexpr uint8_t DIRECT_OTA_ERR_BUSY          = 4;
constexpr uint8_t DIRECT_OTA_ERR_FLASH         = 5;
constexpr uint8_t DIRECT_OTA_ERR_UNTRUSTED     = 6;
constexpr uint8_t DIRECT_OTA_ERR_NO_MEM        = 7;
constexpr uint8_t DIRECT_OTA_ERR_MACHINE_BUSY  = 8;  // active pour or wet cycle in progress

constexpr uint8_t DIRECT_OTA_F_UPDATE_AVAIL = 1 << 0;
constexpr uint8_t DIRECT_OTA_F_CAPABLE      = 1 << 1;
constexpr uint8_t DIRECT_OTA_F_WIFI_UP      = 1 << 2;

constexpr uint8_t CLOUD_ST_F_CONNECTED    = 1 << 0;
constexpr uint8_t CLOUD_ST_F_UPDATE_AVAIL = 1 << 1;
constexpr uint8_t CLOUD_ST_F_RTC_SYNCED   = 1 << 2;
constexpr uint8_t CLOUD_ST_F_PROVISIONED  = 1 << 3;

constexpr uint8_t CLOUD_TEL_F_RTC_VALID     = 1 << 0;
constexpr uint8_t CLOUD_TEL_F_QUIET_NOW     = 1 << 1;
constexpr uint8_t CLOUD_TEL_F_IDLE_ASLEEP   = 1 << 2;
constexpr uint8_t CLOUD_TEL_F_FOAM_DEGRADED = 1 << 3;
constexpr uint8_t CLOUD_TEL_F_LEAK_FAULT    = 1 << 4;
constexpr uint8_t CLOUD_TEL_F_TUBE_WEAR_A   = 1 << 5;
constexpr uint8_t CLOUD_TEL_F_TUBE_WEAR_B   = 1 << 6;

struct __attribute__((packed)) CloudTelemetryPayload {
  uint8_t  statusFlags;      // STATUS_F_*
  uint8_t  refillState;      // RefillState (0..4)
  uint8_t  coldState;        // ColdState (0..4)
  uint8_t  notice;           // NOTICE_*
  int16_t  tankCx10;         // tenths °C, TEMP_UNREAD if unavailable
  uint16_t startupCoolingS;  // 0 once cooled
  uint8_t  level[2];         // 0..4 or LEVEL_UNKNOWN
  uint8_t  levelFlags;       // LEVEL_F_*
  uint8_t  rtcFlags;         // CLOUD_TEL_F_*
};

struct __attribute__((packed)) RtcSetPayload {
  uint16_t year;    // full year, e.g. 2026
  uint8_t  month;   // 1..12
  uint8_t  day;     // 1..31
  uint8_t  hour;    // 0..23 (local civil time)
  uint8_t  minute;  // 0..59
  uint8_t  second;  // 0..59
  uint8_t  reserved;
};

struct __attribute__((packed)) DirectOtaCmdPayload {
  uint8_t action;      // DIRECT_OTA_ACT_*
  uint8_t targetMask;  // DIRECT_OTA_MASK_*
};

struct __attribute__((packed)) DirectOtaStatePayload {
  uint8_t  phase;             // DIRECT_OTA_PHASE_*
  uint8_t  target;            // OTA_TGT_*
  uint8_t  kind;              // OTA_KIND_*
  uint8_t  percent;           // 0..100
  uint8_t  stepDone;
  uint8_t  stepTotal;
  uint8_t  err;               // DIRECT_OTA_ERR_*
  uint8_t  flags;             // DIRECT_OTA_F_*
  uint32_t bytesDone;         // LE
  char     availVersion[20];  // NUL-terminated short version string when available
};

struct __attribute__((packed)) CloudStatusPayload {
  uint8_t flags;         // CLOUD_ST_F_*
  uint8_t activePhones;  // currently open cloud sessions
  uint8_t reserved[2];
};

static_assert(sizeof(CloudTelemetryPayload) == 12, "cloud telemetry wire layout drift");
static_assert(sizeof(RtcSetPayload) == 8, "rtc set wire layout drift");
static_assert(sizeof(DirectOtaCmdPayload) == 2, "direct ota cmd wire layout drift");
static_assert(sizeof(DirectOtaStatePayload) == 32, "direct ota state wire layout drift");
static_assert(sizeof(CloudStatusPayload) == 4, "cloud status wire layout drift");

// ── Sump leak, unexplained refill & cold-core foam health (0x8B..) ───────
// The main board owns HSM-0589 sump leak sensing, unexplained-refill lockout,
// and passive cold-core foam health. The enclosure polls ProtectionPayload on
// J9 and sends MSG_LEAK_CLEAR when the operator silences the alarm or resets
// a latched fault.
constexpr uint8_t MSG_PROTECTION_REQ  = 0x8B;  // empty: answer with ProtectionPayload
constexpr uint8_t MSG_RESP_PROTECTION = 0x8C;  // ProtectionPayload
constexpr uint8_t MSG_LEAK_CLEAR      = 0x8D;  // LeakClearPayload: answered with ProtectionPayload

// Mirrors machine_policy::LeakState
constexpr uint8_t LEAK_ST_UNKNOWN      = 0;
constexpr uint8_t LEAK_ST_DRY          = 1;
constexpr uint8_t LEAK_ST_LEAK         = 2;
constexpr uint8_t LEAK_ST_DEEP_FLOOD   = 3;
constexpr uint8_t LEAK_ST_SENSOR_FAULT = 4;

// Mirrors machine_policy::FoamStatus
constexpr uint8_t FOAM_ST_CALIBRATING  = 0;
constexpr uint8_t FOAM_ST_HEALTHY      = 1;
constexpr uint8_t FOAM_ST_DEGRADED     = 2;

constexpr uint8_t PROT_F_LEAK_LATCHED   = 1 << 0;  // sump leak latched (V-K & valves locked)
constexpr uint8_t PROT_F_LEAK_LIVE_DRY  = 1 << 1;  // sump stick currently reads dry
constexpr uint8_t PROT_F_LEAK_SILENCED  = 1 << 2;  // sump leak buzzer silenced by operator
constexpr uint8_t PROT_F_REFILL_LOCKED  = 1 << 3;  // unexplained-refill lockout latched
constexpr uint8_t PROT_F_LEAK_SIM       = 1 << 4;  // sump stick reading simulated from console
constexpr uint8_t PROT_F_FOAM_SIM       = 1 << 5;  // foam health state simulated from console
constexpr uint8_t PROT_F_FOAM_TRACKING  = 1 << 6;  // quiet idle warm-up cycle in progress
constexpr uint8_t PROT_F_REFILL_ARMED   = 1 << 7;  // unexplained-refill watch armed since last CHI

constexpr uint8_t LEAK_ACT_CLEAR_SUMP   = 0;  // clear latched sump leak (requires live dry)
constexpr uint8_t LEAK_ACT_SILENCE      = 1;  // silence latched sump leak buzzer (keeps latch)
constexpr uint8_t LEAK_ACT_CLEAR_REFILL = 2;  // clear unexplained-refill lockout

struct __attribute__((packed)) LeakClearPayload {
  uint8_t action;  // LEAK_ACT_*
};

struct __attribute__((packed)) ProtectionPayload {
  uint8_t  leakState;           // LEAK_ST_*
  uint8_t  flags;               // PROT_F_*
  uint16_t leakRatioX1000;      // f_sense / f_ref * 1000; 0 if unread
  uint32_t leakRefHz;           // U1B reference frequency (SEL=LOW)
  uint32_t leakSenseHz;         // U1A sense frequency (SEL=HIGH)
  uint8_t  unexplainedCount;    // consecutive unexplained refills since last normal dispense
  uint8_t  foamStatus;          // FOAM_ST_*
  uint16_t dispensedMl;         // flow-meter dispense volume since last CHI refill (capped 65535)
  uint16_t foamBaselineX100;    // calibrated baseline warm-up rate (C/hr * 100)
  uint16_t foamCurrentX100;     // rolling average warm-up rate (C/hr * 100)
  uint16_t foamRatioX100;       // current / baseline * 100
  uint16_t foamSamples;         // completed clean idle warm-up cycles
  uint16_t foamLastOffMin;      // last clean idle off-time in minutes (capped 65535)
};

static_assert(sizeof(LeakClearPayload) == 1, "leak clear wire layout drift");
static_assert(sizeof(ProtectionPayload) == 26, "protection wire layout drift");
static_assert(sizeof(ProtectionPayload) <= sizeof(StatusPayload),
              "protection answer must fit in the status reply buffer");

// ── Trusted phone list/revoke, factory reset & direct OTA metadata (0x8E..) ─
constexpr uint8_t MSG_TRUST_LIST_REQ    = 0x8E;  // TrustListReqPayload: enclosure → main → faucet
constexpr uint8_t MSG_RESP_TRUST_LIST   = 0x8F;  // TrustListRespPayload: faucet → main → enclosure
constexpr uint8_t MSG_TRUST_REVOKE_ONE  = 0x90;  // TrustRevokeOnePayload: enclosure → main → faucet
constexpr uint8_t MSG_FACTORY_RESET     = 0x91;  // FactoryResetPayload: enclosure/faucet ↔ main board
constexpr uint8_t MSG_FACTORY_RESET_ACK = 0x92;  // FactoryResetAckPayload: faucet → main board
constexpr uint8_t MSG_DIRECT_OTA_INFO   = 0x93;  // DirectOtaInfoPayload: faucet → main → enclosure
constexpr uint8_t MSG_CLOUD_ID_QUERY    = 0x94;  // no payload: main → faucet
constexpr uint8_t MSG_CLOUD_CERT_SET    = 0x95;  // CloudCertSetPayload: main → faucet
constexpr uint8_t MSG_RESP_CLOUD_ID     = 0x96;  // CloudIdRespPayload: faucet → main

constexpr uint8_t CLOUD_ID_F_KEY_READY     = 1 << 0;
constexpr uint8_t CLOUD_ID_F_CERT_VALID    = 1 << 1;
constexpr uint8_t CLOUD_ID_F_CERT_REJECTED = 1 << 2;

constexpr uint32_t FACTORY_RESET_MAGIC  = 0x54535246u;  // "FRST" LE
constexpr uint8_t  TRUST_NAME_MAX       = 20;
constexpr uint8_t  TRUST_LIST_PAGE_MAX  = 3;
constexpr uint8_t  TRUST_ENTRY_F_HAS_KEY = 1 << 0;

struct __attribute__((packed)) TrustListReqPayload {
  uint8_t offset;  // 0-based entry offset
};

struct __attribute__((packed)) TrustListEntry {
  uint8_t index;                 // 0..TRUST_MAX-1
  uint8_t flags;                 // TRUST_ENTRY_F_*
  uint8_t keyId[8];              // 0s when BLE-only
  char    name[TRUST_NAME_MAX];  // NUL-padded UTF-8 ("" if unnamed)
};

struct __attribute__((packed)) TrustListRespPayload {
  uint8_t        total;
  uint8_t        offset;
  uint8_t        count;          // 0..TRUST_LIST_PAGE_MAX
  TrustListEntry entries[TRUST_LIST_PAGE_MAX];
};

struct __attribute__((packed)) TrustRevokeOnePayload {
  uint8_t index;                 // 0..TRUST_MAX-1 (fallback when keyId all zero)
  uint8_t keyId[8];              // preferred match when non-zero
};

struct __attribute__((packed)) FactoryResetPayload {
  uint32_t magic;                // FACTORY_RESET_MAGIC
};

struct __attribute__((packed)) FactoryResetAckPayload {
  uint8_t stage;                 // 0 = faucet done (cloud reset acked or queued via prevtok)
  uint8_t ok;                    // 1 = success
};

struct __attribute__((packed)) DirectOtaInfoPayload {
  uint16_t estSeconds;           // rough total duration for pending update (0 if unknown)
  uint8_t  autoUpdate;           // mirrored SETTING_AUTO_UPDATE (0/1)
  uint8_t  reserved;
  char     summary[72];          // NUL-terminated short plain-English release note summary
};

struct __attribute__((packed)) CloudCertSetPayload {
  uint8_t cert[64];              // Ed25519 CA signature over "hsm-device-v1:<64-lower-hex-devPub>"
};

struct __attribute__((packed)) CloudIdRespPayload {
  uint8_t flags;                 // CLOUD_ID_F_*
  uint8_t devPub[32];            // persistent per-unit Ed25519 public key
};

static_assert(sizeof(TrustListReqPayload) == 1, "trust list req wire layout drift");
static_assert(sizeof(TrustListEntry) == 30, "trust list entry wire layout drift");
static_assert(sizeof(TrustListRespPayload) == 93, "trust list resp wire layout drift");
static_assert(sizeof(TrustRevokeOnePayload) == 9, "trust revoke one wire layout drift");
static_assert(sizeof(FactoryResetPayload) == 4, "factory reset wire layout drift");
static_assert(sizeof(FactoryResetAckPayload) == 2, "factory reset ack wire layout drift");
static_assert(sizeof(DirectOtaInfoPayload) == 76, "direct ota info wire layout drift");
static_assert(sizeof(CloudCertSetPayload) == 64, "cloud cert set wire layout drift");
static_assert(sizeof(CloudIdRespPayload) == 33, "cloud id resp wire layout drift");

// ── The radio bench ──────────────────────────────────────────────────────
// The enclosure display raises the access point and sinks the bytes; the
// faucet joins it and sends them. Both ends carry the same credentials rather
// than being told them, so a bench run is two independent commands and no
// handshake between them.
#define WIFI_BENCH_SSID "hsm-bench"
#define WIFI_BENCH_PSK  "carbonated"

// The SoftAP is always 192.168.4.1 and hands out .2 upward, so the sender
// needs no address from anyone.
constexpr uint16_t WIFI_BENCH_PORT    = 5001;
constexpr uint8_t  WIFI_BENCH_CHANNEL = 6;

struct __attribute__((packed)) WifiApPayload {
  uint8_t on;
  uint8_t channel;
};

struct __attribute__((packed)) WifiApStatePayload {
  uint8_t  up;
  uint8_t  clients;
  uint8_t  channel;
  uint32_t ip;       // the AP's own address, network order as WiFi reports it
  uint32_t bytes;    // what the sink took on the last connection
  uint32_t ms;       // first byte to last, on that connection
};

struct __attribute__((packed)) WifiPushPayload {
  uint32_t bytes;
  uint8_t  channel;
  uint8_t  flags;    // WIFI_PUSH_F_*
};

// Both radios on the faucet are one antenna. Advertising through a transfer is
// the honest case — the phone is what put the image there — but what it costs
// is only visible against a run with BLE out of the way.
constexpr uint8_t WIFI_PUSH_F_QUIET_BLE = 1 << 0;

// joinMs is association and DHCP; xferMs is first byte written to last ack.
// They are separate because only one of them is per-image: a machine that
// keeps the link up between images pays joinMs once.
struct __attribute__((packed)) WifiPushResultPayload {
  uint8_t  ok;
  uint8_t  err;      // WIFI_BENCH_ERR_*
  int8_t   rssi;
  uint8_t  channel;
  uint32_t bytes;
  uint32_t joinMs;
  uint32_t connectMs;
  uint32_t xferMs;
};

// What opens a picture on the enclosure's socket. The bench sends bytes with
// no header and is counted and dropped; this magic is what tells a real
// picture from that, on a link that carries both.
constexpr uint32_t IMAGE_WIRE_MAGIC = 0x57474D49;  // 'IMGW'

struct __attribute__((packed)) ImageWireHeader {
  uint32_t magic;
  uint8_t  slot;
  uint8_t  reserved[3];
  uint32_t bytes;    // one whole bundle: every rendition, in order
  uint32_t crc32;
};

// THE SINK ANSWERS, AND THAT ANSWER IS WHAT ENDS THE CONNECTION. A close is not
// a delivery: the sender's last kilobytes are still in flight when it calls
// stop(), and the receiver's loop ends the moment the socket says closed — so a
// picture arrives a couple of kilobytes short of itself and is refused, with the
// sender reporting every byte written and the machine holding nothing.
//
//     pic slot 0 SHORT 166844/169632
//
// One byte back closes that: the receiver has counted the whole picture and
// written its header before it sends, and the sender does not close until it
// arrives. So "sent" and "kept" become the same claim rather than two that can
// disagree.
constexpr uint8_t IMAGE_WIRE_KEPT    = 0xA1;  // whole, and its header is written
constexpr uint8_t IMAGE_WIRE_SHORT   = 0xA2;  // the bytes stopped coming
constexpr uint8_t IMAGE_WIRE_REFUSED = 0xA3;  // not a picture this board can hold

struct __attribute__((packed)) ImageSlotPayload {
  uint8_t slot;
};

// WHAT EACH BOARD SAYS IT IS HOLDING, IN TERMS THE OTHER CAN BE COMPARED WITH.
// Both stores hold the same bundle byte for byte, so a slot's own crc32 is its
// identity on either board and `crc` is one number both ends can state. Equal
// is in sync; anything else is a difference the machine can act on without a
// person noticing it first.
struct __attribute__((packed)) ImagesPayload {
  uint8_t  board;        // OTA_TGT_*
  uint8_t  slots;        // custom slots this display keeps
  uint8_t  held;
  uint8_t  occupancy;    // bit per slot, low slot first
  uint32_t bundleBytes;  // what one picture costs on this board
  uint32_t crc[FLAVOR_ART_CUSTOM];
};

// Asking costs a frame; saying it out loud costs a console someone is reading.
// The reconcile asks often and quietly; a person asking wants the account.
struct __attribute__((packed)) ImagesQueryPayload {
  uint8_t verbose;
};

struct __attribute__((packed)) BenchBeginPayload {
  uint32_t bytes;
};

struct __attribute__((packed)) BenchResultPayload {
  uint32_t bytes;
  uint32_t ms;    // first byte to last, measured at the receiving end
};

constexpr uint16_t BENCH_CHUNK = 1024;

constexpr uint8_t WIFI_BENCH_ERR_NONE    = 0;
constexpr uint8_t WIFI_BENCH_ERR_JOIN    = 1;  // never associated or never got an address
constexpr uint8_t WIFI_BENCH_ERR_CONNECT = 2;  // associated, but the sink refused the socket
constexpr uint8_t WIFI_BENCH_ERR_WRITE   = 3;  // the socket died mid-transfer
constexpr uint8_t WIFI_BENCH_ERR_BUSY    = 4;  // a run is already in flight
constexpr uint8_t WIFI_BENCH_ERR_REFUSED = 5;  // every byte arrived and the sink kept none
constexpr uint8_t WIFI_BENCH_ERR_SILENT  = 6;  // the sink never said whether it kept it

// The most image bytes one OTA_DATA carries on each link. Both are 1 KB: J9's
// HDLC frame buffers are sized for it, and J3's TinyProto Fd fragments
// internally. A chunk is a round trip, so this is most of what a transfer's
// speed is made of.
constexpr uint16_t OTA_CHUNK_J9 = 1024;

// What one J9 frame can carry: the HDLC tx buffer less the type byte. Declared
// here beside the chunk that has to fit it; proto_link.h asserts its buffer is
// at least this, so raising one without the other does not compile.
constexpr uint16_t J9_MAX_PAYLOAD = 1151;
constexpr uint16_t OTA_CHUNK_J3 = 1024;

inline uint32_t uartCrc32Update(uint32_t prev, const uint8_t *data, size_t len) {
  uint32_t crc = ~prev;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t j = 0; j < 8; j++) {
      crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320 : crc >> 1;
    }
  }
  return ~crc;
}

// ════════════════════════════════════════════════════════════
//  Receive helpers — extract type and payload from frame
// ════════════════════════════════════════════════════════════

inline uint8_t msgType(const uint8_t *frame) { return frame[0]; }
inline const uint8_t *msgPayload(const uint8_t *frame) { return frame + 1; }
inline uint16_t msgPayloadLen(int frameLen) { return (frameLen > 1) ? frameLen - 1 : 0; }
