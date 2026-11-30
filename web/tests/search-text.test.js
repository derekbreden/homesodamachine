// Unit tests for shared search text processing, feature matching, instance lookup and unified site search.
import { test } from "node:test";
import assert from "node:assert/strict";
import {
  normalizeText, singularize, searchWords, SEARCH_SYNONYMS,
  searchTerms, parseQuery, matchRun, matchTerm, termsMatch,
  scoreFields, nearbySpelling, highlightRanges,
} from "../contracts/search-text.js";
import { instanceLabel, matchFeatures } from "../contracts/features.js";
import { searchCatalog } from "../contracts/materials.js";
import { allInstancesInScene, placementLabelForBody } from "../contracts/material-instances.js";
import {
  SEARCH_CATEGORIES, SEARCH_CATEGORY_BY_ID, categoryForType,
  prepareSearchIndex, searchSite,
} from "../contracts/search.js";

test("normalizeText folds case, accents, subscripts, crosses, inch quotes and keeps decimals", () => {
  assert.equal(normalizeText("CO₂"), "co2");
  assert.equal(normalizeText("Café 24°"), "cafe 24");
  assert.equal(normalizeText("M5×12"), "m5 x 12");
  assert.equal(normalizeText('1/4"'), "1 4 inch");
  assert.equal(normalizeText('5"'), "5 inch");
  assert.equal(normalizeText("1.47″ display"), "1.47 inch display");
  assert.equal(normalizeText("4.3 mm · 5.7 mm"), "4.3 mm 5.7 mm");
  assert.equal(normalizeText("foo.bar"), "foo bar");
  assert.equal(normalizeText('"quoted"'), "quoted");
});

test("singularize reduces real plurals while keeping singular engineering words intact", () => {
  const plurals = [
    ["assemblies", "assembly"], ["batteries", "battery"], ["bodies", "body"],
    ["supplies", "supply"], ["accessories", "accessory"], ["cavities", "cavity"],
    ["boxes", "box"], ["switches", "switch"], ["harnesses", "harness"],
    ["inches", "inch"], ["bosses", "boss"], ["recesses", "recess"],
    ["valves", "valve"], ["wagos", "wago"], ["hoses", "hose"],
    ["chases", "chase"], ["cases", "case"], ["fuses", "fuse"],
    ["tees", "tee"], ["screws", "screw"], ["grips", "grip"],
    ["clearances", "clearance"], ["lenses", "lens"], ["aliases", "alias"],
  ];
  for (const [plural, singular] of plurals) {
    assert.equal(singularize(plural), singular, plural);
  }
  const intact = [
    "lens", "acvus", "status", "axis", "chassis", "radius", "bus", "plus", "gas",
    "brass", "glass", "press", "pass", "cross", "boss", "series", "process",
    "access", "harness", "bypass", "stainless", "westbrass", "less", "mass",
    "class", "thickness", "clearance", "alias", "mains", "shcs", "degas",
  ];
  for (const word of intact) {
    assert.equal(singularize(word), word, word);
  }
  assert.deepEqual(searchWords("16awg M5×12 CO₂ 4.3mm"), ["16", "awg", "m", "5", "x", "12", "co", "2", "4.3", "mm"]);
  assert.ok(SEARCH_SYNONYMS.length >= 26);
});

test("compound matching bridges split and joined tokens in both directions", () => {
  assert.ok(termsMatch(searchTerms("vk"), searchWords("V-K valve")));
  assert.ok(termsMatch(searchTerms("v-k"), searchWords("vk-solenoid")));
  assert.ok(termsMatch(searchTerms("v k"), searchWords("vk-solenoid")));
  assert.ok(termsMatch(searchTerms("petgf"), searchWords("PET-GF filament")));
  assert.ok(termsMatch(searchTerms("pet-gf"), searchWords("petgf")));
  assert.ok(termsMatch(searchTerms("end cap"), searchWords("Carbonator endcap")));
  assert.ok(termsMatch(searchTerms("endcap"), searchWords("Carbonator end cap")));
  assert.ok(termsMatch(searchTerms("221413"), searchWords("WAGO 221-413 lever connector")));
  assert.ok(termsMatch(searchTerms("221-413"), searchWords("WAGO 221413 lever connector")));
  assert.ok(termsMatch(searchTerms("221 413"), searchWords("WAGO 221413")));
  assert.ok(termsMatch(searchTerms("oring"), searchWords("TPU o-ring")));
  assert.ok(termsMatch(searchTerms("o-ring"), searchWords("oring")));
  assert.ok(termsMatch(searchTerms("meanwell"), searchWords("Mean Well IRM-90-12ST")));
  assert.ok(termsMatch(searchTerms("sendcutsend"), searchWords("Send Cut Send plate")));
  assert.ok(termsMatch(searchTerms("send cut send"), searchWords("SendCutSend plate")));
});

