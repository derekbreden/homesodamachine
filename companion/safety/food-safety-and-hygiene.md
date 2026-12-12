# Home Soda Machine Companion — Food Safety, Concentrate Chemistry & Hygiene

**Applies To:** [`companion/ARCHITECTURE.md`](../ARCHITECTURE.md) (§0, §2.1, §3), [`companion/DESIGN_DECISIONS.md`](../DESIGN_DECISIONS.md) (`DD-02`, `DD-05`, `DD-06`), [`companion/hardware/bom.md`](../hardware/bom.md) (§1, §6), [`bottle_lifecycle.cpp`](../firmware/lib/companion_policy/bottle_lifecycle.cpp), and [`wetted-surface-test.md`](../../hardware/printed-parts/cold-core/reservoir/wetted-surface-test.md)  
**Design Ethos ([`business/regulatory.md`](../../business/regulatory.md)):** Judge every wetted polymer, elastomer, and storage condition by actual food chemistry and real kitchen misuse — never by resin-pellet claims or silent omissions.

---

## 1. Concentrate Chemistry & Degradation Matrix (US 440 mL SodaStream / PepsiCo SKUs)

Standard dilution is `1:19.0` water-to-concentrate (`1:20` finished beverage, `18.0 mL` per `12 fl oz` serving, `24.4` servings per `440 mL` bottle). Values below distinguish **verified label/literature data** from **estimated concentrate pH/viscosity** pending Unit-1 bench meter verification.

| Concentrate Family (`440 mL` Retail) | pH *(Finished Lit. / Est. Conc.)* | Water Activity ($a_w$) | Sweetener System | Acidulants & Preservative / Stabilizers | Density & Est. Viscosity (`20 °C`) | Label / FAQ Storage After Opening | Primary Chemical, Physical & Spoilage Risks |
|---|---|---|---|---|---|---|---|
| **Diet Mountain Dew** (`UPC 00810055455126`) | **`~3.18`** (`3.1–3.2`) / *`~2.5–3.1` est.* | **`~0.96–0.99`** *(zero sugar)* | **Sucralose, Ace-K** *(NO aspartame)* | Citric acid, K/Na citrate; **Sodium Benzoate**; **Concentrated Orange Juice**; **Gum Arabic**; **Calcium Disodium EDTA**; Yellow 5 (`51 mg` caffeine/12 oz) | `1.01–1.03 g/mL` / *`~2–10 cP` est.* (gum arabic) | **Back label explicitly prints `"Refrigerate after opening"`** | 1. **Trace benzene risk:** Benzoate + OJ ascorbic acid + Fe/Cu + heat/UV (EDTA chelates Fe/Cu; metal-free path & UV-blackout protect EDTA margin).<br>2. **Citrus terpene (limonene) oxidation** & silicone swell.<br>3. **Elevated biofilm/mold nutrient risk** (OJ organics + gum-arabic film rings). |
| **Pepsi Zero Sugar** (`UPC 00811572027636`) | **`~2.4–3.1`** / *`~2.0–2.8` est.* | **`~0.96–0.99`** *(zero sugar)* | **Aspartame**, Ace-K, Sucralose *(PKU warning)* | Phosphoric & citric acid (`130 mg` P/12 oz), Na/K citrate; **Sodium Benzoate**; Caramel color (sulfites; `38 mg` caffeine) | `1.01–1.03 g/mL` / `~1.0–2.5 cP` | SodaStream FAQ: cool, dry room temp | **First-order aspartame acid hydrolysis** into non-sweet DKP / $\alpha$-L-aspartyl-L-phenylalanine + trace methanol; taste shifts toward Ace-K/sucralose bitterness when stored warm. |
| **Diet Pepsi** (`UPC 00811572027667`) | **`~3.02`** (`2.4–3.1`) / *`~2.2–2.9` est.* | **`~0.96–0.99`** *(zero sugar)* | **Sucralose, Ace-K** *(NO aspartame — differs from canned US Diet Pepsi)* | Phosphoric & citric acid (`50 mg` P/12 oz), Na citrate; **Sodium Benzoate**; Caramel color (sulfites; `36 mg` caffeine) | `1.01–1.03 g/mL` / `~1.0–2.5 cP` | SodaStream FAQ: cool, dry room temp | Sweeteners retain **`>99%` potency for `>1 yr` at `25 °C`**; sole risk is benzoate-resistant yeast or mold if exposed to unfiltered airborne spores. |
| **Full-Sugar Pepsi / Mtn Dew** *(440 mL retail & 1:6 BIB)* | `~2.5–3.2` / *`~2.2–3.1` est.* | **`~0.85–0.92`** *(osmotic barrier, `55–65 °Bx`)* | Sucrose / HFCS + minor high-intensity blend | Phosphoric/citric acid; **Sodium Benzoate** | `1.20–1.28 g/mL` / `~15–100+ cP` | Room temp (FAQ) | **Higher pumping viscosity** & **rapid sucrose crystallization / sticky crusting (`48–72 h`)** at any air-exposed nozzle or valve seat if unsealed or unrinsed. |

