// Zero-knowledge binary WebSocket relay on /ws/relay between provisioned soda machines and paired phones.

import crypto from "node:crypto";
import { WebSocketServer } from "ws";

import { isValidKeyId, isValidTokenHex, isValidTzMin } from "./cloud-push.js";

const MAX_WS_PAYLOAD_BYTES = 16 * 1024;
const MAX_PHONE_BINARY_BYTES = 8 * 1024;
const MAX_PHONE_SESSIONS = 3;
const DEFAULT_AUTH_TIMEOUT_MS = 10_000;
const DEFAULT_PING_INTERVAL_MS = 25_000;
const DEFAULT_OFFLINE_ALERT_DELAY_MS = 30 * 60_000;
const DEFAULT_RESTART_GRACE_MS = 5 * 60_000;

function toBuffer(data) {
  if (Buffer.isBuffer(data)) return data;
  if (Array.isArray(data)) return Buffer.concat(data);
  if (data instanceof ArrayBuffer) return Buffer.from(data);
  return Buffer.from(data);
}

function sendJson(ws, msg) {
  if (!ws || ws.readyState !== 1) return;
  try {
    ws.send(JSON.stringify(msg));
  } catch {
    // socket closed concurrently; close handler cleans up.
  }
}

function closeSocket(ws, code, reason) {
  if (!ws || ws.readyState === 2 || ws.readyState === 3) return;
  try {
    ws.close(code, reason);
  } catch {
    try { ws.terminate(); } catch {}
  }
}

