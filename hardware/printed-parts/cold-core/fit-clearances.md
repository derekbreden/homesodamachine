# Cold-core printed fits

The [native fit catalog](/tools/hsm/catalog/src/lib.rs) supplies 0.15 mm per mating face for static assembly and
0.25 mm for a sliding face. Each supported mating face gets an additional 0.25 mm allowance for the
retained bridge strands, allocated once on that face or its mate. Two supported
faces contribute 0.50 mm to their shared gap. Cylindrical fits
add two radial allowances to the diameter. Printed bearing and seating faces
receive the same applicable allowances; a datum does not waive them.

| Part and print orientation | Fit and supported-face allowance |
|---|---|
| Foam shell, flat floor down (+Z) | Each reservoir rests directly on five stands. Their 4 mm lips have 0.25 mm nominal lateral clearance. The taller carbonator stand retains its tube slots. Bottom insert bores and screw-tail passages narrow at their blind ends. Reservoir B's flush-front potting boss projects 1.8 mm inward over a 45° corbel, clearing `reed-stick-b`'s `J1` header (`|X| = 136.40 mm`) by 0.62 mm during vertical drop-in. |
| Enclosure floor under the shell | Both bottom quadrants provide 8.05 mm of floor across the footprint and 0.35 mm nominal sliding clearance. Ten printed Ø9 × 5.15 mm head recesses leave 2.90 mm of bearing stock. |
| Removable pour rails, upper face on the bed | Each rail sits on four existing shell wall bosses. Its tapered feet bear on the cap rims directly above the supports. |
| Top equipment lid, flat underside down (+Z) | The uniform plate is 7.4 mm thick and seats 0.15 mm above the shell rim. Its four PCB insert posts are integral. Tube openings cross the plate. The B-fill window seats around the holder's flush rectangular top. Tie tunnels gain 0.25 mm at their opposing floors, preserving the roof and seated body datum. Sideways tube seats gain 0.25 mm at the crown and the post grows equally above it, retaining 3 mm of stock. Upward-open tube and valve seats need no support allowance. |
| Reservoir body, flat floor down (+Z) | The rod boss, walls, and exterior reed-stick C-rails rise from the floor. The bottom stop shelf prints over a 45° corbel with zero supports; the C-rail slot holds the `20.0 × 187.0 × 0.8 mm` `HSM-0588` reed-stick PCBA at 0.15 mm uniform slip clearance while leaving a 19.00 mm open front window (0.75 mm per side past `J1`). |
| Reservoir cap, exterior face down (−Z) | Supported screw-head counterbore floors gain 0.25 mm depth. Rod register, fill, draw and air bores open along the build axis. |
| B-fill R14 holder, flat D back down (+Z) | The Ø6.8 teardrop channel and 0.5 mm entry lead-ins retain the accepted holder geometry. Its channel roof prints without trapped tunnel supports; there is no straight outlet leg. |
| PRV shroud, closed cap down (−Z) | Static elbow seat has 0.15 mm radial clearance. The radial vent gains 0.25 mm only toward print-up; the axial cavity opens upward. |
| Reed bridge, convex face down | Tube seat and glass pockets use 0.15 mm static clearance. The glass pockets pass through. The lead-groove floor and closed-top dovetailed potting well bridge above the bed without support; the outer plateau rises 0.25 mm to preserve wire room beneath retained strands while keeping the groove floor, 0.8 mm backing, and tube seat fixed. |

Heat-set insert bores retain the insert manufacturer's geometry. TPU interference
fits, gasket squeeze and the purchased washer dimensions retain their separate
mechanical definitions. The 0.5 mm space protecting reed glass from copper is
an isolation space, not a sliding fit. Foam-pour bands, tube routing rooms,
fastener tool access and structural backing are not mating tolerances.

The carbonator stand and reservoir legs rise from the shell floor. The open spaces between the legs admit foam beneath each reservoir. Straight fluid and air tubes are
positioned before the body pour; foam locates their dry spans beneath the lid.
The coil mandrel is forming tooling. The current
[one-piece ASA Aero float](magnetic-float/all-aero/README.md) closes its annular
magnet pocket during the same print; its pocket clearances and insertion pause
require their own native slice review. The
[separate PETG-shell bench reference](magnetic-float/petg-bench-reference.md)
defines the press fits of its retained Aero core and insert.

Copper feed-throughs are Ø7.5 mm through the continuous shell wall, with 0.575 mm radial clearance to nominal 6.35 mm ACR copper.