---

## 2. Aspartame Arrhenius Hydrolysis Kinetics (`Pepsi Zero Sugar`)

Among the three primary zero-sugar flavors, **Pepsi Zero Sugar** is temperature-limited by first-order aqueous acid hydrolysis of aspartame:

$$C(t) = C_0 e^{-k(T)\,t}, \qquad t_{1/2}(T) = \frac{\ln 2}{k(T)}, \qquad t_{20\%}(T) = \frac{-\ln(0.80)}{\ln 2}\,t_{1/2}(T) = 0.3219\,t_{1/2}(T)$$

Companion's firmware ([`bottle_lifecycle.cpp`](../firmware/lib/companion_policy/bottle_lifecycle.cpp), `kPepsiZeroArrheniusEaOverR = 9000.0 K`, i.e., activation energy $E_a = 9000 \times 8.3145 = \mathbf{74.83\text{ kJ/mol}}$, $Q_{10}(20\!\to\!30\ ^\circ\text{C}) = \mathbf{2.75}$) continuously integrates real bay temperature from `LM75AD,118` (`0x48`) relative to $T_{\text{ref}} = 23.0\ ^\circ\text{C}$ (`296.15 K`):

$$k_{\text{rel}}(T) = \frac{k(T)}{k(23\ ^\circ\text{C})} = \exp\!\left[9000\left(\frac{1}{296.15} - \frac{1}{T + 273.15}\right)\right]$$

Anchoring to published literature half-lives at `25.0 °C` ($t_{1/2} = 60\text{–}80\text{ d}$ at pH `2.5`; $t_{1/2} = 100\text{–}125\text{ d}$ at pH `3.0`), exact modeled kinetics across kitchen operating temperatures are:

| Storage Temperature | $k_{\text{rel}}(T)$ vs. `23 °C` | Modeled $t_{1/2}$ *(pH `2.5`)* | Modeled $t_{1/2}$ *(pH `3.0`)* | Perceptible `20%` Loss Window ($t_{20\%}$) | Firmware Amber Nudge (`21 d` @ `23 °C` eq.) | Firmware Taste-Fade Badge (`35 d` @ `23 °C` eq.) |
|---|---:|---:|---:|---:|---:|---:|
| **`4.0 °C`** *(Refrigerated / HSM Cold Core)* | `0.125×` | **`591–788 d`** | **`985–1,231 d`** | `190–396 d` | `168.7 d` | `281.1 d` |
| **`23.0 °C`** *(Nominal Companion UV-Blackout Bay)* | **`1.000×`** | **`73.6–98.1 d`** | **`122.6–153.3 d`** | **`23.7–49.3 d`** | **`21.0 d`** | **`35.0 d`** |
| *`25.0 °C` (Literature Anchor)* | *`1.226×`* | *`60.0–80.0 d`* | *`100.0–125.0 d`* | *`19.3–40.2 d`* | *`17.1 d`* | *`28.5 d`* |
| **`28.0 °C`** *(Warm Summer Kitchen)* | **`1.656×`** | **`44.4–59.2 d`** | **`74.0–92.5 d`** | **`14.3–29.8 d`** | **`12.7 d`** | **`21.1 d`** |
| *`35.0 °C` (Warm Under-Counter Condenser — Avoided)* | *`3.266×`* | *`22.5–30.0 d`* | *`37.5–46.9 d`* | *`7.3–15.1 d`* | *`6.4 d`* | *`10.7 d`* |

*(Model basis: kinetic constants are literature estimates anchored at `25 °C`; actual concentrate pH for US retail lots is gated for direct pH-meter verification in Pre-Phase-3 Bench Gate 1.)*

---

## 3. High Water Activity ($a_w$) & Sodium Benzoate Microbial Barrier Analysis

