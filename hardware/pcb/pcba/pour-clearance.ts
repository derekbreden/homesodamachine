/**
 * pour-clearance.ts — net-class clearance applied over the exported circuit-json. A pour
 * declares it on the board, beside its outline:
 *
 *   <copperpour connectsTo="net.V12" netClearance="0.5mm from V3V3, V5, SDA, SCL" ... />
 *
 * findPourClearanceRules reads that off the source (tscircuit doesn't know netClearance and drops
 * it, so the rule is carried in the attribute and parsed here, like pretty=). widenPourVoids
 * applies it: each <copperpour> arrives already solved into a brep — an outer_ring plus inner_rings,
 * one per antipad void the solver cut around a foreign pad at its single clearance — and for a
 * declared net pair this appends a larger keepout ring around the foreign pad. A name with no
 * poured net behind it (SDA) is matched on port name, and a netless SMD dot inside a declaring pour
 * (a fiducial) takes the pour's widest clearance. The gerber converter draws every inner_ring as
 * a clear region, so the larger overlapping clear is the one that takes.
 * Per layer: the V12 pour clears around the low-voltage pads under it; the planes it pairs with
 * clear around the 12V barrels punching through them.
 *
 * Read live every build — a part moving re-cuts the voids. No-op on a board with no netClearance.
 */

export type ClearanceRule = { a: string; b: string; clearanceMm: number }

// Read each pour's `netClearance="<mm>mm from NetA, NetB, …"` into unordered net pairs, paired with
// the pour's own net (connectsTo). The aggressor is the declaring pour's net; the rest are victims.
export function findPourClearanceRules(src: string): ClearanceRule[] {
  const rules: ClearanceRule[] = []
  for (const el of src.match(/<copperpour\b[\s\S]*?\/>/g) || []) {
    const decl = (el.match(/\bnetClearance="([^"]*)"/) || [])[1]
    const net = (el.match(/\bconnectsTo="net\.([^"]*)"/) || [])[1]
    if (!decl || !net) continue
    const m = decl.match(/^\s*([\d.]+)\s*mm\s+from\s+(.+)$/i)
    if (!m) continue
    const clearanceMm = parseFloat(m[1]!)
    for (const v of m[2]!.split(",").map((s) => s.trim()).filter(Boolean)) rules.push({ a: net, b: v, clearanceMm })
  }
  return rules
}

type Vert = { x: number; y: number }

// point in polygon, ray cast
function pointInPolygon(x: number, y: number, verts: Vert[]): boolean {
  let inside = false
  for (let i = 0, j = verts.length - 1; i < verts.length; j = i++) {
    const xi = verts[i]!.x, yi = verts[i]!.y, xj = verts[j]!.x, yj = verts[j]!.y
    if (((yi > y) !== (yj > y)) && (x < ((xj - xi) * (y - yi)) / (yj - yi) + xi)) inside = !inside
  }
  return inside
}

// axis-aligned half-extent {hx,hy} of a pad's copper
function padHalfExtent(pad: any): { hx: number; hy: number } {
  if (pad.type === "pcb_smtpad") {
    if (pad.shape === "circle") return { hx: pad.radius, hy: pad.radius }
    return { hx: (pad.width ?? 0) / 2, hy: (pad.height ?? 0) / 2 }
  }
  if (pad.shape === "circular_hole_with_rect_pad") {
    const w = pad.rect_pad_width ?? pad.outer_diameter ?? pad.hole_diameter ?? 0
    const h = pad.rect_pad_height ?? pad.outer_diameter ?? pad.hole_diameter ?? 0
    const rot = ((pad.rect_ccw_rotation ?? 0) * Math.PI) / 180
    if (rot) {
      const c = Math.abs(Math.cos(rot)), s = Math.abs(Math.sin(rot))
      return { hx: (w / 2) * c + (h / 2) * s, hy: (w / 2) * s + (h / 2) * c }
    }
    return { hx: w / 2, hy: h / 2 }
  }
  const d = pad.outer_diameter ?? pad.hole_diameter ?? 0
  return { hx: d / 2, hy: d / 2 }
}

// An SMD pad is on its one layer; a plated through-hole (top..bottom) is on every copper layer.
function padOnLayer(pad: any, layer: string): boolean {
  if (pad.type === "pcb_smtpad") return pad.layer === layer
  const ls: string[] = pad.layers || []
  return ls.includes(layer) || (ls.includes("top") && ls.includes("bottom"))
}

