// Cloud machine credentials, Ed25519 provisioned-device auth, timezone sync state,
// push subscriptions, and APNs alert dispatch.

import crypto from "node:crypto";

import { createApnsClient } from "./apns.js";

const UNIT_RE = /^[0-9A-F]{6}$/;
const TOKEN_HEX_RE = /^[0-9a-f]{64}$/i;
const KEY_ID_RE = /^[0-9a-f]{16}$/i;
const DEVICE_TOKEN_RE = /^[0-9a-f]{32,256}$/i;
const ED25519_PUB_RE = /^[0-9a-f]{64}$/;
const ED25519_SIG_RE = /^[0-9a-f]{128}$/;
const CHALLENGE_NONCE_RE = /^[0-9a-f]{32}$/;

// ASN.1 SubjectPublicKeyInfo prefix for a raw 32-byte Ed25519 public key.
const ED25519_SPKI_PREFIX = Buffer.from("302a300506032b6570032100", "hex");

// Offline Device Provisioning CA Ed25519 public key (keyId a95dc6a81b6ddbc9).
// Private key lives outside the repository at
// ~/.config/homesodamachine/cloud-provision-key.pem.
export const DEFAULT_PROVISION_PUBKEY_HEX =
  "8f25db9d44caca9ab7ce6a6c248e0b3bc22737d85a89e8135fd6eed96b1f2bb2";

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
    apnsCategory: "LEAK_ALERT",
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

export function isValidEd25519PubHex(hex) {
  return typeof hex === "string" && ED25519_PUB_RE.test(hex.toLowerCase());
}

export function isValidEd25519SigHex(hex) {
  return typeof hex === "string" && ED25519_SIG_RE.test(hex.toLowerCase());
}

export function isValidNonceHex(hex) {
  return typeof hex === "string" && CHALLENGE_NONCE_RE.test(hex);
}

export function isValidSlotId(slotId) {
  return typeof slotId === "string" && (ED25519_PUB_RE.test(slotId) || /^legacy:[0-9A-F]{6}$/.test(slotId));
}

export function ed25519PublicKeyFromHex(pubHex) {
  if (!isValidEd25519PubHex(pubHex)) return null;
  try {
    const der = Buffer.concat([ED25519_SPKI_PREFIX, Buffer.from(pubHex.toLowerCase(), "hex")]);
    return crypto.createPublicKey({ key: der, format: "der", type: "spki" });
  } catch {
    return null;
  }
}

export function formatDeviceCertMessage(devPubHex) {
  return `hsm-device-v1:${devPubHex.toLowerCase()}`;
}

export function formatMachineAuthMessage({ nonceHex, unit, tokenHex, prevTokenHex = "" }) {
  const prev = prevTokenHex ? prevTokenHex.toLowerCase() : "";
  return `hsm-auth-v1:${nonceHex}:${unit}:${tokenHex.toLowerCase()}:${prev}`;
}

export function verifyDeviceCert(devPubHex, certHex, caPubKeyOrHex) {
  if (!isValidEd25519PubHex(devPubHex) || !isValidEd25519SigHex(certHex)) return false;
  const caKey =
    typeof caPubKeyOrHex === "string"
      ? ed25519PublicKeyFromHex(caPubKeyOrHex)
      : caPubKeyOrHex;
  if (!caKey) return false;
  try {
    return crypto.verify(
      null,
      Buffer.from(formatDeviceCertMessage(devPubHex), "utf8"),
      caKey,
      Buffer.from(certHex.toLowerCase(), "hex"),
    );
  } catch {
    return false;
  }
}

