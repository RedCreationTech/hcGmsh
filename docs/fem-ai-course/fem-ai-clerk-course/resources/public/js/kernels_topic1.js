// =============================================================================
// Topic 1: AI-Driven Finite Element Simulation (8 Interactive Numerical Kernels)
// Browser-side physics and ML visualizations with no external dependencies.
// =============================================================================
window.KERNELS = window.KERNELS || {};

// Shared crisp dark-navy canvas helpers (matching sicm-emmy/visual-book style)
window.V = {
  sans: '"PingFang SC", "Microsoft YaHei", system-ui, sans-serif',
  mono: 'ui-monospace, SFMono-Regular, Menlo, Consolas, "PingFang SC", "Microsoft YaHei", monospace',
  bg: '#101f32', panel: '#152840', grid: '#243b55', axis: '#6d8aa8',
  ink: '#e8f1f8', sub: '#93adc6', mint: '#6be0c0', cyan: '#38bdf8',
  amber: '#fbbf24', rose: '#fb7185', violet: '#a78bfa', green: '#4ade80',
  clear(ctx, w, h) {
    ctx.fillStyle = this.bg;
    ctx.fillRect(0, 0, w, h);
  },
  box(ctx, x, y, w, h, title) {
    ctx.fillStyle = this.panel;
    ctx.strokeStyle = '#28425e';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, 8);
    ctx.fill();
    ctx.stroke();
    if (title) {
      ctx.fillStyle = '#c8ddf0';
      ctx.font = '600 13px ' + this.sans;
      ctx.textAlign = 'left';
      ctx.fillText(title, x + 12, y + 21);
    }
  },
  axes(ctx, x, y, w, h, xl, yl, xmin, xmax, ymin, ymax) {
    const px = x + 46, py = y + 32, pw = w - 62, ph = h - 62;
    ctx.strokeStyle = this.grid; ctx.lineWidth = 1;
    ctx.font = '11px ' + this.mono;
    for (let i = 0; i <= 4; i++) {
      const u = i / 4;
      const gy = py + ph - u * ph;
      ctx.beginPath(); ctx.moveTo(px, gy); ctx.lineTo(px + pw, gy); ctx.stroke();
      ctx.fillStyle = this.sub; ctx.textAlign = 'right';
      ctx.fillText((ymin + u * (ymax - ymin)).toPrecision(3), px - 6, gy + 4);
      const gx = px + u * pw;
      ctx.beginPath(); ctx.moveTo(gx, py); ctx.lineTo(gx, py + ph); ctx.stroke();
      ctx.textAlign = 'center';
      ctx.fillText((xmin + u * (xmax - xmin)).toPrecision(3), gx, py + ph + 15);
    }
    ctx.strokeStyle = this.axis; ctx.lineWidth = 1.4;
    ctx.beginPath(); ctx.moveTo(px, py); ctx.lineTo(px, py + ph); ctx.lineTo(px + pw, py + ph); ctx.stroke();
    ctx.fillStyle = '#b9d1e8'; ctx.font = '600 11px ' + this.sans;
    ctx.textAlign = 'center';
    ctx.fillText(xl, px + pw / 2, y + h - 8);
    ctx.save(); ctx.translate(x + 13, py + ph / 2); ctx.rotate(-Math.PI / 2);
    ctx.fillText(yl, 0, 0); ctx.restore();
    return {
      px, py, pw, ph,
      sx: v => px + ((v - xmin) / Math.max(1e-9, xmax - xmin)) * pw,
      sy: v => py + ph - ((v - ymin) / Math.max(1e-9, ymax - ymin)) * ph
    };
  },
  line(ctx, pts, sx, sy, color, width = 2.2, dash = []) {
    if (pts.length < 2) return;
    ctx.save();
    ctx.strokeStyle = color; ctx.lineWidth = width; ctx.setLineDash(dash);
    ctx.beginPath();
    pts.forEach((p, i) => {
      const X = sx(p[0]), Y = sy(p[1]);
      if (i === 0) ctx.moveTo(X, Y); else ctx.lineTo(X, Y);
    });
    ctx.stroke();
    ctx.restore();
  },
  heatColor(u) {
    const t = Math.max(0, Math.min(1, u));
    // Deep blue -> cyan -> green -> amber -> crimson
    const stops = [
      [18, 52, 128], [14, 165, 233], [34, 197, 94], [250, 204, 21], [239, 68, 68]
    ];
    const p = t * (stops.length - 1), i = Math.min(stops.length - 2, Math.floor(p)), f = p - i;
    const c = [0, 1, 2].map(k => Math.round(stops[i][k] + f * (stops[i + 1][k] - stops[i][k])));
    return `rgb(${c[0]},${c[1]},${c[2]})`;
  },
  solveLinear(A, b) {
    const n = b.length;
    const M = A.map((r, i) => [...r, b[i]]);
    for (let i = 0; i < n; i++) {
      let piv = i;
      for (let r = i + 1; r < n; r++) if (Math.abs(M[r][i]) > Math.abs(M[piv][i])) piv = r;
      [M[i], M[piv]] = [M[piv], M[i]];
      const d = Math.abs(M[i][i]) < 1e-12 ? 1e-12 : M[i][i];
      for (let c = i; c <= n; c++) M[i][c] /= d;
      for (let r = 0; r < n; r++) if (r !== i) {
        const f = M[r][i];
        for (let c = i; c <= n; c++) M[r][c] -= f * M[i][c];
      }
    }
    return M.map(r => r[n]);
  }
};