test("safe prefix rules prevent bogus numeric and single-letter expansions", () => {
  assert.equal(termsMatch(searchTerms("v-d"), searchWords("12 V diaphragm water pump")), false);
  assert.equal(termsMatch(searchTerms("v-f"), searchWords("24 V fan")), false);
  assert.equal(termsMatch(searchTerms("j1"), searchWords("J10 connector")), false);
  assert.equal(termsMatch(searchTerms("j1"), searchWords("J13 harness")), false);
  assert.equal(termsMatch(searchTerms("1/4"), searchWords("c14-inlet")), false);
  assert.equal(termsMatch(searchTerms("1 4"), searchWords("c14-inlet")), false);
  assert.equal(termsMatch(searchTerms("14"), searchWords("1/4 inch LLDPE")), false);
  assert.equal(termsMatch(searchTerms("wago-h"), searchWords("wago-g Mains earth Wago")), false);
  assert.equal(termsMatch(searchTerms("o-ring"), searchWords("wiring-junction-pump-positive-well")), false);
  assert.equal(termsMatch(searchTerms("CO₂"), searchWords("Cold core condenser connector")), false);

  // Single-letter full query still prefix-matches; multi-token single letter stays exact.
  assert.equal(termsMatch(searchTerms("v"), searchWords("valve")), true);
  assert.equal(termsMatch(searchTerms("valve v"), searchWords("valve ventilation")), false);
  assert.equal(termsMatch(searchTerms("valve v"), searchWords("V-A valve")), true);

  // Exact beats compound beats prefix; literal beats synonym.
  const exactScore = scoreFields(parseQuery("asse"), [{ weight: 10, words: searchWords("ASSE 1022") }]).score;
  const prefixScore = scoreFields(parseQuery("asse"), [{ weight: 10, words: searchWords("Back top assembly") }]).score;
  assert.equal(exactScore, 12.5);
  assert.equal(prefixScore, 6.5);
  assert.ok(exactScore > prefixScore);

  const literalScore = scoreFields(parseQuery("battery"), [{ weight: 10, words: searchWords("RTC battery") }]).score;
  const synScore = scoreFields(parseQuery("battery"), [{ weight: 10, words: searchWords("CR2032 coin cell") }]).score;
  assert.ok(literalScore > synScore);

  const exactRun = matchRun(searchTerms("v-k")[0][0], searchWords("V-K valve"));
  const compoundRun = matchRun(searchTerms("v-k")[0][0], searchWords("vk-solenoid"));
  assert.equal(exactRun.kind, "exact");
  assert.equal(compoundRun.kind, "compound");
  assert.equal(matchTerm(searchTerms("jg")[0], searchWords("John Guest elbow")).synonym, true);
});

test("materials search keeps fields isolated and ignores model directories", () => {
  const catalog = {
    materials: [
      {
        id: "HSM-0901",
        description: "250 V thermal fuse",
        kind: "purchased",
        aliases: ["B012345678"],
        models: [{ file: "printed-parts/reference/fuse-holder.step" }],
      },
      {
        id: "HSM-0902",
        description: "Beduan 12 V solenoid valve",
        kind: "purchased",
      },
      {
        id: "HSM-0900",
        description: "Test assembly",
        kind: "assembly",
        bom: { items: [{ material: "HSM-0902", quantity: 1, bodies: ["valve-v-b"] }] },
      },
    ],
    costs: {
      direct: {
        "HSM-0901": {
          usd: 5,
          elements: [{ kind: "price", label: "250 V fuse", href: "https://www.amazon.com/dp/B099999999" }],
        },
      },
    },
  };
  const vb = searchCatalog(catalog, "v-b");
  assert.deepEqual(vb.map((h) => h.material.id), ["HSM-0902"]);
  assert.equal(searchCatalog(catalog, "printed").length, 0);
  assert.equal(searchCatalog(catalog, "reference").length, 0);
  assert.equal(searchCatalog(catalog, "fuse holder")[0].material.id, "HSM-0901");
  assert.equal(searchCatalog(catalog, "B099999999")[0].material.id, "HSM-0901");
});

