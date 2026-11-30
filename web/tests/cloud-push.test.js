// Tests for APNs JWT signing, push subscription validation, urgent vs lowFlavor filtering, cooldown dedup, dead-token pruning, and /api/firmware smoke.

import { test, before, after } from "node:test";
import assert from "node:assert/strict";
import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import express from "express";
import http from "node:http";

import { start } from "../server.js";
import { createApnsClient, decodePrivateKeyPem } from "../lib/apns.js";
import {
  mountCloudPush,
  SAFETY_ACTIVE_COOLDOWN_MS,
  SAFETY_RETRIGGER_DEBOUNCE_MS,
  LOW_FLAVOR_ACTIVE_COOLDOWN_MS,
  LOW_FLAVOR_RETRIGGER_DEBOUNCE_MS,
  TEST_PUSH_RATE_LIMIT_MS,
} from "../lib/cloud-push.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, "..", "..");

function randomHex(bytes) {
  return crypto.randomBytes(bytes).toString("hex");
}

function makeEcKeyPair() {
  const { privateKey, publicKey } = crypto.generateKeyPairSync("ec", {
    namedCurve: "prime256v1",
  });
  const pem = privateKey.export({ type: "pkcs8", format: "pem" });
  return { privateKey, publicKey, pem };
}

test("APNs PEM decoding handles raw PEM, escaped-newline PEM, and base64 PEM", () => {
  const { pem } = makeEcKeyPair();
  const escaped = pem.trim().replace(/\n/g, "\\n");
  const b64 = Buffer.from(pem, "utf8").toString("base64");

  for (const input of [pem, escaped, b64]) {
    const decoded = decodePrivateKeyPem(input);
    assert.ok(decoded, "expected valid PEM");
    const parsed = crypto.createPrivateKey(decoded);
    assert.equal(parsed.asymmetricKeyType, "ec");
  }
  assert.equal(decodePrivateKeyPem(""), null);
  assert.equal(decodePrivateKeyPem("not-a-key"), null);
});

test("APNs client generates verifiable ES256 JWT, caches for 50 min, and selects sandbox vs production", async () => {
  const { publicKey, pem } = makeEcKeyPair();
  let clockMs = 1_700_000_000_000;
  const requests = [];

  const apns = createApnsClient({
    keyP8: pem,
    keyId: "ABC123DEF4",
    teamId: "T5WDQ2QJCS",
    bundleId: "com.derekbreden.SodaMachine",
    env: "production",
    now: () => clockMs,
    transport: async (req) => {
      requests.push(req);
      return { status: 200, reason: null, apnsId: "id-1" };
    },
  });

  assert.equal(apns.isConfigured(), true);
  const jwt1 = apns.getJwt();
  const parts = jwt1.split(".");
  assert.equal(parts.length, 3);

  const header = JSON.parse(Buffer.from(parts[0], "base64url").toString("utf8"));
  const claims = JSON.parse(Buffer.from(parts[1], "base64url").toString("utf8"));
  const sig = Buffer.from(parts[2], "base64url");

  assert.deepEqual(header, { alg: "ES256", kid: "ABC123DEF4" });
  assert.deepEqual(claims, { iss: "T5WDQ2QJCS", iat: Math.floor(clockMs / 1000) });
  assert.equal(sig.length, 64);

  const validSig = crypto.verify(
    "sha256",
    Buffer.from(`${parts[0]}.${parts[1]}`),
    { key: publicKey, dsaEncoding: "ieee-p1363" },
    sig,
  );
  assert.equal(validSig, true);

  // Cached at +49 min
  clockMs += 49 * 60_000;
  assert.equal(apns.getJwt(), jwt1);

  // Refreshed at +50 min
  clockMs += 60_000;
  const jwt2 = apns.getJwt();
  assert.notEqual(jwt2, jwt1);

  // Production send vs sandbox override
  const devToken = randomHex(32);
  const prodRes = await apns.send({
    deviceToken: devToken,
    title: "Gas alarm",
    subtitle: "Kitchen",
    body: "Check your soda machine now.",
    interruptionLevel: "time-sensitive",
    sandbox: false,
    data: { unit: "7AFC20", code: "gas_alarm" },
  });
  assert.equal(prodRes.ok, true);
  assert.equal(requests[0].origin, "https://api.push.apple.com");
  assert.equal(requests[0].headers[":path"], `/3/device/${devToken}`);
  assert.equal(requests[0].headers["apns-topic"], "com.derekbreden.SodaMachine");
  assert.equal(requests[0].headers["apns-push-type"], "alert");
  assert.equal(requests[0].headers["apns-priority"], "10");
  assert.equal(requests[0].headers.authorization, `bearer ${jwt2}`);
  assert.equal(requests[0].payload.aps["interruption-level"], "time-sensitive");

  await apns.send({
    deviceToken: devToken,
    title: "Test",
    body: "Sandbox body",
    sandbox: true,
  });
  assert.equal(requests[1].origin, "https://api.sandbox.push.apple.com");

  // APNS_ENV=development routes to sandbox even when subscription sandbox is false
  const devEnvRequests = [];
  const devEnvApns = createApnsClient({
    keyP8: pem,
    keyId: "ABC123DEF4",
    env: "development",
    now: () => clockMs,
    transport: async (req) => {
      devEnvRequests.push(req);
      return { status: 200, reason: null, apnsId: "dev-1" };
    },
  });
  await devEnvApns.send({
    deviceToken: devToken,
    title: "Dev env",
    body: "Body",
    sandbox: false,
  });
  assert.equal(devEnvRequests[0].origin, "https://api.sandbox.push.apple.com");

  // Unconfigured client returns skipped without throwing
  const unconfigured = createApnsClient({ keyP8: "", keyId: "" });
  assert.equal(unconfigured.isConfigured(), false);
  const skipped = await unconfigured.send({ deviceToken: devToken, title: "X", body: "Y" });
  assert.equal(skipped.ok, false);
  assert.equal(skipped.skipped, true);
});

