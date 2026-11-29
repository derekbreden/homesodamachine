// Zero-knowledge binary WebSocket relay on /ws/relay between soda machines and paired phones.

import { WebSocketServer } from "ws";

import { isValidTzMin } from "./cloud-push.js";

const MAX_WS_PAYLOAD_BYTES = 16 * 1024;
const MAX_PHONE_BINARY_BYTES = 8 * 1024;
const MAX_PHONE_SESSIONS = 3;
const DEFAULT_AUTH_TIMEOUT_MS = 10_000;
const DEFAULT_PING_INTERVAL_MS = 25_000;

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
    now = () => Date.now(),
  } = {},
) {
  const wss = new WebSocketServer({ noServer: true, maxPayload: MAX_WS_PAYLOAD_BYTES });
  const units = new Map(); // unit -> { unit, ws, phones: Map<sid, phoneWs>, fw, name }

  function handleUpgrade(req, socket, head) {
    wss.handleUpgrade(req, socket, head, (ws) => {
      wss.emit("connection", ws, req);
    });
  }

  function pushTimeToUnit(unit, tzMin) {
    const entry = units.get(unit);
    if (!entry || entry.ws.readyState !== 1) return false;
    sendJson(entry.ws, {
      t: "time",
      epoch: Math.floor(now() / 1000),
      tzMin,
    });
    return true;
  }

  cloudPush?.setTimePusher?.(pushTimeToUnit);

  function allocateSid(phones) {
    for (let sid = 1; sid <= MAX_PHONE_SESSIONS; sid++) {
      if (!phones.has(sid)) return sid;
    }
    return null;
  }

  function countPhonesOnline() {
    let total = 0;
    for (const entry of units.values()) {
      total += entry.phones.size;
    }
    return total;
  }

  wss.on("connection", (ws) => {
    ws.isAlive = true;
    ws.on("pong", () => { ws.isAlive = true; });
    ws.on("error", () => {});

    let role = null; // null | "authenticating" | "machine" | "phone"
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
        role = "authenticating";
        let auth;
        try {
          auth = await cloudPush.verifyOrRegisterMachine(msg.unit, msg.token, {
            fw: msg.fw,
            name: msg.name,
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

        if (!auth.ok) {
          sendJson(ws, { t: "err", code: "auth_failed" });
          closeSocket(ws, 4003, "auth_failed");
          return;
        }

        const existing = units.get(msg.unit);
        if (existing) {
          units.delete(msg.unit);
          const stalePhones = [...existing.phones.values()];
          existing.phones.clear();
          for (const phoneWs of stalePhones) {
            closeSocket(phoneWs, 4004, "machine_reconnected");
          }
          closeSocket(existing.ws, 4001, "replaced");
        }

        machineEntry = {
          unit: msg.unit,
          ws,
          phones: new Map(),
          fw: typeof msg.fw === "string" ? msg.fw : "",
          name: typeof msg.name === "string" ? msg.name : "",
        };
        units.set(msg.unit, machineEntry);
        role = "machine";

        sendJson(ws, {
          t: "ok",
          epoch: Math.floor(now() / 1000),
          tzMin: auth.tzMin ?? null,
        });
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

        if (auth.status === "invalid" || auth.status === "mismatch") {
          sendJson(ws, { t: "err", code: "auth_failed" });
          closeSocket(ws, 4003, "auth_failed");
          return;
        }

        let tzChanged = false;
        if (auth.status === "matched" && isValidTzMin(msg.tzMin)) {
          try {
            const tzRes = await cloudPush.updateMachineTimezone(msg.unit, msg.tzMin);
            tzChanged = tzRes.changed;
          } catch (err) {
            console.error("[cloud-relay] timezone update error:", err);
          }
          if (ws.readyState !== 1) return;
        }

        const targetMachine = units.get(msg.unit);
        if (auth.status === "not_found" || !targetMachine || targetMachine.ws.readyState !== 1) {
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

        targetMachine.phones.set(sid, ws);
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
        if (!msg || typeof msg !== "object" || msg.t !== "auth") {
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
          const phoneWs = machineEntry.phones.get(sid);
          if (phoneWs && phoneWs.readyState === 1) {
            try {
              phoneWs.send(buf.subarray(1), { binary: true });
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
          const phoneWs = machineEntry.phones.get(sid);
          if (phoneWs) {
            machineEntry.phones.delete(sid);
            closeSocket(phoneWs, 1000, "closed");
          }
        } else if (msg.t === "alert") {
          const alertName = typeof msg.name === "string" && msg.name.trim() ? msg.name : machineEntry.name;
          Promise.resolve(
            cloudPush.handleMachineAlert(machineEntry.unit, {
              code: msg.code,
              active: msg.active,
              name: alertName,
            }),
          ).catch((err) => {
            console.error("[cloud-relay] alert error:", err);
          });
        } else if (msg.t === "ping") {
          sendJson(ws, {
            t: "pong",
            epoch: Math.floor(now() / 1000),
            tzMin: cloudPush.getMachineTzMin(machineEntry.unit),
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
        if (units.get(machineEntry.unit) === machineEntry) {
          units.delete(machineEntry.unit);
          const attached = [...machineEntry.phones.values()];
          machineEntry.phones.clear();
          for (const phoneWs of attached) {
            closeSocket(phoneWs, 4004, "machine_offline");
          }
        }
      } else if (role === "phone" && attachedMachine) {
        if (attachedMachine.phones.get(assignedSid) === ws) {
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

  const onSigterm = () => {
    for (const ws of wss.clients) {
      closeSocket(ws, 1001, "shutdown");
    }
  };
  process.on("SIGTERM", onSigterm);

  wss.on("close", () => {
    clearInterval(heartbeat);
    process.off("SIGTERM", onSigterm);
  });
  server?.on("close", () => wss.close());

  if (app) {
    app.get("/api/cloud/health", (_req, res) => {
      res.set("Cache-Control", "no-store");
      res.json({
        ok: true,
        machinesOnline: units.size,
        phonesOnline: countPhonesOnline(),
        apnsConfigured: Boolean(cloudPush?.isApnsConfigured?.()),
      });
    });
  }

  return {
    wss,
    handleUpgrade,
    pushTimeToUnit,
    stats: () => ({
      machinesOnline: units.size,
      phonesOnline: countPhonesOnline(),
    }),
  };
}
