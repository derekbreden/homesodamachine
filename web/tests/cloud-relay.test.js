// Tests for the /ws/relay zero-knowledge binary relay, auth/TOFU pinning, multiplexing, timezone sync, and /ws coexistence.

import { test, before, after } from "node:test";
import assert from "node:assert/strict";
import crypto from "node:crypto";
import http from "node:http";
import express from "express";
import WebSocket from "ws";

import { start } from "../server.js";
import { createApnsClient } from "../lib/apns.js";
import { mountCloudPush } from "../lib/cloud-push.js";
import { mountCloudRelay } from "../lib/cloud-relay.js";

function randomHex(bytes) {
  return crypto.randomBytes(bytes).toString("hex");
}

function makeTestApns() {
  const { privateKey } = crypto.generateKeyPairSync("ec", { namedCurve: "prime256v1" });
  const keyP8 = privateKey.export({ type: "pkcs8", format: "pem" });
  const sent = [];
  const client = createApnsClient({
    keyP8,
    keyId: "RELAYKEY01",
    teamId: "T5WDQ2QJCS",
    bundleId: "com.derekbreden.SodaMachine",
    transport: async (req) => {
      sent.push(req);
      return { status: 200, reason: null, apnsId: "apns-relay-1" };
    },
  });
  return { client, sent };
}

// Buffered WS helper so messages arriving immediately on connect are never lost to listener timing.
function openWs(url) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(url);
    const queue = [];
    const waiters = [];
    let closedInfo = null;
    const closeWaiters = [];

    ws.on("message", (data, isBinary) => {
      const item = isBinary
        ? { binary: true, data: Buffer.from(data) }
        : { binary: false, data: JSON.parse(data.toString("utf8")) };
      if (waiters.length > 0) {
        waiters.shift().resolve(item);
      } else {
        queue.push(item);
      }
    });

    ws.on("close", (code, reasonBuf) => {
      closedInfo = { code, reason: reasonBuf.toString("utf8") };
      while (closeWaiters.length > 0) closeWaiters.shift()(closedInfo);
      while (waiters.length > 0) {
        waiters.shift().reject(new Error(`ws closed (${code}: ${closedInfo.reason})`));
      }
    });

    const handle = {
      ws,
      sendJson(obj) {
        ws.send(JSON.stringify(obj));
      },
      sendBinary(buf) {
        ws.send(buf, { binary: true });
      },
      nextMessage(timeoutMs = 2000) {
        if (queue.length > 0) return Promise.resolve(queue.shift());
        if (closedInfo) {
          return Promise.reject(new Error(`ws already closed (${closedInfo.code})`));
        }
        return new Promise((res, rej) => {
          const timer = setTimeout(() => {
            const idx = waiters.indexOf(entry);
            if (idx >= 0) waiters.splice(idx, 1);
            rej(new Error("timeout waiting for ws message"));
          }, timeoutMs);
          const entry = {
            resolve(v) { clearTimeout(timer); res(v); },
            reject(e) { clearTimeout(timer); rej(e); },
          };
          waiters.push(entry);
        });
      },
      waitClose(timeoutMs = 2000) {
        if (closedInfo) return Promise.resolve(closedInfo);
        return new Promise((res, rej) => {
          const timer = setTimeout(() => rej(new Error("timeout waiting for ws close")), timeoutMs);
          closeWaiters.push((info) => {
            clearTimeout(timer);
            res(info);
          });
        });
      },
      expectNoMessage(waitMs = 120) {
        if (queue.length > 0) {
          return Promise.reject(new Error(`unexpected queued message: ${JSON.stringify(queue[0])}`));
        }
        return new Promise((res, rej) => {
          const timer = setTimeout(() => {
            const idx = waiters.indexOf(entry);
            if (idx >= 0) waiters.splice(idx, 1);
            res();
          }, waitMs);
          const entry = {
            resolve(v) {
              clearTimeout(timer);
              rej(new Error(`unexpected message received: ${JSON.stringify(v)}`));
            },
            reject() {
              clearTimeout(timer);
              res();
            },
          };
          waiters.push(entry);
        });
      },
      async close() {
        if (ws.readyState === WebSocket.CLOSED) return;
        ws.close();
        await handle.waitClose().catch(() => {});
      },
    };

    ws.once("open", () => resolve(handle));
    ws.once("error", reject);
  });
}

