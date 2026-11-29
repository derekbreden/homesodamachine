/**
 * Thin local entrypoint so `bun render-board.ts reed-stick.tsx` from this
 * directory (the build-all.js contract) runs the shared render pipeline in
 * ../pcba/render-board.ts against this board.
 */
import { spawnSync } from "node:child_process"
import path from "node:path"

const target = path.resolve(process.argv[2] || path.join(import.meta.dir, "reed-stick.tsx"))
const extra = process.argv.slice(3)
const shared = path.resolve(import.meta.dir, "..", "pcba", "render-board.ts")
const res = spawnSync("bun", [shared, target, ...extra], { stdio: "inherit" })
process.exit(res.status ?? 1)
