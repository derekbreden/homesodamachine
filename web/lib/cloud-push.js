// Cloud machine credentials, timezone sync state, push subscriptions, and APNs alert dispatch.

import crypto from "node:crypto";

import { createApnsClient } from "./apns.js";

const UNIT_RE = /^[0-9A-F]{6}$/;
const TOKEN_HEX_RE = /^[0-9a-f]{64}$/i;
const KEY_ID_RE = /^[0-9a-f]{16}$/i;
const DEVICE_TOKEN_RE = /^[0-9a-f]{32,256}$/i;

export const SAFETY_ACTIVE_COOLDOWN_MS = 15 * 60_000;
export const SAFETY_RETRIGGER_DEBOUNCE_MS = 60_000;
export const LOW_FLAVOR_ACTIVE_COOLDOWN_MS = 6 * 3600_000;
export const LOW_FLAVOR_RETRIGGER_DEBOUNCE_MS = 15 * 60_000;
export const TEST_PUSH_RATE_LIMIT_MS = 15_000;

export const ALERT_CATALOG = Object.freeze({
  gas_alarm: Object.freeze({
    category: "urgent",
    title: "Gas alarm",
    body: "Check your soda machine now. Dispensing and cycles are paused.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  water_leak: Object.freeze({
    category: "urgent",
    title: "Water leak detected",
    body: "Water was detected under your soda machine. Check the machine right away.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  machine_offline: Object.freeze({
    category: "urgent",
    title: "Soda machine offline",
    body: "Your soda machine has been offline for 30 minutes. Check power and Wi-Fi.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  no_water: Object.freeze({
    category: "urgent",
    title: "No water",
    body: "Check the water supply to your soda machine, then tap Try again.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  refill_fault: Object.freeze({
    category: "urgent",
    title: "Refill fault",
    body: "Your soda machine could not refill its carbonator.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  cold_fault: Object.freeze({
    category: "urgent",
    title: "Cooling needs attention",
    body: "Your soda machine reported a cooling fault.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  warm_tank: Object.freeze({
    category: "urgent",
    title: "Soda machine warming up",
    body: "Tank temperature is above normal. Check the machine.",
    interruptionLevel: "time-sensitive",
    urgent: true,
  }),
  low_flavor_a: Object.freeze({
    category: "low_flavor",
    title: "Flavor 1 running low",
    body: "Refill Flavor 1 soon so pours stay full strength.",
    interruptionLevel: "active",
    urgent: false,
  }),
  low_flavor_b: Object.freeze({
    category: "low_flavor",
    title: "Flavor 2 running low",
    body: "Refill Flavor 2 soon so pours stay full strength.",
    interruptionLevel: "active",
    urgent: false,
  }),
});

export function isValidUnit(unit) {
  return typeof unit === "string" && UNIT_RE.test(unit) && unit !== "000000";
}

export function isValidTokenHex(tokenHex) {
  return typeof tokenHex === "string" && TOKEN_HEX_RE.test(tokenHex);
}

export function isValidKeyId(keyId) {
  return typeof keyId === "string" && KEY_ID_RE.test(keyId);
}

export function isValidDeviceToken(deviceToken) {
  return typeof deviceToken === "string" && DEVICE_TOKEN_RE.test(deviceToken);
}

export function isValidTzMin(tzMin) {
  return typeof tzMin === "number" && Number.isInteger(tzMin) && tzMin >= -720 && tzMin <= 840;
}

export function hashTokenHex(tokenHex) {
  return crypto.createHash("sha256").update(Buffer.from(tokenHex, "hex")).digest("hex");
}

function hashesEqual(aHex, bHex) {
  if (typeof aHex !== "string" || typeof bHex !== "string" || aHex.length !== 64 || bHex.length !== 64) {
    return false;
  }
  return crypto.timingSafeEqual(Buffer.from(aHex, "hex"), Buffer.from(bHex, "hex"));
}

function sanitizeShortText(value) {
  return typeof value === "string" ? value.trim().slice(0, 64) : "";
}

function extractFlavorNames(raw) {
  if (!Array.isArray(raw)) return null;
  const f1 = typeof raw[0] === "string" ? sanitizeShortText(raw[0]) : undefined;
  const f2 = typeof raw[1] === "string" ? sanitizeShortText(raw[1]) : undefined;
  if (f1 === undefined && f2 === undefined) return null;
  return [f1, f2];
}

function isValidFlavorNamesField(raw) {
  if (!Array.isArray(raw) || raw.length !== 2) return false;
  return raw.every((v) => v === null || v === undefined || typeof v === "string");
}

function parseEnvBool(raw) {
  if (typeof raw === "boolean") return raw;
  if (typeof raw !== "string") return false;
  const v = raw.trim().toLowerCase();
  return v === "1" || v === "true" || v === "yes" || v === "on";
}

function resolveSubtitle(rawName) {
  const name = sanitizeShortText(rawName);
  if (!name || name.toLowerCase() === "soda machine") return undefined;
  return name;
}