test("APNs client signs with separate topic-specific production and sandbox keys when both are configured", async () => {
  const prodKey = makeEcKeyPair();
  const sandboxKey = makeEcKeyPair();
  const requests = [];

  const apns = createApnsClient({
    keyP8: prodKey.pem,
    keyId: "PRODKEY123",
    sandboxKeyP8: sandboxKey.pem,
    sandboxKeyId: "SBOXKEY456",
    teamId: "T5WDQ2QJCS",
    bundleId: "com.derekbreden.SodaMachine",
    env: "production",
    transport: async (req) => {
      requests.push(req);
      return { status: 200, reason: null, apnsId: "dual-1" };
    },
  });

  assert.equal(apns.isConfigured(), true);
  const devToken = randomHex(32);

  await apns.send({ deviceToken: devToken, title: "Prod", body: "P", sandbox: false });
  await apns.send({ deviceToken: devToken, title: "Sandbox", body: "S", sandbox: true });

  assert.equal(requests[0].origin, "https://api.push.apple.com");
  assert.equal(requests[1].origin, "https://api.sandbox.push.apple.com");

  const decodeHeader = (auth) =>
    JSON.parse(Buffer.from(auth.replace(/^bearer /, "").split(".")[0], "base64url").toString("utf8"));
  assert.equal(decodeHeader(requests[0].headers.authorization).kid, "PRODKEY123");
  assert.equal(decodeHeader(requests[1].headers.authorization).kid, "SBOXKEY456");

  // Verify signatures against their respective public keys
  for (const [idx, pub] of [[0, prodKey.publicKey], [1, sandboxKey.publicKey]]) {
    const parts = requests[idx].headers.authorization.replace(/^bearer /, "").split(".");
    const ok = crypto.verify(
      "sha256",
      Buffer.from(`${parts[0]}.${parts[1]}`),
      { key: pub, dsaEncoding: "ieee-p1363" },
      Buffer.from(parts[2], "base64url"),
    );
    assert.equal(ok, true);
  }
});