Unlike full-sugar 1:5 BIB syrups (`55–65 °Bx`, $a_w \approx 0.85\text{–}0.92$), zero-sugar `1:19` concentrates have **zero osmotic barrier ($a_w \approx 0.96\text{–}0.99$)**. Microbial control depends entirely on **acid + undissociated benzoic acid** (`Sodium Benzoate`, $pK_a = 4.20$; none of the three US PepsiCo formulas include potassium sorbate).

Only neutral, undissociated benzoic acid ($\text{C}_6\text{H}_5\text{COOH}$) diffuses across microbial cell membranes:

$$f_{\text{active}}(\text{pH}) = \frac{1}{1 + 10^{\,\text{pH} - 4.20}}$$

| pH | Representative Fluid | Undissociated Benzoic Acid ($f_{\text{active}}$) | Microbial Barrier Assessment |
|---:|---|---:|---|
| **`2.50`** | Acidic cola concentrate (est. lower bound) | **`98.04%`** | Maximum benzoate efficacy; acute bacterial pathogens excluded. |
| **`2.80`** | Diet cola concentrate (mid est.) | **`96.17%`** | High benzoate efficacy. |
| **`3.02`** | Diet Pepsi finished beverage (lit. avg) | **`93.80%`** | Strong chemical barrier; susceptible only to acidophilic spoilage flora. |
| **`3.18`** | Diet Mountain Dew finished beverage (lit. avg) | **`91.28%`** | Active benzoate `> 91%`, but OJ organics + gum arabic raise yeast/mold biofilm risk. |
| **`3.20`** | Upper concentrate / beverage bound | **`90.91%`** | Lower end of `91–98%` active operating band (`pH 2.5–3.2`). |

### Safety vs. Spoilage Distinction
- **Acute Bacterial Pathogen Safety:** At `pH ≤ 3.2` with `91–98%` active benzoic acid, *Clostridium botulinum* cannot germinate or produce toxin (`< pH 4.6`), and vegetative foodborne bacterial pathogens (*Salmonella*, *E. coli* O157:H7, *Listeria monocytogenes*, *Staphylococcus aureus*) cannot proliferate. Unchilled storage does **not** create an acute bacterial poisoning hazard.
- **Real Spoilage Hazard:** Because $a_w \approx 0.96\text{–}0.99$, an opened, unsealed bottle breathing kitchen air is vulnerable to:
  1. **Benzoate-resistant acidophilic yeasts** (*Zygosaccharomyces bailii*, *Candida*, *Saccharomyces*) — *Z. bailii* specifically survives sodium benzoate at `pH 3.0`.
  2. **Aerobic molds** (*Penicillium*, *Aspergillus*, *Byssochlamys*) colonizing the air-liquid meniscus, cap threads, or stagnant warm tubing.
  3. **Diet Mountain Dew biofilm/oxidation:** Concentrated orange juice and gum arabic provide trace organics and emulsified film that accelerate spoilage and citrus off-notes when warm or UV-exposed.

---

## 4. Unchilled UV-Blackout Thermal Isolation vs. Peltier Chill Bay

Companion locks an **Unchilled 100% UV-Opaque Thermally Isolated Bay** rather than an active `10–12 °C` Peltier chiller.

### 4.1 Why a Peltier Chill Bay Was Rejected (Thermodynamic & Reliability Proof)
A minimum 2-bottle insulated chamber (`160 × 85 × 210 mm` liner, `A = 0.130 m²`, `15 mm` foam $k = 0.028\text{ W/(m}\cdot\text{K)}$) holding `10 °C` requires `6.5–8.2 W` continuous cooling (`T_c ≈ 6 °C` cold plate) and `12–24 W` continuous electrical input (`130–190 kWh/yr`, real COP `0.55–0.70` even undervolted):
1. **Sub-Dew-Point Condensation Trap Next to a Sink:** Kitchen air beside a sink routinely runs `24 °C / 55% RH` ($T_{\text{dew}} = 14.4\ ^\circ\text{C}$) and spikes to `26 °C / 65% RH` ($T_{\text{dew}} = 18.9\ ^\circ\text{C}$) during dishwashing. A `6 °C` cold plate sits **`8–13 °C` below dew point**, generating **`15–40 mL/week` of stagnant condensate** inside the bottle bay — trading theoretical shelf-life extension for a real mold/mildew breeding puddle and drain-wick maintenance trap.
2. **Form-Factor, Noise & 10-Year Wearout Penalty:** Adds `+45–60%` footprint beside the sink, a `14–22 dBA` 24/7 grease-ingesting fan, `+$45–$62` BOM, and a 3–5 year fan-bearing / $\text{Bi}_2\text{Te}_3$ solder-fatigue failure mode — unjustified for single `440 mL` bottles that daily drinkers turn over in `6–12 days`.

