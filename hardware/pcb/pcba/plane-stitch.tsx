/**
 * plane-stitch — the via that joins an SMD pad to its plane on another layer.
 *
 * An SMD pad is copper on one layer. When its net is poured on a different layer it reaches the
 * plane through a via in the pad, the SMD analogue of a through-hole barrel. `stitchPlanes` reads
 * the board's own declarations — each `<copperpour>` (net → layer) and each plane tie
 * `<trace from=".U9 > .VIN" to="net.V5" />` — and adds one `<via connectsTo="net.V5">` at the
 * centre of every such pad. The via takes the board's via size and spans top to bottom, so the
 * plane of its net floods onto it and every other plane clears it. A pad already on its plane's
 * layer, and a plated hole (whose barrel crosses every plane), gets none. See plane-stitching.md.
 */
import { cloneElement } from "react"
import { placedPads, placement } from "./routing"

// The board's children, opened through arrays and fragments but not through components.
const flatten = (n: any, out: any[] = []): any[] => {
  if (Array.isArray(n)) for (const c of n) flatten(c, out)
  else if (n && typeof n === "object" && n.props) {
    if (typeof n.type === "symbol") flatten(n.props.children, out)
    else out.push(n)
  }
  return out
}

// ".U9 > .VIN" or "U9.VIN" → ["U9", "VIN"]
const padSelector = (s: string): [string, string] | null =>
  /^\.([\w-]+)\s*>\s*\.([\w-]+)$/.exec(s)?.slice(1, 3) as [string, string] ?? /^([\w-]+)\.([\w-]+)$/.exec(s)?.slice(1, 3) as [string, string] ?? null

export const stitchPlanes = (board: any) => {
  const children = flatten(board.props.children)
  const planeLayer = new Map<string, string>()
  for (const c of children) if (c.type === "copperpour") planeLayer.set(String(c.props.connectsTo).replace(/^net\./, ""), c.props.layer)
  const parts = new Map<string, any>()
  for (const c of children) if (c.props.name && c.type !== "trace" && c.type !== "copperpour") parts.set(c.props.name, c)

  const vias: any[] = []
  for (const c of children) {
    if (c.type !== "trace") continue
    const ends = [c.props.from, c.props.to]
    const net = ends.find((e) => typeof e === "string" && e.startsWith("net."))?.slice(4)
    const pad = ends.find((e) => typeof e === "string" && !e.startsWith("net."))
    if (!net || !pad || !planeLayer.has(net)) continue
    const [name, port] = padSelector(pad) ?? (() => { throw new Error(`stitchPlanes: cannot read pad selector ${pad}`) })()
    const part = parts.get(name) ?? (() => { throw new Error(`stitchPlanes: ${pad} names no part on the board`) })()
    const at = placement(part)
    const pads = placedPads(part).filter((p) => p.names.includes(port))
    if (!pads.length) throw new Error(`stitchPlanes: ${name} has no pad ${port}`)
    for (const p of pads) {
      if (p.kind !== "smtpad" || p.layer === planeLayer.get(net)) continue
      const x = at.x + p.off[0], y = at.y + p.off[1]
      vias.push(<via key={`stitch-${name}-${port}-${vias.length}`} pcbX={x} pcbY={y} fromLayer="top" toLayer="bottom" connectsTo={`net.${net}`} />)
    }
  }
  return cloneElement(board, {}, board.props.children, vias)
}
