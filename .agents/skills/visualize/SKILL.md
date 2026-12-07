---
name: visualize
description: Show Home Soda Machine geometry via published ?find= model links, native hsm render / look.sh payload renders, kept enclosure changes/, and tools/viz/shot.mjs captures. Use for HSM CAD visuals, machine comparisons, and requested HTML captures.
---

# Visualize

Show Home Soda Machine geometry and measured visuals directly rather than describing them in prose. A repository change to the site, a drawing, or a guide belongs in that deliverable.

## 1. Choose the right HSM visual

1. **Locate an existing part or spot**: run [Part search](../../../tools/find-part.mjs) and link the published model URL ending in `?find=` (which highlights, labels, and frames the subject). Measure checkout payloads with the [geometry tools](../../../tools/hsm/README.md).
2. **Render real CAD triangles**: run native `hsm render` or [look.sh](../../../tools/look.sh) through `tools/run` so payloads draw with the viewer's materials and lighting. Keep before/after comparisons at one camera and scale, and base captions on measured geometry.
3. **Track enclosure changes and new concepts**: keep enclosure before/after snapshots in [changes/](../../../changes/README.md) via the existing snapshot and publication flow. Prototype new concepts in the [Rust sandbox](../../../tools/hsm/sandbox/README.md), reuse their payload for native renders, and publish completed parts through the normal producer flow.
4. **Interactive explanations and HTML captures**: keep one dominant visual with measured values labeled in units and controls that answer the question. Capture requested HTML views with [shot.mjs](../../../tools/viz/shot.mjs), checking mobile and desktop widths when supported.

## 2. Share captured images and verify

Curate and show representative captures (`hsm render` / `look.sh` renders, `drawing-review` crops, `panelcam` display photos, printer camera frames, iOS/browser screenshots) inline or via clickable links per global `working-with-derek.md`.

Before replying, verify:
- Every embedded or linked image/render path exists on disk and comes from the current checkout (not a stale render).
- Comparison frames share camera and scale, and every reported dimension or gap includes units backed by a measurement.
- Published `homesodamachine.com` links (`?find=`, Print view, material page, or pick link) are set off clearly for scanning.
