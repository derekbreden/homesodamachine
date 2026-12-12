/**
 * routing-kit.ts — Shared pad-introspection, plane-stitching, and deterministic
 * obstacle-aware orthogonal grid router for Home Soda Machine Companion boards.
 *
 * Extends hardware/pcb/pcba/{routing,plane-stitch} to resolve BOTH explicit JSX
 * <footprint> trees AND `@tscircuit/footprinter` strings verbatim, so imported
 * JLCPCB parts never need manual pad-coordinate transcription.
 */
import { cloneElement } from "react"
import { fp } from "@tscircuit/footprinter"

export type Pt = { x: number; y: number }
export type Layer = "top" | "inner1" | "inner2" | "bottom"
export type ViaPt = { x: number; y: number; via: true; toLayer: Layer }
export type PathPt = Pt | ViaPt
export type Box = { x0: number; y0: number; x1: number; y1: number }

export type PlacedPad = {
  names: string[]
  off: [number, number]   // rotated board-axes offset from component center (mm)
  hx: number              // board-axes half-width (mm)
  hy: number              // board-axes half-height (mm)
  kind: "smtpad" | "platedhole"
  layer: string
}

const mm = (v: number | string | undefined): number =>
  v == null ? 0 : typeof v === "number" ? v : parseFloat(v)

const fpCache = new Map<string, any[]>()
function evalFootprintString(str: string): any[] {
  let cached = fpCache.get(str)
  if (!cached) {
    cached = fp.string(str).circuitJson()
    fpCache.set(str, cached)
  }
  return cached
}

function rotHalfExtents(w: number, h: number, deg: number): [number, number] {
  const rad = (deg * Math.PI) / 180
  const c = Math.abs(Math.cos(rad))
  const s = Math.abs(Math.sin(rad))
  return [(w / 2) * c + (h / 2) * s, (w / 2) * s + (h / 2) * c]
}

export function placedPads(node: any): PlacedPad[] {
  const out: PlacedPad[] = []
  let labels: Record<string, string | readonly string[]> = {}

  const aliasNames = (rawHint: string): string[] => {
    const pinKey = /^\d+$/.test(rawHint) ? `pin${rawHint}` : rawHint
    const aliases = labels[pinKey] ?? labels[rawHint]
    const set = new Set<string>([pinKey])
    if (rawHint !== pinKey) set.add(rawHint)
    if (Array.isArray(aliases)) for (const a of aliases) set.add(a)
    else if (typeof aliases === "string") set.add(aliases)
    return [...set]
  }

  const walk = (n: any, rot: number) => {
    if (!n || typeof n !== "object") return
    if (Array.isArray(n)) {
      for (const c of n) walk(c, rot)
      return
    }
    const { type, props = {} } = n
    if (typeof type === "function") {
      try { walk(type(props), rot) } catch {}
      return
    }
    const r = rot + (props.pcbRotation != null ? mm(props.pcbRotation) : 0)
    if (props.pinLabels) labels = props.pinLabels

    if ((type === "smtpad" || type === "platedhole") && props.portHints?.length) {
      const t = (r * Math.PI) / 180
      const cos = Math.cos(t), sin = Math.sin(t)
      const px = mm(props.pcbX), py = mm(props.pcbY)
      const off: [number, number] = [cos * px - sin * py, sin * px + cos * py]
      const w = props.width != null ? mm(props.width)
        : props.outerDiameter != null ? mm(props.outerDiameter)
        : props.outerWidth != null ? mm(props.outerWidth) : 0
      const h = props.height != null ? mm(props.height)
        : props.outerDiameter != null ? mm(props.outerDiameter)
        : props.outerHeight != null ? mm(props.outerHeight) : 0
      const [hx, hy] = rotHalfExtents(w, h, r)
      const names = new Set<string>()
      for (const hint of props.portHints) for (const a of aliasNames(String(hint))) names.add(a)
      out.push({ names: [...names], off, hx, hy, kind: type, layer: props.layer ?? "top" })
    }

    if (typeof props.footprint === "string") {
      const elems = evalFootprintString(props.footprint)
      const t = (r * Math.PI) / 180
      const cos = Math.cos(t), sin = Math.sin(t)
      for (const e of elems) {
        if (e.type !== "pcb_smtpad" && e.type !== "pcb_plated_hole") continue
        const hints: string[] = e.port_hints ?? []
        if (!hints.length) continue
        const px = e.x ?? 0, py = e.y ?? 0
        const off: [number, number] = [cos * px - sin * py, sin * px + cos * py]
        const localRot = e.ccw_rotation ?? e.rect_ccw_rotation ?? 0
        let w = 0, h = 0
        if (e.type === "pcb_smtpad") {
          if (e.shape === "circle") { w = h = (e.radius ?? 0) * 2 }
          else { w = e.width ?? 0; h = e.height ?? 0 }
        } else {
          w = e.outer_width ?? e.rect_pad_width ?? e.outer_diameter ?? e.hole_diameter ?? 0
          h = e.outer_height ?? e.rect_pad_height ?? e.outer_diameter ?? e.hole_diameter ?? 0
        }
        const [hx, hy] = rotHalfExtents(w, h, r + localRot)
        const names = new Set<string>()
        for (const hint of hints) for (const a of aliasNames(String(hint))) names.add(a)
        out.push({
          names: [...names],
          off,
          hx,
          hy,
          kind: e.type === "pcb_smtpad" ? "smtpad" : "platedhole",
          layer: e.layer ?? "top",
        })
      }
    } else if (props.footprint) {
      walk(props.footprint, r)
    }
    if (props.children) walk(props.children, r)
  }
  walk(node, 0)
  return out
}

export type PlacedHole = { off: [number, number]; r: number }

export function placedHoles(node: any): PlacedHole[] {
  const out: PlacedHole[] = []
  const walk = (n: any, rot: number) => {
    if (!n || typeof n !== "object") return
    if (Array.isArray(n)) { for (const c of n) walk(c, rot); return }
    const { type, props = {} } = n
    if (typeof type === "function") { try { walk(type(props), rot) } catch {} return }
    const r = rot + (props.pcbRotation != null ? mm(props.pcbRotation) : 0)
    if (type === "hole") {
      const t = (r * Math.PI) / 180
      const cos = Math.cos(t), sin = Math.sin(t)
      const px = mm(props.pcbX), py = mm(props.pcbY)
      const d = mm(props.diameter ?? props.holeDiameter)
      out.push({ off: [cos * px - sin * py, sin * px + cos * py], r: d / 2 })
    }
    if (typeof props.footprint === "string") {
      const elems = evalFootprintString(props.footprint)
      const t = (r * Math.PI) / 180
      const cos = Math.cos(t), sin = Math.sin(t)
      for (const e of elems) {
        if (e.type !== "pcb_hole") continue
        const px = e.x ?? 0, py = e.y ?? 0
        const d = e.hole_diameter ?? Math.max(e.hole_width ?? 0, e.hole_height ?? 0)
        out.push({ off: [cos * px - sin * py, sin * px + cos * py], r: d / 2 })
      }
    } else if (props.footprint) {
      walk(props.footprint, r)
    }
    if (props.children) walk(props.children, r)
  }
  walk(node, 0)
  return out
}

