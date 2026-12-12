# Home Soda Machine Companion — Daily Use, Bottle Swap & Long-Term Care

Companion is built to sit beside your sink and pour cleanly for ten years with almost zero upkeep. Every wetted surface is **100% metal-free and glass-fiber-free**, the tubing clears itself automatically if a flavor sits unused for `48 hours`, and every removable wet-zone piece lifts off or snaps off by hand—no tools, no screwdrivers, no loose corks.

---

## 1. Everyday Controls & What the Lights Mean

| Control / Indicator | Location | Everyday Behavior |
|---|---|---|
| **Front Tactile Button** (`12 mm` matte black, IP65) | Right front brow | **Short tap (`< 250 ms`):** Cycles **`Flavor A → Plain Water (Bypass) → Flavor B`**.<br>**Press & hold:** Dispenses active flavor smoothly (`2.30 mL/s`) offline—even with no Wi-Fi and the privacy shutter closed. |
| **`1.47"` Touch Display** | Left-center front brow | Shows one unmistakable state at a time: active flavor + bottle `%` bar, Navy **`Plain Water`**, live pour ring, **`Bottle Swap`**, or Brand Orange **`Privacy Closed`**. Tap the glass to cycle channels or confirm novel opaque tumblers. |
| **Cobalt Blue `ON` LED** | Left front brow (recessed) | Calm cobalt glow whenever Companion has `12 V` power. |
| **Amber Activity LED** | Left front brow (`590 nm`) | **OFF** at idle; lights **strictly while cameras stream**; hardware-dead (`0.00 V`) whenever the physical shutter is closed. |
| **Physical Slide Shutter** | Canopy underside | Slide closed to cover both lenses, reveal **Brand Orange (`#FF9152`)** flags on both sides, and hard-cut camera power (`5V_CM4 = 0.00 V`). Button & Countertop Scale Mode stay 100% active. |

**Automatic Hygiene Between Pours:**
- **Zero-Drip Cutoff:** Every pour finishes with a `15 ms` active brake + `35 ms` elastic pressure-relaxation pulse, snapping the cross-slit silicone tip boot hermetically shut (keeps fruit flies out and prevents sugar crusting).
- **Automatic `48 h` Stagnant-Line Air-Clear:** If either flavor sits unused for `48 hours`, Companion quietly runs a `1.5 s` reverse retract that pulls the `~7.8 mL` line volume safely back into the sealed bottle (`0.7 s` automatic pre-prime on your next pour).

---

## 2. 4-Step Upright `25°` Bottle Swap (`~20 Seconds`, Zero Spills)

Fits both retail `440 mL` SodaStream / PepsiCo bottle shapes (**traditional wider Gen-1** and **taller clear Gen-2 rPET**) with zero adapters. You never detach the `35 mm` scale tray, never bump or re-aim your swiveled gooseneck, and never tip a full bottle near its spill angle.

```text
  1. OPEN DOOR 25°        2. UNLOCK, LIFT & SWING      3. SWAP UPRIGHT         4. LOCK & SHUT
  Pull Bay A/B door  ──►  90° CCW unlock, lift up  ──► Lift empty bottle  ──►  Swing back, lower,
  to 25° stop. Wait       2-stage captive rail to      out upright; drop       90° CW lock, click
  1.5 s air-clear         magnetic park detent &       fresh uncapped 440 mL   door shut for 0.9 s
  chime.                  swing head -105° clear.      bottle straight in.     quiet re-prime.
```

1. **Open the Bay Door & Wait `1.5 s` for the Air-Clear Chime:**
   Pull the fluted Bay A (left) or Bay B (right) door forward to its **`25°` tilt stop** (light `4.0 N` magnetic latch; the steel base ballast keeps Companion solidly planted even when empty). Opening the door triggers an automatic **`1.5 s` reverse air-clear** that empties the rigid PTFE dip tube back into the bottle—wait for the soft ready chime before unlocking.
