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

async function waitForCount(arr, expected, timeoutMs = 2000) {
  const deadline = Date.now() + timeoutMs;
  while (arr.length < expected && Date.now() < deadline) {
    await new Promise((r) => setTimeout(r, 10));
  }
}

test("online WS rekey and offline auth with prevToken rotate credentials and revoke phones/subs", async () => {
  const apns = makeTestApns();
  const started = await start({ port: 0, apns: apns.client });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5501";
    const token1 = randomHex(32);
    const token2 = randomHex(32);
    const token3 = randomHex(32);
    const keyA = randomHex(8);
    const keyB = randomHex(8);

    const machine = await openWs(wsUrl);
    try {
      machine.sendJson({ t: "auth", role: "machine", unit, token: token1, fw: "2.1.0", name: "Bar" });
      assert.equal((await machine.nextMessage()).data.t, "ok");

      // Register push subscriptions and connect two phones
      for (const k of [keyA, keyB]) {
        const r = await fetch(`${base}/api/cloud/push`, {
          method: "PUT",
          headers: { "content-type": "application/json" },
          body: JSON.stringify({ unit, token: token1, keyId: k, deviceToken: randomHex(32), enabled: true }),
        });
        assert.equal(r.status, 200);
      }
      assert.equal((await started.cloudPush.getSubscriptions(unit)).length, 2);

      const pA = await openWs(wsUrl);
      const pB = await openWs(wsUrl);
      try {
        pA.sendJson({ t: "auth", role: "phone", unit, token: token1, keyId: keyA });
        assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
        assert.deepEqual((await pA.nextMessage()).data, { t: "ok", sid: 1 });

        pB.sendJson({ t: "auth", role: "phone", unit, token: token1, keyId: keyB });
        assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 2 });
        assert.deepEqual((await pB.nextMessage()).data, { t: "ok", sid: 2 });

        // Invalid newToken returns err without disconnecting machine
        machine.sendJson({ t: "rekey", newToken: "not-hex" });
        assert.deepEqual((await machine.nextMessage()).data, { t: "err", code: "invalid_token" });

        // Online rekey rotates token, disconnects all phones with 4003 "rekeyed", wipes subs
        machine.sendJson({ t: "rekey", newToken: token2 });
        assert.deepEqual((await machine.nextMessage()).data, { t: "rekey_ok" });

        const [closeA, closeB] = await Promise.all([pA.waitClose(), pB.waitClose()]);
        assert.equal(closeA.code, 4003);
        assert.equal(closeA.reason, "rekeyed");
        assert.equal(closeB.code, 4003);
        assert.equal(closeB.reason, "rekeyed");
        assert.equal((await started.cloudPush.getSubscriptions(unit)).length, 0);

        // Old token rejected for phone; new token2 accepted
        const oldPhone = await openWs(wsUrl);
        oldPhone.sendJson({ t: "auth", role: "phone", unit, token: token1, keyId: keyA });
        assert.deepEqual((await oldPhone.nextMessage()).data, { t: "err", code: "auth_failed" });
        assert.equal((await oldPhone.waitClose()).code, 4003);

        const newPhone = await openWs(wsUrl);
        try {
          newPhone.sendJson({ t: "auth", role: "phone", unit, token: token2, keyId: keyA });
          assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
          assert.deepEqual((await newPhone.nextMessage()).data, { t: "ok", sid: 1 });
        } finally {
          await newPhone.close();
          assert.deepEqual((await machine.nextMessage()).data, { t: "close", sid: 1 });
        }
      } finally {
        await Promise.all([pA.close(), pB.close()]);
      }
    } finally {
      await machine.close();
    }

    // Add a push sub under token2, then perform offline rekey via auth.prevToken
    await fetch(`${base}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token: token2, keyId: keyA, deviceToken: randomHex(32), enabled: true }),
    });
    assert.equal((await started.cloudPush.getSubscriptions(unit)).length, 1);

    // Wrong prevToken + unknown token rejected with 4003
    const badOffline = await openWs(wsUrl);
    badOffline.sendJson({ t: "auth", role: "machine", unit, token: token3, prevToken: randomHex(32) });
    assert.deepEqual((await badOffline.nextMessage()).data, { t: "err", code: "auth_failed" });
    assert.equal((await badOffline.waitClose()).code, 4003);

    // Valid offline rekey via prevToken rotates to token3, wipes subs, returns rekeyed: true
    const mRekey = await openWs(wsUrl);
    try {
      mRekey.sendJson({
        t: "auth",
        role: "machine",
        unit,
        token: token3,
        prevToken: token2,
        fw: "2.2.0",
        name: "Bar",
        flavorNames: ["Diet Dew", "Cola"],
      });
      const ok = await mRekey.nextMessage();
      assert.equal(ok.data.t, "ok");
      assert.equal(ok.data.rekeyed, true);
      assert.equal((await started.cloudPush.getSubscriptions(unit)).length, 0);
      assert.equal((await started.cloudPush.verifyRegisteredMachine(unit, token2)).status, "mismatch");
      assert.equal((await started.cloudPush.verifyRegisteredMachine(unit, token3)).status, "matched");
    } finally {
      await mRekey.close();
    }

    // Retry with same (token3, prevToken: token2) stays idempotent so faucet clears prevToken
    const mRetry = await openWs(wsUrl);
    try {
      mRetry.sendJson({ t: "auth", role: "machine", unit, token: token3, prevToken: token2 });
      const okRetry = await mRetry.nextMessage();
      assert.equal(okRetry.data.t, "ok");
      assert.equal(okRetry.data.rekeyed, true);
    } finally {
      await mRetry.close();
    }
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }
});

test("revoke_phone closes matching active phone and deletes only its push subscription", async () => {
  const apns = makeTestApns();
  const started = await start({ port: 0, apns: apns.client });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5502";
    const token = randomHex(32);
    const keyA = randomHex(8);
    const keyB = randomHex(8);
    const devA = randomHex(32);
    const devB = randomHex(32);

    const machine = await openWs(wsUrl);
    const pA = await openWs(wsUrl);
    const pB = await openWs(wsUrl);
    try {
      machine.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.2.0", name: "Kitchen" });
      assert.equal((await machine.nextMessage()).data.t, "ok");

      for (const [k, d] of [[keyA, devA], [keyB, devB]]) {
        const r = await fetch(`${base}/api/cloud/push`, {
          method: "PUT",
          headers: { "content-type": "application/json" },
          body: JSON.stringify({ unit, token, keyId: k, deviceToken: d, enabled: true }),
        });
        assert.equal(r.status, 200);
      }

      pA.sendJson({ t: "auth", role: "phone", unit, token, keyId: keyA });
      assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
      assert.deepEqual((await pA.nextMessage()).data, { t: "ok", sid: 1 });

      pB.sendJson({ t: "auth", role: "phone", unit, token, keyId: keyB });
      assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 2 });
      assert.deepEqual((await pB.nextMessage()).data, { t: "ok", sid: 2 });

      // Invalid keyId returns error without dropping machine
      machine.sendJson({ t: "revoke_phone", keyId: "bad" });
      assert.deepEqual((await machine.nextMessage()).data, { t: "err", code: "invalid_key_id" });

      // Revoke phone A (uppercase hex tests normalization)
      machine.sendJson({ t: "revoke_phone", keyId: keyA.toUpperCase() });
      assert.deepEqual((await machine.nextMessage()).data, { t: "close", sid: 1 });
      assert.deepEqual((await machine.nextMessage()).data, { t: "revoke_ok", keyId: keyA });

      const closeA = await pA.waitClose();
      assert.equal(closeA.code, 4003);
      assert.equal(closeA.reason, "revoked");

      // Only keyB's push subscription remains
      const subs = await started.cloudPush.getSubscriptions(unit);
      assert.deepEqual(subs.map((s) => s.keyId), [keyB]);

      // Phone B stays connected and can relay binary frames
      const pingBuf = Buffer.from([0x01, 0x02, 0x03, 0x04]);
      pB.sendBinary(pingBuf);
      const rx = await machine.nextMessage();
      assert.equal(rx.binary, true);
      assert.equal(rx.data[0], 2);
      assert.deepEqual(rx.data.subarray(1), pingBuf);
    } finally {
      await Promise.all([pA.close(), pB.close(), machine.close()]);
    }
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }
});

test("factory_reset deletes machine and subs, disconnects phones with 4003, and suppresses offline alert", async () => {
  const apns = makeTestApns();
  const started = await start({
    port: 0,
    apns: apns.client,
    offlineAlertDelayMs: 50,
    restartGraceMs: 0,
  });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5503";
    const token1 = randomHex(32);
    const token2 = randomHex(32);

    const machine = await openWs(wsUrl);
    const phone = await openWs(wsUrl);
    try {
      machine.sendJson({ t: "auth", role: "machine", unit, token: token1, fw: "2.2.0", name: "Workshop" });
      assert.equal((await machine.nextMessage()).data.t, "ok");

      await fetch(`${base}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token: token1, keyId: randomHex(8), deviceToken: randomHex(32), enabled: true }),
      });

      phone.sendJson({ t: "auth", role: "phone", unit, token: token1, keyId: randomHex(8) });
      assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
      assert.deepEqual((await phone.nextMessage()).data, { t: "ok", sid: 1 });

      machine.sendJson({ t: "factory_reset" });
      assert.deepEqual((await machine.nextMessage()).data, { t: "factory_reset_ok" });

      const [mClose, pClose] = await Promise.all([machine.waitClose(), phone.waitClose()]);
      assert.equal(mClose.code, 1000);
      assert.equal(mClose.reason, "factory_reset");
      assert.equal(pClose.code, 4003);
      assert.equal(pClose.reason, "factory_reset");

      assert.equal((await started.cloudPush.verifyRegisteredMachine(unit, token1)).status, "not_found");
      assert.equal((await started.cloudPush.getSubscriptions(unit)).length, 0);

      // Wait past offlineAlertDelayMs -> no machine_offline alert sent
      await new Promise((r) => setTimeout(r, 120));
      assert.equal(apns.sent.length, 0);

      // Unit can TOFU-register cleanly with a brand-new token
      const mFresh = await openWs(wsUrl);
      try {
        mFresh.sendJson({ t: "auth", role: "machine", unit, token: token2, fw: "2.2.0", name: "Fresh" });
        assert.equal((await mFresh.nextMessage()).data.t, "ok");
      } finally {
        await mFresh.close();
      }
    } finally {
      await Promise.all([phone.close(), machine.close()]);
    }
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }
});