test("Postgres pool path initializes schema and persists machines, flavors, rekey, delete, and subscriptions", async () => {
  const machineRows = new Map();
  const subRows = new Map();
  const revokedRows = new Set();
  let schemaCalls = 0;
  let lastSchemaSql = "";

  const mockPool = {
    async query(sql, params = []) {
      const normalized = sql.trim();
      if (normalized.startsWith("CREATE TABLE")) {
        schemaCalls++;
        lastSchemaSql = normalized;
        return { rows: [], rowCount: 0 };
      }
      if (normalized.startsWith("SELECT unit, token_hash")) {
        const row = machineRows.get(params[0]);
        return { rows: row ? [row] : [], rowCount: row ? 1 : 0 };
      }
      if (normalized.startsWith("INSERT INTO cloud_machines")) {
        const [unit, token_hash, name, fw, tz_offset_min, flavor1_name = "", flavor2_name = ""] = params;
        if (machineRows.has(unit)) return { rows: [], rowCount: 0 };
        const row = {
          unit,
          token_hash,
          name,
          fw,
          tz_offset_min,
          flavor1_name,
          flavor2_name,
          last_seen: new Date().toISOString(),
        };
        machineRows.set(unit, row);
        return { rows: [row], rowCount: 1 };
      }
      if (normalized.startsWith("UPDATE cloud_machines SET tz_offset_min")) {
        const [unit, tz_offset_min] = params;
        const row = machineRows.get(unit);
        if (row) row.tz_offset_min = tz_offset_min;
        return { rows: [], rowCount: row ? 1 : 0 };
      }
      if (normalized.startsWith("UPDATE cloud_machines SET name")) {
        const [unit, name, fw, flavor1_name, flavor2_name] = params;
        const row = machineRows.get(unit);
        if (row) {
          row.name = name;
          row.fw = fw;
          if (flavor1_name !== undefined) row.flavor1_name = flavor1_name;
          if (flavor2_name !== undefined) row.flavor2_name = flavor2_name;
        }
        return { rows: [], rowCount: row ? 1 : 0 };
      }
      if (normalized.includes("SET token_hash = $2")) {
        const [unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name] = params;
        const row = machineRows.get(unit);
        if (row) {
          row.token_hash = token_hash;
          row.name = name;
          row.fw = fw;
          row.tz_offset_min = tz_offset_min;
          row.flavor1_name = flavor1_name;
          row.flavor2_name = flavor2_name;
        }
        return { rows: [], rowCount: row ? 1 : 0 };
      }
      if (normalized.startsWith("DELETE FROM cloud_machines")) {
        const existed = machineRows.delete(params[0]);
        return { rows: [], rowCount: existed ? 1 : 0 };
      }
      if (normalized.startsWith("INSERT INTO cloud_push_subscriptions")) {
        const [unit, key_id, device_token, enabled, low_flavor, sandbox, tz_offset_min] = params;
        subRows.set(`${unit}:${key_id}:${device_token}`, {
          unit,
          key_id,
          device_token,
          enabled,
          low_flavor,
          sandbox,
          tz_offset_min,
          updated_at: new Date().toISOString(),
        });
        return { rows: [], rowCount: 1 };
      }
      if (normalized.startsWith("SELECT unit, key_id")) {
        const rows = [...subRows.values()].filter((r) => r.unit === params[0]);
        return { rows, rowCount: rows.length };
      }
      if (normalized.startsWith("DELETE FROM cloud_push_subscriptions")) {
        for (const [k, r] of subRows) {
          if (r.unit !== params[0]) continue;
          if (normalized.includes("key_id = $2 AND device_token = $3")) {
            if (r.key_id === params[1] && r.device_token === params[2]) subRows.delete(k);
          } else if (normalized.includes("key_id = $2")) {
            if (r.key_id === params[1]) subRows.delete(k);
          } else if (normalized.includes("device_token = $2")) {
            if (r.device_token === params[1]) subRows.delete(k);
          } else {
            subRows.delete(k);
          }
        }
        return { rows: [], rowCount: 1 };
      }
      if (normalized.startsWith("SELECT key_id FROM cloud_revoked_keys")) {
        const prefix = `${params[0]}:`;
        const rows = [...revokedRows]
          .filter((k) => k.startsWith(prefix))
          .map((k) => ({ key_id: k.slice(prefix.length) }));
        return { rows, rowCount: rows.length };
      }
      if (normalized.startsWith("INSERT INTO cloud_revoked_keys")) {
        revokedRows.add(`${params[0]}:${params[1]}`);
        return { rows: [], rowCount: 1 };
      }
      if (normalized.startsWith("DELETE FROM cloud_revoked_keys")) {
        const prefix = `${params[0]}:`;
        for (const k of [...revokedRows]) {
          if (k.startsWith(prefix)) revokedRows.delete(k);
        }
        return { rows: [], rowCount: 1 };
      }
      throw new Error(`unexpected SQL in mockPool: ${normalized}`);
    },
  };

  const app = express();
  app.use(express.json());
  const cloudPush = mountCloudPush(app, { pool: mockPool });
  const unit = "55AA66";
  const token = randomHex(32);
  const token2 = randomHex(32);
  const token3 = randomHex(32);

  const reg = await cloudPush.verifyOrRegisterMachine(unit, token, {
    fw: "1.0.0",
    name: "Studio",
    flavorNames: ["Diet Mtn Dew", "Root Beer"],
  });
  assert.equal(reg.ok, true);
  assert.equal(schemaCalls, 1);
  assert.match(lastSchemaSql, /ADD COLUMN IF NOT EXISTS flavor1_name/);
  assert.match(lastSchemaSql, /ADD COLUMN IF NOT EXISTS flavor2_name/);
  assert.equal(machineRows.get(unit).flavor1_name, "Diet Mtn Dew");
  assert.equal(machineRows.get(unit).flavor2_name, "Root Beer");

  const bad = await cloudPush.verifyRegisteredMachine(unit, randomHex(32));
  assert.equal(bad.status, "mismatch");

  const tz = await cloudPush.updateMachineTimezone(unit, -420);
  assert.deepEqual(tz, { changed: true, tzMin: -420 });
  assert.equal(machineRows.get(unit).tz_offset_min, -420);

  // Add 2 push subscriptions for unit and verify rekeyMachine deletes ALL of them
  subRows.set(`${unit}:1111111111111111:aaaa`, {
    unit,
    key_id: "1111111111111111",
    device_token: "a".repeat(64),
    enabled: true,
    low_flavor: true,
    sandbox: false,
    tz_offset_min: -420,
    updated_at: new Date().toISOString(),
  });
  subRows.set(`${unit}:2222222222222222:bbbb`, {
    unit,
    key_id: "2222222222222222",
    device_token: "b".repeat(64),
    enabled: true,
    low_flavor: false,
    sandbox: false,
    tz_offset_min: -420,
    updated_at: new Date().toISOString(),
  });
  assert.equal((await cloudPush.getSubscriptions(unit)).length, 2);

  // Revoking one phone key persists to cloud_revoked_keys and removes only its subscription
  await cloudPush.revokePhoneKey(unit, "1111111111111111");
  assert.equal(await cloudPush.isKeyRevoked(unit, "1111111111111111"), true);
  assert.equal(await cloudPush.isKeyRevoked(unit, "2222222222222222"), false);
  assert.equal(revokedRows.has(`${unit}:1111111111111111`), true);
  assert.equal((await cloudPush.getSubscriptions(unit)).length, 1);

  // Wrong old token rejected without altering row or subs
  const badRekey = await cloudPush.rekeyMachine(unit, randomHex(32), token2);
  assert.equal(badRekey.ok, false);
  assert.equal((await cloudPush.getSubscriptions(unit)).length, 1);

  // Valid rekeyMachine rotates token, preserves meta by default, and wipes subs + revocations
  const okRekey = await cloudPush.rekeyMachine(unit, token, token2);
  assert.equal(okRekey.ok, true);
  assert.equal(okRekey.tzMin, -420);
  assert.equal((await cloudPush.verifyRegisteredMachine(unit, token)).status, "mismatch");
  assert.equal((await cloudPush.verifyRegisteredMachine(unit, token2)).status, "matched");
  assert.equal((await cloudPush.getSubscriptions(unit)).length, 0);
  assert.equal(revokedRows.size, 0);
  assert.equal(await cloudPush.isKeyRevoked(unit, "1111111111111111"), false);
  assert.equal(machineRows.get(unit).flavor1_name, "Diet Mtn Dew");

  // rekeyMachine with clearMeta clears name, tz, and flavor names
  const clearRekey = await cloudPush.rekeyMachine(unit, token2, token3, { clearMeta: true });
  assert.equal(clearRekey.ok, true);
  assert.equal(clearRekey.tzMin, null);
  assert.equal(machineRows.get(unit).name, "");
  assert.equal(machineRows.get(unit).tz_offset_min, null);
  assert.equal(machineRows.get(unit).flavor1_name, "");
  assert.equal(machineRows.get(unit).flavor2_name, "");

  // deleteMachine removes machine row and subscriptions
  subRows.set(`${unit}:3333333333333333:cccc`, {
    unit,
    key_id: "3333333333333333",
    device_token: "c".repeat(64),
    enabled: true,
    low_flavor: false,
    sandbox: false,
    tz_offset_min: null,
    updated_at: new Date().toISOString(),
  });
  const delRes = await cloudPush.deleteMachine(unit);
  assert.equal(delRes.ok, true);
  assert.equal(machineRows.has(unit), false);
  assert.equal(subRows.size, 0);
  assert.equal((await cloudPush.verifyRegisteredMachine(unit, token3)).status, "not_found");
});