export function verifyMachineChallengeSig({
  devPubHex,
  nonceHex,
  unit,
  tokenHex,
  prevTokenHex = "",
  sigHex,
}) {
  if (
    !isValidEd25519PubHex(devPubHex) ||
    !isValidNonceHex(nonceHex) ||
    !isValidUnit(unit) ||
    !isValidTokenHex(tokenHex) ||
    !isValidEd25519SigHex(sigHex)
  ) {
    return false;
  }
  if (prevTokenHex && !isValidTokenHex(prevTokenHex)) return false;
  const devKey = ed25519PublicKeyFromHex(devPubHex);
  if (!devKey) return false;
  try {
    const msg = formatMachineAuthMessage({ nonceHex, unit, tokenHex, prevTokenHex });
    return crypto.verify(
      null,
      Buffer.from(msg, "utf8"),
      devKey,
      Buffer.from(sigHex.toLowerCase(), "hex"),
    );
  } catch {
    return false;
  }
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
    slot_id TEXT PRIMARY KEY,
    unit TEXT NOT NULL,
    token_hash TEXT NOT NULL,
    name TEXT NOT NULL DEFAULT '',
    fw TEXT NOT NULL DEFAULT '',
    tz_offset_min INTEGER,
    flavor1_name TEXT NOT NULL DEFAULT '',
    flavor2_name TEXT NOT NULL DEFAULT '',
    last_seen TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
  );
  ALTER TABLE cloud_machines ADD COLUMN IF NOT EXISTS slot_id TEXT;
  ALTER TABLE cloud_machines ADD COLUMN IF NOT EXISTS flavor1_name TEXT NOT NULL DEFAULT '';
  ALTER TABLE cloud_machines ADD COLUMN IF NOT EXISTS flavor2_name TEXT NOT NULL DEFAULT '';
  UPDATE cloud_machines SET slot_id = 'legacy:' || unit WHERE slot_id IS NULL;
  ALTER TABLE cloud_machines ALTER COLUMN slot_id SET NOT NULL;
  DO $$
  DECLARE pk_name TEXT; pk_cols TEXT;
  BEGIN
    SELECT c.conname, string_agg(a.attname, ',' ORDER BY u.ord)
      INTO pk_name, pk_cols
    FROM pg_constraint c
    CROSS JOIN LATERAL unnest(c.conkey) WITH ORDINALITY AS u(attnum, ord)
    JOIN pg_attribute a ON a.attrelid = c.conrelid AND a.attnum = u.attnum
    WHERE c.conrelid = 'cloud_machines'::regclass AND c.contype = 'p'
    GROUP BY c.conname;
    IF pk_name IS NOT NULL AND pk_cols <> 'slot_id' THEN
      EXECUTE format('ALTER TABLE cloud_machines DROP CONSTRAINT %I', pk_name);
      ALTER TABLE cloud_machines ADD PRIMARY KEY (slot_id);
    END IF;
  END $$;
  CREATE UNIQUE INDEX IF NOT EXISTS cloud_machines_unit_token_uidx
    ON cloud_machines (unit, token_hash);

  CREATE TABLE IF NOT EXISTS cloud_push_subscriptions (
    slot_id TEXT NOT NULL,
    unit TEXT NOT NULL,
    key_id TEXT NOT NULL,
    device_token TEXT NOT NULL,
    enabled BOOLEAN NOT NULL DEFAULT TRUE,
    low_flavor BOOLEAN NOT NULL DEFAULT FALSE,
    sandbox BOOLEAN NOT NULL DEFAULT FALSE,
    tz_offset_min INTEGER,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (slot_id, key_id, device_token)
  );
  ALTER TABLE cloud_push_subscriptions ADD COLUMN IF NOT EXISTS slot_id TEXT;
  UPDATE cloud_push_subscriptions SET slot_id = 'legacy:' || unit WHERE slot_id IS NULL;
  ALTER TABLE cloud_push_subscriptions ALTER COLUMN slot_id SET NOT NULL;
  DO $$
  DECLARE pk_name TEXT; pk_cols TEXT;
  BEGIN
    SELECT c.conname, string_agg(a.attname, ',' ORDER BY u.ord)
      INTO pk_name, pk_cols
    FROM pg_constraint c
    CROSS JOIN LATERAL unnest(c.conkey) WITH ORDINALITY AS u(attnum, ord)
    JOIN pg_attribute a ON a.attrelid = c.conrelid AND a.attnum = u.attnum
    WHERE c.conrelid = 'cloud_push_subscriptions'::regclass AND c.contype = 'p'
    GROUP BY c.conname;
    IF pk_name IS NOT NULL AND pk_cols <> 'slot_id,key_id,device_token' THEN
      EXECUTE format('ALTER TABLE cloud_push_subscriptions DROP CONSTRAINT %I', pk_name);
      ALTER TABLE cloud_push_subscriptions ADD PRIMARY KEY (slot_id, key_id, device_token);
    END IF;
  END $$;
  CREATE INDEX IF NOT EXISTS cloud_push_subscriptions_slot_idx
    ON cloud_push_subscriptions (slot_id);

  CREATE TABLE IF NOT EXISTS cloud_revoked_keys (
    slot_id TEXT NOT NULL,
    unit TEXT NOT NULL,
    key_id TEXT NOT NULL,
    revoked_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (slot_id, key_id)
  );
  ALTER TABLE cloud_revoked_keys ADD COLUMN IF NOT EXISTS slot_id TEXT;
  UPDATE cloud_revoked_keys SET slot_id = 'legacy:' || unit WHERE slot_id IS NULL;
  ALTER TABLE cloud_revoked_keys ALTER COLUMN slot_id SET NOT NULL;
  DO $$
  DECLARE pk_name TEXT; pk_cols TEXT;
  BEGIN
    SELECT c.conname, string_agg(a.attname, ',' ORDER BY u.ord)
      INTO pk_name, pk_cols
    FROM pg_constraint c
    CROSS JOIN LATERAL unnest(c.conkey) WITH ORDINALITY AS u(attnum, ord)
    JOIN pg_attribute a ON a.attrelid = c.conrelid AND a.attnum = u.attnum
    WHERE c.conrelid = 'cloud_revoked_keys'::regclass AND c.contype = 'p'
    GROUP BY c.conname;
    IF pk_name IS NOT NULL AND pk_cols <> 'slot_id,key_id' THEN
      EXECUTE format('ALTER TABLE cloud_revoked_keys DROP CONSTRAINT %I', pk_name);
      ALTER TABLE cloud_revoked_keys ADD PRIMARY KEY (slot_id, key_id);
    END IF;
  END $$;
