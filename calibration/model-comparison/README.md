# Four-Way Model Comparison: WAGO Fitted Clearances (2026-11-28)

A controlled four-way comparison of **Claude Sonnet 5.5**, **Inkling 2 Mini**, **GPT-6.2 Sol**, and **Gemini 4 Neon** on one real website task from this repository, run on 2026-11-28 from commit `8d658db23`. This is the empirical evidence behind adopting Gemini 4 Neon (via Antigravity at `xhigh` effort) for recent repository work — starting immediately afterward with porting Neon's WAGO view onto `homesodamachine.com` as the `Fit` view (`1b8852c44`).

This directory is kept as a working reference for now and is intended to be archived to Git history later.

---

## Side-by-Side Results (Desktop, 1440×900)

Each model received the same single prompt and two screenshots against an isolated copy of the repository at `8d658db23`. None asked a clarifying question; each implemented, committed, and pushed its own view mode on `HSM-0050` (WAGO 221-413 3-way lever connector).

| **Sonnet 5.5** · OpenCode (`max`) — 28 min, $6.49 | **Inkling 2 Mini** · OpenCode (`max`) — 38 min, $1.10 |
|---|---|
| ![Sonnet 5.5 Fit view on desktop](img/sonnet-5.5-desktop.webp) | ![Inkling 2 Mini Fitted view on desktop](img/inkling-2-mini-desktop.webp) |
| **Fit** view: exaggerated (×6) 2D cross-section with named faces and a grouped table of axis totals (`8.20`/`8.70`, `18.70`/`19.35`) plus one rule line. No Back top / Cold-core lid switch and no per-face clearance split. | **Fitted** view: live 3D connector inside two translucent boxes with callouts and a five-line summary card. No structured table; three of four model numbers are unlabeled as picked; default uses `19.10` instead of the `19.35` supported-roof rule. |

| **GPT-6.2 Sol** · OpenCode (`max`) — 13 min, $3.16 | **Gemini 4 Neon** · Antigravity CLI (`xhigh`) — 19 min, AI Pro plan |
|---|---|
| ![GPT-6.2 Sol Clearances view on desktop](img/sol-6.2-desktop.webp) | ![Gemini 4 Neon Clearances view on desktop](img/neon-4-desktop.webp) |
| **Clearances** view: Back top / Cold-core lid switch, three summary cards, real pocket surfaces rendered from the CAD mesh (`hsm render`) as static WebPs, a 2D cross-section, and a per-face fitted-vs-default table. All numbers accurate for both hosts; no tests added. | **Clearances** view: live interactive 3D connector inside a parametric pocket shell (orange picked faces, dashed cyan default faces, `Print ↑` arrow, `3/4`/`Mouth`/`Side` presets), Back top (6) / Cold-core lid (4) switch, synchronized end-view and side-cut diagrams, summary cards, and a clickable five-surface table with rule column. All numbers read directly from owning CAD and catalog files; tests added. |

---

## Mobile Layout (390×844)

| Sonnet 5.5 | Inkling 2 Mini | GPT-6.2 Sol | Gemini 4 Neon |
|---|---|---|---|
| ![Sonnet 5.5 on phone](img/sonnet-5.5-phone.webp) | ![Inkling 2 Mini on phone](img/inkling-2-mini-phone.webp) | ![GPT-6.2 Sol on phone](img/sol-6.2-phone.webp) | ![Gemini 4 Neon on phone](img/neon-4-phone.webp) |

---

## Feature & Accuracy Matrix

| Dimension | Sonnet 5.5 (OpenCode) | Inkling 2 Mini (OpenCode) | GPT-6.2 Sol (OpenCode) | Gemini 4 Neon (Antigravity) |
|---|---|---|---|---|
| **View mode beside 3D** | `3D \| Fit` | `3D \| Fitted` | `3D \| Clearances` | `3D \| Clearances` |
| **Mating surfaces visual** | 2D hatched diagram (gaps ×6) | Live 3D WAGO + translucent boxes | Static CAD renders (`hsm render`) + 2D section | Live 3D WAGO + parametric pocket faces + 2D end view & side cut |
| **Host switch (Back top vs Lid)** | No (links only) | No (listed in card) | Yes (`Back top` / `Cold-core lid`) | Yes (`Back top (6)` / `Cold-core lid (4)`) |
| **Structured table (face × picked/default)** | Axis totals only | No table (5-line card) | Yes (4 rows: cheeks, roof, floor, stop) | Yes (5 rows: base cheek, lever cheek, floor, roof, stop + `RULE`) |
| **Picked & default numbers accurate** | Yes (`8.20×18.70` vs `8.70×19.35`) | Partial (default `19.10`, omits `+0.25` roof) | Yes (both hosts, per face) | Yes (both hosts, per face) |
| **Minimal text** | Yes | Partial (5-line prose card) | Yes | Yes |
| **Where numbers come from** | New hand-authored JSON (`hardware/ledger/fit-clearances.json`) + `scalars.json` + `native-queries.json` | New hand-authored JSON (`hardware/reference/wago-221/fitted-pocket.json`) duplicating all values | Reads bench/layout/catalog JSONs directly; no duplicated numbers | Parses owning Rust CAD (`junctions.rs`, `shell.rs`, `wells.rs`) + `scalars.json`, `junctions.json`, `replica-evidence.json`, `fit-toolpaths.json` |
| **Tests added (`npm test`)** | 2 new test files (same 4 baseline failures) | 2 new test files (same 4 baseline failures) | 0 test files (same 4 baseline failures) | 2 new test files + 1 updated (same 4 baseline failures) |