// pad bbox grown by clr, wound CCW like the solver's inner_rings
function keepoutRing(cx: number, cy: number, hx: number, hy: number): { vertices: Vert[] } {
  return { vertices: [
    { x: cx - hx, y: cy - hy }, { x: cx + hx, y: cy - hy },
    { x: cx + hx, y: cy + hy }, { x: cx - hx, y: cy + hy },
  ] }
}

export type WidenStats = { added: number; perPour: Record<string, number>; pads: string[] }

export type FastenerAnnulus = { name: string; rMm: number; net: string | null; face: "top" | "bottom" | null }

// Read each plated hole's `fastenerAnnulus="<mm>mm[ <face>]"` — the radius its fastener stack
// (screw head / standoff / washer) sweeps, and the face it sweeps ("top" / "bottom"; omitted =
// both outer faces) — plus the hole's name and declared net (connectsTo). Carried in the source
// attribute and parsed here, exactly like netClearance above (tscircuit's platedhole schema
// strips the unknown prop).
export function findFastenerAnnuli(src: string): FastenerAnnulus[] {
  const out: FastenerAnnulus[] = []
  for (const el of src.match(/<platedhole\b[\s\S]*?\/>/g) || []) {
    const m = el.match(/\bfastenerAnnulus="([\d.]+)\s*mm(?:\s+(top|bottom))?"/)
    const name = (el.match(/\bname="([^"]*)"/) || [])[1]
    if (!m || !name) continue
    const net = (el.match(/\bconnectsTo="net\.([^"]*)"/) || [])[1] ?? null
    out.push({ name, rMm: parseFloat(m[1]!), net, face: (m[2] as "top" | "bottom") ?? null })
  }
  return out
}

/** Cut each declared hole's fastener keepout into the pours. For each hole (matched by
 *  port_hints name), every brep pour on the declared face — both outer faces when none is
 *  declared — whose net differs from the hole's own gets a square keepout ring (keepoutRing,
 *  widenPourVoids' geometry) of half-extent rMm: clearance is rMm on the axes, more on the
 *  diagonals, and a pour edge nearer than rMm is crossed outright — no crescent scrap survives
 *  between ring and edge. Undeclared faces and the inner planes keep the solver's antipad.
 *  Mutates `circuit` in place; same stats shape as widenPourVoids. */
export function widenFastenerAnnuli(circuit: any[], annuli: FastenerAnnulus[]): WidenStats {
  const stats: WidenStats = { added: 0, perPour: {}, pads: [] }
  if (!annuli.length) return stats
  const by = (t: string) => circuit.filter((e) => e.type === t)
  const netById: Record<string, string> = Object.fromEntries(by("source_net").map((n) => [n.source_net_id, n.name]))
  const holes = by("pcb_plated_hole")
  for (const a of annuli) {
    const hole = holes.find((h) => (h.port_hints || []).includes(a.name))
    if (!hole) continue
    for (const pour of by("pcb_copper_pour")) {
      if (pour.shape !== "brep" || !pour.brep_shape) continue
      if (a.face ? pour.layer !== a.face : pour.layer !== "top" && pour.layer !== "bottom") continue
      if (netById[pour.source_net_id] === a.net) continue
      const outer: Vert[] = pour.brep_shape.outer_ring?.vertices
      if (!outer?.length || !pointInPolygon(hole.x, hole.y, outer)) continue
      pour.brep_shape.inner_rings = pour.brep_shape.inner_rings || []
      pour.brep_shape.inner_rings.push(keepoutRing(hole.x, hole.y, a.rMm, a.rMm))
      stats.added++
      stats.perPour[pour.pcb_copper_pour_id] = (stats.perPour[pour.pcb_copper_pour_id] || 0) + 1
      stats.pads.push(`${a.name}→${netById[pour.source_net_id]}@${pour.layer}`)
    }
  }
  return stats
}

/**
 * The ESP32-WROOM antenna keepout box, in board mm — the region no copper may enter: every pour is
 * carved out of it (antennaKeepout, below) AND no signal trace or via may cross it (the DRC enforces
 * that in clearance.ts, reading this same box, so pours and signals answer to one keepout). The box
 * is the footprint's silk antenna outline (part-frame x −16.764…−10.48 at rot 0), carried a touch
 * east: east edge cx−10.0, past the outline and ~0.2 mm shy of the module's GND corner pads (west
 * edge ~cx−9.77) that sit just east of it; west edge cx−11.5, off the west board edge. Derived from
 * the WROOM's placed centre (supplier part C701341), assuming the design's rot-0 placement (antenna
 * due west). Returns null if the module isn't placed.
 */
