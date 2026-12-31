// Whisper-light, infinitely scrollable Join broadcast trail past the bottom of
// non-viewer Home Soda Machine pages, reading live from https://truce.net.
(function (w, d) {
  "use strict";
  if (w.__truceJoins || w.top !== w || !w.fetch || !w.IntersectionObserver) return;
  w.__truceJoins = 1;

  const ORIGIN = "https://truce.net";

  function formatPlace(j) {
    if (j.app) return "In the " + j.app;
    return j.place || "Place not known";
  }

  function formatTime(iso) {
    if (!iso) return { text: "", title: "" };
    const dt = new Date(iso);
    if (Number.isNaN(dt.getTime())) return { text: "", title: "" };
    const opts = { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" };
    if (dt.getFullYear() !== new Date().getFullYear()) opts.year = "numeric";
    return {
      text: dt.toLocaleString(undefined, opts),
      title: dt.toLocaleString(undefined, { dateStyle: "full", timeStyle: "short" }),
    };
  }

  function mount() {
    if (d.querySelector("[data-truce-joins]")) return;
    const footer = d.querySelector("footer.home-support-footer") || d.querySelector("footer.site-footer");
    if (!footer) return;

    const guard = d.createElement("style");
    guard.textContent = "@media print{[data-truce-joins]{display:none!important}}";
    (d.head || d.documentElement).appendChild(guard);

    const hostEl = d.createElement("aside");
    hostEl.setAttribute("data-truce-joins", "");
    hostEl.setAttribute("aria-label", "Recent Truce joins");
    hostEl.style.display = "block";
    hostEl.style.width = "100%";
    hostEl.style.color = "inherit";
    footer.appendChild(hostEl);

    const root = hostEl.attachShadow ? hostEl.attachShadow({ mode: "open" }) : hostEl;
    const style = d.createElement("style");
    style.textContent =
      ":host{display:block;color:inherit;margin:28px auto 0;padding:20px 16px 36px;max-width:760px;" +
      "border-top:1px solid color-mix(in srgb,currentColor 14%,transparent);" +
      "font:400 12px/1.85 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;text-align:center}" +
      ".rows{display:flex;flex-direction:column;gap:2px}" +
      ".row{display:flex;justify-content:center;flex-wrap:wrap;gap:0 6px;opacity:.34;" +
      "transition:opacity .18s ease;font-variant-numeric:tabular-nums}" +
      ".row:hover{opacity:.85}" +
      ".sep{opacity:.55}" +
      ".foot{margin-top:14px;font-size:11px;opacity:.32;display:flex;justify-content:center;flex-wrap:wrap;gap:4px 12px}" +
      ".foot a{color:inherit;text-decoration:none;border-bottom:1px solid transparent}" +
      ".foot a:hover{opacity:1;border-bottom-color:currentColor}" +
      ".sentinel{height:1px}";
    root.appendChild(style);

    const list = d.createElement("div");
    list.className = "rows";
    root.appendChild(list);

    const sentinel = d.createElement("div");
    sentinel.className = "sentinel";
    root.appendChild(sentinel);

    const foot = d.createElement("div");
    foot.className = "foot";
    foot.hidden = true;
    root.appendChild(foot);

    const ids = Object.create(null);
    let nextBefore = null;
    let finished = false;
    let loading = false;
    let started = false;
    let stream = null;
    let hasGeo = false;

    function makeRow(j) {
      const row = d.createElement("div");
      row.className = "row";
      const p = d.createElement("span");
      p.textContent = formatPlace(j);
      const sep = d.createElement("span");
      sep.className = "sep";
      sep.textContent = "\u00b7";
      const t = d.createElement("time");
      const tf = formatTime(j.create_date);
      if (j.create_date) t.dateTime = j.create_date;
      if (tf.title) t.title = tf.title;
      t.textContent = tf.text;
      row.append(p, sep, t);
      return row;
    }

    function ensureFoot(attr, attrUrl) {
      if (!foot.hidden) return;
      foot.hidden = false;
      const links = [
        ["truce.net/joins", "https://truce.net/joins"],
        ["derekbreden.com/joins", "https://derekbreden.com/joins/"],
      ];
      if (hasGeo && attr) links.push([attr, attrUrl || "https://db-ip.com"]);
      for (const [label, href] of links) {
        const a = d.createElement("a");
        a.href = href;
        a.textContent = label;
        a.rel = "noopener";
        foot.appendChild(a);
      }
    }

    function loadMore() {
      if (loading || finished) return;
      loading = true;
      const q = nextBefore
        ? `${ORIGIN}/joins.json?limit=30&before=${encodeURIComponent(nextBefore)}`
        : `${ORIGIN}/joins.json?limit=20`;
      w.fetch(q, { credentials: "omit" })
        .then((r) => {
          if (!r.ok) throw new Error("status " + r.status);
          return r.json();
        })
        .then((data) => {
          const items = data && Array.isArray(data.joins) ? data.joins : [];
          for (const j of items) {
            if (!j || ids[j.id]) continue;
            ids[j.id] = 1;
            if (j.place) hasGeo = true;
            list.appendChild(makeRow(j));
          }
          if (data && data.next_before) nextBefore = data.next_before;
          if (!data || !data.has_more || !items.length) finished = true;
          if (items.length) ensureFoot(data.attribution, data.attribution_url);
          loading = false;
        })
        .catch(() => {
          loading = false;
          finished = true;
        });
    }

    function openStream() {
      if (stream || !w.EventSource) return;
      try {
        stream = new w.EventSource(`${ORIGIN}/joins/stream`);
        stream.addEventListener("join", (ev) => {
          try {
            const j = JSON.parse(ev.data);
            if (!j || ids[j.id]) return;
            ids[j.id] = 1;
            if (j.place) hasGeo = true;
            list.insertBefore(makeRow(j), list.firstChild);
            ensureFoot("IP Geolocation by DB-IP", "https://db-ip.com");
          } catch {}
        });
      } catch {}
    }

    const io = new w.IntersectionObserver(
      (entries) => {
        for (const entry of entries) {
          if (entry.isIntersecting) {
            if (!started) {
              started = true;
              openStream();
            }
            loadMore();
            break;
          }
        }
      },
      { rootMargin: "260px 0px" },
    );
    io.observe(sentinel);

    w.addEventListener("pagehide", () => {
      if (stream) {
        stream.close();
        stream = null;
      }
    });
  }

  if (d.readyState === "loading") d.addEventListener("DOMContentLoaded", mount, { once: true });
  else mount();
})(window, document);