(() => {
  'use strict';

  const V = window.V;
  const W = 960, H = 520, TAU = 2 * Math.PI;
  const border = '#29435c', plotBg = '#101f32', faint = '#adc2d6';
  const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, v));
  const mix = (a, b, u) => a + (b - a) * u;
  const phase = t => clamp(Number.isFinite(t) ? t : 0);
  const mean = arr => arr.reduce((a, b) => a + b, 0) / arr.length;
  const fixed = (v, n = 2) => (Math.abs(v) < 0.5 * 10 ** -n ? 0 : v).toFixed(n);
  const signed = (v, n = 2) => (v >= 0.5 * 10 ** -n ? '+' : '') + fixed(v, n);
  const curve = (a, b, n, fn) => Array.from({ length: n + 1 }, (_, i) => {
    const x = mix(a, b, i / n);
    return [x, fn(x)];
  });

  function seeded(seed) {
    return () => {
      seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
      return seed / 4294967296;
    };
  }

  function memo(compute) {
    let keys = [], value;
    return (...args) => {
      if (!value || args.some((arg, i) => arg !== keys[i])) {
        value = compute(...args);
        keys = args;
      }
      return value;
    };
  }

  function text(ctx, value, x, y, options = {}) {
    const { color = V.ink, size = 12, weight = 500, align = 'left', mono = false, maxWidth } = options;
    ctx.fillStyle = color;
    ctx.textAlign = align;
    ctx.textBaseline = 'middle';
    ctx.font = `${Math.round(weight / 100) * 100} ${size}px ${mono ? V.mono : V.sans}`;
    const width = maxWidth ? ctx.measureText(value).width : 0;
    if (maxWidth && width > maxWidth) {
      ctx.save();
      ctx.translate(x, y);
      ctx.scale(maxWidth / width, 1);
      ctx.fillText(value, 0, 0);
      ctx.restore();
    } else {
      ctx.fillText(value, x, y);
    }
  }

  function rounded(ctx, x, y, w, h, radius, fill, stroke) {
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, radius);
    if (fill) {
      ctx.fillStyle = fill;
      ctx.fill();
    }
    if (stroke) {
      ctx.strokeStyle = stroke;
      ctx.lineWidth = 1;
      ctx.stroke();
    }
  }

  function gradient(ctx, x0, y0, x1, y1, a, b) {
    const g = ctx.createLinearGradient(x0, y0, x1, y1);
    g.addColorStop(0, a);
    g.addColorStop(1, b);
    return g;
  }

  function stroke(ctx, points, color, width = 1, dash = []) {
    V.line(ctx, points, x => x, y => y, color, width, dash);
  }

  function dot(ctx, x, y, r, color, outline, glow = false) {
    ctx.save();
    if (glow) {
      ctx.shadowColor = color;
      ctx.shadowBlur = 10;
    }
    ctx.beginPath();
    ctx.arc(x, y, r, 0, TAU);
    ctx.fillStyle = color;
    ctx.fill();
    if (outline) {
      ctx.shadowBlur = 0;
      ctx.strokeStyle = outline;
      ctx.lineWidth = 1.25;
      ctx.stroke();
    }
    ctx.restore();
  }

  function polygon(ctx, pts, fill) {
    if (!pts.length) return;
    ctx.beginPath();
    ctx.moveTo(...pts[0]);
    pts.slice(1).forEach(pt => ctx.lineTo(...pt));
    ctx.closePath();
    ctx.fillStyle = fill;
    ctx.fill();
  }

  function arrow(ctx, a, b, color, width = 1.5, tip = 7) {
    const theta = Math.atan2(b[1] - a[1], b[0] - a[0]);
    stroke(ctx, [a, b], color, width);
    polygon(ctx, [b, [b[0] - tip * Math.cos(theta - 0.46), b[1] - tip * Math.sin(theta - 0.46)],
      [b[0] - tip * Math.cos(theta + 0.46), b[1] - tip * Math.sin(theta + 0.46)]], color);
  }

  function badge(ctx, value, x, y, color) {
    ctx.font = '700 11px ' + V.sans;
    const w = ctx.measureText(value).width + 30;
    rounded(ctx, x - w, y - 12, w, 24, 12, color + '17', color + '65');
    dot(ctx, x - w + 13, y, 2.7, color);
    text(ctx, value, x - w + 23, y, { size: 11, weight: 650, color });
  }

  function header(ctx, title, subtitle, status, color = V.mint) {
    text(ctx, title, 20, 25, { size: 23, weight: 680, maxWidth: 714 });
    text(ctx, subtitle, 21, 49, { color: faint, size: 11.5, maxWidth: 763 });
    badge(ctx, status, 939, 27, color);
  }

  function panel(ctx, x, y, w, h, title, side = '') {
    rounded(ctx, x, y, w, h, 10, gradient(ctx, x, y, x, y + h, '#192d45', '#14263c'), border);
    text(ctx, title, x + 15, y + 20, { size: 13.5, weight: 660, maxWidth: side ? w * 0.58 : w - 30 });
    if (side) text(ctx, side, x + w - 15, y + 20, { align: 'right', color: faint, size: 10.5, maxWidth: w * 0.34 });
  }

  function legend(ctx, x, y, entries, size = 10.5) {
    for (const [label, color, style] of entries) {
      if (style === 'dot') dot(ctx, x + 7, y, 3, color, plotBg);
      else if (style === 'band') rounded(ctx, x, y - 4, 14, 8, 2, color + '40', color + '90');
      else stroke(ctx, [[x, y], [x + 14, y]], color, 1.8, style === 'dash' ? [4, 3] : []);
      text(ctx, label, x + 20, y, { color: faint, size });
      x += 20 + ctx.measureText(label).width + 13;
    }
  }

  function contains({ x, y, w, h }, p) {
    return p.mx >= x && p.mx <= x + w && p.my >= y && p.my <= y + h;
  }

  const tick = v => {
    const a = Math.abs(v);
    if (a && (a < 0.01 || a >= 10000)) return v.toExponential(0);
    return String(Number(v.toPrecision(3)));
  };
  const ticks = (a, b, n) => Array.from({ length: n + 1 }, (_, i) => mix(a, b, i / n));

  function axes(ctx, x, y, w, h, config) {
    const { xr, yr, xl, yl, xt = ticks(...xr, 4), yt = ticks(...yr, 4),
      fmtX = tick, fmtY = tick, log = false, background = true, grid = true } = config;
    const y0 = log ? Math.log10(yr[0]) : yr[0];
    const y1 = log ? Math.log10(yr[1]) : yr[1];
    const a = {
      x, y, w, h,
      sx: v => x + w * (v - xr[0]) / (xr[1] - xr[0]),
      sy: v => y + h * (1 - ((log ? Math.log10(v) : v) - y0) / (y1 - y0)),
      vx: px => mix(...xr, (px - x) / w),
      vy: py => log ? 10 ** mix(y0, y1, 1 - (py - y) / h) : mix(...yr, 1 - (py - y) / h)
    };
    if (background) {
      ctx.fillStyle = plotBg;
      ctx.fillRect(x, y, w, h);
    }
    const pixel = v => Math.floor(v) + 0.5;
    xt.forEach(value => {
      const sx = pixel(a.sx(value));
      if (grid) stroke(ctx, [[sx, y], [sx, y + h]], V.grid);
      text(ctx, fmtX(value), sx, y + h + 13, { align: 'center', color: faint, size: 9.5, mono: true });
    });
    yt.forEach(value => {
      const sy = pixel(a.sy(value));
      if (grid) stroke(ctx, [[x, sy], [x + w, sy]], value === 0 ? '#3a5673' : V.grid);
      text(ctx, fmtY(value), x - 7, sy, { align: 'right', color: faint, size: 9.5, mono: true });
    });
    ctx.strokeStyle = '#4a647f';
    ctx.lineWidth = 1;
    ctx.strokeRect(pixel(x), pixel(y), Math.floor(w), Math.floor(h));
    text(ctx, xl, x + w / 2, y + h + 26, { align: 'center', color: V.ink, size: 10.5 });
    ctx.save();
    ctx.translate(x - (log ? 42 : 45), y + h / 2);
    ctx.rotate(-Math.PI / 2);
    text(ctx, yl, 0, 0, { align: 'center', color: V.ink, size: 10.5 });
    ctx.restore();
    return a;
  }

  function clipped(ctx, a, fn) {
    ctx.save();
    ctx.beginPath();
    ctx.rect(a.x, a.y, a.w, a.h);
    ctx.clip();
    fn();
    ctx.restore();
  }

  function line(ctx, a, points, color, width = 2, dash = []) {
    V.line(ctx, points, a.sx, a.sy, color, width, dash);
  }

  function band(ctx, a, upper, lower, fill) {
    const project = ([x, y]) => [a.sx(x), a.sy(y)];
    polygon(ctx, upper.map(project).concat(lower.slice().reverse().map(project)), fill);
  }

  function hairline(ctx, area, x, y) {
    stroke(ctx, [[x, area.y], [x, area.y + area.h]], '#e8f1f8aa', 1, [3, 4]);
    stroke(ctx, [[area.x, y], [area.x + area.w, y]], '#e8f1f864', 1, [3, 4]);
  }

  function probe(ctx, a, inter, format, readX, readY, idle, width) {
    let value = idle;
    if (contains(a, inter)) {
      hairline(ctx, a, inter.mx, inter.my);
      value = format(a.vx(inter.mx), a.vy(inter.my));
    }
    text(ctx, value, readX, readY, { color: faint, mono: true, size: 10.5, maxWidth: width });
  }

  function playhead(ctx, a, x, values) {
    const px = a.sx(x);
    clipped(ctx, a, () => {
      stroke(ctx, [[px, a.y], [px, a.y + a.h]], '#86b7d2a0', 1, [4, 4]);
      values.forEach(([y, color]) => dot(ctx, px, a.sy(y), 3.7, color, plotBg, true));
    });
  }

  function sample(points, x) {
    let lo = 0, hi = points.length - 1;
    if (x <= points[lo][0]) return points[lo][1];
    if (x >= points[hi][0]) return points[hi][1];
    while (hi - lo > 1) {
      const mid = (lo + hi) >> 1;
      if (points[mid][0] <= x) lo = mid;
      else hi = mid;
    }
    return mix(points[lo][1], points[hi][1], (x - points[lo][0]) / (points[hi][0] - points[lo][0]));
  }

  function bar(ctx, x, y, w, h, fraction, color) {
    rounded(ctx, x, y, w, h, h / 2, '#0e1f32');
    const fill = Math.max(0, w * clamp(fraction));
    if (fill) rounded(ctx, x, y, fill, h, Math.min(h, fill) / 2, gradient(ctx, x, y, x + w, y, color + '65', color));
  }

  function colorbar(ctx, x, y, w, h, palette, values, label, vertical = false) {
    const g = vertical ? ctx.createLinearGradient(x, y + h, x, y) : ctx.createLinearGradient(x, y, x + w, y);
    for (let i = 0; i <= 24; i++) g.addColorStop(i / 24, palette(i / 24));
    rounded(ctx, x, y, w, h, 3, g, '#e8f1f850');
    values.forEach((v, i) => {
      const f = i / (values.length - 1);
      const tx = vertical ? x + w + 7 : x + w * f;
      const ty = vertical ? y + h * (1 - f) : y + h + 11;
      text(ctx, tick(v), tx, ty, { color: faint, size: 9.5, mono: true, align: vertical ? 'left' : 'center' });
    });
    text(ctx, label, vertical ? x - 3 : x + w / 2, vertical ? y - 16 : y - 11,
      { color: V.ink, size: 10, align: vertical ? 'left' : 'center' });
  }

  function palette(stops, value) {
    const t = clamp(value) * (stops.length - 1);
    const i = Math.min(stops.length - 2, Math.floor(t));
    return `rgb(${stops[i].map((v, c) => Math.round(mix(v, stops[i + 1][c], t - i))).join(',')})`;
  }

  const thermalColor = u => palette([[31, 33, 86], [46, 79, 151], [29, 139, 162], [81, 188, 140], [248, 218, 100]], u);
  const forceColor = u => palette([[247, 116, 137], [153, 130, 160], [112, 160, 186], [69, 224, 214]], u);

  // The existing page still calls draw with five arguments. Share one pointer handler per canvas.
  const canvases = new WeakMap();
  function canvasPointer(ctx, name, w, h, p, t) {
    const el = ctx.canvas;
    if (!el || typeof el.addEventListener !== 'function') return {};
    let state = canvases.get(el);
    if (!state) {
      state = { inter: { mx: -1, my: -1 }, frame: null, pending: false };
      canvases.set(el, state);
      const redraw = () => {
        if (state.pending || !state.frame) return;
        state.pending = true;
        window.requestAnimationFrame(() => {
          state.pending = false;
          const frame = state.frame;
          if (!frame) return;
          if (typeof CHAPTERS !== 'undefined' && typeof curIdx !== 'undefined' &&
              CHAPTERS[curIdx]?.kernel !== frame.name) return;
          window.KERNELS[frame.name].draw(ctx, frame.w, frame.h, frame.p, frame.t);
        });
      };
      el.addEventListener('pointermove', e => {
        const rect = el.getBoundingClientRect();
        if (!rect.width || !rect.height) return;
        state.inter.mx = (e.clientX - rect.left) * el.width / rect.width;
        state.inter.my = (e.clientY - rect.top) * el.height / rect.height;
        redraw();
      });
      el.addEventListener('pointerleave', () => {
        state.inter.mx = state.inter.my = -1;
        redraw();
      });
    }
    state.frame = { name, w, h, p, t };
    return state.inter;
  }

  function install(name, render) {
    window.KERNELS[name] = {
      draw(ctx, w, h, p, t, inter) {
        const supplied = inter != null;
        inter = inter || {};
        if (!supplied) inter = canvasPointer(ctx, name, w, h, p, t);
        const pointer = {
          mx: Number.isFinite(inter.mx) && inter.mx >= 0 ? inter.mx * W / w : -1,
          my: Number.isFinite(inter.my) ? inter.my * H / h : -1
        };
        ctx.save();
        ctx.scale(w / W, h / H);
        ctx.lineJoin = ctx.lineCap = 'round';
        V.clear(ctx, W, H);
        try {
          return render(ctx, p, phase(t), pointer);
        } finally {
          ctx.restore();
        }
      }
    };
  }

  function support(ctx, x, y, roller = false) {
    stroke(ctx, [[x, y], [x - 11, y + 14], [x + 11, y + 14], [x, y]], faint, 1.2);
    if (roller) [-6, 6].forEach(dx => dot(ctx, x + dx, y + 17, 2, faint));
    const base = y + (roller ? 20 : 15);
    stroke(ctx, [[x - 16, base], [x + 16, base]], faint);
    for (let dx = -12; dx <= 16; dx += 7) stroke(ctx, [[x + dx, base], [x + dx - 4, base + 5]], '#597894');
  }

  function fixedEnd(ctx, x, y, height) {
    stroke(ctx, [[x, y - height / 2], [x, y + height / 2]], faint, 2);
    for (let dy = -height / 2 + 4; dy <= height / 2; dy += 7) {
      stroke(ctx, [[x - 7, y + dy + 5], [x, y + dy]], '#597894');
    }
  }

  function gauge(ctx, x, y, w, u, stops, marks, color) {
    const g = ctx.createLinearGradient(x, y, x + w, y);
    stops.forEach(([at, c]) => g.addColorStop(at, c));
    rounded(ctx, x, y, w, 7, 3, g);
    marks.forEach(([at, label]) => {
      const px = x + at * w;
      stroke(ctx, [[px, y + 8], [px, y + 12]], '#a1b8d099');
      text(ctx, label, px, y + 22, { color: faint, size: 9.5, mono: true, align: 'center' });
    });
    const px = x + clamp(u) * w;
    polygon(ctx, [[px - 5, y - 7], [px + 5, y - 7], [px, y - 1]], color);
  }

  // 1.1 · Two cantilever modes coupled to a trolley and suspended payload.
  function cantileverMode(beta) {
    const c = (Math.cosh(beta) + Math.cos(beta)) / (Math.sinh(beta) + Math.sin(beta));
    const raw = u => Math.cosh(beta * u) - Math.cos(beta * u) -
      c * (Math.sinh(beta * u) - Math.sin(beta * u));
    const tip = raw(1);
    return { shape: u => raw(u) / tip, curvature: 2 * beta * beta / tip };
  }

  const beamModes = [1.875104, 4.694091].map(cantileverMode);
  const craneHistory = memo((massT, speed, eiScale, cable) => {
    const length = 20, EI = 4.2e9 * eiScale, rho = 420, gravity = 9.81;
    const modalMass = rho * length / 4, mass = massT * 1000;
    const frequencies = [1.875104, 4.694091].map(b => b * b * Math.sqrt(EI / rho) / length ** 2);
    const accelTime = 1.6, coastEnd = Math.min(6.2, (length - 4.5) / speed);
    const stopTime = coastEnd + accelTime;
    const at = s => s < accelTime ? speed / accelTime : s >= coastEnd && s < stopTime ? -speed / accelTime : 0;
    const position = s => {
      if (s < accelTime) return 2.5 + speed * s * s / (2 * accelTime);
      if (s < coastEnd) return 2.5 + speed * (s - accelTime / 2);
      const brake = Math.min(accelTime, s - coastEnd);
      return 2.5 + speed * (coastEnd - accelTime / 2 + brake - brake * brake / (2 * accelTime));
    };
    const q = beamModes.map((m, i) => mass * gravity * m.shape(2.5 / length) / (modalMass * frequencies[i] ** 2));
    const v = [0, 0], acc = [0, 0];
    const dt = 0.01, hist = [];
    let theta = 0, thetaDot = 0;
    for (let i = 0; i <= 1000; i++) {
      const s = i * dt, x = position(s), ax = at(s);
      const tipAcc = acc[0] + acc[1];
      const moment = (rho * gravity * length ** 2 / 2 + EI / length ** 2 *
        beamModes.reduce((sum, m, j) => sum + m.curvature * q[j], 0)) / 1000;
      if (i % 4 === 0) hist.push({ s, x, theta, q: q.slice(), moment, tipAcc });
      const shapes = beamModes.map(m => m.shape(x / length));
      const cos = Math.cos(theta), sin = Math.sin(theta);
      const verticalLoad = mass * (gravity * cos - ax * sin + cable * thetaDot ** 2) * cos;
      const predictor = frequencies.map((omega, j) => {
        const damping = 0.07 * omega, stiffness = omega ** 2;
        const qPred = q[j] + dt * v[j] + dt * dt * acc[j] / 4;
        const vPred = v[j] + dt * acc[j] / 2;
        const denominator = 1 + damping * dt / 2 + stiffness * dt * dt / 4;
        return {
          qPred, vPred,
          scaledForce: (verticalLoad * shapes[j] / modalMass - damping * vPred - stiffness * qPred) / denominator,
          addedMass: mass * cos ** 2 * shapes[j] / (modalMass * denominator)
        };
      });
      // Implicitly include the payload's added mass in the two-mode Newmark solve.
      const projectedForce = predictor.reduce((sum, r, j) => sum + shapes[j] * r.scaledForce, 0);
      const projectedMass = predictor.reduce((sum, r, j) => sum + shapes[j] * r.addedMass, 1);
      const trolleyVerticalAcceleration = projectedForce / projectedMass;
      predictor.forEach(({ qPred, vPred, scaledForce, addedMass }, j) => {
        acc[j] = scaledForce - addedMass * trolleyVerticalAcceleration;
        q[j] = qPred + dt * dt * acc[j] / 4;
        v[j] = vPred + dt * acc[j] / 2;
      });
      thetaDot += dt * (-(gravity - trolleyVerticalAcceleration) / cable * sin - ax / cable * cos - 0.07 * thetaDot);
      theta += dt * thetaDot;
    }
    const displacement = (row, u) => beamModes.reduce((sum, mode, i) => sum + mode.shape(u) * row.q[i], 0);
    const envelope = curve(0, 1, 40, u => {
      const displacements = hist.map(row => displacement(row, u));
      return [Math.min(...displacements), Math.max(...displacements)];
    });
    const maxDeflection = Math.max(...envelope.map(([, limits]) => Math.max(...limits.map(Math.abs))));
    const maxSwing = Math.max(...hist.map(r => Math.abs(r.theta))) * 360 / TAU;
    return { hist, displacement, envelope, maxDeflection, maxSwing, frequencies, coastEnd, stopTime };
  });

  function waveform(ctx, y, title, color, unit, data, current, yr, format) {
    panel(ctx, 562, y, 382, 214, title, unit);
    const a = axes(ctx, 628, y + 44, 297, 113, { xr: [0, 10], yr, xl: '时间 (s)', yl: unit, fmtY: format });
    clipped(ctx, a, () => {
      const zero = clamp(0, ...yr);
      band(ctx, a, data, [[0, zero], [10, zero]], gradient(ctx, 0, a.y, 0, a.y + a.h, color + '36', color + '0a'));
      line(ctx, a, data, color, 1.9);
    });
    playhead(ctx, a, current, [[sample(data, current), color]]);
    return a;
  }

  install('crane_fem_mbd', (ctx, p, t, inter) => {
    const [mass, speed, ei, cable] = p;
    const model = craneHistory(mass, speed, ei, cable);
    const { hist, displacement, envelope, maxDeflection, frequencies } = model;
    const time = t * 10, row = hist[Math.round(t * (hist.length - 1))];
    const stage = time < 1.6 ? ['加速中', V.cyan] : time < model.coastEnd ? ['运行中', V.mint] :
      time < model.stopTime ? ['制动中', V.amber] : ['余振衰减', V.violet];

    header(ctx, '塔式起重机 · 柔性多体动力学',
      '悬臂梁降阶模型 · 保留前两阶弯曲模态，模拟小车运行与吊载摆动', ...stage);
    panel(ctx, 16, 68, 534, 440, '起重臂变形与振动包络', '起重臂长 20 m');
    const view = { x: 31, y: 111, w: 503, h: 349 };
    const rootX = 162, rootY = 225, groundY = 451;
    // Keep the scale fixed throughout the swing, with room for half the load and 4 px of clearance.
    const nominalBoom = view.x + view.w - rootX - 22 - 4, nominalRope = 50 + 9 * cable;
    const reach = Math.max(nominalBoom, ...hist.map(r => nominalBoom * r.x / 20 + nominalRope * Math.sin(r.theta)));
    const scale = nominalBoom / reach;
    const boom = nominalBoom * scale, rope = nominalRope * scale;
    const displayGain = Math.min(8, 28 / Math.max(0.002, maxDeflection) / (boom / 20));
    const dispPx = value => value * displayGain * boom / 20;
    const lower = u => rootY + dispPx(displacement(row, u));
    const upper = u => lower(u) - mix(27, 7, u);

    clipped(ctx, view, () => {
      for (let x = 41; x < 535; x += 24) stroke(ctx, [[x, 117], [x, groundY]], '#29435c50');
      for (let y = 122; y < groundY; y += 24) stroke(ctx, [[33, y], [534, y]], '#29435c50');
      const e = envelope.map(([u, limits]) => [rootX + u * boom, rootY + dispPx(limits[0])]);
      const f = envelope.map(([u, limits]) => [rootX + u * boom, rootY + dispPx(limits[1])]);
      polygon(ctx, e.concat(f.slice().reverse()), '#38bdf83d');
      stroke(ctx, e, '#38bdf880', 1, [4, 4]);
      stroke(ctx, f, '#38bdf880', 1, [4, 4]);
      stroke(ctx, [[rootX, rootY], [rootX + boom, rootY]], '#bdcfe7a0', 1, [5, 5]);

      rounded(ctx, 109, groundY - 6, 100, 12, 3, '#38536b', '#678098');
      stroke(ctx, [[35, groundY + 6], [530, groundY + 6]], '#4e6b86', 1);
      const mastLeft = 145, mastRight = 178;
      for (let y = 234; y < groundY - 14; y += 21) {
        stroke(ctx, [[mastLeft, y], [mastRight, y], [mastLeft, y + 21], [mastRight, y + 21], [mastLeft, y]], '#b78f4d', 1.15);
      }
      [mastLeft, mastRight].forEach(x => stroke(ctx, [[x, rootY + 8], [x, groundY - 6]], '#efba57', 3.3));
      const king = [rootX, 139];
      stroke(ctx, [[146, rootY], king, [178, rootY]], '#efba57', 2.8);
      const backX = 64, backTop = 209;
      stroke(ctx, [[backX, rootY], [backX, backTop], [146, rootY - 25], [rootX, rootY], [backX, rootY]], '#d6a94f', 2.3);
      for (let i = 0; i < 4; i++) {
        const x = backX + 20 * i;
        stroke(ctx, [[x, rootY], [x + 20, mix(backTop, rootY - 25, (i + 1) / 4)], [x + 20, rootY]], '#d6a94f', 1.3);
      }
      rounded(ctx, 57, rootY + 4, 40, 16, 3, '#8695a6', '#bbcbd7');
      stroke(ctx, [king, [backX + 5, backTop]], '#ead19e', 1.35);
      [0.34, 0.71].forEach(u => stroke(ctx, [king, [rootX + u * boom, upper(u)]], '#d8c9a9', 1.3));
      const chord = fn => curve(0, 1, 60, fn).map(([u, y]) => [rootX + u * boom, y]);
      const metal = gradient(ctx, rootX, 0, rootX + boom, 0, '#e9b853', '#f9dc93');
      stroke(ctx, chord(upper), metal, 2.7);
      stroke(ctx, chord(lower), metal, 3.3);
      for (let i = 0; i < 15; i++) {
        const a = i / 15, b = (i + 1) / 15;
        stroke(ctx, [[rootX + a * boom, lower(a)], [rootX + a * boom, upper(a)],
          [rootX + b * boom, lower(b)]], '#e5b764', 1.4);
      }
      stroke(ctx, [[rootX + boom, upper(1)], [rootX + boom, lower(1)]], '#e5b764', 1.4);
      dot(ctx, rootX, rootY, 6, V.amber, plotBg, true);
      dot(ctx, ...king, 3.5, V.amber, plotBg);
      rounded(ctx, 174, rootY + 9, 26, 20, 3, '#a77632', '#f8d18a');
      rounded(ctx, 179, rootY + 13, 16, 8, 2, '#355f7b');
      const u = row.x / 20, tx = rootX + u * boom, ty = lower(u);
      [tx - 7, tx + 7].forEach(x => dot(ctx, x, ty + 3, 3, '#f7deab', plotBg));
      rounded(ctx, tx - 12, ty + 4, 24, 9, 3, V.amber, plotBg);
      const hx = tx + rope * Math.sin(row.theta), hy = ty + 13 + rope * Math.cos(row.theta);
      stroke(ctx, [[tx, ty + 13], [hx, hy]], '#f1f5fc', 1.65);
      dot(ctx, hx, hy, 3.6, '#f8fafc', plotBg);
      stroke(ctx, [[hx - 16, hy + 13], [hx, hy], [hx + 16, hy + 13]], '#b7c8d9');
      rounded(ctx, hx - 22, hy + 12, 44, 23, 4, '#26495d', '#6be0c0');
      text(ctx, `${fixed(mass, 0)} t`, hx, hy + 24, { align: 'center', color: V.ink, mono: true, size: 10.5 });
      text(ctx, '平衡臂', 55, 185, { size: 11, color: faint });
      const railX = rootX + 0.78 * boom;
      text(ctx, '小车轨道', railX, 166, { size: 11, color: faint, align: 'center' });
      stroke(ctx, [[railX, 176], [railX, upper(0.78) - 3]], '#97b1c9', 1);
    });
    legend(ctx, 33, 472, [['变形臂轴', '#e9b853'], ['静载参考轴', faint, 'dash'], ['运动包络', V.cyan, 'band']]);
    text(ctx, `小车位置 ${fixed(row.x, 1)} m  ·  吊载摆角 ${signed(row.theta * 360 / TAU, 1)}°  ·  挠度放大 ×${fixed(displayGain, 1)}`,
      33, 492, { color: faint, size: 10.5, mono: true, maxWidth: 497 });

    const moments = hist.map(r => [r.s, r.moment]), accelerations = hist.map(r => [r.s, r.tipAcc]);
    const maxM = Math.ceil(Math.max(...moments.map(pt => pt[1])) / 1000) * 1000;
    const minM = Math.floor(Math.min(0, ...moments.map(pt => pt[1])) / 1000) * 1000;
    const maxA = Math.max(0.5, Math.ceil(2 * Math.max(...accelerations.map(pt => Math.abs(pt[1])))) / 2);
    const a = waveform(ctx, 68, '塔底倾覆力矩', V.amber, 'kN·m', moments, time, [minM, maxM], v => fixed(v, 0));
    const b = waveform(ctx, 294, '臂端竖向加速度', V.cyan, 'm/s²', accelerations, time, [-maxA, maxA], tick);
    probe(ctx, a, inter, x => `t ${fixed(x)} s   M ${fixed(sample(moments, x), 1)} kN·m`, 578, 269,
      `t ${fixed(time)} s   M ${fixed(sample(moments, time), 1)} kN·m`, 346);
    probe(ctx, b, inter, x => `t ${fixed(x)} s   a ${signed(sample(accelerations, x))} m/s²`, 578, 495,
      `t ${fixed(time)} s   a ${signed(sample(accelerations, time))} m/s²`, 346);
    return [
      { k: '最大动态挠度', v: fixed(1000 * maxDeflection) + ' mm' },
      { k: '最大吊载摆角', v: fixed(model.maxSwing) + ' °' },
      { k: '起重臂基频', v: fixed(frequencies[0] / TAU) + ' Hz' },
      { k: '吊载摆动固有频率', v: fixed(Math.sqrt(9.81 / cable) / TAU) + ' Hz' }
    ];
  });

  // 1.2 · Thickness sweep from the GMP-ISE analytical DOE export, in mm and kN.
  const thicknessSnapshot = [[2, 10.25], [3, 15.375], [4, 20.5], [5, 25.625],
    [6, 30.75], [7, 35.875], [8, 41], [10, 51.25]];
  const surrogateNames = ['GPR', 'SVR', '线性回归', '回归树'];
  const surrogateColors = [V.mint, V.violet, V.amber, V.cyan];

  function cholesky(matrix) {
    const lower = matrix.map(row => row.map(() => 0));
    for (let i = 0; i < lower.length; i++) {
      for (let j = 0; j <= i; j++) {
        let value = matrix[i][j];
        for (let k = 0; k < j; k++) value -= lower[i][k] * lower[j][k];
        lower[i][j] = i === j ? Math.sqrt(Math.max(1e-12, value)) : value / lower[j][j];
      }
    }
    return lower;
  }

  function forwardSolve(lower, rhs) {
    const result = [];
    rhs.forEach((value, i) => {
      for (let j = 0; j < i; j++) value -= lower[i][j] * result[j];
      result[i] = value / lower[i][i];
    });
    return result;
  }

  function backwardSolve(lower, rhs) {
    const result = rhs.slice();
    for (let i = rhs.length - 1; i >= 0; i--) {
      for (let j = i + 1; j < rhs.length; j++) result[i] -= lower[j][i] * result[j];
      result[i] /= lower[i][i];
    }
    return result;
  }

  function fitSVR(K, ys, epsilon) {
    // Dual of epsilon-SVR. A threshold enforces sum(beta)=0 while shrinking
    // coefficients to zero within the tube and respecting the box bound C.
    const C = 18, step = 1 / Math.max(...K.map(row => row.reduce((a, b) => a + b, 0)));
    const center = mean(ys), target = ys.map(y => y - center);
    const product = (row, vector) => row.reduce((sum, k, i) => sum + k * vector[i], 0);
    let beta = ys.map(() => 0), iterate = beta.slice();
    for (let pass = 0; pass < 260; pass++) {
      const raw = K.map((row, i) => iterate[i] - step * (product(row, iterate) - target[i]));
      const shrink = v => Math.sign(v) * Math.min(C, Math.max(0, Math.abs(v) - step * epsilon));
      let lo = Math.min(...raw), hi = Math.max(...raw);
      for (let j = 0; j < 22; j++) {
        const m = (lo + hi) / 2;
        if (raw.reduce((sum, a) => sum + shrink(a - m), 0) > 0) lo = m;
        else hi = m;
      }
      const next = raw.map(v => shrink(v - (lo + hi) / 2));
      iterate = next.map((v, i) => v + pass / (pass + 3) * (v - beta[i]));
      beta = next;
    }
    const offsets = target.map((y, i) => y - product(K[i], beta));
    const free = offsets.flatMap((v, i) => Math.abs(beta[i]) > 0.001 && Math.abs(beta[i]) < C - 0.001 ?
      [v - Math.sign(beta[i]) * epsilon] : []);
    const b = center + (free.length ? mean(free) : offsets.slice().sort((a, b) => a - b)[Math.floor(offsets.length / 2)]);
    return { predict: row => b + product(row, beta), support: beta.map(v => Math.abs(v) > 0.001) };
  }

  function treeLeaves(rows, lo, hi, depth = 0) {
    const error = data => {
      const avg = mean(data.map(pt => pt[1]));
      return data.reduce((sum, [, y]) => sum + (y - avg) ** 2, 0);
    };
    let split = 0, best = error(rows);
    if (depth < 3) {
      for (let i = 2; i <= rows.length - 2; i++) {
        const sse = error(rows.slice(0, i)) + error(rows.slice(i));
        if (sse < best) {
          best = sse;
          split = i;
        }
      }
    }
    if (!split) return [{ lo, hi, y: mean(rows.map(pt => pt[1])) }];
    const cut = (rows[split - 1][0] + rows[split][0]) / 2;
    return treeLeaves(rows.slice(0, split), lo, cut, depth + 1).concat(treeLeaves(rows.slice(split), cut, hi, depth + 1));
  }

  const fitSurrogates = memo((source, n, noise, scale) => {
    const converted = Array.isArray(source?.points) ? source.points
      .filter(r => Number.isFinite(r?.param_value) && Number.isFinite(r?.estimated_peak_load_kn))
      .map(r => [r.param_value * 1000, r.estimated_peak_load_kn])
      .sort((a, b) => a[0] - b[0]) : [];
    const unique = converted.filter((pt, i) => i === 0 || pt[0] > converted[i - 1][0]);
    const useBundle = unique.length >= 4;
    const doe = useBundle ? unique : thicknessSnapshot;
    const min = doe[0][0], max = doe.at(-1)[0];
    const held = doe.filter((_, i) => i % 2 === 1 && i < doe.length - 1);
    const training = doe.filter(pt => !held.includes(pt));
    const random = seeded(1337);
    const rows = curve(min, max, n - 1, x => sample(training, x) + (2 * random() - 1) * noise);
    const ys = rows.map(pt => pt[1]), mx = mean(rows.map(pt => pt[0])), my = mean(ys);
    const slope = rows.reduce((sum, [x, y]) => sum + (x - mx) * (y - my), 0) /
      rows.reduce((sum, [x]) => sum + (x - mx) ** 2, 0);
    const kernel = (a, b) => Math.exp(-0.5 * ((a - b) / ((max - min) * scale)) ** 2);
    const K = rows.map(([x]) => rows.map(([y]) => kernel(x, y)));
    const signal = Math.max(1, (Math.max(...ys) - Math.min(...ys)) * 0.52);
    const sigma2 = Math.max(0.12, noise / Math.sqrt(3)) ** 2 / signal ** 2;
    const L = cholesky(K.map((r, i) => r.map((v, j) => v + (i === j ? sigma2 : 0))));
    const alpha = backwardSolve(L, forwardSolve(L, ys.map(v => v - my)));
    const kernelsAt = x => rows.map(([u]) => kernel(x, u));
    const posterior = x => {
      const k = kernelsAt(x), solved = forwardSolve(L, k);
      const mu = k.reduce((sum, v, i) => sum + v * alpha[i], my);
      const variance = Math.max(0, 1 - solved.reduce((sum, v) => sum + v * v, 0));
      return [mu, signal * Math.sqrt(variance)];
    };
    const epsilon = Math.max(0.45, noise * 0.6);
    const svr = fitSVR(K, ys, epsilon);
    const leaves = treeLeaves(rows, min, max);
    const predictions = [
      x => posterior(x)[0],
      x => svr.predict(kernelsAt(x)),
      x => my + slope * (x - mx),
      x => leaves.find(leaf => x < leaf.hi)?.y ?? leaves.at(-1).y
    ];
    const series = predictions.map((fn, i) => i === 3 ? leaves.flatMap(leaf => [[leaf.lo, leaf.y], [leaf.hi, leaf.y]]) :
      curve(min, max, 140, fn));
    const interval = curve(min, max, 140, posterior);
    const yMean = mean(held.map(pt => pt[1]));
    const sst = held.reduce((sum, [, y]) => sum + (y - yMean) ** 2, 0);
    const scores = predictions.map(fn => {
      const sse = held.reduce((sum, [x, y]) => sum + (fn(x) - y) ** 2, 0);
      return { rmse: Math.sqrt(sse / held.length), r2: sst > 1e-10 ? 1 - sse / sst : null };
    });
    const sensitivity = useBundle && Number.isFinite(source.force_sensitivity_kn_per_unit) ?
      source.force_sensitivity_kn_per_unit / 1000 : (doe.at(-1)[1] - doe[0][1]) / (max - min);
    return { doe, held, rows, series, scores, interval, epsilon, svr, predictions, sensitivity, useBundle, min, max };
  });

  install('ml_surrogates', (ctx, p, t, inter) => {
    const [n, noise, scale, idx] = p, active = clamp(Math.round(idx), 0, 3);
    const m = fitSurrogates(window.REAL_FEA?.doe_thickness, Math.round(n), noise, scale);
    const { doe, held, rows, series, scores, interval, epsilon, min, max } = m;
    const upper = interval.map(([x, [mu, sd]]) => [x, mu + 2 * sd]);
    const lower = interval.map(([x, [mu, sd]]) => [x, mu - 2 * sd]);
    const tube = sign => series[1].map(([x, y]) => [x, y + sign * epsilon]);
    const yAll = [rows, doe, upper, lower, ...series, tube(-1), tube(1)].flat().map(pt => pt[1]);
    const padding = Math.max(4, (Math.max(...yAll) - Math.min(...yAll)) * 0.13);
    const yr = [Math.floor(Math.min(...yAll) - padding), Math.ceil(Math.max(...yAll) + padding)];

    header(ctx, '代理模型 · 峰值荷载对厚度的灵敏度',
      `GMP-ISE 解析模型 · Q235 钢拉伸试验设计（DOE）· ${m.useBundle ? '已加载数据包' : '内置数据快照'}`, `已选 ${surrogateNames[active]}`, surrogateColors[active]);
    panel(ctx, 16, 68, 566, 440, '峰值荷载响应', `${fixed(n, 0)} 个训练样本`);
    legend(ctx, 33, 113, [
      ['线性回归', V.amber, 'dash'], ['SVR', V.violet], ['GPR', V.mint], ['回归树', V.cyan, 'dash'], ['GPR ±2σ', V.mint, 'band'], ['SVR ε 不敏感带', V.violet, 'band']
    ]);
    const a = axes(ctx, 81, 140, 482, 277, {
      xr: [min, max], yr, xt: ticks(min, max, 4), yt: ticks(...yr, 5), xl: '厚度 (mm)', yl: '峰值荷载 (kN)'
    });
    clipped(ctx, a, () => {
      band(ctx, a, upper, lower, '#6be0c026');
      band(ctx, a, tube(1), tube(-1), '#a78bfa20');
      for (const side of [-1, 1]) line(ctx, a, tube(side), '#b1a0ee94', 1, [3, 3]);
      line(ctx, a, doe, '#d4dce580', 1, [2, 4]);
      const order = series.map((_, i) => i).filter(i => i !== active).concat(active);
      order.forEach(i => line(ctx, a, series[i], surrogateColors[i], i === active ? 2.6 : 1.4,
        i === 2 ? [11, 4] : i === 3 ? [4, 3] : []));
      rows.forEach(([x, y], i) => dot(ctx, a.sx(x), a.sy(y), m.svr.support[i] ? 3.4 : 2.3, plotBg,
        m.svr.support[i] ? '#c6b5fc' : '#90a9bf'));
      doe.forEach(([x, y]) => dot(ctx, a.sx(x), a.sy(y), 3.6, '#f6f7fb', '#26435f'));
      held.forEach(([x, y]) => dot(ctx, a.sx(x), a.sy(y), 4.5, plotBg, '#f6f7fb'));
    });
    legend(ctx, 33, 466, [['DOE 样本点', '#f6f7fb', 'dot'], ['留出样本', faint, 'dot'], ['SVR 支持向量', V.violet, 'dot']]);
    probe(ctx, a, inter, x => {
      const gpr = m.predictions[0](x), twoSigma = (sample(upper, x) - sample(lower, x)) / 2;
      return `${fixed(x)} mm  ·  ${surrogateNames[active]} ${fixed(m.predictions[active](x))} kN  ·  GPR ${fixed(gpr)} ± ${fixed(twoSigma)} kN`;
    }, 33, 490, `DOE 斜率 ${fixed(m.sensitivity, 3)} kN/mm  ·  SVR ε ${fixed(epsilon)} kN`, 530);

    panel(ctx, 594, 68, 350, 440, '留出集评估', `${held.length} 个 DOE 留出点`);
    const rmseLimit = Math.max(1, Math.ceil(Math.max(...scores.map(s => s.rmse))));
    const r2Min = Math.min(0, Math.floor(Math.min(...scores.map(s => s.r2 ?? 0))));
    text(ctx, 'RMSE (kN)', 690, 124, { color: faint, size: 11 });
    text(ctx, 'R² (–)', 826, 124, { color: faint, size: 11 });
    const rowBox = i => ({ x: 606, y: 142 + i * 67, w: 326, h: 57 });
    let metricDetail = `RMSE 范围 0–${rmseLimit} kN  ·  R² 范围 ${r2Min}–1`;
    scores.forEach(({ rmse, r2 }, i) => {
      const row = rowBox(i), hover = contains(row, inter), color = surrogateColors[i];
      if (hover || i === active) rounded(ctx, row.x, row.y, row.w, row.h, 7, color + '16', color + '44');
      text(ctx, surrogateNames[i], 613, row.y + 25, { size: 12, color, weight: 700 });
      text(ctx, fixed(rmse), 690, row.y + 18, { mono: true, size: 11 });
      text(ctx, r2 === null ? '不适用' : fixed(r2, 4), 826, row.y + 18, { mono: true, size: 11 });
      bar(ctx, 690, row.y + 32, 106, 7, rmse / rmseLimit, color);
      if (r2 !== null) {
        bar(ctx, 826, row.y + 32, 96, 7, (r2 - r2Min) / (1 - r2Min), color);
        const zero = 826 + 96 * -r2Min / (1 - r2Min);
        stroke(ctx, [[zero, row.y + 31], [zero, row.y + 40]], '#e8f1f880');
      }
      if (hover) metricDetail = `${surrogateNames[i]}  ·  RMSE ${fixed(rmse, 3)} kN  ·  R² ${r2 === null ? '不适用' : fixed(r2, 4)}`;
    });
    stroke(ctx, [[609, 420], [928, 420]], border);
    text(ctx, metricDetail, 609, 441, { size: 10.5, color: faint, mono: true, maxWidth: 319 });
    text(ctx, '训练样本由保留的 DOE 数据点插值得到。', 609, 466, { size: 10.5, color: faint, maxWidth: 319 });
    text(ctx, '用留出点的峰值荷载评估模型。', 609, 486, { size: 10.5, color: faint, maxWidth: 319 });
    return [
      { k: '当前模型', v: surrogateNames[active] },
      { k: '留出集 R²', v: scores[active].r2 === null ? '不适用' : fixed(scores[active].r2, 4) },
      { k: '留出集 RMSE', v: fixed(scores[active].rmse) + ' kN' },
      { k: 'DOE 厚度灵敏度', v: fixed(m.sensitivity, 3) + ' kN/mm' }
    ];
  });

  // 1.3 · Fixed-base portal under lateral sidesway, with elastic end rotations.
  install('ensemble_pgfe', (ctx, p, t, inter) => {
    const [span, height, force, usePG] = p, guided = usePG >= 0.5;
    const EIcol = 206e9 * 1.2e-4, EIbeam = 206e9 * 1.6e-4;
    const rotRatio = (6 * EIcol / height ** 2) / (4 * EIcol / height + 6 * EIbeam / span);
    const stiffness = 2 * EIcol * (12 / height ** 3 - 6 * rotRatio / height ** 2);
    const sway = force * 1000 / stiffness, theta = rotRatio * sway;
    const Mcol = u => EIcol * ((6 - 12 * u) * sway / height ** 2 + (6 * u - 2) * theta / height) / 1000;
    const Mbeam = u => Mcol(1) * (1 - 2 * u);
    const peak = Math.max(1, Math.abs(Mcol(0)), Math.abs(Mcol(1)));
    const models = [
      { name: 'RF', color: V.cyan, base: 2.38, pg: 0.72, start: 9.6, rate: 2.45 },
      { name: 'XGBoost', color: V.amber, base: 1.96, pg: 0.54, start: 8.1, rate: 2.8 },
      { name: '堆叠集成', color: V.mint, base: 1.75, pg: 0.39, start: 7.4, rate: 3.25, width: 2.5 }
    ];
    const score = (model, n) => {
      const end = guided ? model.pg : model.base;
      const k = model.rate + (guided ? 1 : 0), u = (n - 20) / 180;
      const normalized = (Math.exp(-k * u) - Math.exp(-k)) / (1 - Math.exp(-k));
      return mix(end, model.start * (guided ? 0.75 : 1), normalized);
    };

    header(ctx, '门式钢框架 · 物理引导的集成学习',
      '刚接框架弹性解 · 验证误差与平衡残差的变化示意',
      guided ? '已启用 PG-FE' : '基准特征', guided ? V.mint : V.amber);
    panel(ctx, 16, 68, 466, 440, '框架弯矩图', '正弯矩 / 负弯矩');
    const a = axes(ctx, 81, 127, 370, 257, {
      xr: [-1.8, span + 1.8], yr: [-0.6, height + 1.9], xt: [0, span / 2, span], yt: ticks(0, height, 4),
      xl: '跨度方向坐标 (m)', yl: '标高 (m)'
    });
    const pt = (x, y) => [a.sx(x), a.sy(y)];
    const scale = Math.min(34, (a.sx(0) - a.x) * 0.8, (a.y + a.h - a.sy(0)) * 1.3) / peak;
    const members = [
      { name: '左柱', start: pt(0, 0), end: pt(0, height), normal: [-1, 0], moment: Mcol, length: height },
      { name: '右柱', start: pt(span, 0), end: pt(span, height), normal: [-1, 0], moment: Mcol, length: height },
      { name: '横梁', start: pt(0, height), end: pt(span, height), normal: [0, -1], moment: Mbeam, length: span }
    ];
    const framePoints = [pt(0, 0), pt(0, height), pt(span, height), pt(span, 0)];
    clipped(ctx, a, () => {
      members.forEach(member => {
        const { start, end, normal, moment } = member;
        const xy = u => start.map((v, i) => mix(v, end[i], u));
        const ordinate = (u, value) => xy(u).map((v, i) => v + normal[i] * scale * value);
        const m0 = moment(0), m1 = moment(1);
        const u0 = clamp(m0 / (m0 - m1));
        [[0, u0], [u0, 1]].forEach(([l, r]) => {
          const c = moment((l + r) / 2) >= 0 ? V.mint : V.rose;
          const points = [xy(l), ordinate(l, moment(l)), ordinate(r, moment(r)), xy(r)];
          polygon(ctx, points, c + '38');
          stroke(ctx, points, c + 'd9', 1.25);
        });
        for (let j = 1; j < 12; j++) {
          const u = j / 12, m = moment(u);
          stroke(ctx, [xy(u), ordinate(u, m)], m > 0 ? '#6be0c060' : '#fb718560');
        }
      });
      stroke(ctx, framePoints, '#cae0ef', 4);
      framePoints.forEach(([x, y]) => dot(ctx, x, y, 3.8, V.ink, plotBg));
      [0, span].forEach(x => {
        const [px, py] = pt(x, 0);
        stroke(ctx, [[px - 12, py + 4], [px + 12, py + 4]], faint, 1.35);
        for (let d = -9; d <= 12; d += 6) stroke(ctx, [[px + d, py + 4], [px + d - 4, py + 9]], faint);
      });
      const [fx, fy] = pt(0, height);
      arrow(ctx, [fx - 43, fy - 24], [fx, fy - 24], V.amber, 1.7);
      stroke(ctx, [[fx, fy - 19], [fx, fy - 6]], '#fbbf2490', 1, [3, 3]);
    });
    legend(ctx, 33, 439, [['杆件轴线', V.ink], ['M > 0', V.mint, 'band'], ['M < 0', V.rose, 'band']]);
    let detail = `柱顶水平荷载 ${fixed(force, 0)} kN  ·  侧移 ${fixed(sway * 1000)} mm`;
    if (contains(a, inter)) {
      hairline(ctx, a, inter.mx, inter.my);
      const nearest = members.map(member => ({ member, ...segmentProbe(inter, member.start, member.end) }))
        .sort((l, r) => l.distance - r.distance)[0];
      if (nearest.distance < 32) {
        const { u, member } = nearest;
        const [x, y] = member.start.map((v, i) => mix(v, member.end[i], u));
        dot(ctx, x, y, 4, V.amber, plotBg);
        detail = `${member.name} s ${fixed(u * member.length)} m  ·  M ${signed(member.moment(u), 1)} kN·m`;
      } else {
        detail = `x ${fixed(a.vx(inter.mx))} m  ·  y ${fixed(a.vy(inter.my))} m`;
      }
    }
    text(ctx, detail, 33, 468, { size: 10.5, color: faint, mono: true, maxWidth: 431 });
    text(ctx, `柱脚弯矩 ${signed(Mcol(0), 1)}  ·  柱顶弯矩 ${signed(Mcol(1), 1)} kN·m`,
      33, 490, { color: faint, size: 10.5, mono: true, maxWidth: 431 });

    panel(ctx, 494, 68, 450, 272, '集成模型学习曲线', guided ? '含物理特征' : '原始特征');
    legend(ctx, 510, 111, models.map(m => [m.name, m.color]));
    const c = axes(ctx, 559, 136, 363, 143, {
      xr: [20, 200], yr: [0, 10], xt: [20, 60, 100, 140, 180, 200], yt: [0, 2.5, 5, 7.5, 10],
      xl: '训练样本数', yl: '验证集 RMSE (mm)'
    });
    models.forEach(m => line(ctx, c, curve(20, 200, 120, n => score(m, n)), m.color, m.width ?? 1.75));
    playhead(ctx, c, 20 + t * 180, models.map(m => [score(m, 20 + t * 180), m.color]));
    probe(ctx, c, inter, n => `N ${fixed(n, 0)}  ·  ${models.map(m => `${m.name} ${fixed(score(m, n))}`).join('  ·  ')} mm`,
      510, 326, `N 200  ·  ${models.map(m => `${m.name} ${fixed(score(m, 200))}`).join('  ·  ')} mm`, 419);

    const target = [force, force * height];
    let reactions = [force * 0.814, 2 * (Mcol(0) - Mcol(1)) * 1.124];
    const residual = result => 100 * Math.max(...target.map((v, i) => Math.abs(result[i] / v - 1)));
    const baseline = residual(reactions);
    // Relax the illustrative surrogate reactions toward force and moment balance.
    for (let i = 0; i < 3; i++) reactions = reactions.map((v, j) => mix(v, target[j], 0.72));
    const projected = residual(reactions), current = guided ? projected : baseline;
    const logPosition = v => (Math.log10(v) + 1) / (Math.log10(30) + 1);
    panel(ctx, 494, 352, 450, 156, 'PG-FE 平衡残差', '投影校正示意');
    text(ctx, fixed(current, 2) + '%', 513, 401, { size: 26, color: guided ? V.mint : V.amber, weight: 720, mono: true });
    text(ctx, `${fixed(baseline)}%  →  ${fixed(projected)}%`, 924, 402,
      { align: 'right', size: 14, weight: 630, color: faint, mono: true });
    gauge(ctx, 522, 434, 394, logPosition(current), [[0, V.mint], [0.55, V.amber], [1, V.rose]],
      [0.1, 1, 10, 30].map(v => [logPosition(v), v + '%']), '#fff');
    const gaugeArea = { x: 522, y: 424, w: 394, h: 37 };
    const gaugeText = contains(gaugeArea, inter) ?
      `光标读数 ${fixed(10 ** mix(-1, Math.log10(30), (inter.mx - gaugeArea.x) / gaugeArea.w))}%  ·  当前残差 ${fixed(current)}%` :
      '力与力矩的归一化平衡残差（对数刻度）';
    text(ctx, gaugeText, 512, 490, { size: 10.5, color: faint, maxWidth: 418 });

    return [
      { k: '柱顶水平位移', v: fixed(sway * 1000) + ' mm' },
      { k: '物理特征 F·H³/(E·I)', v: fixed(force * 1e6 * height ** 3 / EIcol, 1) + ' mm' },
      { k: '堆叠集成 R²', v: guided ? '0.996' : '0.928' },
      { k: '小样本 RMSE 降幅', v: guided ? '77.7%' : '基准' }
    ];
  });

  function segmentProbe(inter, a, b) {
    const dx = b[0] - a[0], dy = b[1] - a[1];
    const u = clamp(((inter.mx - a[0]) * dx + (inter.my - a[1]) * dy) / (dx * dx + dy * dy));
    return { u, distance: Math.hypot(inter.mx - a[0] - u * dx, inter.my - a[1] - u * dy) };
  }

  // 1.4 · A convected thermal plume and its restrained thermal stress response.
  const alSnapshot = [
    { condition: 'MT2.0 多轴试验 + DIC', expected_info_gain: 0.92 },
    { condition: '高温拉伸', expected_info_gain: 0.87 },
    { condition: '高应变率拉伸', expected_info_gain: 0.78 },
    { condition: '常温单轴拉伸', expected_info_gain: 0.45 }
  ];
  const fieldWidth = 1.2, fieldHeight = 0.8, scanY = 0.4;
  const tempRange = [20, 180];

  const thermalModel = memo((pe, budget, weight) => {
    const hotX = 0.27 + 0.025 * Math.tanh(pe / 4);
    const temperature = (x, y) => {
      const sx = x < hotX ? 0.16 : 0.23 + 0.038 * pe;
      const sy = 0.14 + 0.17 * Math.max(0, x - hotX);
      const rise = 142 * Math.exp(-(((x - hotX) / sx) ** 2 + ((y - scanY) / sy) ** 2));
      return 20 + rise + 12 * (1 - x / fieldWidth);
    };
    // Plane stress, with a spatially varying fraction of axial expansion restrained.
    const stress = (x, y) => -206000 * 12e-6 * (temperature(x, y) - 20) *
      (0.18 + 0.48 * (Math.exp(-x / 0.22) + 0.78 * Math.exp(-(fieldWidth - x) / 0.21)));
    const samples = Array.from({ length: budget }, (_, i) => {
      const u = ((i + 0.6) * 0.61803398875) % 1, v = ((i + 0.1) * (Math.SQRT2 - 1)) % 1;
      return [fieldWidth * mix(0.02 + 0.96 * u, 0.1 + 0.78 * u ** 1.7, weight),
        fieldHeight * mix(0.035 + 0.93 * v, 0.24 + 0.52 * v, weight)];
    });
    const uncertainty = x => {
      const coverage = samples.reduce((sum, [sx, sy]) =>
        sum + Math.exp(-(((sx - x) / 0.14) ** 2 + ((sy - scanY) / 0.14) ** 2)), 0);
      return 0.96 / Math.sqrt(1 + 1.9 * coverage);
    };
    const grad = x => Math.abs(temperature(x + 0.002, scanY) - temperature(x - 0.002, scanY)) / 0.004;
    const gradMax = Math.max(...curve(0, fieldWidth, 180, grad).map(pt => pt[1]));
    const pgal = x => uncertainty(x) + weight * grad(x) / gradMax;
    const scores = curve(0, fieldWidth, 180, pgal);
    const next = scores.reduce((best, pt) => pt[1] > best[1] ? pt : best, scores[0]);
    return { temperature, stress, samples, uncertainty, pgal, scores, next, raster: null };
  });

  function paintField(ctx, a, model) {
    if (!model.raster && ctx.canvas?.ownerDocument) {
      const layer = ctx.canvas.ownerDocument.createElement('canvas');
      layer.width = 282;
      layer.height = 188;
      const raster = layer.getContext('2d');
      const img = raster.createImageData(layer.width, layer.height);
      const paletteLUT = Array.from({ length: 256 }, (_, i) => thermalColor(i / 255).match(/\d+/g).map(Number));
      for (let j = 0; j < layer.height; j++) {
        for (let i = 0; i < layer.width; i++) {
          const u = model.temperature(fieldWidth * i / (layer.width - 1), fieldHeight * (1 - j / (layer.height - 1)));
          const c = paletteLUT[Math.round(255 * clamp((u - tempRange[0]) / (tempRange[1] - tempRange[0])))];
          const k = (j * layer.width + i) * 4;
          img.data[k] = c[0];
          img.data[k + 1] = c[1];
          img.data[k + 2] = c[2];
          img.data[k + 3] = 255;
        }
      }
      raster.putImageData(img, 0, 0);
      model.raster = layer;
    }
    if (model.raster) {
      ctx.drawImage(model.raster, a.x, a.y, a.w, a.h);
      return;
    }
    const nx = 76, ny = 50;
    for (let j = 0; j < ny; j++) {
      for (let i = 0; i < nx; i++) {
        const temp = model.temperature(fieldWidth * (i + 0.5) / nx, fieldHeight * (1 - (j + 0.5) / ny));
        ctx.fillStyle = thermalColor((temp - tempRange[0]) / (tempRange[1] - tempRange[0]));
        ctx.fillRect(a.x + a.w * i / nx, a.y + a.h * j / ny, a.w / nx + 0.5, a.h / ny + 0.5);
      }
    }
  }

  function isolines(ctx, a, fn, levels) {
    const nx = 48, ny = 36;
    const grid = Array.from({ length: ny + 1 }, (_, j) => Array.from({ length: nx + 1 }, (_, i) =>
      fn(fieldWidth * i / nx, fieldHeight * j / ny)));
    levels.forEach(level => {
      ctx.beginPath();
      for (let j = 0; j < ny; j++) {
        for (let i = 0; i < nx; i++) {
          const corners = [[i, j], [i + 1, j], [i + 1, j + 1], [i, j + 1]];
          const hits = [];
          corners.forEach(([ix, iy], k) => {
            const [jx, jy] = corners[(k + 1) % 4], v = grid[iy][ix], w = grid[jy][jx];
            if ((v < level) === (w < level)) return;
            const u = (level - v) / (w - v);
            hits.push([a.sx(fieldWidth * mix(ix, jx, u) / nx), a.sy(fieldHeight * mix(iy, jy, u) / ny)]);
          });
          for (let k = 0; k + 1 < hits.length; k += 2) {
            ctx.moveTo(...hits[k]);
            ctx.lineTo(...hits[k + 1]);
          }
        }
      }
      ctx.save();
      ctx.strokeStyle = level === -80 ? '#fff8e8dd' : '#fff8e89c';
      ctx.lineWidth = level === -80 ? 1.35 : 0.9;
      ctx.stroke();
      ctx.restore();
    });
  }

  install('thermal_pgal', (ctx, p, t, inter) => {
    const [pe, count, weight] = p;
    const budget = Math.round(count), m = thermalModel(pe, budget, weight);
    const { temperature, stress, samples, uncertainty, scores, next, pgal } = m;
    const real = window.REAL_FEA?.bayesian_al;
    const live = Array.isArray(real?.candidate_experiments) ?
      real.candidate_experiments.filter(r => typeof r?.condition === 'string' && Number.isFinite(r.expected_info_gain)) : [];
    const candidates = (live.length ? live : alSnapshot).slice().sort((a, b) => b.expected_info_gain - a.expected_info_gain).slice(0, 4);
    const gainMax = Math.max(1, ...candidates.map(v => v.expected_info_gain));
    const baselineRMSE = n => 23.5 * Math.exp(-1.55 * (n - 10) / 50) + 2.8;
    const alRMSE = n => 22 * Math.exp(-2.6 * (n - 10) / 50) + 0.85;
    const guidedRMSE = n => 22 * Math.exp(-(2.6 + 1.15 * weight) * (n - 10) / 50) + 0.85;
    const rRnd = baselineRMSE(count), rGuided = guidedRMSE(count);

    header(ctx, '热弹性场 · 物理引导的主动学习',
      '对流热羽流与热膨胀受限产生的应力 · 沿板中线选取下一采样点',
      `Pe ${fixed(pe, 1)}  /  α ${fixed(weight, 2)}`, V.cyan);
    panel(ctx, 16, 68, 485, 440, '温度场与热应力', `${budget} 个采样点`);
    const field = axes(ctx, 79, 119, 347, 231, {
      xr: [0, fieldWidth], yr: [0, fieldHeight], xl: '板面横坐标 x (m)', yl: '板面纵坐标 y (m)', background: false, grid: false
    });
    clipped(ctx, field, () => {
      paintField(ctx, field, m);
      isolines(ctx, field, stress, [-120, -80, -40]);
      stroke(ctx, [[field.x, field.sy(scanY)], [field.x + field.w, field.sy(scanY)]], '#ffffffac', 1, [5, 5]);
      samples.forEach(([x, y]) => dot(ctx, field.sx(x), field.sy(y), 2.45, '#fff5dc', plotBg));
      const x = field.sx(next[0]), y = field.sy(scanY);
      dot(ctx, x, y, 7, '#101f32d0', '#fff');
      dot(ctx, x, y, 3.8, V.amber, null, true);
    });
    colorbar(ctx, 439, 154, 11, 171, thermalColor, [20, 60, 100, 140, 180], '温度 (°C)', true);
    probe(ctx, field, inter, (x, y) => `x ${fixed(x)}  y ${fixed(y)} m  ·  T ${fixed(temperature(x, y), 1)} °C  ·  轴向应力 ${signed(stress(x, y), 1)} MPa`,
      33, 397, '白线为轴向应力等值线（−40、−80、−120 MPa）', 452);
    stroke(ctx, [[32, 413], [485, 413]], border);
    text(ctx, '贝叶斯试验排序 · 预期信息增益', 32, 430, { size: 12, weight: 650 });
    text(ctx, live.length ? 'GMP-ISE · Ti-6Al-4V' : 'GMP-ISE 快照 · Ti-6Al-4V', 484, 430,
      { align: 'right', color: faint, size: 10, maxWidth: 230 });
    candidates.forEach((candidate, i) => {
      const x = 33 + (i % 2) * 229, y = 452 + Math.floor(i / 2) * 25;
      const c = i === 0 ? V.amber : V.cyan;
      const label = shortExperiment(candidate.condition);
      const hovered = contains({ x: x - 3, y: y - 10, w: 214, h: 20 }, inter);
      if (hovered) rounded(ctx, x - 4, y - 10, 216, 22, 4, c + '20');
      text(ctx, label, x, y, { color: i === 0 ? c : faint, size: 10, maxWidth: 160 });
      text(ctx, fixed(candidate.expected_info_gain), x + 208, y, { color: c, size: 10, mono: true, align: 'right' });
      bar(ctx, x + 168, y + 6, 40, 2.5, candidate.expected_info_gain / gainMax, c);
    });

    panel(ctx, 513, 68, 431, 247, '下一采样点的选取', '板中线');
    legend(ctx, 528, 110, [['AL 不确定度', V.violet, 'dash'], ['PGAL 评分', V.mint], ['下一采样点', V.amber, 'dot']]);
    const a = axes(ctx, 579, 133, 345, 119, {
      xr: [0, fieldWidth], yr: [0, 2], xl: '中线位置 x (m)', yl: '采集函数值'
    });
    band(ctx, a, scores, [[0, 0], [fieldWidth, 0]], gradient(ctx, 0, a.y, 0, a.y + a.h, '#6be0c047', '#6be0c005'));
    line(ctx, a, curve(0, fieldWidth, 180, uncertainty), V.violet, 1.7, [5, 4]);
    line(ctx, a, scores, V.mint, 2.4);
    playhead(ctx, a, next[0], [[next[1], V.amber]]);
    probe(ctx, a, inter, x => `x ${fixed(x)} m  ·  AL ${fixed(uncertainty(x))}  ·  PGAL ${fixed(pgal(x))}`, 529, 303,
      `下一采样点 x ${fixed(next[0])} m  ·  PGAL 评分 ${fixed(next[1], 3)}`, 398);

    panel(ctx, 513, 327, 431, 181, '温度预测学习曲线', '学习过程示意');
    legend(ctx, 529, 367, [['随机采样', faint, 'dash'], ['AL', V.violet], ['PGAL', V.mint]]);
    const b = axes(ctx, 579, 387, 345, 64, {
      xr: [10, 60], yr: [0, 30], xt: [10, 20, 30, 40, 50, 60], yt: [0, 15, 30], xl: '求解次数', yl: 'RMSE (°C)'
    });
    line(ctx, b, curve(10, 60, 80, baselineRMSE), faint, 1.4, [5, 4]);
    line(ctx, b, curve(10, 60, 80, alRMSE), V.violet, 1.4);
    line(ctx, b, curve(10, 60, 80, guidedRMSE), V.mint, 2.2);
    playhead(ctx, b, count, [[rRnd, faint], [rGuided, V.mint]]);
    probe(ctx, b, inter, x => `N ${fixed(x, 0)}  ·  随机采样 ${fixed(baselineRMSE(x))}  ·  AL ${fixed(alRMSE(x))}  ·  PGAL ${fixed(guidedRMSE(x))} °C`,
      529, 496, `N ${budget}  ·  PGAL RMSE ${fixed(rGuided)} °C`, 398);

    return [
      { k: '当前 FEM 预算', v: budget + ' 次求解' },
      { k: '随机采样 RMSE', v: fixed(rRnd) + ' °C' },
      { k: 'PGAL RMSE', v: fixed(rGuided) + ' °C' },
      { k: '相对随机采样的误差降幅', v: Math.round((1 - rGuided / rRnd) * 100) + '%' }
    ];
  });

  function shortExperiment(condition) {
    if (/MT2\.0/.test(condition)) return 'MT2.0 多轴试验 + DIC';
    if (/高温/.test(condition)) return '高温拉伸';
    if (/高应变率/.test(condition)) return '高应变率拉伸';
    if (/GB\/T 228/.test(condition)) return '常温单轴拉伸';
    return condition.split(/[（(]/)[0].trim();
  }

  // 1.5 · Windowed FFT of the same acceleration samples shown in the time panel.
  function spectrum(samples, rate) {
    const n = samples.length, re = new Float64Array(n), im = new Float64Array(n);
    let weight = 0;
    for (let i = 0, j = 0; i < n; i++) {
      const win = 0.5 - 0.5 * Math.cos(TAU * i / (n - 1));
      re[j] = samples[i] * win;
      weight += win;
      let bit = n >> 1;
      while (bit && (j & bit)) {
        j ^= bit;
        bit >>= 1;
      }
      j ^= bit;
    }
    for (let size = 2; size <= n; size *= 2) {
      for (let base = 0; base < n; base += size) {
        for (let j = 0; j < size / 2; j++) {
          const angle = -TAU * j / size, c = Math.cos(angle), s = Math.sin(angle);
          const a = base + j, b = a + size / 2;
          const rr = re[b] * c - im[b] * s, ii = re[b] * s + im[b] * c;
          re[b] = re[a] - rr;
          im[b] = im[a] - ii;
          re[a] += rr;
          im[a] += ii;
        }
      }
    }
    return Array.from({ length: n / 2 + 1 }, (_, i) =>
      [i * rate / n, (i === 0 || i === n / 2 ? 1 : 2) * Math.hypot(re[i], im[i]) / weight]);
  }

  const vibration = memo((damage, noise) => {
    const rate = 512, n = 4096, stiffness = 1 - damage * 0.0072;
    const fHealthy = 14.2, fDamaged = fHealthy * Math.sqrt(stiffness);
    const f2Healthy = 88.5, f2Damaged = f2Healthy * Math.sqrt(0.5 + 0.5 * stiffness);
    const rand = seeded(181);
    const signal = (f1, f2, s) => Math.exp(-0.16 * s) * (1.63 * Math.sin(TAU * f1 * s) + 0.47 * Math.sin(TAU * f2 * s + 0.6));
    const a = Array.from({ length: n }, (_, i) => signal(fHealthy, f2Healthy, i / rate));
    const b = Array.from({ length: n }, (_, i) => signal(fDamaged, f2Damaged, i / rate) +
      noise * (rand() + rand() + rand() + rand() - 2) * Math.sqrt(3));
    return { a, b, rate, fHealthy, fDamaged, fftA: spectrum(a, rate), fftB: spectrum(b, rate) };
  });

  const states = ['健康', '轻度损伤', '中度损伤', '重度损伤'];
  const stateCodes = ['健康', '轻度', '中度', '重度'];
  const dlNames = ['1D-CNN', 'RNN', 'LSTM', 'GRU', 'TCN'];
  const dlScores = [0.958, 0.865, 0.934, 0.942, 0.971];

  function confusion(accuracy) {
    return states.map((_, r) => {
      const diagonal = accuracy + [0.022, -0.028, -0.012, 0.018][r];
      const weights = states.map((_, c) => c === r ? 0 : 0.18 ** (Math.abs(r - c) - 1));
      const sum = weights.reduce((a, b) => a + b, 0);
      return weights.map((v, c) => c === r ? diagonal : (1 - diagonal) * v / sum);
    });
  }

  install('shm_deep_learning', (ctx, p, t, inter) => {
    const [damage, noise, index] = p, active = clamp(Math.round(index), 0, 4);
    const m = vibration(damage, noise);
    const state = damage < 5 ? 0 : damage < 20 ? 1 : damage < 38 ? 2 : 3;
    const modelAccuracy = dlScores.map(v => v - 0.28 * noise);
    const accuracy = modelAccuracy[active], cm = confusion(accuracy);
    const f1 = mean(cm.map((row, i) => 2 * row[i] / (1 + cm.reduce((sum, r) => sum + r[i], 0))));
    const delta = m.fDamaged - m.fHealthy;

    header(ctx, '结构健康监测（SHM）· 悬臂梁损伤诊断',
      '模拟振动信号 · 加窗 FFT 分析 · 分类模型性能对比示意',
      states[state], [V.mint, V.cyan, V.amber, V.rose][state]);
    panel(ctx, 16, 68, 548, 126, '悬臂梁振动', '振幅已放大');
    const start = 58, length = 473, base = 145;
    const sy = u => base - 15 * beamModes[0].shape(u) * Math.sin(TAU * 3 * t);
    stroke(ctx, [[start, base], [start + length, base]], '#a5bbd189', 1, [5, 4]);
    polygon(ctx, curve(0, 1, 65, u => sy(u) - 5).map(([u, y]) => [start + u * length, y])
      .concat(curve(0, 1, 65, u => sy(u) + 5).reverse().map(([u, y]) => [start + u * length, y])),
      gradient(ctx, start, 0, start + length, 0, '#527f9c', '#71d6ea'));
    fixedEnd(ctx, start, base, 48);
    const crackX = start + length * 0.32, crackY = sy(0.32);
    if (damage > 0) {
      const depth = 2 + 7 * damage / 55;
      const crack = [[crackX - 3, crackY - 6], [crackX + 1, crackY - 3], [crackX - 2, crackY - 1],
        [crackX + 3, crackY - 5 + depth]];
      stroke(ctx, crack, plotBg, 3);
      stroke(ctx, crack, V.rose, 1.4);
      stroke(ctx, [[crackX, crackY + 8], [crackX, 169]], '#fb7185a0', 1, [3, 3]);
      text(ctx, `裂缝处刚度降低 ${fixed(damage, 0)}%`, crackX - 9, 179, { color: V.rose, size: 10.5 });
    }
    const sensor = start + length * 0.89, sensorY = sy(0.89);
    rounded(ctx, sensor - 4, sensorY - 12, 8, 8, 2, V.amber, plotBg);
    text(ctx, '加速度计', 541, 179, { color: faint, align: 'right', size: 10.5 });

    const waveformData = data => data.slice(0, Math.ceil(0.4 * m.rate) + 1).map((v, i) => [i / m.rate, v]);
    const healthyTrace = waveformData(m.a), damagedTrace = waveformData(m.b);
    panel(ctx, 16, 206, 548, 145, '加速度时程');
    legend(ctx, 366, 226, [['健康状态', faint, 'dash'], ['当前状态', V.cyan]], 9.5);
    const a = axes(ctx, 80, 245, 465, 52, {
      xr: [0, 0.4], yr: [-2.7, 2.7], yt: [-2.7, 0, 2.7], xl: '时间 (s)', yl: 'a (m/s²)'
    });
    clipped(ctx, a, () => {
      line(ctx, a, healthyTrace, faint, 1.3, [4, 4]);
      line(ctx, a, damagedTrace, V.cyan, 1.9);
    });
    const cursorTime = 0.4 * t;
    playhead(ctx, a, cursorTime, [[sample(damagedTrace, cursorTime), V.cyan]]);
    probe(ctx, a, inter, x => `t ${fixed(x, 3)} s  ·  健康 ${signed(sample(healthyTrace, x))}  ·  当前 ${signed(sample(damagedTrace, x))} m/s²`,
      32, 340, `t ${fixed(cursorTime, 3)} s  ·  当前 ${signed(sample(damagedTrace, cursorTime))} m/s²  ·  采样率 ${m.rate} Hz`, 514);

    panel(ctx, 16, 363, 548, 145, 'FFT 幅值谱', '一阶模态局部放大');
    const b = axes(ctx, 80, 402, 465, 52, {
      xr: [7, 21], yr: [0, 1.3], yt: [0, 0.65, 1.3], xl: '频率 (Hz)', yl: '|a| (m/s²)'
    });
    const fftA = m.fftA.filter(([f]) => f >= 7 && f <= 21), fftB = m.fftB.filter(([f]) => f >= 7 && f <= 21);
    clipped(ctx, b, () => {
      band(ctx, b, fftB, [[7, 0], [21, 0]], '#6be0c02a');
      line(ctx, b, fftA, V.amber, 1.4, [4, 3]);
      line(ctx, b, fftB, V.mint, 2.3);
      if (Math.abs(delta) > 0.15) {
        arrow(ctx, [b.sx(m.fHealthy), b.sy(1.17)], [b.sx(m.fDamaged), b.sy(1.17)], '#f8e4a8', 1.2, 6);
      }
    });
    probe(ctx, b, inter, x => `f ${fixed(x)} Hz  ·  健康 ${fixed(sample(fftA, x), 3)}  ·  当前 ${fixed(sample(fftB, x), 3)} m/s²`,
      32, 496, `一阶频率 ${fixed(m.fHealthy)} → ${fixed(m.fDamaged)} Hz  ·  Δf ${signed(delta)} Hz`, 512);

    panel(ctx, 576, 68, 368, 440, '损伤状态分类模型', '准确率示例');
    const accArea = { x: 660, y: 118, w: 209, h: 145 };
    let barDetail = `已选 ${dlNames[active]}  ·  准确率 ${fixed(accuracy * 100, 1)}%`;
    dlNames.forEach((name, i) => {
      const y = 126 + i * 29, color = i === active ? V.mint : V.cyan;
      const hover = contains({ x: 590, y: y - 13, w: 339, h: 26 }, inter);
      if (hover || i === active) rounded(ctx, 587, y - 12, 346, 24, 5, color + '19');
      text(ctx, name, 595, y, { color: i === active ? color : faint, size: 11.5, weight: 650 });
      bar(ctx, accArea.x, y - 3, accArea.w, 6, modelAccuracy[i], color);
      text(ctx, fixed(modelAccuracy[i] * 100, 1) + '%', 921, y, { size: 11, mono: true, align: 'right' });
      if (hover) barDetail = `${name}  ·  准确率 ${fixed(modelAccuracy[i] * 100, 2)}%`;
    });
    text(ctx, barDetail, 594, 274, { size: 10.5, color: faint, mono: true });
    stroke(ctx, [[592, 286], [928, 286]], border);
    text(ctx, '混淆矩阵', 594, 303, { weight: 650, size: 12 });
    text(ctx, '按行归一化', 925, 303, { color: faint, size: 10, align: 'right' });
    const x0 = 667, y0 = 350, cell = 28;
    const cmColor = v => palette([[22, 38, 61], [35, 120, 132], [115, 227, 188]], v);
    let cmDetail = '每行表示同一真实类别下各预测类别的占比。';
    text(ctx, '预测类别', x0 + 2 * cell, 321, { align: 'center', color: faint, size: 10 });
    ctx.save();
    ctx.translate(619, y0 + 2 * cell);
    ctx.rotate(-Math.PI / 2);
    text(ctx, '真实类别', 0, 0, { align: 'center', color: faint, size: 10 });
    ctx.restore();
    cm.forEach((r, i) => {
      text(ctx, stateCodes[i], x0 + (i + 0.5) * cell, 339, { align: 'center', color: V.ink, size: 9.5 });
      text(ctx, stateCodes[i], x0 - 10, y0 + (i + 0.5) * cell, { align: 'right', color: V.ink, size: 9.5 });
      r.forEach((v, j) => {
        const x = x0 + j * cell, y = y0 + i * cell;
        const isOver = contains({ x, y, w: cell, h: cell }, inter);
        rounded(ctx, x + 1, y + 1, cell - 2, cell - 2, 3, cmColor(v), isOver ? '#fff' : null);
        text(ctx, fixed(v * 100, 0), x + cell / 2, y + cell / 2,
          { align: 'center', color: v > 0.58 ? plotBg : V.ink, size: 10, mono: true });
        if (isOver) cmDetail = `实际为${states[i]} → 预测为${states[j]}  ·  ${fixed(v * 100, 1)}%`;
      });
    });
    colorbar(ctx, 837, 359, 10, 93, cmColor, [0, 50, 100], '行占比 (%)', true);
    text(ctx, cmDetail, 594, 489, { color: faint, size: 10.5, maxWidth: 333 });

    return [
      { k: '一阶固有频率', v: `${fixed(m.fDamaged)} Hz (${signed(100 * delta / m.fHealthy, 1)}%)` },
      { k: '损伤状态判定', v: states[state] },
      { k: `${dlNames[active]} 准确率`, v: fixed(accuracy * 100, 1) + '%' },
      { k: '宏平均 F1 分数', v: fixed(f1, 3) }
    ];
  });

  // 1.6 · Direct stiffness solution and a visual model of graph message passing.
  const trussNodes = [[0, 0], [2, 0], [4, 0], [6, 0], [1, 1.5], [3, 1.5], [5, 1.5]];
  const trussEdges = [[0, 1], [1, 2], [2, 3], [4, 5], [5, 6], [0, 4], [4, 1], [1, 5], [5, 2], [2, 6], [6, 3]];
  const trussSolve = memo((load, modulus) => {
    const n = trussNodes.length * 2, EA = modulus * 1e9 * 1.2e-3;
    const K = Array.from({ length: n }, () => Array(n).fill(0));
    const loadVector = Array(n).fill(0);
    const elements = trussEdges.map(([i, j]) => {
      const dx = trussNodes[j][0] - trussNodes[i][0], dy = trussNodes[j][1] - trussNodes[i][1];
      const length = Math.hypot(dx, dy), dir = [-dx / length, -dy / length, dx / length, dy / length];
      const dofs = [2 * i, 2 * i + 1, 2 * j, 2 * j + 1], k = EA / length;
      dofs.forEach((a, r) => dofs.forEach((b, c) => { K[a][b] += k * dir[r] * dir[c]; }));
      return { dofs, dir, k, length };
    });
    loadVector[9] = -350 * load;
    loadVector[11] = -1000 * load;
    const free = Array.from({ length: n }, (_, i) => i).filter(i => ![0, 1, 7].includes(i));
    const result = V.solveLinear(free.map(i => free.map(j => K[i][j])), free.map(i => loadVector[i]));
    const u = Array(n).fill(0);
    free.forEach((dof, i) => { u[dof] = result[i]; });
    const forces = elements.map(({ dofs, dir, k }) => k * dofs.reduce((sum, f, i) => sum + u[f] * dir[i], 0) / 1000);
    return { u, forces, elements };
  });

  install('gnn_truss', (ctx, p, t, inter) => {
    const [load, modulus, gn] = p, hops = Math.round(gn);
    const { u, forces, elements } = trussSolve(load, modulus);
    const estimate = u.map((v, i) => v * (1 - 0.22 / hops ** 2 * (i % 2 ? 1 : 0.7) + 0.015 * Math.sin(i * 3.1)));
    const maxUy = Math.max(...trussNodes.map((_, i) => Math.abs(1000 * u[2 * i + 1])));
    const limit = Math.ceil(Math.max(...forces.map(Math.abs)) / 10) * 10;
    const exaggeration = Math.min(42, 0.42 / Math.max(...u.map(Math.abs)));
    header(ctx, '华伦桁架 · 图神经网络消息传递',
      '以直接刚度法求得的 FEM 解为基准 · 演示 GNN 如何沿边传递消息并预测位移', `${hops} 跳邻域聚合`, V.mint);
    panel(ctx, 16, 68, 597, 440, '变形后桁架的杆件轴力', `变形放大 ×${fixed(exaggeration, 1)}`);
    const a = axes(ctx, 81, 134, 507, 228, {
      xr: [-0.4, 6.6], yr: [-0.82, 2.45], xt: [0, 1, 2, 3, 4, 5, 6], yt: [-0.5, 0, 0.5, 1, 1.5, 2],
      xl: '纵向坐标 (m)', yl: '标高 (m)'
    });
    const toPx = (vec, gain) => trussNodes.map(([x, y], i) => [a.sx(x + gain * vec[2 * i]), a.sy(y + gain * vec[2 * i + 1])]);
    const reference = toPx(u, 0), deformed = toPx(u, exaggeration), gnn = toPx(estimate, exaggeration);
    const responseRow = i => ({ x: 632, y: 143 + i * 44, w: 299, h: 40 });
    const hoveredRow = trussNodes.findIndex((_, i) => contains(responseRow(i), inter));
    let node = hoveredRow, member = -1;
    if (contains(a, inter)) {
      let distance = 13;
      deformed.forEach(([x, y], i) => {
        const r = Math.hypot(x - inter.mx, y - inter.my);
        if (r < distance) {
          node = i;
          distance = r;
        }
      });
      if (node < 0) {
        distance = 9;
        trussEdges.forEach(([i, j], edge) => {
          const q = segmentProbe(inter, deformed[i], deformed[j]);
          if (q.distance < distance) {
            member = edge;
            distance = q.distance;
          }
        });
      }
    }
    const roots = new Set(node >= 0 ? [node] : member >= 0 ? trussEdges[member] : []);
    const nearby = new Set(roots);
    const neighbors = trussEdges.map(([i, j]) => {
      const highlight = roots.has(i) || roots.has(j);
      if (highlight) {
        nearby.add(i);
        nearby.add(j);
      }
      return highlight;
    });

    clipped(ctx, a, () => {
      if (contains(a, inter) && !roots.size) hairline(ctx, a, inter.mx, inter.my);
      trussEdges.forEach(([i, j]) => stroke(ctx, [reference[i], reference[j]], '#849fb674', 1.4, [4, 5]));
      [0, 3].forEach(i => support(ctx, ...reference[i], i === 3));
      [4, 5].forEach((i, j) => {
        const [x, y] = deformed[i];
        const startY = y - (j ? 46 : 32);
        arrow(ctx, [x, startY], [x, y - 10], V.rose, 1.8);
        text(ctx, `${fixed(load * (j ? 1 : 0.35), 0)} kN`, x, startY - 9, { color: V.rose, size: 9.5, align: 'center' });
      });
      trussEdges.forEach(([i, j], k) => {
        const active = !roots.size || neighbors[k];
        const color = forceColor(0.5 + 0.5 * forces[k] / limit);
        ctx.save();
        ctx.globalAlpha = active ? 1 : 0.39;
        stroke(ctx, [deformed[i], deformed[j]], '#0b1929', 7);
        if (neighbors[k]) stroke(ctx, [deformed[i], deformed[j]], '#f4faff67', 8);
        stroke(ctx, [deformed[i], deformed[j]], color, member === k ? 5.5 : 3.5);
        stroke(ctx, [gnn[i], gnn[j]], '#eacbfcba', 1.2, [4, 5]);
        if (active) {
          const ph = (t * 4 + k * 0.173) % 1;
          const from = k % 2 ? deformed[j] : deformed[i];
          const to = k % 2 ? deformed[i] : deformed[j];
          const at = f => [mix(from[0], to[0], f), mix(from[1], to[1], f)];
          stroke(ctx, [at(Math.max(0, ph - 0.12)), at(ph)], '#f2ffff92', 1.7);
          dot(ctx, ...at(ph), 2.7, '#eefdfa', null, true);
        }
        ctx.restore();
      });
      deformed.forEach(([x, y], i) => {
        const inNeighborhood = nearby.has(i);
        dot(ctx, x, y, roots.has(i) ? 9 : 7, inNeighborhood ? '#e8f8fd' : '#1b3b53',
          inNeighborhood ? V.mint : '#b0cbe3', inNeighborhood);
        text(ctx, String(i), x, y + 0.5, { color: inNeighborhood ? plotBg : V.ink, size: 9.5, align: 'center', mono: true, weight: 700 });
      });
    });
    legend(ctx, 33, 420, [['未变形桁架', faint, 'dash'], ['GNN 预测变形', '#eacbfc', 'dash'], ['消息传递', V.mint, 'dot']]);
    colorbar(ctx, 101, 456, 404, 8, forceColor, [-limit, 0, limit], '杆件轴力 (kN) · 受压 (−) / 受拉 (+)');
    let graphDetail = '将光标移至节点或杆件，查看一跳邻域。';
    if (node >= 0) {
      graphDetail = `节点 ${node}  ·  Ux ${signed(u[2 * node] * 1000, 4)} mm  ·  Uy ${signed(u[2 * node + 1] * 1000, 4)} mm  ·  节点度数 ${trussEdges.filter(e => e.includes(node)).length}`;
    } else if (member >= 0) {
      const [i, j] = trussEdges[member];
      graphDetail = `杆件 ${i}–${j}  ·  N ${signed(forces[member], 3)} kN  ·  L ${fixed(elements[member].length, 3)} m`;
    } else if (contains(a, inter)) {
      graphDetail = `x ${fixed(a.vx(inter.mx))} m  ·  y ${fixed(a.vy(inter.my))} m`;
    }
    text(ctx, graphDetail, 33, 492, { color: faint, size: 10.5, mono: true, maxWidth: 551 });

    panel(ctx, 625, 68, 319, 440, '节点竖向位移', 'mm');
    legend(ctx, 640, 111, [['FEM', V.cyan], ['GNN', V.violet]]);
    const ux = 710, uw = 151;
    text(ctx, '节点', 641, 132, { color: faint, size: 10 });
    text(ctx, '竖向位移绝对值', ux, 132, { color: faint, size: 10 });
    text(ctx, 'FEM', 921, 132, { color: faint, size: 10, align: 'right' });
    const maxDisplacement = Math.max(0.1, maxUy);
    trussNodes.forEach((_, i) => {
      const box = responseRow(i), by = box.y + 19, exact = u[2 * i + 1] * 1000, guess = estimate[2 * i + 1] * 1000;
      if (nearby.has(i)) rounded(ctx, box.x, box.y, box.w, box.h, 5, '#6be0c01c', roots.has(i) ? '#6be0c07a' : null);
      text(ctx, `N${i}`, 641, by, { color: nearby.has(i) ? V.mint : faint, size: 11, mono: true });
      bar(ctx, ux, by - 7, uw, 5, Math.abs(exact) / maxDisplacement, V.cyan);
      bar(ctx, ux, by + 3, uw, 5, Math.abs(guess) / maxDisplacement, V.violet);
      text(ctx, signed(exact, 2), 921, by, { size: 10.5, mono: true, align: 'right' });
    });
    const rowDetail = node >= 0 ?
      `N${node}  ·  FEM ${signed(u[2 * node + 1] * 1000, 3)}  ·  GNN ${signed(estimate[2 * node + 1] * 1000, 3)} mm` :
      member >= 0 ? `N${trussEdges[member][0]} / N${trussEdges[member][1]} Uy  ·  ${trussEdges[member].map(i => signed(u[2 * i + 1] * 1000, 3)).join(' / ')} mm` :
        `位移标尺 0–${fixed(maxDisplacement)} mm`;
    text(ctx, rowDetail, 640, 486, { color: faint, size: 10.5, mono: true, maxWidth: 289 });
    const rmse = Math.sqrt(mean(trussNodes.map((_, i) => ((u[2 * i + 1] - estimate[2 * i + 1]) * 1000) ** 2)));
    return [
      { k: '最大竖向位移', v: fixed(maxUy) + ' mm' },
      { k: '消息传递层数', v: hops + ' 层' },
      { k: 'GNN 节点 RMSE', v: fixed(rmse, 3) + ' mm' },
      { k: '最大轴力绝对值', v: fixed(Math.max(...forces.map(Math.abs))) + ' kN' }
    ];
  });

  // 1.7 · Inverse axial-bar model. The trial displacement has a fixed end and
  // its strain is fit using sensor error plus the integrated balance EA u' = F.
  const barLength = 2.4, barE = 206, nominalTip = 80e3 * barLength * 1000 / (barE * 1e9 * 650e-6);
  const defect = x => Math.exp(-0.5 * ((x - 0.61) / 0.106) ** 2);
  const barInverse = memo((damage, weight, noise) => {
    const mesh = 100;
    const cells = Array.from({ length: mesh }, (_, i) => {
      const x = (i + 0.5) / mesh;
      return [defect(x), Math.sin(Math.PI * x)];
    });
    function integrate(d, b, c, derivatives) {
      const values = [[0, 0]], dd = [0], db = [0], dc = [0];
      cells.forEach(([g, shape], i) => {
        const r = 1 - d * g;
        const strain = 1 / r + b * g + c * shape;
        values.push([(i + 1) / mesh, values[i][1] + strain / mesh]);
        if (derivatives) {
          dd.push(dd[i] + g / r ** 2 / mesh);
          db.push(db[i] + g / mesh);
          dc.push(dc[i] + shape / mesh);
        }
      });
      return { values, dd, db, dc };
    }
    const truth = integrate(damage, 0, 0, false).values;
    const locations = [0.16, 0.31, 0.46, 0.56, 0.67, 0.75, 0.88, 0.97];
    const observed = locations.map((x, i) => [x, truth[Math.round(x * mesh)][1] + noise * 0.19 * Math.sin(4.71 + i * 2.42)]);
    const path = [], dataLoss = [], pdeLoss = [];
    let params = [0.055, -0.22, 0.12];
    const first = [0, 0, 0], second = [0, 0, 0];
    for (let epoch = 0; epoch <= 500; epoch++) {
      const [d, b, c] = params, trial = integrate(d, b, c, true);
      let data = 0, physics = 0;
      const gradient = [0, 0, 0];
      observed.forEach(([x, measure]) => {
        const i = Math.round(x * mesh);
        const diff = trial.values[i][1] - measure;
        data += diff * diff / observed.length;
        [trial.dd[i], trial.db[i], trial.dc[i]].forEach((v, j) => { gradient[j] += 2 * diff * v / observed.length; });
      });
      cells.forEach(([g, shape]) => {
        const r = 1 - d * g, noiseStrain = b * g + c * shape, residual = r * noiseStrain;
        physics += residual ** 2 / mesh;
        [-g * noiseStrain, r * g, r * shape].forEach((v, j) => { gradient[j] += weight * 2 * residual * v / mesh; });
      });
      if (epoch % 2 === 0) {
        path.push([epoch, params.slice()]);
        dataLoss.push([epoch, Math.max(1e-10, data)]);
        pdeLoss.push([epoch, Math.max(1e-10, physics)]);
      }
      const learningRate = mix(0.028, 0.005, epoch / 500);
      params = params.map((v, i) => {
        first[i] = 0.9 * first[i] + 0.1 * gradient[i];
        second[i] = 0.999 * second[i] + 0.001 * gradient[i] ** 2;
        const m = first[i] / (1 - 0.9 ** (epoch + 1));
        const vHat = second[i] / (1 - 0.999 ** (epoch + 1));
        return v - learningRate * m / (Math.sqrt(vHat) + 1e-9);
      });
      params[0] = clamp(params[0], 0, 0.68);
    }
    return { path, dataLoss, pdeLoss, observed, truth, integrate };
  });

  const displacementColor = u => palette([[28, 39, 76], [45, 101, 163], [57, 187, 195], [218, 244, 164]], u);

  install('fem_pinn_inverse', (ctx, p, t, inter) => {
    const [damage, lambda, noise] = p, m = barInverse(damage, lambda, noise);
    const idx = Math.round(t * 250), [epoch, params] = m.path[idx];
    const trueE = x => barE * (1 - damage * defect(x / barLength));
    const estimatedE = x => barE * (1 - params[0] * defect(x / barLength));
    const tipEstimate = m.integrate(...params, false).values;
    const toPhysical = rows => rows.map(([x, u]) => [x * barLength, u * nominalTip]);
    const fem = toPhysical(m.truth), trial = toPhysical(tipEstimate), sensors = toPhysical(m.observed);
    const highU = 2.5, centerE = barE * (1 - damage);
    const estimateE = m.path.map(([ep, [d]]) => [ep, barE * (1 - d)]);
    const finalD = m.path.at(-1)[1][0];

    header(ctx, 'FEM–PINN · 位移场正演与弹性模量反演',
      '轴杆承受 80 kN 拉力 · 结合稀疏位移观测与力平衡约束反演弹性模量',
      `迭代 ${epoch} / 500 轮`, lambda ? V.mint : V.amber);

    panel(ctx, 16, 68, 470, 254, '正演位移场', '端部拉力 80 kN');
    const strip = (label, rows, y) => {
      const x = 81, w = 382, n = 130;
      text(ctx, label, x - 9, y + 5.5, { align: 'right', size: 10, color: faint });
      for (let i = 0; i < n; i++) {
        ctx.fillStyle = displacementColor(sample(rows, barLength * (i + 0.5) / n) / highU);
        ctx.fillRect(x + w * i / n, y, w / n + 0.4, 11);
      }
    };
    strip('FEM', fem, 109);
    strip('PINN', trial, 126);
    colorbar(ctx, 101, 162, 341, 7, displacementColor, [0, 1.25, 2.5], '轴向位移 (mm)');
    const a = axes(ctx, 81, 198, 382, 66, {
      xr: [0, barLength], yr: [0, highU], yt: [0, 1.25, 2.5], xl: '杆轴坐标 x (m)', yl: '位移 u (mm)'
    });
    clipped(ctx, a, () => {
      line(ctx, a, fem, V.amber, 1.6, [5, 4]);
      line(ctx, a, trial, V.mint, 2.1);
      sensors.forEach(([x, y]) => dot(ctx, a.sx(x), a.sy(y), 2.8, '#f4f9ff', plotBg));
    });
    const stripArea = { x: 81, y: 109, w: 382, h: 28 };
    if (contains(stripArea, inter)) {
      stroke(ctx, [[inter.mx, 105], [inter.mx, 141]], '#f8fafc', 1);
      const x = a.vx(inter.mx);
      text(ctx, `x ${fixed(x)} m  ·  FEM ${fixed(sample(fem, x), 3)}  ·  PINN ${fixed(sample(trial, x), 3)} mm`,
        32, 310, { color: faint, size: 10.5, mono: true, maxWidth: 437 });
    } else {
      probe(ctx, a, inter, x => `x ${fixed(x)} m  ·  FEM ${fixed(sample(fem, x), 3)}  ·  PINN ${fixed(sample(trial, x), 3)} mm`,
        32, 310, 'FEM（虚线）· PINN（实线）· 传感器测量值（圆点）', 437);
    }

    panel(ctx, 16, 334, 470, 174, '弹性模量反演结果 E(x)', 'GPa');
    const b = axes(ctx, 81, 377, 382, 75, {
      xr: [0, barLength], yr: [60, 220], yt: [60, 140, 220], xl: '杆轴坐标 x (m)', yl: 'E (GPa)'
    });
    band(ctx, b, curve(0, barLength, 90, estimatedE), [[0, barE], [barLength, barE]], '#6be0c022');
    line(ctx, b, curve(0, barLength, 90, trueE), V.amber, 1.75, [5, 4]);
    line(ctx, b, curve(0, barLength, 90, estimatedE), V.mint, 2.2);
    probe(ctx, b, inter, x => `x ${fixed(x)} m  ·  参考值 ${fixed(trueE(x), 1)}  ·  反演值 ${fixed(estimatedE(x), 1)} GPa`, 32, 495,
      `缺陷中心 x ${fixed(0.61 * barLength)} m  ·  E ${fixed(estimatedE(0.61 * barLength), 1)} GPa`, 437);

    panel(ctx, 498, 68, 446, 207, '弹性模量识别过程', '缺陷中心');
    legend(ctx, 514, 107, [['E 参考值', V.amber, 'dash'], ['E 识别值', V.mint]]);
    const c = axes(ctx, 563, 130, 359, 94, {
      xr: [0, 500], yr: [60, 220], xt: [0, 100, 200, 300, 400, 500], yt: [60, 100, 140, 180, 220],
      xl: '优化轮次', yl: 'E (GPa)'
    });
    line(ctx, c, [[0, centerE], [500, centerE]], V.amber, 1.4, [5, 4]);
    line(ctx, c, estimateE, V.mint, 2.2);
    playhead(ctx, c, epoch, [[estimateE[idx][1], V.mint]]);
    probe(ctx, c, inter, ep => `第 ${fixed(ep, 0)} 轮  ·  E ${fixed(sample(estimateE, ep))} GPa  ·  参考值 ${fixed(centerE)} GPa`,
      512, 263, `第 ${epoch} 轮  ·  E ${fixed(estimateE[idx][1])} GPa  ·  参考值 ${fixed(centerE)} GPa`, 417);

    panel(ctx, 498, 287, 446, 221, '数据损失与 PDE 损失', `λ = ${fixed(lambda)}`);
    legend(ctx, 514, 325, [['观测误差 MSE', V.cyan], ['力平衡残差 MSE', V.violet]]);
    const d = axes(ctx, 563, 347, 359, 105, {
      xr: [0, 500], yr: [1e-10, 0.1], xt: [0, 100, 200, 300, 400, 500], yt: [1e-10, 1e-8, 1e-6, 1e-4, 1e-2],
      xl: '优化轮次', yl: '归一化损失', log: true, fmtY: v => v.toExponential(0)
    });
    clipped(ctx, d, () => {
      line(ctx, d, m.dataLoss, V.cyan, 1.85);
      line(ctx, d, m.pdeLoss, V.violet, 1.85);
    });
    playhead(ctx, d, epoch, [[m.dataLoss[idx][1], V.cyan], [m.pdeLoss[idx][1], V.violet]]);
    const lossLabel = ep => `第 ${fixed(ep, 0)} 轮  ·  数据 ${sample(m.dataLoss, ep).toExponential(2)}  ·  PDE ${sample(m.pdeLoss, ep).toExponential(2)}`;
    probe(ctx, d, inter, lossLabel, 512, 496, lossLabel(epoch), 416);

    return [
      { k: '真实损伤比 d', v: fixed(damage * 100, 1) + '%' },
      { k: 'PINN 反演损伤比', v: fixed(finalD * 100, 1) + '%' },
      { k: '反演绝对误差', v: fixed(Math.abs(finalD - damage) * 100) + ' 个百分点' },
      { k: '物理损失权重 λ', v: fixed(lambda) }
    ];
  });

  // 1.8 · EFI elimination using leverage from the Fisher information matrix.
  const efi = memo(ns => {
    const candidates = ticks(0.06, 1, 12);
    const modes = x => beamModes.map(m => m.shape(x));
    const information = xs => xs.reduce(([a, b, c], x) => {
      const [v, w] = modes(x);
      return [a + v * v, b + v * w, c + w * w];
    }, [0, 0, 0]);
    while (candidates.length > ns) {
      const [a, b, c] = information(candidates), det = a * c - b * b;
      const scores = candidates.map(x => {
        const [v, w] = modes(x);
        return (c * v * v - 2 * b * v * w + a * w * w) / det;
      });
      candidates.splice(scores.indexOf(Math.min(...scores)), 1);
    }
    const [a, b, c] = information(candidates);
    return { sensors: candidates, determinant: a * c - b * b };
  });

  function normalCDF(z) {
    const x = Math.abs(z) / Math.sqrt(2);
    const k = 1 / (1 + 0.3275911 * x);
    const tail = 0.5 * (((((1.061405429 * k - 1.453152027) * k + 1.421413741) * k - 0.284496736) * k + 0.254829592) * k * Math.exp(-x * x));
    return z < 0 ? tail : 1 - tail;
  }

  const reliabilityTrials = (() => {
    const rand = seeded(421);
    return Array.from({ length: 8192 }, () => Math.sqrt(-2 * Math.log(Math.max(1e-12, rand()))) * Math.cos(TAU * rand()));
  })();

  const agents = [
    { title: '结构设计', sub: '参数化有限元模型', x: 36, y: 138, w: 152, color: V.cyan, call: '建立有限元模型并求解' },
    { title: '参数反演', sub: '识别材料参数', x: 250, y: 108, w: 172, color: V.violet, call: '拟合弹性模量分布' },
    { title: '损伤识别', sub: '估算刚度损失', x: 250, y: 170, w: 172, color: V.rose, call: '判定损伤等级并评估置信度' },
    { title: '传感器布置 · EFI-FIM', sub: '筛选观测通道', x: 502, y: 108, w: 174, color: V.amber, call: '对候选测点进行排序' },
    { title: '可靠度 · FORM-MC', sub: '评估极限状态', x: 502, y: 170, w: 174, color: V.mint, call: '用 FORM 和蒙特卡罗法估算失效概率' },
    { title: '结果复核', sub: '复核计算与校验结果', x: 765, y: 138, w: 158, color: '#9bc9fe', call: '核查约束条件并汇总依据' }
  ];

  const links = [
    [[188, 151], [219, 151], [219, 132], [249, 132]],
    [[188, 174], [219, 174], [219, 194], [249, 194]],
    [[422, 132], [501, 132]],
    [[422, 194], [501, 194]],
    [[676, 132], [725, 132], [725, 151], [764, 151]],
    [[676, 194], [725, 194], [725, 174], [764, 174]],
    [[336, 154], [336, 169]],
    [[589, 154], [589, 169]]
  ];

  function pathPoint(points, fraction) {
    const lengths = points.slice(1).map((p, i) => Math.hypot(p[0] - points[i][0], p[1] - points[i][1]));
    let position = fraction * lengths.reduce((a, b) => a + b, 0);
    for (let i = 0; i < lengths.length; i++) {
      if (position <= lengths[i] || i === lengths.length - 1) {
        return points[i].map((v, axis) => mix(v, points[i + 1][axis], position / lengths[i]));
      }
      position -= lengths[i];
    }
    return points[0];
  }

  install('llm_multi_agent', (ctx, p, t, inter) => {
    const [sensors, cv, service] = p, ns = Math.round(sensors);
    const active = Math.min(5, Math.floor(t * 6));
    const sensorPlan = efi(ns), mu = 30, sd = mu * cv / 100;
    const beta = (mu - service) / sd, pf = normalCDF(-beta);
    const hits = reliabilityTrials.reduce((n, z) => n + (z < -beta ? 1 : 0), 0);
    const pdf = r => Math.exp(-0.5 * ((r - mu) / sd) ** 2) / (sd * Math.sqrt(TAU));
    const pdfLims = [Math.min(mu - 4 * sd, service - sd * 0.6), mu + 4 * sd];

    header(ctx, '工程智能体 · 结构设计审查流程',
      'GMP-ISE 流程仿真 · 工具调用、传感器布置与结构可靠度分析',
      '流程回放', V.cyan);
    panel(ctx, 16, 68, 928, 184, '六个智能体的协作流程');
    legend(ctx, 752, 88, [['词元', V.cyan, 'dot'], ['工具调用数据包', V.amber, 'band']]);
    links.forEach((points, i) => {
      stroke(ctx, points, '#57738e', 1.35);
      arrow(ctx, points.at(-2), points.at(-1), '#7894ac', 1.35, 6);
      const phase = (t * 5 + i * 0.139) % 1;
      const [tx, ty] = pathPoint(points, phase), [px, py] = pathPoint(points, (phase + 0.53) % 1);
      dot(ctx, tx, ty, 2.6, V.cyan, null, true);
      rounded(ctx, px - 3, py - 2.6, 6, 5.2, 1, V.amber, '#ffedbd');
    });
    let selected = agents[active];
    agents.forEach((agent, i) => {
      const { title, sub, color, x, y, w } = agent;
      const hover = contains({ x, y, w, h: 46 }, inter);
      if (hover) selected = agent;
      const focused = i === active || hover;
      rounded(ctx, x, y, w, 46, 7, focused ?
        gradient(ctx, x, y, x + w, y + 46, color + '3c', '#152b43') : '#13253a', focused ? color : '#435d76');
      dot(ctx, x + 12, y + 14, 2.55, focused ? color : '#6a849d', null, focused);
      text(ctx, title, x + 22, y + 14, { size: 12, weight: 700, color, maxWidth: w - 30 });
      text(ctx, sub, x + 12, y + 32, { color: faint, size: 9.7, maxWidth: w - 22 });
    });
    const tokens = Math.floor(720 * t) + 38, invocations = 1 + Math.floor(t * 11);
    stroke(ctx, [[32, 228], [928, 228]], border);
    text(ctx, `${selected.title} · ${selected.call}`, 33, 239, { color: selected.color, size: 10.5, maxWidth: 652 });
    text(ctx, `${tokens} 个词元  /  调用工具 ${invocations} 次`, 928, 239, { align: 'right', color: faint, mono: true, size: 10.5 });

    panel(ctx, 16, 264, 454, 244, '有效独立法布点 · EFI-FIM', `${ns} 个传感器`);
    const x0 = 81, w = 365, y0 = 325, length = 3;
    rounded(ctx, x0, y0 - 3, w, 6, 3, gradient(ctx, x0, y0, x0 + w, y0, '#6a879f', '#b1d1e7'));
    fixedEnd(ctx, x0, y0, 26);
    const tipNearby = sensorPlan.sensors.findIndex(x => Math.hypot(inter.mx - (x0 + w * x), inter.my - y0) < 12);
    sensorPlan.sensors.forEach((x, i) => {
      const sx = x0 + w * x;
      dot(ctx, sx, y0, i === tipNearby ? 6.4 : 4.7, V.amber, '#0d2034', true);
      const label = 'S' + (i + 1);
      text(ctx, label, sx - (x > 0.98 ? 4 : 0), y0 - (i % 2 ? 11 : 19), {
        color: V.amber, align: x > 0.98 ? 'right' : 'center', size: 9.5, mono: true
      });
    });
    legend(ctx, 34, 352, [['一阶振型', V.cyan], ['二阶振型', V.violet, 'dash'], ['选定测点', V.amber, 'dot']]);
    const a = axes(ctx, x0, 371, w, 83, {
      xr: [0, length], yr: [-1.15, 1.15], yt: [-1, 0, 1], xl: '沿梁位置 (m)', yl: '归一化振型'
    });
    const mode = (i, x) => beamModes[i].shape(x / length);
    line(ctx, a, curve(0, length, 100, x => mode(0, x)), V.cyan, 2.15);
    line(ctx, a, curve(0, length, 100, x => -mode(1, x)), V.violet, 1.65, [5, 4]);
    const sensorX = sensorPlan.sensors[tipNearby];
    if (tipNearby >= 0) playhead(ctx, a, sensorX * length, [[mode(0, sensorX * length), V.amber], [-mode(1, sensorX * length), V.amber]]);
    probe(ctx, a, inter, x => `x ${fixed(x)} m  ·  φ₁ ${signed(mode(0, x), 3)}  ·  φ₂ ${signed(-mode(1, x), 3)}`, 33, 497,
      tipNearby >= 0 ? `S${tipNearby + 1} · x ${fixed(sensorX * length, 3)} m  ·  det(FIM) ${fixed(sensorPlan.determinant, 3)}` :
        `det(FIM) ${fixed(sensorPlan.determinant, 3)}  ·  ${ns} 个测点，识别前两阶弯曲模态`, 422);

    panel(ctx, 482, 264, 462, 244, 'FORM 可靠度分析 · g = R − S', `荷载 ${fixed(service, 1)} kN`);
    const betaPos = v => (v + 3) / 19;
    const betaText = beta >= 3 ? V.mint : V.rose;
    text(ctx, `β ${signed(beta)}`, 499, 312, { color: betaText, size: 22, weight: 700, mono: true });
    text(ctx, `FORM 失效概率 ${formatProbability(pf)}`, 927, 311, { align: 'right', size: 11, color: faint, mono: true });
    gauge(ctx, 511, 333, 401, betaPos(beta), [[0, V.rose], [betaPos(2), V.amber], [betaPos(4), V.mint], [1, V.cyan]],
      [-3, 0, 3, 8, 16].map(v => [betaPos(v), String(v)]), '#fff');
    const b = axes(ctx, 554, 375, 369, 77, {
      xr: pdfLims, yr: [0, pdf(mu) * 1.07], yt: [0, pdf(mu) / 2, pdf(mu)],
      xl: '抗力 R (kN)', yl: '概率密度 (kN⁻¹)', fmtX: v => fixed(v, 1), fmtY: v => fixed(v, 2)
    });
    const points = curve(...pdfLims, 166, pdf), tail = curve(pdfLims[0], service, 50, pdf);
    band(ctx, b, tail, [[pdfLims[0], 0], [service, 0]], '#fb718569');
    line(ctx, b, points, V.mint, 2.2);
    line(ctx, b, [[service, 0], [service, pdf(mu) * 1.07]], V.rose, 1.35, [4, 4]);
    const betaArea = { x: 511, y: 325, w: 401, h: 34 };
    const idle = contains(betaArea, inter) ? `β 刻度 ${signed(mix(-3, 16, (inter.mx - 511) / 401))}  ·  当前 β ${signed(beta)}` :
      `蒙特卡罗抽样 8,192 次，失效 ${hits.toLocaleString('zh-CN')} 次  ·  失效概率 ${formatProbability(hits / 8192)}`;
    probe(ctx, b, inter, r => `R ${fixed(r)} kN  ·  概率密度 ${pdf(r).toExponential(2)} kN⁻¹  ·  g ${signed(r - service)} kN`,
      499, 496, idle, 428);

    return [
      { k: 'EFI 布点数', v: ns + ' 个' },
      { k: '可靠指标 β', v: fixed(beta) },
      { k: '失效概率 P_f', v: formatProbability(pf) },
      { k: '结构可靠度', v: fixed((1 - pf) * 100, 2) + '%' }
    ];
  });

  function formatProbability(p) {
    return p > 0 && p < 0.00001 ? (p * 100).toExponential(2) + '%' : fixed(p * 100, 3) + '%';
  }
})();
