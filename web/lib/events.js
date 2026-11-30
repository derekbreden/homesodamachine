// WebSocket transport for live viewer updates.
//
// The commit identifies a new deploy and the recent publication reaches reconnecting clients.
//
// Liveness: the client reconnects on close with backoff; the server
// pings every 30s and terminates a socket that misses its pong. A client
// that reconnects catches up on anything it missed via the `recent`
// snapshot on the next hello (below).
//
// Frame types live in web/contracts/ws-frames.js.
//
import { WebSocketServer } from "ws";

import { WS } from "../contracts/ws-frames.js";

export function mountEvents(server, { commit = "unknown" } = {}) {
  const wss = new WebSocketServer({ noServer: true });
  let recent = null;

  function handleUpgrade(req, socket, head) {
    wss.handleUpgrade(req, socket, head, (ws) => {
      wss.emit("connection", ws, req);
    });
  }

  function setRecent(snapshot) {
    recent = snapshot;
  }

  function send(ws, msg) {
    if (ws.readyState !== 1) return;
    try {
      ws.send(JSON.stringify(msg));
    } catch {
      // socket may have just closed; the close handler will clean up.
    }
  }

  function broadcast(msg) {
    const payload = JSON.stringify(msg);
    for (const ws of wss.clients) {
      if (ws.readyState !== 1) continue;
      try { ws.send(payload); } catch {}
    }
  }

  wss.on("connection", (ws) => {
    // isAlive flag drives the ping/pong dead-connection detector below.
    // Set true on connect, flipped to false before each ping; the pong
    // handler flips it back to true. If the next ping finds it still
    // false, the socket is dead and we terminate.
    ws.isAlive = true;
    ws.on("pong", () => { ws.isAlive = true; });

    const helloMsg = { type: WS.HELLO, commit, time: Date.now() };
    if (recent) helloMsg.recent = recent;
    send(ws, helloMsg);
  });

  // Heartbeat. Every 30 seconds:
  //   1. Send a ping frame at the protocol level (the browser auto-pongs;
  //      ws.isAlive is set true on pong receipt above).
  //   2. Send a {type:"ping"} data frame so the client's onmessage handler
  //      can also observe a heartbeat — handy as a freshness check on
  //      visibility-change for boot.js. (Belt and suspenders; the
  //      protocol-level ping is the primary liveness signal.)
  //   3. If ws.isAlive is still false from the previous round (no pong
  //      came back), terminate the socket — the client's WebSocket will
  //      see a close event and reconnect.
  const heartbeat = setInterval(() => {
    for (const ws of wss.clients) {
      if (ws.isAlive === false) {
        try { ws.terminate(); } catch {}
        continue;
      }
      ws.isAlive = false;
      try {
        ws.ping();
        send(ws, { type: WS.PING, t: Date.now() });
      } catch {}
    }
  }, 30_000);
  // Don't keep the Node event loop alive just for the heartbeat —
  // server.close() in tests can hang otherwise. The heartbeat only
  // exists to detect dead clients on an already-running server.
  heartbeat.unref?.();

  // On graceful shutdown (Render sends SIGTERM before SIGKILL on deploy),
  // close all WebSocket connections immediately with 1012 so clients reconnect
  // to the new container without waiting for TCP RST when the process exits.
  function shutdown() {
    clearInterval(heartbeat);
    for (const ws of wss.clients) {
      try { ws.close(1012, "service_restart"); } catch {}
    }
  }

  function close() {
    clearInterval(heartbeat);
    wss.close();
  }

  wss.on("close", () => {
    clearInterval(heartbeat);
  });
  server?.on("close", () => close());

  return { broadcast, setRecent, wss, handleUpgrade, shutdown, close };
}