test("instanceLabel and matchFeatures avoid cross-token false positives", () => {
  assert.equal(instanceLabel("valve-v-b"), "V-B valve");
  assert.equal(instanceLabel("vk-solenoid"), "V-K valve");
  assert.equal(instanceLabel("tee-y-a"), "Y-A tee");
  assert.equal(instanceLabel("wago-h"), "Mains live Wago");

  const features = [
    { key: "enclosure-back-top::rear-valve-seats", body: "enclosure-back-top", id: "rear-valve-seats", label: "Rear valve mounting seats", related: ["valve-v-a", "vk-solenoid"] },
    { key: "enclosure-back-top::vent-chase", body: "enclosure-back-top", id: "vent-chase", label: "Pressure relief vent chase" },
    { key: "enclosure-back-top::wago-h-well", body: "enclosure-back-top", id: "wago-h-well", label: "wago-h connector well", related: ["wago-h"] },
    { key: "enclosure-back-top::wago-g-well", body: "enclosure-back-top", id: "wago-g-well", label: "wago-g connector well", related: ["wago-g"] },
    { key: "enclosure-back-top::wiring-junction-pump-positive-well", body: "enclosure-back-top", id: "wiring-junction-pump-positive-well", label: "wiring-junction-pump-positive connector well", related: ["wiring-junction-pump-positive"] },
    { key: "enclosure-back-top::power-inlet-mount", body: "enclosure-back-top", id: "power-inlet-mount", label: "Power inlet mount and tunnel", related: ["c14-inlet"] },
    { key: "enclosure-front-bottom::condenser-vents", body: "enclosure-front-bottom", id: "condenser-vents", label: "Condenser ventilation openings", related: ["condenser+fan"] },
    { key: "enclosure-back-bottom::west-handhold", body: "enclosure-back-bottom", id: "west-handhold", label: "west lifting handhold" },
  ];

  assert.deepEqual(matchFeatures("v-k", features).map((f) => f.id), ["rear-valve-seats"]);
  assert.deepEqual(matchFeatures("vk", features).map((f) => f.id), ["rear-valve-seats"]);
  assert.deepEqual(matchFeatures("wago-h", features).map((f) => f.id), ["wago-h-well"]);
  assert.deepEqual(matchFeatures("o-ring", features), []);
  assert.deepEqual(matchFeatures("CO₂", features), []);
  assert.deepEqual(matchFeatures("1/4", features), []);
  assert.deepEqual(matchFeatures("mains live", features).map((f) => f.id), ["wago-h-well"]);
  assert.deepEqual(matchFeatures("west grip", features).map((f) => f.id), ["west-handhold"]);

  const enriched = [{ key: "body::seat", body: "body", id: "seat", label: "Seat", relatedLabels: ["Flavor A pump"] }];
  assert.deepEqual(matchFeatures("flavor a pump", enriched).map((f) => f.id), ["seat"]);
});

test("nearbySpelling catches 1-edit short typos and 2-edit long typos with same initial", () => {
  assert.equal(nearbySpelling("pisko", "pisco"), true);
  assert.equal(nearbySpelling("vavle", "valve"), true);
  assert.equal(nearbySpelling("solenod", "solenoid"), true);
  assert.equal(nearbySpelling("soloniod", "solenoid"), true);
  assert.equal(nearbySpelling("refrigerater", "refrigerator"), true);
  assert.equal(nearbySpelling("refridgerater", "refrigerator"), true);

  assert.equal(nearbySpelling("pisco", "pisco"), false);
  assert.equal(nearbySpelling("pizko", "pisco"), false);
  assert.equal(nearbySpelling("xoleniod", "solenoid"), false);
  assert.equal(nearbySpelling("reservoir", "regulator"), false);
  assert.equal(nearbySpelling("abc", "abd"), false);
});