let server;
let baseUrl;
let wsBase;
let apnsMock;

before(async () => {
  apnsMock = makeTestApns();
  const started = await start({ port: 0, apns: apnsMock.client });
  server = started.server;
  const { port } = server.address();
  baseUrl = `http://127.0.0.1:${port}`;
  wsBase = `ws://127.0.0.1:${port}`;
});

after(async () => {
  if (!server) return;
  server.closeAllConnections?.();
  await new Promise((resolve) => server.close(resolve));
});

test("coexistence: /ws serves viewer hello and unknown WS path returns 404", async () => {
  const viewer = await openWs(`${wsBase}/ws`);
  try {
    const msg = await viewer.nextMessage();
    assert.equal(msg.binary, false);
    assert.equal(msg.data.type, "hello");
    assert.equal(typeof msg.data.commit, "string");
  } finally {
    await viewer.close();
  }

  await assert.rejects(
    () => new Promise((resolve, reject) => {
      const bad = new WebSocket(`${wsBase}/ws/unknown`);
      bad.once("open", () => { bad.close(); resolve(); });
      bad.once("unexpected-response", (_req, res) => {
        reject(new Error(`HTTP ${res.statusCode}`));
      });
      bad.once("error", reject);
    }),
    /HTTP 404/,
  );
});

test("machine auth, TOFU token pinning, wrong-token rejection, and ping/pong", async () => {
  const unit = "7AFC20";
  const token = randomHex(32);
  const wrongToken = randomHex(32);

  // Invalid unit rejected with 4003
  const badUnitWs = await openWs(`${wsBase}/ws/relay`);
  badUnitWs.sendJson({ t: "auth", role: "machine", unit: "000000", token });
  const badErr = await badUnitWs.nextMessage();
  assert.deepEqual(badErr.data, { t: "err", code: "auth_failed" });
  const badClose = await badUnitWs.waitClose();
  assert.equal(badClose.code, 4003);

  // First connect pins token (TOFU)
  const machine = await openWs(`${wsBase}/ws/relay`);
  try {
    machine.sendJson({ t: "auth", role: "machine", unit, token, fw: "1.2.3", name: "Bar Tap" });
    const ok = await machine.nextMessage();
    assert.equal(ok.data.t, "ok");
    assert.equal(typeof ok.data.epoch, "number");
    assert.equal(ok.data.tzMin, null);

    // Health reflects online machine without leaking unit IDs
    const health = await fetch(`${baseUrl}/api/cloud/health`).then((r) => r.json());
    assert.equal(health.ok, true);
    assert.equal(health.machinesOnline, 1);
    assert.equal(health.phonesOnline, 0);
    assert.equal(health.apnsConfigured, true);
    assert.equal(JSON.stringify(health).includes(unit), false);

    // Second machine with wrong token rejected without displacing legitimate machine
    const attacker = await openWs(`${wsBase}/ws/relay`);
    attacker.sendJson({ t: "auth", role: "machine", unit, token: wrongToken });
    const atkErr = await attacker.nextMessage();
    assert.deepEqual(atkErr.data, { t: "err", code: "auth_failed" });
    assert.equal((await attacker.waitClose()).code, 4003);

    // Original machine still alive and responds to ping
    machine.sendJson({ t: "ping" });
    const pong = await machine.nextMessage();
    assert.equal(pong.data.t, "pong");
    assert.equal(typeof pong.data.epoch, "number");
    assert.equal(pong.data.tzMin, null);

    // Reconnect with same token (uppercase hex) replaces old socket with 4001
    const replacement = await openWs(`${wsBase}/ws/relay`);
    try {
      replacement.sendJson({ t: "auth", role: "machine", unit, token: token.toUpperCase(), fw: "1.2.4", name: "Bar Tap" });
      const repOk = await replacement.nextMessage();
      assert.equal(repOk.data.t, "ok");
      const oldClose = await machine.waitClose();
      assert.equal(oldClose.code, 4001);
    } finally {
      await replacement.close();
    }
  } finally {
    await machine.close();
  }
});