---

## Closer Look: Sol 6.2 vs. Gemini 4 Neon

Both Sol and Neon reached the target bar from a single prompt — splitting the asymmetric back-top opening (floor `−0.175`, supported roof `+0.075`) from the symmetric cold-core lid opening (`−0.05` floor and roof) while deriving the `8.70 × 19.35 mm` default from the shared fit catalog. The split between them is in how each rendered the surfaces, sourced its data, and verified its work:

| Sol 6.2 — Cold-core lid view | Neon 4 — End view detail | Neon 4 — Cold-core lid table |
|---|---|---|
| ![Sol 6.2 Cold-core lid desktop view](img/sol-6.2-lid-desktop.webp) | ![Neon 4 opening end view](img/neon-4-end-view.webp) | ![Neon 4 Cold-core lid table](img/neon-4-lid-table.webp) |

- **Surfaces:** Sol invoked `hsm render` against the published machine mesh to commit two static WebP renders of the actual printed pockets (`back-top` and `lid`) beside the connector. Neon kept the view live in Three.js — drawing the surrounding PET-GF host walls, solid orange picked surfaces, dashed cyan default surfaces, and print-up arrow directly around the interactive WAGO mesh, with clicking a table row emphasizing that face in 3D. Neon's shell is a parametric box derived from the CAD dimensions rather than the host part's mesh.
- **Single source of truth:** Sol read the bench coupon JSONs (`physical-result.json`, `production-openings.json`), layout JSON, and catalog directly, but committed two pre-rendered static images and added no tests. Neon read directly from the owning Rust CAD files (`junctions.rs`, `shell.rs`, `wells.rs`) alongside the catalog and coupon toolpath files, committed no static renders, and added unit and browser tests (`web/tests/material-fits.test.js`, `web/tests/browser/material-clearances.browser.js`, and `web/tests/material-tabs.test.js`).
- **Scope and pace:** Sol finished fastest (`13 min`, 305 insertions across 11 files, $3.16). Neon delivered the fullest interactive implementation in `19 min` (1,888 insertions across 12 files, 46 model calls) while visually checking its own rendered pages with headless captures before committing.

---

## Run Metrics, Cost, and Follow-Through

| Model & Harness | Effort | Wall Time | Model Calls | Tool Calls | Tokens Written | Thinking | Peak Context | Committed Diff | Cost |
|---|---|---|---|---|---|---|---|---|---|
| **Sonnet 5.5** · OpenCode | `max` | 28 min (1,704 s) | 97 | 153 | 213k | 158k | 486k | 17 files (`+579 / −15`) | $6.49 (Anthropic API) |
| **Inkling 2 Mini** · OpenCode | `max` | 38 min (2,257 s) | 268 | 267 | 187k | inside 187k | 426k | 12 files (`+542 / −11`) | $1.10 (Thinking Machines API) |
| **GPT-6.2 Sol** · OpenCode | `max` | 13 min (794 s) | 59 | 160 | 50k | 24k | 244k | 11 files (`+305 / −24`) | $3.16 (OpenAI API) |
| **Gemini 4 Neon** · Antigravity CLI | `xhigh` | 19 min (1,124 s) | 46 | 157 | 160k | 49k | 413k | 12 files (`+1,888 / −17`) | Google AI Pro plan (18% of 5 h window, 5% of week; ~$5.50 at API list rates) |

