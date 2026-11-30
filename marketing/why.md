---
eyebrow: Why
title: Why an under-counter soda machine.
lede: Cold, strongly carbonated, brand-name soda from a kitchen faucet — what the appliance does, and a few other shapes it could have taken.
---

## The gap {#the-gap}

![Dedicated soda faucet above the counter with the refrigerated appliance and 5 lb CO₂ cylinder inside the cabinet.](/landing/kitchen-scene.webp)

Walk to the kitchen sink, turn a handle, and pour a glass of Diet Mountain Dew colder and sharper than a can — without hauling 12-packs home from the store.

The soda formulation itself is already available. Pepsi sells its own recipes — Diet Mountain Dew, Diet Pepsi, Pepsi Zero Sugar — directly to home consumers as 440 mL concentrates, with no business license required.

What is missing is the machine. Cold water holds carbonation and warm water does not. Turn the handle, pour chilled, fully carbonated soda straight into a glass, and stop carrying cans.

{{fig:co2-solubility}}

## What this shape gives you {#what-this-shape-gives-you}

### Only a faucet on the counter
![Dedicated soda faucet with flavor touch display and pour lever above the counter.](/landing/faucet-detail.webp)

The compressor, carbonator, pumps, valves, and flavor reservoirs live inside the sink cabinet. Above the counter sits one dedicated faucet beside the sink; below it sits a narrow box built for service life rather than countertop styling.

### Plumbed water and a 5 lb CO₂ tank
![Narrow black appliance and 5 lb aluminum CO₂ cylinder standing inside a kitchen sink cabinet.](/landing/cabinet-detail.webp)

Tying into the cold-water supply removes water refilling from daily life. A standard 5 lb CO₂ cylinder stands beside the machine and runs for months on a ~$25 local refill.

### Real refrigeration, always ready
![CAD render of the 316L stainless carbonator wrapped in its copper evaporator coil between the two contoured flavor reservoirs.](/why/cold-core.webp)

A sealed hydrocarbon compressor loop holds a stainless carbonator near freezing inside a foamed cold core, with both flavor reservoirs pre-chilled beside it. A 12 oz glass pours cold and sharply carbonated in seconds — first glass of the morning or fourth in a row.

### One shop, built in the open
![X-ray CAD render of the packed 221 × 472 × 361 mm appliance showing compressor, condenser, cold core, pumps, valve manifold, funnel, and display inside one enclosure.](/why/machine-interior.webp)

Each unit is built to order in small batches and documented publicly, from the [3D parts catalog](/parts) to the [full parts and labor breakdown](/cost). It uses standard 5 lb CO₂ cylinders and retail 440 mL concentrate bottles.

## Alternatives we considered — and didn't choose {#alternatives}

A few of the other ways to put carbonated soda in a home kitchen, what each one asks of the owner or the maker, and why this appliance takes a different form.

{{fig:alternatives-matrix}}

### Unchilled countertop makers (SodaStream Fountain, Ninja Thirsti)
> $150–$200 retail · No active chilling · ~260 tank fills/yr · $200–$500/yr CO₂

Countertop single-serve dispensers ($150–$200) pour flavored sparkling drinks straight into a glass with no installation, and SodaStream's Fountain accepts the same 440 mL Pepsi concentrates. Neither chills the water. Cold, fizzy drinks require rotating spare tanks through the refrigerator or packing the reservoir with ice, refilling a 48 oz tank every day or two, washing it regularly, and swapping 60L CO₂ canisters every few weeks.

<details>
<summary>Dig deeper: daily water, temperature, and CO₂ numbers</summary>

{{fig:countertop-chores}}

- **Water temperature sets carbonation:** CO₂ solubility roughly doubles near freezing compared to room temperature. Unchilled tap water pours flat, which is why these units carry cold-water indicator stickers or sell $20 spare tanks to keep in the refrigerator.
- **Frequent tank refills:** Three to six 12 oz glasses a day empties a 48 oz reservoir every 1 to 1.5 days, and open countertop tanks need regular scrubbing to stay clear of biofilm.
- **60L canister cadence and cost:** At full soda carbonation (3.5–4.0 volumes), a 410 g 60L canister yields roughly 50–80 real 12 oz glasses — a $15–$30 exchange every two to four weeks ($200–$500/year), versus ~$50–$75/year on a 5 lb cylinder.
- **Vented shot carbonation:** Pressurizing and venting small 6–8 oz doses inline expends headspace CO₂ on every pour and foams more readily than drawing from a steady, chilled pressurized vessel.

</details>

### A $500 chilled countertop machine (micro-compressor or instant Peltier)
> $450–$600 target · 90 s pour (Peltier) / ~12 s (mini-comp) · $500K–$1.5M tooling · PepsiCo shelf risk

Putting active cooling inside a countertop box promises cold soda at $450–$600 with no hole in the counter. Two architectures exist: instant Peltier chilling boosted by a battery, or a miniature 24 V rotary compressor holding a cold reserve. Instant Peltier + battery runs into steep heat-rejection limits and still takes 90 seconds per 12 oz glass. A miniature compressor handles the thermodynamics cleanly, yet hitting $500 requires $500K–$1.5M in tooling, certifications, and retail scale directly inside PepsiCo's category — while still leaving the owner with daily tank refills, 60L canister swaps, counter footprint, and counter-level noise.

<details>
<summary>Dig deeper: the Peltier physics and the $500 factory math</summary>

{{fig:peltier-thermal-cliff}}

