// /why — product rationale and alternatives considered, rendered from marketing/why.md.
//
// Reads a single markdown file so the website and repository carry the exact same
// text. Supports YAML-style frontmatter, `## Heading {#id}` sections, `###` cards,
// `> a · b · c` metric chip lines, `![caption](src)` renders, `{{fig:name}}`
// visual figures from why-figures.js, paragraphs, bullet lists, inline formatting,
// and `<details><summary>` disclosure blocks.

import fs from "node:fs";
import path from "node:path";
import { renderHead, renderNav, renderPageHeader, renderFooter } from "./shell.js";
import { parseFrontmatter } from "./updates.js";
import { WHY_FIGURES } from "./why-figures.js";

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

const FIG_LINE = /^\{\{fig:([a-z0-9-]+)\}\}$/;
const IMG_LINE = /^!\[([^\]]*)\]\(([^)\s]+)\)$/;

function renderFigure(name, figures) {
  const f = figures[name];
  if (!f) return "";
  const cap = f.caption ? `<figcaption>${inline(f.caption)}</figcaption>` : "";
  return `<figure class="why-fig why-fig--${esc(name)}"><div class="why-fig-frame">${f.html}</div>${cap}</figure>`;
}

function renderPhoto(alt, src, cls = "") {
  const safeSrc = safeHref(src);
  const cap = alt ? `<figcaption>${inline(alt)}</figcaption>` : "";
  return `<figure class="why-photo${cls ? " " + cls : ""}"><div class="why-photo-stage"><img src="${esc(safeSrc)}" alt="${esc(alt)}" decoding="async"></div>${cap}</figure>`;
}

function renderBlocks(lines, { figures = WHY_FIGURES } = {}) {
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
    const fig = FIG_LINE.exec(line);
    const img = IMG_LINE.exec(line);
    if (!line) {
      flushPara();
      flushList();
    } else if (fig) {
      flushPara();
      flushList();
      const rendered = renderFigure(fig[1], figures);
      if (rendered) out.push(rendered);
    } else if (img) {
      flushPara();
      flushList();
      out.push(renderPhoto(img[1], img[2]));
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

function extractLeadingVisuals(lines) {
  let leadPhoto = null;
  let chips = [];
  const rest = [];
  for (const raw of lines) {
    const line = raw.trim();
    if (!leadPhoto) {
      const img = IMG_LINE.exec(line);
      if (img) {
        leadPhoto = { alt: img[1], src: img[2] };
        continue;
      }
    }
    if (!chips.length && line.startsWith("> ")) {
      chips = line.slice(2).split(/\s*·\s*/).map((s) => s.trim()).filter(Boolean);
      continue;
    }
    rest.push(raw);
  }
  return { leadPhoto, chips, rest };
}

function parseItemBody(lines, figures) {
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

  const { leadPhoto, chips, rest } = extractLeadingVisuals(mainLines);
  return {
    leadPhoto,
    chips,
    introHtml: renderBlocks(rest, { figures }),
    details: details.map((d) => ({
      summary: d.summary,
      bodyHtml: renderBlocks(d.body, { figures }),
    })),
  };
}

export function parseWhyMarkdown(src, { figures = WHY_FIGURES } = {}) {
  const { meta, body } = parseFrontmatter(src);
  const sections = [];
  let currentSection = null;
  let currentItem = null;

  const pushItem = () => {
    if (currentSection && currentItem) {
      currentSection.items.push({
        title: currentItem.title,
        id: currentItem.id,
        ...parseItemBody(currentItem.lines, figures),
      });
    }
    currentItem = null;
  };

  const pushSection = () => {
    pushItem();
    if (currentSection) {
      const { leadPhoto, rest } = extractLeadingVisuals(currentSection.introLines);
      // Split any trailing {{fig:...}} blocks out of the section intro so prose stays
      // narrow while figures span the full content column.
      const proseLines = [];
      const figNames = [];
      for (const raw of rest) {
        const fig = FIG_LINE.exec(raw.trim());
        if (fig) figNames.push(fig[1]);
        else proseLines.push(raw);
      }
      currentSection.leadPhoto = leadPhoto;
      currentSection.introHtml = renderBlocks(proseLines, { figures });
      currentSection.figuresHtml = figNames.map((n) => renderFigure(n, figures)).filter(Boolean).join("\n");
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

  let introBlock = "";
  if (sec.leadPhoto) {
    introBlock = `<div class="why-gap-split">
      <div class="why-prose why-section-intro">${sec.introHtml}</div>
      ${renderPhoto(sec.leadPhoto.alt, sec.leadPhoto.src, "why-photo--hero")}
    </div>`;
  } else if (sec.introHtml) {
    introBlock = `<div class="why-prose why-section-intro">${sec.introHtml}</div>`;
  }

  let itemsHtml = "";
  if (isPillars) {
    const cards = sec.items.map((item, idx) => {
      const num = String(idx + 1).padStart(2, "0");
      const art = item.leadPhoto
        ? `<figure class="why-pillar-art"><img src="${esc(safeHref(item.leadPhoto.src))}" alt="${esc(item.leadPhoto.alt)}" decoding="async"></figure>`
        : "";
      return `<article class="why-pillar" id="${esc(item.id)}">
        ${art}
        <div class="why-pillar-body">
          <p class="why-pillar-num" aria-hidden="true">${num}</p>
          <h3>${inline(item.title)}</h3>
          <div class="why-prose">${item.introHtml}</div>
        </div>
      </article>`;
    }).join("\n");
    itemsHtml = `<div class="why-pillars">\n${cards}\n</div>`;
  } else if (sec.items.length > 0) {
    const cards = sec.items.map((item) => {
      const chipsHtml = item.chips.length
        ? `<ul class="why-chips" aria-label="Key trade-offs">${item.chips.map((c) => `<li>${inline(c)}</li>`).join("")}</ul>`
        : "";
      const disclosures = item.details.map((d) => `<details class="why-deep">
          <summary>${CHEVRON_SVG}<span>${inline(d.summary)}</span></summary>
          <div class="why-deep-body why-prose">
            ${d.bodyHtml}
          </div>
        </details>`).join("\n");
      return `<article class="why-alt" id="${esc(item.id)}">
        <div class="why-alt-main">
          <h3>${inline(item.title)}</h3>
          ${chipsHtml}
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
    ${introBlock}
    ${sec.figuresHtml || ""}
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