- **Cost vs. output:** Inkling was cheapest ($1.10) but missed the table and the supported-roof default. Sonnet cost the most in direct API spend ($6.49) and stayed at an axis-only 2D view. Sol delivered an accurate per-face view at half Sonnet's cost ($3.16) with static CAD renders and no tests. Neon delivered live 3D, dual cross-sections, per-face source-derived tables, and tests inside the flat Google AI Pro plan (~5 comparable runs per 5-hour window).
- **Immediate adoption on `main`:** Following these results on 2026-11-28, Derek asked Neon to implement its evaluation design on `homesodamachine.com` as the live `Fit` view with an `Apart` / `Seated` toggle and assembly orientation (`1b8852c44`, live at [HSM-0050 Fit view](https://homesodamachine.com/parts#material:HSM-0050?view=fit)), and began using Antigravity with Gemini 4 Neon (`xhigh`) across subsequent hardware, firmware, ledger, and web sessions.

---

## Prompt, Ground Truth, and Target Reference

### Prompt (verbatim, single turn)

> I'd like to be able to see, on our website, these "dialed in" dimensions. When I view this material, the WAGO 3-way, I'd like its fitted clearances to be a view mode - we have other view modes already (3D, Drawing, Print, PCB), this is just another view mode, and it shows clearly those clearances. I would like to be able to see the other object's surfaces we are fitted to, I would like to see the numbers we picked, and I would like to see what our default clearance guidance would have given us instead. I don't need a bunch of text for this, I just want the visual and the numbers and basic labels for those things.

Two screenshots accompanied the message — Derek's Codex "Back top" task showing the dialed-in WAGO openings, and the WAGO 3-way page at `8d658db23` before any clearance view existed:

| Attached screenshot 1 (Codex "Back top") | Attached screenshot 2 (WAGO page at `8d658db23`) |
|---|---|
| ![Prompt attachment 1: Codex Back top](img/prompt-codex-backtop.webp) | ![Prompt attachment 2: WAGO page at base](img/prompt-wago-base.webp) |

### Reference Target (GPT-6.2 Astra in Codex, two turns)

Before the four-way test, GPT-6.2 Astra built the production `Clearances` view on `homesodamachine.com` across two turns (`f2afb216a`..`c7a460abb`). Its second-turn result served as the visual and structural bar:

![GPT-6.2 Astra two-turn Clearances view on homesodamachine.com](img/target-astra-desktop.webp)

### CAD & Catalog Ground Truth at `8d658db23`

Owning sources: [`junctions.rs`](../../hardware/printed-parts/enclosure/enclosure/numbers/junctions.rs), [`shell.rs`](../../hardware/printed-parts/enclosure/enclosure/numbers/shell.rs), [`wells.rs`](../../hardware/printed-parts/cold-core/foam-cap/numbers/wells.rs), [`junctions.json`](../../hardware/manifold-layout/junctions.json), [`replica-evidence.json`](../../hardware/reference/wago-221/replica-evidence.json), [`scalars.json`](../../tools/hsm/shared-data/catalog/scalars.json), and [`2026-11-27-fit-c-mark2`](../../hardware/print-tests/wago-pocket-support/prints/2026-11-27-fit-c-mark2/).

- **WAGO 221-413 envelope:** `8.40 × 18.80 mm` (9.30 mm inserted depth).
- **Picked opening (Mark2 accepted coupon):** `8.20 × 18.70 mm` nominal (`8.20 × 18.66 mm` sliced clear), `9.45 mm` deep (`+0.15 mm` blind-stop gap).
- **Default clearance guidance (`scalars.json`):** `fits.slip = 0.15 mm` per mating face plus `fits.supported_surface = 0.25 mm` on the overhanging printed roof → `8.70 × 19.35 mm` (`+0.15` cheeks/floor/stop, `+0.40` supported roof).
- **Per-face picked clearance to nominal:**
  - **Back top (6 wells, `HSM-0081`):** cheeks `−0.10`, printed floor `−0.175`, supported roof `+0.075`, blind stop `+0.15`.
  - **Cold-core lid (4 wells, `HSM-0020`):** cheeks `−0.10`, printed floor `−0.05`, supported roof `−0.05`, blind stop `+0.15`.

---

## Method & Harness Notes

- **Isolation:** Every run started from a warmed copy of commit `8d658db23` with a local bare remote, a local site stand-in, and tool fences blocking `homesodamachine.com`, GitHub, and the live checkout. Runs executed sequentially on the same 8 GB Mac to avoid swap contention.
- **Set-aside run:** Sonnet's first run (43 min, $11.38) opened the live WAGO page via OpenCode's `browse` MCP at minute 8.7 and saw Astra's `3D | Clearances` switch. The `browse` fence was added and Sonnet was re-run clean; the table and screenshots above use the clean run.
- **Harness difference:** Sonnet 5.5, Inkling 2 Mini, and GPT-6.2 Sol ran in OpenCode Desktop at `max` effort. Gemini 4 Neon ran in Google's Antigravity CLI (`agy 1.5.19`) at `gemini-4-neon-xhigh` (its top effort tier; it has no `max`) because Google AI Pro usage runs through Antigravity rather than OpenCode. The same prompt, starting checkout, stand-in remote/site, and isolation fences applied (enforced via an Antigravity `PreToolUse` hook); Neon triggered zero fence refusals and did not use a browser MCP.
- **Screenshots & tests:** Desktop captures were taken in headless Chrome at `1440×900` (2×) and phone captures at `390×844` (3×). `npm test` in `web/` had 4 pre-existing failures at `8d658db23`; none of the four runs introduced a new failure.
