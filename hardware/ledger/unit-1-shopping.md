# Unit 1 shopping list

Checked November 10, 2026 against the current BOM, purchase ledger, stock records and merchant order confirmations. Order updates through November 16. Quantities below are for one integrated machine. Remaining development stock is estimated unless counted.

## Purchase links

| Item | Order quantity | Purpose / evidence | Listed price before shipping/tax |
|---|---:|---|---:|
| [BelMetric WSE3SS, M3 DIN 6797-A A2 stainless external-tooth washer](https://belmetric.com/toothed-external-star-lock-washer-din-6797-a-stainless/?sku=WSE3SS) | 1; select M3 / 6 mm OD | Conditional on the acquired IEAWISL assortment: verify its M3 washer before buying separately. Earth-clamp specification remains 3.2 mm ID, 6 mm OD, 0.4 mm material thickness. Exact BelMetric variant in stock. BelMetric lists same-day weekday dispatch before its cutoff; freight is calculated at checkout. | $0.06 each |
| [3M Aluminum Foil Tape 3340, 2.5" × 50 yd, 4.0 mil (UL 181A-P / 181B-FX) — Prime](https://www.amazon.com/dp/B091QCSQXK) | 1 roll (150 ft; ~29 ft per build) | Warm-side exterior vapor barrier on the cold core (`HSM-0557`: shell walls, floor, lid underside, and lid-to-shell perimeter seam per [`assembly/cold-core.md`](../assembly/cold-core.md#7-close-and-populate-the-top-lid)). Prime offer verified November 28; not yet ordered (`onHand: 0`). | $44.64 |

The washer ships from BelMetric with freight at checkout.

## Conditional purchase for a customer install kit

| Item | Order quantity | Purpose / evidence | Listed price before tax |
|---|---:|---|---:|
| [Waterdrop 15UC-UF, 1/4-inch inline filter — Prime](https://www.amazon.com/dp/B085G9TZ4L) | 1 | Fresh filter for a customer install kit. The acquired filter is prototype stock with unrecorded remaining service life; a replacement is not established as necessary for bench work. Prime offer verified November 10. | $59.99 |

## Earth-clamp tooling and washers

The [uxcell M3 × 0.5 tap and Ø2.5 mm drill set](https://www.amazon.com/dp/B09TYSP9NV) and [Piutouyar M1–M6 tap wrench](https://www.amazon.com/dp/B0F7K43T14) are acquired in the [purchase ledger](purchases.md), delivered November 11. Their completed merchant charges are $9.00 and $6.42 respectively.

An additional uxcell tap/drill set is ON-ORDER, placed November 12 for $9.00 including estimated tax. It is a distinct order; no shipment or merchant transaction is recorded yet.

An [IEAWISL external-tooth washer assortment](https://www.amazon.com/dp/B0D8HVSJMK), advertised as 304 stainless steel, is acquired, delivered November 12: 550 pieces in eight sizes M2.5–M12, $9.64 including tax, placed November 10. Its completed merchant charge is dated November 11. The M3 washer's dimensions and thickness are unverified. Check it against the specified DIN 6797A M3 washer before using it for the earth clamp or purchasing the separate BelMetric washer.

## Closure hardware

The current [mechanical BOM](bom.md#13-mechanical-attach-hardware) specifies 24 [SVLING M5 × 0.8 × 100 mm 304 stainless socket-head screws](https://www.amazon.com/dp/B0GHN4VRPH) (`$8.55` per 20-piece pack on Prime, verified November 29 — order 2 packs for Unit 1). The two earlier black-oxide [B0GHNNYVDH](https://www.amazon.com/dp/B0GHNNYVDH) packs in the [purchase ledger](purchases.md) remain bench/prototype stock.

## Mounting hardware

The current [mechanical BOM](bom.md#13-mechanical-attach-hardware) assigns the
acquired Sutemribor M2 × 6 screws and ruthex RX-M2x4 inserts to the relay PCB mounts.
The compressor's selected M5 floor screws have no acquired stock binding;
the BOM carries the current distributor quote. Count usable common stock
before replenishment.

## Already purchased for the 4 mm flavor path

| Item | Unit 1 allocation | Recorded stock and source |
|---|---:|---|
| [neoFlo black 4 mm OD / 2.5 mm ID LLDPE](https://www.freshwatersystems.com/products/black-4mm-od-lldpe-polyethylene-tubing?variant=50723039248568) | Both internal dispense runs, two continuous 1,963 mm faucet runs, fitting engagements and cutting allowance | 100 ft, FWS WEBFWS100715131, delivered October 28 ([purchase ledger](purchases.md)). |
| [ARD4M4-E, 4 mm tube × 1/4-inch stem reducer](https://www.freshwatersystems.com/products/neofit-acetal-black-stem-reducer-4mm-5-32-tube-x-1-4-stem?variant=42404048339128) | 2 | Bag of 10, FWS WEBFWS100711469, delivered October 9 ([purchase ledger](purchases.md)). Remaining loose stock is uncounted. |
| [ABU44M-E, 4 mm bulkhead](https://www.freshwatersystems.com/products/neofit-acetal-black-bulkhead-connector-4mm-5-32-tube) | 2 FLAVOR + 1 DRAIN | Same delivered order, bag of 10. The flavor pair and drain together consume three fittings per machine. |
| White 4 mm DRAIN tubing | One continuous faucet run and internal return | Four 25 ft lengths delivered on the same order. Keep this stock assigned to the white DRAIN circuit. |
| [Mudder tube cutter](https://www.amazon.com/dp/B08VW15TK8) | Existing bench tool | Acquired May 17; its stated 1/8-inch minimum includes 4 mm tubing. |

## Consumables with estimated remaining stock

| Item | Unit 1 need | Replenishment link / decision |
|---|---|---|
| CARGEN 1/4-inch ID × 3/8-inch wall nitrile foam | The soda-inlet piece and external insulated segments in [bom.md §9](bom.md) | Count usable stock before buying. The forecast's remaining allowance deducts a provisional development reserve from the acquired rolls; it is not a stocktake. |
| Heat shrink, ferrules and device terminals | The sizes in the current wiring schedule | Existing assortments are acquired. Their remaining size counts are unknown; an unknown count is not a confirmed shortage. Use the [wiring BOM](bom.md#11-cable-management--wiring) and [cable assembly procedure](../assembly/cable-assemblies.md) for the selected types before replenishing. |
| Carton, protective packing and printed installation material | One finished-machine shipment | The forecast carries a $40 allowance; dimensions and a supplier specification are unquoted. This is an outstanding packing specification, not an orderable part number. |

The donor compressor's external electrical mating interface is unresolved in [wiring.md](../assembly/wiring.md#open-items). Its actual termination and polarity determine the connector or splice; there is no selected purchase link yet. The regulators, carbonator port elbows, status LEDs and existing long-screw pack have confirmed delivery records in the purchase ledger.

## Cold-core pour supplies on order

| Item | Quantity ordered | Order total including estimated tax | Unit 1 use |
|---|---:|---:|---|
| GE Advanced Silicone 2 Window & Door, clear | One 83 mL squeeze tube | $6.94 | Exterior [PRV shroud seal](../printed-parts/cold-core/prv-shroud/README.md#subassembly-procedure). Usage is pending the bench trial. |
| 3M ScotchBlue Original 2090-24NC | One 180 ft roll | $4.82 | Approximately 3 ft for [temporary pour masks](../assembly/cold-core.md#6-open-body-foam-pour). |

Both orders were placed November 16 with delivery estimated November 17. Receipt and completed payment are pending in the [purchase ledger](purchases.md#6-refrigeration).

## Printed parts for this tubing

Print the current faucet base/shared tip for the selected style, organizer, both FLAVOR collars, both metric-bore FLAVOR chips and back-top with its 4 mm flavor sockets. These use acquired filament; no filament purchase is established for unit 1. Dated print archives and physical acceptance records identify their exact articles; they are not a substitute for the current geometry.

## Green earth wire

One [MECCANIXITY green 16 AWG solid UL1007 wire coil](https://www.amazon.com/dp/B0FK5JHQW7), 25 ft, was ordered November 16 for $12.86 including estimated tax. The coil supplies the C14 inlet earth link and the carbonator vessel bond. Delivery is confirmed in the purchase ledger; the exact delivery date, final tax and completed payment remain unverified.

## Carbonator earth terminal

The vessel takes one closed M3 ring for solid 16 AWG. TE Connectivity 321885 is a candidate. TE specifies solid conductors for this uninsulated ring family and lists the 46447 hand tool. Mouser lists the ring in stock. [Terminal data](https://www.te.com/en/product-321885.html) · [TE crimp specifications](https://www.te.com/commerce/DocumentDelivery/DDEController?Action=srchrtrv&DocFormat=pdf&DocLang=English&DocNm=82011_0806_STRATO-THERM&DocType=Catalog+Section&PartCntxt=321885) · [Mouser](https://www.mouser.com/en/ProductDetail/TE-Connectivity/321885)

Crimp tooling and seating on the rim with the tooth washer are pending. [Rim attachment](../assembly/pressure-vessel.md#upper-rim-earth-bond)
