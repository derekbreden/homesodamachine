// Branded 404 fallback for unmatched routes.
//
// Serves the shared Big Blue interior page with navigation, site search, and
// direct links to the main sections for HTML page requests; returns JSON for
// unknown /api/* paths and plain text for missing static assets or other methods.

import { renderHead, renderNav, renderPageHeader, renderFooter } from "./shell.js";

const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
function esc(s) {
  return String(s ?? "").replace(/[&<>"']/g, (c) => ESC[c]);
}

const ASSET_EXT_RE = /\.(?:css|js|mjs|map|json|png|jpe?g|gif|webp|svg|ico|woff2?|ttf|pdf|step|stp|dxf|glb|gltf|mesh|stl|3mf|bin|txt|xml|webmanifest)$/i;

const ARROW_SVG = '<svg class="nf-arrow" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" aria-hidden="true"><path d="M5 12h14m-6-6 6 6-6 6"/></svg>';

const DESTINATIONS = Object.freeze([
  { href: "/", title: "Home", desc: "Appliance overview, kitchen illustrations, and short film." },
  { href: "/why", title: "Why", desc: "Why an under-counter soda machine, and alternatives considered." },
  { href: "/parts", title: "Parts", desc: "3D models, print plates, made-to-order and off-the-shelf parts." },
  { href: "/guides", title: "Guides", desc: "Install guide, shop guides, and printable bench sheets." },
  { href: "/cost", title: "Parts & costs", desc: "Per-unit BOM, planned labor, harnesses, and batch forecast." },
  { href: "/latest", title: "Latest", desc: "Workshop progress updates and before-and-after CAD changes." },
]);

const NOT_FOUND_CSS = `
.nf-main { max-width: var(--site-width); }
.nf-path-box {
  max-width: 44rem;
  margin: 0 0 2rem;
  font-size: 0.9375rem;
  line-height: 1.65;
  color: var(--text-2);
}
.nf-path-box code {
  display: inline-block;
  padding: 0.1rem 0.4rem;
  border-radius: 4px;
  background: var(--surface-2);
  color: var(--brand-navy);
  font-size: 0.875em;
  overflow-wrap: anywhere;
}
.nf-heading {
  margin: 0 0 1.25rem;
  font-size: 0.75rem;
  font-weight: 600;
  letter-spacing: 0.08em;
  text-transform: uppercase;
  color: var(--text-3);
}
.nf-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 1.25rem;
  list-style: none;
  margin: 0;
  padding: 0;
}
.nf-card {
  display: flex;
  flex-direction: column;
  gap: 0.5rem;
  height: 100%;
  min-height: 44px;
  padding: 1.35rem 1.5rem;
  background: var(--surface);
  border: 1px solid var(--border);
  border-radius: 5px;
  color: var(--brand-navy);
  text-decoration: none;
  transition: border-color 0.15s, transform 0.15s;
}
.nf-card:hover {
  border-color: var(--brand-blue);
  transform: translateY(-2px);
}
.nf-card-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 0.75rem;
}
.nf-card-title {
  font-size: 1.0625rem;
  font-weight: 600;
  line-height: 1.3;
  letter-spacing: -0.02em;
  color: var(--brand-navy);
}
.nf-arrow {
  width: 1rem;
  height: 1rem;
  flex: none;
  color: var(--brand-orange);
}
.nf-card-desc {
  margin: 0;
  font-size: 0.875rem;
  line-height: 1.6;
  color: var(--text-2);
  text-wrap: pretty;
}
@media (max-width: 900px) {
  .nf-grid { grid-template-columns: repeat(2, minmax(0, 1fr)); }
}
@media (max-width: 600px) {
  .nf-grid { grid-template-columns: 1fr; gap: 0.875rem; }
  .nf-card { padding: 1.125rem 1.25rem; }
}
@media (prefers-reduced-motion: reduce) {
  .nf-card { transition: none; }
  .nf-card:hover { transform: none; }
}
`;

function formatRequestedPath(rawPath) {
  let clean = String(rawPath || "/");
  try {
    clean = decodeURIComponent(clean);
  } catch {
    // Keep the raw path if percent-encoding is malformed.
  }
  if (clean.length > 120) clean = clean.slice(0, 119) + "…";
  return clean;
}

export function renderNotFoundPage(rawPath = "/") {
  const shownPath = formatRequestedPath(rawPath);
  const cards = DESTINATIONS.map((d) => `<li>
      <a class="nf-card" href="${d.href}">
        <span class="nf-card-head"><span class="nf-card-title">${esc(d.title)}</span>${ARROW_SVG}</span>
        <p class="nf-card-desc">${esc(d.desc)}</p>
      </a>
    </li>`).join("\n");

  return (
    renderHead({
      title: "Page not found — Home Soda Machine",
      pageClass: "site-interior",
      pageStyles: NOT_FOUND_CSS,
      pageHead: '<meta name="robots" content="noindex">',
    }) +
    renderNav() +
    renderPageHeader({
      eyebrow: "404 · Page not found",
      title: "Nothing at this address.",
      description: "That page is not on the site. Search from the bar above or head to one of the main sections below.",
    }) +
    `<main class="site-content nf-main">
  <p class="nf-path-box">Requested address: <code>${esc(shownPath)}</code></p>
  <h2 class="nf-heading">Main pages</h2>
  <ul class="nf-grid">
${cards}
  </ul>
</main>` +
    renderFooter({ siteFooter: true })
  );
}

export function mountNotFoundHandler(app) {
  app.use((req, res) => {
    const reqPath = req.path || "/";
    if (reqPath === "/api" || reqPath.startsWith("/api/")) {
      res.status(404).json({ error: "Not found" });
      return;
    }
    const isPageMethod = req.method === "GET" || req.method === "HEAD";
    if (!isPageMethod || ASSET_EXT_RE.test(reqPath) || !req.accepts("html")) {
      res.status(404).type("text/plain").send("Not found");
      return;
    }
    res.status(404);
    res.set("Content-Type", "text/html; charset=utf-8");
    res.set("Cache-Control", "no-store");
    res.send(renderNotFoundPage(reqPath));
  });
}