let boardAnchor: { port: string; x: number; y: number; rot: number } | null = null
export function pathAnchor(el: any, pad = "pin1") {
  boardAnchor = { port: `${el.props.name}.${pad}`, ...placement(el) }
}
export function boardPath(pts: (PathPt | string)[]) {
  if (!boardAnchor) throw new Error("boardPath: call pathAnchor(el) first")
  const a = boardAnchor
  const t = (-a.rot * Math.PI) / 180, c = Math.cos(t), s = Math.sin(t)
  const local = (p: PathPt): PathPt => {
    const dx = p.x - a.x, dy = p.y - a.y
    return { ...p, x: c * dx - s * dy, y: s * dx + c * dy }
  }
  return {
    pcbPathRelativeTo: a.port,
    pcbPaths: [pts.map((p) => (typeof p === "string" ? p : local(p)))],
  }
}

export function placement(el: any): { x: number; y: number; rot: number } {
  const name = el?.props?.name
  const find = (n: any): any => {
    if (!n || typeof n !== "object") return null
    if (Array.isArray(n)) {
      for (const c of n) {
        const f = find(c)
        if (f) return f
      }
      return null
    }
    if (typeof n.type === "function") return find(n.type(n.props ?? {}))
    if (typeof n.type === "string" && n.props?.name === name) return n
    return find(n.props?.children)
  }
  const part = find(el)
  if (!part) throw new Error(`${name}: no intrinsic element found under wrappers`)
  return { x: mm(part.props.pcbX), y: mm(part.props.pcbY), rot: mm(part.props.pcbRotation) }
}

const flatten = (n: any, out: any[] = []): any[] => {
  if (Array.isArray(n)) for (const c of n) flatten(c, out)
  else if (n && typeof n === "object" && n.props) {
    if (typeof n.type === "symbol") flatten(n.props.children, out)
    else out.push(n)
  }
  return out
}

const padSelector = (s: string): [string, string] | null =>
  (/^\.([\w-]+)\s*>\s*\.([\w-]+)$/.exec(s)?.slice(1, 3) as [string, string]) ??
  (/^([\w-]+)\.([\w-]+)$/.exec(s)?.slice(1, 3) as [string, string]) ??
  null

function pointInPoly(x: number, y: number, poly: Pt[]): boolean {
  let inside = false
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const xi = poly[i]!.x, yi = poly[i]!.y, xj = poly[j]!.x, yj = poly[j]!.y
    if (((yi > y) !== (yj > y)) && (x < ((xj - xi) * (y - yi)) / (yj - yi) + xi)) inside = !inside
  }
  return inside
}

/**
 * Stitch every top-layer SMD pad tied to a poured net on another layer with a
 * full-stack through via at pad center — respecting explicit pour outlines so a
 * pad outside a split power island is not blindly stitched into empty space.
 */
export function stitchPlanes(board: any, opts: { skipPads?: Set<string> } = {}) {
  const children = flatten(board.props.children)
  type PourSpec = { layer: string; outline?: Pt[] }
  const poursByNet = new Map<string, PourSpec[]>()
  for (const c of children) {
    if (c.type !== "copperpour") continue
    const net = String(c.props.connectsTo).replace(/^net\./, "")
    const list = poursByNet.get(net) ?? []
    list.push({ layer: c.props.layer, outline: c.props.outline })
    poursByNet.set(net, list)
  }

  const parts = new Map<string, any>()
  for (const c of children) {
    if (c.props?.name && c.type !== "trace" && c.type !== "copperpour") parts.set(c.props.name, c)
  }

  const vias: any[] = []
  const seen = new Set<string>()
  for (const c of children) {
    if (c.type !== "trace") continue
    const ends = [c.props.from, c.props.to]
    const net = ends.find((e: any) => typeof e === "string" && e.startsWith("net."))?.slice(4)
    const pad = ends.find((e: any) => typeof e === "string" && !e.startsWith("net."))
    if (!net || !pad || !poursByNet.has(net)) continue
    const parsed = padSelector(pad)
    if (!parsed) throw new Error(`stitchPlanes: cannot read pad selector ${pad}`)
    const [name, port] = parsed
    if (opts.skipPads?.has(`${name}.${port}`)) continue
    const part = parts.get(name)
    if (!part) throw new Error(`stitchPlanes: ${pad} names no part on the board`)
    const at = placement(part)
    const pads = placedPads(part).filter((p) => p.names.includes(port))
    if (!pads.length) throw new Error(`stitchPlanes: ${name} has no pad ${port}`)
    const netPours = poursByNet.get(net)!
    for (const p of pads) {
      if (p.kind !== "smtpad") continue
      const x = at.x + p.off[0], y = at.y + p.off[1]
      // Skip if already sitting directly on a same-layer pour of this net
      const sameLayer = netPours.some(
        (pr) => pr.layer === p.layer && (!pr.outline || pointInPoly(x, y, pr.outline)),
      )
      if (sameLayer) continue
      // Only place stitch via if another layer actually has this net's pour at (x,y)
      const otherLayer = netPours.some(
        (pr) => pr.layer !== p.layer && (!pr.outline || pointInPoly(x, y, pr.outline)),
      )
      if (!otherLayer) continue
      const key = `${x.toFixed(3)},${y.toFixed(3)}`
      if (seen.has(key)) continue
      seen.add(key)
      vias.push(
        <via
          key={`stitch-${name}-${port}-${vias.length}`}
          pcbX={x}
          pcbY={y}
          fromLayer="top"
          toLayer="bottom"
          connectsTo={`net.${net}`}
        />,
      )
    }
  }
  return cloneElement(board, {}, board.props.children, vias)
}

export type PadInstance = {
  ref: string
  names: string[]
  x: number
  y: number
  hx: number
  hy: number
  kind: "smtpad" | "platedhole"
  layer: string
  net?: string
}

export type RouterConfig = {
  x0: number
  x1: number
  y0: number
  y1: number
  step: number               // grid pitch in mm (e.g. 0.25)
  edgeMargin: number         // clearance to outer board outline (mm)
  viaPadR: number            // via pad radius (mm), e.g. 0.25 (0.5mm dia) or 0.30 (0.6mm dia)
  clearance: number          // target copper-to-copper clearance (mm), e.g. 0.22
  allowViaInPad: boolean     // true for 4L POFV, false for 2L Economic
  avoidPadShadow?: boolean   // block foreign-net traces on other layers under top SMD pads (Gate 3)
  shadowClearance?: number   // through-stack pad shadow clearance (mm), default 0.16
  layers?: ("top" | "bottom")[]
}