export type Box = { x0: number; y0: number; x1: number; y1: number }
export function antennaKeepoutBox(circuit: any[]): Box | null {
  const by = (t: string) => circuit.filter((e) => e.type === t)
  const sc = by("source_component").find(
    (c) => c.manufacturer_part_number === "ESP32_WROOM_32E_N4" || c.supplier_part_numbers?.jlcpcb?.includes("C701341"),
  )
  if (!sc) return null
  const pc = by("pcb_component").find((p) => p.source_component_id === sc.source_component_id)
  if (!pc?.center) return null
  const cx = pc.center.x, cy = pc.center.y
  return { x0: cx - 11.5, y0: cy - 10, x1: cx - 10.0, y1: cy + 10 }
}

/** Punch the antenna keepout box out of every pour that reaches it, so no plane floods under the
 *  antenna (the module's GND corner pads sit ~1.2 mm east, too close to pull the planes back by
 *  clearance alone). Mutates `circuit`; returns how many pours it cut. */
export function antennaKeepout(circuit: any[]): number {
  const box = antennaKeepoutBox(circuit)
  if (!box) return 0
  const { x0, y0, x1, y1 } = box
  let n = 0
  for (const pour of circuit.filter((e) => e.type === "pcb_copper_pour")) {
    if (pour.shape !== "brep" || !pour.brep_shape) continue
    const outer: Vert[] = pour.brep_shape.outer_ring?.vertices
    if (!outer?.length) continue
    if (Math.min(...outer.map((v) => v.x)) > x1) continue // pour doesn't reach the antenna
    pour.brep_shape.inner_rings = pour.brep_shape.inner_rings || []
    pour.brep_shape.inner_rings.push({ vertices: [
      { x: x0, y: y0 }, { x: x1, y: y0 }, { x: x1, y: y1 }, { x: x0, y: y1 },
    ] })
    n++
  }
  return n
}

/** Drop poured fragments the solver pinched off below the fab minimum feature width — tiny
 *  floating acid-traps (a near-zero-area triangle, a sub-0.1 mm strip) left by its polygon
 *  boolean ops. Gated on BOTH thinness (2·area/perimeter) AND small area so a legitimately
 *  thin-waisted but large connected plane region is never removed; nothing this small can carry
 *  a connection (the smallest via pad is 0.5 mm). Mutates `circuit` in place, returns the count.
 *  Kept in lockstep with clearance.ts's SLIVER check — same thresholds, so the DRC reports zero
 *  once this has run. */
export function dropPourSlivers(circuit: any[], minWidthMm = 0.1, maxAreaMm2 = 0.15): number {
  const isSliver = (pour: any): boolean => {
    const verts: Vert[] = pour.brep_shape?.outer_ring?.vertices
    if (!verts) return false
    if (verts.length < 3) return true
    let area2 = 0, per = 0
    for (let i = 0, j = verts.length - 1; i < verts.length; j = i++) {
      area2 += verts[j]!.x * verts[i]!.y - verts[i]!.x * verts[j]!.y
      per += Math.hypot(verts[i]!.x - verts[j]!.x, verts[i]!.y - verts[j]!.y)
    }
    const area = Math.abs(area2) / 2
    const width = per > 0 ? Math.abs(area2) / per : 0
    return width < minWidthMm && area < maxAreaMm2
  }
  let dropped = 0
  // Splice out the sliver pours (back-to-front so indices stay valid). Removing the element is
  // safe — nothing that small connects anything — and leaves the gerber converter nothing to draw.
  for (let i = circuit.length - 1; i >= 0; i--) {
    if (circuit[i].type === "pcb_copper_pour" && isSliver(circuit[i])) { circuit.splice(i, 1); dropped++ }
  }
  return dropped
}

/** Append a widened keepout ring to every pour wherever a rule-paired foreign pad reaches it.
 *  Mutates `circuit` in place and returns what changed. */
