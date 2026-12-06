# Native marketing tools

`hsm-marketing` prepares display and brand artwork, edits footage and rebuilds
the saved marketing films. Run it from the repository root through
[`tools/run`](../../run). Artwork regeneration, media rendering and kitchen
illustrations run on demand, outside the normal print build.

```sh
tools/run -- hsm-marketing COMMAND --help
```

| Command | Output or purpose |
| --- | --- |
| `make-art enclosure` | Packs the lossless display animation PNG into the firmware art blob; `-o` selects its destination. |
| `make-logos` | Fits source flavor PNGs and packs their display renditions; `--store` selects the store format and `-o` names the blob. |
| `brand-assets` | Writes web, PWA, mobile and PCB brand exports from the source mark and palette; `--preview` adds the reference sheet. |
| `animation-frames` | Exports the display animation PNG and browser motion review artwork; `--from-svg` redraws the animation master. |
| `flavor-placeholders` | Draws the flavor portraits; `--preview` adds their reference sheet. |
| `sync`, `segment`, `make-subtitles` | Align external sound, propose speech scenes and generate output-timed captions. |
| `cut`, `overlays` | Assemble ranges and freezes, then apply captions, graphics and sound cues. |
| `offload` | Archive Canon EOS R50 V media over CCAPI to iCloud Drive, evict local copies and optionally free the SD card; see [Canon wireless offload](../../canon-offload.md). |
| `kitchen-scene` | Renders the kitchen, faucet and cabinet illustrations from current CAD payloads. |
| `studio-stage` | Writes source frames or selected stills for *One Less Errand*. |
| `studio-render` | Runs the resumable studio picture, saved narration, sound and finishing workflow. |
| `studio-clock`, `studio-audio`, `studio-finish` | Write the picture clock, rebuild saved sound and captions, or finish existing frames into the film and player. |
| `explainer-edit`, `explainer-audio` | Rebuild the saved narration edit, timing, captions and sound for *How Carbonation Works*. |
| `explainer-assets` | Refreshes selected current CAD bundles and animation datums for the explainer when requested. |
| `film-narration` | Records or aligns an explicitly requested new performance; regular film rebuilds use the saved recording. |

The [cut and caption contract](../../../marketing/video/cuts.md) and
[overlay schema](../../../marketing/video/overlays.md) describe authored footage
inputs. Command help and the [native source](src/main.rs) own flags and defaults.
Brand, animation and flavor generators accept `--out-root DIR` for isolated exports.

[`brand/display-animation.png`](../../../brand/display-animation.png) is the
lossless display animation master. Factory portraits come from
[`images/`](../../../images/). The shared [display conversion](../display-assets/src/lib.rs)
fits those PNGs, quantizes RGB565 and supplies both the binary packagers and
kitchen textures. `animation-frames --from-svg --out-root DIR` explicitly
regenerates the animation master from the source mark for review.

```sh
tools/run -- hsm-marketing brand-assets --preview
tools/run -- hsm-marketing kitchen-scene --preview --shots kitchen faucet cabinet
tools/run -- hsm-marketing studio-stage --stills --shots hero pour
tools/run -- hsm-marketing studio-render \
  --timing marketing/video/one-less-errand/studio/pacing-review.json
```

Kitchen renders print their output directory. `--out DIR` selects one;
`--shots kitchen faucet cabinet` selects views, and `--preview` makes drafts.
`--width` and `--samples` narrow an explicit review render. The
[website instructions](../../../web/README.md#refreshing-the-illustrations)
cover final PNG-to-WebP publication.

FFmpeg supplies media decoding and encoding. Blender 5.1.2 Cycles supplies the
kitchen and studio renderer, dispatching to Modal NVIDIA L40S cloud GPUs by
default via [Modal Blender](../../render/modal_blender.py) (with parallel chunk
fan-out on `studio-render`, GPU memory snapshots, and credentials from `lockbox`
keys `modal-token-id` and `modal`). Pass `--local` (or `--blender PATH` /
`HSM_BLENDER_BACKEND=local`) to render locally on this Mac, or `--gpu TYPE` to
override the Modal GPU. Redeploy the Modal app after editing
`blender_adapter.py` or `modal_blender.py`:

```sh
modal-python tools/render/modal_blender.py deploy
```

The native [scene descriptors](src/scene.rs),
[kitchen scene](src/kitchen.rs) and [film modules](src/film) own geometry,
materials, cameras, motion and orchestration. They pass self-contained
`.scene.json` + `.bin` bundles to the generic
[Blender adapter](../../render/blender_adapter.py), whose Python boundary
applies those descriptors through the application API (selecting OptiX, CUDA, or
Metal automatically). `--describe-only` on the scene commands writes descriptors
for inspection without starting Blender.

The explainer's picture renderer [`render.mjs`](../../../marketing/video/how-carbonation-works/render.mjs) dispatches to Modal NVIDIA L4 cloud GPUs (`hsm-explainer-render`) by default via [`modal_render.py`](../../../marketing/video/how-carbonation-works/modal_render.py) (with `--local` and `--serve` fallbacks); its saved sound and manual CAD exports use the native commands above.
Optional narration alignment defaults to `~/.local/bin/modal-whisper` (`harness-whisper` GPU `turbo` on Modal L4; pass `--local` or `HARNESS_WHISPER_BACKEND=local` for local `mlx_whisper`).