/**
 * Deterministic 2-layer ("top" / "bottom") orthogonal A* router with exact pad,
 * drill, stitch-via, cutout, and keepout collision checking.
 */
export class GridRouter {
  readonly cfg: RouterConfig
  readonly nx: number
  readonly ny: number
  readonly pads: PadInstance[] = []
  readonly padByRefPin = new Map<string, PadInstance>()
  readonly fixedVias: { x: number; y: number; r: number; net: string }[] = []
  readonly holes: { x: number; y: number; r: number; ref?: string }[] = []
  readonly keepouts: { box: Box; layers: Set<string> }[] = []
  // Dynamic routed geometry per layer: list of segments + vias with net tag
  readonly segs: { x0: number; y0: number; x1: number; y1: number; hw: number; layer: string; net: string }[] = []
  readonly vias: { x: number; y: number; r: number; net: string }[] = []

  // Occupancy grid per layer: 0 = free, >0 = netId, -1 = hard permanent obstacle
  private netIds = new Map<string, number>()
  private nextNetId = 1

  constructor(cfg: RouterConfig) {
    this.cfg = cfg
    this.nx = Math.floor((cfg.x1 - cfg.x0) / cfg.step) + 1
    this.ny = Math.floor((cfg.y1 - cfg.y0) / cfg.step) + 1
  }

  private getNetId(net: string): number {
    let id = this.netIds.get(net)
    if (!id) {
      id = this.nextNetId++
      this.netIds.set(net, id)
    }
    return id
  }

  addComponent(el: any, pinNets: Record<string, string> = {}) {
    const name = el.props.name as string
    const at = placement(el)
    for (const h of placedHoles(el)) {
      this.holes.push({ x: at.x + h.off[0], y: at.y + h.off[1], r: h.r, ref: name })
    }
    for (const p of placedPads(el)) {
      let net: string | undefined
      for (const nm of p.names) {
        if (pinNets[nm]) { net = pinNets[nm]; break }
      }
      const inst: PadInstance = {
        ref: name,
        names: p.names,
        x: at.x + p.off[0],
        y: at.y + p.off[1],
        hx: p.hx,
        hy: p.hy,
        kind: p.kind,
        layer: p.layer,
        net,
      }
      this.pads.push(inst)
      for (const nm of p.names) {
        if (!this.padByRefPin.has(`${name}.${nm}`)) this.padByRefPin.set(`${name}.${nm}`, inst)
      }
    }
  }

  addHole(x: number, y: number, r: number) {
    this.holes.push({ x, y, r })
  }

  addFixedVia(x: number, y: number, r: number, net: string) {
    this.fixedVias.push({ x, y, r, net })
  }

  addKeepout(box: Box, layers: string[] = ["top", "bottom"]) {
    this.keepouts.push({ box, layers: new Set(layers) })
  }

  addManualSegment(x0: number, y0: number, x1: number, y1: number, width: number, layer: string, net: string) {
    this.segs.push({ x0, y0, x1, y1, hw: width / 2, layer, net })
  }

  /**
   * Check all distinct component pad bounding boxes for physical collisions or
   * tight pad-to-pad clearance before routing. Returns list of collision reports.
   */
  checkPadOverlaps(minGap = 0.22): string[] {
    const errs: string[] = []
    for (let i = 0; i < this.pads.length; i++) {
      const a = this.pads[i]!
      for (let j = i + 1; j < this.pads.length; j++) {
        const b = this.pads[j]!
        if (a.ref === b.ref) continue
        if (a.kind === "smtpad" && b.kind === "smtpad" && a.layer !== b.layer) continue
        const dx = Math.abs(a.x - b.x) - (a.hx + b.hx)
        const dy = Math.abs(a.y - b.y) - (a.hy + b.hy)
        const gap = Math.max(dx, dy)
        if (gap < minGap) {
          errs.push(`PAD OVERLAP (${gap.toFixed(3)}mm): ${a.ref}.${a.names[0]} @(${a.x.toFixed(2)},${a.y.toFixed(2)}) vs ${b.ref}.${b.names[0]} @(${b.x.toFixed(2)},${b.y.toFixed(2)})`)
        }
      }
      for (const h of this.holes) {
        if (h.ref && h.ref === a.ref) continue
        const dx = Math.max(0, Math.abs(a.x - h.x) - a.hx)
        const dy = Math.max(0, Math.abs(a.y - h.y) - a.hy)
        const d = Math.hypot(dx, dy) - h.r
        if (d < minGap) {
          errs.push(`HOLE OVERLAP (${d.toFixed(3)}mm): ${a.ref}.${a.names[0]} @(${a.x.toFixed(2)},${a.y.toFixed(2)}) vs hole @(${h.x.toFixed(2)},${h.y.toFixed(2)}) r=${h.r.toFixed(2)}`)
        }
      }
    }
    return errs
  }

  pin(refPin: string): PadInstance {
    const p = this.padByRefPin.get(refPin)
    if (!p) throw new Error(`GridRouter: unknown pad ${refPin}`)
    return p
  }

  private ix(x: number): number { return Math.round((x - this.cfg.x0) / this.cfg.step) }
  private iy(y: number): number { return Math.round((y - this.cfg.y0) / this.cfg.step) }
  private gx(i: number): number { return this.cfg.x0 + i * this.cfg.step }
  private gy(j: number): number { return this.cfg.y0 + j * this.cfg.step }

  private distPtSeg(px: number, py: number, x0: number, y0: number, x1: number, y1: number): number {
    const dx = x1 - x0, dy = y1 - y0
    const len2 = dx * dx + dy * dy
    if (len2 < 1e-12) return Math.hypot(px - x0, py - y0)
    const t = Math.max(0, Math.min(1, ((px - x0) * dx + (py - y0) * dy) / len2))
    return Math.hypot(px - (x0 + t * dx), py - (y0 + t * dy))
  }

  private segHitsRect(x0: number, y0: number, x1: number, y1: number, rx0: number, ry0: number, rx1: number, ry1: number): boolean {
    // Axis-aligned segment vs axis-aligned rectangle (or short stub)
    const sx0 = Math.min(x0, x1), sx1 = Math.max(x0, x1)
    const sy0 = Math.min(y0, y1), sy1 = Math.max(y0, y1)
    if (sx1 < rx0 || sx0 > rx1 || sy1 < ry0 || sy0 > ry1) return false
    // Exact check for non-axis-aligned short entry/exit stubs
    if (Math.abs(x1 - x0) > 1e-6 && Math.abs(y1 - y0) > 1e-6) {
      const steps = 8
      for (let k = 0; k <= steps; k++) {
        const px = x0 + ((x1 - x0) * k) / steps
        const py = y0 + ((y1 - y0) * k) / steps
        if (px >= rx0 && px <= rx1 && py >= ry0 && py <= ry1) return true
      }
      return false
    }
    return true
  }