export function widenPourVoids(circuit: any[], rules: ClearanceRule[] = []): WidenStats {
  const by = (t: string) => circuit.filter((e) => e.type === t)
  const SP: Record<string, any> = Object.fromEntries(by("source_port").map((e) => [e.source_port_id, e]))
  const SC: Record<string, any> = Object.fromEntries(by("source_component").map((e) => [e.source_component_id, e]))
  const PP: Record<string, any> = Object.fromEntries(by("pcb_port").map((e) => [e.pcb_port_id, e]))
  const netByKey: Record<string, string> = {}
  for (const n of by("source_net")) if (n.subcircuit_connectivity_map_key) netByKey[n.subcircuit_connectivity_map_key] = n.name
  const netById: Record<string, string> = Object.fromEntries(by("source_net").map((n) => [n.source_net_id, n.name]))

  // A rule names a poured net ("V3V3") or a signal that has no source_net of its own ("SDA"): the
  // signal is every pad whose connectivity group holds a port of that name. A pad with no port
  // at all (a fiducial dot) answers to null; a pad on no connection answers to nothing.
  const portNamesByKey: Record<string, string[]> = {}
  for (const sp of by("source_port")) if (sp.subcircuit_connectivity_map_key) (portNamesByKey[sp.subcircuit_connectivity_map_key] ||= []).push(sp.name)
  const padNames = (pad: any): string[] | null => {
    const pp = PP[pad.pcb_port_id]; const sp = pp && SP[pp.source_port_id]
    if (!sp) return null
    const key = sp.subcircuit_connectivity_map_key
    if (!key) return []
    return netByKey[key] ? [netByKey[key]!] : (portNamesByKey[key] ?? [])
  }
  const padRef = (pad: any): string => {
    const pp = PP[pad.pcb_port_id]; const sp = pp && SP[pp.source_port_id]; const sc = sp && SC[sp.source_component_id]
    return sc ? `${sc.name}.${sp.name}` : (pad.pcb_smtpad_id || pad.pcb_plated_hole_id || "?")
  }
  // victim net -> clearance for a given pour net (rules are unordered pairs)
  const victims = (net: string): Record<string, number> => {
    const r: Record<string, number> = {}
    for (const ru of rules) {
      if (ru.a === net) r[ru.b] = Math.max(r[ru.b] ?? 0, ru.clearanceMm)
      if (ru.b === net) r[ru.a] = Math.max(r[ru.a] ?? 0, ru.clearanceMm)
    }
    return r
  }

  const pads = [...by("pcb_smtpad"), ...by("pcb_plated_hole")]
  const stats: WidenStats = { added: 0, perPour: {}, pads: [] }

  for (const pour of by("pcb_copper_pour")) {
    if (pour.shape !== "brep" || !pour.brep_shape) continue
    const pourNet = netById[pour.source_net_id]; if (!pourNet) continue
    const vic = victims(pourNet); if (!Object.keys(vic).length) continue
    const outer: Vert[] = pour.brep_shape.outer_ring?.vertices; if (!outer?.length) continue
    pour.brep_shape.inner_rings = pour.brep_shape.inner_rings || []
    const xs = outer.map((v) => v.x), ys = outer.map((v) => v.y)
    const x0 = Math.min(...xs), x1 = Math.max(...xs), y0 = Math.min(...ys), y1 = Math.max(...ys)
    const widest = Math.max(...Object.values(vic))
    for (const pad of pads) {
      if (!padOnLayer(pad, pour.layer)) continue
      const names = padNames(pad)
      // A netless SMD dot keeps the pour's widest declared clearance; a netless barrel (a
      // mounting hole) is left to fastenerAnnulus and the solver's antipad.
      const clr = names === null
        ? (pad.type === "pcb_smtpad" ? widest : undefined)
        : names.map((n) => vic[n]).filter((c): c is number => c != null).sort((p, q) => q - p)[0]
      if (clr == null) continue
      const { hx, hy } = padHalfExtent(pad)
      // Reach is by overlap, not by the pad's centre: a pad whose void opens onto the pour's
      // edge sits outside the outer ring and is still owed its clearance. A ring that meets no
      // copper clears nothing.
      if (pad.x + hx + clr < x0 || pad.x - hx - clr > x1 || pad.y + hy + clr < y0 || pad.y - hy - clr > y1) continue
      pour.brep_shape.inner_rings.push(keepoutRing(pad.x, pad.y, hx + clr, hy + clr))
      stats.added++
      stats.perPour[pour.pcb_copper_pour_id] = (stats.perPour[pour.pcb_copper_pour_id] || 0) + 1
      stats.pads.push(`${padRef(pad)}[${names === null ? "netless" : names.find((n) => vic[n] != null)}]→${pourNet}@${pour.layer}`)
    }
  }
  return stats
}

/** The gap the copper-pour solver keeps between a through via's pad and a plane of another net. */
export const VIA_POUR_CLEARANCE_MM = 0.2

