#!/usr/bin/env node
/**
 * Home Soda Machine Companion — Zero-Dependency ESM Showcase Server
 *
 * Usage:
 *   node companion/web/server.mjs --port 4189
 *   PORT=4189 node companion/web/server.mjs
 */

import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const WEB_DIR = path.dirname(fileURLToPath(import.meta.url));
const COMPANION_DIR = path.resolve(WEB_DIR, "..");
const REPO_ROOT = path.resolve(COMPANION_DIR, "..");

const CAD_SCENES_DIR = path.join(COMPANION_DIR, "hardware", "cad", "out", "scenes");
const HERO_DIR = path.join(COMPANION_DIR, "sim", "hero");
const SIM_RENDERS_DIR = path.join(COMPANION_DIR, "sim", "renders");
const SIM_RESULTS_DIR = path.join(COMPANION_DIR, "sim", "results");
const BRAND_DIR = path.join(COMPANION_DIR, "brand");
const SITE_MARK_SVG = path.join(REPO_ROOT, "web", "public", "brand", "mark.svg");

const DOC_ROUTES = new Map([
  ["bom", { file: path.join(COMPANION_DIR, "hardware", "bom.md"), title: "Live Verified BOM — Companion" }],
  ["gerbers", { file: path.join(COMPANION_DIR, "hardware", "pcb", "review-checklist.md"), title: "PCBA & Gerber Verification Checklist — Companion" }],
  ["cad", { file: path.join(COMPANION_DIR, "hardware", "cad", "geometry-verification.md"), title: "Rust CAD Geometry Verification — Companion" }],
  ["firmware", { file: path.join(COMPANION_DIR, "firmware", "README.md"), title: "Tier-0 Firmware Architecture — Companion" }],
  ["benchmark", { file: path.join(COMPANION_DIR, "sim", "results", "benchmark_report.md"), title: "80-Run Dual-Provider AI Benchmark Report — Companion" }],
  ["economics", { file: path.join(COMPANION_DIR, "business", "unit-economics.md"), title: "Open-Book Unit Economics — Companion" }],
  ["architecture", { file: path.join(COMPANION_DIR, "ARCHITECTURE.md"), title: "Canonical System Architecture — Companion" }],
]);

const MIME_TYPES = {
  ".html": "text/html; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".webp": "image/webp",
  ".glb": "model/gltf-binary",
  ".md": "text/markdown; charset=utf-8",
  ".ico": "image/x-icon",
};

function parsePort(argv) {
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === "--port" && argv[i + 1]) {
      const p = Number.parseInt(argv[i + 1], 10);
      if (Number.isFinite(p) && p >= 0 && p <= 65535) return p;
    } else if (arg.startsWith("--port=")) {
      const p = Number.parseInt(arg.slice("--port=".length), 10);
      if (Number.isFinite(p) && p >= 0 && p <= 65535) return p;
    }
  }
  const envPort = Number.parseInt(process.env.PORT ?? "", 10);
  if (Number.isFinite(envPort) && envPort >= 0 && envPort <= 65535) return envPort;
  return 4189;
}

function safeResolveWithin(baseDir, relPath) {
  if (!relPath || relPath.includes("\0")) return null;
  const cleaned = relPath.replace(/^\/+/, "");
  const full = path.resolve(baseDir, cleaned);
  const rel = path.relative(baseDir, full);
  if (rel.startsWith("..") || path.isAbsolute(rel)) return null;
  return full;
}

function sendFile(req, res, filePath, cacheControl = "no-cache") {
  fs.stat(filePath, (err, stat) => {
    if (err || !stat.isFile()) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Not found");
      return;
    }
    const ext = path.extname(filePath).toLowerCase();
    const contentType = MIME_TYPES[ext] || "application/octet-stream";
    res.writeHead(200, {
      "Content-Type": contentType,
      "Content-Length": stat.size,
      "Cache-Control": cacheControl,
      "X-Content-Type-Options": "nosniff",
    });
    if (req.method === "HEAD") {
      res.end();
      return;
    }
    const stream = fs.createReadStream(filePath);
    stream.on("error", () => {
      if (!res.headersSent) {
        res.writeHead(500, { "Content-Type": "text/plain; charset=utf-8" });
      }
      res.end("Read error");
    });
    stream.pipe(res);
  });
}

function escapeHtml(text) {
  return String(text)
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

function sendDocPage(req, res, docEntry) {
  fs.readFile(docEntry.file, "utf8", (err, md) => {
    if (err) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Document not found");
      return;
    }
    const relFromRepo = path.relative(REPO_ROOT, docEntry.file);
    const html = `<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>${escapeHtml(docEntry.title)}</title>
  <link rel="icon" type="image/svg+xml" href="/assets/brand/mark.svg">
  <style>
    :root { --brand-blue:#1749d1; --brand-navy:#10319c; --brand-ice:#dce6ff; --brand-orange:#ff9152; --paper:#f2f5fa; }
    * { box-sizing: border-box; }
    body { margin:0; font-family: "Montserrat", -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif; background:var(--paper); color:var(--brand-navy); }
    header { background:var(--brand-navy); color:#fff; padding:1rem 1.5rem; display:flex; align-items:center; justify-content:space-between; gap:1rem; }
    header a { color:var(--brand-ice); text-decoration:none; font-weight:600; font-size:.875rem; }
    header a:hover { color:#fff; }
    main { max-width:68rem; margin:2rem auto 4rem; padding:0 1.5rem; }
    .meta { font-size:.8125rem; color:#3f557e; margin-bottom:1rem; font-family: ui-monospace, SFMono-Regular, Menlo, monospace; }
    pre { background:#fff; border:1px solid #c7d3e8; border-radius:10px; padding:1.5rem; overflow-x:auto; white-space:pre-wrap; word-break:break-word; font: 13.5px/1.65 ui-monospace, SFMono-Regular, Menlo, monospace; color:#102a78; }
  </style>
</head>
<body>
  <header>
    <a href="/">&larr; Back to Companion Showcase</a>
    <span>${escapeHtml(docEntry.title)}</span>
  </header>
  <main>
    <div class="meta">Source: ${escapeHtml(relFromRepo)}</div>
    <pre>${escapeHtml(md)}</pre>
  </main>
</body>
</html>`;
    const buf = Buffer.from(html, "utf8");
    res.writeHead(200, {
      "Content-Type": "text/html; charset=utf-8",
      "Content-Length": buf.length,
      "Cache-Control": "no-cache",
    });
    if (req.method === "HEAD") {
      res.end();
      return;
    }
    res.end(buf);
  });
}