test("urgent vs lowFlavor filtering, machine subtitle handling, cooldown dedup, and dead-token pruning", async () => {
  const { pem } = makeEcKeyPair();
  let clockMs = 1_700_100_000_000;
  const sent = [];
  let statusByToken = new Map();

  const apns = createApnsClient({
    keyP8: pem,
    keyId: "PUSHKEY001",
    now: () => clockMs,
    transport: async (req) => {
      sent.push(req);
      const override = statusByToken.get(req.deviceToken);
      if (override) return override;
      return { status: 200, reason: null, apnsId: "ok-1" };
    },
  });

  const app = express();
  app.use(express.json());
  const cloudPush = mountCloudPush(app, { pool: null, apns, now: () => clockMs });
  const srv = http.createServer(app);
  await new Promise((resolve) => srv.listen(0, resolve));
  const base = `http://127.0.0.1:${srv.address().port}`;

  try {
    const unit = "12AB34";
    const token = randomHex(32);
    const tokUrgentOnly = randomHex(32);
    const tokWithLowFlavor = randomHex(32);
    const tokDisabled = randomHex(32);

    // Subscribe 3 phones via PUT /api/cloud/push (TOFU registers machine)
    for (const sub of [
      { keyId: randomHex(8), deviceToken: tokUrgentOnly, enabled: true, lowFlavor: false, sandbox: false },
      { keyId: randomHex(8), deviceToken: tokWithLowFlavor, enabled: true, lowFlavor: true, sandbox: true },
      { keyId: randomHex(8), deviceToken: tokDisabled, enabled: false, lowFlavor: true, sandbox: false },
    ]) {
      const r = await fetch(`${base}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify({ unit, token, ...sub }),
      });
      assert.equal(r.status, 200);
    }

    // All 7 urgent/safety alerts reach tokUrgentOnly + tokWithLowFlavor, never tokDisabled
    const urgentExpectations = [
      ["gas_alarm", "Gas alarm", "Check your soda machine now. Dispensing and cycles are paused."],
      ["water_leak", "Water leak detected", "Water was detected under your soda machine. Check the machine right away."],
      ["machine_offline", "Soda machine offline", "Your soda machine has been offline for 30 minutes. Check power and Wi-Fi."],
      ["no_water", "No water", "Check the water supply to your soda machine, then tap Try again."],
      ["refill_fault", "Refill fault", "Your soda machine could not refill its carbonator."],
      ["cold_fault", "Cooling needs attention", "Your soda machine reported a cooling fault."],
      ["warm_tank", "Soda machine warming up", "Tank temperature is above normal. Check the machine."],
    ];
    for (const [code, title, body] of urgentExpectations) {
      sent.length = 0;
      const res = await cloudPush.handleMachineAlert(unit, { code, active: true, name: "Garage Tap" });
      assert.equal(res.sent, 2, code);
      assert.deepEqual(
        sent.map((s) => s.deviceToken).sort(),
        [tokUrgentOnly, tokWithLowFlavor].sort(),
      );
      for (const req of sent) {
        assert.equal(req.payload.aps.alert.title, title);
        assert.equal(req.payload.aps.alert.body, body);
        assert.equal(req.payload.aps.alert.subtitle, "Garage Tap");
        assert.equal(req.payload.aps["interruption-level"], "time-sensitive");
        const expectedOrigin = req.deviceToken === tokWithLowFlavor
          ? "https://api.sandbox.push.apple.com"
          : "https://api.push.apple.com";
        assert.equal(req.origin, expectedOrigin);
      }
    }

    // Generic "Soda Machine" name omits subtitle
    const lowFlavorExpectations = [
      ["low_flavor_a", "Flavor 1 running low", "Refill Flavor 1 soon so pours stay full strength."],
      ["low_flavor_b", "Flavor 2 running low", "Refill Flavor 2 soon so pours stay full strength."],
    ];
    for (const [code, title, body] of lowFlavorExpectations) {
      sent.length = 0;
      const res = await cloudPush.handleMachineAlert(unit, { code, active: true, name: "Soda Machine" });
      assert.equal(res.sent, 1, code);
      assert.equal(sent[0].deviceToken, tokWithLowFlavor);
      assert.equal(sent[0].payload.aps.alert.title, title);
      assert.equal(sent[0].payload.aps.alert.body, body);
      assert.equal("subtitle" in sent[0].payload.aps.alert, false);
    }

    // Safety cooldown & clear/retrigger debounce (no_water was sent at clockMs)
    sent.length = 0;
    clockMs += 5 * 60_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "no_water", active: true })).skipped, "cooldown");
    assert.equal(sent.length, 0);

    // At 15 min still active -> reminder fires
    clockMs += SAFETY_ACTIVE_COOLDOWN_MS - 5 * 60_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "no_water", active: true })).sent, 2);
    assert.equal(sent.length, 2);

    // Clear alert -> no notification sent
    sent.length = 0;
    clockMs += 10_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "no_water", active: false })).cleared, true);
    assert.equal(sent.length, 0);

    // Retrigger at +30s (< 60s debounce) -> suppressed
    clockMs += 20_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "no_water", active: true })).skipped, "debounce");
    assert.equal(sent.length, 0);

    // Retrigger at +60s (>= 60s debounce) -> fires cleanly
    clockMs += SAFETY_RETRIGGER_DEBOUNCE_MS - 30_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "no_water", active: true })).sent, 2);

    // Low flavor cooldown (6 h) and clear/retrigger debounce (15 min)
    sent.length = 0;
    const lowStart = clockMs;
    clockMs = lowStart + LOW_FLAVOR_ACTIVE_COOLDOWN_MS;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true })).sent, 1);

    clockMs += 5 * 3600_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true })).skipped, "cooldown");

    clockMs += 3600_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true })).sent, 1);

    clockMs += 60_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: false })).cleared, true);

    clockMs += 9 * 60_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true })).skipped, "debounce");

    clockMs += LOW_FLAVOR_RETRIGGER_DEBOUNCE_MS - 10 * 60_000;
    assert.equal((await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true })).sent, 1);

    // Automatic dead-token pruning on 410 Unregistered and 400 BadDeviceToken
    statusByToken = new Map([
      [tokUrgentOnly, { status: 410, reason: "Unregistered", apnsId: null }],
      [tokWithLowFlavor, { status: 400, reason: "BadDeviceToken", apnsId: null }],
    ]);
    const tokAlive = randomHex(32);
    await fetch(`${base}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({
        unit,
        token,
        keyId: randomHex(8),
        deviceToken: tokAlive,
        enabled: true,
        lowFlavor: false,
      }),
    });

    clockMs += SAFETY_ACTIVE_COOLDOWN_MS;
    sent.length = 0;
    const pruneRes = await cloudPush.handleMachineAlert(unit, { code: "gas_alarm", active: true });
    assert.equal(pruneRes.sent, 1);
    assert.equal(pruneRes.pruned, 2);

    const remaining = await cloudPush.getSubscriptions(unit);
    assert.deepEqual(
      remaining.map((s) => s.deviceToken).sort(),
      [tokAlive, tokDisabled].sort(),
    );
  } finally {
    srv.closeAllConnections?.();
    await new Promise((resolve) => srv.close(resolve));
  }
});