/**
 * Every via on the board is one drill through the whole stack: JLCPCB standard assembly drills no
 * blind or buried holes. tscircuit records a pcbPath via by the copper transition it makes — a
 * routeInner via that enters on its pad and leaves on inner1 is `layers: ["top", "inner1"]` — and
 * the pour solver clears a via only on the layers it lists, so the planes below flood over the drill.
 * This restates each such via's barrel as the full stack and cuts into every other-net pour on a
 * layer it did not list the clearance the solver gives a through via: its pad plus
 * VIA_POUR_CLEARANCE_MM, as a polygon that holds the full radius everywhere. Mutates `circuit`;
 * returns the number of vias restated.
 */
export function throughVias(circuit: any[]): number {
  const n = circuit.find((e) => e.type === "pcb_board")?.num_layers ?? 2
  const stack = ["top", ...Array.from({ length: n - 2 }, (_, i) => `inner${i + 1}`), "bottom"]
  const netByKey: Record<string, string> = {}, netById: Record<string, string> = {}
  for (const e of circuit) if (e.type === "source_net") {
    netById[e.source_net_id] = e.name
    if (e.subcircuit_connectivity_map_key) netByKey[e.subcircuit_connectivity_map_key] = e.name
  }
  const SIDES = 24, grow = 1 / Math.cos(Math.PI / SIDES)
  let restated = 0
  for (const via of circuit) {
    if (via.type !== "pcb_via" || stack.every((l) => via.layers?.includes(l))) continue
    const listed = new Set<string>(via.layers ?? [])
    via.layers = [...stack]
    restated++
    const net = netByKey[via.subcircuit_connectivity_map_key]
    const r = via.outer_diameter / 2 + VIA_POUR_CLEARANCE_MM
    for (const pour of circuit) {
      if (pour.type !== "pcb_copper_pour" || pour.shape !== "brep" || !pour.brep_shape) continue
      if (listed.has(pour.layer) || netById[pour.source_net_id] === net) continue
      const outer: Vert[] = pour.brep_shape.outer_ring?.vertices
      if (!outer?.length) continue
      const xs = outer.map((v) => v.x), ys = outer.map((v) => v.y)
      if (via.x + r < Math.min(...xs) || via.x - r > Math.max(...xs) || via.y + r < Math.min(...ys) || via.y - r > Math.max(...ys)) continue
      pour.brep_shape.inner_rings = pour.brep_shape.inner_rings || []
      pour.brep_shape.inner_rings.push({ vertices: Array.from({ length: SIDES }, (_, i) => {
        const a = (2 * Math.PI * i) / SIDES
        return { x: via.x + r * grow * Math.cos(a), y: via.y + r * grow * Math.sin(a) }
      }) })
    }
  }
  return restated
}

/** The clearance every pour keeps from a non-plated hole's wall, on every layer the hole crosses. */
export const NPTH_POUR_CLEARANCE_MM = 0.2
// Carried on top of NPTH_POUR_CLEARANCE_MM so coordinate rounding in the gerbers cannot land under it.
const NPTH_POUR_MARGIN_MM = 0.01
// A web of pour left between a hole's keep-out and a neighbouring void is closed when it is
// narrower than this (dropPourSlivers' minimum feature width).
const HOLE_WEB_MIN_MM = 0.1
const HOLE_WEB_SAMPLE_MM = 0.02   // spacing of the points walked along a neighbouring void's edge
const HOLE_WEB_ROUNDS = 4         // a side moves out at most this many times

type Rect = { x0: number; y0: number; x1: number; y1: number }

/** Push each side of a hole's keep-out out over any web narrower than HOLE_WEB_MIN_MM that it
 *  would leave against another edge of the pour: the pour's own outline, or a neighbouring void.
 *  A void that already crosses the keep-out, or already holds the hole, has no web against it
 *  and is left alone. */
