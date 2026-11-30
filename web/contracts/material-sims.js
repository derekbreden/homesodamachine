// Multi-part physics simulation registry for the material workspace's Sim view.
// One simulation event binds to every relevant material ID with a part-specific default focus.

export const SIMULATIONS = [
  {
    id: "vk-hammer",
    title: "Refill water hammer (V-K)",
    shortTitle: "Refill water hammer",
    kind: "cutaway",
    summary: "Coupled 1D water-hammer wave (MOC) and 3-DOF bracket kick when V-K closes downstream of the ASSE 1022 check valve.",
    parts: [
      { id: "HSM-0042", role: "Fill shutoff solenoid (V-K)", camera: "valve", scenario: "refill_stop" },
      { id: "HSM-0173", role: "Dual check trapping upstream surge", camera: "asse", scenario: "pour_interrupt" },
      { id: "HSM-0043", role: "Water-split tee inside trapped pocket", camera: "split", scenario: "pour_interrupt" },
      { id: "HSM-0081", role: "Rear deck mounting V-K & ASSE 1022", camera: "overview", scenario: "refill_stop" },
    ],
  },
  {
    id: "faucet-hammer",
    title: "Faucet snap & umbilical whip",
    shortTitle: "Faucet snap & whip",
    kind: "cutaway",
    summary: "Westbrass Touch-Flo poppet closure, carbonator CO2 accumulator reflection, gooseneck suction fizz, and under-counter loop whip.",
    parts: [
      { id: "HSM-0089", role: "Touch-Flo spring-poppet valve", camera: "valve", scenario: "normal_release" },
      { id: "HSM-0090", role: "TPU 85A thimble isolated above seat", camera: "valve", scenario: "snap_release" },
      { id: "HSM-0098", role: "Floating umbilical organizer puck", camera: "loop", scenario: "normal_release" },
      { id: "HSM-0110", role: "Braided under-counter umbilical loop", camera: "loop", scenario: "snap_release" },
      { id: "HSM-0094", role: "Sculpted faucet shell on countertop", camera: "hero", scenario: "normal_release" },
      { id: "HSM-0113", role: "Industrial faucet shell on countertop", camera: "hero", scenario: "normal_release" },
      { id: "HSM-0002", role: "Complete sculpted faucet assembly", camera: "hero", scenario: "normal_release" },
      { id: "HSM-0007", role: "Complete industrial faucet assembly", camera: "hero", scenario: "normal_release" },
    ],
  },
  {
    id: "drop-carry",
    title: "4–6 in drop & one-hand carry loads",
    shortTitle: "Drop & carry loads",
    kind: "mesh",
    summary: "Live CAD mesh deflection and PET-GF15 stress margin on the compressor posts, lifting ceiling, and Y-seam M5 pins.",
    parts: [
      { id: "HSM-0078", role: "Compressor posts under lateral drop shock", camera: "posts", scenario: "side_drop" },
      { id: "HSM-0038", role: "4.5 kg compressor mass on grommet posts", camera: "posts", scenario: "side_drop" },
      { id: "HSM-0080", role: "Lower handhold ceiling & Y-seam pins", camera: "seam", scenario: "one_hand_lift" },
      { id: "HSM-0079", role: "Front-top Y-seam cantilever under lift", camera: "seam", scenario: "one_hand_lift" },
      { id: "HSM-0081", role: "Rear-top shell during flat drop", camera: "overview", scenario: "flat_drop" },
    ],
  },
  {
    id: "refill-chill",
    title: "4-glass pour, jet refill & chill",
    shortTitle: "Pour, refill & chill",
    kind: "cutaway",
    summary: "338 mL water-inlet jet compressing headspace toward pump cutout, air buildup fading carbonation, and Glass 1–4 temperature.",
    parts: [
      { id: "HSM-0004", role: "Vertical 316L carbonator vessel", camera: "vessel", scenario: "morning_four" },
      { id: "HSM-0011", role: "1/16 in drilled water-inlet jet cap", camera: "jet", scenario: "morning_four" },
      { id: "HSM-0338", role: "Water-inlet jet street elbow", camera: "jet", scenario: "morning_four" },
      { id: "HSM-0178", role: "G Ganen pump driving refill head", camera: "system", scenario: "air_aged" },
      { id: "HSM-0018", role: "Foamed cold core insulating vessel", camera: "vessel", scenario: "morning_four" },
    ],
  },
  {
    id: "lid-watershed",
    title: "Above-core lid watershed & flood routing",
    shortTitle: "Lid watershed flow",
    kind: "mesh",
    summary: "2D shallow-water flow rasterized directly on the published cold-core lid mesh: chamfered troughs, PCB cofferdam berm, front scupper choke, and cabinet tilt.",
    parts: [
      { id: "HSM-0020", role: "Chamfered watershed deck, PCB berm & front scupper", camera: "deck", scenario: "slow_weep" },
      { id: "HSM-0081", role: "Side-lane eave clearance during lid overflow", camera: "west_eave", scenario: "fitting_burst" },
    ],
  },
  {
    id: "condensation",
    title: "Under-sink condensation & dew point",
    shortTitle: "Condensation & dew point",
    kind: "mesh",
    summary: "Live CAD surface temperature vs. cabinet dew point across the cold core, watershed equipment lid, and DIGITEN flow meter.",
    parts: [
      { id: "HSM-0018", role: "Foil-wrapped PET-GF cold-core shell", camera: "core", scenario: "summer_humid" },
      { id: "HSM-0020", role: "Watershed lid, PCB cofferdam & scupper", camera: "deck", scenario: "summer_humid" },
      { id: "HSM-0060", role: "Uninsulated cold soda flow meter", camera: "meter", scenario: "post_pour" },
      { id: "HSM-0081", role: "Rear deck around SODA bulkhead", camera: "deck", scenario: "post_pour" },
    ],
  },
  {
    id: "snap-strain",
    title: "Snap-fit assembly strain",
    shortTitle: "Snap-fit strain",
    kind: "mesh",
    summary: "Live CAD wing/skirt bend strain during press-in, contrasting in-layer PET-GF15 flex against oblique cross-layer fracture limits.",
    parts: [
      { id: "HSM-0455", role: "2.0 mm curved PET-GF pump snap cap", camera: "pump_cap", scenario: "pump_cap" },
      { id: "HSM-0020", role: "Cold-core lid 45° snap receivers", camera: "pump_cap", scenario: "pump_cap" },
      { id: "HSM-0096", role: "Bowed-side faucet display cover", camera: "display_cover", scenario: "display_cover" },
    ],
  },
  {
    id: "floor-drainage",
    title: "Scupper fall, floor basin & leak-stick trip",
    shortTitle: "Floor basin & leak trip",
    kind: "mesh",
    summary: "246 mm scupper drop onto the 45° TPU aft wiper, 2D shallow-water flow on the published floor-liner mesh, post-collar margin, and HSM-0589 capacitive trip.",
    parts: [
      { id: "HSM-0590", role: "TPU 90A basin slopes, 45° aft wiper & post collars", camera: "basin", scenario: "scupper_drip" },
      { id: "HSM-0589", role: "Sealed capacitive comb immersion & 0.55 alarm trip", camera: "sump", scenario: "scupper_drip" },
      { id: "HSM-0078", role: "Front-bay liner pocket & compressor post-bore margin", camera: "basin", scenario: "under_comp_tilt" },
    ],
  },
];

const byId = new Map(SIMULATIONS.map((sim) => [sim.id, sim]));
const byMaterial = new Map();
for (const sim of SIMULATIONS) {
  for (const binding of sim.parts) {
    if (!byMaterial.has(binding.id)) byMaterial.set(binding.id, []);
    byMaterial.get(binding.id).push({ sim, binding });
  }
}

export function simById(id) {
  return byId.get(id) || null;
}

export function simsForMaterial(materialId) {
  return byMaterial.get(materialId) || [];
}

export function hasMaterialSim(materialId) {
  return byMaterial.has(materialId);
}