### 4.2 Companion's Five-Layer Countertop Hygiene & Freshness Architecture

1. **100% UV-Blackout & Thermal Isolation (`≤ +1.5 °C` Above Kitchen Ambient):**
   - Both upright bottles sit inside enclosed matte-black `PET-GF15` bays (`X = ±42 mm`, `Y = 48 mm`, `Z = 16–200 mm`), blocking `100%` of kitchen UV/daylight on clear Gen-2 rPET bottles.
   - External `GSM60B12` removes PSU waste heat completely; a `5.0 mm` PET-GF15 bulkhead (`Y = 90–95 mm`) and the pump bay isolate the bottles from the passive upper-rear pierced-flute convective chimney (`CM4102000` `~1.9 W` idle, `0 dBA`). Bay air temperature is continuously logged by **`LM75AD,118` (`0x48`, `companion-bay-temp`)**.
2. **Sealed Headspace + Dry Vent + `5.0 µm` Hydrophobic PTFE Breather:**
   - Each bottle seals at the mouth via a post-cured 40A platinum-silicone tapered bung (`Ø18–36 mm` ID, zero proprietary thread dependency) and draws replacement air exclusively through a laterally offset, elevated dry plenum housing an **`Ark-Plas HAX49-PP0`** check valve (`0.5 psi / 3.4 kPa` crack — well below rPET `12–15 kPa` wall paneling, airtight at rest) protected upstream by a dry **`Sterlitech PTU501350` `Ø13 mm` `5.0 µm` hydrophobic PTFE disc**. *(Per `DD-05`, `5.0 µm` PTFE replaces `0.2–0.45 µm` ePTFE so Diet Mountain Dew citrus/gum-arabic surfactants cannot wet out and choke the vent while blocking droplets and fruit flies.)*
3. **Honest Per-Flavor Freshness Tracking (Zero Nanny Lockouts — [`bottle_lifecycle.cpp`](../firmware/lib/companion_policy/bottle_lifecycle.cpp)):**
   - **Diet Mountain Dew:** Explicit disclosure printed on the Lulu Quick-Start card, bay interior label, and iOS setup flow stating the bottle is unchilled and reminding owners they can lift and chill the upright bottle in `2 s` before travel; amber freshness badge at **`14 days`**, `"Swap or refrigerate"` prompt at **`21 days`**.
   - **Pepsi Zero Sugar:** Real-time `LM75A` Arrhenius integration (`21 d` amber / `35 d` taste-fade badge at `23 °C`; automatically shortens to `12.7 d / 21.1 d` at `28 °C`).
   - **Diet Pepsi:** Freshness check at **`60 days`**.
   - **Full-Sugar Syrups:** Automatic **`7-day`** warm-water Cup Rinse reminder.
   - Alerts inform honestly without silently bricking dispensing.
4. **Automatic `48 h` Stagnant-Line & Door-Open Reverse Air-Clear + Zero-Drip Cutoff:**
   - Total standing wetted line volume per channel is only **`~7.8 mL`** (`178 mm` PTFE dip tube + `110 mm` LLDPE whip + PharMed BPT `#17` loop + `390 mm` boom LLDPE).
   - Exceeding **`48 h` idle** OR **opening a bay door** (`DRV5032FADBZR` Hall edge) automatically triggers a **`1.5 s` reverse air-clear**, returning stagnant concentrate safely back into the sealed bottle (`0.7 s` pre-prime on next pour after `48 h` idle; `0.9 s` quiet re-prime when bay door closes).
   - Every normal pour stops via **`15 ms` DRV8870 active brake `(1,1)` + `35 ms` reverse elastic pressure relaxation `(0,1)`** (`~0.18 mL`), dropping stored BPT pressure to `~0 psi` without pulling air past the `Ark-Plas HAX49-PP0` (`1.9 psi` reverse prime-lock = `36×` margin over the `-0.36 kPa / -0.052 psi` `+36.0 mm` geometric anti-siphon head, `Z_tip = 216.0 > Z_bottle_full = 180.0 mm`).
   - The **tool-free snap-off post-cured 40A platinum-silicone cross-slit tip boot** closes hermetically at rest (`100%` fruit-fly exclusion, zero air-drying/crystallization; pops off in `1 s` for hot-water washing; `1` installed + `2` spares shipped in box).