  private isCellBlocked(
    x: number,
    y: number,
    layer: "top" | "bottom",
    hw: number,
    net: string,
    endPads: Set<PadInstance>,
  ): boolean {
    const clr = this.cfg.clearance
    if (
      x < this.cfg.x0 + this.cfg.edgeMargin + hw ||
      x > this.cfg.x1 - this.cfg.edgeMargin - hw ||
      y < this.cfg.y0 + this.cfg.edgeMargin + hw ||
      y > this.cfg.y1 - this.cfg.edgeMargin - hw
    ) return true

    for (const k of this.keepouts) {
      if (!k.layers.has(layer)) continue
      if (x >= k.box.x0 - hw - clr && x <= k.box.x1 + hw + clr && y >= k.box.y0 - hw - clr && y <= k.box.y1 + hw + clr) {
        return true
      }
    }
    for (const h of this.holes) {
      if (Math.hypot(x - h.x, y - h.y) < h.r + hw + clr) return true
    }
    for (const v of this.fixedVias) {
      if (v.net === net) continue
      if (Math.hypot(x - v.x, y - v.y) < v.r + hw + clr) return true
    }
    for (const v of this.vias) {
      if (v.net === net) continue
      if (Math.hypot(x - v.x, y - v.y) < v.r + hw + clr) return true
    }
    for (const p of this.pads) {
      if (p.net === net || endPads.has(p)) continue
      if (p.kind === "smtpad" && p.layer !== layer) {
        if (!this.cfg.avoidPadShadow) continue
        const sclr = this.cfg.shadowClearance ?? 0.16
        if (Math.abs(x - p.x) < p.hx + hw + sclr && Math.abs(y - p.y) < p.hy + hw + sclr) return true
        continue
      }
      if (Math.abs(x - p.x) < p.hx + hw + clr && Math.abs(y - p.y) < p.hy + hw + clr) return true
    }
    for (const s of this.segs) {
      if (s.layer !== layer || s.net === net) continue
      if (this.distPtSeg(x, y, s.x0, s.y0, s.x1, s.y1) < s.hw + hw + clr) return true
    }
    return false
  }

  private isViaBlocked(x: number, y: number, net: string): boolean {
    const vr = this.cfg.viaPadR
    const clr = this.cfg.clearance
    if (
      x < this.cfg.x0 + this.cfg.edgeMargin + vr ||
      x > this.cfg.x1 - this.cfg.edgeMargin - vr ||
      y < this.cfg.y0 + this.cfg.edgeMargin + vr ||
      y > this.cfg.y1 - this.cfg.edgeMargin - vr
    ) return true
    for (const k of this.keepouts) {
      if (x >= k.box.x0 - vr - clr && x <= k.box.x1 + vr + clr && y >= k.box.y0 - vr - clr && y <= k.box.y1 + vr + clr) {
        return true
      }
    }
    for (const h of this.holes) {
      if (Math.hypot(x - h.x, y - h.y) < h.r + vr + clr) return true
    }
    for (const v of this.fixedVias) {
      // Never stack two drills closer than 0.25mm unless exact same-net via
      const minD = v.net === net ? 0.55 : v.r + vr + clr
      if (Math.hypot(x - v.x, y - v.y) < minD) return true
    }
    for (const v of this.vias) {
      const minD = v.net === net ? 0.55 : v.r + vr + clr
      if (Math.hypot(x - v.x, y - v.y) < minD) return true
    }
    for (const p of this.pads) {
      if (p.kind === "platedhole") {
        // Never drill a via inside a plated hole barrel!
        if (Math.hypot(x - p.x, y - p.y) < Math.max(p.hx, p.hy) + vr + clr) return true
      } else {
        // For non-POFV boards (allowViaInPad=false), forbid vias on ALL SMD pads including own-net!
        if (!this.cfg.allowViaInPad || p.net !== net) {
          if (Math.abs(x - p.x) < p.hx + vr + clr && Math.abs(y - p.y) < p.hy + vr + clr) return true
        }
      }
    }
    for (const s of this.segs) {
      if (s.net === net) continue
      if (this.distPtSeg(x, y, s.x0, s.y0, s.x1, s.y1) < s.hw + vr + clr) return true
    }
    return false
  }

  private canPadVia(pad: PadInstance, net: string): boolean {
    if (!this.cfg.allowViaInPad || pad.kind !== "smtpad") return false
    const vr = this.cfg.viaPadR
    const clr = this.cfg.clearance
    // Check board edges & keepouts
    if (
      pad.x < this.cfg.x0 + this.cfg.edgeMargin + vr ||
      pad.x > this.cfg.x1 - this.cfg.edgeMargin - vr ||
      pad.y < this.cfg.y0 + this.cfg.edgeMargin + vr ||
      pad.y > this.cfg.y1 - this.cfg.edgeMargin - vr
    ) return false
    for (const k of this.keepouts) {
      if (pad.x >= k.box.x0 - vr - clr && pad.x <= k.box.x1 + vr + clr && pad.y >= k.box.y0 - vr - clr && pad.y <= k.box.y1 + vr + clr) return false
    }
    for (const h of this.holes) {
      if (Math.hypot(pad.x - h.x, pad.y - h.y) < h.r + vr + clr) return false
    }
    // Check foreign pads on top (pad-via spans top..bottom so must clear top neighbors!)
    for (const p of this.pads) {
      if (p === pad || p.net === net) continue
      const dx = Math.max(0, Math.abs(pad.x - p.x) - p.hx)
      const dy = Math.max(0, Math.abs(pad.y - p.y) - p.hy)
      if (Math.hypot(dx, dy) < vr + clr) return false
    }
    for (const v of this.fixedVias) {
      const minD = v.net === net ? 0.55 : v.r + vr + clr
      if (Math.hypot(pad.x - v.x, pad.y - v.y) < minD) return false
    }
    for (const v of this.vias) {
      // Allow sharing an existing exact-same-point same-net pad via!
      if (v.net === net && Math.hypot(pad.x - v.x, pad.y - v.y) < 0.02) continue
      const minD = v.net === net ? 0.55 : v.r + vr + clr
      if (Math.hypot(pad.x - v.x, pad.y - v.y) < minD) return false
    }
    for (const s of this.segs) {
      if (s.net === net) continue
      if (this.distPtSeg(pad.x, pad.y, s.x0, s.y0, s.x1, s.y1) < s.hw + vr + clr) return false
    }
    return true
  }