function closeHoleWebs(box: Rect, outline: Vert[], voids: Vert[][]): Rect {
  const reach = HOLE_WEB_MIN_MM + 2 * NPTH_POUR_MARGIN_MM
  const cx = (box.x0 + box.x1) / 2, cy = (box.y0 + box.y1) / 2
  const edges = [outline, ...voids.filter((verts) => !pointInPolygon(cx, cy, verts))]
  let b = { ...box }
  for (let round = 0; round < HOLE_WEB_ROUNDS; round++) {
    const out = { left: false, right: false, down: false, up: false }
    for (const verts of edges) {
      let xa = Infinity, xb = -Infinity, ya = Infinity, yb = -Infinity
      for (const v of verts) { if (v.x < xa) xa = v.x; if (v.x > xb) xb = v.x; if (v.y < ya) ya = v.y; if (v.y > yb) yb = v.y }
      if (xb < b.x0 - HOLE_WEB_MIN_MM || xa > b.x1 + HOLE_WEB_MIN_MM || yb < b.y0 - HOLE_WEB_MIN_MM || ya > b.y1 + HOLE_WEB_MIN_MM) continue
      const near = { left: false, right: false, down: false, up: false }
      let crosses = false
      for (let i = 0, j = verts.length - 1; i < verts.length && !crosses; j = i++) {
        const p = verts[j]!, q = verts[i]!
        const steps = Math.max(1, Math.ceil(Math.hypot(q.x - p.x, q.y - p.y) / HOLE_WEB_SAMPLE_MM))
        for (let k = 0; k < steps; k++) {
          const x = p.x + ((q.x - p.x) * k) / steps, y = p.y + ((q.y - p.y) * k) / steps
          const inX = x > b.x0 && x < b.x1, inY = y > b.y0 && y < b.y1
          if (inX && inY) { crosses = true; break }
          if (inX && y <= b.y0 && y > b.y0 - HOLE_WEB_MIN_MM) near.down = true
          if (inX && y >= b.y1 && y < b.y1 + HOLE_WEB_MIN_MM) near.up = true
          if (inY && x <= b.x0 && x > b.x0 - HOLE_WEB_MIN_MM) near.left = true
          if (inY && x >= b.x1 && x < b.x1 + HOLE_WEB_MIN_MM) near.right = true
        }
      }
      if (crosses) continue
      out.left ||= near.left; out.right ||= near.right; out.down ||= near.down; out.up ||= near.up
    }
    if (!(out.left || out.right || out.down || out.up)) break
    b = { x0: b.x0 - (out.left ? reach : 0), y0: b.y0 - (out.down ? reach : 0), x1: b.x1 + (out.right ? reach : 0), y1: b.y1 + (out.up ? reach : 0) }
  }
  return b
}

/** Square each pour's void around every non-plated hole. The solver clears a hole with a circle
 *  it writes as an inscribed polygon, so its copper stands inside the clearance at every chord
 *  (0.197 mm where 0.2 was asked). A square of half-extent hole radius + NPTH_POUR_CLEARANCE_MM +
 *  NPTH_POUR_MARGIN_MM has no chords: the clearance holds on the axes and grows on the diagonals.
 *  A side that would leave a web thinner than HOLE_WEB_MIN_MM against a neighbouring void moves
 *  out to meet that void (closeHoleWebs). Mutates `circuit` in place and returns the number of
 *  rings added. */
export function widenHoleVoids(circuit: any[]): number {
  let added = 0
  const grow = NPTH_POUR_CLEARANCE_MM + NPTH_POUR_MARGIN_MM
  for (const hole of circuit.filter((e) => e.type === "pcb_hole")) {
    // A rotated slot is boxed by its longer half-extent on both axes.
    const w = hole.hole_width ?? hole.hole_diameter ?? 0, h = hole.hole_height ?? hole.hole_diameter ?? 0
    const turned = !!(hole.ccw_rotation % 180)
    const hx = (turned ? Math.max(w, h) : w) / 2 + grow, hy = (turned ? Math.max(w, h) : h) / 2 + grow
    if (!(hx > grow && hy > grow)) continue
    for (const pour of circuit.filter((e) => e.type === "pcb_copper_pour")) {
      const outer: Vert[] = pour.brep_shape?.outer_ring?.vertices
      if (pour.shape !== "brep" || !outer?.length) continue
      const xs = outer.map((v) => v.x), ys = outer.map((v) => v.y)
      if (hole.x + hx < Math.min(...xs) || hole.x - hx > Math.max(...xs) || hole.y + hy < Math.min(...ys) || hole.y - hy > Math.max(...ys)) continue
      const rings: { vertices: Vert[] }[] = (pour.brep_shape.inner_rings = pour.brep_shape.inner_rings || [])
      const box = closeHoleWebs({ x0: hole.x - hx, y0: hole.y - hy, x1: hole.x + hx, y1: hole.y + hy }, outer, rings.map((r) => r.vertices))
      rings.push(keepoutRing((box.x0 + box.x1) / 2, (box.y0 + box.y1) / 2, (box.x1 - box.x0) / 2, (box.y1 - box.y0) / 2))
      added++
    }
  }
  return added
}

const ringArea = (verts: Vert[]): number => {
  let a2 = 0
  for (let i = 0, j = verts.length - 1; i < verts.length; j = i++) a2 += verts[j]!.x * verts[i]!.y - verts[i]!.x * verts[j]!.y
  return Math.abs(a2) / 2
}

export type OrphanPour = { net: string; layer: string; areaMm2: number; x: number; y: number }