5. **BLE-Proximity-Gated `6.0 s` Warm-Water Cup Rinse:**
   - Dock the included `Nalgene 332189-0016` `500 mL` HDPE `RINSE` bottle filled with warm tap water and trigger `Rinse Line` over BLE-local proximity: pumps `~80 mL` in **`6.0 s`** (`> 10×` total channel volume, `> 30×` boom line volume) → `15 ms` brake → **`3.0 s` settle pause** (allowing the unbypassable `ATtiny202` `6.50 s` channel timer to reset cleanly with zero bypass pin) → **`2.0 s` reverse air-clear**.

---

## 5. Absolute Wetted Material Schedule

### 5.1 Absolute Prohibitions
1. **ZERO Glass-Fiber-Filled Filament (`PET-GF15`) in Liquid, Splash-Back, or Condensation Contact:** `Polymaker Fiberon PET-GF15` is restricted strictly to dry structural exterior shells, bulkheads, gooseneck shroud, and electronics brackets. Chopped glass fibers shed micro-splinters into acidic drinks (`hardware/concerns.md`).
2. **ZERO Copper, Brass, Carbon Steel, or Uncoated Aluminum in the Syrup Path:** Phosphoric and citric acids (`pH 2.0–3.1`) corrode copper/brass/steel, imparting metallic off-tastes and releasing $\text{Fe}^{2+}/\text{Cu}^{2+}$ ions that overwhelm EDTA and catalyze trace benzene formation in Diet Mountain Dew. Zero wetted solenoids exist anywhere in Companion (`DD-05`).

### 5.2 Complete Wetted & Splash-Zone Schedule (`companion/hardware/bom.md`)

| Subsystem Component | Locked Material & Verified MPN | Food-Contact & Acid / Limonene Basis | Cleanability / Replacement |
|---|---|---|---|
| **Rigid Upright Dip Tubes (`×2`)** | **Virgin PTFE** (`Ø4.0 × 2.5 × 178 mm`, `45°` bottom bevel, `6 mm` offset off punt) | FDA 21 CFR 177.1550, NSF-51, USP Class VI; hydrophobic (`~19 mN/m`), immune to `pH 2.0` acid & limonene; `Bo ≈ 1.0 ≪ 3.4` anti-glug | Double-lip silicone wiper strips `> 95%` exterior film back into bottle; `6.0 s` Cup Rinse |
| **Peristaltic Pump Tubing (`×2`)** | **Saint-Gobain PharMed BPT `#17`** (`6.4 mm ID × 9.6 mm OD`, factory-loaded in `Kamoer KPHM600-SW3B17`, `HSM-0044`) | FDA 21 CFR 177.2600, NSF-51, USP Class VI; acid/terpene resistant; `> 10,000 hr` flex life | `6.0 s` warm-water Cup Rinse |
| **Dock Whip, Pump Stubs & Boom Lines** | **neoFlo black LLDPE** (`4.0 × 2.5 mm` `HSM-0107`, `1/4"` stubs `HSM-0309`) | NSF-51, NSF-61, FDA 21 CFR 177.1520; zero plasticizers, zero antimony/Pt catalysts, UV-opaque | Continuous zero-splice boom run (`390 mm`); `6.0 s` Cup Rinse |
| **Prime-Lock & Dry Vacuum Check Valves (`×4`)** | **FDA Polypropylene + Silicone Diaphragm** (`Ark-Plas HAX49-PP0`, `U.S. Plastic #96175`) | 100% metal-free FDA PP + silicone; `0.5 psi` crack / `1.9 psi` reverse seal; superior long-term `pH < 3.0` acid stability | Flushed in-line; dock vents sit dry above slosh level |
| **Pump Port Stem Reducers (`×4`)** | **neoFit `ARD4M4-E`** (`HSM-0357`, `4 mm PTC × 1/4"` stem) | NSF-51/61 food-contact black acetal (POM) with EPDM seal *(minimal wetted area; verified in Unit-1 30-day pH 2.2 soak gate — drop-in black FDA PP `John Guest PP` series alternate if any surface chalking occurs)* | `6.0 s` Cup Rinse |
| **Dock Head Dry Air Breather (`×2`)** | **Hydrophobic PTFE `5.0 µm` disc** (`Sterlitech PTU501350`, `Ø13 mm`) | FDA 21 CFR 177.1550; non-wetted dry plenum upstream of `HAX49-PP0`; blocks splashes & insects without citrus-surfactant wet-out | Dry elevated cavity |
| **Mouth Bung / Double-Lip Wiper (`×2`), Cross-Slit Tip Boot (`×3`), Bay Coasters (`×2`), Lift-Out Drip Basin (`×1`)** | **Post-Cured (`4 h @ 200 °C`) `BBDINO 40A` Platinum-Cure Silicone** (`B0FHHBGSQK`) + `≤ 1.5%` carbon-black pigment (`B0BVR3R58V`) | FDA 21 CFR 177.2600 / BfR XV; mandatory **`4 h @ 200 °C` post-cure bake** drives off volatile cyclic siloxanes (D4/D5/D6); **`230 °C` rated** (zero `75 °C` dishwasher warping unlike PETG!) | **Tool-free lift-out / snap-off**; top-rack dishwasher-sanitize safe (`1,000+` cycles) |
| **Drip Tray Grate (`×1`)** | **Brushed `316L` Stainless Steel** (`1.5 mm` laser-cut, `SendCutSend`) | Marine/food-grade austenitic `316L` SS; immune to acidic soda splash (`pH 2.4–3.2`) and dishwasher detergent | Flush lift-out; dishwasher safe |
| **Included Rinse Vessel (`×1`)** | **Virgin HDPE** (`Nalgene 332189-0016`, `500 mL` wide-mouth, `U.S. Plastic #69031`) | FDA 21 CFR 177.1520 food/lab HDPE | Warm tap-water Cup Rinse |

