// Apple Push Notification service HTTP/2 client using Node built-in crypto and http2.

import crypto from "node:crypto";
import http2 from "node:http2";

const DEFAULT_TEAM_ID = "T5WDQ2QJCS";
const DEFAULT_BUNDLE_ID = "com.derekbreden.SodaMachine";
const PROD_ORIGIN = "https://api.push.apple.com";
const SANDBOX_ORIGIN = "https://api.sandbox.push.apple.com";
const JWT_TTL_MS = 50 * 60_000;
const DEFAULT_TIMEOUT_MS = 10_000;

export function decodePrivateKeyPem(raw) {
  if (typeof raw !== "string") return null;
  const trimmed = raw.trim();
  if (!trimmed) return null;

  if (trimmed.includes("BEGIN") && trimmed.includes("PRIVATE KEY")) {
    return trimmed.replace(/\\r/g, "").replace(/\\n/g, "\n").trim();
  }

  try {
    const decoded = Buffer.from(trimmed.replace(/\s+/g, ""), "base64").toString("utf8").trim();
    if (decoded.includes("BEGIN") && decoded.includes("PRIVATE KEY")) {
      return decoded.replace(/\\r/g, "").replace(/\\n/g, "\n").trim();
    }
  } catch {
    return null;
  }
  return null;
}

export function signApnsJwt({ privateKey, keyId, teamId, nowSec }) {
  const header = Buffer.from(JSON.stringify({ alg: "ES256", kid: keyId })).toString("base64url");
  const claims = Buffer.from(JSON.stringify({ iss: teamId, iat: nowSec })).toString("base64url");
  const signingInput = `${header}.${claims}`;
  const sig = crypto.sign("sha256", Buffer.from(signingInput), {
    key: privateKey,
    dsaEncoding: "ieee-p1363",
  });
  return `${signingInput}.${sig.toString("base64url")}`;
}