2. **Quarter-Turn Unlock, Raise Along the 2-Stage Captive Rail & Swing Clear:**
   Rotate the ergonomic collar **`90°` counter-clockwise** to release the bayonet ears. Lift the dock head straight up along its **2-stage captive telescoping rail** (`+190 mm` stroke to its magnetic upper park detent—clears `17"` under-cabinet light rails by `+53 mm` while the integrated double-lip silicone wiper strips **`> 95%`** of external concentrate film straight back into the open bottle). Swing the parked dock head gently outward (`-105°` on its vertical pivot) to open straight-up clearance above the bottle mouth.
3. **Swap Upright `440 mL` Bottle:**
   Lift the empty bottle straight out upright (give the removable silicone bay coaster a quick rinse if desired) and drop a fresh uncapped upright `440 mL` bottle into the cradle.
4. **Swing Back, Lower, Quarter-Turn Lock & Click Door Shut:**
   Swing the dock head back over the bottle neck, slide it straight down until the tapered 40A silicone mouth bung seats firmly, and turn the collar **`90°` clockwise** until the bayonet clicks locked. Push the fluted bay door shut—Companion automatically runs a **`0.9 s` quiet re-prime**. In the iOS app, tap **`Care → Swap & Prime`** (or confirm the swap banner) to select the flavor and reset the freshness & bottle-level tracker.

---

## 3. `6.0 s` BLE-Gated Warm-Water Cup Rinse

Regular warm-water flushing keeps both `~7.8 mL` wetted channels tasting crisp and prevents sticky buildup or flavor carryover.

### Recommended Rinse Schedule
- **Diet / Zero-Sugar Concentrates** *(Diet Mountain Dew, Pepsi Zero Sugar, Diet Pepsi)*: **Once per month**—or whenever switching a bay to a different flavor.
- **Full-Sugar Syrups** *(regular Pepsi, Mountain Dew, cane-sugar syrups)*: **Once per week** (Companion automatically sends a 7-day reminder in the iOS app to prevent sucrose crystallization).

### Step-by-Step Rinse (`~60 Seconds`)
1. Fill the included **`RINSE` bottle** (`500 mL` Nalgene wide-mouth HDPE) halfway with **warm tap water** (`40–50 °C` / `105–120 °F`—hot from your kitchen tap, never boiling).
2. Open the bay you want to clean, swap the flavor bottle for the uncapped `RINSE` bottle, quarter-turn lock, and click the door shut.
3. Set a **`12 oz+` catch mug** directly under the spout (or leave the spout aimed over your sink bowl in Sink-Side Mode).
4. Stand next to Companion with your iPhone (**Bluetooth proximity is required**—remote rinse commands from another room are blocked in firmware so nobody can trigger water onto an unattended counter) and start **`Care → 6 s Cup Rinse`** for that bay.
5. Companion automatically sequences:
   - **`6.0 s` warm-water flush** (`~80 mL`—more than **`10×`** the entire channel volume and **`30×`** the boom line volume, running cleanly inside the unbypassable `6.50 s` hardware safety limit),
   - **`3.0 s` quiet settle pause** (resets the hardware safety watchdog cleanly),
   - **`2.0 s` reverse air-clear** (empties rinse water back into the `RINSE` bottle).
6. Swap your flavor bottle back in and shut the door (`0.9 s` automatic re-prime). Empty the catch mug and dry the `RINSE` bottle uncapped.

---

## 4. Cleaning Every Part (Dishwasher-Safe vs. Wipe-Only)

