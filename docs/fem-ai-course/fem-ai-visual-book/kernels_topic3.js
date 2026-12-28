// Topic 3 · Interactive concrete science figures
window.KERNELS = window.KERNELS || {};

window.concreteStrength = (wc, cement, ageDays, scmPct, spKg) => {
  const ageFactor = Math.log(ageDays + 1.5) / Math.log(29.5);
  const abrams = 96 / 3.6 ** wc;
  const binderBonus = 0.032 * (cement - 280) + 0.14 * scmPct + 0.55 * spKg;
  return Math.max(8, Math.min(95, (abrams + binderBonus) * (0.42 + 0.58 * Math.min(1.25, ageFactor))));
};

(() => {
  const c = {
    bg: '#101f32', panel: '#15283e', plot: '#0d1b2c', border: '#35506a',
    grid: '#253c53', ink: '#f0f6ff', muted: '#a9bfd3', faint: '#7894ae',
    teal: '#5de2c4', cyan: '#64c9ff', coral: '#ff8d89', amber: '#ffcd79',
    violet: '#bcafff', blue: '#87a8ff'
  };
  const diverging = [[22, 102, 166], [43, 162, 208], [15, 29, 47], [235, 112, 97], [255, 219, 153]];
  const strengthMap = [[25, 29, 62], [42, 64, 111], [27, 114, 138], [65, 168, 151], [236, 211, 132]];
  const heatMap = [[61, 36, 107], [136, 52, 128], [220, 81, 106], [251, 152, 76], [255, 235, 144]];
  const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
  const mix = (a, b, f) => a + (b - a) * f;
  const range = (a, b, n) => Array.from({ length: n }, (_, i) => mix(a, b, i / (n - 1)));
  const mean = values => values.reduce((a, b) => a + b, 0) / values.length;
  const signed = (x, digits = 1) => (x > 0 ? '+' : '') + x.toFixed(digits);
  const unit = x => x.toFixed(0);
  const pulse = x => (1 - 2 * x * x) * Math.exp(-x * x);
  const gaussian = x => Math.exp(-x * x);
  const noise = index => {
    let h = Math.imul(index + 1, 0x9e3779b1);
    h = Math.imul(h ^ (h >>> 16), 0x21f0aaad);
    return ((h ^ (h >>> 15)) >>> 0) / 4294967296;
  };

  function label(ctx, str, x, y, size = 11, color = c.ink, align = 'left', weight = 500) {
    ctx.font = `${weight} ${size}px "PingFang SC", "Microsoft YaHei", system-ui, sans-serif`;
    ctx.textAlign = align;
    ctx.textBaseline = 'middle';
    ctx.fillStyle = color;
    ctx.fillText(str, x, y);
  }

  function rect(ctx, x, y, w, h, fill, stroke) {
    if (fill) {
      ctx.fillStyle = fill;
      ctx.fillRect(x, y, w, h);
    }
    if (stroke) {
      ctx.strokeStyle = stroke;
      ctx.lineWidth = 1;
      ctx.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
    }
  }

  function path(ctx, points, stroke, width = 1, dash = [], fill) {
    if (!points.length) return;
    ctx.beginPath();
    ctx.moveTo(...points[0]);
    for (let i = 1; i < points.length; i++) ctx.lineTo(...points[i]);
    if (fill) {
      ctx.closePath();
      ctx.fillStyle = fill;
      ctx.fill();
    }
    if (stroke) {
      ctx.strokeStyle = stroke;
      ctx.lineWidth = width;
      ctx.setLineDash(dash);
      ctx.stroke();
      ctx.setLineDash([]);
    }
  }

  function dot(ctx, x, y, fill, r = 3, stroke) {
    ctx.beginPath();
    ctx.arc(x, y, r, 0, 2 * Math.PI);
    ctx.fillStyle = fill;
    ctx.fill();
    if (stroke) {
      ctx.strokeStyle = stroke;
      ctx.lineWidth = 1.2;
      ctx.stroke();
    }
  }

  function frame(ctx, w, h, id, title, source) {
    ctx.save();
    ctx.scale(w / 960, h / 520);
    ctx.setLineDash([]);
    ctx.lineJoin = 'round';
    rect(ctx, 0, 0, 960, 520, c.bg);
    label(ctx, '专题 ' + id, 16, 17, 11, c.teal, 'left', 700);
    label(ctx, title, 16, 43, 25, c.ink, 'left', 700);
    label(ctx, source, 944, 43, 11, c.muted, 'right', 600);
    path(ctx, [[16, 63.5], [944, 63.5]], c.border);
  }

  function panel(ctx, x, y, w, h, title, subtitle) {
    rect(ctx, x, y, w, h, c.panel, c.border);
    label(ctx, title, x + 14, y + 21, 14, c.ink, 'left', 700);
    if (subtitle) label(ctx, subtitle, x + 14, y + 41, 11, c.muted);
  }

  function footer(ctx, message, caption) {
    rect(ctx, 16, 481, 928, 27, c.plot, c.border);
    label(ctx, message ? '实时探针' : '图注', 28, 494.5, 11, c.teal, 'left', 700);
    label(ctx, message || caption, 88, 494.5, 11, c.muted);
    ctx.restore();
  }

  function legend(ctx, x, y, text, color, mark = 'line', dash = []) {
    if (mark === 'dot') dot(ctx, x + 6, y, color, 3);
    else if (mark === 'box') rect(ctx, x, y - 4, 13, 8, color);
    else path(ctx, [[x, y], [x + 13, y]], color, 1.8, dash);
    label(ctx, text, x + 19, y, 11, c.muted, 'left', 600);
  }

  function axes(ctx, x, y, w, h, xt, yt, xLabel, yLabel, opts = {}) {
    const tx = opts.logX ? Math.log : v => v;
    const ty = opts.logY ? Math.log : v => v;
    const xd = opts.xDomain || [xt[0], xt[xt.length - 1]];
    const yd = opts.yDomain || [yt[0], yt[yt.length - 1]];
    const x0 = tx(xd[0]), dx = tx(xd[1]) - x0;
    const y0 = ty(yd[0]), dy = ty(yd[1]) - y0;
    const flip = opts.reverseY ? 1 : -1;
    const startY = flip === 1 ? y : y + h;
    const sx = v => x + w * (tx(v) - x0) / dx;
    const sy = v => startY + flip * h * (ty(v) - y0) / dy;
    const vx = px => opts.logX ? Math.exp(x0 + dx * (px - x) / w) : x0 + dx * (px - x) / w;
    const vy = py => {
      const value = y0 + flip * dy * (py - startY) / h;
      return opts.logY ? Math.exp(value) : value;
    };
    rect(ctx, x, y, w, h, c.plot);
    const grid = () => {
      const gridColor = opts.field ? 'rgba(209,230,250,0.18)' : c.grid;
      xt.forEach(v => {
        const px = Math.floor(sx(v)) + 0.5;
        path(ctx, [[px, y], [px, y + h]], gridColor);
      });
      yt.forEach(v => {
        const py = Math.floor(sy(v)) + 0.5;
        path(ctx, [[x, py], [x + w, py]], gridColor);
      });
      rect(ctx, x, y, w, h, null, opts.field ? '#809bb3' : c.border);
    };
    if (!opts.field) grid();
    xt.forEach(v => label(ctx, (opts.fmtX || String)(v), sx(v), y + h + 12, 10, c.muted, 'center'));
    yt.forEach(v => label(ctx, (opts.fmtY || String)(v), x - 8, sy(v), 10, c.muted, 'right'));
    if (xLabel) label(ctx, xLabel, x + w / 2, y + h + 29, 11, c.muted, 'center', 600);
    if (yLabel) {
      ctx.save();
      ctx.translate(x - (opts.yOffset || 38), y + h / 2);
      ctx.rotate(-Math.PI / 2);
      label(ctx, yLabel, 0, 0, 11, c.muted, 'center', 600);
      ctx.restore();
    }
    return { x, y, w, h, sx, sy, vx, vy, grid };
  }

  function clipped(ctx, a, render) {
    ctx.save();
    ctx.beginPath();
    ctx.rect(a.x, a.y, a.w, a.h);
    ctx.clip();
    render();
    ctx.restore();
  }

  function line(ctx, a, xy, color, width, dash) {
    path(ctx, xy.map(([x, y]) => [a.sx(x), a.sy(y)]), color, width, dash);
  }

  function band(ctx, a, low, high, color) {
    const polygon = low.concat(high.slice().reverse()).map(([x, y]) => [a.sx(x), a.sy(y)]);
    path(ctx, polygon, null, 0, [], color);
  }

  function probe(ctx, a, point, hit) {
    if (!(point.mx >= 0) || point.mx < a.x || point.mx > a.x + a.w ||
        point.my < a.y || point.my > a.y + a.h) return '';
    const {mx, my} = point;
    clipped(ctx, a, () => {
      const guides = [[[a.x, my], [a.x + a.w, my]], [[mx, a.y], [mx, a.y + a.h]]];
      guides.forEach(segment => {
        path(ctx, segment, 'rgba(7,18,30,.65)', 3);
        path(ctx, segment, '#ecf6ff', 1, [4, 4]);
      });
      dot(ctx, mx, my, c.plot, 3, c.ink);
    });
    return hit(a.vx(mx), a.vy(my), mx, my);
  }

  function nearest(items, distance) {
    let best = items[0], bestDistance = Infinity;
    for (const item of items) {
      const d = distance(item);
      if (d < bestDistance) {
        best = item;
        bestDistance = d;
      }
    }
    return best;
  }

  // The standalone book passes five arguments. Let its active canvas supply
  // pointer coordinates while other callers can manage the sixth argument.
  const pointers = new WeakMap();
  function interaction(ctx, w, h, p, t, inter, key) {
    const canvas = ctx.canvas;
    if (inter.mx === undefined && typeof CHAPTERS !== 'undefined' &&
        typeof curIdx !== 'undefined' && CHAPTERS[curIdx]?.kernel === key &&
        canvas?.addEventListener && typeof requestAnimationFrame === 'function') {
      let state = pointers.get(canvas);
      if (!state) {
        state = { point: { mx: -1, my: -1 }, pending: false, draw: null };
        const refresh = () => {
          if (state.pending) return;
          state.pending = true;
          requestAnimationFrame(() => {
            state.pending = false;
            const chapter = CHAPTERS[curIdx];
            if (chapter.kernel === state.key &&
                !(chapter.animated && typeof playing !== 'undefined' && playing)) {
              state.draw();
            }
          });
        };
        canvas.addEventListener('pointermove', event => {
          const bounds = canvas.getBoundingClientRect();
          state.point = {
            mx: (event.clientX - bounds.left - canvas.clientLeft) * state.w / canvas.clientWidth,
            my: (event.clientY - bounds.top - canvas.clientTop) * state.h / canvas.clientHeight
          };
          refresh();
        });
        canvas.addEventListener('pointerleave', () => {
          state.point = { mx: -1, my: -1 };
          refresh();
        });
        pointers.set(canvas, state);
      }
      Object.assign(state, { w, h, key, draw: () => window.KERNELS[key].draw(ctx, w, h, p, t, state.point) });
      inter = state.point;
    }
    return {
      mx: Number.isFinite(inter.mx) ? inter.mx * 960 / w : -1,
      my: Number.isFinite(inter.my) ? inter.my * 520 / h : 240
    };
  }

  function paletteColor(palette, f) {
    const index = clamp(f, 0, 1) * (palette.length - 1);
    const lo = Math.min(Math.floor(index), palette.length - 2);
    const a = palette[lo], b = palette[lo + 1];
    return a.map((v, i) => Math.round(mix(v, b[i], index - lo)));
  }

  const rgb = channels => `rgb(${channels.join(',')})`;
  const lookup = palette => range(0, 1, 256).map(f => paletteColor(palette, f));
  const strengths = lookup(strengthMap), amplitudes = lookup(diverging), heat = lookup(heatMap);
  const colorAt = (map, f) => map[Math.round(clamp(f, 0, 1) * 255)];

  function colorbar(ctx, x, y, w, palette, ticks, title) {
    const gradient = ctx.createLinearGradient(x, y, x + w, y);
    palette.forEach((color, i) => gradient.addColorStop(i / (palette.length - 1), rgb(color)));
    rect(ctx, x, y, w, 8, gradient, '#819bb1');
    ticks.forEach(([f, v]) => label(ctx, v, x + w * f, y + 18, 9.5, c.muted, 'center'));
    label(ctx, title, x + w / 2, y + 34, 11, c.muted, 'center', 600);
  }

  function raster(ctx, a, nx, ny, sample, cache) {
    let buffer = cache.surface;
    if (!buffer || buffer.width !== nx || buffer.height !== ny) {
      buffer = ctx.canvas?.ownerDocument?.createElement('canvas');
      if (!buffer && typeof OffscreenCanvas !== 'undefined') buffer = new OffscreenCanvas(nx, ny);
      if (buffer) {
        buffer.width = nx;
        buffer.height = ny;
        cache.surface = buffer;
        cache.image = buffer.getContext('2d').createImageData(nx, ny);
      }
    }
    if (!buffer) {
      for (let j = 0; j < ny; j++) {
        for (let i = 0; i < nx; i++) {
          ctx.fillStyle = rgb(sample((i + .5) / nx, (j + .5) / ny));
          ctx.fillRect(a.x + i * a.w / nx, a.y + j * a.h / ny, a.w / nx + .4, a.h / ny + .4);
        }
      }
      return;
    }
    if (cache.dirty) {
      const data = cache.image.data;
      let offset = 0;
      for (let j = 0; j < ny; j++) {
        for (let i = 0; i < nx; i++) {
          const color = sample((i + .5) / nx, (j + .5) / ny);
          data[offset++] = color[0];
          data[offset++] = color[1];
          data[offset++] = color[2];
          data[offset++] = 255;
        }
      }
      buffer.getContext('2d').putImageData(cache.image, 0, 0);
      cache.dirty = false;
    }
    ctx.save();
    ctx.imageSmoothingEnabled = true;
    ctx.drawImage(buffer, a.x, a.y, a.w, a.h);
    ctx.restore();
  }

  function metrics(pairs) {
    const center = mean(pairs.map(row => row[0]));
    const sse = pairs.reduce((total, [actual, predicted]) => total + (predicted - actual) ** 2, 0);
    const sst = pairs.reduce((total, [actual]) => total + (actual - center) ** 2, 0);
    return { r2: 1 - sse / sst, rmse: Math.sqrt(sse / pairs.length) };
  }

  function dotProduct(a, b) {
    return a.reduce((sum, v, i) => sum + v * b[i], 0);
  }

  function linearFit(rows, targets, l1 = 0, l2 = 0) {
    const n = rows.length;
    const centers = rows[0].map((_, i) => mean(rows.map(row => row[i])));
    const columns = centers.map((center, i) => rows.map(row => row[i] - center));
    const norms = columns.map(col => dotProduct(col, col) / n);
    const weights = Array(centers.length).fill(0);
    const centerY = mean(targets);
    const residuals = targets.map(v => v - centerY);
    for (let pass = 0; pass < 150; pass++) {
      let change = 0;
      for (let j = 0; j < weights.length; j++) {
        const cov = dotProduct(columns[j], residuals) / n + norms[j] * weights[j];
        const next = Math.sign(cov) * Math.max(0, Math.abs(cov) - l1) / (norms[j] + l2);
        const delta = next - weights[j];
        weights[j] = next;
        change = Math.max(change, Math.abs(delta));
        for (let i = 0; i < n; i++) residuals[i] -= delta * columns[j][i];
      }
      if (change < 1e-7) break;
    }
    const intercept = centerY - dotProduct(centers, weights);
    return { weights, predict: input => intercept + dotProduct(input, weights) };
  }

  function distanceSquared(a, b) {
    return a.reduce((sum, v, i) => sum + (v - b[i]) ** 2, 0);
  }

  // Solve the epsilon-SVR dual with accelerated proximal steps. A scalar shift
  // enforces sum(beta) = 0 after soft-thresholding and clipping to [-C, C].
  function fitSvr(rows, targets, epsilon) {
    const n = rows.length;
    const kernel = (a, b) => Math.exp(-.19 * distanceSquared(a, b));
    const matrix = rows.map(a => Float64Array.from(rows, b => kernel(a, b)));
    const rate = 1 / Math.max(...matrix.map(row => row.reduce((sum, v) => sum + v, 0)));
    const cost = 18;
    let beta = new Float64Array(n), extrapolated = new Float64Array(n), momentum = 1;
    const step = new Float64Array(n);
    const project = value => clamp(Math.sign(value) * Math.max(0, Math.abs(value) - rate * epsilon), -cost, cost);
    for (let iter = 0; iter < 360; iter++) {
      for (let i = 0; i < n; i++) {
        let prediction = 0;
        for (let j = 0; j < n; j++) prediction += matrix[i][j] * extrapolated[j];
        step[i] = extrapolated[i] + rate * (targets[i] - prediction);
      }
      let lo = Math.min(...step), hi = Math.max(...step);
      for (let i = 0; i < 30; i++) {
        const midpoint = (lo + hi) / 2;
        const sum = step.reduce((total, v) => total + project(v - midpoint), 0);
        if (sum > 0) lo = midpoint;
        else hi = midpoint;
      }
      const offset = (lo + hi) / 2;
      const next = step.map(v => project(v - offset));
      const nextMomentum = (1 + Math.sqrt(1 + 4 * momentum ** 2)) / 2;
      extrapolated = next.map((v, j) => v + (momentum - 1) / nextMomentum * (v - beta[j]));
      beta = next;
      momentum = nextMomentum;
    }
    const support = [];
    const offsets = [];
    beta.forEach((v, i) => {
      if (Math.abs(v) > .005) support.push([rows[i], v]);
      if (Math.abs(v) > .05 && Math.abs(v) < cost - .05) {
        const fitted = matrix[i].reduce((sum, k, j) => sum + k * beta[j], 0);
        offsets.push(targets[i] - fitted - Math.sign(v) * epsilon);
      }
    });
    offsets.sort((a, b) => a - b);
    const bias = offsets[Math.floor(offsets.length / 2)] ?? mean(targets);
    return a => support.reduce((sum, [b, weight]) => sum + weight * kernel(a, b), bias);
  }

  // 3.1 · UCI regression. Data and the experimental split are shared by all fits.
  const modelNames = ['OLS', 'Ridge', 'Lasso', 'ElasticNet', 'KNN', 'RBF-SVR'];
  const modelColors = ['#becddd', c.blue, c.coral, c.violet, c.teal, c.cyan];
  const epsilon = 3;
  const wcValues = range(.25, 1.9, 181);
  let concreteData, regressionFit;

  function prepareConcreteData() {
    const rows = uciCsv.trim().split('\n').map(line => {
      const [cement, water, scm, sp, sand, age, fc] = line.split(',').map(Number);
      const wc = water / cement;
      const group = [cement, water, scm, sp, sand].join(',');
      return { wc, age, fc, group, input: [wc, Math.log(age), scm, sp, sand] };
    });
    const splits = new Map();
    for (const row of rows) {
      if (!splits.has(row.group)) {
        const hash = [...row.group].reduce((a, ch) => (Math.imul(a, 31) + ch.charCodeAt(0)) | 0, 0);
        splits.set(row.group, noise(hash));
      }
    }
    const test = rows.filter(row => splits.get(row.group) < .22);
    const train = rows.filter(row => splits.get(row.group) >= .22)
      .map((row, i) => ({ row, order: noise(i + 720) }))
      .sort((a, b) => a.order - b.order).slice(0, 320).map(entry => entry.row);
    const center = train[0].input.map((_, i) => mean(train.map(row => row.input[i])));
    const spread = center.map((v, i) => Math.sqrt(mean(train.map(row => (row.input[i] - v) ** 2))));
    const scale = input => input.map((v, i) => (v - center[i]) / spread[i]);
    const sample = train.map(row => scale(row.input));
    const targets = train.map(row => row.fc);
    const ols = linearFit(sample, targets);
    return {
      rows, train, test, center, scale, sample, targets, ols,
      svr: fitSvr(sample, targets, epsilon)
    };
  }

  function concreteFits(alpha, k) {
    if (!concreteData) concreteData = prepareConcreteData();
    if (regressionFit?.alpha === alpha && regressionFit.k === k) return regressionFit;
    const { sample, targets, scale, test, center, ols, svr } = concreteData;
    const ridge = linearFit(sample, targets, 0, .11 * alpha);
    const lasso = linearFit(sample, targets, .26 * alpha);
    const elastic = linearFit(sample, targets, .13 * alpha, .055 * alpha);
    const knn = input => mean(sample.map((row, i) => [distanceSquared(row, input), targets[i]])
      .sort((a, b) => a[0] - b[0]).slice(0, k).map(pair => pair[1]));
    const predictors = [ols.predict, ridge.predict, lasso.predict, elastic.predict, knn, svr];
    const scores = predictors.map(f => metrics(test.map(row => [row.fc, f(scale(row.input))])));
    const inputAt = wc => scale([wc, Math.log(28), ...center.slice(2)]);
    const curves = predictors.map(f => wcValues.map(wc => [wc, f(inputAt(wc))]));
    return regressionFit = { alpha, k, predictors, scores, curves, inputAt, ridge, lasso };
  }

  const abrams = wc => 96 / 3.6 ** wc;
  const bolomey = wc => 30 * (1 / wc - .5);
  const ageGain = age => Math.log(1 + age / 1.6) / Math.log(1 + 28 / 1.6);
  const ageColors = [c.amber, c.teal, c.violet];

  window.KERNELS.concrete_reg_knn_svr = {
    draw(ctx, W, H, p, t, inter) {
      inter = inter || {};
      const point = interaction(ctx, W, H, p, t, inter, 'concrete_reg_knn_svr');
      const [alpha = 2, knnK = 5, modelIdx = 0] = p || [];
      const k = clamp(Math.round(knnK), 1, 25);
      const selected = [5, 1, 2, 4, 0, 3][clamp(Math.round(modelIdx), 0, 5)];
      const fit = concreteFits(alpha, k);
      const { rows, train, test, ols } = concreteData;
      const { curves } = fit;
      const prediction = (model, wc) => fit.predictors[model](fit.inputAt(wc));
      const at28 = rows.filter(row => row.age === 28);

      frame(ctx, W, H, '3.1', '混凝土抗压强度预测', 'UCI 混凝土抗压强度数据集 · Yeh（1998）');
      panel(ctx, 16, 73, 569, 399, '水灰比与抗压强度 · 回归模型对比',
        `28 d 龄期 · ${at28.length} 个实测点 · 其余配合比参数取训练集均值`);
      const a = axes(ctx, 75, 151, 484, 200, [.3, .45, .65, .9, 1.3, 1.9], [0, 20, 40, 60, 80],
        '水灰比 (kg/kg，对数刻度)', '抗压强度 f_c (MPa)',
        { logX: true, xDomain: [.25, 1.9], yDomain: [0, 92] });
      legend(ctx, 32, 131, 'UCI 实测值（28 d）', '#b5c8dc', 'dot');
      legend(ctx, 166, 131, 'Abrams 界线', c.amber, 'line', [5, 3]);
      legend(ctx, 286, 131, 'Bolomey 界线', '#c99c65', 'line', [2, 3]);
      legend(ctx, 408, 131, `SVR ε 不敏感带 (±${epsilon} MPa)`, '#3b647d', 'box');
      clipped(ctx, a, () => {
        band(ctx, a, wcValues.map(x => [x, abrams(x)]), wcValues.map(x => [x, bolomey(x)]), '#ffcd791d');
        line(ctx, a, wcValues.map(x => [x, abrams(x)]), c.amber, 1.3, [5, 3]);
        line(ctx, a, wcValues.map(x => [x, bolomey(x)]), '#c99c65', 1.3, [2, 3]);
        const svr = curves[5];
        band(ctx, a, svr.map(([x, y]) => [x, y - epsilon]), svr.map(([x, y]) => [x, y + epsilon]), '#64c9ff39');
        [1, -1].forEach(sign => line(ctx, a, svr.map(([x, y]) => [x, y + sign * epsilon]), '#64c9ff9b', .75));
        at28.forEach(row => dot(ctx, a.sx(row.wc), a.sy(row.fc), '#bccde47b', 1.65));
        curves.forEach((curve, i) => {
          if (i !== selected) line(ctx, a, curve, modelColors[i], 1.15, i < 4 ? [4 + i, 3] : []);
        });
        line(ctx, a, curves[selected], modelColors[selected], 2.6);
      });
      path(ctx, [[30, 393.5], [571, 393.5]], c.border);
      label(ctx, `留出集 RMSE (MPa) · 训练集 ${train.length} 组 · 测试集 ${test.length} 组`, 32, 405, 10.5, c.faint, 'left', 700);
      modelNames.forEach((name, i) => {
        const x = 32 + i % 3 * 180, y = 426 + Math.floor(i / 3) * 24;
        if (i === selected) rect(ctx, x - 5, y - 10, 166, 20, '#213e55');
        legend(ctx, x, y, name, modelColors[i], 'line', i < 4 ? [4 + i, 3] : []);
        label(ctx, fit.scores[i].rmse.toFixed(2), x + 149, y, 11, i === selected ? c.ink : c.muted, 'right', 600);
      });

      panel(ctx, 597, 73, 347, 186, '抗压强度随龄期的变化', 'UCI 实测值与不同水灰比下的强度增长曲线');
      const age = axes(ctx, 654, 130, 266, 73, [1, 3, 7, 28, 90, 365], [0, 40, 80],
        '养护龄期 (d，对数刻度)', 'f_c (MPa)', { logX: true, yDomain: [0, 90] });
      clipped(ctx, age, () => {
        rows.forEach(row => dot(ctx, age.sx(row.age), age.sy(row.fc), '#a6bdd02e', 1.6));
        [.35, .55, .85].forEach((wc, i) => {
          const days = range(0, Math.log(365), 100).map(Math.exp);
          line(ctx, age, days.map(day => [day, abrams(wc) * ageGain(day) ** .58]), ageColors[i], 1.6);
        });
      });
      [.35, .55, .85].forEach((wc, i) => legend(ctx, 610 + i * 101, 247, `水灰比 ${wc}`, ageColors[i]));

      panel(ctx, 597, 271, 347, 201, '正则化与回归系数收缩',
        `各模型采用相同的标准化特征 · α = ${alpha.toFixed(1)}`);
      const features = ['水灰比', '龄期对数', '矿物掺合料', '高效减水剂', '细骨料'];
      const coef = axes(ctx, 668, 325, 251, 75, [-15, -10, -5, 0, 5, 10, 15], [],
        '回归系数 (MPa/标准差)', '', { yDomain: [0, 5] });
      const coefficients = [ols.weights, fit.ridge.weights, fit.lasso.weights];
      const coefColors = [modelColors[0], modelColors[1], modelColors[2]];
      features.forEach((name, i) => {
        const y = coef.y + 8 + 15 * i;
        label(ctx, name, coef.x - 9, y, 10, c.muted, 'right');
        coefficients.forEach((values, j) => {
          const value = values[i], end = coef.sx(clamp(value, -15, 15)), zero = coef.sx(0);
          rect(ctx, Math.min(end, zero), y - 6 + j * 4, Math.max(1, Math.abs(end - zero)), 3, coefColors[j]);
        });
      });
      ['OLS', 'Ridge L2', 'Lasso L1'].forEach((name, i) => legend(ctx, 616 + i * 104, 451, name, coefColors[i]));

      const hover = probe(ctx, a, point, (wc, fc, mx, my) => {
        const sample = nearest(at28, row => (a.sx(row.wc) - mx) ** 2 + (a.sy(row.fc) - my) ** 2);
        const sampleNear = Math.hypot(a.sx(sample.wc) - mx, a.sy(sample.fc) - my) < 12;
        return `水灰比 ${wc.toFixed(3)}  ·  ${modelNames[selected]} 预测值 ${prediction(selected, wc).toFixed(1)} MPa  ·  Abrams ${abrams(wc).toFixed(1)} MPa  ·  Bolomey ${bolomey(wc).toFixed(1)} MPa` +
          (sampleNear ? `  ·  UCI 实测值 ${sample.fc.toFixed(1)} MPa` : '');
      }) || probe(ctx, age, point, (day, fc) => `龄期 ${day.toFixed(1)} d  ·  抗压强度 f_c ${fc.toFixed(1)} MPa`) ||
        probe(ctx, coef, point, (value, _, mx, my) => {
          const i = clamp(Math.floor((my - coef.y) / 15), 0, 4);
          return `${features[i]}增加 1 个标准差时的强度变化 (MPa)  ·  OLS ${signed(coefficients[0][i], 2)}  ·  Ridge ${signed(coefficients[1][i], 2)}  ·  Lasso ${signed(coefficients[2][i], 2)}`;
        });
      footer(ctx, hover, 'Abrams 与 Bolomey 曲线仅作边界示意。同一配合比的样本不会同时出现在训练集和测试集中。');
      const score = fit.scores[selected];
      return [
        { k: '当前回归算法', v: modelNames[selected] },
        { k: '留出集 R²', v: score.r2.toFixed(3) },
        { k: '留出集 RMSE', v: score.rmse.toFixed(2) + ' MPa' },
        { k: '正则或邻域参数', v: selected === 4 ? `K = ${k}` : selected === 5 ? `ε = ${epsilon} MPa` : `α = ${alpha.toFixed(1)}` }
      ];
    }
  };

  // 3.2 · Replacement-ratio response and simulated ensemble outputs.
  const racStrength = (base, pct) => {
    const r = pct / 100;
    return base * (1 - .26 * r + .04 * r * r);
  };
  const racBase = (wc, age) => window.concreteStrength(wc, 380, age, 12, 5);
  const racModels = [
    ['Bagging', 5.4], ['RF', 4.8], ['ExtraTrees', 4.6],
    ['AdaBoost', 6.3], ['GBDT', 4.35], ['XGBoost', 3.8],
    ['LightGBM', 4], ['CatBoost', 3.55], ['HistGB', 4.15]
  ];

  function racBenchmark() {
    const observations = Array.from({ length: 120 }, (_, i) => {
      const base = racBase(mix(.30, .68, noise(i + 220)), mix(3, 90, noise(i + 700)));
      const latent = racStrength(base, 100 * noise(i + 983));
      const actual = latent + (noise(i + 398) - .5) * 10 + (noise(i + 427) - .5) * 8;
      const predicted = racModels.map(([, error], j) => {
        const modelNoise = (noise(i * 41 + j * 529 + 61) - .5) * 2 * error;
        return latent + modelNoise + (j % 3 - 1) * .16 * (latent - 44);
      });
      return { actual, predicted };
    });
    const calibration = observations.slice(0, 60), test = observations.slice(60);
    const fit = linearFit(calibration.map(row => row.predicted), calibration.map(row => row.actual), 0, .16);
    const pairs = test.map(row => [row.actual, fit.predict(row.predicted)]);
    return {
      pairs, stack: metrics(pairs),
      individual: racModels.map((_, i) => metrics(test.map(row => [row.actual, row.predicted[i]])))
    };
  }

  const rac = racBenchmark();

  window.KERNELS.rac_ensemble_boosting = {
    draw(ctx, W, H, p, t, inter) {
      inter = inter || {};
      const point = interaction(ctx, W, H, p, t, inter, 'rac_ensemble_boosting');
      const [pct = 50, wc = .44, age = 28] = p || [];
      const base = racBase(wc, age), fc = racStrength(base, pct);
      const maxStress = Math.ceil(base / 10) * 10 + 10;
      frame(ctx, W, H, '3.2', '再生骨料混凝土强度与集成预测', 'RAC 力学响应 · 仿真基准测试');

      panel(ctx, 16, 73, 281, 399, '再生骨料取代率与抗压强度',
        `水灰比 ${wc.toFixed(2)} · 龄期 ${age.toFixed(0)} d · 基准强度 ${base.toFixed(1)} MPa`);
      const yMin = Math.floor(base * .72 / 5) * 5;
      const yMax = Math.ceil(base * 1.04 / 5) * 5;
      const strengthTicks = range(yMin, yMax, (yMax - yMin) / 5 + 1);
      const a = axes(ctx, 70, 134, 204, 113, [0, 25, 50, 75, 100], strengthTicks,
        '再生骨料取代率 (%)', '抗压强度 f_c (MPa)', { fmtY: unit });
      const pctValues = range(0, 100, 101);
      clipped(ctx, a, () => {
        band(ctx, a, pctValues.map(x => [x, yMin]), pctValues.map(x => [x, racStrength(base, x)]), '#5de2c426');
        line(ctx, a, pctValues.map(x => [x, racStrength(base, x)]), c.teal, 2.3);
        line(ctx, a, [[pct, yMin], [pct, fc]], c.muted, 1, [3, 3]);
        dot(ctx, a.sx(pct), a.sy(fc), c.teal, 4.25, c.plot);
      });

      path(ctx, [[30, 292.5], [283, 292.5]], c.border);
      label(ctx, '单轴受压应力–应变曲线', 30, 308, 12, c.ink, 'left', 600);
      const b = axes(ctx, 70, 324, 204, 71, [0, 1, 2, 3, 4, 5], [0, maxStress / 2, maxStress],
        '压应变 (‰)', '压应力 (MPa)');
      const stressAt = (strain, peak, ep) => {
        const x = strain / ep;
        return x <= 1 ? peak * (2 * x - x * x) : peak / (1.8 * (x - 1) ** 2 + x);
      };
      const strain = range(0, 5, 101), ep = 2 + .5 * pct / 100;
      clipped(ctx, b, () => {
        line(ctx, b, strain.map(x => [x, stressAt(x, base, 2)]), c.amber, 1.45, [4, 3]);
        line(ctx, b, strain.map(x => [x, stressAt(x, fc, ep)]), c.teal, 2.15);
        dot(ctx, b.sx(ep), b.sy(fc), c.teal, 3, c.plot);
      });
      legend(ctx, 31, 449, '天然骨料 (0%)', c.amber, 'line', [4, 3]);
      legend(ctx, 150, 449, `当前取代率 (${pct.toFixed(0)}%)`, c.teal);

      panel(ctx, 309, 73, 338, 399, '装袋法与提升法对比',
        '同一留出集含 60 组配合比 · R² 采用统一刻度');
      const columns = [
        { x: 324, title: '装袋法', start: 0, end: 3, color: c.blue },
        { x: 487, title: '提升法', start: 3, end: 9, color: c.teal }
      ];
      path(ctx, [[478.5, 131], [478.5, 418]], c.border);
      for (const column of columns) {
        const { x, title, start, end, color } = column;
        label(ctx, title, x, 142, 11, color, 'left', 700);
        for (let i = start; i < end; i++) {
          const y = 167 + (i - start) * 42;
          const score = rac.individual[i];
          label(ctx, racModels[i][0], x, y, 11.5, c.ink, 'left', 600);
          label(ctx, score.r2.toFixed(3), x + 144, y, 11, c.muted, 'right');
          rect(ctx, x, y + 10, 144, 5, c.grid);
          rect(ctx, x, y + 10, 144 * clamp(score.r2, 0, 1), 5, color);
        }
        const axisY = 404;
        for (const value of [0, .5, 1]) {
          const px = x + value * 144;
          path(ctx, [[px, axisY], [px, axisY + 5]], c.border);
          label(ctx, String(value), px, axisY + 15, 10, c.muted, 'center');
        }
        path(ctx, [[x, axisY + .5], [x + 144, axisY + .5]], c.border);
      }
      label(ctx, '决定系数 R²（无量纲）', 478, 448, 10.5, c.muted, 'center', 600);

      panel(ctx, 659, 73, 285, 399, 'Stacking 元学习器预测值与实测值',
        'Ridge 融合 · 校准集与留出集各 60 组');
      const d = axes(ctx, 719, 158, 198, 198, [0, 20, 40, 60, 80], [0, 20, 40, 60, 80],
        '实测抗压强度 f_c (MPa)', '预测抗压强度 f_c (MPa)');
      clipped(ctx, d, () => {
        band(ctx, d, [[0, 0], [80, 72]], [[0, 0], [80, 88]], '#5de2c42a');
        line(ctx, d, [[0, 0], [80, 80]], c.muted, 1.2, [5, 4]);
        line(ctx, d, [[0, 0], [80, 72]], '#5de2c479', .9);
        line(ctx, d, [[0, 0], [80, 88]], '#5de2c479', .9);
        rac.pairs.forEach(([actual, prediction]) => {
          const inBand = Math.abs(prediction - actual) <= actual * .1;
          dot(ctx, d.sx(actual), d.sy(prediction), inBand ? c.teal : c.coral, 3, c.plot);
        });
      });
      legend(ctx, 676, 133, '±10% 误差带', '#2d655f', 'box');
      legend(ctx, 796, 133, '等值线 y = x', c.muted, 'line', [5, 4]);
      path(ctx, [[675, 402.5], [928, 402.5]], c.border);
      label(ctx, `R²  ${rac.stack.r2.toFixed(3)}`, 677, 421, 13, c.teal, 'left', 700);
      label(ctx, `RMSE  ${rac.stack.rmse.toFixed(2)} MPa`, 929, 421, 13, c.ink, 'right', 600);
      legend(ctx, 677, 449, '误差带内', c.teal, 'dot');
      legend(ctx, 806, 449, '误差带外', c.coral, 'dot');

      const hover = probe(ctx, a, point, r => `取代率 ${r.toFixed(1)}%  ·  抗压强度 f_c ${racStrength(base, r).toFixed(2)} MPa  ·  相对基准变化 ${signed((racStrength(base, r) / base - 1) * 100)}%`) ||
        probe(ctx, b, point, strain => `压应变 ${strain.toFixed(2)}‰  ·  天然骨料混凝土应力 ${stressAt(strain, base, 2).toFixed(1)} MPa  ·  当前配合比应力 ${stressAt(strain, fc, ep).toFixed(1)} MPa`) ||
        probe(ctx, d, point, (x, y) => {
          const [actual, predicted] = nearest(rac.pairs, ([a0, p0]) => (a0 - x) ** 2 + (p0 - y) ** 2);
          dot(ctx, d.sx(actual), d.sy(predicted), c.plot, 5, c.ink);
          return `最近样本  ·  实测强度 ${actual.toFixed(2)} MPa  ·  预测强度 ${predicted.toFixed(2)} MPa  ·  相对误差 ${signed(100 * (predicted / actual - 1), 1)}%`;
        }) || (point.mx >= 324 && point.mx <= 631 && point.my >= 155 && point.my < 394
        ? (() => {
          const column = columns[point.mx < 478 ? 0 : 1];
          const i = column.start + Math.floor((point.my - 155) / 42);
          if (i >= column.end) return '';
          path(ctx, [[column.x, 178 + (i - column.start) * 42], [column.x + 144, 178 + (i - column.start) * 42]], c.ink, 1, [3, 3]);
          return `${racModels[i][0]}  ·  R² ${rac.individual[i].r2.toFixed(3)}  ·  RMSE ${rac.individual[i].rmse.toFixed(2)} MPa`;
        })() : '');
      footer(ctx, hover, '珊瑚红点表示相对误差超出 ±10% 的配合比。集成模型评分基于基学习器的仿真预测值。');
      return [
        { k: '天然基准强度', v: base.toFixed(1) + ' MPa' },
        { k: '再生混凝土强度', v: fc.toFixed(1) + ' MPa' },
        { k: '强度变化', v: signed(100 * (fc / base - 1)) + '%' },
        { k: 'Stacking 留出集 R² / RMSE', v: `${rac.stack.r2.toFixed(3)} / ${rac.stack.rmse.toFixed(2)} MPa` }
      ];
    }
  };

  // 3.3 · Transparent SonReb surrogate with exact single-reference Shapley values.
  const sonreb = ([upv, rebound, wc, age]) =>
    37 * (upv / 4.1) ** 2.45 * (rebound / 38) ** 1.25 * (.48 / wc) ** .42 * (age / 28) ** .12;
  const ndtReference = [4.1, 38, .48, 28];
  const ndtFeatures = ['UPV', '回弹值', '水灰比', '龄期'];

  function ndtAttributions(input) {
    const masks = Array.from({ length: 16 }, (_, mask) => {
      return sonreb(ndtReference.map((v, i) => mask & (1 << i) ? input[i] : v));
    });
    return ndtFeatures.map((name, i) => {
      const bit = 1 << i;
      const value = masks.reduce((total, v, mask) => {
        if (mask & bit) return total;
        const size = ndtFeatures.filter((_, j) => mask & (1 << j)).length;
        const weight = size === 0 || size === 3 ? 1 / 4 : 1 / 12;
        return total + weight * (masks[mask | bit] - v);
      }, 0);
      return { name, value };
    }).sort((a, b) => Math.abs(b.value) - Math.abs(a.value));
  }

  // One-dimensional TPE sampler on log model width, with a seeded warm-up.
  // RMSE and latency are deterministic examples of two competing objectives.
  function tpeTrials() {
    const trials = [];
    for (let i = 0; i < 60; i++) {
      let x = noise(i + 1608);
      if (i >= 9 && i % 7 !== 0) {
        const ranked = trials.slice().sort((a, b) => a.rmse - b.rmse);
        const cutoff = Math.ceil(ranked.length * .24);
        const good = ranked.slice(0, cutoff), rest = ranked.slice(cutoff);
        const kde = (items, v, bw) => .09 + mean(items.map(row => gaussian((v - row.x) / bw))) / bw;
        let best = -Infinity;
        for (let j = 0; j < 25; j++) {
          const center = good[Math.floor(noise(2800 + i * 51 + j) * good.length)].x;
          const candidate = clamp(center + .42 * (noise(3700 + i * 51 + j) - .5), 0, 1);
          const density = kde(good, candidate, .085) / kde(rest, candidate, .14);
          if (density > best) {
            x = candidate;
            best = density;
          }
        }
      }
      const width = 8 * Math.round(2 ** (1 + 4 * x));
      const rmse = 3.1 + 6 * (x - .67) ** 2 + .34 * noise(i + 4920) + .16 * Math.abs(Math.sin(22 * x));
      const latency = .42 + .015 * width + .16 * noise(i + 5120);
      trials.push({ i: i + 1, x, width, rmse, latency });
    }
    return trials;
  }

  const trials = tpeTrials();
  const ndtRaster = {};

  window.KERNELS.ndt_mlp_shap_optuna = {
    draw(ctx, W, H, p, t, inter) {
      inter = inter || {};
      const point = interaction(ctx, W, H, p, t, inter, 'ndt_mlp_shap_optuna');
      const [wc = .42, age = 28, upv = 4.45, trialCount = 35] = p || [];
      const rebound = clamp(38 + 9 * (upv - 4.1) - 18 * (wc - .48) + 2.6 * Math.log(age / 28), 21, 59);
      const pred = sonreb([upv, rebound, wc, age]);
      const attrs = ndtAttributions([upv, rebound, wc, age]);
      const budget = trials.slice(0, clamp(Math.round(trialCount), 1, 60));
      const best = nearest(budget, trial => trial.rmse);
      const pareto = budget.filter(a => !budget.some(b => b.latency <= a.latency &&
        b.rmse <= a.rmse && (b.latency < a.latency || b.rmse < a.rmse))).sort((a, b) => a.latency - b.latency);

      frame(ctx, W, H, '3.3', '混凝土强度无损推定（NDT）', 'SonReb 代理模型 · TPE 仿真搜索');
      panel(ctx, 16, 73, 318, 399, '超声波速与回弹值 · 等强度线',
        `SonReb · 水灰比 ${wc.toFixed(2)} · 龄期 ${age.toFixed(0)} d`);
      const a = axes(ctx, 77, 141, 227, 213, [3.2, 3.6, 4, 4.4, 4.9], [20, 30, 40, 50, 60],
        '超声脉冲波速 UPV (km/s)', '回弹值（无量纲）',
        { field: true, fmtX: v => v.toFixed(1) });
      const mapValue = (v, r) => sonreb([v, r, wc, age]);
      const mapMax = Math.max(100, Math.ceil(mapValue(4.9, 60) / 25) * 25);
      const rasterKey = `${wc},${age}`;
      ndtRaster.dirty = ndtRaster.dirty || ndtRaster.key !== rasterKey;
      ndtRaster.key = rasterKey;
      raster(ctx, a, 230, 215, (u, v) => colorAt(strengths, mapValue(mix(3.2, 4.9, u), mix(60, 20, v)) / mapMax), ndtRaster);
      a.grid();
      const contourLabels = [];
      for (let level = 10; level <= 140; level += 10) {
        const contour = range(3.2, 4.9, 145).map(v => {
          const r = 38 * (level / mapValue(v, 38)) ** .8;
          return [v, r];
        });
        clipped(ctx, a, () => {
          line(ctx, a, contour, '#eaf6ffaf', .9);
          const visible = contour.map(([v, r]) => [a.sx(v), a.sy(r)]).filter(([x, y]) =>
            x > a.x + 15 && x < a.x + a.w - 15 && y > a.y + 10 && y < a.y + a.h - 10 &&
            contourLabels.every(other => Math.abs(x - other.x) > 29 || Math.abs(y - other.y) > 17) &&
            (Math.abs(x - a.sx(upv)) > 16 || Math.abs(y - a.sy(rebound)) > 14));
          if (visible.length) {
            const [x, y] = visible[Math.floor(visible.length * .45)];
            contourLabels.push({ x, y, level });
          }
        });
      }
      clipped(ctx, a, () => {
        dot(ctx, a.sx(upv), a.sy(rebound), c.plot, 5.75, c.ink);
        dot(ctx, a.sx(upv), a.sy(rebound), c.teal, 2.4);
      });
      const ticks = range(0, mapMax, mapMax / 25 + 1).map(v => [v / mapMax, unit(v)]);
      colorbar(ctx, 77, 411, 227, strengthMap, ticks, '抗压强度 f_c (MPa)');

      panel(ctx, 346, 73, 290, 399, 'SHAP 特征贡献瀑布图',
        '相对于固定参考配合比的各项特征贡献');
      legend(ctx, 362, 133, '提高预测强度', c.teal, 'box');
      legend(ctx, 491, 133, '降低预测强度', c.coral, 'box');
      const shapMax = pred > 110 ? 150 : 120;
      const waterfall = axes(ctx, 427, 157, 184, 210, range(0, shapMax, 6), [],
        '累计预测强度 (MPa)', '', { yDomain: [0, 6], fmtX: unit });
      const baseline = sonreb(ndtReference);
      const bars = [{ name: '基准值', value: baseline, from: 0, to: baseline, color: c.blue }];
      let total = baseline;
      attrs.forEach(row => {
        bars.push({ ...row, from: total, to: total + row.value, color: row.value >= 0 ? c.teal : c.coral });
        total += row.value;
      });
      bars.push({ name: '预测值', value: pred, from: 0, to: pred, color: c.ink });
      bars.forEach((row, i) => {
        const y = waterfall.y + 17.5 + i * 35;
        label(ctx, row.name, 361, y - 6, 10.5, c.ink, 'left', 600);
        label(ctx, i > 0 && i < 5 ? signed(row.value) : row.value.toFixed(1), 361, y + 8, 10,
          row.color);
        const x1 = waterfall.sx(row.from), x2 = waterfall.sx(row.to);
        rect(ctx, Math.min(x1, x2), y - 6, Math.max(1, Math.abs(x2 - x1)), 12, row.color);
        if (i < bars.length - 1) path(ctx, [[x2, y + 6], [x2, y + 29]], c.faint, .9, [3, 3]);
      });
      path(ctx, [[361, 416.5], [621, 416.5]], c.border);
      label(ctx, `${baseline.toFixed(1)}  →  ${pred.toFixed(1)} MPa`, 361, 439, 16, c.ink, 'left', 700);

      panel(ctx, 648, 73, 296, 399, 'Optuna TPE 搜索与帕累托前沿',
        `${budget.length} 次试验 · 最低交叉验证 RMSE ${best.rmse.toFixed(2)} MPa`);
      legend(ctx, 663, 132, '单次试验', c.violet, 'dot');
      legend(ctx, 794, 132, '历次最优值', c.teal);
      const history = axes(ctx, 708, 150, 211, 87, [1, 15, 30, 45, 60], [3, 4, 5, 6],
        '试验序号', 'CV RMSE (MPa)', { yDomain: [3, 6.2] });
      let runningMin = Infinity;
      const steps = [];
      budget.forEach(row => {
        if (steps.length) steps.push([row.i, runningMin]);
        runningMin = Math.min(runningMin, row.rmse);
        steps.push([row.i, runningMin]);
      });
      clipped(ctx, history, () => {
        line(ctx, history, steps, c.teal, 1.8);
        budget.forEach(trial => dot(ctx, history.sx(trial.i), history.sy(trial.rmse), c.violet, 2.3, c.plot));
        dot(ctx, history.sx(best.i), history.sy(best.rmse), c.teal, 3.8, c.plot);
      });

      path(ctx, [[662, 282.5], [929, 282.5]], c.border);
      label(ctx, '预测精度与推理延迟的权衡', 662, 298, 11.5, c.ink, 'left', 600);
      const front = axes(ctx, 708, 317, 211, 82, [0, 1, 2, 3, 4, 5], [3, 4, 5, 6],
        '推理延迟 (ms)', 'CV RMSE (MPa)', { yDomain: [3, 6.2] });
      clipped(ctx, front, () => {
        budget.forEach(trial => dot(ctx, front.sx(trial.latency), front.sy(trial.rmse), '#97acc296', 2.3, c.plot));
        line(ctx, front, pareto.map(row => [row.latency, row.rmse]), c.amber, 1.75);
        pareto.forEach(row => dot(ctx, front.sx(row.latency), front.sy(row.rmse), c.amber, 3.4, c.plot));
      });
      legend(ctx, 663, 451, `帕累托前沿 · ${pareto.length} 个非支配解`, c.amber);

      function trialReadout(axis, x, y, horizontal) {
        const row = nearest(budget, trial => (axis.sx(horizontal(trial)) - axis.sx(x)) ** 2 +
          (axis.sy(trial.rmse) - axis.sy(y)) ** 2);
        dot(ctx, axis.sx(horizontal(row)), axis.sy(row.rmse), c.plot, 4.5, c.ink);
        return `第 ${row.i} 次试验  ·  MLP 隐藏层宽度 ${row.width}  ·  交叉验证 RMSE ${row.rmse.toFixed(2)} MPa  ·  推理延迟 ${row.latency.toFixed(2)} ms`;
      }
      const hover = probe(ctx, a, point, (v, r) => `UPV ${v.toFixed(2)} km/s  ·  回弹值 ${r.toFixed(1)}  ·  SonReb 推定强度 f_c ${mapValue(v, r).toFixed(2)} MPa`) ||
        probe(ctx, waterfall, point, (x, y) => {
          const row = bars[clamp(Math.floor(6 - y), 0, 5)];
          return `${row.name}  ·  ${signed(row.value, 2)} MPa  ·  累计预测强度 ${row.to.toFixed(2)} MPa`;
        }) || probe(ctx, history, point, (x, y) => trialReadout(history, x, y, row => row.i)) ||
        probe(ctx, front, point, (x, y) => trialReadout(front, x, y, row => row.latency));
      // Keep contour values legible where the probe crosses a label.
      contourLabels.forEach(({ x, y, level }) => {
        rect(ctx, x - 11, y - 7, 22, 14, '#101f32df');
        label(ctx, String(level), x, y, 9, c.ink, 'center', 600);
      });
      footer(ctx, hover, `标记点的回弹估计值为 ${rebound.toFixed(1)}。基准值与各项 SHAP 值之和等于 SonReb 预测强度。`);
      return [
        { k: 'SonReb 预测强度', v: pred.toFixed(1) + ' MPa' },
        { k: '主导 SHAP 项', v: `${attrs[0].name} (${signed(attrs[0].value)} MPa)` },
        { k: 'TPE 最优 CV RMSE', v: best.rmse.toFixed(2) + ' MPa' },
        { k: '帕累托非支配解', v: `${pareto.length} / ${budget.length}` }
      ];
    }
  };

  // 3.4 · GPR, microstructure imaging and hydration thermometry.
  const radarRaster = {}, microRaster = {};
  const targetNames = { R1: '钢筋 1', R2: '钢筋 2', V: '空洞' };
  const phaseNames = { Pore: '孔隙', Aggregate: '骨料', ITZ: '界面过渡区 ITZ', Mortar: '砂浆基体' };
  const radarVelocity = 1 / 12; // m/ns
  const radarTime = (x, center, apex) => Math.hypot(apex, 2 * (x - center) / radarVelocity);
  const radarEcho = (x, tau, tRebar, severity) => {
    const direct = .58 * pulse(Math.PI * 1.15 * (tau - .85));
    const bar1 = -.95 * pulse(Math.PI * 1.28 * (tau - radarTime(x, .30, tRebar)));
    const bar2 = -.77 * pulse(Math.PI * 1.28 * (tau - radarTime(x, .94, tRebar + .38)));
    const cavity = .92 * severity * pulse(Math.PI * .9 * (tau - radarTime(x, .62, tRebar + 2.8)));
    const clutter = .027 * Math.sin(96 * x + 4 * tau) * Math.cos(39 * x - 5 * tau);
    return direct + bar1 + bar2 + cavity + clutter;
  };

  function radarDetections(tRebar, severity) {
    const candidates = [
      { x: .30, tau: tRebar, frequency: 1.28, polarity: -1, color: c.cyan, label: 'R1' },
      { x: .94, tau: tRebar + .38, frequency: 1.28, polarity: -1, color: c.cyan, label: 'R2' },
      { x: .62, tau: tRebar + 2.8, frequency: .9, polarity: 1, color: c.amber, label: 'V' }
    ];
    // Convolution and local max pooling around each candidate echo.
    const taps = range(-.52, .52, 25);
    return candidates.map(box => {
      const filter = taps.map(dt => pulse(Math.PI * box.frequency * dt));
      const energy = dotProduct(filter, filter);
      const responses = range(box.tau - .24, box.tau + .24, 17).map(tau => {
        const samples = taps.map(dt => radarEcho(box.x, tau + dt, tRebar, severity));
        return { tau, score: box.polarity * dotProduct(samples, filter) / energy };
      });
      return { ...box, ...nearest(responses, row => -row.score) };
    }).filter(box => box.score > .24);
  }

  const grains = [
    [.12, .12, .15, .104, .65], [.45, .075, .12, .093, -.30], [.78, .135, .17, .115, .55],
    [.25, .36, .13, .125, -.75], [.57, .36, .159, .105, .52], [.93, .42, .13, .106, -.9],
    [.067, .60, .142, .115, 1.10], [.36, .65, .148, .123, .58], [.70, .63, .12, .097, -.94],
    [.88, .82, .148, .080, .78], [.15, .92, .156, .108, -.12], [.56, .91, .152, .099, -.4]
  ].map(([x, y, rx, ry, angle], i) => ({ x, y, rx, ry, cos: Math.cos(angle), sin: Math.sin(angle), seed: i }));

  function microstructure(x, y, severity) {
    let edge = 10, grain = -1;
    for (const g of grains) {
      const dx = x - g.x, dy = y - g.y;
      if (Math.abs(dx) > .25 || Math.abs(dy) > .25) continue;
      const u = (dx * g.cos - dy * g.sin) / g.rx;
      const v = (dx * g.sin + dy * g.cos) / g.ry;
      const angle = Math.atan2(v, u);
      const d = Math.hypot(u, v) - 1 - .13 * Math.sin(4 * angle + g.seed) - .095 * Math.cos(7 * angle + g.seed);
      if (d < edge) {
        edge = d;
        grain = g.seed;
      }
    }
    const pore = Math.hypot((x - .60) / (.027 + .045 * severity), (y - .525) / (.018 + .021 * severity));
    const texture = (noise(Math.floor(255 * x) + 263 * Math.floor(255 * y)) - .5) * 29 +
      5 * Math.sin(104 * x + 23 * y) * Math.cos(67 * y - 14 * x);
    const activated = clamp(.79 * gaussian((x - .58) / .165) * gaussian((y - .46) / .14) *
      (.35 + .65 * gaussian(edge / .24)) + severity * .66 * gaussian((pore - 1.05) / 1.25) +
      .41 * gaussian((x - .31) / .15) * gaussian((y - .77) / .18) * gaussian(edge / .19), 0, 1);
    const phase = pore < 1 ? 'Pore' : edge < 0 ? 'Aggregate' : edge < .15 ? 'ITZ' : 'Mortar';
    const intensity = (phase === 'Pore' ? 32 : phase === 'Aggregate' ? 157 + (grain % 4) * 10 : phase === 'ITZ' ? 77 : 111) + texture;
    const opacity = .87 * clamp((activated - .13) / .87, 0, 1) ** .62;
    const color = colorAt(heat, activated).map((v, i) => Math.round(clamp(mix(intensity + 2 * i, v, opacity), 0, 255)));
    return { phase, activated, color };
  }

  function hydration(hr, ambient) {
    const rise = (57 + .45 * (ambient - 22)) * (1 - Math.exp(-hr / 16)) * Math.exp(-hr / 98);
    const reference = ambient + rise;
    const surface = ambient + .40 * (57 + .45 * (ambient - 22)) *
      (1 - Math.exp(-hr / 11)) * Math.exp(-hr / 67);
    const lstm = reference + .62 * Math.sin(hr * .15) * (1 - Math.exp(-hr / 13));
    const rnn = reference + .9 * Math.sin(hr * .17) - .105 * Math.max(0, hr - 45);
    return { reference, surface, lstm, rnn, delta: lstm - surface };
  }

  window.KERNELS.gpr_radar_cnn_lstm = {
    draw(ctx, W, H, p, t, inter) {
      inter = inter || {};
      const point = interaction(ctx, W, H, p, t, inter, 'gpr_radar_cnn_lstm');
      const [depth = 16, severity = .65, ambient = 22] = p || [];
      const tRebar = 2 * (depth / 100) / radarVelocity;
      const detections = radarDetections(tRebar, severity);
      const voidDetected = detections.some(box => box.label === 'V');
      const radarKey = `${depth},${severity}`;
      const limit = 20;
      const temperatures = range(0, 120, 241).map(hr => ({ hr, ...hydration(hr, ambient) }));
      const peak = nearest(temperatures, row => -row.lstm);
      const deltaPeak = nearest(temperatures, row => -row.delta);
      const alert = deltaPeak.delta > limit;

      frame(ctx, W, H, '3.4', '混凝土多尺度深度学习感知与预测', '仿真信号与模型输出');
      panel(ctx, 16, 73, 302, 399, '探地雷达 B-scan · 1D-CNN',
        `钢筋保护层厚度 ${depth.toFixed(0)} cm · 顶点双程走时 ${tRebar.toFixed(2)} ns`);
      legend(ctx, 31, 133, '钢筋检出框', c.cyan);
      legend(ctx, 151, 133, voidDetected ? '空洞检出框' : '空洞响应低于阈值', c.amber);
      const a = axes(ctx, 71, 151, 220, 203, [0, .3, .6, .9, 1.2], [0, 4, 8, 12, 16],
        '测线距离 (m)', '双程走时 (ns)',
        { field: true, reverseY: true, fmtX: v => v.toFixed(1) });
      radarRaster.dirty = radarRaster.dirty || radarRaster.key !== radarKey;
      radarRaster.key = radarKey;
      raster(ctx, a, 280, 245, (x, y) => colorAt(amplitudes, (radarEcho(1.2 * x, 16 * y, tRebar, severity) + 1) / 2), radarRaster);
      a.grid();
      colorbar(ctx, 71, 411, 220, diverging, [[0, '−1'], [.5, '0'], [1, '+1']], '归一化回波幅值');

      panel(ctx, 330, 73, 302, 399, '微观结构切片 · 2D-CNN',
        '模拟 CT 切片与 Grad-CAM 热力图叠加示例');
      legend(ctx, 345, 133, phaseNames.Aggregate, '#adb1b5', 'box');
      legend(ctx, 415, 133, phaseNames.ITZ, '#50565b', 'box');
      legend(ctx, 541, 133, phaseNames.Mortar, '#767c82', 'box');
      const image = axes(ctx, 385, 151, 220, 203, [0, 5, 10, 15, 20], [0, 4, 8, 12, 16],
        '切片坐标 x (mm)', '切片坐标 z (mm)', { field: true, reverseY: true });
      microRaster.dirty = microRaster.dirty || microRaster.key !== severity;
      microRaster.key = severity;
      raster(ctx, image, 264, 244, (x, y) => microstructure(x, y, severity).color, microRaster);
      image.grid();
      colorbar(ctx, 385, 411, 220, heatMap, [[0, '0'], [.5, '0.5'], [1, '1.0']], '归一化 Grad-CAM 激活强度');

      panel(ctx, 644, 73, 300, 399, '大体积水化热 · RNN / LSTM',
        `环境温度 ${ambient.toFixed(0)} °C · 芯部与表面温度时程`);
      legend(ctx, 659, 132, 'LSTM', c.teal);
      legend(ctx, 738, 132, 'RNN', c.coral, 'line', [4, 3]);
      legend(ctx, 808, 132, '参考芯部温度', c.ink, 'line', [2, 3]);
      const temp = axes(ctx, 699, 151, 218, 203, [0, 30, 60, 90, 120], [10, 25, 40, 55, 70, 85],
        '浇筑后龄期 (h)', '温度 (°C)');
      const tempCurve = key => temperatures.map(row => [row.hr, row[key]]);
      clipped(ctx, temp, () => {
        const threshold = temperatures.map(row => [row.hr, row.surface + limit]);
        band(ctx, temp, threshold, temperatures.map(row => [row.hr, Math.max(row.lstm, row.surface + limit)]), '#ff8d8959');
        line(ctx, temp, threshold, c.amber, 1.45, [5, 3]);
        line(ctx, temp, tempCurve('surface'), c.blue, 1.5, [3, 3]);
        line(ctx, temp, tempCurve('reference'), c.ink, 1.15, [2, 3]);
        line(ctx, temp, tempCurve('rnn'), c.coral, 1.65, [4, 3]);
        line(ctx, temp, tempCurve('lstm'), c.teal, 2.3);
        dot(ctx, temp.sx(peak.hr), temp.sy(peak.lstm), c.teal, 3.5, c.plot);
      });
      legend(ctx, 659, 405, '表面温度', c.blue, 'line', [3, 3]);
      legend(ctx, 753, 405, '表面温度 + 20 °C', c.amber, 'line', [5, 3]);
      const statusColor = alert ? c.coral : c.teal;
      rect(ctx, 659, 424, 270, 33, alert ? '#432d3c' : '#1b3d45');
      label(ctx, alert ? '温差开裂预警' : '芯表温差未超出示例阈值', 669, 435, 10.5, statusColor, 'left', 700);
      label(ctx, `最大芯表温差 ΔT ${deltaPeak.delta.toFixed(1)} °C · 阈值 ${limit} °C`, 669, 449, 10, c.muted);

      const hover = probe(ctx, a, point, (x, tau, mx, my) => {
        const box = detections.find(hit => Math.abs(a.sx(hit.x) - mx) <= 15 && Math.abs(a.sy(hit.tau) - my) <= 14);
        const echo = signed(radarEcho(x, tau, tRebar, severity), 3);
        return `测线距离 ${x.toFixed(2)} m  ·  双程走时 ${tau.toFixed(2)} ns  ·  归一化回波幅值 ${echo}` +
          (box ? `  ·  ${targetNames[box.label]} 卷积响应得分 ${box.score.toFixed(2)}` : '');
      }) ||
        probe(ctx, image, point, (x, z) => {
          const voxel = microstructure(x / 20, z / 16, severity);
          return `x ${x.toFixed(1)} mm  ·  z ${z.toFixed(1)} mm  ·  ${phaseNames[voxel.phase]}  ·  Grad-CAM 激活强度 ${voxel.activated.toFixed(3)}`;
        }) || probe(ctx, temp, point, hr => {
          const row = hydration(hr, ambient);
          return `浇筑后龄期 ${hr.toFixed(1)} h  ·  LSTM ${row.lstm.toFixed(1)} °C  ·  RNN ${row.rnn.toFixed(1)} °C  ·  表面温度 ${row.surface.toFixed(1)} °C  ·  芯表温差 ΔT ${row.delta.toFixed(1)} °C`;
        });
      detections.forEach(box => {
        const x = a.sx(box.x), y = a.sy(box.tau);
        const tagY = y - 26 >= a.y ? y - 18 : y + 23;
        rect(ctx, x - 15, y - 10, 30, 25, null, box.color);
        rect(ctx, x - 18, tagY - 8, 36, 16, c.plot);
        label(ctx, targetNames[box.label], x, tagY, 10, box.color, 'center', 700);
      });
      footer(ctx, hover, 'GPR 检出框由局部卷积响应确定。ITZ 为骨料与砂浆间的界面过渡区。温差阈值仅作示意。');
      const rmse = Math.sqrt(mean(temperatures.map(row => (row.lstm - row.reference) ** 2)));
      return [
        { k: '钢筋回波走时', v: tRebar.toFixed(2) + ' ns' },
        { k: '模拟空洞检出', v: voidDetected ? '检出' : '低于阈值' },
        { k: 'LSTM 峰值温度', v: `${peak.lstm.toFixed(1)} °C @ ${peak.hr.toFixed(0)} h` },
        { k: 'LSTM RMSE / 峰值温差', v: `${rmse.toFixed(2)} °C / ${deltaPeak.delta.toFixed(1)} °C` }
      ];
    }
  };

  // 3.5 · Analytic P/S packets with a compact defect scattering approximation.
  const wave = {
    w: 1.2, h: .86, cp: .0042, cs: .00245,
    sx: .11, sz: .40, rx: 1.02, rz: .54, dz: .43, end: 410
  };
  const waveRaster = {};
  const shortPulse = u => Math.abs(u) > 3.75 ? 0 : pulse(u);

  function waveGeometry(x, z, defectX) {
    const dx = x - wave.sx, dz = z - wave.sz;
    const direct = Math.hypot(dx, dz);
    const scattered = Math.hypot(x - defectX, z - wave.dz);
    return {
      direct, scattered,
      p: .68 * (.55 + .45 * Math.abs(dx) / Math.max(direct, .001)) / Math.sqrt(1 + 3 * direct),
      s: .57 * (.64 + .36 * Math.abs(dz) / Math.max(direct, .001)) / Math.sqrt(1 + 2 * direct),
      sp: .78 * (.55 + .45 * (1 - (x - defectX) / Math.max(scattered, .001)) / 2) / Math.sqrt(1 + 6 * scattered),
      ss: .51 / Math.sqrt(1 + 5 * scattered)
    };
  }

  function waveValue(g, tau, arrival, severity) {
    const p = g.p * shortPulse((g.direct - wave.cp * tau) / .027);
    const s = -g.s * shortPulse((g.direct - wave.cs * tau) / .022);
    const scatterAge = tau - arrival;
    if (scatterAge <= 0) return p + s;
    const reflected = -g.sp * shortPulse((g.scattered - wave.cp * scatterAge) / .038);
    const converted = g.ss * shortPulse((g.scattered - wave.cs * scatterAge) / .026);
    return p + s + severity * (reflected + converted);
  }

  function waveResidual(epoch, weight, defectDrop) {
    const floor = .0022 / (1 + 23 * weight) * (1 + defectDrop / 150);
    return floor + .11 * Math.exp(-epoch * (.006 + .026 * weight / (weight + .45))) *
      (1 + .135 * Math.sin(.117 * epoch) ** 2);
  }

  window.KERNELS.concrete_wave_pinn = {
    draw(ctx, W, H, p, t, inter) {
      inter = inter || {};
      const point = interaction(ctx, W, H, p, t, inter, 'concrete_wave_pinn');
      const [center = .55, drop = 55, lambda = 1] = p || [];
      const defectX = wave.w * center;
      const dxDef = .033 + .00024 * drop, dzDef = .051 + .00027 * drop;
      const severity = drop / 100;
      const phase = Number.isFinite(t) ? clamp(t, 0, 1) : .42;
      const tau = mix(9, wave.end, phase);
      const arrival = (Math.hypot(defectX - wave.sx, wave.dz - wave.sz) - dxDef) / wave.cp;
      const receiver = waveGeometry(wave.rx, wave.rz, defectX);
      const trace = time => waveValue(receiver, time, arrival, severity);
      const receiveP = receiver.direct / wave.cp, receiveS = receiver.direct / wave.cs;
      const receiveEcho = arrival + receiver.scattered / wave.cp;
      const residual = epoch => waveResidual(epoch, lambda, drop);

      frame(ctx, W, H, '3.5', '混凝土中的弹性波传播', '解析波包 · PINN 训练示例');
      panel(ctx, 16, 73, 568, 399, '瞬态位移场 u(x, z, t)',
        `t = ${tau.toFixed(1)} µs · 纵波 (P) 波速 4.20 km/s · 横波 (S) 波速 2.45 km/s`);
      legend(ctx, 32, 134, 'P 波波前', c.amber, 'line', [5, 4]);
      legend(ctx, 116, 134, 'S 波波前', c.cyan, 'line', [3, 4]);
      legend(ctx, 195, 134, '波源', c.ink, 'dot');
      legend(ctx, 275, 134, '接收点', c.teal, 'dot');
      legend(ctx, 378, 134, '空洞或裂缝', c.coral, 'line', [2, 2]);
      const a = axes(ctx, 79, 151, 351, 351 * wave.h / wave.w, [0, .2, .4, .6, .8, 1, 1.2], [0, .2, .4, .6, .8],
        '横向位置 x (m)', '深度 z (m)',
        { field: true, reverseY: true, yDomain: [0, wave.h], fmtX: v => v.toFixed(1), fmtY: v => v.toFixed(1) });
      // Geometry is independent of time. Reuse it across animation and hover frames.
      const nx = 256, ny = 168;
      if (waveRaster.geometryKey !== defectX) {
        waveRaster.geometryKey = defectX;
        waveRaster.geometry = Array.from({ length: nx * ny }, (_, i) =>
          waveGeometry((i % nx + .5) / nx * wave.w, (Math.floor(i / nx) + .5) / ny * wave.h, defectX));
      }
      const rasterKey = `${tau},${center},${drop}`;
      waveRaster.dirty = waveRaster.dirty || waveRaster.key !== rasterKey;
      waveRaster.key = rasterKey;
      raster(ctx, a, nx, ny, (x, z) => {
        const index = Math.floor(z * ny) * nx + Math.floor(x * nx);
        return colorAt(amplitudes, (waveValue(waveRaster.geometry[index], tau, arrival, severity) + 1) / 2);
      }, waveRaster);
      a.grid();
      clipped(ctx, a, () => {
        const ellipse = (x, z, rx, rz, color, dash, fill) => {
          ctx.beginPath();
          ctx.ellipse(a.sx(x), a.sy(z), rx / wave.w * a.w, rz / wave.h * a.h, 0, 0, 2 * Math.PI);
          if (fill) {
            ctx.fillStyle = fill;
            ctx.fill();
          }
          ctx.strokeStyle = color;
          ctx.lineWidth = 1.3;
          ctx.setLineDash(dash);
          ctx.stroke();
          ctx.setLineDash([]);
        };
        ellipse(wave.sx, wave.sz, wave.cp * tau, wave.cp * tau, '#ffcd79a6', [5, 4]);
        ellipse(wave.sx, wave.sz, wave.cs * tau, wave.cs * tau, '#80d5ffc5', [3, 4]);
        ellipse(defectX, wave.dz, dxDef, dzDef, c.coral, [2, 2], '#081323');
        line(ctx, a, [[defectX - .016, wave.dz - dzDef], [defectX + .003, wave.dz - .026],
          [defectX - .007, wave.dz + .019], [defectX + .02, wave.dz + dzDef]], '#ff8d89bc', 1.15);
        dot(ctx, a.sx(wave.sx), a.sy(wave.sz), c.ink, 4.5, c.plot);
        dot(ctx, a.sx(wave.rx), a.sy(wave.rz), c.teal, 5, c.plot);
      });
      label(ctx, '位移 u (µm)', 468, 165, 11, c.muted, 'left', 600);
      const scaleY = 182, scaleHeight = 153;
      const gradient = ctx.createLinearGradient(468, scaleY + scaleHeight, 468, scaleY);
      diverging.forEach((color, i) => gradient.addColorStop(i / (diverging.length - 1), rgb(color)));
      rect(ctx, 469, scaleY, 13, scaleHeight, gradient, '#819bb1');
      ['+1.0', '+0.5', '0', '−0.5', '−1.0'].forEach((value, i) =>
        label(ctx, value, 490, scaleY + i * scaleHeight / 4, 10, c.muted));
      label(ctx, '空洞或裂缝', 468, 363, 9.5, c.coral, 'left', 700);
      label(ctx, `x/L = ${center.toFixed(2)}`, 468, 380, 10.5, c.muted);
      label(ctx, `弹性模量折减 ${drop.toFixed(0)}%`, 468, 396, 10.5, c.muted);

      panel(ctx, 596, 73, 348, 193, '接收点 A-scan 波形',
        `传感器位置 x = ${wave.rx.toFixed(2)} m，z = ${wave.rz.toFixed(2)} m`);
      const scan = axes(ctx, 671, 132, 247, 86, [0, 100, 200, 300, 400], [-.5, 0, .5],
        '到达时间 (µs)', '位移 u (µm)', { xDomain: [0, wave.end], yDomain: [-.66, .66], yOffset: 57 });
      clipped(ctx, scan, () => {
        // P-scatter and direct P may coincide along a near-collinear ray.
        line(ctx, scan, [[receiveP, -.66], [receiveP, .66]], '#ffcd7990', 1.1, [3, 3]);
        line(ctx, scan, [[receiveS, -.66], [receiveS, .66]], '#64c9ff90', 1.1, [3, 3]);
        line(ctx, scan, range(0, wave.end, 351).map(time => [time, trace(time)]), c.teal, 1.9);
        line(ctx, scan, [[tau, -.66], [tau, .66]], c.ink, 1, [3, 3]);
        dot(ctx, scan.sx(tau), scan.sy(trace(tau)), c.teal, 3.5, c.plot);
      });

      panel(ctx, 596, 278, 348, 194, 'PINN 波动方程残差',
        `|u_tt − c² Δu| 的均方根 · 物理损失权重 λ = ${lambda.toFixed(2)}`);
      const loss = axes(ctx, 671, 350, 247, 67, [0, 200, 400, 600, 800], [.0001, .001, .01, .1],
        '训练轮次', '残差 (µm/µs²)', { yDomain: [.00006, .15], logY: true, yOffset: 57 });
      const epochs = range(0, 800, 161);
      clipped(ctx, loss, () => {
        line(ctx, loss, epochs.map(epoch => [epoch, waveResidual(epoch, 0, drop)]), c.faint, 1.3, [5, 4]);
        line(ctx, loss, epochs.map(epoch => [epoch, residual(epoch)]), c.teal, 2.2);
        dot(ctx, loss.sx(800) - 1.5, loss.sy(residual(800)), c.teal, 3.2, c.plot);
      });
      legend(ctx, 671, 336, 'λ = 0', c.faint, 'line', [5, 4]);
      legend(ctx, 754, 336, '当前 λ', c.teal);

      const hover = probe(ctx, a, point, (x, z) => {
        const inside = ((x - defectX) / dxDef) ** 2 + ((z - wave.dz) / dzDef) ** 2 <= 1;
        const u = waveValue(waveGeometry(x, z, defectX), tau, arrival, severity);
        return `x ${x.toFixed(3)} m  ·  z ${z.toFixed(3)} m  ·  t ${tau.toFixed(1)} µs  ·  ${inside ? '空洞内部' : `位移 u ${signed(u, 3)} µm`}`;
      }) || probe(ctx, scan, point, time => `到达时间 ${time.toFixed(1)} µs  ·  位移 u ${signed(trace(time), 3)} µm  ·  直达 P 波 ${receiveP.toFixed(1)} µs  ·  直达 S 波 ${receiveS.toFixed(1)} µs  ·  散射 P 波 ${receiveEcho.toFixed(1)} µs`) ||
        probe(ctx, loss, point, epoch => `第 ${Math.round(epoch)} 轮  ·  λ ${lambda.toFixed(2)}  ·  波动方程残差 ${residual(epoch).toExponential(2)} µm/µs²`);
      footer(ctx, hover, 'A-scan 记录接收点的位移时程。虚线标出 P 波和 S 波的波前。残差曲线仅作示意。');
      return [
        { k: '缺陷中心位置', v: `x = ${defectX.toFixed(2)} m` },
        { k: '接收器 P / S 到时', v: `${receiveP.toFixed(1)} / ${receiveS.toFixed(1)} µs` },
        { k: 'PINN 最终残差（示意）', v: residual(800).toExponential(2) + ' µm/µs²' },
        { k: '波动残差权重', v: 'λ = ' + lambda.toFixed(2) }
      ];
    }
  };

  // I.-C. Yeh (1998), Concrete Compressive Strength, UCI Machine Learning
  // Repository, https://doi.org/10.24432/C5PK67 (CC BY 4.0,
  // https://creativecommons.org/licenses/by/4.0/).
  // Selected/combined columns: cement, water, slag + fly ash, superplasticizer,
  // fine aggregate (all kg/m³), age (d), measured compressive strength (MPa).
  const uciCsv = `
540,162,0,2.5,676,28,79.99
540,162,0,2.5,676,28,61.89
332.5,228,142.5,0,594,270,40.27
332.5,228,142.5,0,594,365,41.05
198.6,192,132.4,0,825.5,360,44.3
266,228,114,0,670,90,47.03
380,228,95,0,594,365,43.7
380,228,95,0,594,28,36.45
266,228,114,0,670,28,45.85
475,228,0,0,594,28,39.29
198.6,192,132.4,0,825.5,90,38.07
198.6,192,132.4,0,825.5,28,28.02
427.5,228,47.5,0,594,270,43.01
190,228,190,0,670,90,42.33
304,228,76,0,670,28,47.81
380,228,0,0,670,90,52.91
139.6,192,209.4,0,806.9,90,39.36
342,228,38,0,670,365,56.14
380,228,95,0,594,90,40.56
475,228,0,0,594,180,42.62
427.5,228,47.5,0,594,180,41.84
139.6,192,209.4,0,806.9,28,28.24
139.6,192,209.4,0,806.9,3,8.06
139.6,192,209.4,0,806.9,180,44.21
380,228,0,0,670,365,52.52
380,228,0,0,670,270,53.3
380,228,95,0,594,270,41.15
342,228,38,0,670,180,52.12
427.5,228,47.5,0,594,28,37.43
475,228,0,0,594,7,38.6
304,228,76,0,670,365,55.26
266,228,114,0,670,365,52.91
198.6,192,132.4,0,825.5,180,41.72
475,228,0,0,594,270,42.13
190,228,190,0,670,365,53.69
237.5,228,237.5,0,594,270,38.41
237.5,228,237.5,0,594,28,30.08
332.5,228,142.5,0,594,90,37.72
475,228,0,0,594,90,42.23
237.5,228,237.5,0,594,180,36.25
342,228,38,0,670,90,50.46
427.5,228,47.5,0,594,365,43.7
237.5,228,237.5,0,594,365,39
380,228,0,0,670,180,53.1
427.5,228,47.5,0,594,90,41.54
427.5,228,47.5,0,594,7,35.08
349,192,0,0,806.9,3,15.05
380,228,95,0,594,180,40.76
237.5,228,237.5,0,594,7,26.26
380,228,95,0,594,7,32.82
332.5,228,142.5,0,594,180,39.78
190,228,190,0,670,180,46.93
237.5,228,237.5,0,594,90,33.12
304,228,76,0,670,90,49.19
139.6,192,209.4,0,806.9,7,14.59
198.6,192,132.4,0,825.5,7,14.64
475,228,0,0,594,365,41.93
198.6,192,132.4,0,825.5,3,9.13
304,228,76,0,670,180,50.95
332.5,228,142.5,0,594,28,33.02
304,228,76,0,670,270,54.38
266,228,114,0,670,270,51.73
310,192,0,0,850.6,3,9.87
190,228,190,0,670,270,50.66
266,228,114,0,670,180,48.7
342,228,38,0,670,270,55.06
139.6,192,209.4,0,806.9,360,44.7
332.5,228,142.5,0,594,7,30.28
190,228,190,0,670,28,40.86
485,146,0,0,800,28,71.99
374,170.1,189.2,10.1,756.7,3,34.4
313.3,175.5,262.2,8.6,611.8,3,28.8
425,153.5,106.3,16.5,887.1,3,33.4
425,151.4,106.3,18.6,803.7,3,36.3
375,126.6,93.8,23.4,992.6,3,29
475,181.1,118.8,8.9,781.5,3,37.8
469,137.8,117.2,32.2,840.5,3,40.2
425,153.5,106.3,16.5,887.1,3,33.4
388.6,157.9,97.1,12.1,925.7,3,28.1
531.3,141.8,0,28.2,893.7,3,41.3
425,153.5,106.3,16.5,887.1,3,33.4
318.8,155.7,212.5,14.3,880.4,3,25.2
401.8,147.4,94.7,11.4,852.1,3,41.1
362.6,164.9,189,11.6,755.8,3,35.3
323.7,183.8,282.8,10.3,659.9,3,28.3
379.5,153.9,151.2,15.9,605,3,28.6
362.6,164.9,189,11.6,755.8,3,35.3
286.3,144.7,200.9,11.2,803.7,3,24.4
362.6,164.9,189,11.6,755.8,3,35.3
439,186,177,11.1,707.9,3,39.3
389.9,145.9,189,22,755.8,3,40.6
362.6,164.9,189,11.6,755.8,3,35.3
337.9,174.9,189,9.5,755.8,3,24.1
374,170.1,189.2,10.1,756.7,7,46.2
313.3,175.5,262.2,8.6,611.8,7,42.8
425,153.5,106.3,16.5,887.1,7,49.2
425,151.4,106.3,18.6,803.7,7,46.8
375,126.6,93.8,23.4,992.6,7,45.7
475,181.1,118.8,8.9,781.5,7,55.6
469,137.8,117.2,32.2,840.5,7,54.9
425,153.5,106.3,16.5,887.1,7,49.2
388.6,157.9,97.1,12.1,925.7,7,34.9
531.3,141.8,0,28.2,893.7,7,46.9
425,153.5,106.3,16.5,887.1,7,49.2
318.8,155.7,212.5,14.3,880.4,7,33.4
401.8,147.4,94.7,11.4,852.1,7,54.1
362.6,164.9,189,11.6,755.8,7,55.9
323.7,183.8,282.8,10.3,659.9,7,49.8
379.5,153.9,151.2,15.9,605,7,47.1
362.6,164.9,189,11.6,755.8,7,55.9
286.3,144.7,200.9,11.2,803.7,7,38
362.6,164.9,189,11.6,755.8,7,55.9
439,186,177,11.1,707.9,7,56.1
389.9,145.9,189,22,755.8,7,59.09
362.6,164.9,189,11.6,755.8,7,22.9
337.9,174.9,189,9.5,755.8,7,35.1
374,170.1,189.2,10.1,756.7,28,61.09
313.3,175.5,262.2,8.6,611.8,28,59.8
425,153.5,106.3,16.5,887.1,28,60.29
425,151.4,106.3,18.6,803.7,28,61.8
375,126.6,93.8,23.4,992.6,28,56.7
475,181.1,118.8,8.9,781.5,28,68.3
469,137.8,117.2,32.2,840.5,28,66.9
425,153.5,106.3,16.5,887.1,28,60.29
388.6,157.9,97.1,12.1,925.7,28,50.7
531.3,141.8,0,28.2,893.7,28,56.4
425,153.5,106.3,16.5,887.1,28,60.29
318.8,155.7,212.5,14.3,880.4,28,55.5
401.8,147.4,94.7,11.4,852.1,28,68.5
362.6,164.9,189,11.6,755.8,28,71.3
323.7,183.8,282.8,10.3,659.9,28,74.7
379.5,153.9,151.2,15.9,605,28,52.2
362.6,164.9,189,11.6,755.8,28,71.3
286.3,144.7,200.9,11.2,803.7,28,67.7
362.6,164.9,189,11.6,755.8,28,71.3
439,186,177,11.1,707.9,28,66
389.9,145.9,189,22,755.8,28,74.5
362.6,164.9,189,11.6,755.8,28,71.3
337.9,174.9,189,9.5,755.8,28,49.9
374,170.1,189.2,10.1,756.7,56,63.4
313.3,175.5,262.2,8.6,611.8,56,64.9
425,153.5,106.3,16.5,887.1,56,64.3
425,151.4,106.3,18.6,803.7,56,64.9
375,126.6,93.8,23.4,992.6,56,60.2
475,181.1,118.8,8.9,781.5,56,72.3
469,137.8,117.2,32.2,840.5,56,69.3
425,153.5,106.3,16.5,887.1,56,64.3
388.6,157.9,97.1,12.1,925.7,56,55.2
531.3,141.8,0,28.2,893.7,56,58.8
425,153.5,106.3,16.5,887.1,56,64.3
318.8,155.7,212.5,14.3,880.4,56,66.1
401.8,147.4,94.7,11.4,852.1,56,73.7
362.6,164.9,189,11.6,755.8,56,77.3
323.7,183.8,282.8,10.3,659.9,56,80.2
379.5,153.9,151.2,15.9,605,56,54.9
362.6,164.9,189,11.6,755.8,56,77.3
286.3,144.7,200.9,11.2,803.7,56,72.99
362.6,164.9,189,11.6,755.8,56,77.3
439,186,177,11.1,707.9,56,71.7
389.9,145.9,189,22,755.8,56,79.4
362.6,164.9,189,11.6,755.8,56,77.3
337.9,174.9,189,9.5,755.8,56,59.89
374,170.1,189.2,10.1,756.7,91,64.9
313.3,175.5,262.2,8.6,611.8,91,66.6
425,153.5,106.3,16.5,887.1,91,65.2
425,151.4,106.3,18.6,803.7,91,66.7
375,126.6,93.8,23.4,992.6,91,62.5
475,181.1,118.8,8.9,781.5,91,74.19
469,137.8,117.2,32.2,840.5,91,70.7
425,153.5,106.3,16.5,887.1,91,65.2
388.6,157.9,97.1,12.1,925.7,91,57.6
531.3,141.8,0,28.2,893.7,91,59.2
425,153.5,106.3,16.5,887.1,91,65.2
318.8,155.7,212.5,14.3,880.4,91,68.1
401.8,147.4,94.7,11.4,852.1,91,75.5
362.6,164.9,189,11.6,755.8,91,79.3
379.5,153.9,151.2,15.9,605,91,56.5
362.6,164.9,189,11.6,755.8,91,79.3
286.3,144.7,200.9,11.2,803.7,91,76.8
362.6,164.9,189,11.6,755.8,91,79.3
439,186,177,11.1,707.9,91,73.3
389.9,145.9,189,22,755.8,91,82.6
362.6,164.9,189,11.6,755.8,91,79.3
337.9,174.9,189,9.5,755.8,91,67.8
222.4,189.3,96.7,4.5,870.3,3,11.58
222.4,189.3,96.7,4.5,870.3,14,24.45
222.4,189.3,96.7,4.5,870.3,28,24.89
222.4,189.3,96.7,4.5,870.3,56,29.45
222.4,189.3,96.7,4.5,870.3,100,40.71
233.8,197.9,94.6,4.6,852.2,3,10.38
233.8,197.9,94.6,4.6,852.2,14,22.14
233.8,197.9,94.6,4.6,852.2,28,22.84
233.8,197.9,94.6,4.6,852.2,56,27.66
233.8,197.9,94.6,4.6,852.2,100,34.56
194.7,165.6,100.5,7.5,905.9,3,12.45
194.7,165.6,100.5,7.5,905.9,14,24.99
194.7,165.6,100.5,7.5,905.9,28,25.72
194.7,165.6,100.5,7.5,905.9,56,33.96
194.7,165.6,100.5,7.5,905.9,100,37.34
190.7,162.1,125.4,7.8,804,3,15.04
190.7,162.1,125.4,7.8,804,14,21.06
190.7,162.1,125.4,7.8,804,28,26.4
190.7,162.1,125.4,7.8,804,56,35.34
190.7,162.1,125.4,7.8,804,100,40.57
212.1,180.3,121.6,5.7,779.3,3,12.47
212.1,180.3,121.6,5.7,779.3,14,20.92
212.1,180.3,121.6,5.7,779.3,28,24.9
212.1,180.3,121.6,5.7,779.3,56,34.2
212.1,180.3,121.6,5.7,779.3,100,39.61
230,195.5,118.3,4.6,758.6,3,10.03
230,195.5,118.3,4.6,758.6,14,20.08
230,195.5,118.3,4.6,758.6,28,24.48
230,195.5,118.3,4.6,758.6,56,31.54
230,195.5,118.3,4.6,758.6,100,35.34
190.3,161.9,125.2,9.9,802.6,3,9.45
190.3,161.9,125.2,9.9,802.6,14,22.72
190.3,161.9,125.2,9.9,802.6,28,28.47
190.3,161.9,125.2,9.9,802.6,56,38.56
190.3,161.9,125.2,9.9,802.6,100,40.39
166.1,176.5,163.3,4.5,780.1,3,10.76
166.1,176.5,163.3,4.5,780.1,14,25.48
166.1,176.5,163.3,4.5,780.1,28,21.54
166.1,176.5,163.3,4.5,780.1,56,28.63
166.1,176.5,163.3,4.5,780.1,100,33.54
168,121.8,205.9,5.7,780.1,3,7.75
168,121.8,205.9,5.7,780.1,14,17.82
168,121.8,205.9,5.7,780.1,28,24.24
168,121.8,205.9,5.7,780.1,56,32.85
168,121.8,205.9,5.7,780.1,100,39.23
213.7,181.7,122.6,6.9,785.4,3,18
213.7,181.7,122.6,6.9,785.4,14,30.39
213.7,181.7,122.6,6.9,785.4,28,45.71
213.7,181.7,122.6,6.9,785.4,56,50.77
213.7,181.7,122.6,6.9,785.4,100,53.9
213.8,181.7,122.6,6.7,785.5,3,13.18
213.8,181.7,122.6,6.7,785.5,14,17.84
213.8,181.7,122.6,6.7,785.5,28,40.23
213.8,181.7,122.6,6.7,785.5,56,47.13
213.8,181.7,122.6,6.7,785.5,100,49.97
229.7,195.2,118.2,6.1,757.6,3,13.36
229.7,195.2,118.2,6.1,757.6,14,22.32
229.7,195.2,118.2,6.1,757.6,28,24.54
229.7,195.2,118.2,6.1,757.6,56,31.35
229.7,195.2,118.2,6.1,757.6,100,40.86
238.1,186.7,94.1,7,847,3,19.93
238.1,186.7,94.1,7,847,14,25.69
238.1,186.7,94.1,7,847,28,30.23
238.1,186.7,94.1,7,847,56,39.59
238.1,186.7,94.1,7,847,100,44.3
250,187.4,95.7,5.5,861.2,3,13.82
250,187.4,95.7,5.5,861.2,14,24.92
250,187.4,95.7,5.5,861.2,28,29.22
250,187.4,95.7,5.5,861.2,56,38.33
250,187.4,95.7,5.5,861.2,100,42.35
212.5,159.3,100.4,8.7,903.6,3,13.54
212.5,159.3,100.4,8.7,903.6,14,26.31
212.5,159.3,100.4,8.7,903.6,28,31.64
212.5,159.3,100.4,8.7,903.6,56,42.55
212.5,159.3,100.4,8.7,903.6,100,42.92
212.6,159.4,100.4,10.4,903.8,3,13.33
212.6,159.4,100.4,10.4,903.8,14,25.37
212.6,159.4,100.4,10.4,903.8,28,37.4
212.6,159.4,100.4,10.4,903.8,56,44.4
212.6,159.4,100.4,10.4,903.8,100,47.74
212,159,124.8,7.8,799.5,3,19.52
212,159,124.8,7.8,799.5,14,31.35
212,159,124.8,7.8,799.5,28,38.5
212,159,124.8,7.8,799.5,56,45.08
212,159,124.8,7.8,799.5,100,47.82
231.8,174,121.6,6.7,778.5,3,15.44
231.8,174,121.6,6.7,778.5,14,26.77
231.8,174,121.6,6.7,778.5,28,33.73
231.8,174,121.6,6.7,778.5,56,42.7
231.8,174,121.6,6.7,778.5,100,45.84
251.4,188.5,118.3,5.8,757.7,3,17.22
251.4,188.5,118.3,5.8,757.7,14,29.93
251.4,188.5,118.3,5.8,757.7,28,29.65
251.4,188.5,118.3,5.8,757.7,56,36.97
251.4,188.5,118.3,5.8,757.7,100,43.58
251.4,188.5,118.3,6.4,757.7,3,13.12
251.4,188.5,118.3,6.4,757.7,14,24.43
251.4,188.5,118.3,6.4,757.7,28,32.66
251.4,188.5,118.3,6.4,757.7,56,36.64
251.4,188.5,118.3,6.4,757.7,100,44.21
181.4,169.6,167,7.6,777.8,3,13.62
181.4,169.6,167,7.6,777.8,14,21.6
181.4,169.6,167,7.6,777.8,28,27.77
181.4,169.6,167,7.6,777.8,56,35.57
181.4,169.6,167,7.6,777.8,100,45.37
182,170.2,167.2,8.2,780.7,3,7.32
182,170.2,167.2,8.2,780.7,14,21.5
182,170.2,167.2,8.2,780.7,28,31.27
182,170.2,167.2,8.2,780.7,56,43.5
182,170.2,167.2,8.2,780.7,100,48.67
168.9,158.3,166.5,10.8,796.2,3,7.4
168.9,158.3,166.5,10.8,796.2,14,23.51
168.9,158.3,166.5,10.8,796.2,28,31.12
168.9,158.3,166.5,10.8,796.2,56,39.15
168.9,158.3,166.5,10.8,796.2,100,48.15
290.4,168.1,96.2,9.4,865,3,22.5
290.4,168.1,96.2,9.4,865,14,34.67
290.4,168.1,96.2,9.4,865,28,34.74
290.4,168.1,96.2,9.4,865,56,45.08
290.4,168.1,96.2,9.4,865,100,48.97
277.1,160.6,97.4,11.8,875.6,3,23.14
277.1,160.6,97.4,11.8,875.6,14,41.89
277.1,160.6,97.4,11.8,875.6,28,48.28
277.1,160.6,97.4,11.8,875.6,56,51.04
277.1,160.6,97.4,11.8,875.6,100,55.64
295.7,171.5,95.6,8.9,859.2,3,22.95
295.7,171.5,95.6,8.9,859.2,14,35.23
295.7,171.5,95.6,8.9,859.2,28,39.94
295.7,171.5,95.6,8.9,859.2,56,48.72
295.7,171.5,95.6,8.9,859.2,100,52.04
251.8,146.1,99.9,12.4,899.8,3,21.02
251.8,146.1,99.9,12.4,899.8,14,33.36
251.8,146.1,99.9,12.4,899.8,28,33.94
251.8,146.1,99.9,12.4,899.8,56,44.14
251.8,146.1,99.9,12.4,899.8,100,45.37
249.1,158.1,98.8,12.8,889,3,15.36
249.1,158.1,98.8,12.8,889,14,28.68
249.1,158.1,98.8,12.8,889,28,30.85
249.1,158.1,98.8,12.8,889,56,42.03
249.1,158.1,98.8,12.8,889,100,51.06
252.3,146.3,98.8,14.2,889,3,21.78
252.3,146.3,98.8,14.2,889,14,42.29
252.3,146.3,98.8,14.2,889,28,50.6
252.3,146.3,98.8,14.2,889,56,55.83
252.3,146.3,98.8,14.2,889,100,60.95
246.8,143.3,125.1,12,800.9,3,23.52
246.8,143.3,125.1,12,800.9,14,42.22
246.8,143.3,125.1,12,800.9,28,52.5
246.8,143.3,125.1,12,800.9,56,60.32
246.8,143.3,125.1,12,800.9,100,66.42
275.1,159.5,121.4,9.9,777.5,3,23.8
275.1,159.5,121.4,9.9,777.5,14,38.77
275.1,159.5,121.4,9.9,777.5,28,51.33
275.1,159.5,121.4,9.9,777.5,56,56.85
275.1,159.5,121.4,9.9,777.5,100,58.61
297.2,174.8,117.5,9.5,753.5,3,21.91
297.2,174.8,117.5,9.5,753.5,14,36.99
297.2,174.8,117.5,9.5,753.5,28,47.4
297.2,174.8,117.5,9.5,753.5,56,51.96
297.2,174.8,117.5,9.5,753.5,100,56.74
213.7,154.8,174.7,10.2,776.4,3,17.57
213.7,154.8,174.7,10.2,776.4,14,33.73
213.7,154.8,174.7,10.2,776.4,28,40.15
213.7,154.8,174.7,10.2,776.4,56,46.64
213.7,154.8,174.7,10.2,776.4,100,50.08
213.5,154.6,174.2,11.7,775.5,3,17.37
213.5,154.6,174.2,11.7,775.5,14,33.7
213.5,154.6,174.2,11.7,775.5,28,45.94
213.5,154.6,174.2,11.7,775.5,56,51.43
213.5,154.6,174.2,11.7,775.5,100,59.3
277.2,160.7,122.3,11.2,782.5,3,30.45
277.2,160.7,122.3,11.2,782.5,14,47.71
277.2,160.7,122.3,11.2,782.5,28,63.14
277.2,160.7,122.3,11.2,782.5,56,66.82
277.2,160.7,122.3,11.2,782.5,100,66.95
218.2,140.8,178.4,11.9,792.7,3,27.42
218.2,140.8,178.4,11.9,792.7,14,35.96
218.2,140.8,178.4,11.9,792.7,28,55.51
218.2,140.8,178.4,11.9,792.7,56,61.99
218.2,140.8,178.4,11.9,792.7,100,63.53
214.9,155.6,175.7,9.6,780.6,3,18.02
214.9,155.6,175.7,9.6,780.6,14,38.6
214.9,155.6,175.7,9.6,780.6,28,52.2
214.9,155.6,175.7,9.6,780.6,56,53.96
214.9,155.6,175.7,9.6,780.6,100,56.63
218.9,158.5,124.1,11.3,794.9,3,15.34
218.9,158.5,124.1,11.3,794.9,14,26.05
218.9,158.5,124.1,11.3,794.9,28,30.22
218.9,158.5,124.1,11.3,794.9,56,37.27
218.9,158.5,124.1,11.3,794.9,100,46.23
376,214.6,0,0,762.4,3,16.28
376,214.6,0,0,762.4,14,25.62
376,214.6,0,0,762.4,28,31.97
376,214.6,0,0,762.4,56,36.3
376,214.6,0,0,762.4,100,43.06
500,140,0,4,853,28,67.57
475,142,59,1.9,641,28,57.23
315,145,137,5.9,745,28,81.75
505,195,60,0,630,28,64.02
451,165,0,11.3,745,28,78.8
516,162,0,8.2,802,28,41.37
520,170,0,5.2,855,28,60.28
528,185,0,6.9,720,28,56.83
520,175,0,5.2,805,28,51.02
385,158,136,20,768,28,55.55
500.1,200,0,3,613.2,28,44.13
450.1,200,50,3,613.2,28,39.38
397,167,175.2,20.8,633,28,55.65
333,167,180.5,17.9,652,28,47.28
334,189,175.6,15.3,633,28,44.33
405,175,0,0,695,28,52.3
200,190,200,0,660,28,49.25
516,162,0,8.3,802,28,41.37
145,184,235,5.7,880,28,29.16
160,182,250,6.4,879,28,39.4
234,189,156,5.9,760,28,39.3
250,159,275,9.5,800,28,67.87
475,162,0,9.5,662,28,58.52
285,163,190,7.6,685,28,53.58
356,160,119,9,657,28,59
275,162,300,10.4,765,28,76.24
500,151,0,9,655,28,69.84
165,163.8,143.6,0,900.9,3,14.4
165,175.1,260.6,8.1,746.6,3,19.42
178,179.9,248.4,3.6,746.8,3,20.73
167.4,175.5,258.5,7.8,746.6,3,14.94
172.4,156.8,186,4.1,856.4,3,21.29
173.5,164.8,223.6,6.5,793.5,3,23.08
167,164,242.4,7.9,770.1,3,15.52
173.8,172.3,253.3,9.7,746.6,3,15.82
190.3,166.6,125.2,9.9,798.9,3,12.55
250,191.8,95.7,5.3,857.2,3,8.49
213.5,159.2,174.2,11.7,771.9,3,15.61
194.7,170.2,100.5,7.5,901.8,3,12.18
251.4,192.9,118.3,5.8,754.3,3,11.98
165,163.8,143.6,0,900.9,14,16.88
165,175.1,260.6,8.1,746.6,14,33.09
178,179.9,248.4,3.6,746.8,14,34.24
167.4,175.5,258.5,7.8,746.6,14,31.81
172.4,156.8,186,4.1,856.4,14,29.75
173.5,164.8,223.6,6.5,793.5,14,33.01
167,164,242.4,7.9,770.1,14,32.9
173.8,172.3,253.3,9.7,746.6,14,29.55
190.3,166.6,125.2,9.9,798.9,14,19.42
250,191.8,95.7,5.3,857.2,14,24.66
213.5,159.2,174.2,11.7,771.9,14,29.59
194.7,170.2,100.5,7.5,901.8,14,24.28
251.4,192.9,118.3,5.8,754.3,14,20.73
165,163.8,143.6,0,900.9,28,26.2
165,175.1,260.6,8.1,746.6,28,46.39
178,179.9,248.4,3.6,746.8,28,39.16
167.4,175.5,258.5,7.8,746.6,28,41.2
172.4,156.8,186,4.1,856.4,28,33.69
173.5,164.8,223.6,6.5,793.5,28,38.2
167,164,242.4,7.9,770.1,28,41.41
173.8,172.3,253.3,9.7,746.6,28,37.81
190.3,166.6,125.2,9.9,798.9,28,24.85
250,191.8,95.7,5.3,857.2,28,27.22
213.5,159.2,174.2,11.7,771.9,28,44.64
194.7,170.2,100.5,7.5,901.8,28,37.27
251.4,192.9,118.3,5.8,754.3,28,33.27
165,163.8,143.6,0,900.9,56,36.56
165,175.1,260.6,8.1,746.6,56,53.72
178,179.9,248.4,3.6,746.8,56,48.59
167.4,175.5,258.5,7.8,746.6,56,51.72
172.4,156.8,186,4.1,856.4,56,35.85
173.5,164.8,223.6,6.5,793.5,56,53.77
167,164,242.4,7.9,770.1,56,53.46
173.8,172.3,253.3,9.7,746.6,56,48.99
190.3,166.6,125.2,9.9,798.9,56,31.72
250,191.8,95.7,5.3,857.2,56,39.64
213.5,159.2,174.2,11.7,771.9,56,51.26
194.7,170.2,100.5,7.5,901.8,56,43.39
251.4,192.9,118.3,5.8,754.3,56,39.27
165,163.8,143.6,0,900.9,100,37.96
165,175.1,260.6,8.1,746.6,100,55.02
178,179.9,248.4,3.6,746.8,100,49.99
167.4,175.5,258.5,7.8,746.6,100,53.66
172.4,156.8,186,4.1,856.4,100,37.68
173.5,164.8,223.6,6.5,793.5,100,56.06
167,164,242.4,7.9,770.1,100,56.81
173.8,172.3,253.3,9.7,746.6,100,50.94
190.3,166.6,125.2,9.9,798.9,100,33.56
250,191.8,95.7,5.3,857.2,100,41.16
213.5,159.2,174.2,11.7,771.9,100,52.96
194.7,170.2,100.5,7.5,901.8,100,44.28
251.4,192.9,118.3,5.8,754.3,100,40.15
446,162,103,11.6,712,28,57.03
446,162,103,11.6,712,28,44.42
446,162,103,11.6,712,28,51.02
446,162,103,10.3,712,28,53.39
446,162,103,11.6,712,3,35.36
446,162,103,11.6,712,3,25.02
446,162,103,11.6,712,3,23.35
446,162,103,11.6,712,7,52.01
446,162,103,11.6,712,7,38.02
446,162,103,11.6,712,7,39.3
446,162,103,11.6,712,56,61.07
446,162,103,11.6,712,56,56.14
446,162,103,11.6,712,56,55.25
446,162,103,10.3,712,56,54.77
387,157,114,14.3,845,28,50.24
387,157,114,13.9,845,28,46.68
387,157,114,11.6,845,28,46.68
387,157,114,14.3,845,3,22.75
387,157,114,13.9,845,3,25.51
387,157,114,11.6,845,3,34.77
387,157,114,14.3,845,7,36.84
387,157,114,13.9,845,7,45.9
387,157,114,11.6,845,7,41.67
387,157,114,14.3,845,56,56.34
387,157,114,13.9,845,56,47.97
387,157,114,11.6,845,56,61.46
355,145,116,13.1,871,28,44.03
355,145,116,12.3,871,28,55.45
491,210,149,3.9,699,28,55.55
491,201,149,3.9,699,28,57.92
491,210,149,3.9,699,3,25.61
491,210,149,3.9,699,7,33.49
491,210,149,3.9,699,56,59.59
491,201,149,3.9,699,3,29.55
491,201,149,3.9,699,7,37.92
491,201,149,3.9,699,56,61.86
424,178,154,8.5,750,28,62.05
424,178,154,8.5,750,3,32.01
424,168,154,8.9,750,28,72.1
424,178,154,8.5,750,7,39
424,178,154,8.5,750,56,65.7
424,168,154,8.9,750,3,32.11
424,168,154,8.9,750,7,40.29
424,168,154,8.9,750,56,74.36
202,206,152,1.7,801,28,21.97
202,206,152,1.7,801,3,9.85
202,206,152,1.7,801,7,15.07
202,206,152,1.7,801,56,23.25
284,179,156,5.5,801,28,43.73
284,179,156,5.5,801,3,13.4
284,179,156,5.5,801,7,24.13
284,179,156,5.5,801,56,44.52
359,154,160,10.9,801,28,62.94
359,154,160,10.9,801,28,59.49
359,154,160,10.9,801,3,25.12
359,154,160,10.9,801,3,23.64
359,154,160,10.9,801,7,35.75
359,154,160,10.9,801,7,38.61
359,154,160,10.9,801,56,68.75
359,154,160,10.9,801,56,66.78
436,218,0,0,719.7,28,23.85
289,192,0,0,895.3,90,32.07
289,192,0,0,895.3,3,11.65
393,192,0,0,785.6,3,19.2
393,192,0,0,785.6,90,48.85
393,192,0,0,785.6,28,39.6
480,192,0,0,712.2,28,43.94
480,192,0,0,712.2,7,34.57
480,192,0,0,712.2,90,54.32
480,192,0,0,712.2,3,24.4
333,192,0,0,842.6,3,15.62
255,192,0,0,945,90,21.86
255,192,0,0,945,7,10.22
289,192,0,0,895.3,7,14.6
255,192,0,0,945,28,18.75
333,192,0,0,842.6,28,31.97
333,192,0,0,842.6,7,23.4
289,192,0,0,895.3,28,25.57
333,192,0,0,842.6,90,41.68
393,192,0,0,785.6,7,27.74
255,192,0,0,945,3,8.2
158.8,185.7,238.2,0,734.3,7,9.62
239.6,185.7,359.4,0,664.3,7,25.42
238.2,185.7,158.8,0,734.3,7,15.69
181.9,185.7,272.8,0,714.3,28,27.94
193.5,185.7,290.2,0,704.3,28,32.63
255.5,185.7,170.3,0,724.3,7,17.24
272.8,185.7,181.9,0,714.3,7,19.77
239.6,185.7,359.4,0,664.3,28,39.44
220.8,185.7,147.2,0,744.3,28,25.75
397,185.7,0,0,734.3,28,33.08
382.5,185.7,0,0,739.3,7,24.07
210.7,185.7,316.1,0,689.3,7,21.82
158.8,185.7,238.2,0,734.3,28,21.07
295.8,185.7,0,0,769.3,7,14.84
255.5,185.7,170.3,0,724.3,28,32.05
203.5,185.7,135.7,0,759.3,7,11.96
397,185.7,0,0,734.3,7,25.45
381.4,185.7,0,0,784.3,28,22.49
295.8,185.7,0,0,769.3,28,25.22
228,185.7,342.1,0,674.3,28,39.7
220.8,185.7,147.2,0,744.3,7,13.09
316.1,185.7,210.7,0,689.3,28,38.7
135.7,185.7,203.5,0,759.3,7,7.51
238.1,185.7,0,0,789.3,28,17.58
339.2,185.7,0,0,754.3,7,21.18
135.7,185.7,203.5,0,759.3,28,18.2
193.5,185.7,290.2,0,704.3,7,17.2
203.5,185.7,135.7,0,759.3,28,22.63
290.2,185.7,193.5,0,704.3,7,21.86
181.9,185.7,272.8,0,714.3,7,12.37
170.3,185.7,155.5,0,724.3,28,25.73
210.7,185.7,316.1,0,689.3,28,37.81
228,185.7,342.1,0,674.3,7,21.92
290.2,185.7,193.5,0,704.3,28,33.04
381.4,185.7,0,0,784.3,7,14.54
238.2,185.7,158.8,0,734.3,28,26.91
186.2,185.7,124.1,0,764.3,7,8
339.2,185.7,0,0,754.3,28,31.9
238.1,185.7,0,0,789.3,7,10.34
252.5,185.7,0,0,784.3,28,19.77
382.5,185.7,0,0,739.3,28,37.44
252.5,185.7,0,0,784.3,7,11.48
316.1,185.7,210.7,0,689.3,7,24.44
186.2,185.7,124.1,0,764.3,28,17.6
170.3,185.7,155.5,0,724.3,7,10.73
272.8,185.7,181.9,0,714.3,28,31.38
339,197,0,0,781,3,13.22
339,197,0,0,781,7,20.97
339,197,0,0,781,14,27.04
339,197,0,0,781,28,32.04
339,197,0,0,781,90,35.17
339,197,0,0,781,180,36.45
339,197,0,0,781,365,38.89
236,194,0,0,885,3,6.47
236,194,0,0,885,14,12.84
236,194,0,0,885,28,18.42
236,194,0,0,885,90,21.95
236,193,0,0,885,180,24.1
236,193,0,0,885,365,25.08
277,191,0,0,856,14,21.26
277,191,0,0,856,28,25.97
277,191,0,0,856,3,11.36
277,191,0,0,856,90,31.25
277,191,0,0,856,180,32.33
277,191,0,0,856,360,33.7
254,198,0,0,863,3,9.31
254,198,0,0,863,90,26.94
254,198,0,0,863,180,27.63
254,198,0,0,863,365,29.79
307,193,0,0,812,180,34.49
307,193,0,0,812,365,36.15
307,193,0,0,812,3,12.54
307,193,0,0,812,28,27.53
307,193,0,0,812,90,32.92
236,193,0,0,885,7,9.99
200,180,0,0,845,7,7.84
200,180,0,0,845,28,12.25
225,181,0,0,833,7,11.17
225,181,0,0,833,28,17.34
325,184,0,0,783,7,17.54
325,184,0,0,783,28,30.57
275,183,0,0,808,7,14.2
275,183,0,0,808,28,24.5
300,184,0,0,795,7,15.58
300,184,0,0,795,28,26.85
375,186,0,0,758,7,26.06
375,186,0,0,758,28,38.21
400,187,0,0,745,28,43.7
400,187,0,0,745,7,30.14
250,182,0,0,820,7,12.73
250,182,0,0,820,28,20.87
350,186,0,0,770,7,20.28
350,186,0,0,770,28,34.29
203.5,203.5,305.3,0,630,7,19.54
250.2,203.5,166.8,0,694.1,90,47.71
157,192,236,0,781.2,90,43.38
141.3,203.5,212,0,748.5,28,29.89
166.8,203.5,250.2,0,692.6,3,6.9
122.6,203.5,183.9,0,800.1,90,33.19
183.9,203.5,122.6,0,800,3,4.9
102,192,153,0,942,3,4.57
102,192,153,0,942,90,25.46
122.6,203.5,183.9,0,800.1,28,24.29
166.8,203.5,250.2,0,692.6,28,33.95
200,192,133,0,806.2,3,11.41
108.3,203.5,162.4,0,849,28,20.59
305.3,203.5,203.5,0,631,7,25.89
108.3,203.5,162.4,0,849,90,29.23
116,192,173,0,891.9,90,31.02
141.3,203.5,212,0,748.5,7,10.39
157,192,236,0,781.2,28,33.66
133,192,200,0,839.2,28,27.87
250.2,203.5,166.8,0,694.1,7,19.35
173,192,116,0,856.8,7,11.39
192,192,288,0,716.1,3,12.79
192,192,288,0,716.1,28,39.32
153,192,102,0,943.1,3,4.78
288,192,192,0,717.8,3,16.11
305.3,203.5,203.5,0,631,28,43.38
236,192,157,0,749.1,7,20.42
173,192,116,0,856.8,3,6.94
212,203.5,141.3,0,750,7,15.03
236,192,157,0,749.1,3,13.57
183.9,203.5,122.6,0,800,90,32.53
166.8,203.5,250.2,0,692.6,7,15.75
102,192,153,0,942,7,7.68
288,192,192,0,717.8,28,38.8
212,203.5,141.3,0,750,28,33
102,192,153,0,942,28,17.28
173,192,116,0,856.8,28,24.28
183.9,203.5,122.6,0,800,28,24.05
133,192,200,0,839.2,90,36.59
192,192,288,0,716.1,90,50.73
133,192,200,0,839.2,7,13.66
305.3,203.5,203.5,0,631,3,14.14
236,192,157,0,749.1,90,47.78
108.3,203.5,162.4,0,849,3,2.33
157,192,236,0,781.2,7,16.89
288,192,192,0,717.8,7,23.52
212,203.5,141.3,0,750,3,6.81
212,203.5,141.3,0,750,90,39.7
153,192,102,0,943.1,28,17.96
236,192,157,0,749.1,28,32.88
116,192,173,0,891.9,28,22.35
183.9,203.5,122.6,0,800,7,10.79
108.3,203.5,162.4,0,849,7,7.72
203.5,203.5,305.3,0,630,28,41.68
203.5,203.5,305.3,0,630,3,9.56
133,192,200,0,839.2,3,6.88
288,192,192,0,717.8,90,50.53
200,192,133,0,806.2,7,17.17
200,192,133,0,806.2,28,30.44
250.2,203.5,166.8,0,694.1,3,9.73
122.6,203.5,183.9,0,800.1,3,3.32
153,192,102,0,943.1,90,26.32
200,192,133,0,806.2,90,43.25
116,192,173,0,891.9,3,6.28
173,192,116,0,856.8,90,32.1
250.2,203.5,166.8,0,694.1,28,36.96
305.3,203.5,203.5,0,631,90,54.6
192,192,288,0,716.1,7,21.48
157,192,236,0,781.2,3,9.69
153,192,102,0,943.1,7,8.37
141.3,203.5,212,0,748.5,90,39.66
116,192,173,0,891.9,7,10.09
141.3,203.5,212,0,748.5,3,4.83
122.6,203.5,183.9,0,800.1,7,10.35
166.8,203.5,250.2,0,692.6,90,43.57
203.5,203.5,305.3,0,630,90,51.86
310,192,0,0,830,3,11.85
310,192,0,0,830,7,17.24
310,192,0,0,830,28,27.83
310,192,0,0,830,90,35.76
310,192,0,0,830,120,38.7
331,192,0,0,821,3,14.31
331,192,0,0,821,7,17.44
331,192,0,0,821,28,31.74
331,192,0,0,821,90,37.91
331,192,0,0,821,120,39.38
349,192,0,0,809,3,15.87
349,192,0,0,809,7,9.01
349,192,0,0,809,28,33.61
349,192,0,0,809,90,40.66
349,192,0,0,809,120,40.86
238,186,0,0,789,7,12.05
238,186,0,0,789,28,17.54
296,186,0,0,769,7,18.91
296,186,0,0,769,28,25.18
297,186,0,0,734,7,30.96
480,192,0,0,721,28,43.89
480,192,0,0,721,90,54.28
397,186,0,0,734,28,36.94
281,186,0,0,774,7,14.5
281,185,0,0,774,28,22.44
500,200,0,0,613,1,12.64
500,200,0,0,613,3,26.06
500,200,0,0,613,7,33.21
500,200,0,0,613,14,36.94
500,200,0,0,613,28,44.09
540,173,0,0,613,7,52.61
540,173,0,0,613,14,59.76
540,173,0,0,613,28,67.31
540,173,0,0,613,90,69.66
540,173,0,0,613,180,71.62
540,173,0,0,613,270,74.17
350,203,0,0,775,7,18.13
350,203,0,0,775,14,22.53
350,203,0,0,775,28,27.34
350,203,0,0,775,56,29.98
350,203,0,0,775,90,31.35
350,203,0,0,775,180,32.72
385,186,0,0,763,1,6.27
385,186,0,0,763,3,14.7
385,186,0,0,763,7,23.22
385,186,0,0,763,14,27.92
385,186,0,0,763,28,31.35
331,192,0,0,825,180,39
331,192,0,0,825,360,41.24
349,192,0,0,806,3,14.99
331,192,0,0,825,3,13.52
382,186,0,0,739,7,24
382,186,0,0,739,28,37.42
382,186,0,0,784,7,11.47
281,186,0,0,774,28,22.44
339,185,0,0,754,7,21.16
339,185,0,0,754,28,31.84
295,185,0,0,769,7,14.8
295,185,0,0,769,28,25.18
238,185,0,0,789,28,17.54
296,192,0,0,765,7,14.2
296,192,0,0,765,28,21.65
296,192,0,0,765,90,29.39
331,192,0,0,825,3,13.52
331,192,0,0,825,7,16.26
331,192,0,0,825,28,31.45
331,192,0,0,825,90,37.23
349,192,0,0,806,7,18.13
349,192,0,0,806,28,32.72
349,192,0,0,806,90,39.49
349,192,0,0,806,180,41.05
349,192,0,0,806,360,42.13
302,203,0,0,817,14,18.13
302,203,0,0,817,180,26.74
525,189,0,0,613,180,61.92
500,200,0,0,613,90,47.22
500,200,0,0,613,180,51.04
500,200,0,0,613,270,55.16
540,173,0,0,613,3,41.64
252,185,0,0,784,7,13.71
252,185,0,0,784,28,19.69
339,185,0,0,754,28,31.65
393,192,0,0,758,3,19.11
393,192,0,0,758,28,39.58
393,192,0,0,758,90,48.79
382,185,0,0,739,7,24
382,185,0,0,739,28,37.42
252,186,0,0,784,7,11.47
252,185,0,0,784,28,19.69
310,192,0,0,850,7,14.99
310,192,0,0,850,28,27.92
310,192,0,0,850,90,34.68
310,192,0,0,850,180,37.33
310,192,0,0,850,360,38.11
525,189,0,0,613,3,33.8
525,189,0,0,613,7,42.42
525,189,0,0,613,14,48.4
525,189,0,0,613,28,55.94
525,189,0,0,613,90,58.78
525,189,0,0,613,270,67.11
322,203,0,0,800,14,20.77
322,203,0,0,800,28,25.18
322,203,0,0,800,180,29.59
302,203,0,0,817,28,21.75
397,185,0,0,734,28,39.09
480,192,0,0,721,3,24.39
522,146,0,0,896,7,50.51
522,146,0,0,896,28,74.99
273,210,187,9,680,28,37.17
162,179,338,19,741,28,33.76
154,220,256,10,658,28,16.5
147,202,204,9,829,28,19.99
152,168,317,18,695,28,36.35
310,168,254,22,651,28,33.69
144,158,175,18,844,28,15.42
304,214,140,6,722,28,33.42
374,190,0,7,730,28,39.05
159,175,265,15,720,28,27.68
153,200,239,6,684,28,26.86
310,168,143,10,804,28,45.3
305,196,100,10,705,28,30.12
151,167,184,12,772,28,15.57
142,174,297,11,785,28,44.61
298,201,244,6,655,28,53.52
321,190,164,5,774,28,57.21
366,191,187,7,757,28,65.91
280,172,229,9,805,28,52.82
252,194,173,8,821,28,33.4
165,182,150,12,729,28,18.03
156,180,243,11,698,28,37.36
160,203,334,11,710,28,32.84
298,186,107,6,815,28,42.64
318,210,126,6,737,28,40.06
287,188,215,9,696,28,41.94
326,174,166,9,790,28,61.23
356,193,142,11,778,28,40.87
132,179,368,5,736,28,33.3
322,186,149,8,709,28,52.42
164,181,200,13,846,28,15.09
314,170,113,10,783,28,38.46
321,182,128,11,780,28,37.26
140,237,292,6,656,28,35.23
288,177,121,7,829,28,42.13
298,210,107,11,744,28,31.87
265,195,197,6,790,28,41.54
160,168,250,12,688,28,39.45
166,183,260,13,827,28,37.91
276,180,206,9,768,28,44.28
322,196,116,10,813,28,31.18
149,193,248,6,780,28,23.69
159,176,187,11,789,28,32.76
261,201,178,9,761,28,32.4
237,247,163,6,695,28,28.63
313,178,113,8,689,28,36.8
155,193,183,9,697,28,18.28
146,202,230,3,872,28,33.06
296,221,107,11,778,28,31.42
133,196,210,3,795,28,31.03
313,178,145,8,824,28,44.39
152,184,112,8,816,28,12.18
153,178,258,8,689,28,25.56
140,200,236,7,753,28,36.44
149,176,236,13,893,28,32.96
300,212,120,10,728,28,23.84
153,178,258,8,824,28,26.23
148,158,137,16,830,28,17.95
326,199,138,11,792,28,40.68
153,178,145,8,822,28,19.01
262,195,197,5,733,28,33.72
158,220,195,11,713,28,8.54
151,167,185,16,678,28,13.46
273,199,90,11,762,28,32.24
149,183,210,7,780,28,23.52
143,191,312,8,643,28,29.72
260,171,179,10,763,28,49.77
313,178,161,10,759,28,52.44
284,168,120,7,794,28,40.93
336,182,0,3,817,28,44.86
145,181,134,11,812,28,13.2
150,174,237,12,675,28,37.43
144,192,303,8,805,28,29.87
331,195,170,8,802,28,56.61
155,193,143,9,697,28,12.46
155,193,183,9,868,28,23.79
135,180,166,10,805,28,13.29
266,178,199,10,745,28,39.42
314,179,258,8,690,28,46.23
313,127,145,8,822,28,44.52
146,182,173,3,817,28,23.74
144,178,242,7,774,28,26.14
148,181,182,15,884,28,15.52
277,191,208,7,666,28,43.57
298,164,107,13,784,28,35.86
313,178,145,8,689,28,41.05
155,194,327,9,699,28,28.99
289,195,134,6,760,28,46.24
148,171,175,2,828,28,26.92
145,202,179,8,869,28,10.54
313,178,0,8,822,28,25.1
136,172,288,10,764,28,29.07
155,193,143,9,868,28,9.74
255,189,176,6,749,28,33.8
162,216,379,10,638,28,39.84
136,199,294,6,783,28,26.97
164,197,291,8,641,28,27.23
162,202,378,10,680,28,30.65
157,200,366,9,704,28,33.05
149,192,347,8,623,28,24.58
135,196,298,6,643,28,21.91
159,201,370,7,669,28,30.88
144,176,210,6,709,28,15.34
154,228,359,7,612,28,24.34
167,185,382,7,636,28,23.89
184,213,276,6,623,28,22.93
156,221,365,7,614,28,29.41
236.9,246.9,163.2,6,695.4,28,28.63
313.3,178.5,113,8,688.7,28,36.8
154.8,193.3,183.4,9.1,696.7,28,18.29
145.9,202.5,230.5,3.4,871.8,28,32.72
296,221.4,106.7,10.5,778.4,28,31.42
133.1,195.7,210.2,3.1,795.3,28,28.94
313.3,178.5,145,8,824,28,40.93
151.6,184.4,111.9,7.9,815.9,28,12.18
153.1,178.5,258,8,688.7,28,25.56
139.9,200.3,235.9,7.4,753.4,28,36.44
149.5,175.8,236,12.6,892.7,28,32.96
299.8,211.5,119.8,9.9,727.6,28,23.84
153.1,178.5,258,8,824,28,26.23
148.1,158.1,136.6,16.1,830.1,28,17.96
326.5,199,137.9,10.8,792.5,28,38.63
152.7,178.1,144.7,8,822.2,28,19.01
261.9,195.4,196.6,5,732.6,28,33.72
158.4,219.7,194.9,11,712.9,28,8.54
150.7,166.7,185.3,15.6,678,28,13.46
272.6,198.7,89.6,10.6,762.2,28,32.25
149,182.9,209.3,7.1,780.3,28,23.52
143,190.7,312.1,8.4,643.5,28,29.73
259.9,170.6,179,10.4,762.9,28,49.77
312.9,177.6,160.5,9.6,759.5,28,52.45
284,168.3,119.7,7.2,794.2,28,40.93
336.5,181.9,0,3.4,816.8,28,44.87
144.8,180.8,133.6,11.1,811.5,28,13.2
150,173.8,236.8,11.9,674.8,28,37.43
143.7,191.6,302.8,8.5,805.3,28,29.87
330.5,194.9,169.6,8.1,802.3,28,56.62
154.8,193.3,142.8,9.1,696.7,28,12.46
154.8,193.3,183.4,9.1,867.7,28,23.79
134.7,180.2,165.7,10,804.9,28,13.29
266.2,177.9,199.8,10.4,744.5,28,39.42
314,178.9,258.5,8,690.2,28,46.23
312.7,127.3,144.7,8,822.2,28,44.52
145.7,181.9,172.6,3.4,816.8,28,23.74
143.8,178.1,242.5,7.5,774.3,28,26.15
148.1,181.4,182.1,15,884.3,28,15.53
277,190.6,207.8,7,665.6,28,43.58
298.1,163.6,107.5,12.8,784,28,35.87
313.3,178.5,145,8,688.7,28,41.05
155.2,193.8,327.1,9.2,698.5,28,28.99
289,194.9,133.7,5.5,760.1,28,46.25
147.8,171.2,175.1,2.2,828.5,28,26.92
145.4,201.7,178.9,7.8,868.7,28,10.54
312.7,178.1,0,8,822.2,28,25.1
136.4,171.6,287.4,10.4,764.4,28,29.07
154.8,193.3,142.8,9.1,867.7,28,9.74
255.3,188.6,175.8,6.5,749.3,28,33.8
272.8,209.7,186.9,9,679.7,28,37.17
162,178.8,338.2,18.8,741.4,28,33.76
153.6,220.1,256.5,10.1,657.9,28,16.5
146.5,201.9,203.9,8.8,829.5,28,19.99
151.8,167.5,316.8,18.3,694.6,28,36.35
309.9,167.8,254,22.1,651.2,28,38.22
143.6,158.4,174.9,17.9,844.5,28,15.42
303.6,213.5,139.9,6.2,722.5,28,33.42
374.3,190.2,0,6.7,730.4,28,39.06
158.6,175.1,264.9,15,719.7,28,27.68
152.6,200,238.7,6.3,683.9,28,26.86
310,167.9,142.8,10,804,28,45.3
304.8,196,99.6,9.8,705.2,28,30.12
150.9,166.6,183.9,11.6,772.2,28,15.57
141.9,173.5,296.3,10.9,785.3,28,44.61
297.8,201.3,244.1,6,655.3,28,53.52
321.3,190.5,164.2,4.6,774,28,57.22
366,191.3,187,6.6,756.9,28,65.91
279.8,172.4,229.3,9.5,804.9,28,52.83
252.1,193.8,172.7,8.3,821.4,28,33.4
164.6,181.6,150.4,11.7,728.9,28,18.03
155.6,180.3,243.5,10.7,697.7,28,37.36
160.2,203.2,334.4,11.3,709.7,28,35.31
298.1,186.4,107,6.1,815.2,28,42.64
317.9,209.7,126.5,5.7,736.6,28,40.06
287.3,187.6,214.4,9.2,695.9,28,43.8
325.6,174,166.4,8.9,790,28,61.24
355.9,193.3,141.6,11,778.4,28,40.87
132,178.9,367.4,5.5,735.6,28,33.31
322.5,185.8,148.6,8.5,709.5,28,52.43
164.2,181.2,200.1,12.6,846,28,15.09
313.8,169.9,112.6,10.1,782.9,28,38.46
321.4,182.5,127.9,11.5,779.7,28,37.27
139.7,236.7,291.6,5.8,655.6,28,35.23
288.4,177.4,121,7,829.5,28,42.14
298.2,209.7,107,11.1,744.2,28,31.88
264.5,195.5,197.5,5.9,790.4,28,41.54
159.8,168.4,250,12.2,688.2,28,39.46
166,183.2,259.7,12.7,826.8,28,37.92
276.4,179.6,206.3,8.9,768.3,28,44.28
322.2,196,115.6,10.4,813.4,28,31.18
148.5,192.7,248,6.1,780,28,23.7
159.1,175.6,186.7,11.3,788.9,28,32.77
260.9,200.6,178.8,8.6,761.5,28,32.4
`;
})();