test("phone offline rejection, wrong-token rejection, and offline tzMin persistence", async () => {
  const unregisteredUnit = "AA11BB";
  const token = randomHex(32);
  const keyId = randomHex(8);

  // Unregistered unit -> machine_offline (4004)
  const pUnreg = await openWs(`${wsBase}/ws/relay`);
  pUnreg.sendJson({ t: "auth", role: "phone", unit: unregisteredUnit, token, keyId, tzMin: -300 });
  assert.deepEqual((await pUnreg.nextMessage()).data, { t: "err", code: "machine_offline" });
  assert.equal((await pUnreg.waitClose()).code, 4004);

  // Register a unit by connecting and then disconnecting the machine
  const unit = "BB22CC";
  const m1 = await openWs(`${wsBase}/ws/relay`);
  m1.sendJson({ t: "auth", role: "machine", unit, token, fw: "1.0.0", name: "Patio" });
  assert.equal((await m1.nextMessage()).data.t, "ok");
  await m1.close();

  // Wrong token on offline registered unit -> auth_failed (4003)
  const pWrong = await openWs(`${wsBase}/ws/relay`);
  pWrong.sendJson({ t: "auth", role: "phone", unit, token: randomHex(32), keyId, tzMin: -300 });
  assert.deepEqual((await pWrong.nextMessage()).data, { t: "err", code: "auth_failed" });
  assert.equal((await pWrong.waitClose()).code, 4003);

  // Right token on offline registered unit -> machine_offline (4004) AND saves tzMin
  const pOffline = await openWs(`${wsBase}/ws/relay`);
  pOffline.sendJson({ t: "auth", role: "phone", unit, token, keyId, tzMin: -300 });
  assert.deepEqual((await pOffline.nextMessage()).data, { t: "err", code: "machine_offline" });
  assert.equal((await pOffline.waitClose()).code, 4004);

  // When machine reconnects, it receives persisted tzMin: -300 in its ok frame
  const m2 = await openWs(`${wsBase}/ws/relay`);
  try {
    m2.sendJson({ t: "auth", role: "machine", unit, token, fw: "1.0.0", name: "Patio" });
    const ok = await m2.nextMessage();
    assert.equal(ok.data.t, "ok");
    assert.equal(ok.data.tzMin, -300);
  } finally {
    await m2.close();
  }
});

