# SMD pads on a plane net are stitched to the plane

A through-hole pin's plated barrel pierces every layer, so on a plane net (GND / 3V3 / 5V /
V12) it commons to the pour at its barrel for free — the board's through-hole connector power scheme. An SMD
pad is copper on one layer. A pad whose net is poured on a *different* layer is not connected
by the pour; it needs a via down to the plane's layer — the SMD analogue of the THT barrel.

## The board declares the stitches

[`plane-stitch.tsx`](plane-stitch.tsx) wraps the board: `stitchPlanes` reads each `<copperpour>`
(net → layer) and each plane tie (`<trace from=".U9 > .VIN" to="net.V5" />`), and adds one
`<via fromLayer="top" toLayer="bottom" connectsTo="net.V5">` at the centre of every such SMD pad.
`pcba.tsx` declares the ties, not the vias. A pad already on its plane's layer (e.g. a top pad on
the top V12 island) connects directly and gets none, and so does a plated hole.

The via is drilled through, never blind — JLCPCB drills through-holes only. tscircuit records it on
all four layers, so the pour of its own net floods onto it and every other plane clears it: a top
3V3 pad gets a top↔bottom via that floods onto the inner1 3V3 plane and is antipadded on 5V and GND.

## Each pad reaches the net through its own port

The stitch helper and the floating-pad check both read a pad's net from the pad's own port. A
part with several pads on one rail has one port per pad even when they share a label, and a
selector such as `.U1 > .GND` lands only the first. The others stay off the net: no stitch,
and nothing for the check to hold. `pcba.tsx` ties each of the WROOM's twelve ground pads to
`net.GND` by pin number for that reason, and likewise the DS3231's eight N.C. pins, which its
datasheet requires grounded.

## A stitch via must carry the net

A *bare* via — one with no net — does **not** connect. The copper-pour solver only floods onto
copper of the pour's own net; a netless via is foreign copper, so it gets a clearance ring and
the pad stays floating. A bare via-in-pad looks like a stitch in the layout but is an open
circuit. `connectsTo` is what puts the via on its net.

## Hand-path vias are drilled through too

A `routeInner` via enters on its pad and leaves on an inner layer, and tscircuit records it by
that copper transition (`top`→`inner1`), so its pour solver leaves the planes below the transition
uncleared over the drill. `throughVias` ([`pour-clearance.ts`](pour-clearance.ts)) restates every
such barrel as the full stack and cuts the solver's own via clearance into every other-net plane
it crosses, before the gerbers are written.

## The floating-pad check holds every stitch

The board's autorouter is off and tscircuit's routing checks with it, so a broken stitch shows up
in no tscircuit error. [`clearance.ts`](clearance.ts) holds every poured-net SMD pad not on its
plane's layer to a same-net via inside it (a floating pad fails gate 3), and its pour check
flags any via that a plane of another net covers. To verify a pour by
hand: for each pour's `brep_shape`, point-in-polygon the via center against `outer_ring` minus
`inner_rings` (test coverage, not ring centroids — a via's antipad can merge with a neighbour's).

## Fabrication

The stitch is via-in-pad (`isViaInPadAllowed` on the board) — the one geometry an automatic pass
can place on any pad without a clearance search. Order the PCBA with **epoxy-filled + capped
vias** (JLCPCB POFV) so reflow solder doesn't wick down the barrel and starve the joint.
