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

export const ALERT_CATALOG = Object.freeze({
  gas_alarm: Object.freeze({
    category: "urgent",
    title: "Gas alarm",
    body: "Check your soda machine now. Dispensing and cycles are paused.",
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
    last_seen TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
  );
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
`;

export function mountCloudPush(app, { pool = null, apns = null, now = () => Date.now() } = {}) {
  const apnsClient = apns || createApnsClient({ now });
  const machines = new Map(); // unit -> { unit, tokenHash, name, fw, tzMin, lastSeen }
  const subscriptions = new Map(); // unit -> Map<`${keyId}:${deviceToken}`, sub>
  const alertStates = new Map(); // `${unit}:${code}` -> { active, lastSentAt }

  let pushTimeToUnit = null;
  let schemaReady = !pool;
  let schemaInitPromise = null;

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
      lastSeen: row.last_seen ? new Date(row.last_seen) : new Date(now()),
    };
  }

  async function fetchMachine(unit) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        "SELECT unit, token_hash, name, fw, tz_offset_min, last_seen FROM cloud_machines WHERE unit = $1",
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

  async function verifyOrRegisterMachine(unit, tokenHex, meta = {}) {
    if (!isValidUnit(unit) || !isValidTokenHex(tokenHex)) {
      return { ok: false, reason: "invalid" };
    }
    const tokenHash = hashTokenHex(tokenHex);
    const metaName = sanitizeShortText(meta.name);
    const metaFw = sanitizeShortText(meta.fw);
    const metaTzMin = isValidTzMin(meta.tzMin) ? meta.tzMin : null;

    let existing = await fetchMachine(unit);
    if (!existing) {
      if (pool) {
        const inserted = await pool.query(
          `INSERT INTO cloud_machines (unit, token_hash, name, fw, tz_offset_min, last_seen)
           VALUES ($1, $2, $3, $4, $5, NOW())
           ON CONFLICT (unit) DO NOTHING
           RETURNING unit, token_hash, name, fw, tz_offset_min, last_seen`,
          [unit, tokenHash, metaName, metaFw, metaTzMin],
        );
        if (inserted.rows.length === 1) {
          const record = mapMachineRow(inserted.rows[0]);
          machines.set(unit, record);
          return { ok: true, tzMin: record.tzMin, name: record.name, fw: record.fw };
        }
        existing = await fetchMachine(unit);
      } else {
        const record = {
          unit,
          tokenHash,
          name: metaName,
          fw: metaFw,
          tzMin: metaTzMin,
          lastSeen: new Date(now()),
        };
        machines.set(unit, record);
        return { ok: true, tzMin: record.tzMin, name: record.name, fw: record.fw };
      }
    }

    if (!existing || !hashesEqual(tokenHash, existing.tokenHash)) {
      return { ok: false, reason: "auth_failed" };
    }

    const nextName = metaName || existing.name;
    const nextFw = metaFw || existing.fw;
    const updated = {
      ...existing,
      name: nextName,
      fw: nextFw,
      lastSeen: new Date(now()),
    };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET name = $2, fw = $3, last_seen = NOW() WHERE unit = $1",
        [unit, nextName, nextFw],
      );
    }
    machines.set(unit, updated);
    return { ok: true, tzMin: updated.tzMin, name: updated.name, fw: updated.fw };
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
    return { status: "matched", tzMin: existing.tzMin, name: existing.name, fw: existing.fw };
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

    const subtitle = resolveSubtitle(msg.name || machines.get(unit)?.name || "");
    const results = await Promise.all(
      targets.map(async (sub) => {
        const res = await apnsClient.send({
          deviceToken: sub.deviceToken,
          title: spec.title,
          subtitle,
          body: spec.body,
          sound: "default",
          interruptionLevel: spec.interruptionLevel,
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
      const { unit, token, keyId, deviceToken, enabled, lowFlavor, tzMin, sandbox } = body;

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

      const isClearingEmptyToken = deviceToken === "" && isEnabled === false;
      if (!isClearingEmptyToken && !isValidDeviceToken(deviceToken)) {
        return res.status(400).json({ error: "invalid deviceToken" });
      }

      try {
        const auth = await verifyOrRegisterMachine(unit, token);
        if (!auth.ok) {
          return res.status(403).json({ error: "auth_failed" });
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
  }

  return {
    verifyOrRegisterMachine,
    verifyRegisteredMachine,
    updateMachineTimezone,
    getMachineTzMin,
    getSubscriptions,
    handleMachineAlert,
    setTimePusher,
    isApnsConfigured,
    close: () => apnsClient.close(),
  };
}