function handleRequest(req, res) {
  if (req.method !== "GET" && req.method !== "HEAD") {
    res.writeHead(405, { "Content-Type": "text/plain; charset=utf-8" });
    res.end("Method Not Allowed");
    return;
  }

  let pathname;
  try {
    const parsed = new URL(req.url || "/", "http://127.0.0.1");
    pathname = decodeURIComponent(parsed.pathname);
  } catch {
    res.writeHead(400, { "Content-Type": "text/plain; charset=utf-8" });
    res.end("Bad Request");
    return;
  }

  // Health endpoint for automated checks
  if (pathname === "/healthz") {
    const body = Buffer.from(JSON.stringify({ ok: true, service: "companion-showcase" }));
    res.writeHead(200, { "Content-Type": "application/json; charset=utf-8", "Content-Length": body.length });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }

  // Root and local showcase static assets
  if (pathname === "/" || pathname === "/index.html") {
    return sendFile(req, res, path.join(WEB_DIR, "index.html"));
  }
  if (pathname === "/styles.css" || pathname === "/app.js") {
    return sendFile(req, res, path.join(WEB_DIR, pathname.slice(1)));
  }

  // Exported watertight Rust CAD .glb assemblies
  if (pathname.startsWith("/assets/cad/")) {
    const name = pathname.slice("/assets/cad/".length);
    if (!name.endsWith(".glb") || name.includes("/")) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("CAD asset not found");
      return;
    }
    const target = safeResolveWithin(CAD_SCENES_DIR, name);
    if (!target) {
      res.writeHead(400, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Invalid path");
      return;
    }
    return sendFile(req, res, target, "public, max-age=300");
  }

  // Modal L40S Cycles hero renders
  if (pathname.startsWith("/assets/hero/")) {
    const name = pathname.slice("/assets/hero/".length);
    if (!name.endsWith(".png") || name.includes("/")) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Hero asset not found");
      return;
    }
    const target = safeResolveWithin(HERO_DIR, name);
    if (!target) {
      res.writeHead(400, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Invalid path");
      return;
    }
    return sendFile(req, res, target, "public, max-age=300");
  }

  // Benchmark renders and QA contact sheets
  if (pathname.startsWith("/assets/sim/")) {
    const rel = pathname.slice("/assets/sim/".length);
    if (!rel.endsWith(".png")) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Sim asset not found");
      return;
    }
    if (rel === "qa_cam1/contact.png" || rel === "qa_cam2/contact.png" || rel === "qa_baselines/contact.png") {
      const target = safeResolveWithin(SIM_RESULTS_DIR, rel);
      if (target) return sendFile(req, res, target, "public, max-age=300");
    }
    const target = safeResolveWithin(SIM_RENDERS_DIR, rel);
    if (!target) {
      res.writeHead(400, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Invalid path");
      return;
    }
    return sendFile(req, res, target, "public, max-age=300");
  }

  // Big Blue brand graphics & faucet mark
  if (pathname.startsWith("/assets/brand/")) {
    const name = pathname.slice("/assets/brand/".length);
    if (name === "mark.svg") {
      return sendFile(req, res, SITE_MARK_SVG, "public, max-age=3600");
    }
    if ((!name.endsWith(".png") && !name.endsWith(".svg")) || name.includes("/")) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Brand asset not found");
      return;
    }
    const target = safeResolveWithin(BRAND_DIR, name);
    if (!target) {
      res.writeHead(400, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Invalid path");
      return;
    }
    return sendFile(req, res, target, "public, max-age=300");
  }

  // Open-source engineering documentation viewer
  if (pathname.startsWith("/docs/")) {
    const slug = pathname.slice("/docs/".length).replace(/\/+$/, "");
    const docEntry = DOC_ROUTES.get(slug);
    if (docEntry) return sendDocPage(req, res, docEntry);
  }

  res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
  res.end("Not found");
}

const port = parsePort(process.argv.slice(2));
const host = process.env.HOST || "127.0.0.1";
const server = http.createServer(handleRequest);

server.listen(port, host, () => {
  const addr = server.address();
  const actualPort = typeof addr === "object" && addr ? addr.port : port;
  console.log(`Companion showcase listening on http://${host}:${actualPort}`);
});

function shutdown() {
  server.closeAllConnections?.();
  server.close(() => process.exit(0));
  setTimeout(() => process.exit(0), 500).unref();
}

process.on("SIGINT", shutdown);
process.on("SIGTERM", shutdown);