/** Drop pour fragments that touch nothing on their own net. The solver splits a pour wherever
 *  foreign copper cuts all the way across it, and a piece left with no pad, plated hole, via or
 *  trace of the pour's net inside it is copper that connects to nothing. Mutates `circuit` in
 *  place and returns what it dropped. */
export function dropOrphanPours(circuit: any[]): OrphanPour[] {
  const by = (t: string) => circuit.filter((e) => e.type === t)
  const netByKey: Record<string, string> = {}
  for (const n of by("source_net")) if (n.subcircuit_connectivity_map_key) netByKey[n.subcircuit_connectivity_map_key] = n.name
  const netById: Record<string, string> = Object.fromEntries(by("source_net").map((n) => [n.source_net_id, n.name]))
  const SP: Record<string, any> = Object.fromEntries(by("source_port").map((e) => [e.source_port_id, e]))
  const PP: Record<string, any> = Object.fromEntries(by("pcb_port").map((e) => [e.pcb_port_id, e]))
  const ST: Record<string, any> = Object.fromEntries(by("source_trace").map((e) => [e.source_trace_id, e]))
  const keyNet = (key?: string): string | null => (key && netByKey[key]) || null

  // every conductor that can join a pour, as (net, layer or null for a through barrel, point)
  const joins: { net: string; layer: string | null; x: number; y: number }[] = []
  for (const pad of [...by("pcb_smtpad"), ...by("pcb_plated_hole")]) {
    const net = keyNet(SP[PP[pad.pcb_port_id]?.source_port_id]?.subcircuit_connectivity_map_key)
    if (net && pad.x != null) joins.push({ net, layer: pad.type === "pcb_smtpad" ? pad.layer : null, x: pad.x, y: pad.y })
  }
  const traceNet: Record<string, string | null> = {}
  for (const t of by("pcb_trace")) {
    const net = keyNet(ST[t.source_trace_id]?.subcircuit_connectivity_map_key)
    traceNet[t.pcb_trace_id] = net
    if (net) for (const p of t.route || []) if (p.route_type === "wire") joins.push({ net, layer: p.layer, x: p.x, y: p.y })
  }
  for (const v of by("pcb_via")) {
    const net = keyNet(v.subcircuit_connectivity_map_key) ?? traceNet[v.pcb_trace_id] ?? null
    if (net) joins.push({ net, layer: null, x: v.x, y: v.y })
  }

  const dropped: OrphanPour[] = []
  for (let i = circuit.length - 1; i >= 0; i--) {
    const pour = circuit[i]
    const outer: Vert[] = pour.brep_shape?.outer_ring?.vertices
    if (pour.type !== "pcb_copper_pour" || pour.shape !== "brep" || !outer?.length) continue
    const net = netById[pour.source_net_id]
    if (!net) continue
    if (joins.some((j) => j.net === net && (j.layer === null || j.layer === pour.layer) && pointInPolygon(j.x, j.y, outer))) continue
    const areaMm2 = ringArea(outer) - (pour.brep_shape.inner_rings || []).reduce((s: number, r: any) => s + ringArea(r.vertices), 0)
    dropped.push({ net, layer: pour.layer, areaMm2, x: outer.reduce((s, v) => s + v.x, 0) / outer.length, y: outer.reduce((s, v) => s + v.y, 0) / outer.length })
    circuit.splice(i, 1)
  }
  return dropped
}

/** How many void rings the solver cut into each pour, read before any pass here appends to them. */
export function pourRingCounts(circuit: any[]): Record<string, number> {
  const out: Record<string, number> = {}
  for (const e of circuit) if (e.type === "pcb_copper_pour") out[e.pcb_copper_pour_id] = e.brep_shape?.inner_rings?.length ?? 0
  return out
}

const SPECK_CELL_MM = 0.01   // raster pitch for dropVoidSpecks
const SPECK_REACH_MM = 0.3   // how far past an appended clear its leftovers are looked for

/** Clear the specks an appended void leaves standing. The passes above lay rectangular clears
 *  over the solver's rounded antipads, and where a rectangle's edge stops just short of a
 *  neighbouring void, a corner of pour narrower than the fab can etch is left between them. It
 *  is inside the pour's outer ring, so dropPourSlivers cannot see it. Each appended ring's
 *  neighbourhood is rasterised at SPECK_CELL_MM, and every copper component that the clears
 *  enclose and that falls under dropPourSlivers' thresholds gets a clear ring over its bounding
 *  box. `solvedRings` is pourRingCounts from before the appending passes. Mutates `circuit` in
 *  place and returns the count. */