test("custom flavor names in low_flavor alerts and APNS_CRITICAL_GAS_ALARM toggle", async () => {
  const { pem } = makeEcKeyPair();
  let clockMs = 1_700_200_000_000;
  const sent = [];

  const apns = createApnsClient({
    keyP8: pem,
    keyId: "FLAVKEY001",
    now: () => clockMs,
    transport: async (req) => {
      sent.push(req);
      return { status: 200, reason: null, apnsId: "flav-1" };
    },
  });

  const app = express();
  app.use(express.json());
  const cloudPush = mountCloudPush(app, { pool: null, apns, now: () => clockMs });
  const srv = http.createServer(app);
  await new Promise((resolve) => srv.listen(0, resolve));
  const base = `http://127.0.0.1:${srv.address().port}`;

  const prevEnv = process.env.APNS_CRITICAL_GAS_ALARM;
  delete process.env.APNS_CRITICAL_GAS_ALARM;

  try {
    const unit = "34CD56";
    const token = randomHex(32);
    const keyId = randomHex(8);
    const devTok = randomHex(32);

    // Store flavorNames via PUT /api/cloud/push
    const putRes = await fetch(`${base}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({
        unit,
        token,
        keyId,
        deviceToken: devTok,
        enabled: true,
        lowFlavor: true,
        flavorNames: ["Diet Mountain Dew", "Root Beer"],
      }),
    });
    assert.equal(putRes.status, 200);

    // Stored flavor names used automatically
    await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true });
    assert.equal(sent.at(-1).payload.aps.alert.title, "Diet Mountain Dew running low");
    assert.equal(sent.at(-1).payload.aps.alert.body, "Refill Diet Mountain Dew soon so pours stay full strength.");

    await cloudPush.handleMachineAlert(unit, { code: "low_flavor_b", active: true });
    assert.equal(sent.at(-1).payload.aps.alert.title, "Root Beer running low");
    assert.equal(sent.at(-1).payload.aps.alert.body, "Refill Root Beer soon so pours stay full strength.");

    // Per-alert flavor field overrides stored flavor name
    clockMs += LOW_FLAVOR_ACTIVE_COOLDOWN_MS;
    await cloudPush.handleMachineAlert(unit, { code: "low_flavor_a", active: true, flavor: "Baja Blast" });
    assert.equal(sent.at(-1).payload.aps.alert.title, "Baja Blast running low");
    assert.equal(sent.at(-1).payload.aps.alert.body, "Refill Baja Blast soon so pours stay full strength.");

    // Clearing flavor 1 falls back to "Flavor 1" while flavor 2 updates via alert flavorNames
    clockMs += LOW_FLAVOR_ACTIVE_COOLDOWN_MS;
    await cloudPush.handleMachineAlert(unit, {
      code: "low_flavor_a",
      active: true,
      flavorNames: ["", "Ginger Ale"],
    });
    assert.equal(sent.at(-1).payload.aps.alert.title, "Flavor 1 running low");
    assert.equal(sent.at(-1).payload.aps.alert.body, "Refill Flavor 1 soon so pours stay full strength.");

    await cloudPush.handleMachineAlert(unit, { code: "low_flavor_b", active: true });
    assert.equal(sent.at(-1).payload.aps.alert.title, "Ginger Ale running low");

    // Default gas_alarm stays time-sensitive with string sound
    sent.length = 0;
    await cloudPush.handleMachineAlert(unit, { code: "gas_alarm", active: true });
    assert.equal(sent[0].payload.aps["interruption-level"], "time-sensitive");
    assert.equal(sent[0].payload.aps.sound, "default");

    // With APNS_CRITICAL_GAS_ALARM=1, gas_alarm upgrades to critical while water_leak stays time-sensitive
    process.env.APNS_CRITICAL_GAS_ALARM = "1";
    clockMs += SAFETY_ACTIVE_COOLDOWN_MS;
    sent.length = 0;
    await cloudPush.handleMachineAlert(unit, { code: "gas_alarm", active: true });
    assert.equal(sent[0].payload.aps["interruption-level"], "critical");
    assert.deepEqual(sent[0].payload.aps.sound, { critical: 1, name: "default", volume: 1.0 });

    sent.length = 0;
    await cloudPush.handleMachineAlert(unit, { code: "water_leak", active: true });
    assert.equal(sent[0].payload.aps["interruption-level"], "time-sensitive");
    assert.equal(sent[0].payload.aps.sound, "default");
  } finally {
    if (prevEnv === undefined) delete process.env.APNS_CRITICAL_GAS_ALARM;
    else process.env.APNS_CRITICAL_GAS_ALARM = prevEnv;
    srv.closeAllConnections?.();
    await new Promise((resolve) => srv.close(resolve));
  }
});

test("POST /api/cloud/tz and POST /api/cloud/push/test with 15s rate limit", async () => {
  const { pem } = makeEcKeyPair();
  let clockMs = 1_700_300_000_000;
  const sent = [];
  const pushedTimes = [];

  const apns = createApnsClient({
    keyP8: pem,
    keyId: "TESTKEY001",
    now: () => clockMs,
    transport: async (req) => {
      sent.push(req);
      return { status: 200, reason: null, apnsId: "test-1" };
    },
  });

  const app = express();
  app.use(express.json());
  const cloudPush = mountCloudPush(app, { pool: null, apns, now: () => clockMs });
  cloudPush.setTimePusher((unit, tzMin) => {
    pushedTimes.push({ unit, tzMin });
    return true;
  });

  const srv = http.createServer(app);
  await new Promise((resolve) => srv.listen(0, resolve));
  const base = `http://127.0.0.1:${srv.address().port}`;

  try {
    const unit = "78EF90";
    const token = randomHex(32);
    const wrongToken = randomHex(32);
    const keyId1 = randomHex(8);
    const keyId2 = randomHex(8);
    const devToken = randomHex(32);

    // POST /api/cloud/tz validation
    for (const bad of [
      { unit: "000000", token, tzMin: -360 },
      { unit, token: "short", tzMin: -360 },
      { unit, token, tzMin: 900 },
      { unit, token },
    ]) {
      const r = await fetch(`${base}/api/cloud/tz`, {
        method: "POST",
        headers: { "content-type": "application/json" },
        body: JSON.stringify(bad),
      });
      assert.equal(r.status, 400);
    }

    // Valid POST /api/cloud/tz registers machine, updates tz, pushes time
    const tz1 = await fetch(`${base}/api/cloud/tz`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, tzMin: -360 }),
    });
    assert.equal(tz1.status, 200);
    assert.deepEqual(await tz1.json(), { ok: true, changed: true, tzMin: -360 });
    assert.deepEqual(pushedTimes, [{ unit, tzMin: -360 }]);

    // Unchanged tz returns changed: false without pushing
    const tzSame = await fetch(`${base}/api/cloud/tz`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, tzMin: -360 }),
    });
    assert.equal(tzSame.status, 200);
    assert.deepEqual(await tzSame.json(), { ok: true, changed: false, tzMin: -360 });
    assert.equal(pushedTimes.length, 1);

    // Wrong token -> 403
    const tzBad = await fetch(`${base}/api/cloud/tz`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token: wrongToken, tzMin: -300 }),
    });
    assert.equal(tzBad.status, 403);

    // Changed tz -> pushes new offset
    const tz2 = await fetch(`${base}/api/cloud/tz`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, tzMin: -300 }),
    });
    assert.equal(tz2.status, 200);
    assert.deepEqual(await tz2.json(), { ok: true, changed: true, tzMin: -300 });
    assert.deepEqual(pushedTimes.at(-1), { unit, tzMin: -300 });

    // POST /api/cloud/push/test validation and wrong token (does not burn rate limit)
    const testBadAuth = await fetch(`${base}/api/cloud/push/test`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token: wrongToken, keyId: keyId1, deviceToken: devToken, sandbox: false }),
    });
    assert.equal(testBadAuth.status, 403);

    const testOk = await fetch(`${base}/api/cloud/push/test`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: keyId1, deviceToken: devToken, sandbox: true }),
    });
    assert.equal(testOk.status, 200);
    assert.deepEqual(await testOk.json(), { ok: true, skipped: false, status: 200, reason: null });
    assert.equal(sent.length, 1);
    assert.equal(sent[0].origin, "https://api.sandbox.push.apple.com");
    assert.equal(sent[0].payload.aps.alert.title, "Test notification");
    assert.equal(sent[0].payload.aps.alert.body, "Alerts from your soda machine will appear like this.");
    assert.equal(sent[0].payload.unit, unit);
    assert.equal(sent[0].payload.code, "test");
    assert.equal(sent[0].payload.urgent, false);

    // Second request within 15s for same unit:keyId -> 429 rate_limited
    clockMs += 4_000;
    const testLimited = await fetch(`${base}/api/cloud/push/test`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: keyId1.toUpperCase(), deviceToken: devToken, sandbox: false }),
    });
    assert.equal(testLimited.status, 429);
    const limBody = await testLimited.json();
    assert.equal(limBody.ok, false);
    assert.equal(limBody.error, "rate_limited");
    assert.equal(limBody.retryAfterSec, 11);
    assert.equal(testLimited.headers.get("retry-after"), "11");
    assert.equal(sent.length, 1);

    // Different keyId on same unit succeeds independently
    const testOtherKey = await fetch(`${base}/api/cloud/push/test`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: keyId2, deviceToken: devToken, sandbox: false }),
    });
    assert.equal(testOtherKey.status, 200);
    assert.equal(sent.length, 2);

    // After full 15s window, keyId1 succeeds again
    clockMs += TEST_PUSH_RATE_LIMIT_MS - 4_000;
    const testAfterWindow = await fetch(`${base}/api/cloud/push/test`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId: keyId1, deviceToken: devToken, sandbox: false }),
    });
    assert.equal(testAfterWindow.status, 200);
    assert.equal(sent.length, 3);
  } finally {
    srv.closeAllConnections?.();
    await new Promise((resolve) => srv.close(resolve));
  }
});