---

## 6. Unit-1 Wetted-Surface Qualification Protocol (`wetted-surface-test.md`)

Every custom-cast silicone wetted component (`mouth-seal-bung`, `nozzle-tip-boot`, `drip-tray-silicone-basin`) must pass HSM's method-agnostic acceptance protocol ([`wetted-surface-test.md`](../../hardware/printed-parts/cold-core/reservoir/wetted-surface-test.md)) **in its exact production post-processed state** before Unit 1 ships:

1. **Production Post-Cure First:** Cast with production `BBDINO 40A` + `≤ 1.5%` `B0BVR3R58V` black pigment + `Mann Ease Release 200`, wash thoroughly, and complete the full **`4 h @ 200 °C` convection post-cure bake** before extracting any coupon.
2. **Accelerated Overall Migration Screen:** Immerse known-surface-area coupons in **both** **`3%` acetic acid** (aqueous acid simulant) and **`10%` ethanol** (citrus oil / terpene simulant for Diet Mountain Dew) for **`10 days @ 40 °C`**. Evaporate and weigh non-volatile residue: **must pass `< 10 mg/dm²`** (EU 10/2011 overall migration limit; FDA 21 CFR 177.2600 extractives compliance).
3. **Accredited Specific-Migration Lab Gate:** Submit post-cured coupons for accredited **GC-MS** (volatile cyclic siloxanes **D4, D5, D6**) and **ICP-MS** (residual **platinum** catalyst) verification.
4. **Sensory Taint Check:** 7-day ambient soak of post-cured coupons in Diet Mountain Dew and plain chilled carbonated water → blind smell/taste panel must detect **zero silicone, mold-release, or off-flavor taint**.
5. **30-Day Limonene-Swell & Crystallization Bench Gate (Pre-Phase-3 Gate 2):** Continuous **30-day ambient soak** of `nozzle-tip-boot`, `mouth-seal-bung`, `Ark-Plas HAX49-PP0`, and `neoFit ARD4M4-E` in undiluted **Diet Mountain Dew** and **`60 °Bx` full-sugar Pepsi**:
   - **Pass criterion:** `< 5%` dimensional/mass swell, **`< 5%` cross-slit cracking-pressure drift**, zero `ARD4M4-E` surface chalking, zero gravity drool after `35 ms` relaxation pulse, and complete full-sugar clearance on a single `6.0 s` warm-water Cup Rinse.
6. **Firmware & Soak Verification:** [`test_bottle_lifecycle.cpp`](../firmware/test/test_bottle_lifecycle/test_bottle_lifecycle.cpp) (8 host tests covering `14 d / 21 d` Dew alerts, `23 °C vs. 28 °C` Arrhenius scaling, `60 d` Diet Pepsi, `7 d` full-sugar rinse, `48 h` auto air-clear, door-open `1.5 s` clear / `0.9 s` re-prime, and BLE-gated `6.0 s` Cup Rinse) + [`test_kitchen_month.cpp`](../firmware/test/test_kitchen_month/test_kitchen_month.cpp) (30-day kitchen soak).