export function dropVoidSpecks(circuit: any[], solvedRings: Record<string, number>, minWidthMm = 0.1, maxAreaMm2 = 0.15): number {
  const bbox = (verts: Vert[]) => ({
    x0: Math.min(...verts.map((v) => v.x)), y0: Math.min(...verts.map((v) => v.y)),
    x1: Math.max(...verts.map((v) => v.x)), y1: Math.max(...verts.map((v) => v.y)),
  })
  let cleared = 0
  for (const pour of circuit.filter((e) => e.type === "pcb_copper_pour")) {
    const outer: Vert[] = pour.brep_shape?.outer_ring?.vertices
    const rings: { vertices: Vert[] }[] = pour.brep_shape?.inner_rings
    if (pour.shape !== "brep" || !outer?.length || !rings?.length) continue
    const appended = rings.slice(solvedRings[pour.pcb_copper_pour_id] ?? rings.length)
    for (const ring of appended) {
      const b = bbox(ring.vertices)
      const x0 = b.x0 - SPECK_REACH_MM, y0 = b.y0 - SPECK_REACH_MM
      const nx = Math.ceil((b.x1 - b.x0 + 2 * SPECK_REACH_MM) / SPECK_CELL_MM), ny = Math.ceil((b.y1 - b.y0 + 2 * SPECK_REACH_MM) / SPECK_CELL_MM)
      const copper = new Uint8Array(nx * ny)
      // even-odd scanline fill of one polygon into the window, at cell centres
      const fill = (verts: Vert[], value: number) => {
        for (let row = 0; row < ny; row++) {
          const y = y0 + (row + 0.5) * SPECK_CELL_MM
          const xs: number[] = []
          for (let i = 0, j = verts.length - 1; i < verts.length; j = i++) {
            const a = verts[i]!, c = verts[j]!
            if ((a.y > y) !== (c.y > y)) xs.push(a.x + ((y - a.y) * (c.x - a.x)) / (c.y - a.y))
          }
          xs.sort((p, q) => p - q)
          for (let k = 0; k + 1 < xs.length; k += 2) {
            const from = Math.max(0, Math.ceil((xs[k]! - x0) / SPECK_CELL_MM - 0.5)), to = Math.min(nx - 1, Math.floor((xs[k + 1]! - x0) / SPECK_CELL_MM - 0.5))
            for (let col = from; col <= to; col++) copper[row * nx + col] = value
          }
        }
      }
      fill(outer, 1)
      for (const r of rings) {
        const rb = bbox(r.vertices)
        if (rb.x1 < x0 || rb.x0 > x0 + nx * SPECK_CELL_MM || rb.y1 < y0 || rb.y0 > y0 + ny * SPECK_CELL_MM) continue
        fill(r.vertices, 0)
      }
      // flood each copper component; one that never reaches the window edge is enclosed by clears
      for (let start = 0; start < copper.length; start++) {
        if (copper[start] !== 1) continue
        const stack = [start]
        copper[start] = 2
        let cells = 0, c0 = nx, c1 = 0, r0 = ny, r1 = 0, open = false
        while (stack.length) {
          const at = stack.pop()!, col = at % nx, row = (at - col) / nx
          cells++
          if (col < c0) c0 = col; if (col > c1) c1 = col; if (row < r0) r0 = row; if (row > r1) r1 = row
          if (col === 0 || row === 0 || col === nx - 1 || row === ny - 1) open = true
          for (const next of [at - 1, at + 1, at - nx, at + nx]) {
            if (next < 0 || next >= copper.length || copper[next] !== 1) continue
            if ((next === at - 1 && col === 0) || (next === at + 1 && col === nx - 1)) continue
            copper[next] = 2
            stack.push(next)
          }
        }
        if (open) continue
        const area = cells * SPECK_CELL_MM * SPECK_CELL_MM
        const long = (Math.max(c1 - c0, r1 - r0) + 1) * SPECK_CELL_MM
        if (!(area / long < minWidthMm && area < maxAreaMm2)) continue
        const pad = 2 * SPECK_CELL_MM
        const sx0 = x0 + c0 * SPECK_CELL_MM - pad, sx1 = x0 + (c1 + 1) * SPECK_CELL_MM + pad
        const sy0 = y0 + r0 * SPECK_CELL_MM - pad, sy1 = y0 + (r1 + 1) * SPECK_CELL_MM + pad
        rings.push(keepoutRing((sx0 + sx1) / 2, (sy0 + sy1) / 2, (sx1 - sx0) / 2, (sy1 - sy0) / 2))
        cleared++
      }
    }
  }
  return cleared
}