test("binary frame multiplexing for 1..3 concurrent phones, busy on 4th, close, and machine replacement", async () => {
  const unit = "CC33DD";
  const token = randomHex(32);

  const machine = await openWs(`${wsBase}/ws/relay`);
  machine.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.0.0", name: "Kitchen" });
  assert.equal((await machine.nextMessage()).data.t, "ok");

  const phones = [];
  try {
    // Connect 3 concurrent phones -> sids 1, 2, 3
    for (let expectedSid = 1; expectedSid <= 3; expectedSid++) {
      const p = await openWs(`${wsBase}/ws/relay`);
      p.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8) });
      const openFrame = await machine.nextMessage();
      assert.deepEqual(openFrame.data, { t: "open", sid: expectedSid });
      const okFrame = await p.nextMessage();
      assert.deepEqual(okFrame.data, { t: "ok", sid: expectedSid });
      phones.push(p);
    }

    const health = await fetch(`${baseUrl}/api/cloud/health`).then((r) => r.json());
    assert.equal(health.phonesOnline, 3);

    // 4th phone rejected with busy (4005)
    const p4 = await openWs(`${wsBase}/ws/relay`);
    p4.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8) });
    assert.deepEqual((await p4.nextMessage()).data, { t: "err", code: "busy" });
    assert.equal((await p4.waitClose()).code, 4005);

    // Each phone sends an opaque binary HSML payload; machine receives [sid, ...payload]
    const payloads = [
      Buffer.from([0x48, 0x53, 0x4d, 0x4c, 0x00, 0x01, 0xff, 0xfe]),
      Buffer.from([0x48, 0x53, 0x4d, 0x4c, 0x00, 0x02, 0xde, 0xad, 0xbe, 0xef]),
      Buffer.from([0x48, 0x53, 0x4d, 0x4c, 0x00, 0x03, 0x10, 0x20, 0x30]),
    ];
    for (let i = 0; i < 3; i++) {
      phones[i].sendBinary(payloads[i]);
      const rx = await machine.nextMessage();
      assert.equal(rx.binary, true);
      assert.equal(rx.data[0], i + 1);
      assert.deepEqual(rx.data.subarray(1), payloads[i]);
    }

    // Machine routes replies to individual sids without cross-talk
    const reply2 = Buffer.from([0x99, 0x88, 0x77, 0x00, 0xaa]);
    machine.sendBinary(Buffer.concat([Buffer.from([2]), reply2]));
    const p2Rx = await phones[1].nextMessage();
    assert.equal(p2Rx.binary, true);
    assert.deepEqual(p2Rx.data, reply2);
    await phones[0].expectNoMessage(60);
    await phones[2].expectNoMessage(60);

    // Phone 2 disconnects -> machine gets close(2), then new phone reuses sid 2
    await phones[1].close();
    assert.deepEqual((await machine.nextMessage()).data, { t: "close", sid: 2 });

    const p2New = await openWs(`${wsBase}/ws/relay`);
    p2New.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8) });
    assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 2 });
    assert.deepEqual((await p2New.nextMessage()).data, { t: "ok", sid: 2 });
    phones[1] = p2New;

    // Machine closes sid 3 explicitly -> phone 3 receives code 1000
    machine.sendJson({ t: "close", sid: 3 });
    assert.equal((await phones[2].waitClose()).code, 1000);

    // Oversized phone binary frame (> 8 KB) closed with 1009
    phones[1].sendBinary(Buffer.alloc(8 * 1024 + 1, 0x42));
    assert.equal((await phones[1].waitClose()).code, 1009);
    assert.deepEqual((await machine.nextMessage()).data, { t: "close", sid: 2 });

    // Machine reconnects with same token -> attached phone 1 closed with 4004 ("machine_reconnected")
    const machine2 = await openWs(`${wsBase}/ws/relay`);
    try {
      machine2.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.0.1", name: "Kitchen" });
      assert.equal((await machine2.nextMessage()).data.t, "ok");
      const p1Close = await phones[0].waitClose();
      assert.equal(p1Close.code, 4004);
      assert.equal(p1Close.reason, "machine_reconnected");
      assert.equal((await machine.waitClose()).code, 4001);

      // Attach a new phone then drop machine2 -> phone gets 4004 ("machine_offline")
      const pAfter = await openWs(`${wsBase}/ws/relay`);
      try {
        pAfter.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8) });
        assert.deepEqual((await machine2.nextMessage()).data, { t: "open", sid: 1 });
        assert.deepEqual((await pAfter.nextMessage()).data, { t: "ok", sid: 1 });
        await machine2.close();
        const dropClose = await pAfter.waitClose();
        assert.equal(dropClose.code, 4004);
        assert.equal(dropClose.reason, "machine_offline");
      } finally {
        await pAfter.close();
      }
    } finally {
      await machine2.close();
    }
  } finally {
    await Promise.all(phones.map((p) => p.close()));
    await machine.close();
  }
});

