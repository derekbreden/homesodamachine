// The recurring drawings of this film (see ../_shared/cast.md): CO₂, bubbles, tags, cards, gauges, icons, the faucet.
(function () {
  const HSM = (window.HSM = {});
  const C = VLF.design.color;
  HSM.C = C;

  /** A labelled pill, optionally with a leader line to a point. Measured after fonts load. */
  HSM.tag = (parent, { x, y, text, sub = null, to = null, anchor = "start", size = 36, accent = false }) => {
    const g = VLF.s("g", {}, parent);
    const line = to ? VLF.s("path", { d: "", fill: "none", stroke: accent ? C.accent : C.paper, "stroke-width": 3, "stroke-linecap": "round" }, g) : null;
    const dot = to ? VLF.s("circle", { cx: to[0], cy: to[1], r: 7, fill: accent ? C.accent : C.paper }, g) : null;
    const box = VLF.s("g", {}, g);
    const rect = VLF.s("rect", { rx: 14, fill: accent ? C.accent : C.deep, stroke: accent ? "none" : "rgba(220,230,255,0.35)", "stroke-width": 2 }, box);
    const t1 = VLF.s("text", { class: "t-label", "font-size": size, fill: accent ? C.deep : C.ink }, box, text);
    const t2 = sub ? VLF.s("text", { class: "t-sub", "font-size": 30, fill: accent ? C.deep : C.paper }, box, sub) : null;
    const padX = 22,
      padY = 14;
    const w1 = t1.getComputedTextLength();
    const w2 = t2 ? t2.getComputedTextLength() : 0;
    const w = Math.max(w1, w2) + padX * 2;
    const h = size + padY * 2 + (t2 ? 38 : 0);
    const left = anchor === "end" ? x - w : anchor === "middle" ? x - w / 2 : x;
    rect.setAttribute("x", left);
    rect.setAttribute("y", y - h / 2);
    rect.setAttribute("width", w);
    rect.setAttribute("height", h);
    t1.setAttribute("x", left + padX);
    t1.setAttribute("y", y - h / 2 + padY + size * 0.8);
    if (t2) {
      t2.setAttribute("x", left + padX);
      t2.setAttribute("y", y - h / 2 + padY + size * 0.8 + 38);
    }
    if (line) {
      const sx = anchor === "end" ? left + w : left;
      line.setAttribute("d", `M${sx} ${y} L${to[0]} ${to[1]}`);
    }
    const origin = [anchor === "end" ? left + w : left, y];
    return {
      g,
      /** Enter at `at`, leave at `out`; the leader draws after the pill lands. */
      draw(t, at, out = null) {
        VLF.show(box, t, { at, dur: 0.42, from: { opacity: 0, scale: 0.6, x: anchor === "end" ? 30 : -30 }, ease: "outBack", origin, out });
        if (line) {
          VLF.drawOn(line, t, at + 0.18, 0.35, "outCubic", out, 0.25);
          VLF.show(dot, t, { at: at + 0.45, dur: 0.25, from: { opacity: 0, scale: 0.2 }, ease: "outBack", origin: to, out });
        }
      },
    };
  };

  /** CO₂: ice carbon, two orange oxygens, dot eyes. Moods: calm, surprised, happy, squeezed. */
  HSM.co2 = (parent, r = 22, seed = 1) => {
    const g = VLF.s("g", {}, parent);
    VLF.s("circle", { cx: -r * 1.18, cy: 0, r: r * 0.72, fill: C.accent }, g);
    VLF.s("circle", { cx: r * 1.18, cy: 0, r: r * 0.72, fill: C.accent }, g);
    VLF.s("circle", { cx: 0, cy: 0, r, fill: C.paper }, g);
    const e1 = VLF.s("ellipse", { fill: C.deep }, g);
    const e2 = VLF.s("ellipse", { fill: C.deep }, g);
    const mouth = VLF.s("path", { fill: "none", stroke: C.deep, "stroke-width": Math.max(2, r * 0.11), "stroke-linecap": "round" }, g);
    const lids = VLF.s("path", { fill: "none", stroke: C.deep, "stroke-width": Math.max(2, r * 0.11), "stroke-linecap": "round" }, g);
    return {
      g,
      set(t, { x, y, scale = 1, opacity = 1, mood = "calm", look = [0, 0], rotate = 0 }) {
        VLF.place(g, { x, y, scale, opacity, rotate });
        if (opacity <= 0.002) return;
        const blink = VLF.blink(t, seed);
        const lx = look[0] * r * 0.12,
          ly = look[1] * r * 0.1;
        let rx = r * 0.13,
          ry = r * 0.17;
        if (mood === "surprised") {
          rx = r * 0.17;
          ry = r * 0.23;
        }
        if (mood === "squeezed") ry = r * 0.07;
        const closed = mood === "happy";
        ry *= 1 - 0.92 * blink;
        for (const [e, sx] of [
          [e1, -1],
          [e2, 1],
        ]) {
          e.setAttribute("cx", (sx * r * 0.34 + lx).toFixed(2));
          e.setAttribute("cy", (-r * 0.08 + ly).toFixed(2));
          e.setAttribute("rx", rx.toFixed(2));
          e.setAttribute("ry", Math.max(0.6, ry).toFixed(2));
          e.style.visibility = closed ? "hidden" : "visible";
        }
        lids.setAttribute(
          "d",
          closed ? `M${-r * 0.48} ${-r * 0.05} q${r * 0.14} ${-r * 0.2} ${r * 0.28} 0 M${r * 0.2} ${-r * 0.05} q${r * 0.14} ${-r * 0.2} ${r * 0.28} 0` : ""
        );
        const m =
          mood === "surprised"
            ? `M${-r * 0.1 + lx} ${r * 0.42} a${r * 0.1} ${r * 0.12} 0 1 0 ${r * 0.2} 0 a${r * 0.1} ${r * 0.12} 0 1 0 ${-r * 0.2} 0`
            : mood === "happy"
            ? `M${-r * 0.3} ${r * 0.3} q${r * 0.3} ${r * 0.28} ${r * 0.6} 0`
            : mood === "squeezed"
            ? `M${-r * 0.22} ${r * 0.38} l${r * 0.44} 0`
            : `M${-r * 0.2 + lx * 0.5} ${r * 0.36} q${r * 0.2} ${r * 0.14} ${r * 0.4} 0`;
        mouth.setAttribute("d", m);
      },
    };
  };

  /** A bubble: white ring with a highlight; `hot` turns the edge orange (where gas meets water). */
  HSM.bubble = (parent) => {
    const g = VLF.s("g", {}, parent);
    const ring = VLF.s("circle", { r: 10, fill: "rgba(220,230,255,0.16)", stroke: C.paper, "stroke-width": 2.5 }, g);
    const hi = VLF.s("circle", { r: 2.5, fill: "rgba(255,255,255,0.9)" }, g);
    return {
      set(x, y, r, opacity, hot = 0) {
        if (opacity <= 0.01) {
          g.style.visibility = "hidden";
          return;
        }
        g.style.visibility = "visible";
        g.setAttribute("transform", `translate(${x.toFixed(1)} ${y.toFixed(1)})`);
        g.style.opacity = opacity.toFixed(3);
        ring.setAttribute("r", r.toFixed(1));
        ring.setAttribute("stroke", hot > 0.5 ? C.accent : C.paper);
        ring.setAttribute("stroke-width", (2.5 + 2 * hot).toFixed(1));
        hi.setAttribute("cx", (-r * 0.38).toFixed(1));
        hi.setAttribute("cy", (-r * 0.38).toFixed(1));
        hi.setAttribute("r", Math.max(1.2, r * 0.22).toFixed(1));
      },
    };
  };

  /** A rounded card with a title and a body line. */
  HSM.card = (parent, { x, y, w, h, title, body = null, fill = C.paper, ink = C.deep, size = 44 }) => {
    const g = VLF.s("g", {}, parent);
    VLF.s("rect", { x, y, width: w, height: h, rx: 26, fill }, g);
    const tx = VLF.s("text", { class: "t-label", x: x + 36, y: y + 36 + size * 0.8, "font-size": size, fill: ink }, g, title);
    if (body) VLF.s("text", { class: "t-sub", x: x + 36, y: y + 36 + size * 0.8 + 48, "font-size": 34, fill: ink }, g, body);
    return { g, title: tx };
  };

  /** A half-dial gauge; set(value 0..1) moves the needle. */
  HSM.gauge = (parent, { x, y, r = 120, label }) => {
    const g = VLF.s("g", {}, parent);
    VLF.s("circle", { cx: x, cy: y, r: r + 18, fill: C.deep, stroke: "rgba(220,230,255,0.35)", "stroke-width": 3 }, g);
    const arc = (a0, a1, rr) => {
      const p = (a) => [x + rr * Math.cos(a), y + rr * Math.sin(a)];
      const [x0, y0] = p(a0),
        [x1, y1] = p(a1);
      return `M${x0} ${y0} A${rr} ${rr} 0 ${a1 - a0 > Math.PI ? 1 : 0} 1 ${x1} ${y1}`;
    };
    const A0 = Math.PI * 0.8,
      A1 = Math.PI * 2.2;
    VLF.s("path", { d: arc(A0, A1, r - 10), fill: "none", stroke: "rgba(220,230,255,0.28)", "stroke-width": 14, "stroke-linecap": "round" }, g);
    const fillArc = VLF.s("path", { d: "", fill: "none", stroke: C.accent, "stroke-width": 14, "stroke-linecap": "round" }, g);
    for (let k = 0; k <= 8; k++) {
      const a = A0 + ((A1 - A0) * k) / 8;
      VLF.s("line", { x1: x + (r - 36) * Math.cos(a), y1: y + (r - 36) * Math.sin(a), x2: x + (r - 24) * Math.cos(a), y2: y + (r - 24) * Math.sin(a), stroke: C.paper, "stroke-width": 4, "stroke-linecap": "round" }, g);
    }
    const needle = VLF.s("line", { x1: x, y1: y, x2: x, y2: y, stroke: C.paper, "stroke-width": 8, "stroke-linecap": "round" }, g);
    VLF.s("circle", { cx: x, cy: y, r: 14, fill: C.paper }, g);
    VLF.s("text", { class: "t-label", x, y: y + r + 70, "font-size": 40, fill: C.ink, "text-anchor": "middle" }, g, label);
    return {
      g,
      set(v) {
        const a = A0 + (A1 - A0) * VLF.clamp(v, 0, 1.02);
        needle.setAttribute("x2", (x + (r - 30) * Math.cos(a)).toFixed(2));
        needle.setAttribute("y2", (y + (r - 30) * Math.sin(a)).toFixed(2));
        fillArc.setAttribute("d", v > 0.005 ? arc(A0, a, r - 10) : "");
      },
    };
  };

  /** Icons drawn around (0,0), about 100 px across. */
  HSM.icon = (parent, kind, color = C.deep) => {
    const g = VLF.s("g", {}, parent);
    const st = { fill: "none", stroke: color, "stroke-width": 9, "stroke-linecap": "round", "stroke-linejoin": "round" };
    if (kind === "gauge") {
      VLF.s("path", { ...st, d: "M-44 22 A48 48 0 1 1 44 22" }, g);
      VLF.s("path", { ...st, d: "M0 10 L26 -24" }, g);
      VLF.s("circle", { cx: 0, cy: 10, r: 9, fill: color }, g);
    } else if (kind === "swirl") {
      VLF.s("path", { ...st, d: "M-40 0 A40 40 0 1 1 0 40 M0 40 A22 22 0 1 1 22 18 M22 18 A8 8 0 1 1 14 10" }, g);
      VLF.s("path", { ...st, d: "M-52 -6 L-40 6 L-28 -6" }, g);
    } else if (kind === "snow") {
      for (let k = 0; k < 3; k++) {
        const a = (k * Math.PI) / 3;
        const c = Math.cos(a) * 48,
          s = Math.sin(a) * 48;
        VLF.s("path", { ...st, d: `M${-c} ${-s} L${c} ${s}` }, g);
        for (const sg of [1, -1]) {
          const ex = sg * c * 0.62,
            ey = sg * s * 0.62;
          const nx = -Math.sin(a) * 14,
            ny = Math.cos(a) * 14;
          VLF.s("path", { ...st, "stroke-width": 7, d: `M${ex + nx + sg * c * 0.22} ${ey + ny + sg * s * 0.22} L${ex} ${ey} L${ex - nx + sg * c * 0.22} ${ey - ny + sg * s * 0.22}` }, g);
        }
      }
    } else if (kind === "eye") {
      VLF.s("path", { ...st, d: "M-50 0 Q0 -46 50 0 Q0 46 -50 0 Z" }, g);
      VLF.s("circle", { cx: 0, cy: 0, r: 15, fill: color }, g);
    } else if (kind === "glass") {
      VLF.s("path", { ...st, d: "M-34 -44 L34 -44 L26 46 L-26 46 Z" }, g);
      const r = VLF.rand(9);
      for (let k = 0; k < 12; k++) VLF.s("circle", { cx: -22 + 44 * r(), cy: -28 + 68 * r(), r: 4, fill: color }, g);
    }
    return g;
  };

  /** The faucet: the Home Soda Machine mark drawn as a gooseneck, base at (x, y), with a lever. */
  HSM.faucet = (parent, { x, y, s = 0.62 }) => {
    const g = VLF.s("g", { transform: `translate(${x - 504 * s} ${y - 848 * s}) scale(${s})` }, parent);
    const lever = VLF.s("g", {}, g);
    VLF.s("rect", { x: 300, y: 600, width: 40, height: 140, rx: 20, fill: C.paper }, lever);
    VLF.s("path", { d: "M184 736 H248 V448 A288 288 0 0 1 824 448 V512 H680 V448 A144 144 0 0 0 392 448 V736 H448 V848 H184 Z", fill: C.paper }, g);
    const spout = [x + (752 - 504) * s, y + (512 - 848) * s];
    return {
      g,
      spout,
      lever(angle) {
        lever.setAttribute("transform", `rotate(${angle.toFixed(2)} 320 736)`);
      },
    };
  };

  /** A glass that fills: returns set(level 0..1, tint) with a few seeded bubbles. */
  HSM.glass = (parent, { x, y, w = 128, h = 170, seed = 3 }) => {
    const g = VLF.s("g", {}, parent);
    const id = "gclip" + seed;
    const clip = VLF.s("clipPath", { id }, g);
    const body = `M${x - w / 2} ${y - h} L${x + w / 2} ${y - h} L${x + w * 0.4} ${y} L${x - w * 0.4} ${y} Z`;
    VLF.s("path", { d: body }, clip);
    const liquid = VLF.s("rect", { x: x - w / 2, width: w, y, height: 0, "clip-path": `url(#${id})` }, g);
    const bubbles = [];
    const r = VLF.rand(seed);
    for (let k = 0; k < 14; k++) bubbles.push({ el: VLF.s("circle", { r: 3 + 3 * r(), fill: "rgba(255,255,255,0.75)", "clip-path": `url(#${id})` }, g), x: x - w * 0.38 + w * 0.76 * r(), sp: 40 + 60 * r(), ph: r() });
    VLF.s("path", { d: body, fill: "none", stroke: C.paper, "stroke-width": 6, "stroke-linejoin": "round" }, g);
    return {
      g,
      set(t, level, tint = C.accent) {
        const top = y - h * VLF.clamp(level);
        liquid.setAttribute("y", top.toFixed(1));
        liquid.setAttribute("height", (y - top).toFixed(1));
        liquid.setAttribute("fill", tint);
        for (const b of bubbles) {
          const span = Math.max(1, y - top);
          const yy = y - ((t * b.sp + b.ph * 200) % span);
          b.el.setAttribute("cx", (b.x + 3 * Math.sin(t * 3 + b.ph * 9)).toFixed(1));
          b.el.setAttribute("cy", yy.toFixed(1));
          b.el.style.visibility = level > 0.06 ? "visible" : "hidden";
        }
      },
    };
  };
})();