  private findEscape(
    pad: PadInstance,
    hw: number,
    net: string,
    endPads: Set<PadInstance>,
    allowBottom: boolean,
    blocked: Uint8Array,
    allowLayers: number,
  ): { ix: number; iy: number; layer: "top" | "bottom"; viaOnPad?: boolean }[] {
    const N = this.nx * this.ny
    const cands: { ix: number; iy: number; layer: "top" | "bottom"; viaOnPad?: boolean; d: number }[] = []
    const cx = this.ix(pad.x), cy = this.iy(pad.y)
    const padViaOk = allowBottom && allowLayers === 2 && this.canPadVia(pad, net)
    // tscircuit pcbPaths ALWAYS starts/ends on "top" unless an explicit { via: true, toLayer }
    // transitions layers; platedhole pads therefore always enter/exit on "top" (never via-in-hole).
    const layers: ("top" | "bottom")[] = padViaOk ? ["top", "bottom"] : ["top"]
    const maxR = Math.ceil((Math.max(pad.hx, pad.hy) + 2.2) / this.cfg.step)

    for (const layer of layers) {
      const li = layer === "top" ? 0 : 1
      const base = li * N
      const viaOnPad = layer === "bottom" && pad.kind === "smtpad"
      const localCands: { ix: number; iy: number; d: number }[] = []
      for (let dj = -maxR; dj <= maxR; dj++) {
        const j = cy + dj
        if (j < 1 || j >= this.ny - 1) continue
        const row = base + j * this.nx
        const y = this.gy(j)
        for (let di = -maxR; di <= maxR; di++) {
          const i = cx + di
          if (i < 1 || i >= this.nx - 1) continue
          if (blocked[row + i]) continue
          const d = Math.hypot(this.gx(i) - pad.x, y - pad.y)
          if (d <= 2.6) localCands.push({ ix: i, iy: j, d })
        }
      }
      localCands.sort((a, b) => a.d - b.d)
      let picked = 0
      for (const c of localCands) {
        if (picked >= 16) break
        const x = this.gx(c.ix), y = this.gy(c.iy)
        if (!this.stubBlocked(pad.x, pad.y, x, y, layer, hw, net, endPads)) {
          cands.push({ ix: c.ix, iy: c.iy, layer, viaOnPad, d: c.d + (viaOnPad ? 0.4 : 0) })
          picked++
        }
      }
    }
    return cands.map(({ ix, iy, layer, viaOnPad }) => ({ ix, iy, layer, viaOnPad }))
  }

  private stubBlocked(
    x0: number, y0: number, x1: number, y1: number,
    layer: "top" | "bottom", hw: number, net: string, endPads: Set<PadInstance>,
  ): boolean {
    const clr = this.cfg.clearance
    const steps = Math.max(2, Math.ceil(Math.hypot(x1 - x0, y1 - y0) / 0.1))
    for (let k = 1; k <= steps; k++) {
      const px = x0 + ((x1 - x0) * k) / steps
      const py = y0 + ((y1 - y0) * k) / steps
      for (const p of this.pads) {
        if (p.net === net || endPads.has(p)) continue
        if (p.kind === "smtpad" && p.layer !== layer) {
          if (!this.cfg.avoidPadShadow) continue
          const sclr = this.cfg.shadowClearance ?? 0.16
          if (Math.abs(px - p.x) < p.hx + hw + sclr && Math.abs(py - p.y) < p.hy + hw + sclr) return true
          continue
        }
        if (Math.abs(px - p.x) < p.hx + hw + clr * 0.9 && Math.abs(py - p.y) < p.hy + hw + clr * 0.9) return true
      }
      for (const s of this.segs) {
        if (s.layer !== layer || s.net === net) continue
        if (this.distPtSeg(px, py, s.x0, s.y0, s.x1, s.y1) < s.hw + hw + clr * 0.9) return true
      }
      for (const v of this.fixedVias) {
        if (v.net === net) continue
        if (Math.hypot(px - v.x, py - v.y) < v.r + hw + clr * 0.9) return true
      }
      for (const v of this.vias) {
        if (v.net === net) continue
        if (Math.hypot(px - v.x, py - v.y) < v.r + hw + clr * 0.9) return true
      }
    }
    return false
  }

  private fillRect(buf: Uint8Array, base: number, x0: number, y0: number, x1: number, y1: number) {
    const i0 = Math.max(0, Math.ceil((x0 - this.cfg.x0) / this.cfg.step - 1e-9))
    const i1 = Math.min(this.nx - 1, Math.floor((x1 - this.cfg.x0) / this.cfg.step + 1e-9))
    const j0 = Math.max(0, Math.ceil((y0 - this.cfg.y0) / this.cfg.step - 1e-9))
    const j1 = Math.min(this.ny - 1, Math.floor((y1 - this.cfg.y0) / this.cfg.step + 1e-9))
    if (i0 > i1 || j0 > j1) return
    for (let j = j0; j <= j1; j++) {
      const row = base + j * this.nx
      for (let i = i0; i <= i1; i++) buf[row + i] = 1
    }
  }

  private fillCircle(buf: Uint8Array, base: number, cx: number, cy: number, r: number) {
    const i0 = Math.max(0, Math.floor((cx - r - this.cfg.x0) / this.cfg.step))
    const i1 = Math.min(this.nx - 1, Math.ceil((cx + r - this.cfg.x0) / this.cfg.step))
    const j0 = Math.max(0, Math.floor((cy - r - this.cfg.y0) / this.cfg.step))
    const j1 = Math.min(this.ny - 1, Math.ceil((cy + r - this.cfg.y0) / this.cfg.step))
    const r2 = r * r
    for (let j = j0; j <= j1; j++) {
      const dy = this.gy(j) - cy, dy2 = dy * dy
      const row = base + j * this.nx
      for (let i = i0; i <= i1; i++) {
        const dx = this.gx(i) - cx
        if (dx * dx + dy2 < r2) buf[row + i] = 1
      }
    }
  }