describeServerRoutes();

function describeServerRoutes() {
  let server;
  let baseUrl;

  before(async () => {
    const started = await start({ port: 0 });
    server = started.server;
    baseUrl = `http://127.0.0.1:${server.address().port}`;
  });

  after(async () => {
    if (!server) return;
    server.closeAllConnections?.();
    await new Promise((resolve) => server.close(resolve));
  });

  test("PUT/DELETE /api/cloud/push validation, TOFU auth, and empty-token disable", async () => {
    const unit = "99EE11";
    const token = randomHex(32);
    const wrongToken = randomHex(32);
    const keyId = randomHex(8);
    const deviceToken = randomHex(32);

    // Validation failures -> 400
    const badBodies = [
      { unit: "000000", token, keyId, deviceToken, enabled: true },
      { unit: "99ee11", token, keyId, deviceToken, enabled: true },
      { unit, token: "short", keyId, deviceToken, enabled: true },
      { unit, token, keyId: "bad", deviceToken, enabled: true },
      { unit, token, keyId, deviceToken: "not-hex", enabled: true },
      { unit, token, keyId, deviceToken: "", enabled: true },
      { unit, token, keyId, deviceToken, enabled: true, tzMin: -900 },
      { unit, token, keyId, deviceToken, enabled: true, tzMin: 900 },
      { unit, token, keyId, deviceToken, enabled: true, tzMin: 12.5 },
    ];
    for (const body of badBodies) {
      const r = await fetch(`${baseUrl}/api/cloud/push`, {
        method: "PUT",
        headers: { "content-type": "application/json" },
        body: JSON.stringify(body),
      });
      assert.equal(r.status, 400, `expected 400 for ${JSON.stringify(body)}`);
    }

    // Valid PUT registers via TOFU
    const okPut = await fetch(`${baseUrl}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId, deviceToken, enabled: true, lowFlavor: true, tzMin: -360 }),
    });
    assert.equal(okPut.status, 200);
    assert.equal((await okPut.json()).ok, true);

    // Wrong token on PUT -> 403
    const badAuthPut = await fetch(`${baseUrl}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token: wrongToken, keyId, deviceToken, enabled: true }),
    });
    assert.equal(badAuthPut.status, 403);

    // Empty deviceToken allowed ONLY when enabled === false (deletes/disables for keyId)
    const disablePut = await fetch(`${baseUrl}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId, deviceToken: "", enabled: false }),
    });
    assert.equal(disablePut.status, 200);

    // Re-add then test DELETE with wrong token (403) and right token (200)
    await fetch(`${baseUrl}/api/cloud/push`, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId, deviceToken, enabled: true }),
    });

    const badDel = await fetch(`${baseUrl}/api/cloud/push`, {
      method: "DELETE",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token: wrongToken, keyId, deviceToken }),
    });
    assert.equal(badDel.status, 403);

    const okDel = await fetch(`${baseUrl}/api/cloud/push`, {
      method: "DELETE",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ unit, token, keyId, deviceToken }),
    });
    assert.equal(okDel.status, 200);
    assert.deepEqual(await okDel.json(), { ok: true });
  });

  test("GET /api/firmware smoke returns firmware manifest with release notes, estimates, and <4KB size", async () => {
    const pointersExist = fs.existsSync(path.join(REPO_ROOT, "firmware", "firmware-images.json"));
    const res = await fetch(`${baseUrl}/api/firmware`, {
      headers: { "x-forwarded-proto": "https" },
    });
    assert.equal(res.headers.get("cache-control"), "no-store");
    if (!pointersExist) {
      assert.equal(res.status, 503);
      return;
    }
    assert.equal(res.status, 200);
    const rawText = await res.text();
    assert.ok(
      Buffer.byteLength(rawText, "utf8") < 4096,
      `expected /api/firmware response < 4096 bytes, got ${Buffer.byteLength(rawText, "utf8")}`,
    );
    const data = JSON.parse(rawText);
    assert.equal(typeof data.summary, "string");
    assert.ok(data.summary.length > 0);
    assert.ok(Array.isArray(data.releaseNotes));
    assert.ok(data.releaseNotes.length >= 1);
    assert.equal(typeof data.estimatedMinutes, "number");
    assert.ok(data.estimatedMinutes >= 1);
    assert.ok(Array.isArray(data.images));
    assert.ok(data.images.length > 0);
    for (const img of data.images) {
      assert.equal(typeof img.target, "string");
      assert.equal(typeof img.sha256, "string");
      assert.equal(typeof img.available, "boolean");
      assert.equal(typeof img.estimatedSeconds, "number");
      assert.ok(img.estimatedSeconds > 0);
      assert.match(img.url, /^https:\/\/.+\/firmware\//);
    }
  });
}
