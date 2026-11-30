// Unit, route, and search tests for /why and marketing/why.md.

import { test } from "node:test";
import assert from "node:assert/strict";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { parseWhyMarkdown, readWhyDoc, renderWhyPage } from "../lib/why.js";
import { buildSearchIndex } from "../lib/search-index.js";
import { searchSite } from "../contracts/search.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, "..", "..");
const HARDWARE_DIR = path.join(REPO_ROOT, "hardware");
const WHY_PATH = path.join(REPO_ROOT, "marketing", "why.md");

test("marketing/why.md parses sections, pillars, and expandable alternatives", () => {
  const doc = readWhyDoc(WHY_PATH);
  assert.equal(doc.eyebrow, "Why");
  assert.match(doc.title, /under-counter soda machine/i);
  assert.ok(doc.lede.length > 20);

  const ids = doc.sections.map((s) => s.id);
  assert.deepEqual(ids, ["the-gap", "what-this-shape-gives-you", "alternatives", "see-the-machine"]);

  const pillars = doc.sections.find((s) => s.id === "what-this-shape-gives-you");
  assert.equal(pillars.items.length, 4);
  for (const pillar of pillars.items) {
    assert.ok(pillar.leadPhoto?.src, `${pillar.title} should carry a render`);
  }

  const alts = doc.sections.find((s) => s.id === "alternatives");
  assert.equal(alts.items.length, 4);
  for (const alt of alts.items) {
    assert.ok(alt.chips.length >= 3, `${alt.title} should have metric chips`);
    assert.ok(alt.introHtml.includes("<p>"), `${alt.title} should have visible summary prose`);
    assert.equal(alt.details.length, 1, `${alt.title} should have one expandable disclosure`);
    assert.ok(alt.details[0].bodyHtml.includes("why-fig"), `${alt.title} disclosure should carry a visual figure`);
    assert.ok(alt.details[0].bodyHtml.includes("<ul>"), `${alt.title} disclosure should carry bullet details`);
  }
});

test("renderWhyPage outputs interior shell, renders, charts, disclosures, and footer link", () => {
  const html = renderWhyPage(readWhyDoc(WHY_PATH));
  assert.match(html, /class="site-interior"/);
  assert.match(html, /href="\/css\/why\.css"/);
  assert.match(html, /<nav class="why-toc"/);
  assert.match(html, /src="\/landing\/kitchen-scene\.webp"/);
  assert.match(html, /src="\/why\/cold-core\.webp"/);
  assert.match(html, /src="\/why\/machine-interior\.webp"/);
  for (const fig of [
    "co2-solubility",
    "alternatives-matrix",
    "countertop-chores",
    "peltier-thermal-cliff",
    "retail-waterfall",
    "bar-gun-vs-home",
    "cabinet-envelope",
  ]) {
    assert.ok(html.includes(`why-fig--${fig}`), `expected figure ${fig} in /why HTML`);
  }
  assert.match(html, /id="alternatives"/);
  assert.match(html, /<details class="why-deep">/);
  assert.match(html, /SodaStream Fountain/);
  assert.match(html, /bar-gun/i);
  assert.match(html, /Peltier/);
  assert.match(html, /<footer class="site-footer">/);
  assert.match(html, /href="\/why">Why this machine</);
});

test("parseWhyMarkdown escapes HTML and neutralizes unsafe link schemes", () => {
  const doc = parseWhyMarkdown(`---
eyebrow: Test
title: Title <script>
lede: Lede & more
---

## Section {#sec}

### Card

Unsafe <img src=x> and [bad](javascript:alert(1)) and [ok](/parts) and **bold** and \`code\`.

<details>
<summary>More <tag></summary>

- Bullet with *emphasis*

</details>
`);
  const html = renderWhyPage(doc);
  assert.ok(!html.includes("<script>"));
  assert.ok(!html.includes("<img src=x>"));
  assert.ok(!html.includes("javascript:alert"));
  assert.ok(html.includes('href="/parts"'));
  assert.ok(html.includes("<strong>bold</strong>"));
  assert.ok(html.includes("<code>code</code>"));
  assert.ok(html.includes("<em>emphasis</em>"));
  assert.ok(html.includes("More &lt;tag&gt;"));
});

test("site search indexes /why for product rationale and alternative queries", async () => {
  const index = await buildSearchIndex({ hardwareDir: HARDWARE_DIR, repoRoot: REPO_ROOT });
  for (const q of ["why", "peltier", "bar gun", "countertop", "sodastream"]) {
    const res = searchSite(index, q, { limit: 10 });
    assert.ok(
      res.hits.some((h) => h.item.uid === "page:/why"),
      `query "${q}" should surface page:/why`,
    );
  }
});