export function createApnsClient({
  keyP8 = process.env.APNS_KEY_P8,
  keyId = process.env.APNS_KEY_ID,
  sandboxKeyP8 = process.env.APNS_SANDBOX_KEY_P8,
  sandboxKeyId = process.env.APNS_SANDBOX_KEY_ID,
  teamId = process.env.APNS_TEAM_ID || DEFAULT_TEAM_ID,
  bundleId = process.env.APNS_BUNDLE_ID || DEFAULT_BUNDLE_ID,
  env = process.env.APNS_ENV || "production",
  transport = null,
  now = () => Date.now(),
  timeoutMs = DEFAULT_TIMEOUT_MS,
} = {}) {
  const trimmedTeamId = typeof teamId === "string" ? teamId.trim() : "";
  const trimmedBundleId = typeof bundleId === "string" ? bundleId.trim() : "";
  const normalizedEnv = String(env || "production").trim().toLowerCase();

  function loadCredential(rawP8, rawId, label) {
    const id = typeof rawId === "string" ? rawId.trim() : "";
    const pem = decodePrivateKeyPem(rawP8);
    if (!id || !pem) return null;
    try {
      return { keyId: id, privateKey: crypto.createPrivateKey(pem) };
    } catch (err) {
      console.error(`[apns] invalid ${label}:`, err.message);
      return null;
    }
  }

  const prodCred = loadCredential(keyP8, keyId, "APNS_KEY_P8");
  const sandboxCred = loadCredential(sandboxKeyP8, sandboxKeyId, "APNS_SANDBOX_KEY_P8");

  const cachedJwts = new Map();
  const sessions = new Map();

  function credentialFor(useSandbox) {
    return useSandbox ? (sandboxCred || prodCred) : (prodCred || sandboxCred);
  }

  function isConfigured() {
    return Boolean((prodCred || sandboxCred) && trimmedTeamId && trimmedBundleId);
  }

  function getJwt(useSandbox = normalizedEnv === "development") {
    const cred = credentialFor(useSandbox);
    if (!cred) return null;
    const nowMs = now();
    const cached = cachedJwts.get(cred.keyId);
    if (cached && nowMs - cached.issuedAtMs < JWT_TTL_MS) {
      return cached.token;
    }
    const token = signApnsJwt({
      privateKey: cred.privateKey,
      keyId: cred.keyId,
      teamId: trimmedTeamId,
      nowSec: Math.floor(nowMs / 1000),
    });
    cachedJwts.set(cred.keyId, { token, issuedAtMs: nowMs });
    return token;
  }

  function getSession(origin) {
    const existing = sessions.get(origin);
    if (existing && !existing.closed && !existing.destroyed) {
      return existing;
    }
    const session = http2.connect(origin);
    session.on("error", () => {
      if (sessions.get(origin) === session) sessions.delete(origin);
    });
    session.on("close", () => {
      if (sessions.get(origin) === session) sessions.delete(origin);
    });
    session.on("goaway", () => {
      if (sessions.get(origin) === session) sessions.delete(origin);
      try { session.close(); } catch {}
    });
    session.unref?.();
    sessions.set(origin, session);
    return session;
  }

  function defaultTransport({ origin, headers, body }) {
    return new Promise((resolve, reject) => {
      const session = getSession(origin);
      const req = session.request(headers);
      let status = 0;
      let apnsId = null;
      const chunks = [];
      let settled = false;

      const finish = (err, result) => {
        if (settled) return;
        settled = true;
        if (err) reject(err);
        else resolve(result);
      };

      req.setTimeout(timeoutMs, () => {
        try { req.close(http2.constants.NGHTTP2_CANCEL); } catch {}
        finish(new Error("APNs request timed out"));
      });

      req.on("response", (resHeaders) => {
        status = Number(resHeaders[":status"]) || 0;
        apnsId = resHeaders["apns-id"] ? String(resHeaders["apns-id"]) : null;
      });
      req.setEncoding("utf8");
      req.on("data", (chunk) => chunks.push(chunk));
      req.on("end", () => {
        const rawBody = chunks.join("");
        let reason = null;
        if (rawBody) {
          try {
            reason = JSON.parse(rawBody).reason ?? null;
          } catch {
            reason = rawBody;
          }
        }
        finish(null, { status, reason, apnsId });
      });
      req.on("error", (err) => finish(err));
      req.end(body);
    });
  }

  async function send({
    deviceToken,
    title,
    subtitle,
    body,
    sound = "default",
    category,
    interruptionLevel,
    critical = false,
    priority = 10,
    sandbox = false,
    data = {},
    collapseId,
  }) {
    if (!isConfigured()) {
      return {
        ok: false,
        skipped: true,
        status: 0,
        reason: "apns_not_configured",
        apnsId: null,
        deadToken: false,
      };
    }

    const useSandbox = Boolean(sandbox) || normalizedEnv === "development";
    const origin = useSandbox ? SANDBOX_ORIGIN : PROD_ORIGIN;
    const reqPath = `/3/device/${deviceToken}`;
    const jwt = getJwt(useSandbox);

    const alert = { title, body };
    if (subtitle) alert.subtitle = subtitle;

    const aps = { alert, sound };
    if (category) aps.category = category;
    if (critical) {
      aps["interruption-level"] = "critical";
      aps.sound = {
        critical: 1,
        name: typeof sound === "string" ? sound : "default",
        volume: 1.0,
      };
    } else if (interruptionLevel) {
      aps["interruption-level"] = interruptionLevel;
    }

    const payload = { ...data, aps };
    const serialized = JSON.stringify(payload);

    const headers = {
      ":method": "POST",
      ":path": reqPath,
      authorization: `bearer ${jwt}`,
      "apns-topic": trimmedBundleId,
      "apns-push-type": "alert",
      "apns-priority": String(priority),
      "content-type": "application/json",
    };
    if (collapseId) headers["apns-collapse-id"] = collapseId;

    try {
      const sendFn = transport || defaultTransport;
      const res = await sendFn({
        origin,
        path: reqPath,
        headers,
        body: serialized,
        payload,
        sandbox: useSandbox,
        deviceToken,
      });
      const status = Number(res?.status) || 0;
      const reason = res?.reason ?? null;
      const apnsId = res?.apnsId ?? null;
      const deadToken = status === 410 || (status === 400 && reason === "BadDeviceToken");
      return {
        ok: status === 200,
        skipped: false,
        status,
        reason,
        apnsId,
        deadToken,
      };
    } catch (err) {
      return {
        ok: false,
        skipped: false,
        status: 0,
        reason: err?.message || "apns_error",
        apnsId: null,
        deadToken: false,
      };
    }
  }

  function close() {
    for (const session of sessions.values()) {
      try { session.close(); } catch {}
    }
    sessions.clear();
  }

  return {
    isConfigured,
    getJwt,
    send,
    close,
  };
}
