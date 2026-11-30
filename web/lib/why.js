// /why — product rationale and alternatives considered, rendered from marketing/why.md.
//
// Reads a single markdown file so the website and repository carry the exact same
// text. Supports YAML-style frontmatter, `## Heading {#id}` sections, `###` cards,
// paragraphs, bullet lists, inline emphasis/code/links, and `<details><summary>`
// disclosure blocks for deeper physics and economic notes.

import fs from "node:fs";
import path from "node:path";
import { renderHead, renderNav, renderPageHeader, renderFooter } from "./shell.js";
import { parseFrontmatter } from "./updates.js";

const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
function esc(s) {
  return String(s ?? "").replace(/[&<>"']/g, (c) => ESC[c]);
}

function safeHref(raw) {
  const href = String(raw || "").trim();
  if (/^(?:\/|#|https?:\/\/)/i.test(href)) return href;
  return "#";
}

function inline(s) {
  const codeSpans = [];
  const withPlaceholders = String(s ?? "").replace(/`([^`]+)`/g, (_m, inner) => {
    const idx = codeSpans.push(`<code>${esc(inner)}</code>`) - 1;
    return `\u0000CODE${idx}\u0000`;
  });
  let html = esc(withPlaceholders)
    .replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, (_m, text, href) => `<a href="${esc(safeHref(href))}">${text}</a>`)
    .replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
    .replace(/(^|[\s(])\*([^*]+)\*(?=[\s).,;:!?]|$)/g, "$1<em>$2</em>");
  html = html.replace(/\u0000CODE(\d+)\u0000/g, (_m, i) => codeSpans[Number(i)]);
  return html;
}

function slugify(text) {
  return String(text || "")
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
}

function parseHeading(raw) {
  const m = /^(.*?)\s*\{#([a-z0-9-]+)\}\s*$/i.exec(raw.trim());
  if (m) return { title: m[1].trim(), id: m[2].trim() };
  const title = raw.trim();
  return { title, id: slugify(title) };
}

function renderBlocks(lines) {
  const out = [];
  let para = null;
  let list = null;
  const flushPara = () => {
    if (para) out.push(`<p>${inline(para.join(" "))}</p>`);
    para = null;
  };
  const flushList = () => {
    if (list) out.push(`<ul>${list.join("")}</ul>`);
    list = null;
  };

  for (const raw of lines) {
    const line = raw.trim();
    if (!line) {
      flushPara();
      flushList();
    } else if (line.startsWith("- ")) {
      flushPara();
      (list ||= []).push(`<li>${inline(line.slice(2))}</li>`);
    } else {
      flushList();
      (para ||= []).push(line);
    }
  }
  flushPara();
  flushList();
  return out.join("\n");
}

function parseItemBody(lines) {
  const mainLines = [];
  const details = [];
  let inDetails = false;
  let currentSummary = "";
  let detailLines = [];

  for (const raw of lines) {
    const line = raw.trim();
    if (!inDetails && line === "<details>") {
      inDetails = true;
      currentSummary = "";
      detailLines = [];
      continue;
    }
    if (inDetails && line === "</details>") {
      details.push({ summary: currentSummary || "Dig deeper", body: detailLines.slice() });
      inDetails = false;
      currentSummary = "";
      detailLines = [];
      continue;
    }
    if (inDetails) {
      const sm = /^<summary>([\s\S]*?)<\/summary>$/i.exec(line);
      if (sm && !currentSummary) {
        currentSummary = sm[1].trim();
        continue;
      }
      detailLines.push(raw);
    } else {
      mainLines.push(raw);
    }
  }

  return {
    introHtml: renderBlocks(mainLines),
    details: details.map((d) => ({
      summary: d.summary,
      bodyHtml: renderBlocks(d.body),
    })),
  };
}

export function parseWhyMarkdown(src) {
  const { meta, body } = parseFrontmatter(src);
  const sections = [];
  let currentSection = null;
  let currentItem = null;

  const pushItem = () => {
    if (currentSection && currentItem) {
      currentSection.items.push({
        title: currentItem.title,
        id: currentItem.id,
        ...parseItemBody(currentItem.lines),
      });
    }
    currentItem = null;
  };

  const pushSection = () => {
    pushItem();
    if (currentSection) {
      currentSection.introHtml = renderBlocks(currentSection.introLines);
      delete currentSection.introLines;
      sections.push(currentSection);
    }
    currentSection = null;
  };

  for (const raw of body.split(/\r?\n/)) {
    if (raw.startsWith("## ")) {
      pushSection();
      const { title, id } = parseHeading(raw.slice(3));
      currentSection = { title, id, introLines: [], items: [] };
    } else if (raw.startsWith("### ") && currentSection) {
      pushItem();
      const { title, id } = parseHeading(raw.slice(4));
      currentItem = { title, id, lines: [] };
    } else if (currentItem) {
      currentItem.lines.push(raw);
    } else if (currentSection) {
      currentSection.introLines.push(raw);
    }
  }
  pushSection();

  return {
    eyebrow: meta.eyebrow || "Why",
    title: meta.title || "Why an under-counter soda machine.",
    lede: meta.lede || "",
    sections,
  };
}

const CHEVRON_SVG = '<svg class="why-chevron" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m9 6 6 6-6 6"/></svg>';
const ARROW_SVG = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" aria-hidden="true"><path d="M5 12h14m-6-6 6 6-6 6"/></svg>';

function renderSection(sec) {
  const hasDetails = sec.items.some((it) => it.details.length > 0);
  const isPillars = sec.items.length > 0 && !hasDetails;

  let itemsHtml = "";
  if (isPillars) {
    const cards = sec.items.map((item, idx) => {
      const num = String(idx + 1).padStart(2, "0");
      return `<article class="why-pillar" id="${esc(item.id)}">
        <p class="why-pillar-num" aria-hidden="true">${num}</p>
        <h3>${inline(item.title)}</h3>
        <div class="why-prose">${item.introHtml}</div>
      </article>`;
    }).join("\n");
    itemsHtml = `<div class="why-pillars">\n${cards}\n</div>`;
  } else if (sec.items.length > 0) {
    const cards = sec.items.map((item) => {
      const disclosures = item.details.map((d) => `<details class="why-deep">
          <summary>${CHEVRON_SVG}<span>${inline(d.summary)}</span></summary>
          <div class="why-deep-body why-prose">
            ${d.bodyHtml}
          </div>
        </details>`).join("\n");
      return `<article class="why-alt" id="${esc(item.id)}">
        <div class="why-alt-main">
          <h3>${inline(item.title)}</h3>
          <div class="why-prose">${item.introHtml}</div>
        </div>
        ${disclosures}
      </article>`;
    }).join("\n");
    itemsHtml = `<div class="why-alts">\n${cards}\n</div>`;
  }

  const isClosing = sec.id === "see-the-machine";
  const closingLinks = isClosing
    ? `<div class="why-next-links">
        <a class="why-next-link" href="/parts">Explore the parts ${ARROW_SVG}</a>
        <a class="why-next-link" href="/cost">Parts &amp; costs ${ARROW_SVG}</a>
        <a class="why-next-link" href="/latest">Follow the build ${ARROW_SVG}</a>
      </div>`
    : "";

  return `<section class="why-section${isClosing ? " why-section--closing" : ""}" id="${esc(sec.id)}" aria-labelledby="why-h-${esc(sec.id)}">
    <h2 id="why-h-${esc(sec.id)}">${inline(sec.title)}</h2>
    ${sec.introHtml ? `<div class="why-prose why-section-intro">${sec.introHtml}</div>` : ""}
    ${itemsHtml}
    ${closingLinks}
  </section>`;
}

export function renderWhyPage(doc) {
  const tocLinks = doc.sections
    .filter((s) => s.id !== "see-the-machine")
    .map((s) => `<a href="#${esc(s.id)}">${inline(s.title)}</a>`)
    .join("");
  const toc = tocLinks
    ? `<nav class="why-toc" aria-label="On this page">${tocLinks}</nav>`
    : "";
  const bodySections = doc.sections.map(renderSection).join("\n");

  const metaDescription = doc.lede || "Why Home Soda Machine is built as a plumbed under-counter compressor appliance, and the alternatives we considered.";

  return (
    renderHead({
      title: "Why — Home Soda Machine",
      pageClass: "site-interior",
      pageHead: `<meta name="description" content="${esc(metaDescription)}">
<link rel="canonical" href="https://homesodamachine.com/why">
<link rel="stylesheet" href="/css/why.css">`,
    }) +
    renderNav({ active: "why" }) +
    renderPageHeader({
      eyebrow: doc.eyebrow,
      title: doc.title,
      description: doc.lede,
    }) +
    `<main class="site-content why-main">
  ${toc}
  ${bodySections}
</main>` +
    renderFooter({ siteFooter: true })
  );
}

export function readWhyDoc(whyPath) {
  const raw = fs.readFileSync(whyPath, "utf-8");
  return parseWhyMarkdown(raw);
}

export function mountWhyRoutes(app, { whyPath } = {}) {
  const docPath = whyPath || path.resolve(process.cwd(), "..", "marketing", "why.md");
  app.get("/why", (_req, res) => {
    let doc;
    try {
      doc = readWhyDoc(docPath);
    } catch (e) {
      res.status(500).type("text/plain").send(`Could not load /why content: ${e.message}`);
      return;
    }
    res.set("Content-Type", "text/html; charset=utf-8");
    res.set("Cache-Control", "no-cache");
    res.send(renderWhyPage(doc));
  });
}
