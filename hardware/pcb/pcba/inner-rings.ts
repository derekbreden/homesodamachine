/**
 * Inner-layer annular rings under the barrels an inner-layer trace ends on.
 *
 * Three barrels take an inner-layer trace as the only path to their pin — J8.SDA and J8.SCL,
 * where the I2C star meets the connector, and J4.IO23 — so each wants copper on the layer its
 * trace runs on. Without it the trace reaches the barrel as a cut edge in the hole wall: a
 * connection the plating still makes, over the trace's width rather than the pad's circumference.
 * The gerber writer draws a plated hole's pad on every copper layer the hole lists, and tscircuit
 * lists every layer for a through-hole; `assertInnerRinged` holds the fab set to it for the
 * barrels that depend on it.
 */

/** The centres of the barrels this layer's traces terminate on. */
function ringsOn(circuit: any[], layerRef: string) {
  const holes = circuit.filter((e) => e.type === "pcb_plated_hole")
  const out = new Map<string, { x: number; y: number }>()
  for (const t of circuit) {
    if (t.type !== "pcb_trace") continue
    for (const p of t.route ?? []) {
      if (p.layer !== layerRef) continue
      for (const h of holes)
        if (Math.abs(p.x - h.x) <= 0.05 && Math.abs(p.y - h.y) <= 0.05) out.set(h.pcb_plated_hole_id, { x: h.x, y: h.y })
    }
  }
  return [...out.values()]
}

/** Every inner-layer trace endpoint that lands on a plated hole has a pad flashed under it. */
export function assertInnerRinged(circuit: any[], glayers: Record<string, string>) {
  const gbr: Record<string, string> = { inner1: "In1_Cu", inner2: "In2_Cu" }
  const flashed = (text: string, x: number, y: number) => {
    let cx = 0, cy = 0
    for (const raw of (text ?? "").split("\n")) {
      const m = /^(?:X(-?\d+))?(?:Y(-?\d+))?D0?([123])\*$/.exec(raw.trim())
      if (!m) continue
      if (m[1]) cx = Number(m[1]) * 1e-6
      if (m[2]) cy = Number(m[2]) * 1e-6
      if (m[3] === "3" && Math.abs(cx - x) < 0.02 && Math.abs(cy - y) < 0.02) return true
    }
    return false
  }
  const bare: string[] = []
  for (const layerRef of ["inner1", "inner2"] as const)
    for (const r of ringsOn(circuit, layerRef))
      if (!flashed(glayers[gbr[layerRef]!]!, r.x, r.y))
        bare.push(`  ${layerRef}: barrel at (${r.x.toFixed(3)}, ${r.y.toFixed(3)}) carries a trace on that layer with no pad under it`)
  if (bare.length)
    throw new Error(`zero-ring inner-layer connection:\n${[...new Set(bare)].join("\n")}`)
}