const SCHEMA_SQL = `
  CREATE TABLE IF NOT EXISTS cloud_machines (
    unit TEXT PRIMARY KEY,
    token_hash TEXT NOT NULL,
    name TEXT NOT NULL DEFAULT '',
    fw TEXT NOT NULL DEFAULT '',
    tz_offset_min INTEGER,
    flavor1_name TEXT NOT NULL DEFAULT '',
    flavor2_name TEXT NOT NULL DEFAULT '',
    last_seen TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
  );
  ALTER TABLE cloud_machines ADD COLUMN IF NOT EXISTS flavor1_name TEXT NOT NULL DEFAULT '';
  ALTER TABLE cloud_machines ADD COLUMN IF NOT EXISTS flavor2_name TEXT NOT NULL DEFAULT '';
  CREATE TABLE IF NOT EXISTS cloud_push_subscriptions (
    unit TEXT NOT NULL,
    key_id TEXT NOT NULL,
    device_token TEXT NOT NULL,
    enabled BOOLEAN NOT NULL DEFAULT TRUE,
    low_flavor BOOLEAN NOT NULL DEFAULT FALSE,
    sandbox BOOLEAN NOT NULL DEFAULT FALSE,
    tz_offset_min INTEGER,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (unit, key_id, device_token)
  );
  CREATE INDEX IF NOT EXISTS cloud_push_subscriptions_unit_idx
    ON cloud_push_subscriptions (unit);
  CREATE TABLE IF NOT EXISTS cloud_revoked_keys (
    unit TEXT NOT NULL,
    key_id TEXT NOT NULL,
    revoked_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (unit, key_id)
  );
`;

