# Stock and physical work

[`stock.json`](stock.json) owns inventory facts and recorded physical work for
[Build from stock](https://homesodamachine.com/build) and the
[purchasing forecast](https://homesodamachine.com/cost#batch-forecast).
The material explorer reads the same build plan on its Stock tab.

## Definitions and evidence

The material catalog owns identities and assembly contents. The authored
physical quantities in [`bom.md`](bom.md) supply manufacturing inputs through
`web/lib/bom-lines.js` and `web/lib/material-stock.js`. Costing reads those same
BOM lines and material configurations; an input quantity does not depend on its
price. Unmeasured input quantities retain an explicit physical planning
allowance or remain unknown.

`resources` defines each stock identity's physical unit, material links (`materials`),
planning allowances, optional provisional reserve (`deducted`), optional reported
filament baseline (`reported`), and its link to the purchase ledger: either `match`
(source-column Amazon ASINs with `packSize` and optional `exclude`/`overrides`) or
explicit `purchases` (immutable `pur-…` purchase IDs with optional per-order quantity
or `packSize`). `web/lib/stock-ledger.js` derives opening `onHand`, `incoming`,
`asOf`, and `purchases.md` evidence links directly from
[`purchases.export.json`](purchases.export.json) and [`purchases.md`](purchases.md):
`ACQUIRED` and `REPLACEMENT` purchases add to `onHand`, `ON-ORDER` purchases add to
`incoming`, and `CANCELLED`, `RETURNED`, `REPLACED`, or `MISSING` purchases receive
no credit. Updating fulfillment in `purchases.md` and running `purchases --write`
updates stock availability and incoming balances with no edit to `stock.json`.

`printing` selects stock colors and filament mixes; `kits` states the outputs a
donor supplies together. These identities remain stable when their display names
or supplier offers change. Supplier offers and lot prices belong to
[`batch-forecast.json`](batch-forecast.json).
Reusable equipment is required across a batch and stays available after work.
Provisional purchasing reserves, such as an unmeasured wire-color allocation,
belong to the stock definition and shrink with the remaining physical demand.
Shared BOM-line allocations retain their estimated status.

Purchased quantities provide estimated starting balances where the usable remainder
is uncounted. Prototype consumption is not fully deducted. Counts replace those
estimates; recorded work continues to consume the resulting balance. Estimates
retain their purchase evidence and uncertainty. `purchaseReference` shows an
assortment total or similar purchased part for a still-unmatched input; that
reference receives no coverage credit. Inputs with no recorded quantity remain
unknown.
Incoming stock reduces duplicate purchasing and becomes available to build on
receipt. Completed parts and assemblies satisfy demand before their components
and manufacturing inputs are expanded. Each browsed plan starts from the same
balances and reserves nothing.

## Record physical activity

`node tools/stock.mjs plan <material>` prints a completion draft with its stable
identity and proposed inputs. Edit it to reflect the actual work. Save and publish
a completion, receipt or count with `node tools/stock.mjs record <event-file> --publish`.
The record fields are described below.

A completion starts with the listed inputs and ends with the completed output.
Prepared components are consumed as components; printing a component consumes
its manufacturing stock. Standard component quantities are prefilled. Adjust
them to the quantities actually used, remove unused inputs and add other stock
when the work requires it. Estimated usage remains marked until measured.
Record hands-on minutes when known and describe preparation or rework in the note.
Equipment waits belong to machine time.

Recording saves the consumed inputs, completed stock and measured effort in the
same ledger entry. The site adopts the ledger through its normal deployment.
`node tools/stock.mjs publish` retries publication of a saved record.

Receipts add received stock and reduce incoming quantities. Counts establish
observed on-hand stock and can correct an estimated balance. Use the actual
finish for finish-dependent parts; common components share a balance across
faucet finishes. A purchased material and its supplier stock use the same balance.

## Record structure

`events` holds activity in posting order. Each entry has a stable `id`, `kind`,
`occurredAt`, `recordedAt`, `note` and evidence `sources`.

A `completion` has an `output` with material, quantity and applicable finish;
`inputs` with material or resource, quantity and unit; and nullable
`attendedMinutes`. Its quantities are stored with the work, so a later design
edit does not recalculate past consumption. A `receipt` or `count` identifies
the material or resource and quantity. A count may also establish `incoming`
and `reserved` quantities. The occurrence date describes the physical activity;
posting order determines the current balance.

Measured completion work appears beside the labor allocated to the same scope.
Component work already recorded separately is excluded from that completion's
timing. The complete-unit cost and full-batch labor benchmark retain their
planning meaning.

Recorded consumption beyond an estimated balance remains visible and calls for
a physical count. Consumption from an unknown balance does not invent a remainder.
The ledger writer serializes concurrent entries and replaces the file atomically.
The lock serves stock recording and adds nothing to CAD or normal builds.

Stock quantities establish material availability. Fabrication methods, fit and
physical qualification remain in the relevant part and assembly records.
