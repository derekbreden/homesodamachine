// The material viewer opens a saved toolpath replay from the print archive.
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { gunzipSync } from "node:zlib";
import { HSM_EVENTS } from "../contracts/client-events.js";

const archive = new URL("../../print-playbacks/", import.meta.url);
const published = new URL("https://raw.githubusercontent.com/derekbreden/homesodamachine/main/print-playbacks/");
const player = new URL("../../tools/gcode/playback-page.html", import.meta.url);
const theme = new URL("../../tools/viz/theme.js", import.meta.url);
const materialId = /^HSM-\d+$/;
const sha256 = /^[a-f0-9]{64}$/;
export const maxReplayBytes = 8_000_000;
let liveCatalog;

function parseCatalog(text) {
  const entries = JSON.parse(text);
  if (!entries || typeof entries !== "object" || Array.isArray(entries) ||
      !Object.entries(entries).every(([id, entry]) => materialId.test(id) &&
        entry && typeof entry.title === "string" && typeof entry.sha256 === "string" && sha256.test(entry.sha256))) {
    throw new Error("Invalid print playback catalog");
  }
  return entries;
}

export function readPrintPlaybacks() {
  if (liveCatalog) return liveCatalog;
  try { return parseCatalog(readFileSync(new URL("catalog.json", archive), "utf8")); }
  catch { return {}; }
}

// The existing live publication poll adopts data-only updates from main.
export async function carryPrintPlaybacks() {
  const res = await fetch(new URL("catalog.json", published), { signal: AbortSignal.timeout(5000) });
  if (res.ok) liveCatalog = parseCatalog(await res.text());
}

async function readReplay(hash) {
  const filename = `${hash}.json.gz`;
  let compressed;
  try { compressed = await readFile(new URL(filename, archive)); }
  catch (error) {
    if (error.code !== "ENOENT" || !process.env.RENDER_GIT_COMMIT) throw error;
    const res = await fetch(new URL(filename, published), { signal: AbortSignal.timeout(8000) });
    if (!res.ok) throw new Error(`Print playback archive returned ${res.status}`);
    compressed = Buffer.from(await res.arrayBuffer());
  }
  const bytes = gunzipSync(compressed, { maxOutputLength: maxReplayBytes });
  if (createHash("sha256").update(bytes).digest("hex") !== hash) throw new Error("Print playback hash mismatch");
  const replay = JSON.parse(bytes.toString("utf8"));
  if (replay.version !== 1 || !replay.sampled) throw new Error("Unsupported print playback data");
  return replay;
}

const escapeText = value => value.replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll(">", "&gt;");

function printSettings(processSettings) {
  if (!processSettings || typeof processSettings !== "object" || Array.isArray(processSettings)) return "";
  const settings = Object.entries(processSettings).filter(([name, value]) => name.trim() &&
    typeof value === "string" && value.trim());
  if (!settings.length) return "";
  const rows = settings.map(([name, value]) => `<dt>${escapeText(name)}</dt><dd>${escapeText(value)}</dd>`).join("");
  return `<details class="print-settings"><summary>Print settings</summary><dl>${rows}</dl></details>`;
}

const styles = `
:root { color-scheme: dark; font: 16px "Montserrat", -apple-system, BlinkMacSystemFont, "Segoe UI", system-ui, sans-serif;
  background: #0b1636; color: #f4f7ff;
  --background: #0b1636; --foreground: #f4f7ff; --muted-foreground: #bfd2fb; --secondary: #153388;
  --viz-series-1: #f47a38; --viz-series-2: #5fa4fa; --viz-series-3: #3ad9a0; --viz-series-4: #f26bc6;
  --input: #6b8fe9;
  --primary: #ff8442; --primary-foreground: #0b1840; }
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; width: 100%; height: 100dvh; overflow: hidden; background: #0b1636; }
body #hsm-motion-playback {
  width: 100%; height: 100dvh; max-width: none; border: 0; border-radius: 0;
  grid-template-rows: minmax(0, 1fr) auto;
}
body #hsm-motion-playback .motion-stage {
  height: 100%; min-height: 0; max-height: none; aspect-ratio: auto;
}
`;

export function mountPrintPlayback(app) {
  app.get("/print-playback/:material", async (req, res) => {
    const id = req.params.material;
    const entry = materialId.test(id) && readPrintPlaybacks()[id];
    if (!entry) return res.status(404).end();
    try {
      const [template, themeSource, replay] = await Promise.all([
        readFile(player, "utf8"), readFile(theme, "utf8"), readReplay(entry.sha256),
      ]);
      const title = escapeText(entry.title);
      const data = JSON.stringify({ ...replay, start_at_end: true }).replaceAll("<", "\\u003c");
      const substitutions = {
        "{{TITLE}}": title, "/*THEME*/": themeSource, "/*DATA*/": data,
        "<!--PRINT_SETTINGS-->": printSettings(entry.process),
      };
      const body = template.replace(/\{\{TITLE\}\}|\/\*(THEME|DATA)\*\/|<!--PRINT_SETTINGS-->/g,
        token => substitutions[token]);
      res.set("Cache-Control", "no-cache");
      res.set("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline' https://cdn.jsdelivr.net; style-src 'unsafe-inline'; frame-ancestors 'self'; base-uri 'none'");
      res.type("html").send(`<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title}</title><style>${styles}</style></head><body>${body}
<script>addEventListener("keydown", event => {
  if (event.key === "Escape" && parent !== window) {
    parent.postMessage({ type: ${JSON.stringify(HSM_EVENTS.DOCUMENT_ESCAPE)} }, "*");
  }
});</script></body></html>`);
    } catch (error) {
      console.warn(`[print playback] ${id}: ${error.message}`);
      res.status(503).type("text").send("Print playback is temporarily unavailable.");
    }
  });
}