export function mountCloudPush(
  app,
  { pool = null, apns = null, now = () => Date.now(), criticalGasAlarm } = {},
) {
  const apnsClient = apns || createApnsClient({ now });
  const machines = new Map(); // unit -> { unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name, lastSeen }
  const subscriptions = new Map(); // unit -> Map<`${keyId}:${deviceToken}`, sub>
  const revokedKeys = new Map(); // unit -> Set<keyId>
  const loadedRevokedUnits = new Set();
  const alertStates = new Map(); // `${unit}:${code}` -> { active, lastSentAt }
  const testPushLastSent = new Map(); // `${unit}:${keyId}` -> timestampMs

  let pushTimeToUnit = null;
  let schemaReady = !pool;
  let schemaInitPromise = null;

  function isCriticalGasAlarm() {
    if (criticalGasAlarm !== undefined) return Boolean(criticalGasAlarm);
    return parseEnvBool(process.env.APNS_CRITICAL_GAS_ALARM);
  }

  function clearUnitAlertStates(unit) {
    const prefix = `${unit}:`;
    for (const key of alertStates.keys()) {
      if (key.startsWith(prefix)) alertStates.delete(key);
    }
  }

  function clearUnitTestPushLimits(unit) {
    const prefix = `${unit}:`;
    for (const key of testPushLastSent.keys()) {
      if (key.startsWith(prefix)) testPushLastSent.delete(key);
    }
  }

  function setTimePusher(fn) {
    pushTimeToUnit = typeof fn === "function" ? fn : null;
  }

  function isApnsConfigured() {
    return apnsClient.isConfigured();
  }

  async function ensureSchema() {
    if (!pool || schemaReady) return;
    if (!schemaInitPromise) {
      schemaInitPromise = pool.query(SCHEMA_SQL)
        .then(() => {
          schemaReady = true;
          console.log("[cloud] schema ready");
        })
        .finally(() => {
          schemaInitPromise = null;
        });
    }
    return schemaInitPromise;
  }

  if (pool) {
    (async () => {
      for (let attempt = 1; attempt <= 30; attempt++) {
        try {
          await ensureSchema();
          return;
        } catch (err) {
          console.log(`[cloud] schema init attempt ${attempt} failed: ${err.code || err.message}`);
          await new Promise((resolve) => {
            const t = setTimeout(resolve, 2000);
            t.unref?.();
          });
        }
      }
      console.error("[cloud] schema init giving up after 30 attempts");
    })();
  }

  function mapMachineRow(row) {
    return {
      unit: row.unit,
      tokenHash: row.token_hash,
      name: row.name || "",
      fw: row.fw || "",
      tzMin: row.tz_offset_min === null || row.tz_offset_min === undefined ? null : Number(row.tz_offset_min),
      flavor1Name: row.flavor1_name || "",
      flavor2Name: row.flavor2_name || "",
      lastSeen: row.last_seen ? new Date(row.last_seen) : new Date(now()),
    };
  }

  async function fetchMachine(unit) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        "SELECT unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen FROM cloud_machines WHERE unit = $1",
        [unit],
      );
      if (rows.length === 0) {
        machines.delete(unit);
        return null;
      }
      const mapped = mapMachineRow(rows[0]);
      machines.set(unit, mapped);
      return mapped;
    }
    return machines.get(unit) ?? null;
  }

  async function insertMachineRecord({ unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name }) {
    if (pool) {
      await ensureSchema();
      const inserted = await pool.query(
        `INSERT INTO cloud_machines (unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen)
         VALUES ($1, $2, $3, $4, $5, $6, $7, NOW())
         ON CONFLICT (unit) DO NOTHING
         RETURNING unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen`,
        [unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name],
      );
      if (inserted.rows.length === 1) {
        const record = mapMachineRow(inserted.rows[0]);
        machines.set(unit, record);
        return record;
      }
      return null;
    }
    const record = {
      unit,
      tokenHash,
      name,
      fw,
      tzMin,
      flavor1Name,
      flavor2Name,
      lastSeen: new Date(now()),
    };
    machines.set(unit, record);
    return record;
  }

  async function verifyOrRegisterMachine(unit, tokenHex, meta = {}) {
    if (!isValidUnit(unit) || !isValidTokenHex(tokenHex)) {
      return { ok: false, reason: "invalid" };
    }
    const tokenHash = hashTokenHex(tokenHex);
    const metaName = sanitizeShortText(meta.name);
    const metaFw = sanitizeShortText(meta.fw);
    const metaTzMin = isValidTzMin(meta.tzMin) ? meta.tzMin : null;
    const parsedFlavors = extractFlavorNames(meta.flavorNames);

    let existing = await fetchMachine(unit);
    if (!existing) {
      const created = await insertMachineRecord({
        unit,
        tokenHash,
        name: metaName,
        fw: metaFw,
        tzMin: metaTzMin,
        flavor1Name: parsedFlavors?.[0] ?? "",
        flavor2Name: parsedFlavors?.[1] ?? "",
      });
      if (created) {
        return {
          ok: true,
          tzMin: created.tzMin,
          name: created.name,
          fw: created.fw,
          flavorNames: [created.flavor1Name, created.flavor2Name],
        };
      }
      existing = await fetchMachine(unit);
    }

    if (!existing || !hashesEqual(tokenHash, existing.tokenHash)) {
      return { ok: false, reason: "auth_failed" };
    }

    const nextName = metaName || existing.name;
    const nextFw = metaFw || existing.fw;
    const nextFlavor1 = parsedFlavors && parsedFlavors[0] !== undefined
      ? parsedFlavors[0]
      : existing.flavor1Name;
    const nextFlavor2 = parsedFlavors && parsedFlavors[1] !== undefined
      ? parsedFlavors[1]
      : existing.flavor2Name;
    const updated = {
      ...existing,
      name: nextName,
      fw: nextFw,
      flavor1Name: nextFlavor1,
      flavor2Name: nextFlavor2,
      lastSeen: new Date(now()),
    };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET name = $2, fw = $3, flavor1_name = $4, flavor2_name = $5, last_seen = NOW() WHERE unit = $1",
        [unit, nextName, nextFw, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(unit, updated);
    return {
      ok: true,
      tzMin: updated.tzMin,
      name: updated.name,
      fw: updated.fw,
      flavorNames: [updated.flavor1Name, updated.flavor2Name],
    };
  }

  async function verifyRegisteredMachine(unit, tokenHex) {
    if (!isValidUnit(unit) || !isValidTokenHex(tokenHex)) {
      return { status: "invalid" };
    }
    const existing = await fetchMachine(unit);
    if (!existing) {
      return { status: "not_found" };
    }
    const tokenHash = hashTokenHex(tokenHex);
    if (!hashesEqual(tokenHash, existing.tokenHash)) {
      return { status: "mismatch" };
    }
    return {
      status: "matched",
      tzMin: existing.tzMin,
      name: existing.name,
      fw: existing.fw,
      flavorNames: [existing.flavor1Name, existing.flavor2Name],
    };
  }

  async function updateMachineMeta(unit, meta = {}) {
    if (!isValidUnit(unit)) {
      return { ok: false, reason: "invalid" };
    }
    const existing = await fetchMachine(unit);
    if (!existing) {
      return { ok: false, reason: "not_found" };
    }
    const parsedFlavors = extractFlavorNames(meta.flavorNames);
    const nextName = typeof meta.name === "string" ? sanitizeShortText(meta.name) : existing.name;
    const nextFw = typeof meta.fw === "string" && meta.fw.trim() ? sanitizeShortText(meta.fw) : existing.fw;
    const nextFlavor1 = parsedFlavors && parsedFlavors[0] !== undefined
      ? parsedFlavors[0]
      : existing.flavor1Name;
    const nextFlavor2 = parsedFlavors && parsedFlavors[1] !== undefined
      ? parsedFlavors[1]
      : existing.flavor2Name;
    const updated = {
      ...existing,
      name: nextName,
      fw: nextFw,
      flavor1Name: nextFlavor1,
      flavor2Name: nextFlavor2,
      lastSeen: new Date(now()),
    };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET name = $2, fw = $3, flavor1_name = $4, flavor2_name = $5, last_seen = NOW() WHERE unit = $1",
        [unit, nextName, nextFw, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(unit, updated);
    return {
      ok: true,
      name: updated.name,
      fw: updated.fw,
      flavorNames: [updated.flavor1Name, updated.flavor2Name],
    };
  }

  async function commitRekey(unit, existing, newHash, { clearMeta = false, name, fw, flavorNames } = {}) {
    const parsedFlavors = clearMeta ? null : extractFlavorNames(flavorNames);
    const nextName = clearMeta ? "" : (sanitizeShortText(name) || existing.name);
    const nextFw = sanitizeShortText(fw) || existing.fw;
    const nextTzMin = clearMeta ? null : existing.tzMin;
    const nextFlavor1 = clearMeta
      ? ""
      : (parsedFlavors && parsedFlavors[0] !== undefined ? parsedFlavors[0] : existing.flavor1Name);
    const nextFlavor2 = clearMeta
      ? ""
      : (parsedFlavors && parsedFlavors[1] !== undefined ? parsedFlavors[1] : existing.flavor2Name);

    const updated = {
      ...existing,
      tokenHash: newHash,
      name: nextName,
      fw: nextFw,
      tzMin: nextTzMin,
      flavor1Name: nextFlavor1,
      flavor2Name: nextFlavor2,
      lastSeen: new Date(now()),
    };
    if (pool) {
      await ensureSchema();
      await pool.query(
        `UPDATE cloud_machines
         SET token_hash = $2, name = $3, fw = $4, tz_offset_min = $5,
             flavor1_name = $6, flavor2_name = $7, last_seen = NOW()
         WHERE unit = $1`,
        [unit, newHash, nextName, nextFw, nextTzMin, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(unit, updated);
    await deleteSubscriptionsForUnit(unit);
    await clearRevokedKeysForUnit(unit);
    clearUnitAlertStates(unit);
    clearUnitTestPushLimits(unit);
    return { ok: true, tzMin: updated.tzMin, name: updated.name, fw: updated.fw };
  }

  async function rekeyMachine(unit, oldTokenHex, newTokenHex, { clearMeta = false, name, fw, flavorNames } = {}) {
    if (!isValidUnit(unit) || !isValidTokenHex(oldTokenHex) || !isValidTokenHex(newTokenHex)) {
      return { ok: false, reason: "invalid" };
    }
    const oldHash = hashTokenHex(oldTokenHex);
    const newHash = hashTokenHex(newTokenHex);

    let existing = await fetchMachine(unit);
    if (!existing) {
      const parsedFlavors = clearMeta ? null : extractFlavorNames(flavorNames);
      const created = await insertMachineRecord({
        unit,
        tokenHash: newHash,
        name: clearMeta ? "" : sanitizeShortText(name),
        fw: sanitizeShortText(fw),
        tzMin: null,
        flavor1Name: parsedFlavors?.[0] ?? "",
        flavor2Name: parsedFlavors?.[1] ?? "",
      });
      if (created) {
        await deleteSubscriptionsForUnit(unit);
        await clearRevokedKeysForUnit(unit);
        clearUnitAlertStates(unit);
        clearUnitTestPushLimits(unit);
        return { ok: true, tzMin: created.tzMin, name: created.name, fw: created.fw };
      }
      existing = await fetchMachine(unit);
    }

    if (!existing || !hashesEqual(oldHash, existing.tokenHash)) {
      return { ok: false, reason: "auth_failed" };
    }

    return commitRekey(unit, existing, newHash, { clearMeta, name, fw, flavorNames });
  }

  async function rekeyAuthenticatedMachine(unit, newTokenHex, { clearMeta = false } = {}) {
    if (!isValidUnit(unit) || !isValidTokenHex(newTokenHex)) {
      return { ok: false, reason: "invalid" };
    }
    const newHash = hashTokenHex(newTokenHex);
    let existing = await fetchMachine(unit);
    if (!existing) {
      const created = await insertMachineRecord({
        unit,
        tokenHash: newHash,
        name: "",
        fw: "",
        tzMin: null,
        flavor1Name: "",
        flavor2Name: "",
      });
      if (created) {
        await deleteSubscriptionsForUnit(unit);
        await clearRevokedKeysForUnit(unit);
        clearUnitAlertStates(unit);
        clearUnitTestPushLimits(unit);
        return { ok: true, tzMin: created.tzMin, name: created.name, fw: created.fw };
      }
      existing = await fetchMachine(unit);
    }
    if (!existing) {
      return { ok: false, reason: "not_found" };
    }
    return commitRekey(unit, existing, newHash, { clearMeta });
  }

  async function deleteMachine(unit) {
    if (!isValidUnit(unit)) {
      return { ok: false, reason: "invalid" };
    }
    await deleteSubscriptionsForUnit(unit);
    await clearRevokedKeysForUnit(unit);
    if (pool) {
      await ensureSchema();
      await pool.query("DELETE FROM cloud_machines WHERE unit = $1", [unit]);
    }
    machines.delete(unit);
    clearUnitAlertStates(unit);
    clearUnitTestPushLimits(unit);
    return { ok: true };
  }

  async function updateMachineTimezone(unit, tzMin) {
    if (!isValidUnit(unit) || !isValidTzMin(tzMin)) {
      return { changed: false, tzMin: null };
    }
    const existing = await fetchMachine(unit);
    if (!existing) {
      return { changed: false, tzMin: null };
    }
    if (existing.tzMin === tzMin) {
      return { changed: false, tzMin };
    }
    const updated = { ...existing, tzMin, lastSeen: new Date(now()) };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET tz_offset_min = $2, last_seen = NOW() WHERE unit = $1",
        [unit, tzMin],
      );
    }
    machines.set(unit, updated);
    return { changed: true, tzMin };
  }

  function getMachineTzMin(unit) {
    return machines.get(unit)?.tzMin ?? null;
  }

  function unitRevokedSet(unit) {
    let set = revokedKeys.get(unit);
    if (!set) {
      set = new Set();
      revokedKeys.set(unit, set);
    }
    return set;
  }

  async function ensureRevokedLoaded(unit) {
    if (!pool || loadedRevokedUnits.has(unit)) return;
    await ensureSchema();
    const { rows } = await pool.query(
      "SELECT key_id FROM cloud_revoked_keys WHERE unit = $1",
      [unit],
    );
    const set = unitRevokedSet(unit);
    for (const row of rows) {
      if (typeof row.key_id === "string" && row.key_id) {
        set.add(row.key_id.toLowerCase());
      }
    }
    loadedRevokedUnits.add(unit);
  }

  async function isKeyRevoked(unit, keyId) {
    if (!isValidUnit(unit) || !isValidKeyId(keyId)) return false;
    await ensureRevokedLoaded(unit);
    return revokedKeys.get(unit)?.has(keyId.toLowerCase()) === true;
  }

  async function revokePhoneKey(unit, keyId) {
    if (!isValidUnit(unit) || !isValidKeyId(keyId)) return;
    const normKeyId = keyId.toLowerCase();
    if (pool) {
      await ensureSchema();
      await pool.query(
        `INSERT INTO cloud_revoked_keys (unit, key_id, revoked_at)
         VALUES ($1, $2, NOW())
         ON CONFLICT (unit, key_id) DO UPDATE SET revoked_at = NOW()`,
        [unit, normKeyId],
      );
    }
    unitRevokedSet(unit).add(normKeyId);
    await deleteSubscriptions({ unit, keyId: normKeyId });
  }

  async function clearRevokedKeysForUnit(unit) {
    if (pool) {
      await ensureSchema();
      await pool.query("DELETE FROM cloud_revoked_keys WHERE unit = $1", [unit]);
    }
    revokedKeys.delete(unit);
    loadedRevokedUnits.delete(unit);
  }

  function unitSubMap(unit) {
    let map = subscriptions.get(unit);
    if (!map) {
      map = new Map();
      subscriptions.set(unit, map);
    }
    return map;
  }

  async function upsertSubscription({ unit, keyId, deviceToken, enabled, lowFlavor, sandbox, tzMin }) {
    const normKeyId = keyId.toLowerCase();
    const normDeviceToken = deviceToken.toLowerCase();
    const record = {
      unit,
      keyId: normKeyId,
      deviceToken: normDeviceToken,
      enabled: Boolean(enabled),
      lowFlavor: Boolean(lowFlavor),
      sandbox: Boolean(sandbox),
      tzMin: isValidTzMin(tzMin) ? tzMin : null,
      updatedAt: new Date(now()),
    };

    if (pool) {
      await ensureSchema();
      await pool.query(
        `INSERT INTO cloud_push_subscriptions
           (unit, key_id, device_token, enabled, low_flavor, sandbox, tz_offset_min, updated_at)
         VALUES ($1, $2, $3, $4, $5, $6, $7, NOW())
         ON CONFLICT (unit, key_id, device_token)
         DO UPDATE SET
           enabled = EXCLUDED.enabled,
           low_flavor = EXCLUDED.low_flavor,
           sandbox = EXCLUDED.sandbox,
           tz_offset_min = COALESCE(EXCLUDED.tz_offset_min, cloud_push_subscriptions.tz_offset_min),
           updated_at = NOW()`,
        [unit, normKeyId, normDeviceToken, record.enabled, record.lowFlavor, record.sandbox, record.tzMin],
      );
    }
    unitSubMap(unit).set(`${normKeyId}:${normDeviceToken}`, record);
    return record;
  }

  async function deleteSubscriptions({ unit, keyId, deviceToken }) {
    const normKeyId = keyId ? keyId.toLowerCase() : null;
    const normDeviceToken = deviceToken ? deviceToken.toLowerCase() : null;

    if (pool) {
      await ensureSchema();
      if (normKeyId && normDeviceToken) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE unit = $1 AND key_id = $2 AND device_token = $3",
          [unit, normKeyId, normDeviceToken],
        );
      } else if (normKeyId) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE unit = $1 AND key_id = $2",
          [unit, normKeyId],
        );
      } else if (normDeviceToken) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE unit = $1 AND device_token = $2",
          [unit, normDeviceToken],
        );
      }
    }

    const map = subscriptions.get(unit);
    if (map) {
      for (const [k, sub] of map) {
        if (normKeyId && sub.keyId !== normKeyId) continue;
        if (normDeviceToken && sub.deviceToken !== normDeviceToken) continue;
        map.delete(k);
      }
      if (map.size === 0) subscriptions.delete(unit);
    }
  }

  async function deleteSubscriptionsForUnit(unit) {
    if (!isValidUnit(unit)) return;
    if (pool) {
      await ensureSchema();
      await pool.query(
        "DELETE FROM cloud_push_subscriptions WHERE unit = $1",
        [unit],
      );
    }
    subscriptions.delete(unit);
  }

  async function getSubscriptions(unit) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        `SELECT unit, key_id, device_token, enabled, low_flavor, sandbox, tz_offset_min, updated_at
         FROM cloud_push_subscriptions
         WHERE unit = $1`,
        [unit],
      );
      const map = new Map();
      for (const row of rows) {
        const sub = {
          unit: row.unit,
          keyId: row.key_id,
          deviceToken: row.device_token,
          enabled: Boolean(row.enabled),
          lowFlavor: Boolean(row.low_flavor),
          sandbox: Boolean(row.sandbox),
          tzMin: row.tz_offset_min === null || row.tz_offset_min === undefined ? null : Number(row.tz_offset_min),
          updatedAt: row.updated_at ? new Date(row.updated_at) : new Date(now()),
        };
        map.set(`${sub.keyId}:${sub.deviceToken}`, sub);
      }
      if (map.size > 0) subscriptions.set(unit, map);
      else subscriptions.delete(unit);
      return [...map.values()];
    }
    const map = subscriptions.get(unit);
    return map ? [...map.values()] : [];
  }

  async function pruneDeadToken(unit, deviceToken) {
    await deleteSubscriptions({ unit, deviceToken });
  }

  async function handleMachineAlert(unit, msg = {}) {
    if (!isValidUnit(unit)) return { sent: 0, skipped: "invalid_unit" };
    const code = typeof msg.code === "string" ? msg.code.trim() : "";
    const spec = ALERT_CATALOG[code];
    if (!spec) return { sent: 0, skipped: "unknown_code" };

    if (msg.flavorNames !== undefined) {
      await updateMachineMeta(unit, { flavorNames: msg.flavorNames });
    }

    const active = Boolean(msg.active);
    const stateKey = `${unit}:${code}`;
    const prev = alertStates.get(stateKey) || { active: false, lastSentAt: 0 };

    if (!active) {
      alertStates.set(stateKey, { active: false, lastSentAt: prev.lastSentAt });
      return { sent: 0, cleared: true };
    }

    const nowMs = now();
    const isLowFlavor = spec.category === "low_flavor";
    const activeCooldownMs = isLowFlavor ? LOW_FLAVOR_ACTIVE_COOLDOWN_MS : SAFETY_ACTIVE_COOLDOWN_MS;
    const retriggerDebounceMs = isLowFlavor ? LOW_FLAVOR_RETRIGGER_DEBOUNCE_MS : SAFETY_RETRIGGER_DEBOUNCE_MS;

    if (prev.lastSentAt > 0) {
      const elapsed = nowMs - prev.lastSentAt;
      if (prev.active && elapsed < activeCooldownMs) {
        return { sent: 0, skipped: "cooldown" };
      }
      if (!prev.active && elapsed < retriggerDebounceMs) {
        return { sent: 0, skipped: "debounce" };
      }
    }

    const subs = await getSubscriptions(unit);
    const byDeviceToken = new Map();
    for (const sub of subs) {
      if (!sub.enabled) continue;
      if (isLowFlavor && !sub.lowFlavor) continue;
      const existing = byDeviceToken.get(sub.deviceToken);
      if (!existing || sub.updatedAt >= existing.updatedAt) {
        byDeviceToken.set(sub.deviceToken, sub);
      }
    }
    const targets = [...byDeviceToken.values()];

    if (targets.length === 0) {
      alertStates.set(stateKey, { active: true, lastSentAt: prev.lastSentAt });
      return { sent: 0, total: 0, pruned: 0, failed: 0 };
    }

    alertStates.set(stateKey, { active: true, lastSentAt: nowMs });

    let machine = machines.get(unit) || null;
    if (!machine && pool) {
      machine = await fetchMachine(unit);
    }

    let title = spec.title;
    let body = spec.body;
    if (code === "low_flavor_a" || code === "low_flavor_b") {
      const fallback = code === "low_flavor_a" ? "Flavor 1" : "Flavor 2";
      const storedFlavor = code === "low_flavor_a" ? machine?.flavor1Name : machine?.flavor2Name;
      const label = sanitizeShortText(msg.flavor) || sanitizeShortText(storedFlavor) || fallback;
      title = `${label} running low`;
      body = `Refill ${label} soon so pours stay full strength.`;
    }

    const subtitle = resolveSubtitle(msg.name || machine?.name || "");
    const critical = code === "gas_alarm" && isCriticalGasAlarm();
    const results = await Promise.all(
      targets.map(async (sub) => {
        const res = await apnsClient.send({
          deviceToken: sub.deviceToken,
          title,
          subtitle,
          body,
          sound: "default",
          interruptionLevel: spec.interruptionLevel,
          critical,
          priority: 10,
          sandbox: sub.sandbox,
          data: {
            unit,
            code,
            urgent: spec.urgent,
          },
        });
        if (res.deadToken) {
          await pruneDeadToken(unit, sub.deviceToken);
        }
        return res;
      }),
    );

    const sent = results.filter((r) => r.ok).length;
    const pruned = results.filter((r) => r.deadToken).length;
    const failed = results.filter((r) => !r.ok && !r.skipped).length;
    return { sent, failed, pruned, total: targets.length };
  }

  if (app) {
    app.put("/api/cloud/push", async (req, res) => {
      res.set("Cache-Control", "no-store");
      const body = req.body && typeof req.body === "object" ? req.body : {};
      const { unit, token, keyId, deviceToken, enabled, lowFlavor, tzMin, sandbox, flavorNames } = body;

      if (!isValidUnit(unit)) {
        return res.status(400).json({ error: "invalid unit" });
      }
      if (!isValidTokenHex(token)) {
        return res.status(400).json({ error: "invalid token" });
      }
      if (!isValidKeyId(keyId)) {
        return res.status(400).json({ error: "invalid keyId" });
      }
      if (enabled !== undefined && typeof enabled !== "boolean") {
        return res.status(400).json({ error: "invalid enabled" });
      }
      const isEnabled = enabled === undefined ? true : enabled;
      if (lowFlavor !== undefined && typeof lowFlavor !== "boolean") {
        return res.status(400).json({ error: "invalid lowFlavor" });
      }
      if (sandbox !== undefined && typeof sandbox !== "boolean") {
        return res.status(400).json({ error: "invalid sandbox" });
      }
      if (tzMin !== undefined && tzMin !== null && !isValidTzMin(tzMin)) {
        return res.status(400).json({ error: "invalid tzMin" });
      }
      if (flavorNames !== undefined && flavorNames !== null && !isValidFlavorNamesField(flavorNames)) {
        return res.status(400).json({ error: "invalid flavorNames" });
      }

      const isClearingEmptyToken = deviceToken === "" && isEnabled === false;
      if (!isClearingEmptyToken && !isValidDeviceToken(deviceToken)) {
        return res.status(400).json({ error: "invalid deviceToken" });
      }

      try {
        const auth = await verifyOrRegisterMachine(unit, token, { flavorNames });
        if (!auth.ok) {
          return res.status(403).json({ error: "auth_failed" });
        }
        if (await isKeyRevoked(unit, keyId)) {
          return res.status(403).json({ error: "revoked" });
        }

        if (isClearingEmptyToken) {
          await deleteSubscriptions({ unit, keyId });
        } else {
          await upsertSubscription({
            unit,
            keyId,
            deviceToken,
            enabled: isEnabled,
            lowFlavor: Boolean(lowFlavor),
            sandbox: Boolean(sandbox),
            tzMin: isValidTzMin(tzMin) ? tzMin : null,
          });
        }

        if (isValidTzMin(tzMin)) {
          const tzUpdate = await updateMachineTimezone(unit, tzMin);
          if (tzUpdate.changed && pushTimeToUnit) {
            pushTimeToUnit(unit, tzMin);
          }
        }

        return res.json({ ok: true, apnsConfigured: isApnsConfigured() });
      } catch (err) {
        console.error("[cloud-push] PUT error:", err);
        return res.status(500).json({ error: "internal error" });
      }
    });

    app.delete("/api/cloud/push", async (req, res) => {
      res.set("Cache-Control", "no-store");
      const body = req.body && typeof req.body === "object" ? req.body : {};
      const { unit, token, keyId, deviceToken } = body;

      if (!isValidUnit(unit)) {
        return res.status(400).json({ error: "invalid unit" });
      }
      if (!isValidTokenHex(token)) {
        return res.status(400).json({ error: "invalid token" });
      }
      if (keyId !== undefined && keyId !== "" && !isValidKeyId(keyId)) {
        return res.status(400).json({ error: "invalid keyId" });
      }
      if (deviceToken !== undefined && deviceToken !== "" && !isValidDeviceToken(deviceToken)) {
        return res.status(400).json({ error: "invalid deviceToken" });
      }
      const hasKeyId = typeof keyId === "string" && keyId.length > 0;
      const hasDeviceToken = typeof deviceToken === "string" && deviceToken.length > 0;
      if (!hasKeyId && !hasDeviceToken) {
        return res.status(400).json({ error: "keyId or deviceToken required" });
      }

      try {
        const auth = await verifyRegisteredMachine(unit, token);
        if (auth.status === "mismatch" || auth.status === "invalid") {
          return res.status(403).json({ error: "auth_failed" });
        }
        if (auth.status === "matched") {
          await deleteSubscriptions({
            unit,
            keyId: hasKeyId ? keyId : null,
            deviceToken: hasDeviceToken ? deviceToken : null,
          });
        }
        return res.json({ ok: true });
      } catch (err) {
        console.error("[cloud-push] DELETE error:", err);
        return res.status(500).json({ error: "internal error" });
      }
    });

    app.post("/api/cloud/tz", async (req, res) => {
      res.set("Cache-Control", "no-store");
      const body = req.body && typeof req.body === "object" ? req.body : {};
      const { unit, token, tzMin } = body;

      if (!isValidUnit(unit)) {
        return res.status(400).json({ error: "invalid unit" });
      }
      if (!isValidTokenHex(token)) {
        return res.status(400).json({ error: "invalid token" });
      }
      if (!isValidTzMin(tzMin)) {
        return res.status(400).json({ error: "invalid tzMin" });
      }

      try {
        const auth = await verifyOrRegisterMachine(unit, token);
        if (!auth.ok) {
          return res.status(403).json({ error: "auth_failed" });
        }
        if (isValidKeyId(body.keyId) && (await isKeyRevoked(unit, body.keyId))) {
          return res.status(403).json({ error: "revoked" });
        }
        const tzUpdate = await updateMachineTimezone(unit, tzMin);
        if (tzUpdate.changed && pushTimeToUnit) {
          pushTimeToUnit(unit, tzMin);
        }
        return res.json({ ok: true, changed: tzUpdate.changed, tzMin: tzUpdate.tzMin });
      } catch (err) {
        console.error("[cloud-push] POST /api/cloud/tz error:", err);
        return res.status(500).json({ error: "internal error" });
      }
    });

    app.post("/api/cloud/push/test", async (req, res) => {
      res.set("Cache-Control", "no-store");
      const body = req.body && typeof req.body === "object" ? req.body : {};
      const { unit, token, keyId, deviceToken, sandbox } = body;

      if (!isValidUnit(unit)) {
        return res.status(400).json({ error: "invalid unit" });
      }
      if (!isValidTokenHex(token)) {
        return res.status(400).json({ error: "invalid token" });
      }
      if (!isValidKeyId(keyId)) {
        return res.status(400).json({ error: "invalid keyId" });
      }
      if (!isValidDeviceToken(deviceToken)) {
        return res.status(400).json({ error: "invalid deviceToken" });
      }
      if (sandbox !== undefined && typeof sandbox !== "boolean") {
        return res.status(400).json({ error: "invalid sandbox" });
      }

      try {
        const auth = await verifyOrRegisterMachine(unit, token);
        if (!auth.ok) {
          return res.status(403).json({ error: "auth_failed" });
        }
        if (await isKeyRevoked(unit, keyId)) {
          return res.status(403).json({ error: "revoked" });
        }

        const normKeyId = keyId.toLowerCase();
        const rateKey = `${unit}:${normKeyId}`;
        const nowMs = now();
        const lastAt = testPushLastSent.get(rateKey);
        if (lastAt !== undefined && nowMs - lastAt < TEST_PUSH_RATE_LIMIT_MS) {
          const retryAfterSec = Math.max(1, Math.ceil((TEST_PUSH_RATE_LIMIT_MS - (nowMs - lastAt)) / 1000));
          res.set("Retry-After", String(retryAfterSec));
          return res.status(429).json({ ok: false, error: "rate_limited", retryAfterSec });
        }
        if (testPushLastSent.size > 1000) {
          for (const [k, ts] of testPushLastSent) {
            if (nowMs - ts >= TEST_PUSH_RATE_LIMIT_MS) testPushLastSent.delete(k);
          }
        }
        testPushLastSent.set(rateKey, nowMs);

        const subtitle = resolveSubtitle(auth.name || machines.get(unit)?.name || "");
        const apnsRes = await apnsClient.send({
          deviceToken: deviceToken.toLowerCase(),
          title: "Test notification",
          subtitle,
          body: "Alerts from your soda machine will appear like this.",
          sound: "default",
          interruptionLevel: "active",
          priority: 10,
          sandbox: Boolean(sandbox),
          data: {
            unit,
            code: "test",
            urgent: false,
          },
        });
        if (apnsRes.deadToken) {
          await pruneDeadToken(unit, deviceToken);
        }
        return res.json({
          ok: apnsRes.ok,
          skipped: apnsRes.skipped,
          status: apnsRes.status,
          reason: apnsRes.reason,
        });
      } catch (err) {
        console.error("[cloud-push] POST /api/cloud/push/test error:", err);
        return res.status(500).json({ error: "internal error" });
      }
    });
  }

  return {
    verifyOrRegisterMachine,
    verifyRegisteredMachine,
    rekeyMachine,
    rekeyAuthenticatedMachine,
    deleteMachine,
    deleteSubscriptions,
    deleteSubscriptionsForUnit,
    revokePhoneKey,
    isKeyRevoked,
    updateMachineTimezone,
    updateMachineMeta,
    getMachineTzMin,
    getSubscriptions,
    handleMachineAlert,
    setTimePusher,
    isApnsConfigured,
    close: () => apnsClient.close(),
  };
}