test("timezone sync push from phone WS auth and PUT /api/cloud/push, plus alert forwarding", async () => {
  const unit = "DD44EE";
  const token = randomHex(32);
  const keyId = randomHex(8);
  const deviceToken = randomHex(32);

  const machine = await openWs(`${wsBase}/ws/relay`);
  try {
    machine.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.1.0", name: "Basement Bar" });
    const ok = await machine.nextMessage();
    assert.equal(ok.data.tzMin, null);

    // Phone connects with tzMin -360 -> machine gets time frame before open
    const phone1 = await openWs(`${wsBase}/ws/relay`);
    try {
      phone1.sendJson({ t: "auth", role: "phone", unit, token, keyId, tzMin: -360 });
      const timeFrame = await machine.nextMessage();
      assert.equal(timeFrame.data.t, "time");
      assert.equal(timeFrame.data.tzMin, -360);
      assert.equal(typeof timeFrame.data.epoch, "number");
      assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
      assert.deepEqual((await phone1.nextMessage()).data, { t: "ok", sid: 1 });

      // Second phone with identical tzMin -360 does NOT trigger redundant time frame
      const phone2 = await openWs(`${wsBase}/ws/relay`);
      try {
        phone2.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8), tzMin: -360 });
        assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 2 });
        assert.deepEqual((await phone2.nextMessage()).data, { t: "ok", sid: 2 });
      } finally {
        await phone2.close();
        assert.deepEqual((await machine.nextMessage()).data, { t: "close", sid: 2 });
      }

      // PUT /api/cloud/push registers push subscription AND pushes changed tzMin -240 to live machine
      const putRes = await fetch(`${baseUrl}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({
          unit,
          token,
          keyId,
          deviceToken,
          enabled: true,
          lowFlavor: false,
          tzMin: -240,
          sandbox: false,
        }),
      });
      assert.equal(putRes.status, 200);
      const putBody = await putRes.json();
      assert.deepEqual(putBody, { ok: true, apnsConfigured: true });

      const pushedTime = await machine.nextMessage();
      assert.equal(pushedTime.data.t, "time");
      assert.equal(pushedTime.data.tzMin, -240);

      // Machine ping now reflects updated tzMin -240
      machine.sendJson({ t: "ping" });
      const pong = await machine.nextMessage();
      assert.equal(pong.data.t, "pong");
      assert.equal(pong.data.tzMin, -240);

      // Machine sends alert over WS -> dispatched to APNs with machine subtitle
      const beforeCount = apnsMock.sent.length;
      machine.sendJson({ t: "alert", code: "gas_alarm", active: true, name: "Basement Bar" });

      const deadline = Date.now() + 2000;
      while (apnsMock.sent.length === beforeCount && Date.now() < deadline) {
        await new Promise((r) => setTimeout(r, 15));
      }
      assert.equal(apnsMock.sent.length, beforeCount + 1);
      const delivered = apnsMock.sent.at(-1);
      assert.equal(delivered.deviceToken, deviceToken);
      assert.equal(delivered.payload.aps.alert.title, "Gas alarm");
      assert.equal(delivered.payload.aps.alert.subtitle, "Basement Bar");
      assert.equal(delivered.payload.aps.alert.body, "Check your soda machine now. Dispensing and cycles are paused.");
    } finally {
      await phone1.close();
    }
  } finally {
    await machine.close();
  }
});

test("auth timeout and non-auth initial frame close with 4000", async () => {
  const app = express();
  const httpServer = http.createServer(app);
  const cloudPush = mountCloudPush(app, { pool: null });
  const cloudRelay = mountCloudRelay(app, {
    server: httpServer,
    cloudPush,
    authTimeoutMs: 120,
  });
  httpServer.on("upgrade", (req, socket, head) => {
    cloudRelay.handleUpgrade(req, socket, head);
  });
  await new Promise((resolve) => httpServer.listen(0, resolve));
  const { port } = httpServer.address();

  try {
    // Silent connection times out with 4000
    const silent = await openWs(`ws://127.0.0.1:${port}/ws/relay`);
    assert.deepEqual((await silent.nextMessage()).data, { t: "err", code: "auth_timeout" });
    assert.equal((await silent.waitClose()).code, 4000);

    // Binary frame before auth rejected with 4000
    const binFirst = await openWs(`ws://127.0.0.1:${port}/ws/relay`);
    binFirst.sendBinary(Buffer.from([1, 2, 3]));
    assert.deepEqual((await binFirst.nextMessage()).data, { t: "err", code: "auth_required" });
    assert.equal((await binFirst.waitClose()).code, 4000);
  } finally {
    httpServer.closeAllConnections?.();
    await new Promise((resolve) => httpServer.close(resolve));
  }
});
