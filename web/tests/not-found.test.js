// Tests for the branded 404 fallback across HTML pages, API paths, and assets.

import { test, before, after } from "node:test";
import assert from "node:assert/strict";

import { start } from "../server.js";
import { renderNotFoundPage } from "../lib/not-found.js";

let server;
let baseUrl;

before(async () => {
  const started = await start({ port: 0 });
  server = started.server;
  baseUrl = `http://127.0.0.1:${server.address().port}`;
});

after(async () => {
  if (!server) return;
  server.closeAllConnections?.();
  await new Promise((resolve) => server.close(resolve));
});

test("unknown HTML routes return status 404 with the branded shell and navigation", async () => {
  for (const route of ["/does-not-exist", "/updates/not-a-real-post", "/changes/999999", "/9999"]) {
    const res = await fetch(baseUrl + route, { headers: { Accept: "text/html" } });
    assert.equal(res.status, 404, route);
    assert.match(res.headers.get("content-type") || "", /^text\/html/, route);
    const html = await res.text();
    assert.match(html, /Nothing at this address\./, route);
    assert.match(html, /class="site-interior"/, route);
    assert.match(html, /id="site-search"/, route);
    assert.match(html, /href="\/why"/, route);
    assert.match(html, /href="\/parts"/, route);
    assert.match(html, /<footer class="site-footer">/, route);
    assert.doesNotMatch(html, /Cannot GET/, route);
  }
});

test("unknown /api/* routes return JSON 404 and missing static assets return plain text 404", async () => {
  const apiRes = await fetch(baseUrl + "/api/does-not-exist");
  assert.equal(apiRes.status, 404);
  assert.match(apiRes.headers.get("content-type") || "", /^application\/json/);
  assert.deepEqual(await apiRes.json(), { error: "Not found" });

  const assetRes = await fetch(baseUrl + "/missing-asset.png");
  assert.equal(assetRes.status, 404);
  assert.match(assetRes.headers.get("content-type") || "", /^text\/plain/);
  assert.equal(await assetRes.text(), "Not found");
});

test("renderNotFoundPage escapes HTML and truncates overly long paths", () => {
  const xss = renderNotFoundPage('/bad/<script>alert("x")</script>');
  assert.ok(!xss.includes("<script>alert"));
  assert.ok(xss.includes("&lt;script&gt;"));

  const longPath = "/" + "a".repeat(200);
  const rendered = renderNotFoundPage(longPath);
  assert.ok(rendered.includes("…</code>"));
});