- **Instant 90-second Peltier + battery physics:** Cooling 12 oz (355 mL) from 22 °C to 1.5 °C removes 30.5 kJ (8.5 Wh) from the water alone, plus ~4–6 kJ to chill room-temperature cold-side hardware (~380–400 W of active cooling over an 80-second pour after a 10-second pre-chill; ~475 W in a 27 °C summer kitchen). Even with custom Direct-Bonded-Copper spatially staged bismuth telluride (`ZT_eff ≈ 0.95`), pure forced-air cooling hits a thermal cliff unless the machine blasts ~100+ CFM (~1 kW of hot exhaust) across an oversized vapor-chamber fin stack — and a second consecutive glass still overheats.
- **Hot-side storage vs. cold-side ice:** A large manufacturer could pin the Peltier hot side near ~35–41 °C with ~0.5–0.9 kg of phase-change wax and draw 550–650 W from a 60–90 Wh tabless LiFePO₄ pack (trickle-charged at 60–100 W from any kitchen circuit). Once phase-change thermal storage sits inside the machine, moving 500 g of ice to the **cold** side inside a vacuum-insulated vessel (~2–4 W standby, ~$4/year) removes the battery, shortens a 12 oz pour from 90 seconds to 10–15 seconds, and serves five drinks back-to-back. Standing at the counter for 90 seconds on every pour or top-off saves ~$4/year of standby power.

{{fig:retail-waterfall}}

- **Miniature 24 V compressor economics:** Espresso-cup-sized 24 V BLDC rotary compressors (66–78 mm tall × 55 mm diameter, under 0.9 kg, 240–400 W cooling at COP 2.0–2.5) draw ~100–150 W on any shared kitchen circuit and recover a drink in ~3 minutes. In a small shop, dropping the faucet and plumbing removes ~$250–$300 of parts while adding a tank, drip tray, cosmetic front housing, and 60L mount, and small-batch micro-compressors cost $300–$800 vs. $60 for a harvested ice-maker donor. Hitting $450–$600 retail requires **$500K–$1.5M** in injection molds, tooling, and factory MOQs, **$75K–$150K** in UL 60335-2-24 / FCC / NSF certifications, and landed COGS under $120–$160 at 10,000+ units/year.
- **Channel and consumables reality:** PepsiCo owns SodaStream, the 440 mL concentrates, the 60L cylinder exchange, and 80,000 retail shelves. A third-party $499 countertop unit earns thin hardware margin while sending repeat syrup and CO₂ revenue to PepsiCo, and faces direct shelf competition if PepsiCo adds a $40 compressor to SodaStream Fountain. Retail appliance brands structurally skip plumbed under-sink kitchen fixtures (PepsiCo discontinued SodaStream Professional in 2024–2025).

</details>

### A commercial restaurant or home bar-gun kit
> $3,400+ kit · 5:1 BiB syrup restricted · Remote chiller + bar gun · Manual flush

Commercial-style residential soda kits — remote chiller, carbonator, and a handheld bar gun — exist today starting around $3,400 before installation, and pour authentic cold fountain soda. Everything around the pour is built for a bar rather than a kitchen: commercial 5:1 bag-in-box (BiB) syrup is restricted by Pepsi and Coke to business accounts, the hardware expects remote chiller space and a coiled black gun beside the sink, and line sanitation is manual.

<details>
<summary>Dig deeper: bag-in-box access, footprint, and home upkeep</summary>

{{fig:bar-gun-vs-home}}

- **Bag-in-box syrup access:** Commercial post-mix valves meter 5:1 BiB syrup. Pepsi polices its bottler channel tightly, leaving home users to hunt gray-market boxes, switch to off-brand syrups, or store 2.5–5 gallon cartons that sit open for months. Retail 440 mL concentrates are official Pepsi formulations sold over the counter to any homeowner.
- **Kitchen envelope and look:** Bar-gun kits assume a basement chiller or utility closet, separate syrup racks, and a restaurant soda gun hanging in a holster. Fitting refrigeration, carbonation, and two chilled flavor reservoirs into one narrow box beside an under-sink disposal — with only a dedicated kitchen faucet above the slab — fits a residential kitchen directly.
- **Automated home cleaning:** Commercial setups assume staff who disconnect bag-in-box fittings and flush lines by hand. Here, concentrate pours into a removable top silicone funnel and the appliance runs its own clean-in-place cycle.

</details>

### A companion add-on (chiller for SodaStream, or flavor box for another tap)
> 2 separate boxes · Split vendor support · Split safety path · $20 fridge-tank rival

Another shape is half a machine: a self-chilling replacement water tank for a SodaStream Fountain, or a standalone flavor-dosing box wired downstream of an existing under-sink sparkling tap such as a Brio or Lillium. Both leave half the path to the glass — the pressure vessel, refrigeration loop, backflow protection, hardware revisions, and year-seven service — in another vendor's hands, and ask two separate boxes plus interconnecting tubing to fit inside an occupied sink cabinet.

<details>
<summary>Dig deeper: single-appliance integration and cabinet fit</summary>

{{fig:cabinet-envelope}}

- **Safety and long-term support:** Off-the-shelf under-sink chillers change revisions, go out of production, or ship without a vented ASSE 1022 backflow preventer. Owning the full appliance puts the pressure vessel, refrigeration loop, backflow vent, and warranty under one design.
- **One narrow cabinet footprint:** Integrating the carbonator, compressor, cold core, reservoirs, pumps, valves, and electronics into a single tall enclosure fits beside a garbage disposal where two separate boxes and jumper hoses run out of room.
- **Competing against a $20 spare tank:** On the SodaStream Fountain side, a powered chilling base competes directly with keeping a $19.99 spare water tank in the refrigerator.

</details>

## See the machine {#see-the-machine}

Every part, print plate, dollar, and workshop change behind this appliance is published in the open.
