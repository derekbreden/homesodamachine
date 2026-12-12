/**
 * Thin local entrypoint so `bun render-board.ts companion-mainboard.tsx`
 * runs the shared render pipeline in ../../../../hardware/pcb/pcba/render-board.ts.
 */
import { spawnSync } from "node:child_process"
import path from "node:path"

const target = path.resolve(process.argv[2] || path.join(import.meta.dir, "companion-mainboard.tsx"))
const extra = process.argv.slice(3)
const shared = path.resolve(import.meta.dir, "..", "..", "..", "..", "hardware", "pcb", "pcba", "render-board.ts")
const res = spawnSync("bun", [shared, target, ...extra], { stdio: "inherit" })
process.exit(res.status ?? 1)