export function mountCloudRelay(
  app,
  {
    server = null,
    cloudPush,
    authTimeoutMs = DEFAULT_AUTH_TIMEOUT_MS,
    pingIntervalMs = DEFAULT_PING_INTERVAL_MS,
    offlineAlertDelayMs = DEFAULT_OFFLINE_ALERT_DELAY_MS,
    restartGraceMs = DEFAULT_RESTART_GRACE_MS,
    now = () => Date.now(),
  } = {},
) {
  const wss = new WebSocketServer({ noServer: true, maxPayload: MAX_WS_PAYLOAD_BYTES });
  const slots = new Map(); // slotId -> { slotId, unit, ws, phones: Map<sid, { ws, keyId }>, fw, name, factoryReset }
  const offlineTimers = new Map(); // slotId -> Timeout
  const startedAt = now();
  let shuttingDown = false;

  function clearOfflineTimer(slotId) {
    const existing = offlineTimers.get(slotId);
    if (existing) {
      clearTimeout(existing);
      offlineTimers.delete(slotId);
    }
  }

  function clearAllOfflineTimers() {
    for (const timer of offlineTimers.values()) {
      clearTimeout(timer);
    }
    offlineTimers.clear();
  }

  function armOfflineTimer(entry, delayMs = offlineAlertDelayMs) {
    if (shuttingDown || entry.factoryReset) return;
    if (!(offlineAlertDelayMs >= 0)) return;
    clearOfflineTimer(entry.slotId);
    const waitMs = Math.max(0, Math.ceil(delayMs));
    const timer = setTimeout(() => {
      if (offlineTimers.get(entry.slotId) !== timer) return;
      offlineTimers.delete(entry.slotId);
      if (shuttingDown || entry.factoryReset || slots.has(entry.slotId)) return;
      const elapsedSinceStart = now() - startedAt;
      if (restartGraceMs > 0 && elapsedSinceStart < restartGraceMs) {
        armOfflineTimer(entry, Math.max(10, restartGraceMs - elapsedSinceStart));
        return;
      }
      Promise.resolve(
        cloudPush.handleMachineAlert(entry.slotId, {
          code: "machine_offline",
          active: true,
          name: entry.name,
          unit: entry.unit,
        }),
      ).catch((err) => {
        console.error("[cloud-relay] offline alert error:", err);
      });
    }, waitMs);
    timer.unref?.();
    offlineTimers.set(entry.slotId, timer);
  }

  function handleUpgrade(req, socket, head) {
    wss.handleUpgrade(req, socket, head, (ws) => {
      wss.emit("connection", ws, req);
    });
  }

  function pushTimeToSlot(slotId, tzMin) {
    const entry = slots.get(slotId);
    if (!entry || entry.ws.readyState !== 1) return false;
    sendJson(entry.ws, {
      t: "time",
      epoch: Math.floor(now() / 1000),
      tzMin,
    });
    return true;
  }

  cloudPush?.setTimePusher?.(pushTimeToSlot);

  function allocateSid(phones) {
    for (let sid = 1; sid <= MAX_PHONE_SESSIONS; sid++) {
      if (!phones.has(sid)) return sid;
    }
    return null;
  }

  function countPhonesOnline() {
    let total = 0;
    for (const entry of slots.values()) {
      total += entry.phones.size;
    }
    return total;
  }

  wss.on("connection", (ws) => {
    if (shuttingDown) {
      closeSocket(ws, 1012, "service_restart");
      return;
    }

    ws.isAlive = true;
    ws.on("pong", () => { ws.isAlive = true; });
    ws.on("error", () => {});

    let role = null; // null | "authenticating" | "machine" | "phone"
    let challengeNonce = null;
    let machineEntry = null;
    let attachedMachine = null;
    let assignedSid = null;

    const authTimer = setTimeout(() => {
      if (role === null || role === "authenticating") {
        sendJson(ws, { t: "err", code: "auth_timeout" });
        closeSocket(ws, 4000, "auth_timeout");
      }
    }, authTimeoutMs);
    authTimer.unref?.();

    async function handleAuth(msg) {
      if (msg.role === "machine") {
        const nonce = challengeNonce;
        challengeNonce = null;
        if (!nonce) {
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "auth_failed" });
          closeSocket(ws, 4003, "auth_failed");
          return;
        }
        role = "authenticating";
        let auth;
        try {
          auth = await cloudPush.authenticateProvisionedMachine({
            devPub: msg.devPub,
            cert: msg.cert,
            nonce,
            sig: msg.sig,
            unit: msg.unit,
            token: msg.token,
            prevToken: msg.prevToken || "",
            meta: {
              fw: msg.fw,
              name: msg.name,
              flavorNames: msg.flavorNames,
            },
          });
        } catch (err) {
          console.error("[cloud-relay] machine auth error:", err);
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "server_error" });
          closeSocket(ws, 1011, "server_error");
          return;
        }
        clearTimeout(authTimer);
        if (ws.readyState !== 1) return;
        if (shuttingDown) {
          closeSocket(ws, 1012, "service_restart");
          return;
        }

        if (!auth.ok) {
          sendJson(ws, { t: "err", code: "auth_failed" });
          closeSocket(ws, 4003, "auth_failed");
          return;
        }

        const slotId = auth.slotId;
        const rekeyed = Boolean(auth.rekeyed);
        clearOfflineTimer(slotId);
        Promise.resolve(
          cloudPush.handleMachineAlert(slotId, { code: "machine_offline", active: false }),
        ).catch((err) => {
          console.error("[cloud-relay] offline clear error:", err);
        });

        const existing = slots.get(slotId);
        if (existing) {
          slots.delete(slotId);
          const stalePhones = [...existing.phones.values()];
          existing.phones.clear();
          for (const phone of stalePhones) {
            closeSocket(phone.ws, rekeyed ? 4003 : 4004, rekeyed ? "rekeyed" : "machine_reconnected");
          }
          closeSocket(existing.ws, 4001, "replaced");
        }

        machineEntry = {
          slotId,
          unit: auth.unit,
          ws,
          phones: new Map(),
          fw: typeof msg.fw === "string" ? msg.fw : "",
          name: typeof msg.name === "string" ? msg.name : "",
          factoryReset: false,
        };
        slots.set(slotId, machineEntry);
        role = "machine";

        const okReply = {
          t: "ok",
          epoch: Math.floor(now() / 1000),
          tzMin: auth.tzMin ?? null,
        };
        if (rekeyed) okReply.rekeyed = true;
        sendJson(ws, okReply);
        return;
      }

      if (msg.role === "phone") {
        role = "authenticating";
        let auth;
        try {
          auth = await cloudPush.verifyRegisteredMachine(msg.unit, msg.token);
        } catch (err) {
          console.error("[cloud-relay] phone auth error:", err);
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "server_error" });
          closeSocket(ws, 1011, "server_error");
          return;
        }
        clearTimeout(authTimer);
        if (ws.readyState !== 1) return;
        if (shuttingDown) {
          closeSocket(ws, 1012, "service_restart");
          return;
        }

        if (auth.status === "invalid" || auth.status === "mismatch") {
          sendJson(ws, { t: "err", code: "auth_failed" });
          closeSocket(ws, 4003, "auth_failed");
          return;
        }
        if (auth.status === "not_found") {
          sendJson(ws, { t: "err", code: "machine_offline" });
          closeSocket(ws, 4004, "machine_offline");
          return;
        }

        const slotId = auth.slotId;
        if (isValidKeyId(msg.keyId) && (await cloudPush.isKeyRevoked(slotId, msg.keyId))) {
          sendJson(ws, { t: "err", code: "revoked" });
          closeSocket(ws, 4003, "revoked");
          return;
        }

        let tzChanged = false;
        if (isValidTzMin(msg.tzMin)) {
          try {
            const tzRes = await cloudPush.updateMachineTimezone(slotId, msg.tzMin);
            tzChanged = tzRes.changed;
          } catch (err) {
            console.error("[cloud-relay] timezone update error:", err);
          }
          if (ws.readyState !== 1) return;
          if (shuttingDown) {
            closeSocket(ws, 1012, "service_restart");
            return;
          }
        }

        const targetMachine = slots.get(slotId);
        if (
          !targetMachine ||
          targetMachine.factoryReset ||
          targetMachine.ws.readyState !== 1
        ) {
          sendJson(ws, { t: "err", code: "machine_offline" });
          closeSocket(ws, 4004, "machine_offline");
          return;
        }

        if (tzChanged) {
          sendJson(targetMachine.ws, {
            t: "time",
            epoch: Math.floor(now() / 1000),
            tzMin: msg.tzMin,
          });
        }

        const sid = allocateSid(targetMachine.phones);
        if (sid === null) {
          sendJson(ws, { t: "err", code: "busy" });
          closeSocket(ws, 4005, "busy");
          return;
        }

        const normalizedKeyId = isValidKeyId(msg.keyId) ? msg.keyId.toLowerCase() : null;
        targetMachine.phones.set(sid, { ws, keyId: normalizedKeyId });
        attachedMachine = targetMachine;
        assignedSid = sid;
        role = "phone";

        sendJson(targetMachine.ws, { t: "open", sid });
        sendJson(ws, { t: "ok", sid });
        return;
      }

      clearTimeout(authTimer);
      sendJson(ws, { t: "err", code: "auth_failed" });
      closeSocket(ws, 4003, "auth_failed");
    }

    ws.on("message", (data, isBinary) => {
      if (role === "authenticating") return;

      if (role === null) {
        if (isBinary) {
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "auth_required" });
          closeSocket(ws, 4000, "auth_required");
          return;
        }
        let msg;
        try {
          msg = JSON.parse(toBuffer(data).toString("utf8"));
        } catch {
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "auth_required" });
          closeSocket(ws, 4000, "auth_required");
          return;
        }
        if (!msg || typeof msg !== "object") {
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "auth_required" });
          closeSocket(ws, 4000, "auth_required");
          return;
        }
        if (msg.t === "hello" && msg.role === "machine") {
          if (challengeNonce !== null) {
            clearTimeout(authTimer);
            sendJson(ws, { t: "err", code: "auth_failed" });
            closeSocket(ws, 4003, "auth_failed");
            return;
          }
          challengeNonce = crypto.randomBytes(16).toString("hex");
          sendJson(ws, { t: "challenge", nonce: challengeNonce });
          return;
        }
        if (msg.t !== "auth") {
          clearTimeout(authTimer);
          sendJson(ws, { t: "err", code: "auth_required" });
          closeSocket(ws, 4000, "auth_required");
          return;
        }
        handleAuth(msg);
        return;
      }

      if (role === "machine") {
        if (isBinary) {
          const buf = toBuffer(data);
          if (buf.length < 2) return;
          const sid = buf[0];
          const phone = machineEntry.phones.get(sid);
          if (phone && phone.ws.readyState === 1) {
            try {
              phone.ws.send(buf.subarray(1), { binary: true });
            } catch {}
          }
          return;
        }

        let msg;
        try {
          msg = JSON.parse(toBuffer(data).toString("utf8"));
        } catch {
          return;
        }
        if (!msg || typeof msg !== "object") return;

        if (msg.t === "close") {
          const sid = msg.sid;
          const phone = machineEntry.phones.get(sid);
          if (phone) {
            machineEntry.phones.delete(sid);
            closeSocket(phone.ws, 1000, "closed");
          }
        } else if (msg.t === "alert") {
          const alertName = typeof msg.name === "string" && msg.name.trim() ? msg.name : machineEntry.name;
          Promise.resolve(
            cloudPush.handleMachineAlert(machineEntry.slotId, {
              code: msg.code,
              active: msg.active,
              name: alertName,
              unit: machineEntry.unit,
              flavor: msg.flavor,
              flavorNames: msg.flavorNames,
            }),
          ).catch((err) => {
            console.error("[cloud-relay] alert error:", err);
          });
        } else if (msg.t === "meta") {
          if (typeof msg.name === "string") {
            machineEntry.name = msg.name.trim().slice(0, 64);
          }
          if (typeof msg.fw === "string" && msg.fw.trim()) {
            machineEntry.fw = msg.fw.trim().slice(0, 64);
          }
          Promise.resolve(
            cloudPush.updateMachineMeta(machineEntry.slotId, {
              name: msg.name,
              fw: msg.fw,
              flavorNames: msg.flavorNames,
            }),
          ).catch((err) => {
            console.error("[cloud-relay] meta error:", err);
          });
        } else if (msg.t === "rekey") {
          if (!isValidTokenHex(msg.newToken)) {
            sendJson(ws, { t: "err", code: "invalid_token" });
            return;
          }
          const clearMeta = Boolean(msg.clearMeta);
          Promise.resolve(
            cloudPush.rekeyAuthenticatedMachine(machineEntry.slotId, msg.newToken, { clearMeta }),
          ).then((res) => {
            if (!res.ok) {
              sendJson(ws, { t: "err", code: res.reason || "rekey_failed" });
              return;
            }
            if (clearMeta) machineEntry.name = "";
            const attached = [...machineEntry.phones.values()];
            machineEntry.phones.clear();
            for (const phone of attached) {
              closeSocket(phone.ws, 4003, "rekeyed");
            }
            sendJson(ws, { t: "rekey_ok" });
          }).catch((err) => {
            console.error("[cloud-relay] rekey error:", err);
            sendJson(ws, { t: "err", code: "server_error" });
          });
        } else if (msg.t === "revoke_phone") {
          if (!isValidKeyId(msg.keyId)) {
            sendJson(ws, { t: "err", code: "invalid_key_id" });
            return;
          }
          const normKeyId = msg.keyId.toLowerCase();
          for (const [sid, phone] of [...machineEntry.phones.entries()]) {
            if (phone.keyId === normKeyId) {
              machineEntry.phones.delete(sid);
              closeSocket(phone.ws, 4003, "revoked");
              sendJson(ws, { t: "close", sid });
            }
          }
          Promise.resolve(
            cloudPush.revokePhoneKey(machineEntry.slotId, normKeyId),
          ).then(() => {
            sendJson(ws, { t: "revoke_ok", keyId: normKeyId });
          }).catch((err) => {
            console.error("[cloud-relay] revoke_phone error:", err);
            sendJson(ws, { t: "err", code: "server_error" });
          });
        } else if (msg.t === "factory_reset") {
          machineEntry.factoryReset = true;
          clearOfflineTimer(machineEntry.slotId);
          if (slots.get(machineEntry.slotId) === machineEntry) {
            slots.delete(machineEntry.slotId);
          }
          const attached = [...machineEntry.phones.values()];
          machineEntry.phones.clear();
          for (const phone of attached) {
            closeSocket(phone.ws, 4003, "factory_reset");
          }
          Promise.resolve(cloudPush.deleteMachine(machineEntry.slotId))
            .then(() => {
              sendJson(ws, { t: "factory_reset_ok" });
              closeSocket(ws, 1000, "factory_reset");
            })
            .catch((err) => {
              console.error("[cloud-relay] factory_reset error:", err);
              sendJson(ws, { t: "err", code: "server_error" });
            });
        } else if (msg.t === "ping") {
          sendJson(ws, {
            t: "pong",
            epoch: Math.floor(now() / 1000),
            tzMin: cloudPush.getMachineTzMin(machineEntry.slotId),
          });
        }
        return;
      }

      if (role === "phone") {
        if (isBinary) {
          const buf = toBuffer(data);
          if (buf.length === 0) return;
          if (buf.length > MAX_PHONE_BINARY_BYTES) {
            closeSocket(ws, 1009, "message_too_big");
            return;
          }
          if (attachedMachine && attachedMachine.ws.readyState === 1) {
            const framed = Buffer.allocUnsafe(buf.length + 1);
            framed[0] = assignedSid;
            buf.copy(framed, 1);
            try {
              attachedMachine.ws.send(framed, { binary: true });
            } catch {}
          }
          return;
        }

        let msg;
        try {
          msg = JSON.parse(toBuffer(data).toString("utf8"));
        } catch {
          return;
        }
        if (msg?.t === "ping") {
          sendJson(ws, { t: "pong", epoch: Math.floor(now() / 1000) });
        }
      }
    });

    ws.on("close", () => {
      clearTimeout(authTimer);
      if (role === "machine" && machineEntry) {
        if (slots.get(machineEntry.slotId) === machineEntry) {
          slots.delete(machineEntry.slotId);
          const attached = [...machineEntry.phones.values()];
          machineEntry.phones.clear();
          for (const phone of attached) {
            closeSocket(
              phone.ws,
              shuttingDown ? 1012 : 4004,
              shuttingDown ? "service_restart" : "machine_offline",
            );
          }
          if (!shuttingDown && !machineEntry.factoryReset) {
            armOfflineTimer(machineEntry);
          }
        }
      } else if (role === "phone" && attachedMachine) {
        if (attachedMachine.phones.get(assignedSid)?.ws === ws) {
          attachedMachine.phones.delete(assignedSid);
          sendJson(attachedMachine.ws, { t: "close", sid: assignedSid });
        }
      }
    });
  });

  const heartbeat = setInterval(() => {
    for (const ws of wss.clients) {
      if (ws.isAlive === false) {
        try { ws.terminate(); } catch {}
        continue;
      }
      ws.isAlive = false;
      try { ws.ping(); } catch {}
    }
  }, pingIntervalMs);
  heartbeat.unref?.();

  function shutdown() {
    shuttingDown = true;
    clearAllOfflineTimers();
    clearInterval(heartbeat);
    for (const ws of wss.clients) {
      closeSocket(ws, 1012, "service_restart");
    }
  }

  function close() {
    shuttingDown = true;
    clearAllOfflineTimers();
    clearInterval(heartbeat);
    wss.close();
  }

  wss.on("close", () => {
    shuttingDown = true;
    clearInterval(heartbeat);
    clearAllOfflineTimers();
  });
  server?.on("close", () => close());

  if (app) {
    app.get("/api/cloud/health", (_req, res) => {
      res.set("Cache-Control", "no-store");
      res.json({
        ok: true,
        machinesOnline: slots.size,
        phonesOnline: countPhonesOnline(),
        apnsConfigured: Boolean(cloudPush?.isApnsConfigured?.()),
      });
    });
  }

  return {
    wss,
    handleUpgrade,
    pushTimeToSlot,
    shutdown,
    close,
    stats: () => ({
      machinesOnline: slots.size,
      phonesOnline: countPhonesOnline(),
    }),
  };
}