| Component | How to Clean | Dishwasher Safe? | Cadence |
|---|---|---|
| **Snap-Off Cross-Slit Silicone Tip Boot** (`nozzle-tip-boot`) | Pull straight down off the snout in `1 second` (no tools). Rinse under hot tap water and gently flex the twin cross-slits between thumb and forefinger to clear any sugar or citrus film. Snap dry boot back onto snout (`2×` spares included in box!). | **Yes** — top-rack utensil basket (`230 °C` rated post-cured 40A platinum silicone) | Weekly (full-sugar) / Monthly (diet) or whenever sticky |
| **Lift-Out Silicone Drip Basin** (`35 mm` tray, `3.0 mm` overhanging eave) | Lift straight up off the floating weighing frame. Its overhanging mushroom-cap eave keeps overflows out of the scale plinth underneath. | **Yes** — top or bottom rack, `75 °C` sanitize safe (**`230 °C` rated** — never warps!) | As needed / Weekly |
| **Brushed `316L` Stainless Drip Grate** | Lift straight out of the silicone basin. | **Yes** — marine/food-grade `316L` stainless steel | As needed / Weekly |
| **Silicone Bay Floor Coasters (`2×`)** | Lift out of the bottle cradles during any bottle swap. | **Yes** — top rack (`230 °C` rated) | Every 1–2 bottle swaps |
| **Flush Base Pogo Pads & Camera/ToF Glass** | Wipe gently with a **warm damp microfiber cloth** (the included cloth) and dry. Detached base gold pads sit at **`0.000 V`** and wipe dry in one pass. Never use abrasives, bleach, or acetone. | **No** — wipe only | Weekly or after splashes |
| **Main Monolith Body & Lower Scale Tray Chassis** (`drip-tray-base` / `drip-tray-frame`) | Wipe exterior matte-black flutes and scale plinth with a warm damp cloth + drop of mild dish soap, then towel dry. | **NEVER SUBMERGE** — contains pumps, electronics & `TAL220B` load cell | As needed |

> **Important Care Rule:** **Never submerge the Companion main body or the lower magnetic scale tray chassis**, and never run the lower scale tray chassis through the dishwasher. Only the lift-out silicone drip basin, `316L` stainless grate, bay coasters, and snap-off silicone tip boot go in water or the dishwasher. If an overflow ever wets the tray's magnetic face or underside, detach the tray, wipe dry, air-dry for 30 minutes, snap back on, and tap **`Care → Scale Check`** to confirm zero tare.

---

## 5. Honest Unchilled Freshness Care & Vacation Storage

Companion's enclosed matte-black bottle bays block **100% of UV light** and sit thermally isolated behind a `5 mm` bulkhead from the passive rear electronics chimney (`≤ +1.5 °C` above room temperature, logged continuously by an internal bay thermometer)—with **zero noisy fans and zero mold-prone sink-side condensation**. Because the bay is **unchilled**, Companion tracks each flavor honestly based on actual food chemistry—and **never locks you out of pouring**:

| Concentrate Family (`440 mL` Retail) | Why Freshness Differs | Automatic Companion Tracking | Practical Tip |
|---|---|---|---|
| **Diet Mountain Dew** *(retail bottle prints `"Refrigerate after opening"`)* | Contains concentrated orange juice & gum arabic alongside sodium benzoate (`pH ~3.18` excludes acute bacterial pathogens, but warm storage accelerates citrus oxidation & biofilm). | **Amber badge at `14 days`** · **`"Swap or refrigerate"` nudge at `21 days`** | Daily drinkers finish a `440 mL` bottle (`24` cans) in `6–12 days`. Going slower or leaving town? **2-second upright fridge stash** (below)! |
| **Pepsi Zero Sugar** *(aspartame sweetener)* | Aspartame slowly hydrolyzes in acid faster as kitchen temperature rises (`Q_10 = 2.75`), gradually softening sweetness. | **Real-time Arrhenius timer** from bay temperature sensor: **`21 d` amber / `35 d` taste-fade @ `23 °C` (`73 °F`)** → automatically shortens to **`12.7 d / 21.1 d` in a warm `28 °C` (`82 °F`) summer kitchen** | Keep Companion out of direct window sunlight; fridge-stash during summer trips. |
| **Diet Pepsi** *(sucralose + Ace-K)* | Heat-stable sweeteners (`> 99%` potency at room temp). | Freshness check at **`60 days`** | Standard monthly `6.0 s` Cup Rinse. |
| **Full-Sugar Pepsi / Mtn Dew** (`55–65 °Bx`) | Sugar resists spoilage well, but can crystallize in tips/lines if left unrinsed. | **Weekly (`7-day`) `6.0 s` Cup Rinse** reminder | Rinse weekly + quick hot-water wash on the snap-off tip boot. |