test("highlightRanges maps Unicode, hyphenated codes, compounds and synonyms accurately", () => {
  const slice = (text, query) => highlightRanges(text, query).map(([s, e]) => text.slice(s, e));

  assert.deepEqual(slice("V-K valve", "vk"), ["V-K"]);
  assert.deepEqual(slice("vk-solenoid", "v-k"), ["vk"]);
  assert.deepEqual(slice("PISCO preset · CO₂ secondary", "co2"), ["CO₂"]);
  assert.deepEqual(slice("Carbonator endcap", "end cap"), ["endcap"]);
  assert.deepEqual(slice("Carbonator end cap", "endcap"), ["end cap"]);
  assert.deepEqual(slice('Beduan 1/4" solenoid valves', '1/4" valves'), ['1/4"', "valves"]);
  assert.deepEqual(slice("Regulator housing", "reg"), ["Reg"]);
  assert.deepEqual(slice("west lifting handhold", "grip"), ["handhold"]);
  assert.deepEqual(slice("Part HSM-0042 solenoid", "HSM-42"), ["HSM-0042"]);
  assert.deepEqual(slice("Café M5×12 screw", "cafe m5x12"), ["Café", "M5×12"]);
  assert.deepEqual(highlightRanges("", "valve"), []);
  assert.deepEqual(highlightRanges("valve", ""), []);
});

test("allInstancesInScene and placementLabelForBody resolve authored and nested placements", () => {
  const catalog = {
    materials: [
      { id: "valve", description: "Solenoid valve", kind: "purchased" },
      { id: "relay", description: "Relay module", kind: "purchased" },
      {
        id: "sub",
        description: "Rear panel",
        kind: "assembly",
        bom: {
          items: [
            {
              material: "valve",
              quantity: 2,
              placements: [
                { label: "V-A valve", bodies: ["valve-v-a"] },
                { label: "V-K valve", bodies: ["vk-solenoid"] },
              ],
            },
            { material: "relay", quantity: 2, bodies: ["relay-1", "relay-2"] },
          ],
        },
      },
      {
        id: "root",
        description: "Machine",
        kind: "assembly",
        bom: { items: [{ material: "sub", quantity: 1, prefix: "rear/" }] },
      },
    ],
  };
  const names = ["rear/valve-v-a/1", "rear/vk-solenoid", "rear/relay-1", "rear/relay-2"];
  const all = allInstancesInScene(catalog, "root", names);
  assert.equal(all.length, 4);
  assert.ok(all.every((inst) => inst.assembly === "root" && inst.material !== "sub"));
  const vk = all.find((inst) => inst.name === "rear/vk-solenoid");
  assert.equal(vk.label, "V-K valve");
  assert.equal(vk.authored, true);
  assert.equal(vk.material, "valve");
  const r1 = all.find((inst) => inst.name === "rear/relay-1");
  assert.equal(r1.label, "Relay 1");
  assert.equal(r1.authored, false);

  assert.equal(placementLabelForBody(catalog, "root", "rear/vk-solenoid", names), "V-K valve");
  assert.equal(placementLabelForBody(catalog, "root", "rear/valve-v-a/1", names), "V-A valve");
  assert.equal(placementLabelForBody(catalog, "root", "rear/relay-1", names), null);
  assert.equal(placementLabelForBody(catalog, "root", "unknown"), null);
});