test("machine_offline alert fires after delay, cancels on reconnect, and respects restartGraceMs", async () => {
  const apns = makeTestApns();
  const started = await start({
    port: 0,
    apns: apns.client,
    offlineAlertDelayMs: 60,
    restartGraceMs: 0,
  });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5504";
    const token = randomHex(32);
    const devTok = randomHex(32);

    // 1. Disconnect then reconnect before offlineAlertDelayMs -> canceled, no alert
    const m1 = await openWs(wsUrl);
    m1.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.2.0", name: "Garage Tap" });
    assert.equal((await m1.nextMessage()).data.t, "ok");
    await fetch(`${base}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: randomHex(8), deviceToken: devTok, enabled: true }),
    });
    await m1.close();

    await new Promise((r) => setTimeout(r, 20));
    const m2 = await openWs(wsUrl);
    m2.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.2.0", name: "Garage Tap" });
    assert.equal((await m2.nextMessage()).data.t, "ok");

    await new Promise((r) => setTimeout(r, 90));
    assert.equal(apns.sent.length, 0);

    // 2. Disconnect and stay offline -> alert fires
    await m2.close();
    await waitForCount(apns.sent, 1, 1000);
    assert.equal(apns.sent.length, 1);
    assert.equal(apns.sent[0].payload.code, "machine_offline");
    assert.equal(apns.sent[0].payload.aps.alert.title, "Soda machine offline");
    assert.equal(apns.sent[0].payload.aps.alert.subtitle, "Garage Tap");
    assert.equal(
      apns.sent[0].payload.aps.alert.body,
      "Your soda machine has been offline for 30 minutes. Check power and Wi-Fi.",
    );
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }

  // 3. restartGraceMs defers offline alert until grace window elapses
  const graceApns = makeTestApns();
  const graceStartMs = Date.now();
  const graceStarted = await start({
    port: 0,
    apns: graceApns.client,
    offlineAlertDelayMs: 30,
    restartGraceMs: 160,
  });
  const gracePort = graceStarted.server.address().port;
  try {
    const unit = "AA5505";
    const token = randomHex(32);
    const m = await openWs(`ws://127.0.0.1:${gracePort}/ws/relay`);
    m.sendJson({ t: "auth", role: "machine", unit, token, name: "Pantry" });
    assert.equal((await m.nextMessage()).data.t, "ok");
    await fetch(`http://127.0.0.1:${gracePort}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: randomHex(8), deviceToken: randomHex(32), enabled: true }),
    });
    await m.close();

    // Past offlineAlertDelayMs (30ms) but still inside restartGraceMs (160ms): must not have fired yet
    await new Promise((r) => setTimeout(r, 60));
    assert.equal(graceApns.sent.length, 0);

    // After restartGraceMs elapses, deferred offline alert fires
    await waitForCount(graceApns.sent, 1, 1000);
    assert.equal(graceApns.sent.length, 1);
    assert.ok(Date.now() - graceStartMs >= 145);
    assert.equal(graceApns.sent[0].payload.code, "machine_offline");
  } finally {
    graceStarted.server.closeAllConnections?.();
    await new Promise((resolve) => graceStarted.server.close(resolve));
  }
});

test("coordinated shutdown closes all sockets with 1012, suppresses offline alerts, and leaks no signal listeners", async () => {
  const sigtermBefore = process.listenerCount("SIGTERM");
  const sigintBefore = process.listenerCount("SIGINT");

  const apns = makeTestApns();
  const started = await start({
    port: 0,
    apns: apns.client,
    offlineAlertDelayMs: 50,
    restartGraceMs: 0,
    installSignalHandlers: true,
  });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;

  assert.equal(process.listenerCount("SIGTERM"), sigtermBefore + 1);
  assert.equal(process.listenerCount("SIGINT"), sigintBefore + 1);

  const viewer = await openWs(`ws://127.0.0.1:${port}/ws`);
  assert.equal((await viewer.nextMessage()).data.type, "hello");

  const unit = "AA5506";
  const token = randomHex(32);
  const machine = await openWs(`ws://127.0.0.1:${port}/ws/relay`);
  machine.sendJson({ t: "auth", role: "machine", unit, token, name: "ShutTest" });
  assert.equal((await machine.nextMessage()).data.t, "ok");

  await fetch(`${base}/api/cloud/push`, {
    method: "PUT",
    headers: { "content-type": "application/json" },
    body: JSON.stringify({ unit, token, keyId: randomHex(8), deviceToken: randomHex(32), enabled: true }),
  });

  const phone = await openWs(`ws://127.0.0.1:${port}/ws/relay`);
  phone.sendJson({ t: "auth", role: "phone", unit, token, keyId: randomHex(8) });
  assert.deepEqual((await machine.nextMessage()).data, { t: "open", sid: 1 });
  assert.deepEqual((await phone.nextMessage()).data, { t: "ok", sid: 1 });

  const closedPromise = new Promise((resolve) => started.server.once("close", resolve));
  started.shutdown();

  const [viewerClose, machineClose, phoneClose] = await Promise.all([
    viewer.waitClose(),
    machine.waitClose(),
    phone.waitClose(),
  ]);
  assert.equal(viewerClose.code, 1012);
  assert.equal(viewerClose.reason, "service_restart");
  assert.equal(machineClose.code, 1012);
  assert.equal(machineClose.reason, "service_restart");
  assert.equal(phoneClose.code, 1012);
  assert.equal(phoneClose.reason, "service_restart");

  started.server.closeAllConnections?.();
  await closedPromise;

  // Offline timer was never armed during shutdown
  await new Promise((r) => setTimeout(r, 100));
  assert.equal(apns.sent.length, 0);

  // Repeated start/close cycles leak zero process signal listeners
  assert.equal(process.listenerCount("SIGTERM"), sigtermBefore);
  assert.equal(process.listenerCount("SIGINT"), sigintBefore);

  for (let i = 0; i < 2; i++) {
    const s = await start({ port: 0, installSignalHandlers: true });
    s.server.closeAllConnections?.();
    await new Promise((resolve) => s.server.close(resolve));
  }
  assert.equal(process.listenerCount("SIGTERM"), sigtermBefore);
  assert.equal(process.listenerCount("SIGINT"), sigintBefore);
});

test("relay forwards flavor names on auth/meta/alert, water_leak alert, and POST /api/cloud/tz time push", async () => {
  const apns = makeTestApns();
  const started = await start({ port: 0, apns: apns.client });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5507";
    const token = randomHex(32);
    const machine = await openWs(wsUrl);
    try {
      machine.sendJson({
        t: "auth",
        role: "machine",
        unit,
        token,
        fw: "2.3.0",
        name: "Bar Tap",
        flavorNames: ["Diet Mountain Dew", "Root Beer"],
      });
      assert.equal((await machine.nextMessage()).data.t, "ok");

      await fetch(`${base}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({
          unit,
          token,
          keyId: randomHex(8),
          deviceToken: randomHex(32),
          enabled: true,
          lowFlavor: true,
        }),
      });

      // Low flavor A uses auth-provided flavor name
      machine.sendJson({ t: "alert", code: "low_flavor_a", active: true });
      await waitForCount(apns.sent, 1);
      assert.equal(apns.sent[0].payload.aps.alert.title, "Diet Mountain Dew running low");
      assert.equal(apns.sent[0].payload.aps.alert.body, "Refill Diet Mountain Dew soon so pours stay full strength.");

      // Machine meta frame updates flavor names; low flavor B uses updated name
      machine.sendJson({ t: "meta", flavorNames: ["Dr Pepper", "Sprite"] });
      await new Promise((r) => setTimeout(r, 20));
      machine.sendJson({ t: "alert", code: "low_flavor_b", active: true });
      await waitForCount(apns.sent, 2);
      assert.equal(apns.sent[1].payload.aps.alert.title, "Sprite running low");

      // Water leak urgent alert forwarded through relay
      machine.sendJson({ t: "alert", code: "water_leak", active: true });
      await waitForCount(apns.sent, 3);
      assert.equal(apns.sent[2].payload.code, "water_leak");
      assert.equal(apns.sent[2].payload.aps.alert.title, "Water leak detected");

      // POST /api/cloud/tz pushes time frame to online machine
      const tzRes = await fetch(`${base}/api/cloud/tz`, {
        method: "POST",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token, tzMin: -300 }),
      });
      assert.equal(tzRes.status, 200);
      assert.deepEqual(await tzRes.json(), { ok: true, changed: true, tzMin: -300 });
      const timeFrame = await machine.nextMessage();
      assert.equal(timeFrame.data.t, "time");
      assert.equal(timeFrame.data.tzMin, -300);
    } finally {
      await machine.close();
    }
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }
});

test("revoke_phone persistently blocks push re-subscription, test push, and WS reconnect for that keyId only", async () => {
  const apns = makeTestApns();
  const started = await start({ port: 0, apns: apns.client });
  const { port } = started.server.address();
  const base = `http://127.0.0.1:${port}`;
  const wsUrl = `ws://127.0.0.1:${port}/ws/relay`;

  try {
    const unit = "AA5508";
    const token = randomHex(32);
    const keyRemoved = randomHex(8);
    const keyKept = randomHex(8);
    const keyRepaired = randomHex(8);
    const devRemoved = randomHex(32);
    const devKept = randomHex(32);

    const machine = await openWs(wsUrl);
    try {
      machine.sendJson({ t: "auth", role: "machine", unit, token, fw: "2.4.0", name: "Kitchen" });
      assert.equal((await machine.nextMessage()).data.t, "ok");

      // Both phones register push subscriptions with the shared cloud token
      for (const [keyId, deviceToken] of [[keyRemoved, devRemoved], [keyKept, devKept]]) {
        const r = await fetch(`${base}/api/cloud/push`, {
          method: "PUT",
          headers: { "content-type": "application/json" },
          body: JSON.stringify({ unit, token, keyId, deviceToken, enabled: true, lowFlavor: true }),
        });
        assert.equal(r.status, 200);
      }

      // Machine revokes only keyRemoved
      machine.sendJson({ t: "revoke_phone", keyId: keyRemoved });
      const ack = await machine.nextMessage();
      assert.deepEqual(ack.data, { t: "revoke_ok", keyId: keyRemoved });

      // Removed phone attempting to re-subscribe with the same cloudToken + keyId gets 403 revoked
      const resub = await fetch(`${base}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token, keyId: keyRemoved, deviceToken: devRemoved, enabled: true }),
      });
      assert.equal(resub.status, 403);
      assert.deepEqual(await resub.json(), { error: "revoked" });

      // Removed phone attempting POST /api/cloud/push/test gets 403 revoked
      const testRes = await fetch(`${base}/api/cloud/push/test`, {
        method: "POST",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token, keyId: keyRemoved, deviceToken: devRemoved }),
      });
      assert.equal(testRes.status, 403);
      assert.deepEqual(await testRes.json(), { error: "revoked" });

      // Removed phone attempting Cloud WS auth with its keyId gets revoked (4003)
      const badPhone = await openWs(wsUrl);
      badPhone.sendJson({ t: "auth", role: "phone", unit, token, keyId: keyRemoved });
      const badErr = await badPhone.nextMessage();
      assert.deepEqual(badErr.data, { t: "err", code: "revoked" });
      await badPhone.close();

      // Alert reaches ONLY the kept phone, not the removed phone
      machine.sendJson({ t: "alert", code: "water_leak", active: true });
      await waitForCount(apns.sent, 1);
      assert.equal(apns.sent[0].deviceToken, devKept);

      // Re-pairing the same physical phone mints a fresh random keyId and succeeds immediately
      const repaired = await fetch(`${base}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token, keyId: keyRepaired, deviceToken: devRemoved, enabled: true }),
      });
      assert.equal(repaired.status, 200);
    } finally {
      await machine.close();
    }
  } finally {
    started.server.closeAllConnections?.();
    await new Promise((resolve) => started.server.close(resolve));
  }
});