### The 2-Second Upright Fridge Stash & Going on Vacation
- **2-Second Fridge Stash (Slow Flavor or Overnight Chill):** Open the bay door, wait `1.5 s` for the air-clear chime, unlock/raise/swing the dock head, lift the upright `440 mL` bottle straight out, screw on its original retail cap, and set it in your refrigerator.
- **Trips Longer Than `48 Hours`:** Companion automatically runs its `48 h` reverse air-clear. Before trips longer than `5 days` (especially with Diet Mountain Dew or full-sugar syrups), run a quick `6.0 s` warm-water Cup Rinse, stash upright bottles in the fridge, and slide the **Physical Privacy Shutter closed** (`~1.2 W` standby—or simply unplug the rear `12 V` barrel jack).

---

## 6. Quick Troubleshooting (Zero Disassembly Needed)

| What You See | Likely Cause | 10-Second Fix |
|---|---|---|
| **No flavor pours under tap or on tray** | Companion is set to **`Plain Water` bypass** (Navy screen) or **Privacy Shutter is closed** (Brand Orange flag visible). | Short-tap the matte-black front button to switch back to Flavor A or B; slide the privacy shutter open if using hands-free sink mode. |
| **Weak flavor or uneven stream** | Bottle nearly empty, or dried sugar/citrus film on the silicone cross-slit boot. | Check bottle level in Bay A/B; pull off the snap-off tip boot and rinse under hot water (`10 s`), or swap in one of your `2×` included spare boots. |
| **Countertop Scale drifts or won't zero** | Crumb or dried drop caught under the floating weighing frame, or wet magnetic pins. | Lift out the silicone basin & `316L` grate, wipe the plinth rim dry, snap the tray back on, and tap **`Care → Scale Check`** in the iOS app. |
| **Wi-Fi dropped during dinner** | Router hiccup or ISP outage. | Keep pouring right away! **Front Button Mode (`Mode D`)** and **Countertop Scale Mode (`grams × 1/19`)** run 100% offline with zero internet required. |
| **Pump stopped after long hold & won't restart** | Unbypassable **`ATtiny202` `6.50 s` hardware safety limit** tripped and latched (caps any runaway at `≤ 93 mL`). | Unplug the Class-II `12 V` power brick for `10 seconds`, then plug it back in to reset the hardware latch. If it trips during normal short pours, contact us for a Factory Swap. |

---

## 7. Coverage, Warranty & Zero-Field-Service Factory Swap

Matching Home Soda Machine's 10-year appliance standard ([`design-pressures.md`](../../hardware/design-pressures.md)), **Companion has zero user-serviceable internal parts**. Pumps, check valves, optical alignment, and hardware safety watchdogs are built, sealed, and 7-gate calibrated on shop fixtures—we never ask you to tear a kitchen appliance apart on your countertop with a soldering iron or hex driver.

> **Do Not Open the Sealed Chassis:** Never remove the underside corner tie-rods, ballast plate screws, or optics canopy fasteners. Opening the sealed enclosure compromises wet-zone splash barriers and voids warranty/replacement coverage.

| Plan / Ownership Status | Coverage Term | Replacement & Long-Term Swap Terms |
|---|---|---|
| **Active Magic Subscribers** (`$15/mo` or `$150/yr`) | **3-Year Full Replacement-Unit Coverage** | If anything fails electrically, mechanically, fluidically, or optically, we ship a factory-calibrated replacement Companion directly to your door and send a prepaid return label. In **Years 4–10**, guaranteed **`$129` flat-rate Factory Swap**. |
| **Offline / Non-Subscribers** (`$0/mo` Free Forever) | **2-Year Hardware Defect Warranty** | Covers manufacturing and material defects for 2 years. Out-of-warranty flat-rate **Factory Swap: `$149`** (full factory-calibrated replacement unit). |

### How to Request Support or a Factory Swap
1. Find your unit's serial number (`C###`) on the **2-color rear First Edition nameplate** (or scan its QR code `HTTPS://HOSM.US/C###`) or under **`Settings → Support`** in the iOS app.
2. Email **`derek@homesodamachine.com`** (or tap **`Settings → Support`**; if reporting a pour accuracy quirk, the app lets you preview and opt-in to attaching a single cropped local-RAM frame—nothing is ever uploaded automatically).
3. Every returned unit comes back to our shop for full factory teardown so we fix the root cause for the whole fleet.
