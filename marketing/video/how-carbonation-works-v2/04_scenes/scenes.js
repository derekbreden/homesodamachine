// How Carbonation Works, voice-led. Three scenes on the sound master's clock:
//   faucet  0:00   the pour, then the three things (cards that become the tracker)
//   tank    0:10   one diagram that builds piece by piece: core, tank, pressure, mixing, cold
//   pour    1:30   back to the faucet: two streams, one glass, the wordmark
// Every time below comes from the cue sheet (W, T) or a phrase in the words (at); none is typed in.
(function () {
  const C = HSM.C;
  const W = (id) => VLF.when(id);
  const at = VLF.at;
  const { prog, lerp, clamp } = VLF;
  const E = VLF.ease;

  const hex = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16));
  const mix = (a, b, p) => {
    const [x, y] = [hex(a), hex(b)];
    return `rgb(${x.map((v, i) => Math.round(lerp(v, y[i], clamp(p)))).join(",")})`;
  };
  const roundRect = (x0, y0, x1, y1, r) =>
    `M${x0 + r} ${y0} H${x1 - r} A${r} ${r} 0 0 1 ${x1} ${y0 + r} V${y1 - r} A${r} ${r} 0 0 1 ${x1 - r} ${y1} H${x0 + r} A${r} ${r} 0 0 1 ${x0} ${y1 - r} V${y0 + r} A${r} ${r} 0 0 1 ${x0 + r} ${y0} Z`;
  const flip = (el, t, start, cx, cy) => {
    const f = prog(t, start, 0.46, "inOutCubic");
    el.setAttribute("transform", `translate(${cx} ${cy}) scale(${Math.max(0.001, Math.abs(Math.cos(Math.PI * f))).toFixed(4)} 1) translate(${-cx} ${-cy})`);
    return f >= 0.5;
  };

  // ------------------------------------------------------------------ faucet: the hook and the three things
  VLF.scene("faucet", { from: 0, to: "enclosure" }, (root) => {
    const svg = VLF.svgLayer(root);
    const world = VLF.s("g", {}, svg);
    const shadow = VLF.s("filter", { id: "card-shadow", x: "-20%", y: "-20%", width: "140%", height: "150%" }, VLF.s("defs", {}, svg));
    VLF.s("feDropShadow", { dx: 0, dy: 14, stdDeviation: 14, "flood-color": "#020A2A", "flood-opacity": 0.55 }, shadow);
    const machine = VLF.s("g", {}, world);
    VLF.s("rect", { x: 690, y: 690, width: 420, height: 470, rx: 34, fill: C.steel }, machine);
    HSM.icon(machine, "glass", C.deep).setAttribute("transform", "translate(900 860) scale(1.1)");
    VLF.s("rect", { x: 300, y: 640, width: 1320, height: 30, rx: 8, fill: "rgba(220,230,255,0.28)" }, world);
    const supply = VLF.s("path", { d: "M743 670 V690", stroke: C.paper, "stroke-width": 14 }, world);
    const faucet = HSM.faucet(world, { x: 860, y: 640 });
    const [sx, sy] = faucet.spout;
    const stream = VLF.s("rect", { x: sx - 9, y: sy, width: 18, height: 0, rx: 9, fill: C.accent }, world);
    const glass = HSM.glass(world, { x: sx, y: 636, w: 140, h: 190, seed: 4 });

    const names = [
      ["gauge", "PRESSURE", "card-pressure"],
      ["swirl", "MIXING", "card-mixing"],
      ["snow", "COLD", "card-cold"],
    ];
    const marks = [234, 506, 728];
    const cards = names.map(([icon, label, cue], k) => {
      const cx = 560 + 400 * k,
        cy = 560;
      const g = VLF.s("g", { filter: "url(#card-shadow)" }, svg);
      const inner = VLF.s("g", {}, g);
      const blank = VLF.s("g", {}, inner);
      VLF.s("rect", { x: cx - 160, y: cy - 115, width: 320, height: 230, rx: 28, fill: "#FFFFFF", stroke: C.deep, "stroke-width": 6 }, blank);
      VLF.s("text", { class: "t-label", x: cx, y: cy + 34, "font-size": 96, fill: C.cobalt, "text-anchor": "middle" }, blank, "?");
      const face = VLF.s("g", {}, inner);
      VLF.s("rect", { x: cx - 160, y: cy - 115, width: 320, height: 230, rx: 28, fill: C.accent }, face);
      HSM.icon(face, icon, C.deep).setAttribute("transform", `translate(${cx} ${cy - 30})`);
      VLF.s("text", { class: "t-label", x: cx, y: cy + 82, "font-size": 44, fill: C.deep, "text-anchor": "middle" }, face, label);
      return { g, inner, blank, face, cx, cy, cue, k };
    });

    return (t) => {
      // A turn of the handle; the glass fills.
      const turn = prog(t, W("hook"), 0.55, "outBack");
      faucet.lever(-38 * turn);
      const pour = prog(t, W("hook") + 0.4, 0.3, "outCubic") * (1 - prog(t, W("inside") - 0.1, 0.3, "inCubic"));
      const level = prog(t, W("pour") - 0.2, 1.6, "outCubic");
      const top = 636 - 190 * level * 0.84;
      stream.setAttribute("height", Math.max(0, (top - sy) * pour).toFixed(1));
      stream.style.visibility = pour > 0.01 ? "visible" : "hidden";
      glass.set(t, level * 0.84, C.accent);
      // Inside: the view drops below the counter to the machine.
      const pan = prog(t, W("inside"), 0.95, "inOutCubic");
      world.setAttribute("transform", `translate(0 ${(-350 * pan).toFixed(2)})`);
      VLF.show(supply, t, { at: W("inside") + 0.4, dur: 0.3 });
      VLF.show(machine, t, { at: W("inside") + 0.15, dur: 0.6, from: { opacity: 0, y: 80 }, ease: "outCubic" });
      // Three cards rise out of the machine, turn over on their words, then fly up into the tracker.
      const fly = W("to-tracker");
      for (const c of cards) {
        const rise = VLF.show(c.g, t, {
          at: W("three") + 0.12 * c.k,
          dur: 0.6,
          from: { opacity: 0, x: 900 - c.cx, y: 575 - c.cy, scale: 0.3 },
          ease: "outBack",
          origin: [c.cx, c.cy],
        });
        const faceUp = flip(c.inner, t, W(c.cue), c.cx, c.cy);
        c.blank.style.visibility = faceUp ? "hidden" : "visible";
        c.face.style.visibility = faceUp ? "visible" : "hidden";
        if (t >= fly) c.g.setAttribute("data-vlf-transient", "");
        else c.g.removeAttribute("data-vlf-transient");
        if (t >= fly) {
          const p = prog(t, fly + 0.1 * c.k, 0.85, "inOutCubic");
          VLF.place(c.g, { x: (marks[c.k] - c.cx) * p, y: (86 - c.cy) * p, scale: lerp(1, 0.2, p), opacity: 1 - prog(t, fly + 0.1 * c.k + 0.65, 0.3), origin: [c.cx, c.cy] });
        } else if (rise >= 1) VLF.place(c.g, { opacity: 1 });
      }
    };
  });

  // ------------------------------------------------------------------ tank: one diagram that builds on every cue
  VLF.scene("tank", { from: "enclosure", to: "next-pour", enter: "fade", enterDur: 0.3 }, (root) => {
    const svg = VLF.svgLayer(root);
    const defs = VLF.s("defs", {}, svg);
    const X0 = 560,
      X1 = 960,
      Y0 = 250,
      Y1 = 800,
      CX = 760;
    VLF.s("rect", { x: X0 + 5, y: Y0 + 5, width: X1 - X0 - 10, height: Y1 - Y0 - 10, rx: 50 }, VLF.s("clipPath", { id: "tank-in" }, defs));
    VLF.s("rect", { x: 470, y: 180, width: 580, height: 700, rx: 40 }, VLF.s("clipPath", { id: "core-in" }, defs));
    VLF.s("circle", { cx: 1450, cy: 540, r: 250 }, VLF.s("clipPath", { id: "loupe-in" }, defs));

    const world = VLF.s("g", {}, svg);
    const panel = VLF.s("g", {}, svg);
    const front = VLF.s("g", {}, svg);
    const r = VLF.rand(2026);

    // Cue times, once.
    const T = {};
    for (const c of VLF.cues) T[c.id] = c.start;
    const L = (t) => {
      let l = 600;
      if (t > T.jet) l = lerp(600, 586, clamp((t - T.jet) / (T.level - T.jet)));
      if (t > T.level) l = lerp(586, 440, E.inOutSine(clamp((t - T.level) / (T.signal - T.level))));
      return l;
    };
    const pumpOff = T.pump + 0.35;

    // The core and its cover.
    const core = VLF.s("g", {}, world);
    VLF.s("rect", { x: 470, y: 180, width: 580, height: 700, rx: 40, fill: C.deep }, core);
    const hatch = VLF.s("g", { "clip-path": "url(#core-in)" }, core);
    for (let k = -4; k < 20; k++) VLF.s("line", { x1: 470 + k * 46, y1: 180, x2: 470 + k * 46 + 260, y2: 880, stroke: "rgba(220,230,255,0.07)", "stroke-width": 14 }, hatch);
    VLF.s("rect", { x: 470, y: 180, width: 580, height: 700, rx: 40, fill: "none", stroke: "rgba(220,230,255,0.4)", "stroke-width": 5 }, core);
    const cover = VLF.s("g", {}, world);
    VLF.s("rect", { x: 430, y: 140, width: 660, height: 780, rx: 54, fill: C.steel }, cover);
    HSM.icon(cover, "glass", C.deep).setAttribute("transform", "translate(760 600) scale(1.6)");
    const coreTag = HSM.tag(front, { x: 1120, y: 430, text: "THE COLD CORE", to: [1082, 430] });

    // The thermometer (cold chapter) and the CO₂ bottle with its line (pressure chapter).
    const thermo = VLF.s("g", {}, world);
    VLF.s("rect", { x: 412, y: 390, width: 36, height: 330, rx: 18, fill: C.deep, stroke: C.paper, "stroke-width": 4 }, thermo);
    VLF.s("circle", { cx: 430, cy: 730, r: 34, fill: C.deep, stroke: C.paper, "stroke-width": 4 }, thermo);
    const mercury = VLF.s("rect", { x: 421, y: 400, width: 18, height: 320, rx: 9 }, thermo);
    const bulb = VLF.s("circle", { cx: 430, cy: 730, r: 25 }, thermo);
    const snowHolder = VLF.s("g", { transform: "translate(430 340) scale(0.55)" }, thermo);
    const snow = HSM.icon(snowHolder, "snow", C.paper);

    const bottle = VLF.s("g", {}, world);
    VLF.s("rect", { x: 280, y: 560, width: 104, height: 244, rx: 44, fill: C.steel }, bottle);
    VLF.s("rect", { x: 312, y: 528, width: 40, height: 40, rx: 8, fill: C.steel }, bottle);
    VLF.s("text", { class: "t-label", x: 332, y: 700, "font-size": 40, fill: C.deep, "text-anchor": "middle" }, bottle, "CO₂");
    const gasLine = VLF.s("path", { d: "M332 804 V852 H690 V806", fill: "none", stroke: C.steel, "stroke-width": 12, "stroke-linecap": "round", "stroke-linejoin": "round" }, world);
    const valve = VLF.s("g", {}, world);
    VLF.s("path", { d: "M488 834 L488 870 L520 852 Z M552 834 L552 870 L520 852 Z", fill: C.paper }, valve);
    const valveBar = VLF.s("line", { x1: 494, y1: 816, x2: 546, y2: 816, stroke: C.accent, "stroke-width": 10, "stroke-linecap": "round" }, valve);
    const port = VLF.s("circle", { cx: 690, cy: 806, r: 18, fill: "none", stroke: C.accent, "stroke-width": 6 }, world);
    const gasIn = HSM.tag(front, { x: 398, y: 716, text: "CO₂ IN", to: [690, 806] });
    const stopTag = HSM.tag(front, { x: 398, y: 716, text: "STOP", to: [520, 840], accent: true });
    const travellers = [0, 1, 2, 3, 4, 5, 6].map((k) => HSM.co2(world, 11, 40 + k));
    const gasSeg = [
      [332, 804],
      [332, 852],
      [690, 852],
      [690, 806],
    ];
    const along = (d) => {
      for (let i = 0; i < gasSeg.length - 1; i++) {
        const [ax, ay] = gasSeg[i],
          [bx, by] = gasSeg[i + 1];
        const len = Math.hypot(bx - ax, by - ay);
        if (d <= len) return [ax + ((bx - ax) * d) / len, ay + ((by - ay) * d) / len];
        d -= len;
      }
      return null;
    };

    // Inside the tank: water, dots, bubbles, molecules, jet effects. Clipped to the inner wall.
    const inside = VLF.s("g", { "clip-path": "url(#tank-in)" }, world);
    VLF.s("rect", { x: X0, y: Y0, width: X1 - X0, height: Y1 - Y0, fill: "rgba(220,230,255,0.05)" }, inside);
    const water = VLF.s("rect", { x: X0, width: X1 - X0 }, inside);
    const surface = VLF.s("path", { fill: "none", "stroke-width": 5, "stroke-linecap": "round" }, inside);
    const ripples = [0, 1, 2].map(() => VLF.s("ellipse", { fill: "none", stroke: C.paper, "stroke-width": 3 }, inside));
    const loops = [-1, 1].map((s) => {
      const g = VLF.s("g", {}, inside);
      const p = VLF.s("path", { d: "", fill: "none", stroke: "rgba(220,230,255,0.85)", "stroke-width": 7, "stroke-linecap": "round" }, g);
      const head = VLF.s("path", { d: "", fill: "rgba(220,230,255,0.85)" }, g);
      return { s, g, p, head };
    });
    const dots = Array.from({ length: 96 }, () => ({ el: VLF.s("circle", { r: 4.5, fill: C.paper }, inside), rx: r(), ry: r() }));
    const gasBubbles = Array.from({ length: 64 }, () => ({ b: HSM.bubble(inside), tb: 0, x0: 690 + 22 * (r() - 0.5), sp: 150 + 70 * r(), size: 6 + 6 * r(), ph: r() * 6 }));
    const plume = Array.from({ length: 44 }, () => HSM.bubble(inside));
    const plumeSeed = (i) => {
      const q = VLF.rand(9000 + i);
      return { side: q() < 0.5 ? -1 : 1, depth: 110 + 120 * q(), spread: 50 + 100 * q(), size: 4 + 6 * q(), jit: q() };
    };
    const jet = VLF.s("line", { x1: CX, x2: CX, stroke: C.paper, "stroke-width": 6, "stroke-linecap": "round" }, inside);
    const jetGlow = VLF.s("line", { x1: CX, x2: CX, stroke: C.accent, "stroke-width": 16, "stroke-linecap": "round" }, inside);

    // The molecules above the water: home spots, appearance times, three that get dragged under.
    const mols = Array.from({ length: 15 }, (_, k) => ({
      m: HSM.co2(inside, 21, k + 1),
      hx: 600 + 320 * r(),
      hy: r(),
      ph: r() * 6,
      at: k < 6 ? T.meet + 0.1 * k : T.headspace + 0.14 * (k - 6),
    }));
    const dragged = [...mols].sort((a, b) => Math.abs(a.hx - CX) - Math.abs(b.hx - CX)).slice(0, 3);
    dragged.forEach((d, k) => {
      d.drag = { k, side: k === 1 ? 1 : -1, dx: [-62, 74, -24][k], dy: [150, 120, 220][k] };
    });

    // Walls, end caps, the float and its sensor, the inlet, the pump, the coil.
    const tankPath = VLF.s("path", { d: roundRect(X0, Y0, X1, Y1, 56), fill: "none", stroke: C.steel, "stroke-width": 12 }, world);
    const caps = VLF.s("g", {}, world);
    for (const y of [Y0 - 14, Y1 - 12]) {
      VLF.s("rect", { x: 610, y, width: 300, height: 26, rx: 8, fill: C.steel }, caps);
      for (let k = 0; k < 6; k++) VLF.s("circle", { cx: 630 + k * 52, cy: y + 13, r: 6, fill: C.deep }, caps);
    }
    const sealed = VLF.s("g", {}, front);
    const sealedInner = VLF.s("g", { transform: "rotate(-6 1135 280)" }, sealed);
    VLF.s("rect", { x: 1010, y: 238, width: 250, height: 84, rx: 12, fill: "none", stroke: C.accent, "stroke-width": 7 }, sealedInner);
    VLF.s("text", { class: "t-label", x: 1135, y: 297, "font-size": 50, fill: C.accent, "text-anchor": "middle" }, sealedInner, "SEALED");
    const carbTag = HSM.tag(front, { x: 1010, y: 520, text: "CARBONATOR", sub: "stainless steel", to: [966, 520] });
    const headTag = HSM.tag(front, { x: 1010, y: 330, text: "HEADSPACE", sub: "the gas above the water", to: [900, 420] });

    const rod = VLF.s("line", { x1: 900, y1: 380, x2: 900, y2: 790, stroke: C.steel, "stroke-width": 7 }, world);
    const sensor = VLF.s("rect", { x: 882, y: 378, width: 36, height: 30, rx: 6, stroke: C.paper, "stroke-width": 3 }, world);
    const float = VLF.s("g", {}, world);
    VLF.s("rect", { x: 877, y: -31, width: 46, height: 62, rx: 12, fill: C.paper }, float);
    VLF.s("rect", { x: 877, y: -9, width: 46, height: 16, fill: C.accent }, float);
    const floatTag = HSM.tag(front, { x: 1010, y: 520, text: "FLOAT", sub: "with a magnet", to: [928, 520] });
    const sensorTag = HSM.tag(front, { x: 1010, y: 392, text: "SENSOR", to: [922, 392], accent: true });
    const sensorRings = [0, 1].map(() => VLF.s("circle", { cx: 900, cy: 393, fill: "none", stroke: C.accent, "stroke-width": 4 }, world));

    const waterPipe = VLF.s("path", { d: "M1120 170 H760 V244", fill: "none", stroke: C.paper, "stroke-width": 14, "stroke-linecap": "round", "stroke-linejoin": "round" }, world);
    const inlet = VLF.s("rect", { x: 740, y: 236, width: 40, height: 24, rx: 6, fill: C.paper }, world);
    const pump = VLF.s("g", {}, world);
    VLF.s("circle", { cx: 1010, cy: 170, r: 36, fill: C.deep, stroke: C.paper, "stroke-width": 6 }, pump);
    const blades = VLF.s("g", {}, pump);
    for (let k = 0; k < 3; k++) VLF.s("path", { d: "M1010 170 L1010 144", stroke: C.accent, "stroke-width": 8, "stroke-linecap": "round", transform: `rotate(${k * 120} 1010 170)` }, blades);
    const wire = VLF.s("path", { d: "M918 393 H1010 V206", fill: "none", stroke: C.accent, "stroke-width": 5 }, world);
    const waterTag = HSM.tag(front, { x: 1080, y: 108, text: "WATER IN", to: [1060, 170] });
    const pumpTag = HSM.tag(front, { x: 1080, y: 108, text: "PUMP OFF", to: [1046, 170], accent: true });

    const coilY = Array.from({ length: 9 }, (_, k) => 336 + k * 54);
    const coil = [];
    for (const x of [534, 986])
      coilY.forEach((y, k) => {
        const g = VLF.s("g", {}, world);
        VLF.s("circle", { cx: x, cy: y, r: 19, fill: C.deep, stroke: C.copper, "stroke-width": 8 }, g);
        const liquid = VLF.s("circle", { cx: x, cy: y + 4, r: 9, fill: "#8FB4FF" }, g);
        const puffs = [0, 1].map(() => VLF.s("circle", { cx: x, cy: y, r: 4, fill: C.paper }, g));
        coil.push({ g, x, y, k, liquid, puffs });
      });
    const coilTag = HSM.tag(front, { x: 1032, y: 560, text: "COPPER COIL", sub: "carries refrigerant", to: [1006, 590] });
    const boilTag = HSM.tag(front, { x: 1032, y: 720, text: "REFRIGERANT BOILS", to: [1006, 714] });
    const heat = Array.from({ length: 28 }, (_, j) => {
      const q = VLF.rand(500 + j);
      const x = 600 + 320 * q(),
        yf = q();
      return { el: VLF.s("circle", { r: 8, fill: C.accent }, world), x, yf, tb: T.heat + j * 0.15, side: x < CX ? -1 : 1 };
    });

    // Right-hand panel pieces.
    const gauges = VLF.s("g", {}, panel);
    const gBottle = HSM.gauge(gauges, { x: 1330, y: 600, r: 112, label: "BOTTLE" });
    const gTank = HSM.gauge(gauges, { x: 1640, y: 600, r: 112, label: "TANK" });
    const equals = VLF.s("text", { class: "t-label", x: 1485, y: 625, "font-size": 80, fill: C.accent, "text-anchor": "middle" }, gauges, "=");

    const loupe = VLF.s("g", {}, panel);
    const cone = VLF.s("path", { d: "M778 248 L1265 370 M778 262 L1265 712", stroke: "rgba(220,230,255,0.5)", "stroke-width": 3, fill: "none" }, loupe);
    const lens = VLF.s("g", { "clip-path": "url(#loupe-in)" }, loupe);
    VLF.s("rect", { x: 1190, y: 280, width: 520, height: 520, fill: C.deep }, lens);
    VLF.s("rect", { x: 1190, y: 280, width: 520, height: 210, fill: C.water }, lens);
    VLF.s("rect", { x: 1190, y: 470, width: 251, height: 60, fill: C.steel }, lens);
    VLF.s("rect", { x: 1459, y: 470, width: 251, height: 60, fill: C.steel }, lens);
    const flowArrows = [-1, 1].map((s) => VLF.s("path", { d: `M${1450 + s * 190} 380 Q${1450 + s * 40} 400 ${1450 + s * 8} 462`, fill: "none", stroke: C.paper, "stroke-width": 8, "stroke-linecap": "round" }, lens));
    const loupeJet = VLF.s("line", { x1: 1450, y1: 530, x2: 1450, y2: 800, stroke: C.paper, "stroke-width": 9, "stroke-linecap": "round" }, lens);
    const dim = VLF.s("g", {}, lens);
    VLF.s("path", { d: "M1360 440 H1438 M1540 440 H1462", stroke: C.accent, "stroke-width": 6, "stroke-linecap": "round" }, dim);
    VLF.s("path", { d: "M1426 430 L1440 440 L1426 450 M1474 430 L1460 440 L1474 450", fill: "none", stroke: C.accent, "stroke-width": 6, "stroke-linecap": "round" }, dim);
    VLF.s("text", { class: "t-label", x: 1450, y: 372, "font-size": 58, fill: C.ink, "text-anchor": "middle" }, dim, "1/16 IN");
    VLF.s("text", { class: "t-sub", x: 1450, y: 606, "font-size": 44, fill: C.paper, "text-anchor": "middle" }, dim, "1.6 MM");
    VLF.s("circle", { cx: 1450, cy: 540, r: 250, fill: "none", stroke: C.paper, "stroke-width": 8 }, loupe);
    const jetTag = HSM.tag(front, { x: 1010, y: 420, text: "JET", sub: "crosses the gas", to: [774, 420] });
    const meetTag = HSM.tag(front, { x: 1010, y: 700, text: "WHERE GAS MEETS WATER", to: [812, 690], accent: true });

    const seeCard = HSM.card(panel, { x: 1140, y: 220, w: 690, h: 250, title: "WHAT YOU SEE", body: "bubbles: the process" });
    HSM.icon(seeCard.g, "eye", C.deep).setAttribute("transform", "translate(1730 300)");
    const drinkCard = HSM.card(panel, { x: 1140, y: 510, w: 690, h: 250, title: "WHAT YOU DRINK", body: "gas dissolved in water", fill: C.accent });
    HSM.icon(drinkCard.g, "glass", C.deep).setAttribute("transform", "translate(1740 590)");
    const drinkRect = drinkCard.g.querySelector("rect");

    const layers = VLF.s("g", {}, panel);
    VLF.s("rect", { x: 1140, y: 196, width: 690, height: 600, rx: 26, fill: C.deep, stroke: "rgba(220,230,255,0.35)", "stroke-width": 3 }, layers);
    VLF.s("text", { class: "t-label", x: 1180, y: 262, "font-size": 44, fill: C.ink }, layers, "HEAT PASSES THROUGH");
    const bands = [
      ["WATER", C.water, C.ink],
      ["STAINLESS WALL", C.steel, C.deep],
      ["COPPER COIL", C.copper, C.deep],
      ["REFRIGERANT", "#8FB4FF", C.deep],
    ].map(([label, fill, ink], k) => {
      const g = VLF.s("g", {}, layers);
      VLF.s("rect", { x: 1180, y: 300 + k * 118, width: 470, height: 100, rx: 14, fill }, g);
      VLF.s("text", { class: "t-label", x: 1210, y: 364 + k * 118, "font-size": 38, fill: ink }, g, label);
      return g;
    });
    const heatArrow = VLF.s("path", { d: "M1730 300 V748", fill: "none", stroke: C.accent, "stroke-width": 12, "stroke-linecap": "round" }, layers);
    const heatHead = VLF.s("path", { d: "M1700 724 L1730 770 L1760 724 Z", fill: C.accent }, layers);

    const loopCard = VLF.s("g", {}, panel);
    VLF.s("rect", { x: 1140, y: 196, width: 690, height: 600, rx: 26, fill: C.deep, stroke: "rgba(220,230,255,0.35)", "stroke-width": 3 }, loopCard);
    VLF.s("text", { class: "t-label", x: 1180, y: 270, "font-size": 56, fill: C.accent }, loopCard, "HEAT OUT");
    const loopPath = VLF.s("path", { d: "M1260 640 V420 Q1260 360 1320 360 H1600 Q1660 360 1660 420 V640 Q1660 700 1600 700 H1320 Q1260 700 1260 640", fill: "none", stroke: C.copper, "stroke-width": 10 }, loopCard);
    for (let k = 0; k < 3; k++) VLF.s("circle", { cx: 1260, cy: 460 + k * 70, r: 22, fill: C.deep, stroke: C.copper, "stroke-width": 8 }, loopCard);
    VLF.s("rect", { x: 1592, y: 470, width: 136, height: 136, rx: 18, fill: C.paper }, loopCard);
    VLF.s("text", { class: "t-label", x: 1660, y: 552, "font-size": 34, fill: C.deep, "text-anchor": "middle" }, loopCard, "OUT");
    VLF.s("text", { class: "t-sub", x: 1300, y: 760, "font-size": 34, fill: C.paper }, loopCard, "coil");
    const waves = [0, 1, 2].map((k) => VLF.s("path", { d: `M${1630 + k * 30} 452 q-12 -22 0 -44 q12 -22 0 -44`, fill: "none", stroke: C.accent, "stroke-width": 7, "stroke-linecap": "round" }, loopCard));
    const loopDots = Array.from({ length: 10 }, () => VLF.s("circle", { r: 9 }, loopCard));

    const warmCold = VLF.s("g", {}, panel);
    [
      { x: 1320, label: "WARM", sub: "lets CO₂ go", fill: "#E9895C", n: 4 },
      { x: 1650, label: "COLD", sub: "holds CO₂", fill: C.water_cold, n: 22 },
    ].forEach((b, k) => {
      const g = VLF.s("g", {}, warmCold);
      VLF.s("rect", { x: b.x - 110, y: 430, width: 220, height: 250, rx: 20, fill: b.fill }, g);
      VLF.s("path", { d: `M${b.x - 120} 300 V680 Q${b.x - 120} 712 ${b.x - 88} 712 H${b.x + 88} Q${b.x + 120} 712 ${b.x + 120} 680 V300`, fill: "none", stroke: C.paper, "stroke-width": 8 }, g);
      VLF.s("text", { class: "t-label", x: b.x, y: 780, "font-size": 46, fill: C.ink, "text-anchor": "middle" }, g, b.label);
      VLF.s("text", { class: "t-sub", x: b.x, y: 830, "font-size": 34, fill: C.paper, "text-anchor": "middle" }, g, b.sub);
      const q = VLF.rand(70 + k);
      for (let i = 0; i < b.n; i++) VLF.s("circle", { cx: b.x - 90 + 180 * q(), cy: 450 + 210 * q(), r: 5, fill: C.paper }, g);
    });
    const escapees = [0, 1, 2].map((k) => HSM.co2(warmCold, 16, 80 + k));
    const keepers = [0, 1].map((k) => HSM.co2(warmCold, 16, 90 + k));

    const trio = VLF.s("g", {}, panel);
    const tiles = ["gauge", "swirl", "snow"].map((icon, k) => {
      const g = VLF.s("g", {}, trio);
      const cx = 1250 + k * 230;
      VLF.s("rect", { x: cx - 95, y: 380, width: 190, height: 190, rx: 28, fill: C.accent }, g);
      HSM.icon(g, icon, C.deep).setAttribute("transform", `translate(${cx} 475)`);
      return { g, cx };
    });
    const together = VLF.s("text", { class: "t-label", x: 1480, y: 690, "font-size": 50, fill: C.ink, "text-anchor": "middle" }, trio, "WORK TOGETHER");
    const underline = VLF.s("path", { d: "M1150 610 H1810", fill: "none", stroke: C.accent, "stroke-width": 10, "stroke-linecap": "round" }, trio);
    const pressWords = [at("Pressure,", T.together - 0.1), at("mixing,", T.together), at("cooling", T.together), at("together,", T.together)];
    const awayAt = at("away", T.loop);

    return (t) => {
      // Camera: the whole core, then in to the tank on "At its center".
      const z = prog(t, T.center, 1.15, "inOutCubic");
      const s = lerp(0.62, 1, z),
        px = lerp(900, CX, z),
        py = lerp(545, 525, z);
      world.setAttribute("transform", `translate(${px.toFixed(2)} ${py.toFixed(2)}) scale(${s.toFixed(4)}) translate(${-CX} -525)`);
      VLF.show(cover, t, { at: T.enclosure - 1, dur: 0.01, out: T.enclosure + 0.1, outDur: 0.85, to: { opacity: 0, y: -420, rotate: -4 }, origin: [760, 140] });
      core.style.opacity = String(lerp(1, 0.55, z));
      coreTag.draw(t, T.core, T.center);
      const level = L(t);

      // The tank draws on; caps clamp; water fills; CO₂ meet it.
      VLF.drawOn(tankPath, t, T.carbonator, 0.8, "inOutCubic");
      carbTag.draw(t, T.carbonator + 0.3, T["gas-in"]);
      VLF.show(inlet, t, { at: T.sealed, dur: 0.3 });
      VLF.show(caps, t, { at: T.sealed, dur: 0.38, from: { opacity: 0, scale: 1.25 }, ease: "outBack", origin: [760, 525] });
      VLF.show(sealed, t, { at: T.sealed + 0.25, dur: 0.4, from: { opacity: 0, scale: 1.8 }, ease: "outBack", origin: [1135, 280], out: T["gas-in"] });
      const fill = prog(t, T.water, 0.9, "outCubic");
      const shown = lerp(Y1, level, fill);
      const cold = prog(t, T.chill, 1.6, "inOutSine");
      water.setAttribute("y", shown.toFixed(1));
      water.setAttribute("height", Math.max(0, Y1 - shown).toFixed(1));
      water.setAttribute("fill", mix(C.water, C.water_cold, cold));
      const jetOn = t >= T.jet && t < pumpOff + 0.5;
      const amp = (t >= T.jet + 0.4 && t < pumpOff ? 5 : 1.5) * fill;
      let d = `M${X0} ${shown.toFixed(1)}`;
      for (let x = X0; x <= X1; x += 20) d += ` L${x} ${(shown + amp * Math.sin(x / 34 + t * 3.1)).toFixed(1)}`;
      surface.setAttribute("d", d);
      const glow = prog(t, T.meet, 0.3) * (1 - prog(t, T.meet + 1.4, 0.5));
      surface.setAttribute("stroke", glow > 0.5 ? C.accent : C.paper);
      surface.setAttribute("stroke-width", (5 + 5 * glow).toFixed(1));
      surface.style.visibility = fill > 0.01 ? "visible" : "hidden";

      // Pressure: the bottle's line, gas travelling, bubbles rising, gauges meeting, the valve shutting.
      VLF.show(bottle, t, { at: T["gas-in"], dur: 0.45, from: { opacity: 0, x: -60 }, ease: "outBack", out: T.outside, outDur: 0.5 });
      VLF.drawOn(gasLine, t, T["gas-in"] + 0.15, 0.7, "inOutCubic", T.outside, 0.5);
      VLF.show(valve, t, { at: T["gas-in"] + 0.5, dur: 0.3, from: { opacity: 0, scale: 0.4 }, ease: "outBack", origin: [520, 852], out: T.outside, outDur: 0.4 });
      valveBar.setAttribute("transform", `rotate(${(90 * prog(t, T.stop, 0.35, "outBack")).toFixed(2)} 520 816)`);
      const pulse = t >= T.port && t < T.stop ? 0.5 + 0.5 * Math.sin((t - T.port) * 9) : 0;
      VLF.show(port, t, { at: T.port, dur: 0.3, from: { opacity: 0, scale: 2 }, ease: "outBack", origin: [690, 806], out: T.stop + 0.6 });
      port.setAttribute("stroke-width", (5 + 4 * pulse).toFixed(1));
      gasIn.draw(t, T.port + 0.15, T.stop);
      stopTag.draw(t, T.stop + 0.1, T["water-in"]);
      const gasEnd = T.stop + 0.15;
      travellers.forEach((m, k) => {
        let placed = false;
        for (let n = 0; n < 16 && !placed; n++) {
          const born = T.flow + k * 0.32 + n * 7 * 0.32;
          if (born > gasEnd) break;
          const pos = along((t - born) * 300);
          if (t >= born && pos) {
            m.set(t, { x: pos[0], y: pos[1], scale: 1, mood: "squeezed" });
            placed = true;
          }
        }
        if (!placed) m.set(t, { x: 0, y: 0, opacity: 0 });
      });
      gasBubbles.forEach((g, i) => {
        g.tb = T.bubbles - 0.45 + i * 0.085;
        if (g.tb > gasEnd) return g.b.set(0, 0, 1, 0);
        const age = t - g.tb;
        const y = 790 - g.sp * age;
        if (age < 0 || y < level + 6) return g.b.set(0, 0, 1, 0);
        g.b.set(g.x0 + 9 * Math.sin(age * 5 + g.ph) + age * 14, y, g.size * (1 + age * 0.25), clamp(age * 6) * clamp((y - level) / 30));
      });
      VLF.show(gauges, t, { at: T.balance, dur: 0.45, from: { opacity: 0, y: 40 }, ease: "outBack", out: T["water-in"] });
      gBottle.set(0.8);
      gTank.set(lerp(0.22, 0.8, prog(t, T.balance + 0.35, T.stop - T.balance - 0.2, "inOutCubic")));
      VLF.show(equals, t, { at: T.stop - 0.05, dur: 0.35, from: { opacity: 0, scale: 0.3 }, ease: "outBack", origin: [1485, 600] });
      headTag.draw(t, T.headspace + 0.35, T["water-in"]);

      // The molecules: appear, drift, make way for the jet, get dragged under, dissolve into dots.
      const push = prog(t, T.cross, 0.8, "inOutSine") * (1 - prog(t, pumpOff, 1.2));
      for (const mo of mols) {
        if (t < mo.at) {
          mo.m.set(t, { x: 0, y: 0, opacity: 0 });
          continue;
        }
        const pop = VLF.spring(t - mo.at, { stiffness: 260, damping: 13 });
        let x = mo.hx + 16 * Math.sin(t * 0.9 + mo.ph);
        let y = Y0 + 50 + (level - Y0 - 100) * mo.hy + 10 * Math.sin(t * 1.3 + mo.ph * 2);
        const dx = Math.abs(x - CX);
        if (dx < 110) x = lerp(x, CX + Math.sign(x - CX || 1) * (110 + 0.55 * dx), push);
        let mood = "calm",
          look = [Math.sin(t * 0.7 + mo.ph), 0],
          opacity = 1,
          scale = pop;
        if (t >= T.balance && t < T.stop + 0.8) mood = "squeezed";
        if (t >= T.cross && t < T.cross + 2.2 && Math.abs(x - CX) < 160) look = [x < CX ? 1 : -1, 0];
        if (mo.drag) {
          const dr = mo.drag;
          const grab = prog(t, T.drag + dr.k * 0.18, 0.5, "inCubic");
          const sink = prog(t, T.drag + dr.k * 0.18 + 0.5, 1.0, "outCubic");
          if (grab > 0) {
            const gx = lerp(x, CX + 10 * dr.side, grab),
              gy = lerp(y, level + 4, grab);
            x = lerp(gx, CX + dr.dx, sink);
            y = lerp(gy, level + dr.dy + 4 * Math.sin(t * 2 + dr.k), sink);
            mood = "surprised";
            look = [0, 1];
          }
          mo.endX = CX + dr.dx;
          mo.endY = level + dr.dy;
          const melt = prog(t, T.dissolve + dr.k * 0.32, 1.4, "inOutSine");
          if (melt > 0) {
            mood = "happy";
            scale = lerp(1, 0.2, melt);
            opacity = 1 - melt;
          }
        }
        mo.m.set(t, { x, y, scale, opacity, mood, look });
      }

      // The inlet and the jet: water line, magnifier, the jet itself, ripples, plume, circulation.
      VLF.drawOn(waterPipe, t, T["water-in"], 0.7, "inOutCubic");
      VLF.show(pump, t, { at: T["water-in"] + 0.35, dur: 0.4, from: { opacity: 0, scale: 0.3 }, ease: "outBack", origin: [1010, 170] });
      const spin = t < pumpOff ? (t - T["water-in"]) * 540 : (pumpOff - T["water-in"]) * 540 + 120 * (1 - Math.exp(-(t - pumpOff) * 3));
      blades.setAttribute("transform", `rotate(${(spin % 360).toFixed(2)} 1010 170)`);
      waterTag.draw(t, T["water-in"] + 0.3, T.look);
      VLF.show(loupe, t, {
        at: T.look,
        dur: 0.55,
        from: { opacity: 0, scale: 0.05, x: 760 - 1450, y: 250 - 540 },
        ease: "outBack",
        origin: [1450, 540],
        out: T.jet,
        outDur: 0.5,
        to: { opacity: 0, scale: 0.05, x: 760 - 1450, y: 250 - 540 },
      });
      VLF.show(cone, t, { at: T.look + 0.3, dur: 0.3 });
      VLF.show(dim, t, { at: T.hole, dur: 0.45, from: { opacity: 0, scale: 0.7 }, ease: "outBack", origin: [1450, 470] });
      for (const a of flowArrows) VLF.drawOn(a, t, T.squeeze, 0.5, "inOutCubic");
      VLF.drawOn(loupeJet, t, T.squeeze + 0.45, 0.6, "outCubic");
      const headY = lerp(262, level, prog(t, T.jet + 0.1, 0.4, "inCubic"));
      const tail = lerp(262, level, prog(t, pumpOff, 0.45, "inCubic"));
      jet.setAttribute("y1", tail.toFixed(1));
      jet.setAttribute("y2", headY.toFixed(1));
      jet.style.visibility = jetOn ? "visible" : "hidden";
      const hot = prog(t, T.cross, 0.3) * (1 - prog(t, T.plunge + 0.3, 0.6));
      jetGlow.setAttribute("y1", Math.max(tail, 262).toFixed(1));
      jetGlow.setAttribute("y2", level.toFixed(1));
      jetGlow.style.visibility = hot > 0.01 && jetOn ? "visible" : "hidden";
      jetGlow.setAttribute("opacity", (0.55 * hot).toFixed(3));
      jetTag.draw(t, T.cross + 0.2, T.drag);
      const hits = t >= T.jet + 0.5 && t < pumpOff + 0.3;
      ripples.forEach((e, k) => {
        const big = prog(t, T.plunge, 0.9, "outCubic");
        const ph = hits ? ((t - T.jet - 0.5) / 0.75 + k / 3) % 1 : 0;
        const burst = t >= T.plunge && t < T.plunge + 0.9 && k === 0;
        const rr = burst ? 30 + 170 * big : 18 + 100 * ph;
        e.setAttribute("cx", CX);
        e.setAttribute("cy", level.toFixed(1));
        e.setAttribute("rx", rr.toFixed(1));
        e.setAttribute("ry", (rr * 0.22).toFixed(1));
        e.setAttribute("opacity", (burst ? 1 - big : (1 - ph) * 0.8).toFixed(3));
        e.style.visibility = hits ? "visible" : "hidden";
      });
      const interf = prog(t, T.interfaces, 0.4) * (1 - prog(t, T.see, 0.6));
      const dense = t >= T.plunge ? 1 : 2;
      plume.forEach((b) => b.set(0, 0, 1, 0));
      if (t >= T.jet + 0.45) {
        const base = T.jet + 0.45;
        const first = Math.max(0, Math.floor((t - 2.3 - base) / 0.06));
        const last = Math.floor((Math.min(t, pumpOff) - base) / 0.06);
        for (let i = first; i <= last; i++) {
          if (i % dense) continue;
          const u = (t - (base + i * 0.06)) / 2.3;
          if (u < 0 || u >= 1) continue;
          const q = plumeSeed(i);
          let x, y;
          if (u < 0.35) {
            const v = E.outQuad(u / 0.35);
            x = CX + q.side * 8 * v + 6 * (q.jit - 0.5);
            y = level + q.depth * v;
          } else {
            const v = (u - 0.35) / 0.65;
            x = CX + q.side * (8 + q.spread * E.outCubic(v));
            y = level + q.depth * (1 - v * 1.05);
          }
          if (y < level + 3) continue;
          plume[i % plume.length].set(x, y, q.size, clamp(u * 12) * clamp((1 - u) * 6), interf);
        }
      }
      loops.forEach((lp) => {
        const on = prog(t, T.circulate, 0.6) * (1 - prog(t, pumpOff + 0.4, 0.8));
        const cx = CX + lp.s * 100,
          cy = level + 140,
          rr = 66;
        const a0 = -0.3 * Math.PI,
          a1 = 1.2 * Math.PI;
        const pt = (a) => [cx + rr * Math.cos(a) * lp.s, cy + rr * Math.sin(a)];
        const [x0, y0] = pt(a0),
          [x1, y1] = pt(a1);
        lp.p.setAttribute("d", `M${x0.toFixed(1)} ${y0.toFixed(1)} A${rr} ${rr} 0 1 ${lp.s > 0 ? 1 : 0} ${x1.toFixed(1)} ${y1.toFixed(1)}`);
        const tx = -Math.sin(a1) * lp.s,
          ty = Math.cos(a1);
        const nx = -ty,
          ny = tx;
        lp.head.setAttribute("d", `M${(x1 + tx * 22).toFixed(1)} ${(y1 + ty * 22).toFixed(1)} L${(x1 + nx * 14).toFixed(1)} ${(y1 + ny * 14).toFixed(1)} L${(x1 - nx * 14).toFixed(1)} ${(y1 - ny * 14).toFixed(1)} Z`);
        lp.g.setAttribute("transform", `rotate(${(lp.s * (t - T.circulate) * 120).toFixed(2)} ${cx} ${cy.toFixed(1)})`);
        lp.g.style.opacity = on.toFixed(3);
        lp.g.style.visibility = on > 0.01 ? "visible" : "hidden";
      });
      meetTag.draw(t, T.interfaces + 0.2, T.see);

      // Dissolved dots: the first three where the dragged CO₂ melted, then everywhere.
      const pulse2 = Math.max(prog(t, T["same-dots"], 0.12) * (1 - prog(t, T["same-dots"] + 0.12, 0.5)), prog(t, T["same-dots"] + 0.7, 0.12) * (1 - prog(t, T["same-dots"] + 0.82, 0.5)));
      dots.forEach((dd, k) => {
        const born = k < 3 ? T.dissolve + k * 0.32 + 0.9 : T.dots - 1.2 + (k - 3) * 0.06;
        if (t < born) return (dd.el.style.visibility = "hidden");
        dd.el.style.visibility = "visible";
        const x = k < 3 ? dragged[k].endX : X0 + 26 + (X1 - X0 - 52) * dd.rx;
        const y = k < 3 ? dragged[k].endY : level + 20 + (Y1 - level - 40) * dd.ry;
        dd.el.setAttribute("cx", x.toFixed(1));
        dd.el.setAttribute("cy", y.toFixed(1));
        dd.el.setAttribute("r", (4.5 * VLF.spring(t - born, { stiffness: 300, damping: 14 }) * (1 + 0.9 * pulse2)).toFixed(2));
        dd.el.setAttribute("fill", pulse2 > 0.2 ? C.accent : C.paper);
      });
      VLF.show(seeCard.g, t, { at: T.see, dur: 0.45, from: { opacity: 0, x: 80 }, ease: "outBack", out: T.level });
      VLF.show(drinkCard.g, t, { at: T.drink, dur: 0.45, from: { opacity: 0, x: 80 }, ease: "outBack", out: T.level });
      drinkRect.setAttribute("fill", mix(C.accent, "#FFC09A", pulse2));

      // The float rides up; the sensor lights; the signal stops the pump and the jet.
      VLF.show(rod, t, { at: T.float, dur: 0.35 });
      VLF.show(sensor, t, { at: T.float + 0.1, dur: 0.35, from: { opacity: 0, scale: 0.4 }, ease: "outBack", origin: [900, 393] });
      sensor.setAttribute("fill", mix("#081B5C", "#FF9152", prog(t, T.signal, 0.25)));
      const floatIn = prog(t, T.float, 0.45, "outBack");
      VLF.place(float, { x: 0, y: level - 2 * Math.sin(t * 3), opacity: clamp(floatIn * 2) });
      floatTag.draw(t, T.float + 0.25, T.signal + 0.2);
      sensorTag.draw(t, T.signal + 0.1, T.outside);
      sensorRings.forEach((c, k) => {
        const on = t >= T.signal && t < T.outside;
        const ph = on ? ((t - T.signal) / 0.8 + k / 2) % 1 : 0;
        c.setAttribute("r", (18 + 50 * ph).toFixed(1));
        c.setAttribute("opacity", (1 - ph).toFixed(3));
        c.style.visibility = on ? "visible" : "hidden";
      });
      VLF.drawOn(wire, t, T.pump, 0.45, "inOutCubic", T.outside, 0.4);
      pumpTag.draw(t, pumpOff, T.outside + 0.6);

      // Cold: the coil, liquid refrigerant, boiling, heat crossing in, the loop, the thermometer.
      for (const c of coil) {
        VLF.show(c.g, t, { at: T.outside + 0.05 * c.k, dur: 0.4, from: { opacity: 0, scale: 0.2 }, ease: "outBack", origin: [c.x, c.y] });
        const liq = prog(t, T.coil + 0.04 * c.k, 0.4);
        const boil = prog(t, T.boil + 0.03 * c.k, 0.5);
        c.liquid.setAttribute("r", (9 * liq * (1 - 0.55 * boil)).toFixed(2));
        c.liquid.style.visibility = liq > 0.01 ? "visible" : "hidden";
        c.puffs.forEach((p, k) => {
          const ph = (((t - T.boil) * 1.6 + k * 0.5 + c.k * 0.13) % 1 + 1) % 1;
          p.setAttribute("cx", (c.x + (k ? 6 : -6)).toFixed(1));
          p.setAttribute("cy", (c.y + 8 - 16 * ph).toFixed(1));
          p.setAttribute("r", (2 + 4 * ph * boil).toFixed(2));
          p.style.visibility = boil > 0.05 ? "visible" : "hidden";
          p.setAttribute("opacity", (1 - ph).toFixed(3));
        });
      }
      coilTag.draw(t, T.coil + 0.3, T.layers);
      boilTag.draw(t, T.boil + 0.25, T.layers);
      for (const h of heat) {
        const u = (t - h.tb) / 1.4;
        if (u < 0 || u >= 1 || t > T.chill + 1.5) {
          h.el.style.visibility = "hidden";
          continue;
        }
        const y0 = level + 30 + (Y1 - level - 60) * h.yf;
        const tx = h.side < 0 ? 534 : 986;
        const v = E.inOutSine(u);
        h.el.style.visibility = "visible";
        h.el.setAttribute("cx", lerp(h.x, tx, v).toFixed(1));
        h.el.setAttribute("cy", lerp(y0, clamp(y0, 340, 760), v).toFixed(1));
        h.el.setAttribute("opacity", (clamp(u * 8) * clamp((1 - u) * 5)).toFixed(3));
      }
      VLF.show(layers, t, { at: T.layers, dur: 0.45, from: { opacity: 0, x: 80 }, ease: "outBack", out: T.loop });
      bands.forEach((b, k) => VLF.show(b, t, { at: T.layers + 0.12 * k, dur: 0.35, from: { opacity: 0, x: 40 }, ease: "outBack" }));
      VLF.drawOn(heatArrow, t, T.layers + 0.6, 0.8, "inOutCubic");
      VLF.show(heatHead, t, { at: T.layers + 1.3, dur: 0.25, from: { opacity: 0, scale: 0.3 }, ease: "outBack", origin: [1730, 750] });
      VLF.show(loopCard, t, { at: T.loop, dur: 0.45, from: { opacity: 0, x: 80 }, ease: "outBack", out: T["hold-more"] });
      VLF.drawOn(loopPath, t, T.loop + 0.2, 0.9, "inOutCubic");
      waves.forEach((w, k) => VLF.show(w, t, { at: awayAt + 0.1 * k, dur: 0.4, from: { opacity: 0, y: 20 }, ease: "outBack" }));
      if (!loopPath.__total) loopPath.__total = loopPath.getTotalLength();
      loopDots.forEach((dd, k) => {
        const on = t >= T.loop + 0.9 && t < T["hold-more"];
        dd.style.visibility = on ? "visible" : "hidden";
        if (!on) return;
        const p = loopPath.getPointAtLength((((t - T.loop) * 160 + (k * loopPath.__total) / 10) % loopPath.__total + loopPath.__total) % loopPath.__total);
        dd.setAttribute("cx", p.x.toFixed(1));
        dd.setAttribute("cy", p.y.toFixed(1));
        dd.setAttribute("fill", p.y < 530 ? C.accent : "#8FB4FF");
      });
      VLF.show(thermo, t, { at: T.chill - 0.5, dur: 0.45, from: { opacity: 0, x: -50 }, ease: "outBack", out: T.together + 1.5 });
      const drop = prog(t, T.chill, 1.6, "inOutCubic");
      const mh = lerp(300, 110, drop);
      mercury.setAttribute("y", (718 - mh).toFixed(1));
      mercury.setAttribute("height", mh.toFixed(1));
      const mcol = mix(C.accent, "#8FB4FF", drop);
      mercury.setAttribute("fill", mcol);
      bulb.setAttribute("fill", mcol);
      VLF.show(snow, t, { at: T.chill + 1.0, dur: 0.4, from: { opacity: 0, scale: 0.2 }, ease: "outBack" });

      // Warm against cold; then all three together.
      VLF.show(warmCold, t, { at: T["hold-more"], dur: 0.45, from: { opacity: 0, x: 80 }, ease: "outBack", out: T.together });
      escapees.forEach((m, k) => {
        const on = t >= T["hold-more"] + 0.3 && t < T.together;
        const u = on ? (((t - T["hold-more"] - 0.3) / 1.6 + k / 3) % 1) : 0;
        m.set(t, { x: 1290 + k * 34, y: lerp(600, 280, u), opacity: on ? clamp((1 - u) * 3) * clamp(u * 8) : 0, mood: "surprised", look: [0, -1] });
      });
      keepers.forEach((m, k) => m.set(t, { x: 1610 + k * 80, y: 560 + k * 50, opacity: t >= T["hold-more"] + 0.5 && t < T.together ? 1 : 0, mood: "happy" }));
      tiles.forEach((tile, k) => VLF.show(tile.g, t, { at: pressWords[k] - 0.05, dur: 0.4, from: { opacity: 0, scale: 0.3, y: 30 }, ease: "outBack", origin: [tile.cx, 475] }));
      VLF.drawOn(underline, t, pressWords[3], 0.5, "inOutCubic");
      VLF.show(together, t, { at: pressWords[3] + 0.1, dur: 0.4, from: { opacity: 0, y: 24 }, ease: "outBack" });
    };
  });

  // ------------------------------------------------------------------ pour: two streams, one glass, the wordmark
  VLF.scene("pour", { from: "next-pour", enter: "fade", enterDur: 0.35 }, (root) => {
    const svg = VLF.svgLayer(root);
    const T = {};
    for (const c of VLF.cues) T[c.id] = c.start;
    VLF.s("rect", { x: 240, y: 700, width: 900, height: 30, rx: 8, fill: "rgba(220,230,255,0.28)" }, svg);
    const faucet = HSM.faucet(svg, { x: 700, y: 700 });
    const [sx, sy] = faucet.spout;
    const baseX = 700 + (316 - 504) * 0.62;
    const waterLine = VLF.s("path", { d: `M${baseX - 16} 872 V706`, fill: "none", stroke: C.paper, "stroke-width": 16, "stroke-linecap": "round" }, svg);
    const flavorLine = VLF.s("path", { d: `M1060 872 V800 Q1060 780 1040 780 H${baseX + 36} Q${baseX + 16} 780 ${baseX + 16} 760 V706`, fill: "none", stroke: C.accent, "stroke-width": 16, "stroke-linecap": "round" }, svg);
    const lineDots = Array.from({ length: 7 }, () => VLF.s("circle", { r: 5, fill: C.water }, svg));
    const coreLabel = VLF.s("text", { class: "t-sub", x: baseX - 40, y: 860, "font-size": 34, fill: C.paper, "text-anchor": "end" }, svg, "from the cold core");
    const streamW = VLF.s("rect", { x: sx - 15, y: sy, width: 14, height: 0, rx: 7, fill: C.paper }, svg);
    const streamF = VLF.s("rect", { x: sx + 1, y: sy, width: 14, height: 0, rx: 7, fill: C.accent }, svg);
    const glass = HSM.glass(svg, { x: sx, y: 696, w: 150, h: 210, seed: 8 });
    const twoTag = HSM.tag(svg, { x: 1110, y: 470, text: "TWO STREAMS", sub: "one glass", to: [sx + 24, 540], size: 44 });
    const mark = VLF.el("img", { src: "../_shared/wordmark-reverse.svg", alt: "", style: { position: "absolute", left: "1060px", top: "250px", width: "800px" } }, root);
    const tagline = VLF.el("div", { class: "t-label", style: { position: "absolute", left: "1068px", top: "600px", fontSize: "76px", color: C.accent } }, root, "Cold soda, on tap.");
    return (t) => {
      VLF.drawOn(waterLine, t, T["next-pour"] + 0.2, 0.8, "inOutCubic");
      VLF.show(coreLabel, t, { at: T["next-pour"] + 0.5, dur: 0.4, from: { opacity: 0, x: -30 }, out: T.brand });
      VLF.drawOn(flavorLine, t, T.flavor, 0.8, "inOutCubic");
      lineDots.forEach((dd, k) => {
        const on = t >= T["next-pour"] + 0.9;
        dd.style.visibility = on ? "visible" : "hidden";
        dd.setAttribute("cx", (baseX - 16).toFixed(1));
        dd.setAttribute("cy", (872 - (((t - T["next-pour"]) * 48 + k * 24) % 168)).toFixed(1));
      });
      faucet.lever(-38 * prog(t, T.flavor + 0.5, 0.5, "outBack"));
      const level = prog(t, T.fill, 1.8, "outCubic") * 0.86;
      const top = 696 - 210 * level;
      streamW.setAttribute("height", Math.max(0, (top - sy) * prog(t, T.fill - 0.4, 0.3)).toFixed(1));
      streamF.setAttribute("height", Math.max(0, (top - sy) * prog(t, T.fill - 0.25, 0.3)).toFixed(1));
      glass.set(t, level, C.accent);
      twoTag.draw(t, T.flavor + 0.9, T.brand - 0.2);
      VLF.show(mark, t, { at: T.brand, dur: 0.6, from: { opacity: 0, y: 30 }, ease: "outBack" });
      VLF.show(tagline, t, { at: T.tagline, dur: 0.5, from: { opacity: 0, y: 24 }, ease: "outBack" });
    };
  });
})();
