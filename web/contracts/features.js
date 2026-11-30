// Construction identities select existing triangle ranges in browsers and geometry tools.
import { normalizeText, parseQuery, scoreFields, searchWords } from "./search-text.js";

export const featureKey = (body, id) => `${body}::${id}`;
export function splitFeatureKey(value) {
  const at = String(value || "").lastIndexOf("::");
  return at < 0 ? null : { body: value.slice(0, at), id: value.slice(at + 2) };
}
export const instanceBody = (name) => String(name || "").replace(/\/\d+$/, "");
export function instanceLabel(name) {
  const roles = { "wago-h": "Mains live Wago", "wago-g": "Mains earth Wago", "wago-n": "Mains neutral Wago" };
  const leaf = instanceBody(name).split("/").at(-1);
  if (roles[leaf]) return roles[leaf];
  const valve = leaf.match(/^valve-v-([a-z])$/i) || leaf.match(/^v([a-z])-solenoid$/i);
  if (valve) return `V-${valve[1].toUpperCase()} valve`;
  const tee = leaf.match(/^tee-y-([a-z])$/i);
  if (tee) return `Y-${tee[1].toUpperCase()} tee`;
  return leaf.replace(/[-_]+/g, " ").replace(/^./, s => s.toUpperCase());
}

export function validFeatures(features, triangles) {
  return Array.isArray(features) ? features.filter(f => f && typeof f.id === "string" && f.id
    && typeof f.label === "string" && Array.isArray(f.triangles) && f.triangles.length
    && f.triangles.every((r, i, ranges) => Array.isArray(r) && r.length === 2 && r.every(Number.isSafeInteger)
      && r[0] >= 0 && r[0] <= r[1] && r[1] < triangles
      && (!i || ranges[i - 1][1] < r[0]))) : [];
}

export function containsTriangle(feature, triangle) {
  let lo = 0, hi = feature.triangles.length;
  while (lo < hi) {
    const mid = (lo + hi) >>> 1;
    if (feature.triangles[mid][1] < triangle) lo = mid + 1;
    else hi = mid;
  }
  return lo < feature.triangles.length && feature.triangles[lo][0] <= triangle;
}

export function featureIndices(indices, feature) {
  const count = feature.triangles.reduce((n, [a, b]) => n + (b - a + 1) * 3, 0);
  const result = new Uint32Array(count);
  let offset = 0;
  for (const [a, b] of feature.triangles) {
    const chunk = indices.subarray(a * 3, (b + 1) * 3);
    result.set(chunk, offset); offset += chunk.length;
  }
  return result;
}

function featureFields(feature) {
  const fields = [];
  const push = (field, weight, text) => {
    if (!text) return;
    const words = searchWords(text);
    if (words.length) fields.push({ field, weight, words, text });
  };
  push("label", 10, feature.label);
  push("id", 8, feature.id);
  push("key", 8, feature.key);
  const relatedLabels = new Set([
    ...(feature.relatedLabels || []),
    ...(feature.related || []).map(instanceLabel),
  ]);
  for (const label of relatedLabels) push("relatedLabel", 6, label);
  for (const raw of feature.related || []) push("related", 5, raw);
  if (feature.body) {
    push("bodyLabel", 2, instanceLabel(feature.body));
    push("body", 2, feature.body);
  }
  return fields;
}

export function matchFeatures(query, features, options = {}) {
  void options;
  if (!Array.isArray(features) || !features.length) return [];
  const cleaned = String(query ?? "").replace(/^\s*feature\s*:\s*/i, "").trim();
  const needle = normalizeText(cleaned);
  if (!needle) return [];
  const exact = features.filter((f) => [f.key, f.id, f.label].some((s) => s && normalizeText(s) === needle));
  if (exact.length) return exact;
  const parsed = parseQuery(cleaned);
  if (!parsed.terms.length) return [];
  const hits = [];
  for (const feature of features) {
    const result = scoreFields(parsed, featureFields(feature));
    if (result.score > 0) hits.push({ feature, score: result.score });
  }
  hits.sort((a, b) => b.score - a.score
    || (a.feature.label || "").localeCompare(b.feature.label || "")
    || (a.feature.key || "").localeCompare(b.feature.key || ""));
  return hits.map((hit) => hit.feature);
}

export function objectFeatures(node, object) {
  return (node.entries || []).flatMap((entry, i) => (object.meshes?.[i]?.features || []).map(feature => ({
    ...feature, body: instanceBody(entry.name), key: featureKey(instanceBody(entry.name), feature.id),
    transform: node.transform || null, asset: node.asset, source_model: node.source || null,
  })));
}