  private rasterizeBlocked(
    allowLayers: number,
    hw: number,
    net: string,
    endPads: Set<PadInstance>,
  ): Uint8Array {
    const N = this.nx * this.ny
    const blocked = new Uint8Array(allowLayers * N)
    const clr = this.cfg.clearance
    const m = this.cfg.edgeMargin + hw
    const mi = Math.ceil(m / this.cfg.step)

    for (let li = 0; li < allowLayers; li++) {
      const layer: "top" | "bottom" = li === 0 ? "top" : "bottom"
      const base = li * N

      // Edge margins
      for (let j = 0; j < this.ny; j++) {
        const row = base + j * this.nx
        if (j < mi || j >= this.ny - mi) {
          blocked.fill(1, row, row + this.nx)
        } else {
          for (let i = 0; i < mi && i < this.nx; i++) blocked[row + i] = 1
          for (let i = Math.max(0, this.nx - mi); i < this.nx; i++) blocked[row + i] = 1
        }
      }
      for (const k of this.keepouts) {
        if (!k.layers.has(layer)) continue
        this.fillRect(blocked, base, k.box.x0 - hw - clr, k.box.y0 - hw - clr, k.box.x1 + hw + clr, k.box.y1 + hw + clr)
      }
      for (const h of this.holes) {
        this.fillCircle(blocked, base, h.x, h.y, h.r + hw + clr)
      }
      for (const v of this.fixedVias) {
        if (v.net === net) continue
        this.fillCircle(blocked, base, v.x, v.y, v.r + hw + clr)
      }
      for (const v of this.vias) {
        if (v.net === net) continue
        this.fillCircle(blocked, base, v.x, v.y, v.r + hw + clr)
      }
      for (const p of this.pads) {
        if (p.net === net || endPads.has(p)) continue
        if (p.kind === "smtpad" && p.layer !== layer) {
          if (!this.cfg.avoidPadShadow) continue
          const sclr = this.cfg.shadowClearance ?? 0.16
          this.fillRect(blocked, base, p.x - p.hx - hw - sclr, p.y - p.hy - hw - sclr, p.x + p.hx + hw + sclr, p.y + p.hy + hw + sclr)
          continue
        }
        this.fillRect(blocked, base, p.x - p.hx - hw - clr, p.y - p.hy - hw - clr, p.x + p.hx + hw + clr, p.y + p.hy + hw + clr)
      }
      for (const s of this.segs) {
        if (s.layer !== layer || s.net === net) continue
        const r = s.hw + hw + clr
        if (Math.abs(s.x0 - s.x1) < 1e-6 || Math.abs(s.y0 - s.y1) < 1e-6) {
          this.fillRect(
            blocked, base,
            Math.min(s.x0, s.x1) - r, Math.min(s.y0, s.y1) - r,
            Math.max(s.x0, s.x1) + r, Math.max(s.y0, s.y1) + r,
          )
        } else {
          const i0 = Math.max(0, Math.floor((Math.min(s.x0, s.x1) - r - this.cfg.x0) / this.cfg.step))
          const i1 = Math.min(this.nx - 1, Math.ceil((Math.max(s.x0, s.x1) + r - this.cfg.x0) / this.cfg.step))
          const j0 = Math.max(0, Math.floor((Math.min(s.y0, s.y1) - r - this.cfg.y0) / this.cfg.step))
          const j1 = Math.min(this.ny - 1, Math.ceil((Math.max(s.y0, s.y1) + r - this.cfg.y0) / this.cfg.step))
          for (let j = j0; j <= j1; j++) {
            const y = this.gy(j), row = base + j * this.nx
            for (let i = i0; i <= i1; i++) {
              if (this.distPtSeg(this.gx(i), y, s.x0, s.y0, s.x1, s.y1) < r) blocked[row + i] = 1
            }
          }
        }
      }
    }
    return blocked
  }

  private rasterizeViaBlocked(net: string): Uint8Array {
    const N = this.nx * this.ny
    const vb = new Uint8Array(N)
    const vr = this.cfg.viaPadR
    const clr = this.cfg.clearance
    const mi = Math.ceil((this.cfg.edgeMargin + vr) / this.cfg.step)
    for (let j = 0; j < this.ny; j++) {
      const row = j * this.nx
      if (j < mi || j >= this.ny - mi) vb.fill(1, row, row + this.nx)
      else {
        for (let i = 0; i < mi && i < this.nx; i++) vb[row + i] = 1
        for (let i = Math.max(0, this.nx - mi); i < this.nx; i++) vb[row + i] = 1
      }
    }
    for (const k of this.keepouts) {
      this.fillRect(vb, 0, k.box.x0 - vr - clr, k.box.y0 - vr - clr, k.box.x1 + vr + clr, k.box.y1 + vr + clr)
    }
    for (const h of this.holes) {
      this.fillCircle(vb, 0, h.x, h.y, h.r + vr + clr)
    }
    for (const v of this.fixedVias) {
      this.fillCircle(vb, 0, v.x, v.y, v.net === net ? 0.55 : v.r + vr + clr)
    }
    for (const v of this.vias) {
      this.fillCircle(vb, 0, v.x, v.y, v.net === net ? 0.55 : v.r + vr + clr)
    }
    for (const p of this.pads) {
      if (p.kind === "platedhole") {
        this.fillCircle(vb, 0, p.x, p.y, Math.max(p.hx, p.hy) + vr + clr)
      } else if (!this.cfg.allowViaInPad || p.net !== net) {
        this.fillRect(vb, 0, p.x - p.hx - vr - clr, p.y - p.hy - vr - clr, p.x + p.hx + vr + clr, p.y + p.hy + vr + clr)
      }
    }
    for (const s of this.segs) {
      if (s.net === net) continue
      const r = s.hw + vr + clr
      if (Math.abs(s.x0 - s.x1) < 1e-6 || Math.abs(s.y0 - s.y1) < 1e-6) {
        this.fillRect(vb, 0, Math.min(s.x0, s.x1) - r, Math.min(s.y0, s.y1) - r, Math.max(s.x0, s.x1) + r, Math.max(s.y0, s.y1) + r)
      } else {
        const i0 = Math.max(0, Math.floor((Math.min(s.x0, s.x1) - r - this.cfg.x0) / this.cfg.step))
        const i1 = Math.min(this.nx - 1, Math.ceil((Math.max(s.x0, s.x1) + r - this.cfg.x0) / this.cfg.step))
        const j0 = Math.max(0, Math.floor((Math.min(s.y0, s.y1) - r - this.cfg.y0) / this.cfg.step))
        const j1 = Math.min(this.ny - 1, Math.ceil((Math.max(s.y0, s.y1) + r - this.cfg.y0) / this.cfg.step))
        for (let j = j0; j <= j1; j++) {
          const y = this.gy(j), row = j * this.nx
          for (let i = i0; i <= i1; i++) {
            if (this.distPtSeg(this.gx(i), y, s.x0, s.y0, s.x1, s.y1) < r) vb[row + i] = 1
          }
        }
      }
    }
    return vb
  }