`;

export function mountCloudPush(
  app,
  {
    pool = null,
    apns = null,
    now = () => Date.now(),
    criticalGasAlarm,
    provisionPubKeyHex,
  } = {},
) {
  const apnsClient = apns || createApnsClient({ now });
  const rawCaHex = (
    provisionPubKeyHex ||
    process.env.CLOUD_PROVISION_PUBKEY ||
    DEFAULT_PROVISION_PUBKEY_HEX
  ).trim().toLowerCase();
  const provisionCaKey = ed25519PublicKeyFromHex(rawCaHex);
  if (!provisionCaKey) {
    throw new Error("invalid CLOUD_PROVISION_PUBKEY (expected 64-hex raw Ed25519 public key)");
  }

  const machines = new Map(); // slotId -> { slotId, unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name, lastSeen }
  const subscriptions = new Map(); // slotId -> Map<`${keyId}:${deviceToken}`, sub>
  const revokedKeys = new Map(); // slotId -> Set<keyId>
  const loadedRevokedSlots = new Set();
  const alertStates = new Map(); // `${slotId}:${code}` -> { active, lastSentAt }
  const testPushLastSent = new Map(); // `${slotId}:${keyId}` -> timestampMs

  let pushTimeToSlot = null;
  let schemaReady = !pool;
  let schemaInitPromise = null;

  function isCriticalGasAlarm() {
    if (criticalGasAlarm !== undefined) return Boolean(criticalGasAlarm);
    return parseEnvBool(process.env.APNS_CRITICAL_GAS_ALARM);
  }

  function clearSlotAlertStates(slotId) {
    const prefix = `${slotId}:`;
    for (const key of alertStates.keys()) {
      if (key.startsWith(prefix)) alertStates.delete(key);
    }
  }

  function clearSlotTestPushLimits(slotId) {
    const prefix = `${slotId}:`;
    for (const key of testPushLastSent.keys()) {
      if (key.startsWith(prefix)) testPushLastSent.delete(key);
    }
  }

  function setTimePusher(fn) {
    pushTimeToSlot = typeof fn === "function" ? fn : null;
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
      slotId: row.slot_id,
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

  async function fetchMachineBySlot(slotId) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        "SELECT slot_id, unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen FROM cloud_machines WHERE slot_id = $1",
        [slotId],
      );
      if (rows.length === 0) {
        machines.delete(slotId);
        return null;
      }
      const mapped = mapMachineRow(rows[0]);
      machines.set(slotId, mapped);
      return mapped;
    }
    return machines.get(slotId) ?? null;
  }

  async function fetchMachineByUnitAndToken(unit, tokenHash) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        "SELECT slot_id, unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen FROM cloud_machines WHERE unit = $1 AND token_hash = $2",
        [unit, tokenHash],
      );
      if (rows.length === 0) return null;
      const mapped = mapMachineRow(rows[0]);
      machines.set(mapped.slotId, mapped);
      return mapped;
    }
    for (const rec of machines.values()) {
      if (rec.unit === unit && hashesEqual(tokenHash, rec.tokenHash)) {
        return rec;
      }
    }
    return null;
  }

  async function hasAnyMachineForUnit(unit) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        "SELECT 1 FROM cloud_machines WHERE unit = $1 LIMIT 1",
        [unit],
      );
      return rows.length > 0;
    }
    for (const rec of machines.values()) {
      if (rec.unit === unit) return true;
    }
    return false;
  }

  async function insertMachineRecord({ slotId, unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name }) {
    if (pool) {
      await ensureSchema();
      const inserted = await pool.query(
        `INSERT INTO cloud_machines (slot_id, unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, NOW())
         ON CONFLICT (slot_id) DO NOTHING
         RETURNING slot_id, unit, token_hash, name, fw, tz_offset_min, flavor1_name, flavor2_name, last_seen`,
        [slotId, unit, tokenHash, name, fw, tzMin, flavor1Name, flavor2Name],
      );
      if (inserted.rows.length === 1) {
        const record = mapMachineRow(inserted.rows[0]);
        machines.set(slotId, record);
        return record;
      }
      return null;
    }
    if (machines.has(slotId)) return null;
    const record = {
      slotId,
      unit,
      tokenHash,
      name,
      fw,
      tzMin,
      flavor1Name,
      flavor2Name,
      lastSeen: new Date(now()),
    };
    machines.set(slotId, record);
    return record;
  }

  // Seamlessly upgrades a pre-provisioning legacy row ('legacy:<unit>') to a verified
  // Ed25519 slot_id when the physical machine presents the exact matching cloudToken.
  async function upgradeLegacySlot(oldSlotId, newSlotId) {
    if (pool) {
      await ensureSchema();
      await pool.query("UPDATE cloud_machines SET slot_id = $2 WHERE slot_id = $1", [oldSlotId, newSlotId]);
      await pool.query("UPDATE cloud_push_subscriptions SET slot_id = $2 WHERE slot_id = $1", [oldSlotId, newSlotId]);
      await pool.query("UPDATE cloud_revoked_keys SET slot_id = $2 WHERE slot_id = $1", [oldSlotId, newSlotId]);
    }
    const oldRec = machines.get(oldSlotId);
    if (oldRec) {
      machines.delete(oldSlotId);
      machines.set(newSlotId, { ...oldRec, slotId: newSlotId });
    }
    const oldSubs = subscriptions.get(oldSlotId);
    if (oldSubs) {
      subscriptions.delete(oldSlotId);
      const migrated = new Map();
      for (const [k, sub] of oldSubs) {
        migrated.set(k, { ...sub, slotId: newSlotId });
      }
      subscriptions.set(newSlotId, migrated);
    }
    const oldRevoked = revokedKeys.get(oldSlotId);
    if (oldRevoked) {
      revokedKeys.delete(oldSlotId);
      revokedKeys.set(newSlotId, oldRevoked);
    }
    if (loadedRevokedSlots.delete(oldSlotId)) {
      loadedRevokedSlots.add(newSlotId);
    }
  }

  async function authenticateProvisionedMachine({
    devPub,
    cert,
    nonce,
    sig,
    unit,
    token,
    prevToken = "",
    meta = {},
  } = {}) {
    if (!isValidUnit(unit) || !isValidTokenHex(token) || !isValidNonceHex(nonce)) {
      return { ok: false, reason: "invalid" };
    }
    const normPrev = prevToken ? String(prevToken).toLowerCase() : "";
    if (normPrev && !isValidTokenHex(normPrev)) {
      return { ok: false, reason: "invalid" };
    }
    if (!isValidEd25519PubHex(devPub) || !isValidEd25519SigHex(cert) || !isValidEd25519SigHex(sig)) {
      return { ok: false, reason: "invalid" };
    }
    const slotId = devPub.toLowerCase();
    const normToken = token.toLowerCase();

    if (!verifyDeviceCert(slotId, cert, provisionCaKey)) {
      return { ok: false, reason: "invalid_cert" };
    }
    if (
      !verifyMachineChallengeSig({
        devPubHex: slotId,
        nonceHex: nonce,
        unit,
        tokenHex: normToken,
        prevTokenHex: normPrev,
        sigHex: sig,
      })
    ) {
      return { ok: false, reason: "invalid_sig" };
    }

    const tokenHash = hashTokenHex(normToken);
    const prevHash = normPrev ? hashTokenHex(normPrev) : null;
    const metaName = sanitizeShortText(meta.name);
    const metaFw = sanitizeShortText(meta.fw);
    const metaTzMin = isValidTzMin(meta.tzMin) ? meta.tzMin : null;
    const parsedFlavors = extractFlavorNames(meta.flavorNames);

    let existing = await fetchMachineBySlot(slotId);
    if (!existing) {
      const legacySlotId = `legacy:${unit}`;
      const legacy = await fetchMachineBySlot(legacySlotId);
      if (
        legacy &&
        (hashesEqual(tokenHash, legacy.tokenHash) ||
          (prevHash && hashesEqual(prevHash, legacy.tokenHash)))
      ) {
        await upgradeLegacySlot(legacySlotId, slotId);
        existing = await fetchMachineBySlot(slotId);
      }
    }

    if (!existing) {
      const created = await insertMachineRecord({
        slotId,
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
          slotId,
          unit: created.unit,
          rekeyed: Boolean(prevHash),
          tzMin: created.tzMin,
          name: created.name,
          fw: created.fw,
          flavorNames: [created.flavor1Name, created.flavor2Name],
        };
      }
      existing = await fetchMachineBySlot(slotId);
    }

    if (!existing) {
      return { ok: false, reason: "auth_failed" };
    }

    // Authenticated holder of devPriv rotating its own cloudToken (or recovering after offline reset).
    if (!hashesEqual(tokenHash, existing.tokenHash)) {
      const rekeyed = await commitRekey(slotId, existing, tokenHash, {
        unit,
        name: metaName,
        fw: metaFw,
        flavorNames: meta.flavorNames,
      });
      return {
        ...rekeyed,
        slotId,
        unit,
        rekeyed: true,
        flavorNames: [
          machines.get(slotId)?.flavor1Name ?? "",
          machines.get(slotId)?.flavor2Name ?? "",
        ],
      };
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
      unit,
      name: nextName,
      fw: nextFw,
      flavor1Name: nextFlavor1,
      flavor2Name: nextFlavor2,
      lastSeen: new Date(now()),
    };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET unit = $2, name = $3, fw = $4, flavor1_name = $5, flavor2_name = $6, last_seen = NOW() WHERE slot_id = $1",
        [slotId, unit, nextName, nextFw, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(slotId, updated);
    return {
      ok: true,
      slotId,
      unit: updated.unit,
      rekeyed: Boolean(prevHash),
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
    const tokenHash = hashTokenHex(tokenHex);
    const matched = await fetchMachineByUnitAndToken(unit, tokenHash);
    if (matched) {
      return {
        status: "matched",
        slotId: matched.slotId,
        unit: matched.unit,
        tzMin: matched.tzMin,
        name: matched.name,
        fw: matched.fw,
        flavorNames: [matched.flavor1Name, matched.flavor2Name],
      };
    }
    if (await hasAnyMachineForUnit(unit)) {
      return { status: "mismatch" };
    }
    return { status: "not_found" };
  }

  async function updateMachineMeta(slotId, meta = {}) {
    if (!isValidSlotId(slotId)) {
      return { ok: false, reason: "invalid" };
    }
    const existing = await fetchMachineBySlot(slotId);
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
        "UPDATE cloud_machines SET name = $2, fw = $3, flavor1_name = $4, flavor2_name = $5, last_seen = NOW() WHERE slot_id = $1",
        [slotId, nextName, nextFw, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(slotId, updated);
    return {
      ok: true,
      name: updated.name,
      fw: updated.fw,
      flavorNames: [updated.flavor1Name, updated.flavor2Name],
    };
  }

  async function commitRekey(slotId, existing, newHash, { clearMeta = false, unit, name, fw, flavorNames } = {}) {
    const parsedFlavors = clearMeta ? null : extractFlavorNames(flavorNames);
    const nextUnit = isValidUnit(unit) ? unit : existing.unit;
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
      unit: nextUnit,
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
         SET unit = $2, token_hash = $3, name = $4, fw = $5, tz_offset_min = $6,
             flavor1_name = $7, flavor2_name = $8, last_seen = NOW()
         WHERE slot_id = $1`,
        [slotId, nextUnit, newHash, nextName, nextFw, nextTzMin, nextFlavor1, nextFlavor2],
      );
    }
    machines.set(slotId, updated);
    await deleteSubscriptionsForSlot(slotId);
    await clearRevokedKeysForSlot(slotId);
    clearSlotAlertStates(slotId);
    clearSlotTestPushLimits(slotId);
    return { ok: true, tzMin: updated.tzMin, name: updated.name, fw: updated.fw };
  }

  async function rekeyAuthenticatedMachine(slotId, newTokenHex, { clearMeta = false } = {}) {
    if (!isValidSlotId(slotId) || !isValidTokenHex(newTokenHex)) {
      return { ok: false, reason: "invalid" };
    }
    const newHash = hashTokenHex(newTokenHex);
    const existing = await fetchMachineBySlot(slotId);
    if (!existing) {
      return { ok: false, reason: "not_found" };
    }
    return commitRekey(slotId, existing, newHash, { clearMeta });
  }

  async function deleteMachine(slotId) {
    if (!isValidSlotId(slotId)) {
      return { ok: false, reason: "invalid" };
    }
    await deleteSubscriptionsForSlot(slotId);
    await clearRevokedKeysForSlot(slotId);
    if (pool) {
      await ensureSchema();
      await pool.query("DELETE FROM cloud_machines WHERE slot_id = $1", [slotId]);
    }
    machines.delete(slotId);
    clearSlotAlertStates(slotId);
    clearSlotTestPushLimits(slotId);
    return { ok: true };
  }

  async function updateMachineTimezone(slotId, tzMin) {
    if (!isValidSlotId(slotId) || !isValidTzMin(tzMin)) {
      return { changed: false, tzMin: null };
    }
    const existing = await fetchMachineBySlot(slotId);
    if (!existing) {
      return { changed: false, tzMin: null };
    }
    if (existing.tzMin === tzMin) {
      return { changed: false, tzMin };
    }
    const updated = { ...existing, tzMin, lastSeen: new Date(now()) };
    if (pool) {
      await pool.query(
        "UPDATE cloud_machines SET tz_offset_min = $2, last_seen = NOW() WHERE slot_id = $1",
        [slotId, tzMin],
      );
    }
    machines.set(slotId, updated);
    return { changed: true, tzMin };
  }

  function getMachineTzMin(slotId) {
    return machines.get(slotId)?.tzMin ?? null;
  }

  function slotRevokedSet(slotId) {
    let set = revokedKeys.get(slotId);
    if (!set) {
      set = new Set();
      revokedKeys.set(slotId, set);
    }
    return set;
  }

  async function ensureRevokedLoaded(slotId) {
    if (!pool || loadedRevokedSlots.has(slotId)) return;
    await ensureSchema();
    const { rows } = await pool.query(
      "SELECT key_id FROM cloud_revoked_keys WHERE slot_id = $1",
      [slotId],
    );
    const set = slotRevokedSet(slotId);
    for (const row of rows) {
      if (typeof row.key_id === "string" && row.key_id) {
        set.add(row.key_id.toLowerCase());
      }
    }
    loadedRevokedSlots.add(slotId);
  }

  async function isKeyRevoked(slotId, keyId) {
    if (!isValidSlotId(slotId) || !isValidKeyId(keyId)) return false;
    await ensureRevokedLoaded(slotId);
    return revokedKeys.get(slotId)?.has(keyId.toLowerCase()) === true;
  }

  async function revokePhoneKey(slotId, keyId) {
    if (!isValidSlotId(slotId) || !isValidKeyId(keyId)) return;
    const normKeyId = keyId.toLowerCase();
    const unit = machines.get(slotId)?.unit || (await fetchMachineBySlot(slotId))?.unit || "";
    if (pool) {
      await ensureSchema();
      await pool.query(
        `INSERT INTO cloud_revoked_keys (slot_id, unit, key_id, revoked_at)
         VALUES ($1, $2, $3, NOW())
         ON CONFLICT (slot_id, key_id) DO UPDATE SET revoked_at = NOW()`,
        [slotId, unit, normKeyId],
      );
    }
    slotRevokedSet(slotId).add(normKeyId);
    await deleteSubscriptions({ slotId, keyId: normKeyId });
  }

  async function clearRevokedKeysForSlot(slotId) {
    if (pool) {
      await ensureSchema();
      await pool.query("DELETE FROM cloud_revoked_keys WHERE slot_id = $1", [slotId]);
    }
    revokedKeys.delete(slotId);
    loadedRevokedSlots.delete(slotId);
  }

  function slotSubMap(slotId) {
    let map = subscriptions.get(slotId);
    if (!map) {
      map = new Map();
      subscriptions.set(slotId, map);
    }
    return map;
  }

  async function upsertSubscription({ slotId, unit, keyId, deviceToken, enabled, lowFlavor, sandbox, tzMin }) {
    const normKeyId = keyId.toLowerCase();
    const normDeviceToken = deviceToken.toLowerCase();
    const record = {
      slotId,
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
           (slot_id, unit, key_id, device_token, enabled, low_flavor, sandbox, tz_offset_min, updated_at)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, NOW())
         ON CONFLICT (slot_id, key_id, device_token)
         DO UPDATE SET
           unit = EXCLUDED.unit,
           enabled = EXCLUDED.enabled,
           low_flavor = EXCLUDED.low_flavor,
           sandbox = EXCLUDED.sandbox,
           tz_offset_min = COALESCE(EXCLUDED.tz_offset_min, cloud_push_subscriptions.tz_offset_min),
           updated_at = NOW()`,
        [slotId, unit, normKeyId, normDeviceToken, record.enabled, record.lowFlavor, record.sandbox, record.tzMin],
      );
    }
    slotSubMap(slotId).set(`${normKeyId}:${normDeviceToken}`, record);
    return record;
  }

  async function deleteSubscriptions({ slotId, keyId, deviceToken }) {
    const normKeyId = keyId ? keyId.toLowerCase() : null;
    const normDeviceToken = deviceToken ? deviceToken.toLowerCase() : null;

    if (pool) {
      await ensureSchema();
      if (normKeyId && normDeviceToken) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE slot_id = $1 AND key_id = $2 AND device_token = $3",
          [slotId, normKeyId, normDeviceToken],
        );
      } else if (normKeyId) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE slot_id = $1 AND key_id = $2",
          [slotId, normKeyId],
        );
      } else if (normDeviceToken) {
        await pool.query(
          "DELETE FROM cloud_push_subscriptions WHERE slot_id = $1 AND device_token = $2",
          [slotId, normDeviceToken],
        );
      }
    }

    const map = subscriptions.get(slotId);
    if (map) {
      for (const [k, sub] of map) {
        if (normKeyId && sub.keyId !== normKeyId) continue;
        if (normDeviceToken && sub.deviceToken !== normDeviceToken) continue;
        map.delete(k);
      }
      if (map.size === 0) subscriptions.delete(slotId);
    }
  }

  async function deleteSubscriptionsForSlot(slotId) {
    if (!isValidSlotId(slotId)) return;
    if (pool) {
      await ensureSchema();
      await pool.query(
        "DELETE FROM cloud_push_subscriptions WHERE slot_id = $1",
        [slotId],
      );
    }
    subscriptions.delete(slotId);
  }

  async function getSubscriptions(slotId) {
    if (pool) {
      await ensureSchema();
      const { rows } = await pool.query(
        `SELECT slot_id, unit, key_id, device_token, enabled, low_flavor, sandbox, tz_offset_min, updated_at
         FROM cloud_push_subscriptions
         WHERE slot_id = $1`,
        [slotId],
      );
      const map = new Map();
      for (const row of rows) {
        const sub = {
          slotId: row.slot_id,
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
      if (map.size > 0) subscriptions.set(slotId, map);
      else subscriptions.delete(slotId);
      return [...map.values()];
    }
    const map = subscriptions.get(slotId);
    return map ? [...map.values()] : [];
  }

  async function pruneDeadToken(slotId, deviceToken) {
    await deleteSubscriptions({ slotId, deviceToken });
  }

  async function handleMachineAlert(slotId, msg = {}) {
    if (!isValidSlotId(slotId)) return { sent: 0, skipped: "invalid_slot" };
    const code = typeof msg.code === "string" ? msg.code.trim() : "";
    const spec = ALERT_CATALOG[code];
    if (!spec) return { sent: 0, skipped: "unknown_code" };

    if (msg.flavorNames !== undefined) {
      await updateMachineMeta(slotId, { flavorNames: msg.flavorNames });
    }

    const active = Boolean(msg.active);
    const stateKey = `${slotId}:${code}`;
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

    const subs = await getSubscriptions(slotId);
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

    let machine = machines.get(slotId) || null;
    if (!machine && pool) {
      machine = await fetchMachineBySlot(slotId);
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
    const unitForPayload = machine?.unit || (isValidUnit(msg.unit) ? msg.unit : "");
    const critical = code === "gas_alarm" && isCriticalGasAlarm();
    const results = await Promise.all(
      targets.map(async (sub) => {
        const res = await apnsClient.send({
          deviceToken: sub.deviceToken,
          title,
          subtitle,
          body,
          sound: "default",
          category: spec.apnsCategory,
          interruptionLevel: spec.interruptionLevel,
          critical,
          priority: 10,
          sandbox: sub.sandbox,
          data: {
            unit: unitForPayload || sub.unit,
            code,
            urgent: spec.urgent,
          },
        });
        if (res.deadToken) {
          await pruneDeadToken(slotId, sub.deviceToken);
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
        const auth = await verifyRegisteredMachine(unit, token);
        if (auth.status !== "matched") {
          return res.status(403).json({
            error: auth.status === "not_found" ? "machine_not_registered" : "auth_failed",
          });
        }
        const { slotId } = auth;
        if (await isKeyRevoked(slotId, keyId)) {
          return res.status(403).json({ error: "revoked" });
        }
        if (flavorNames !== undefined && flavorNames !== null) {
          await updateMachineMeta(slotId, { flavorNames });
        }

        if (isClearingEmptyToken) {
          await deleteSubscriptions({ slotId, keyId });
        } else {
          await upsertSubscription({
            slotId,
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
          const tzUpdate = await updateMachineTimezone(slotId, tzMin);
          if (tzUpdate.changed && pushTimeToSlot) {
            pushTimeToSlot(slotId, tzMin);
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
            slotId: auth.slotId,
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
        const auth = await verifyRegisteredMachine(unit, token);
        if (auth.status !== "matched") {
          return res.status(403).json({
            error: auth.status === "not_found" ? "machine_not_registered" : "auth_failed",
          });
        }
        const { slotId } = auth;
        if (isValidKeyId(body.keyId) && (await isKeyRevoked(slotId, body.keyId))) {
          return res.status(403).json({ error: "revoked" });
        }
        const tzUpdate = await updateMachineTimezone(slotId, tzMin);
        if (tzUpdate.changed && pushTimeToSlot) {
          pushTimeToSlot(slotId, tzMin);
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
        const auth = await verifyRegisteredMachine(unit, token);
        if (auth.status !== "matched") {
          return res.status(403).json({
            error: auth.status === "not_found" ? "machine_not_registered" : "auth_failed",
          });
        }
        const { slotId } = auth;
        if (await isKeyRevoked(slotId, keyId)) {
          return res.status(403).json({ error: "revoked" });
        }

        const normKeyId = keyId.toLowerCase();
        const rateKey = `${slotId}:${normKeyId}`;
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

        const subtitle = resolveSubtitle(auth.name || machines.get(slotId)?.name || "");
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
          await pruneDeadToken(slotId, deviceToken);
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
    authenticateProvisionedMachine,
    verifyRegisteredMachine,
    rekeyAuthenticatedMachine,
    deleteMachine,
    deleteSubscriptions,
    deleteSubscriptionsForSlot,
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