test("searchSite ranks exact IDs, feature keys, categories, context boosts and suggestions", () => {
  assert.equal(SEARCH_CATEGORY_BY_ID.parts.label, "Parts");
  assert.equal(categoryForType("material"), "parts");
  assert.equal(categoryForType("drawing"), "guides");
  assert.equal(categoryForType("sim"), "sims");
  assert.equal(SEARCH_CATEGORIES.length, 10);

  const index = {
    version: 1,
    builtAt: "2026-11-29T00:00:00Z",
    items: [
      {
        uid: "material:HSM-0004",
        type: "material",
        category: "parts",
        badge: "Part",
        title: "Carbonator vessel",
        subtitle: "HSM-0004",
        href: "/parts#material:HSM-0004",
        materialId: "HSM-0004",
        fields: [
          { k: "title", w: 10, t: "Carbonator vessel" },
          { k: "id", w: 10, t: "HSM-0004" },
        ],
      },
      {
        uid: "material:HSM-0042",
        type: "material",
        category: "parts",
        badge: "Part",
        title: "Beduan 12 V solenoid valve",
        subtitle: "HSM-0042 · Purchased",
        href: "/parts#material:HSM-0042",
        materialId: "HSM-0042",
        fields: [
          { k: "title", w: 10, t: "Beduan 12 V solenoid valve" },
          { k: "id", w: 10, t: "HSM-0042" },
          { k: "placement", w: 7, t: "V-K valve", label: "Installed as" },
        ],
      },
      {
        uid: "drawing:HSM-0042",
        type: "drawing",
        category: "guides",
        badge: "Drawing",
        title: "Solenoid valve drawing",
        subtitle: "HSM-0042",
        href: "/parts#material:HSM-0042?view=drawing",
        materialId: "HSM-0042",
        fields: [{ k: "title", w: 10, t: "Solenoid valve drawing" }],
      },
      {
        uid: "location:HSM-0001:vk-solenoid",
        type: "location",
        category: "locations",
        badge: "Location",
        title: "V-K valve",
        subtitle: "Beduan 12 V solenoid valve · Soda machine",
        href: "/parts#material:HSM-0001?instance=vk-solenoid",
        materialId: "HSM-0042",
        assemblyId: "HSM-0001",
        file: "manifold-layout/enclosure-assembly.step",
        instance: "vk-solenoid",
        authored: true,
        fields: [
          { k: "title", w: 10, t: "V-K valve" },
          { k: "designator", w: 10, t: "V-K", exactBoost: 40 },
          { k: "instance", w: 6, t: "vk-solenoid", label: "Body" },
        ],
      },
      {
        uid: "location:HSM-0001:psu-screw-2",
        type: "location",
        category: "locations",
        badge: "Location",
        title: "Psu screw 2",
        subtitle: "M3 × 12 socket-head screw",
        href: "/parts#material:HSM-0001?instance=psu-screw-2",
        assemblyId: "HSM-0001",
        genericCopy: true,
        fields: [{ k: "title", w: 10, t: "Psu screw 2" }],
      },
      {
        uid: "material:HSM-0140",
        type: "material",
        category: "parts",
        badge: "Part",
        title: "M3 × 12 socket-head screw",
        subtitle: "HSM-0140",
        href: "/parts#material:HSM-0140",
        materialId: "HSM-0140",
        fields: [{ k: "title", w: 10, t: "M3 × 12 socket-head screw" }],
      },
      {
        uid: "feature:enclosure-back-bottom::west-handhold",
        type: "feature",
        category: "features",
        badge: "Feature",
        title: "west lifting handhold",
        subtitle: "Feature of Enclosure back bottom",
        href: "/parts#step:enclosure#west-handhold",
        assemblyId: "HSM-0001",
        file: "manifold-layout/enclosure-assembly.step",
        featureKey: "enclosure-back-bottom::west-handhold",
        fields: [
          { k: "title", w: 10, t: "west lifting handhold" },
          { k: "key", w: 8, t: "enclosure-back-bottom::west-handhold" },
        ],
      },
      {
        uid: "feature:other::west-handhold",
        type: "feature",
        category: "features",
        badge: "Feature",
        title: "west lifting handhold",
        subtitle: "Feature of Other",
        href: "/parts#step:other#west-handhold",
        assemblyId: "HSM-0002",
        file: "other.step",
        featureKey: "other::west-handhold",
        fields: [{ k: "title", w: 10, t: "west lifting handhold" }],
      },
      {
        uid: "change:watershed",
        type: "change",
        category: "changes",
        badge: "Change",
        title: "Add watershed eaves to solenoid cover",
        subtitle: "2026-11-29",
        href: "/changes#watershed",
        date: "2026-11-29",
        fields: [{ k: "title", w: 10, t: "Add watershed eaves to solenoid cover" }],
      },
      {
        uid: "material:HSM-0451",
        type: "material",
        category: "parts",
        badge: "Part",
        title: "Flavor-water regulator snap cap · PET-GF",
        subtitle: "HSM-0451",
        href: "/parts#material:HSM-0451",
        materialId: "HSM-0451",
        fields: [{ k: "title", w: 10, t: "Flavor-water regulator snap cap · PET-GF" }],
      },
    ],
  };

  // Memoization check.
  assert.equal(prepareSearchIndex(index), prepareSearchIndex(index));

  // Exact HSM-0042 puts material #1, includes drawing (not location), and exactIdOnly isolates material.
  const exactId = searchSite(index, "HSM-0042");
  assert.equal(exactId.match, "exact");
  assert.deepEqual(exactId.hits.map((h) => h.item.uid), ["material:HSM-0042", "drawing:HSM-0042"]);
  assert.equal(exactId.counts.parts, 1);
  assert.equal(exactId.counts.guides, 1);
  assert.equal(exactId.counts.locations, 0);
  const idOnly = searchSite(index, "HSM-0042", { exactIdOnly: true });
  assert.deepEqual(idOnly.hits.map((h) => h.item.uid), ["material:HSM-0042"]);

  // Leading-zero prefix HSM-004 puts HSM-0004 first, then HSM-0042.
  const prefixId = searchSite(index, "HSM-004");
  assert.deepEqual(prefixId.hits.map((h) => h.item.uid), ["material:HSM-0004", "material:HSM-0042"]);

  // Exact feature key wins immediately.
  const feat = searchSite(index, "feature: enclosure-back-bottom::west-handhold");
  assert.deepEqual(feat.hits.map((h) => h.item.uid), ["feature:enclosure-back-bottom::west-handhold"]);

  // Designator exactBoost puts V-K valve location #1; material shows matchedOn provenance.
  const vk = searchSite(index, "vk");
  assert.equal(vk.hits[0].item.uid, "location:HSM-0001:vk-solenoid");
  const matVk = vk.hits.find((h) => h.item.uid === "material:HSM-0042");
  assert.deepEqual(matVk.matchedOn, { label: "Installed as", text: "V-K valve" });

  // Category counts computed before category filter & limit.
  const solenoidAll = searchSite(index, "solenoid");
  assert.equal(solenoidAll.counts.parts, 1);
  assert.equal(solenoidAll.counts.guides, 1);
  assert.equal(solenoidAll.counts.locations, 1);
  assert.equal(solenoidAll.counts.changes, 1);
  assert.equal(solenoidAll.counts.all, 4);
  const solenoidParts = searchSite(index, "solenoid", { category: "parts" });
  assert.equal(solenoidParts.total, 1);
  assert.equal(solenoidParts.counts.all, 4);
  assert.equal(solenoidParts.counts.changes, 1);
  assert.deepEqual(solenoidParts.hits.map((h) => h.item.uid), ["material:HSM-0042"]);

  // Live part beats historical change on "solenoid", while "watershed" finds the change #1.
  assert.equal(solenoidAll.hits[0].item.uid, "material:HSM-0042");
  assert.equal(searchSite(index, "watershed").hits[0].item.uid, "change:watershed");

  // genericCopy demotes "Psu screw 2" below the screw part on "screw", waived on "psu screw 2".
  const screw = searchSite(index, "screw");
  assert.equal(screw.hits[0].item.uid, "material:HSM-0140");
  assert.equal(searchSite(index, "psu screw 2").hits[0].item.uid, "location:HSM-0001:psu-screw-2");

  // Context boost promotes the active assembly's feature.
  const gripActive2 = searchSite(index, "west grip", { activeAssembly: "HSM-0002" });
  assert.equal(gripActive2.hits[0].item.uid, "feature:other::west-handhold");
  const gripActive1 = searchSite(index, "west grip", { activeFile: "manifold-layout/enclosure-assembly.step" });
  assert.equal(gripActive1.hits[0].item.uid, "feature:enclosure-back-bottom::west-handhold");

  // Suggestions handle multi-word typos and single unmatched terms.
  const typo = searchSite(index, "soloniod vavle");
  assert.equal(typo.match, "suggestion");
  assert.equal(typo.hits[0].item.uid, "material:HSM-0042");
  assert.deepEqual(typo.hits[0].corrections, [
    { from: "soloniod", to: "solenoid" },
    { from: "vavle", to: "valve" },
  ]);

  const unmatched = searchSite(index, "water reservoir snap");
  assert.equal(unmatched.match, "suggestion");
  assert.equal(unmatched.hits[0].item.uid, "material:HSM-0451");
  assert.deepEqual(unmatched.hits[0].unmatched, ["reservoir"]);
  assert.deepEqual(unmatched.hits[0].corrections, []);
});