  /**
   * Route a single 2-point connection on the grid and record its copper/vias so
   * all subsequent routes clear it automatically.
   */
  routeNet(
    fromRefPin: string,
    toRefPin: string,
    net: string,
    widthMm = 0.25,
    opts: { preferBottom?: boolean; topOnly?: boolean; extraClearance?: number } = {},
  ): (PathPt | string)[] {
    const a = this.pin(fromRefPin)
    const b = this.pin(toRefPin)
    // Tag both pads with net for same-net recognition
    if (!a.net) a.net = net
    if (!b.net) b.net = net
    const endPads = new Set<PadInstance>([a, b])
    const hw = widthMm / 2
    const origClr = this.cfg.clearance
    if (opts.extraClearance) this.cfg.clearance = opts.extraClearance

    try {
      // Fast check: direct straight unobstructed top connection for very close adjacent pads
      if (
        !opts.preferBottom &&
        (Math.abs(a.x - b.x) < 1e-3 || Math.abs(a.y - b.y) < 1e-3) &&
        Math.hypot(a.x - b.x, a.y - b.y) <= 4.0 &&
        !this.stubBlocked(a.x, a.y, b.x, b.y, "top", hw, net, endPads)
      ) {
        this.segs.push({ x0: a.x, y0: a.y, x1: b.x, y1: b.y, hw, layer: "top", net })
        return [fromRefPin, toRefPin]
      }

      // Fast bounding-box rasterized obstacle bitmaps (~0.3 ms/route)
      const N = this.nx * this.ny
      const allowLayers = opts.topOnly ? 1 : 2
      const blocked = this.rasterizeBlocked(allowLayers, hw, net, endPads)
      const viaBlocked = allowLayers === 2 ? this.rasterizeViaBlocked(net) : null

      const starts = this.findEscape(a, hw, net, endPads, !opts.topOnly && this.cfg.allowViaInPad, blocked, allowLayers)
      const goals = this.findEscape(b, hw, net, endPads, !opts.topOnly, blocked, allowLayers)
      if (!starts.length || !goals.length) {
        throw new Error(`GridRouter: no escape cell for ${fromRefPin} (${starts.length}) -> ${toRefPin} (${goals.length}) on net ${net}`)
      }

      // Soft pad-corridor halo penalty: discourage traces from hugging foreign pad rows
      // (prevents earlier traces from walling off neighboring IC pins!)
      const halo = new Uint8Array(allowLayers * N)
      const HALO_R = 1.0
      for (let li = 0; li < allowLayers; li++) {
        const layer: "top" | "bottom" = li === 0 ? "top" : "bottom"
        const base = li * N
        for (const p of this.pads) {
          if (p.net === net || endPads.has(p)) continue
          if (p.kind === "smtpad" && p.layer !== layer) continue
          this.fillRect(halo, base, p.x - p.hx - HALO_R, p.y - p.hy - HALO_R, p.x + p.hx + HALO_R, p.y + p.hy + HALO_R)
        }
      }

      const goalMap = new Map<number, { ix: number; iy: number; layer: "top" | "bottom"; viaOnPad?: boolean }>()
      for (const g of goals) {
        const li = g.layer === "top" ? 0 : 1
        if (li >= allowLayers) continue
        goalMap.set(li * N + g.iy * this.nx + g.ix, g)
      }
      const gTargetX = b.x, gTargetY = b.y

      // Binary min-heap A*
      const totalStates = allowLayers * N
      const gScore = new Float32Array(totalStates)
      gScore.fill(1e9)
      const parent = new Int32Array(totalStates)
      parent.fill(-1)
      const parentDir = new Int8Array(totalStates)
      parentDir.fill(-1)
      const closed = new Uint8Array(totalStates)

      const heapIdx: number[] = []
      const heapF: number[] = []
      const push = (idx: number, f: number) => {
        heapIdx.push(idx)
        heapF.push(f)
        let k = heapIdx.length - 1
        while (k > 0) {
          const p = (k - 1) >> 1
          if (heapF[p]! <= heapF[k]!) break
          const ti = heapIdx[p]!; heapIdx[p] = heapIdx[k]!; heapIdx[k] = ti
          const tf = heapF[p]!; heapF[p] = heapF[k]!; heapF[k] = tf
          k = p
        }
      }
      const pop = (): number => {
        const top = heapIdx[0]!
        const lastI = heapIdx.pop()!
        const lastF = heapF.pop()!
        if (heapIdx.length) {
          heapIdx[0] = lastI
          heapF[0] = lastF
          let k = 0
          const len = heapIdx.length
          for (;;) {
            const l = 2 * k + 1, r = l + 1
            let m = k
            if (l < len && heapF[l]! < heapF[m]!) m = l
            if (r < len && heapF[r]! < heapF[m]!) m = r
            if (m === k) break
            const ti = heapIdx[m]!; heapIdx[m] = heapIdx[k]!; heapIdx[k] = ti
            const tf = heapF[m]!; heapF[m] = heapF[k]!; heapF[k] = tf
            k = m
          }
        }
        return top
      }

      const startMap = new Map<number, { ix: number; iy: number; layer: "top" | "bottom"; viaOnPad?: boolean }>()
      for (const s of starts) {
        const li = s.layer === "top" ? 0 : 1
        if (li >= allowLayers) continue
        const idx = li * N + s.iy * this.nx + s.ix
        startMap.set(idx, s)
        const d0 = Math.hypot(this.gx(s.ix) - a.x, this.gy(s.iy) - a.y) + (s.viaOnPad ? (opts.preferBottom ? 0.5 : 3.5) : 0)
        gScore[idx] = d0
        const h = 1.25 * (Math.abs(this.gx(s.ix) - gTargetX) + Math.abs(this.gy(s.iy) - gTargetY))
        push(idx, d0 + h)
      }

      const dirs: [number, number][] = [[1, 0], [-1, 0], [0, 1], [0, -1]]
      const VIA_COST = opts.preferBottom ? 2.5 : 8.0
      const BEND_COST = 0.45
      const BOT_PENALTY = opts.preferBottom ? 0.0 : 0.08
      let found = -1
      let expansions = 0
      const MAX_EXPANSIONS = 200000

      while (heapIdx.length && expansions < MAX_EXPANSIONS) {
        const cur = pop()
        if (closed[cur]) continue
        closed[cur] = 1
        expansions++
        if (goalMap.has(cur)) { found = cur; break }

        const li = cur >= N ? 1 : 0
        const rem = cur - li * N
        const cy = Math.floor(rem / this.nx)
        const cx = rem - cy * this.nx
        const curG = gScore[cur]!
        const curDir = parentDir[cur]!

        // 4 orthogonal neighbors
        for (let d = 0; d < 4; d++) {
          const nx = cx + dirs[d]![0], ny = cy + dirs[d]![1]
          if (nx < 1 || nx >= this.nx - 1 || ny < 1 || ny >= this.ny - 1) continue
          const nIdx = li * N + ny * this.nx + nx
          if (closed[nIdx] || blocked[nIdx]) continue
          // Gentle HV directional bias: top prefers horizontal (d=0,1), bottom prefers vertical (d=2,3)
          const wrongDir = (li === 0 && d >= 2) || (li === 1 && d < 2) ? 0.06 : 0
          const stepCost =
            this.cfg.step +
            wrongDir +
            (li === 1 ? BOT_PENALTY : 0) +
            (halo[nIdx] ? 0.55 : 0) +
            (curDir >= 0 && curDir !== d ? BEND_COST : 0)
          const ng = curG + stepCost
          if (ng < gScore[nIdx]!) {
            gScore[nIdx] = ng
            parent[nIdx] = cur
            parentDir[nIdx] = d
            const h = 1.25 * (Math.abs(this.gx(nx) - gTargetX) + Math.abs(this.gy(ny) - gTargetY))
            push(nIdx, ng + h)
          }
        }

        // Layer switch via
        if (allowLayers === 2) {
          const oli = 1 - li
          const nIdx = oli * N + cy * this.nx + cx
          if (!closed[nIdx] && !blocked[nIdx] && !viaBlocked![cy * this.nx + cx]) {
            const vx = this.gx(cx), vy = this.gy(cy)
            const ng = curG + VIA_COST
            if (ng < gScore[nIdx]!) {
              gScore[nIdx] = ng
              parent[nIdx] = cur
              parentDir[nIdx] = -1
              const h = 1.25 * (Math.abs(vx - gTargetX) + Math.abs(vy - gTargetY))
              push(nIdx, ng + h)
            }
          }
        }
      }

      if (found < 0) {
        throw new Error(`GridRouter: NO PATH found for ${fromRefPin} -> ${toRefPin} (net ${net})`)
      }

      // Reconstruct grid path
      const raw: { x: number; y: number; layer: "top" | "bottom" }[] = []
      let cur = found
      while (cur >= 0) {
        const li = cur >= N ? 1 : 0
        const rem = cur - li * N
        const cy = Math.floor(rem / this.nx)
        const cx = rem - cy * this.nx
        raw.push({ x: this.gx(cx), y: this.gy(cy), layer: li === 0 ? "top" : "bottom" })
        cur = parent[cur]!
      }
      raw.reverse()

      // Simplify collinear points on same layer & build PathPt[]
      const pts: (PathPt | string)[] = [fromRefPin]
      const first = raw[0]!
      const startInfo = startMap.get((first.layer === "top" ? 0 : 1) * N + this.iy(first.y) * this.nx + this.ix(first.x))
      const goalInfo = goalMap.get(found)
      let prevLayer: "top" | "bottom" = first.layer
      let prevPt: Pt = { x: a.x, y: a.y }

      if (startInfo?.viaOnPad) {
        // POFV pad-via directly on start SMD pad (exact routeBottom pattern!)
        pts.push({ x: a.x, y: a.y, via: true, toLayer: "bottom" }, { x: a.x, y: a.y })
        if (!this.vias.some((v) => v.net === net && Math.hypot(v.x - a.x, v.y - a.y) < 0.02)) {
          this.vias.push({ x: a.x, y: a.y, r: this.cfg.viaPadR, net })
        }
        pts.push({ x: first.x, y: first.y })
        this.segs.push({ x0: a.x, y0: a.y, x1: first.x, y1: first.y, hw, layer: "bottom", net })
        prevPt = { x: first.x, y: first.y }
      } else {
        pts.push({ x: first.x, y: first.y })
        this.segs.push({ x0: a.x, y0: a.y, x1: first.x, y1: first.y, hw, layer: first.layer, net })
        prevPt = { x: first.x, y: first.y }
      }

      for (let k = 1; k < raw.length; k++) {
        const curNode = raw[k]!
        if (curNode.layer !== prevLayer) {
          // Layer transition at prevPt
          pts.push({ x: prevPt.x, y: prevPt.y, via: true, toLayer: curNode.layer }, { x: prevPt.x, y: prevPt.y })
          this.vias.push({ x: prevPt.x, y: prevPt.y, r: this.cfg.viaPadR, net })
          prevLayer = curNode.layer
          continue
        }
        // Skip collinear intermediate points
        const nextNode = k + 1 < raw.length ? raw[k + 1]! : null
        const sameNextLayer = nextNode != null && nextNode.layer === curNode.layer
        const collinearX = sameNextLayer && Math.abs(prevPt.x - curNode.x) < 1e-6 && Math.abs(curNode.x - nextNode!.x) < 1e-6
        const collinearY = sameNextLayer && Math.abs(prevPt.y - curNode.y) < 1e-6 && Math.abs(curNode.y - nextNode!.y) < 1e-6
        if (collinearX || collinearY) continue

        pts.push({ x: curNode.x, y: curNode.y })
        this.segs.push({ x0: prevPt.x, y0: prevPt.y, x1: curNode.x, y1: curNode.y, hw, layer: prevLayer, net })
        prevPt = { x: curNode.x, y: curNode.y }
      }

      // Close into goal pad b (POFV pad-via climb back to top if terminating on bottom SMD pad!)
      this.segs.push({ x0: prevPt.x, y0: prevPt.y, x1: b.x, y1: b.y, hw, layer: prevLayer, net })
      if (goalInfo?.viaOnPad) {
        pts.push({ x: b.x, y: b.y }, { x: b.x, y: b.y, via: true, toLayer: "top" }, { x: b.x, y: b.y })
        if (!this.vias.some((v) => v.net === net && Math.hypot(v.x - b.x, v.y - b.y) < 0.02)) {
          this.vias.push({ x: b.x, y: b.y, r: this.cfg.viaPadR, net })
        }
      }
      pts.push(toRefPin)
      return pts
    } finally {
      this.cfg.clearance = origClr
    }
  }

