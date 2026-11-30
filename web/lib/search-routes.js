// HTTP routes for the unified site-wide search index and server-side search API.
import { gzipSync } from "node:zlib";
import { SEARCH_CATEGORY_BY_ID, searchSite } from "../contracts/search.js";
import { createSearchIndexCache } from "./search-index.js";

function etagMatches(header, etag) {
  if (!header || !etag) return false;
  const clean = (value) => value.trim().replace(/^W\//, "");
  const target = clean(etag);
  return header.split(",").some((token) => {
    const t = token.trim();
    return t === "*" || clean(t) === target;
  });
}

function parseLimit(raw, fallback = 40) {
  const n = Number.parseInt(String(raw ?? ""), 10);
  if (!Number.isFinite(n)) return fallback;
  return Math.min(200, Math.max(1, n));
}

function parseTypes(raw) {
  if (typeof raw !== "string" || !raw.trim()) return null;
  const list = raw.split(",").map((s) => s.trim()).filter(Boolean);
  return list.length ? list : null;
}

// Mounts GET /api/search-index and GET /api/search backed by a memoized index cache.
export function mountSearchRoutes(app, { hardwareDir, repoRoot, store = null, pointersPath = null, changes = null } = {}) {
  const getIndex = createSearchIndexCache({ hardwareDir, repoRoot, store, pointersPath, changes });
  let cachedEtag = null;
  let cachedPayload = null;
  let cachedGzip = null;

  app.get("/api/search-index", async (req, res) => {
    try {
      const index = await getIndex();
      res.set("Cache-Control", "no-cache");
      res.set("Vary", "Accept-Encoding");
      res.set("ETag", index.etag);
      if (etagMatches(req.headers["if-none-match"], index.etag)) {
        return res.status(304).end();
      }
      if (cachedEtag !== index.etag || !cachedPayload) {
        cachedEtag = index.etag;
        cachedPayload = Buffer.from(JSON.stringify({
          version: index.version,
          builtAt: index.builtAt,
          items: index.items,
        }), "utf8");
        cachedGzip = gzipSync(cachedPayload, { level: 6 });
      }
      res.type("application/json");
      if (/\bgzip\b/i.test(req.headers["accept-encoding"] || "")) {
        res.set("Content-Encoding", "gzip");
        return res.send(cachedGzip);
      }
      res.send(cachedPayload);
    } catch (error) {
      console.error("[search] index unavailable:", error.message);
      res.status(503).json({ error: "Search index unavailable" });
    }
  });

  app.get("/api/search", async (req, res) => {
    try {
      const index = await getIndex();
      res.set("Cache-Control", "no-cache");
      const q = typeof req.query.q === "string" ? req.query.q.trim().slice(0, 200) : "";
      const rawCategory = typeof req.query.category === "string" ? req.query.category.trim() : "all";
      const category = Object.hasOwn(SEARCH_CATEGORY_BY_ID, rawCategory) ? rawCategory : "all";
      const limit = parseLimit(req.query.limit, 40);
      const activeAssembly = typeof req.query.assembly === "string" && req.query.assembly.trim()
        ? req.query.assembly.trim() : null;
      const activeFile = typeof req.query.file === "string" && req.query.file.trim()
        ? req.query.file.trim() : null;
      const types = parseTypes(req.query.type);

      const result = searchSite(index, q, { category, limit, activeAssembly, activeFile, types });
      const hits = result.hits.map((hit) => {
        const { fields, ...item } = hit.item;
        void fields;
        return { ...hit, item };
      });
      res.json({
        query: result.query,
        match: result.match,
        total: result.total,
        counts: result.counts,
        hits,
      });
    } catch (error) {
      console.error("[search] query failed:", error.message);
      res.status(503).json({ error: "Search unavailable" });
    }
  });

  return getIndex;
}
