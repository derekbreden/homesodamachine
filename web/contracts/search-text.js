// Shared text normalization, tokenization, synonym expansion, scoring and match highlighting.

const SINGULAR_EXCEPTIONS = new Set([
  "lens", "acvus", "status", "axis", "chassis", "radius", "bus", "plus", "gas",
  "brass", "glass", "press", "pass", "cross", "boss", "series", "process",
  "access", "harness", "bypass", "stainless", "westbrass", "less", "mass",
  "class", "thickness", "clearance", "alias", "species", "shcs", "mains",
  "degas", "bias", "cmos", "bios", "electronics", "magnetics", "boltsandnuts",
  "onlinemetals",
]);

const SINGULAR_IRREGULARS = new Map([
  ["lenses", "lens"],
  ["aliases", "alias"],
]);

// Case, accents, subscripts, dimension crosses and inch quotes fold into plain ASCII tokens,
// while decimal numbers keep their point.
export function normalizeText(text) {
  return String(text ?? "")
    .normalize("NFKD")
    .toLowerCase()
    .replace(/\p{M}/gu, "")
    .replace(/×/g, " x ")
    .replace(/(\d)(?:["″”]|′′)/g, "$1 inch ")
    .replace(/(\d)\.(?=\d)/g, "$1\0")
    .replace(/[^a-z0-9\0]+/g, " ")
    .replace(/\0/g, ".")
    .trim();
}

export function singularize(word) {
  if (!/^[a-z]{4,}$/.test(word)) return word;
  if (SINGULAR_EXCEPTIONS.has(word)) return word;
  if (SINGULAR_IRREGULARS.has(word)) return SINGULAR_IRREGULARS.get(word);
  if (word.length >= 5 && /[bcdfghjklmnpqrstvwxyz]ies$/.test(word)) return word.slice(0, -3) + "y";
  if (/(?:ch|sh|x|z|ss)es$/.test(word)) return word.slice(0, -2);
  if (word.endsWith("s") && !/(?:ss|us|is|as)$/.test(word)) return word.slice(0, -1);
  return word;
}

// A text's normalized search words with digit/letter splits and singularization.
export function searchWords(text) {
  const normalized = normalizeText(text);
  if (!normalized) return [];
  return normalized
    .replace(/(\d)(?=[a-z])/g, "$1 ")
    .replace(/([a-z])(?=\d)/g, "$1 ")
    .split(" ")
    .filter(Boolean)
    .map(singularize);
}

// Engineering spellings the catalog and guides use interchangeably.
export const SEARCH_SYNONYMS = Object.freeze([
  ["earth", "ground"],
  ["zip tie", "cable tie"],
  ["ptfe", "teflon", "thread tape"],
  ["push to connect", "push connect", "push fit", "quick connect"],
  ["screw", "bolt"],
  ["r600a", "isobutane"],
  ["psu", "power supply"],
  ["o ring", "oring"],
  ["braze", "brazing", "silver solder"],
  ["jg", "john guest"],
  ["fws", "fresh water systems"],
  ["scs", "sendcutsend"],
  ["prv", "pressure relief valve", "relief valve"],
  ["pcb", "pcba", "circuit board", "control board"],
  ["soda", "carbonated water"],
  ["chiller", "cold core", "refrigeration"],
  ["battery", "coin cell", "cr2032"],
  ["wiring", "harness"],
  ["grip", "handhold"],
  ["backflow preventer", "asse 1022"],
  ["ethernet", "keystone"],
  ["sim", "simulation"],
  ["manual", "guide"],
  ["mto", "made to order"],
  ["ots", "off the shelf"],
  ["filament", "spool"],
]);

const SYNONYM_GROUPS = SEARCH_SYNONYMS.map((group) => group.map(searchWords));

const IS_ALPHA = /^[a-z]+$/;
const IS_DIGITS = /^\d+$/;

function joinedRunText(words, rawHasSlash = false) {
  if (words.length < 2) return "";
  const joined = words.join("");
  if (words.every((w) => IS_ALPHA.test(w))) return joined;
  if (!rawHasSlash && words.every((w) => IS_DIGITS.test(w)) && joined.length >= 4) return joined;
  return "";
}

// A query is a list of terms, each a list of alternative runs (literal first, then synonyms).
// Numbers never prefix-match, and single letters in multi-token runs stay exact.
export function searchTerms(query) {
  const rawTokens = String(query ?? "").trim().split(/\s+/).filter(Boolean);
  const typed = rawTokens
    .map((raw) => ({ raw, words: searchWords(raw), hasSlash: /\d\s*\/\s*\d/.test(raw) }))
    .filter((entry) => entry.words.length > 0);
  if (!typed.length) return [];

  const singleCharQuery = typed.length === 1 && typed[0].words.length === 1 && /^[a-z]$/.test(typed[0].words[0]);
  const phraseEnd = (start, run) => {
    for (let end = start, words = []; end < typed.length && words.length < run.length; end++) {
      words.push(...typed[end].words);
      if (words.length === run.length && words.every((word, i) => word === run[i])) return end;
    }
    return -1;
  };

  const terms = [];
  for (let start = 0; start < typed.length;) {
    let end = start, group = null, spelled = null;
    for (const spellings of SYNONYM_GROUPS) {
      for (const run of spellings) {
        const last = phraseEnd(start, run);
        if (last >= end && (!group || last > end)) {
          end = last;
          group = spellings;
          spelled = run;
        }
      }
    }
    const typing = end === typed.length - 1;
    const rawHasSlash = start === end && typed[start].hasSlash;
    const runs = group ? [spelled, ...group.filter((run) => run !== spelled)] : [typed[start].words];
    terms.push(runs.map((run, r) => {
      const mapped = run.map((word) => {
        const alpha = IS_ALPHA.test(word);
        const prefix = alpha && (
          word.length >= 3
          || (typing && run.length === 1 && word.length >= 2)
          || singleCharQuery
        );
        return { word, prefix };
      });
      mapped.synonym = r > 0;
      const joined = joinedRunText(run, r === 0 && rawHasSlash);
      if (joined) mapped.joined = joined;
      return mapped;
    }));
    start = end + 1;
  }
  return terms;
}

function joinedPairsForTerms(terms) {
  const pairs = [];
  for (let i = 0; i < terms.length - 1; i++) {
    const a = terms[i]?.[0];
    const b = terms[i + 1]?.[0];
    if (!a || !b || a.length !== 1 || b.length !== 1) continue;
    const w1 = a[0], w2 = b[0];
    if (IS_ALPHA.test(w1.word) && IS_ALPHA.test(w2.word)) {
      const joined = w1.word + w2.word;
      pairs.push({
        start: i,
        end: i + 1,
        span: 2,
        joined,
        alpha: true,
        prefix: joined.length >= 4 && Boolean(w2.prefix),
      });
      const c = terms[i + 2]?.[0];
      if (c && c.length === 1 && IS_ALPHA.test(c[0].word)) {
        const tri = joined + c[0].word;
        if (tri.length >= 6) {
          pairs.push({
            start: i,
            end: i + 2,
            span: 3,
            joined: tri,
            alpha: true,
            prefix: Boolean(c[0].prefix),
          });
        }
      }
    } else if (IS_DIGITS.test(w1.word) && IS_DIGITS.test(w2.word)) {
      const joined = w1.word + w2.word;
      if (joined.length >= 4) {
        pairs.push({ start: i, end: i + 1, span: 2, joined, alpha: false, prefix: false });
      }
    }
  }
  return pairs;
}

export function parseQuery(query) {
  const raw = String(query ?? "");
  const terms = searchTerms(raw);
  return {
    raw,
    norm: normalizeText(raw),
    terms,
    queryWords: searchWords(raw),
    joinedPairs: joinedPairsForTerms(terms),
  };
}

export function matchRun(run, words) {
  if (!run?.length || !words?.length) return null;
  const synonym = Boolean(run.synonym);
  const len = run.length;

  // 1. Exact contiguous run.
  for (let at = 0; at <= words.length - len; at++) {
    let ok = true;
    for (let i = 0; i < len; i++) {
      if (words[at + i] !== run[i].word) { ok = false; break; }
    }
    if (ok) return { kind: "exact", synonym };
  }

  // 2. Compound join in both directions.
  if (len >= 2 && run.joined) {
    const joined = run.joined;
    const allowPrefix = joined.length >= 4 && IS_ALPHA.test(joined) && Boolean(run[len - 1].prefix);
    let prefixHit = false;
    for (let at = 0; at < words.length; at++) {
      if (words[at] === joined) return { kind: "compound", synonym };
      if (allowPrefix && words[at].startsWith(joined)) prefixHit = true;
    }
    if (prefixHit) return { kind: "compound", synonym };
  } else if (len === 1 && run[0].word.length >= 2) {
    const target = run[0].word;
    const isAlpha = IS_ALPHA.test(target);
    const isLongDigits = IS_DIGITS.test(target) && target.length >= 4;
    if (isAlpha || isLongDigits) {
      const checkClass = isAlpha ? IS_ALPHA : IS_DIGITS;
      for (let at = 0; at < words.length - 1; at++) {
        if (checkClass.test(words[at]) && checkClass.test(words[at + 1]) && words[at] + words[at + 1] === target) {
          return { kind: "compound", synonym };
        }
        if (target.length >= 6 && at < words.length - 2
          && checkClass.test(words[at]) && checkClass.test(words[at + 1]) && checkClass.test(words[at + 2])
          && words[at] + words[at + 1] + words[at + 2] === target) {
          return { kind: "compound", synonym };
        }
      }
    }
  }

  // 3. Safe prefix contiguous run.
  for (let at = 0; at <= words.length - len; at++) {
    let ok = true;
    for (let i = 0; i < len; i++) {
      const { word, prefix } = run[i];
      const candidate = words[at + i];
      if (candidate !== word && !(prefix && candidate.startsWith(word))) { ok = false; break; }
    }
    if (ok) return { kind: "prefix", synonym };
  }

  return null;
}

const MATCH_RANK = { exact: 6, compound: 4, prefix: 2 };

export function matchTerm(term, words) {
  if (!term?.length || !words?.length) return null;
  let best = null, bestRank = -1;
  for (const run of term) {
    const m = matchRun(run, words);
    if (!m) continue;
    const rank = MATCH_RANK[m.kind] - (m.synonym ? 1 : 0);
    if (rank > bestRank) {
      bestRank = rank;
      best = { kind: m.kind, synonym: m.synonym, run };
      if (rank === 6) break;
    }
  }
  return best;
}

function matchJoinedPair(pair, words) {
  if (!words?.length) return null;
  let prefixHit = false;
  for (let i = 0; i < words.length; i++) {
    if (words[i] === pair.joined) return { kind: "compound", synonym: false };
    if (pair.prefix && words[i].startsWith(pair.joined)) prefixHit = true;
  }
  return prefixHit ? { kind: "prefix", synonym: false } : null;
}

export function termsMatch(terms, words) {
  if (!terms?.length || !words?.length) return false;
  if (terms.every((term) => matchTerm(term, words))) return true;
  const pairs = joinedPairsForTerms(terms);
  if (!pairs.length) return false;
  const T = terms.length;
  const reach = new Array(T + 1).fill(false);
  reach[0] = true;
  for (let pos = 0; pos < T; pos++) {
    if (!reach[pos]) continue;
    if (matchTerm(terms[pos], words)) reach[pos + 1] = true;
    for (const pair of pairs) {
      if (pair.start === pos && matchJoinedPair(pair, words)) reach[pair.end + 1] = true;
    }
  }
  return reach[T];
}

export function qualityScore(weight, kind, synonym = false) {
  const base = kind === "exact" ? weight + 2.5
    : kind === "compound" ? weight + 2.0
    : weight * 0.65;
  return synonym ? Math.max(weight * 0.15, base - 1.0) : base;
}

// Scores every query term (and space-separated compound pairs) across structured fields.
export function scoreFields(parsedOrQuery, fields) {
  const parsed = typeof parsedOrQuery === "string" ? parseQuery(parsedOrQuery) : parsedOrQuery;
  const terms = parsed?.terms;
  if (!terms?.length || !fields?.length) return { score: 0, exactTerms: 0, matchedFields: [] };

  const T = terms.length;
  const singleBest = new Array(T).fill(null);

  for (let i = 0; i < T; i++) {
    const term = terms[i];
    let best = null;
    for (const field of fields) {
      if (!field?.words?.length) continue;
      const m = matchTerm(term, field.words);
      if (!m) continue;
      const weight = field.weight ?? field.w ?? 1;
      const pts = qualityScore(weight, m.kind, m.synonym);
      const rank = MATCH_RANK[m.kind] - (m.synonym ? 1 : 0);
      if (!best || pts > best.pts || (pts === best.pts && (rank > best.rank || (rank === best.rank && weight > best.weight)))) {
        best = { pts, rank, weight, kind: m.kind, synonym: m.synonym, field, termIndex: i, span: 1 };
      }
    }
    singleBest[i] = best;
  }

  const pairs = parsed.joinedPairs || [];
  if (!pairs.length) {
    let score = 0, exactTerms = 0;
    const matchedFields = [];
    for (let i = 0; i < T; i++) {
      const b = singleBest[i];
      if (!b) return { score: 0, exactTerms: 0, matchedFields: [] };
      score += b.pts;
      if (b.kind === "exact") exactTerms++;
      matchedFields.push(b);
    }
    return { score, exactTerms, matchedFields };
  }

  const pairBest = pairs.map((pair) => {
    let best = null;
    for (const field of fields) {
      if (!field?.words?.length) continue;
      const m = matchJoinedPair(pair, field.words);
      if (!m) continue;
      const weight = field.weight ?? field.w ?? 1;
      const pts = pair.span * qualityScore(weight, m.kind, false);
      const rank = MATCH_RANK[m.kind];
      if (!best || pts > best.pts || (pts === best.pts && (rank > best.rank || (rank === best.rank && weight > best.weight)))) {
        best = { pts, rank, weight, kind: m.kind, synonym: false, field, termIndex: pair.start, span: pair.span };
      }
    }
    return best;
  });

  const dp = new Array(T + 1).fill(null);
  dp[0] = { score: 0, exactTerms: 0, matchedFields: [] };
  for (let pos = 0; pos < T; pos++) {
    const cur = dp[pos];
    if (!cur) continue;
    const s = singleBest[pos];
    if (s) {
      const nextScore = cur.score + s.pts;
      const nextExact = cur.exactTerms + (s.kind === "exact" ? 1 : 0);
      const prev = dp[pos + 1];
      if (!prev || nextScore > prev.score || (nextScore === prev.score && nextExact > prev.exactTerms)) {
        dp[pos + 1] = { score: nextScore, exactTerms: nextExact, matchedFields: [...cur.matchedFields, s] };
      }
    }
    for (let p = 0; p < pairs.length; p++) {
      const pair = pairs[p], pb = pairBest[p];
      if (!pb || pair.start !== pos) continue;
      const nextPos = pair.end + 1;
      const nextScore = cur.score + pb.pts;
      const nextExact = cur.exactTerms;
      const prev = dp[nextPos];
      if (!prev || nextScore > prev.score || (nextScore === prev.score && nextExact > prev.exactTerms)) {
        dp[nextPos] = { score: nextScore, exactTerms: nextExact, matchedFields: [...cur.matchedFields, pb] };
      }
    }
  }

  return dp[T] || { score: 0, exactTerms: 0, matchedFields: [] };
}

// Restricted Damerau-Levenshtein distance bounded by `max`.
export function editDistance(a, b, max = 2) {
  const m = a.length, n = b.length;
  if (Math.abs(m - n) > max) return max + 1;
  let prev2 = null;
  let prev = new Array(n + 1);
  for (let j = 0; j <= n; j++) prev[j] = j;
  for (let i = 1; i <= m; i++) {
    const cur = new Array(n + 1);
    cur[0] = i;
    let rowMin = i;
    for (let j = 1; j <= n; j++) {
      const cost = a[i - 1] === b[j - 1] ? 0 : 1;
      let val = Math.min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost);
      if (i > 1 && j > 1 && a[i - 1] === b[j - 2] && a[i - 2] === b[j - 1]) {
        val = Math.min(val, prev2[j - 2] + 1);
      }
      cur[j] = val;
      if (val < rowMin) rowMin = val;
    }
    if (rowMin > max) return max + 1;
    prev2 = prev;
    prev = cur;
  }
  return prev[n];
}

// Distance <= 1 for alphabetic words >= 4 chars; <= 2 for >= 8 chars sharing the opening letter.
export function nearbySpelling(a, b) {
  if (!/^[a-z]{4,}$/.test(a) || !/^[a-z]{4,}$/.test(b) || a === b) return false;
  const max = a.length >= 8 && b.length >= 8 && a[0] === b[0] ? 2 : 1;
  return editDistance(a, b, max) <= max;
}

// Canonical names put the object before variant suffixes. A supplier code can occupy the opening
// segment; its descriptive segment names the object instead.
export function objectName(description) {
  const segments = String(description || "").replace(/\([^)]*\)/g, "").split(/\s*·\s*/);
  return segments.find((segment) => /^[a-z]+$/i.test(segment.trim().split(/\s+/).at(-1))) || segments[0];
}

// The final noun names a compound's object; conjoined objects and assemblies keep their nouns.
export function objectSubjects(name) {
  return [...new Set(String(name || "").split(/\s+(?:and|&)\s+/i).flatMap((clause) => {
    const words = searchWords(clause);
    const last = words.at(-1);
    return last === "assembly" ? words.slice(-2) : words.slice(-1);
  }))];
}

export function sameWords(a, b) {
  return a.length === b.length && a.every((word, i) => word === b[i]);
}

// Tokenizes `text` while recording exact UTF-16 character spans for match highlighting.
function locateTokens(text) {
  const str = String(text ?? "");
  const chars = [];
  for (let i = 0; i < str.length;) {
    const cp = str.codePointAt(i);
    const next = i + (cp > 0xffff ? 2 : 1);
    const ch = str.slice(i, next);
    if (ch === "×") {
      chars.push({ ch: " ", start: i, end: i });
      chars.push({ ch: "x", start: i, end: next });
      chars.push({ ch: " ", start: next, end: next });
    } else if ((ch === "\"" || ch === "″" || ch === "”") && chars.length && /\d/.test(chars[chars.length - 1].ch)) {
      chars.push({ ch: " ", start: i, end: i });
      for (const c of "inch") chars.push({ ch: c, start: i, end: next });
      chars.push({ ch: " ", start: next, end: next });
    } else {
      const folded = ch.normalize("NFKD").toLowerCase().replace(/\p{M}/gu, "");
      if (!folded) {
        if (chars.length) chars[chars.length - 1].end = next;
      } else {
        for (const c of folded) chars.push({ ch: c, start: i, end: next });
      }
    }
    i = next;
  }

  // Group into raw alphanumeric/decimal tokens, splitting letter<->digit boundaries.
  const tokens = [];
  let cur = null;
  const flush = () => {
    if (!cur || !cur.chars.length) { cur = null; return; }
    const raw = cur.chars.map((c) => c.ch).join("");
    tokens.push({
      word: singularize(raw),
      raw,
      start: cur.chars[0].start,
      end: cur.chars[cur.chars.length - 1].end,
      charEnds: cur.chars.map((c) => c.end),
    });
    cur = null;
  };

  for (let k = 0; k < chars.length; k++) {
    const c = chars[k];
    const isAlpha = c.ch >= "a" && c.ch <= "z";
    const isDigit = c.ch >= "0" && c.ch <= "9";
    const isDecimalDot = c.ch === "."
      && cur && cur.kind === "num"
      && k + 1 < chars.length && chars[k + 1].ch >= "0" && chars[k + 1].ch <= "9";
    if (!isAlpha && !isDigit && !isDecimalDot) {
      flush();
      continue;
    }
    const kind = isAlpha ? "alpha" : "num";
    if (cur && cur.kind !== kind) flush();
    if (!cur) cur = { kind, chars: [] };
    cur.chars.push(c);
  }
  flush();
  return tokens;
}

function prefixEnd(token, prefixLen) {
  if (prefixLen >= token.charEnds.length) return token.end;
  return token.charEnds[Math.max(0, prefixLen - 1)];
}

// Sorted non-overlapping [start, end] spans in `text` matching `query` tokens or compounds.
export function highlightRanges(text, query) {
  const str = String(text ?? "");
  const rawQuery = String(query ?? "").trim();
  if (!str || !rawQuery) return [];

  const tokens = locateTokens(str);
  if (!tokens.length) return [];

  const spans = [];
  const addSpan = (start, end) => {
    if (start >= 0 && end > start && end <= str.length) spans.push([start, end]);
  };

  // Canonical HSM ID match (e.g. "HSM-42" highlights "HSM-0042").
  const hsm = rawQuery.match(/^hsm[-\s]*(\d+)$/i);
  if (hsm) {
    const canonical = "HSM-" + String(Number(hsm[1])).padStart(4, "0");
    const re = new RegExp(canonical.replace("-", "[-\\s]?"), "gi");
    let match;
    while ((match = re.exec(str))) addSpan(match.index, match.index + match[0].length);
  }

  const parsed = parseQuery(rawQuery);
  const words = tokens.map((t) => t.word);

  const collectRun = (run) => {
    let found = false;
    const len = run.length;
    // Exact or prefix contiguous runs.
    for (let at = 0; at <= tokens.length - len; at++) {
      let ok = true;
      for (let i = 0; i < len; i++) {
        const { word, prefix } = run[i];
        if (words[at + i] !== word && !(prefix && words[at + i].startsWith(word))) { ok = false; break; }
      }
      if (!ok) continue;
      found = true;
      const last = tokens[at + len - 1];
      const lastSpec = run[len - 1];
      const end = last.word === lastSpec.word ? last.end : prefixEnd(last, lastSpec.word.length);
      addSpan(tokens[at].start, end);
    }
    // Compound Direction A (multi-word run vs single token).
    if (len >= 2 && run.joined) {
      const joined = run.joined;
      const allowPrefix = joined.length >= 4 && IS_ALPHA.test(joined) && Boolean(run[len - 1].prefix);
      for (const tok of tokens) {
        if (tok.word === joined) { found = true; addSpan(tok.start, tok.end); }
        else if (allowPrefix && tok.word.startsWith(joined)) { found = true; addSpan(tok.start, prefixEnd(tok, joined.length)); }
      }
    }
    // Compound Direction B (single-word run vs adjacent tokens).
    if (len === 1 && run[0].word.length >= 2) {
      const target = run[0].word;
      const isAlpha = IS_ALPHA.test(target);
      const isLongDigits = IS_DIGITS.test(target) && target.length >= 4;
      if (isAlpha || isLongDigits) {
        const checkClass = isAlpha ? IS_ALPHA : IS_DIGITS;
        for (let at = 0; at < tokens.length - 1; at++) {
          if (checkClass.test(words[at]) && checkClass.test(words[at + 1]) && words[at] + words[at + 1] === target) {
            found = true;
            addSpan(tokens[at].start, tokens[at + 1].end);
          }
          if (target.length >= 6 && at < tokens.length - 2
            && checkClass.test(words[at]) && checkClass.test(words[at + 1]) && checkClass.test(words[at + 2])
            && words[at] + words[at + 1] + words[at + 2] === target) {
            found = true;
            addSpan(tokens[at].start, tokens[at + 2].end);
          }
        }
      }
    }
    return found;
  };

  for (const term of parsed.terms) {
    const literalMatched = collectRun(term[0]);
    if (!literalMatched) {
      for (let r = 1; r < term.length; r++) collectRun(term[r]);
    }
  }

  for (const pair of parsed.joinedPairs) {
    for (const tok of tokens) {
      if (tok.word === pair.joined) addSpan(tok.start, tok.end);
      else if (pair.prefix && tok.word.startsWith(pair.joined)) addSpan(tok.start, prefixEnd(tok, pair.joined.length));
    }
  }

  if (!spans.length) return [];
  spans.sort((a, b) => a[0] - b[0] || b[1] - a[1]);
  const merged = [spans[0]];
  for (let i = 1; i < spans.length; i++) {
    const [s, e] = spans[i];
    const last = merged[merged.length - 1];
    if (s <= last[1]) {
      if (e > last[1]) last[1] = e;
    } else {
      merged.push([s, e]);
    }
  }
  return merged;
}