  /**
   * Route all edges with automatic priority-promotion retry (up to maxPasses).
   * If any edges fail due to earlier traces blocking a corridor, failed edges
   * are promoted to the front on the next pass until 100% succeed.
   */
  routeAll(
    edges: { from: string; to: string; net: string; width: number; preferBottom?: boolean; topOnly?: boolean }[],
    maxPasses = 8,
  ): { key: string; from: string; to: string; thickness: string; path: (PathPt | string)[] }[] {
    const items = edges.map((e, idx) => ({
      ...e,
      origIdx: idx,
      pinned: e.width >= 0.55,
      failScore: 0,
    }))
    const initSegs = [...this.segs]
    const initVias = [...this.vias]
    let lastErrs: string[] = []

    for (let pass = 0; pass < maxPasses; pass++) {
      this.segs.splice(0, this.segs.length, ...initSegs)
      this.vias.splice(0, this.vias.length, ...initVias)
      const order = [...items].sort((a, b) => {
        if (a.pinned !== b.pinned) return a.pinned ? -1 : 1
        if (a.failScore !== b.failScore) return b.failScore - a.failScore
        return a.origIdx - b.origIdx
      })
      const out: { key: string; from: string; to: string; thickness: string; path: (PathPt | string)[] }[] = []
      let failCount = 0
      lastErrs = []

      for (const e of order) {
        try {
          const path = this.routeNet(e.from, e.to, e.net, e.width, {
            preferBottom: e.preferBottom,
            topOnly: e.topOnly,
          })
          out.push({ key: `tr-${e.origIdx}-${e.net}`, from: e.from, to: e.to, thickness: `${e.width}mm`, path })
        } catch (err: any) {
          failCount++
          e.failScore += 2 + ((pass + e.origIdx) % 3)
          lastErrs.push(err?.message ?? String(err))
        }
      }
      if (!failCount) return out
    }
    throw new Error(`Route failures after ${maxPasses} passes (${lastErrs.length}):\n` + lastErrs.join("\n"))
  }
}
