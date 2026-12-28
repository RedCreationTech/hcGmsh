// Topic 2 scientific figures. Layout coordinates are in a 960 × 520 viewbox.
window.KERNELS = window.KERNELS || {};

(() => {
  'use strict';

  const K = window.KERNELS;
  const C = {
    bg: '#101f32', card: '#15283e', plot: '#0d1b2d', edge: '#304a63',
    grid: '#29435c', text: '#f1f6ff', muted: '#a8bed5', cyan: '#6de2ff',
    mint: '#77e8bd', gold: '#ffc978', rose: '#ff92ad', violet: '#c7aaff',
    white: '#ffffff'
  };
  const PI = Math.PI, TAU = 2 * PI;
  const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
  const mix = (a, b, f) => a + (b - a) * f;
  const clock = t => clamp(Number.isFinite(t) ? t : 0, 0, 1);
  const f2 = x => x.toFixed(2);
  const f3 = x => x.toFixed(3);
  const signed = x => (x >= 0 ? '+' : '−') + f3(Math.abs(x));
  const sample = (n, a, b, fn) => Array.from({ length: n + 1 }, (_, i) => {
    const x = mix(a, b, i / n);
    return [x, fn(x)];
  });
  const seq = (n, a, b) => Array.from({ length: n + 1 }, (_, i) => mix(a, b, i / n));
  const radical = (n, base) => {
    let x = 0, f = 1 / base;
    for (; n; n = Math.floor(n / base), f /= base) x += f * (n % base);
    return x;
  };

  const fonts = '"PingFang SC", "Microsoft YaHei", system-ui, sans-serif';
  // Native canvas backends may need explicit fallbacks for subscripts and bra–ket notation.
  const mathFallbacks = 'Arial, "STIX Two Math", "System Font"';

  function label(ctx, value, x, y, options = {}) {
    const { color = C.text, size = 12, weight = 500, align = 'left', max } = options;
    ctx.fillStyle = color;
    ctx.font = `${Math.round(weight / 100) * 100} ${size}px ${fonts}, ${mathFallbacks}`;
    ctx.textAlign = align;
    ctx.textBaseline = 'middle';
    if (max) ctx.fillText(value, x, y, max);
    else ctx.fillText(value, x, y);
  }

  function rounded(ctx, x, y, w, h, fill, border, radius = 8) {
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, radius);
    ctx.fillStyle = fill;
    ctx.fill();
    if (border) {
      ctx.strokeStyle = border;
      ctx.lineWidth = 1;
      ctx.stroke();
    }
  }

  function line(ctx, points, color, width = 1, dash = []) {
    if (points.length < 2) return;
    ctx.beginPath();
    ctx.moveTo(...points[0]);
    for (let i = 1; i < points.length; i++) ctx.lineTo(...points[i]);
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.setLineDash(dash);
    ctx.stroke();
    ctx.setLineDash([]);
  }

  function dot(ctx, x, y, radius, fill, border) {
    ctx.beginPath();
    ctx.arc(x, y, radius, 0, TAU);
    ctx.fillStyle = fill;
    ctx.fill();
    if (border) {
      ctx.lineWidth = 1;
      ctx.strokeStyle = border;
      ctx.stroke();
    }
  }

  function arrow(ctx, x1, y1, x2, y2, color, size = 5) {
    const angle = Math.atan2(y2 - y1, x2 - x1);
    line(ctx, [[x1, y1], [x2, y2]], color, 1.35);
    line(ctx, [
      [x2 - size * Math.cos(angle - 0.55), y2 - size * Math.sin(angle - 0.55)],
      [x2, y2],
      [x2 - size * Math.cos(angle + 0.55), y2 - size * Math.sin(angle + 0.55)]
    ], color, 1.35);
  }

  function card(ctx, x, y, w, h, title, right = '', accent = C.cyan) {
    rounded(ctx, x, y, w, h, C.card, C.edge, 10);
    ctx.fillStyle = accent;
    ctx.fillRect(x + 13, y + 13, 3, 14);
    label(ctx, title, x + 24, y + 21, { size: 14, weight: 690, max: w - (right ? 142 : 37) });
    if (right) label(ctx, right, x + w - 13, y + 21, {
      color: C.muted, size: 11, align: 'right', max: 113
    });
  }

  function begin(ctx, w, h, inter, chapter, title, context) {
    ctx.save();
    ctx.scale(w / 960, h / 520);
    ctx.globalAlpha = 1;
    ctx.globalCompositeOperation = 'source-over';
    ctx.lineJoin = 'round';
    ctx.lineCap = 'butt';
    ctx.fillStyle = C.bg;
    ctx.fillRect(0, 0, 960, 520);
    rounded(ctx, 16, 17, 47, 25, '#1d3a53', null, 5);
    label(ctx, chapter, 39.5, 30, { color: C.cyan, size: 13, weight: 760, align: 'center' });
    label(ctx, title, 76, 30, { size: 23, weight: 700, max: 579 });
    label(ctx, context, 942, 30, { color: C.muted, size: 12, align: 'right', max: 281 });
    line(ctx, [[16, 52.5], [944, 52.5]], C.edge);
    return {
      x: inter.mx >= 0 ? inter.mx * 960 / w : -1,
      y: Number.isFinite(inter.my) ? inter.my * 520 / h : NaN,
      note: ''
    };
  }

  function finish(ctx, cursor, defaultText, detail = '') {
    rounded(ctx, 16, 480, 928, 28, C.plot, C.edge, 6);
    dot(ctx, 30, 494, 3, cursor.note ? C.cyan : C.muted);
    label(ctx, cursor.note || defaultText, 42, 494, {
      color: cursor.note ? C.text : C.muted, size: 12, max: 650
    });
    if (detail) label(ctx, detail, 930, 494, { color: C.muted, size: 11, align: 'right', max: 222 });
    ctx.restore();
  }

  function area(x, y, w, h, x0, x1, y0, y1, down = false) {
    return {
      x, y, w, h,
      sx: v => x + (v - x0) * w / (x1 - x0),
      sy: v => y + (down ? (v - y0) : (y1 - v)) * h / (y1 - y0),
      vx: px => mix(x0, x1, (px - x) / w),
      vy: py => mix(down ? y0 : y1, down ? y1 : y0, (py - y) / h)
    };
  }

  function clip(ctx, a, render) {
    ctx.save();
    ctx.beginPath();
    ctx.rect(a.x, a.y, a.w, a.h);
    ctx.clip();
    render();
    ctx.restore();
  }

  function axes(ctx, a, xs, ys, xLabel, yLabel, options = {}) {
    const { xFmt = v => Number(v.toFixed(2)).toString(), yFmt = xFmt, field = false } = options;
    if (!field) {
      ctx.fillStyle = C.plot;
      ctx.fillRect(a.x, a.y, a.w, a.h);
    }
    const grid = field ? '#e6f4ff35' : C.grid;
    const crisp = n => Math.floor(n) + 0.5;
    for (const x of xs) {
      const px = crisp(a.sx(x));
      line(ctx, [[px, a.y], [px, a.y + a.h + 4]], grid);
      label(ctx, xFmt(x), px, a.y + a.h + 13, { color: C.muted, size: 10, align: 'center' });
    }
    for (const y of ys) {
      const py = crisp(a.sy(y));
      line(ctx, [[a.x - 4, py], [a.x + a.w, py]], !field && y === 0 ? C.edge : grid);
      label(ctx, yFmt(y), a.x - 7, py, { color: C.muted, size: 10, align: 'right' });
    }
    ctx.strokeStyle = C.edge;
    ctx.lineWidth = 1;
    ctx.strokeRect(a.x + 0.5, a.y + 0.5, a.w, a.h);
    if (xLabel) label(ctx, xLabel, a.x + a.w / 2, a.y + a.h + 29, {
      color: C.muted, size: 11, align: 'center', max: a.w
    });
    if (yLabel) label(ctx, yLabel, a.x, a.y - 13, { color: C.muted, size: 11, max: a.w });
  }

  function curve(ctx, a, pts, color, width = 2, dash = []) {
    clip(ctx, a, () => line(ctx, pts.map(([x, y]) => [a.sx(x), a.sy(y)]), color, width, dash));
  }

  function legend(ctx, x, y, entries) {
    for (const [name, color, dash] of entries) {
      line(ctx, [[x, y], [x + 18, y]], color, 2, dash);
      label(ctx, name, x + 24, y, { color: C.muted, size: 11 });
      x += 40 + ctx.measureText(name).width;
    }
  }

  function probe(ctx, a, cursor, describe, marker) {
    const { x, y } = cursor;
    if (Number.isNaN(y) && cursor.note) return;
    if (x < a.x || x > a.x + a.w || (!Number.isNaN(y) && (y < a.y || y > a.y + a.h))) return;
    const valueX = a.vx(x);
    const pointY = marker ? marker(valueX) : NaN;
    const py = Number.isNaN(y) ? (Number.isFinite(pointY) ? a.sy(pointY) : a.y + a.h / 2) : y;
    const valueY = a.vy(py);
    clip(ctx, a, () => {
      const lines = [
        [[x, a.y], [x, a.y + a.h]],
        [[a.x, py], [a.x + a.w, py]]
      ];
      for (const l of lines) {
        line(ctx, l, '#091423bb', 2.5);
        line(ctx, l, '#ffffffbd', 1, [4, 3]);
      }
      dot(ctx, x, py, 2.8, C.white, C.plot);
      if (Number.isFinite(pointY)) dot(ctx, x, a.sy(pointY), 4, C.cyan, C.plot);
    });
    cursor.note = describe(valueX, valueY);
  }

  const ocean = [[9, 22, 42], [32, 57, 108], [41, 106, 144], [41, 159, 157],
    [99, 205, 166], [205, 235, 153], [255, 219, 130]];
  const balance = [[37, 52, 124], [51, 106, 173], [105, 177, 207], [218, 236, 232],
    [246, 192, 125], [219, 112, 83], [156, 47, 78]];
  const thermal = [[26, 36, 75], [63, 53, 114], [119, 67, 133], [178, 80, 128],
    [225, 113, 104], [250, 169, 107], [255, 230, 160]];

  function palette(stops, u) {
    const q = clamp(u, 0, 1) * (stops.length - 1);
    const i = Math.min(stops.length - 2, Math.floor(q));
    return stops[i].map((v, k) => Math.round(mix(v, stops[i + 1][k], q - i)));
  }

  const colorLut = new Map([ocean, balance, thermal].map(stops => [
    stops, Array.from({ length: 256 }, (_, i) => palette(stops, i / 255))
  ]));
  const rgb = color => `rgb(${color.join(',')})`;
  const lutAt = (lut, q) => lut[clamp(Math.round(255 * q), 0, 255)];

  function colorbar(ctx, x, y, w, h, min, max, stops, ticks, fmt = String) {
    const gradient = ctx.createLinearGradient(0, y + h, 0, y);
    stops.forEach((color, i) => gradient.addColorStop(i / (stops.length - 1), rgb(color)));
    ctx.fillStyle = gradient;
    ctx.fillRect(x, y, w, h);
    ctx.strokeStyle = C.edge;
    ctx.lineWidth = 1;
    ctx.strokeRect(x + 0.5, y + 0.5, w, h);
    for (const tick of ticks) {
      const py = y + h * (max - tick) / (max - min);
      line(ctx, [[x + w, py], [x + w + 4, py]], C.muted);
      label(ctx, fmt(tick), x + w + 7, py, { color: C.muted, size: 10 });
    }
  }

  // Raster samples use the axis transforms, so the plotted colors and probes share coordinates.
  function raster(ctx, a, nx, ny, sampler, min, max, stops, cache = {}) {
    const lut = colorLut.get(stops);
    if (!cache.surface) {
      const doc = ctx.canvas?.ownerDocument;
      cache.surface = doc ? doc.createElement('canvas') :
        typeof OffscreenCanvas === 'function' ? new OffscreenCanvas(nx, ny) : null;
      if (cache.surface) {
        cache.surface.width = nx;
        cache.surface.height = ny;
        cache.context = cache.surface.getContext('2d');
        cache.pixels = cache.context.createImageData(nx, ny);
      }
    }
    if (!cache.ready) {
      const dx = a.w / nx, dy = a.h / ny;
      for (let j = 0; j < ny; j++) {
        const y = a.vy(a.y + (j + 0.5) * dy);
        for (let i = 0; i < nx; i++) {
          const x = a.vx(a.x + (i + 0.5) * dx);
          const value = sampler(x, y);
          const color = Number.isFinite(value) ? lutAt(lut, (value - min) / (max - min)) : [13, 27, 45];
          if (cache.pixels) {
            const q = (j * nx + i) * 4;
            cache.pixels.data[q] = color[0];
            cache.pixels.data[q + 1] = color[1];
            cache.pixels.data[q + 2] = color[2];
            cache.pixels.data[q + 3] = 255;
          } else {
            ctx.fillStyle = rgb(color);
            ctx.fillRect(a.x + i * dx, a.y + j * dy, dx + 0.3, dy + 0.3);
          }
        }
      }
      if (cache.pixels) {
        cache.context.putImageData(cache.pixels, 0, 0);
        cache.ready = true;
      }
    }
    if (cache.ready) {
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(cache.surface, a.x, a.y, a.w, a.h);
    }
  }

  function contours(ctx, a, nx, ny, sampler, levels) {
    const grid = Array.from({ length: ny + 1 }, (_, j) =>
      Array.from({ length: nx + 1 }, (_, i) => sampler(
        a.vx(a.x + a.w * i / nx), a.vy(a.y + a.h * j / ny))));
    ctx.strokeStyle = '#f1f7ff61';
    ctx.lineWidth = 0.8;
    ctx.beginPath();
    for (const level of levels) {
      for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) {
        const vals = [grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]];
        if (!vals.every(Number.isFinite)) continue;
        const corners = [[i, j], [i + 1, j], [i + 1, j + 1], [i, j + 1]];
        const hits = [];
        for (let k = 0; k < 4; k++) {
          const next = (k + 1) % 4;
          if ((vals[k] >= level) === (vals[next] >= level)) continue;
          const f = (level - vals[k]) / (vals[next] - vals[k]);
          hits.push([a.x + a.w * mix(corners[k][0], corners[next][0], f) / nx,
            a.y + a.h * mix(corners[k][1], corners[next][1], f) / ny]);
        }
        if (hits.length === 4 && (vals.reduce((sum, v) => sum + v, 0) / 4 >= level) !== (vals[0] >= level)) {
          hits.push(hits.shift());
        }
        for (let k = 0; k < hits.length; k += 2) {
          ctx.moveTo(...hits[k]);
          ctx.lineTo(...hits[k + 1]);
        }
      }
    }
    ctx.stroke();
  }

  const regimes = [
    { name: '椭圆型 · 泊松方程与拉普拉斯方程', eq: '−uₓₓ = f  ·  f = 0 时为拉普拉斯方程', desc: '稳态平衡 · 受空间边界条件约束', residual: 'r = −uθ,ₓₓ − f', color: C.gold },
    { name: '抛物型 · 热传导方程', eq: 'uₜ = αuₓₓ  ·  α = 0.08 m²/s', desc: '热扩散 · 高频模态衰减更快', residual: 'r = uθ,ₜ − αuθ,ₓₓ', color: C.cyan },
    { name: '双曲型 · 波动方程', eq: 'uₜₜ = c²uₓₓ  ·  c = 1 m/s', desc: '波传播 · 初始位移和速度决定演化', residual: 'r = uθ,ₜₜ − c²uθ,ₓₓ', color: C.violet }
  ];

  K.pde_fdm_fem_pinn = {
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const ne = Math.round(clamp(p[0], 3, 16)), regime = Math.round(clamp(p[1], 0, 2));
      const depth = Math.round(p[2]), time = clock(t) * 2;
      const active = regimes[regime], nodes = seq(ne, 0, 1);
      const cursor = begin(ctx, w, h, inter, '2.1', 'PDE 分类与离散方法', 'FDM  /  FEM  /  PINN');
      regimes.forEach((r, i) => {
        const x = 16 + i * 312, selected = i === regime;
        rounded(ctx, x, 64, 304, 83, selected ? '#1b354c' : C.card, selected ? r.color : C.edge);
        label(ctx, r.name, x + 13, 82, { color: r.color, size: 13, weight: 720 });
        label(ctx, r.eq, x + 13, 105, { size: 12 });
        label(ctx, r.desc, x + 13, 128, { color: C.muted, size: 11 });
      });

      const component = (k, discrete) => {
        const lambda = (k * PI) ** 2;
        const discreteLambda = 4 * (ne * Math.sin(k * PI / (2 * ne))) ** 2;
        const spatial = discrete ? discreteLambda : lambda;
        if (regime === 0) return lambda / spatial;
        if (regime === 1) return Math.exp(-0.08 * spatial * time);
        return Math.cos(Math.sqrt(spatial) * time);
      };
      const modeAmplitudes = discrete => [component(1, discrete), 0.28 * component(2, discrete)];
      const evaluate = (x, [a, b]) => a * Math.sin(PI * x) + b * Math.sin(2 * PI * x);
      const exactModes = modeAmplitudes(false), fdModes = modeAmplitudes(true);
      const exact = x => evaluate(x, exactModes);
      const fem = nodes.map(x => [x, exact(x)]);
      const fd = nodes.map(x => [x, evaluate(x, fdModes)]);
      const interp = (x, samples) => {
        const q = clamp(x * ne, 0, ne), i = Math.min(Math.floor(q), ne - 1);
        return mix(samples[i][1], samples[i + 1][1], q - i);
      };
      const limit = Math.max(1.35, ...fd.map(([, v]) => Math.abs(v) * 1.08));
      card(ctx, 16, 158, 522, 310, '场解对照与三点差分模板', regime ? `t = ${f2(time)} s` : '稳态');
      const a = area(69, 233, 445, 174, 0, 1, -limit, limit);
      legend(ctx, 69, 200, [['解析解', C.gold], ['FEM P1 插值', C.cyan, [6, 3]], ['FDM 节点', C.violet, [2, 4]]]);
      axes(ctx, a, seq(4, 0, 1), [-1, -0.5, 0, 0.5, 1], '位置 x [m]', '归一化场 u [–]');
      curve(ctx, a, sample(160, 0, 1, exact), C.gold, 2.7);
      curve(ctx, a, fem, C.cyan, 1.8, [6, 3]);
      const focus = clamp(Math.round((Number.isFinite(cursor.x) && cursor.x >= a.x && cursor.x <= a.x + a.w ?
        a.vx(cursor.x) : 0.52) * ne), 1, ne - 1);
      const bandX = a.sx(nodes[focus - 1]), bandW = a.sx(nodes[focus + 1]) - bandX;
      ctx.fillStyle = '#c7aaff15';
      ctx.fillRect(bandX, a.y, bandW, a.h);
      fd.forEach(([x, value], i) => dot(ctx, a.sx(x), a.sy(value), Math.abs(i - focus) <= 1 ? 3.9 : 2.5,
        C.violet, C.plot));
      label(ctx, `FDM  Dₓₓuᵢ ≈ (uᵢ₋₁ − 2uᵢ + uᵢ₊₁)/Δx²   ·   Δx = ${f3(1 / ne)} m`,
        34, 452, { color: C.muted, size: 11, max: 480 });
      probe(ctx, a, cursor, x => `x = ${f3(x)} m   ·   解析解 ${f3(exact(x))}   ·   FEM P1 插值 ${f3(interp(x, fem))}   ·   FDM 线性插值 ${f3(interp(x, fd))}`, exact);

      card(ctx, 550, 158, 394, 159, 'FEM 弱形式 · 三角网格与帽函数');
      label(ctx, '二维 P1 网格', 571, 198, { color: C.muted, size: 11 });
      label(ctx, '一维截面 ϕᵢ(x) [–]', 742, 198, { color: C.muted, size: 11 });
      const mesh = area(572, 209, 135, 68, 0, 1, 0, 1);
      ctx.fillStyle = '#102239';
      ctx.fillRect(mesh.x, mesh.y, mesh.w, mesh.h);
      const m = Math.min(8, Math.max(3, Math.ceil(ne / 2)));
      for (let j = 0; j <= 3; j++) line(ctx, [[mesh.sx(0), mesh.sy(j / 3)], [mesh.sx(1), mesh.sy(j / 3)]], C.edge);
      for (let i = 0; i <= m; i++) {
        line(ctx, [[mesh.sx(i / m), mesh.sy(0)], [mesh.sx(i / m), mesh.sy(1)]], C.edge);
        for (let j = 0; i < m && j < 3; j++) {
          const triangle = [[i / m, j / 3], [(i + 1) / m, (j + 1) / 3]];
          line(ctx, triangle.map(([x, y]) => [mesh.sx(x), mesh.sy(y)]), '#527b99');
        }
      }
      const hat = area(743, 215, 174, 62, 0, 1, 0, 1);
      line(ctx, [[hat.x, hat.sy(0)], [hat.x + hat.w, hat.sy(0)]], C.edge);
      for (let i = 1; i < ne; i++) {
        const col = i === focus ? C.gold : i % 2 ? C.cyan : C.mint;
        curve(ctx, hat, [[nodes[i - 1], 0], [nodes[i], 1], [nodes[i + 1], 0]], col, i === focus ? 2.6 : 1);
      }
      label(ctx, '分片线性 · 节点取值 0 或 1', 571, 299, { color: C.muted, size: 11 });
      probe(ctx, hat, cursor, x => `x ${f3(x)} m   ·   节点 i = ${focus}   ·   ϕᵢ(x) = ${f3(Math.max(0, 1 - Math.abs(x * ne - focus)))}`);

      card(ctx, 550, 328, 394, 140, 'PINN · 自动微分与残差配置点', `${depth} 个隐藏层`, C.mint);
      const colloc = area(590, 381, 155, 48, 0, 1, 0, regime ? 2 : 1);
      axes(ctx, colloc, [0, 1], regime ? [0, 2] : [], '位置 x [m]', regime ? '时间 t [s]' : '稳态配置点');
      for (let i = 1; i <= 34; i++) dot(ctx, colloc.sx(radical(i, 2)),
        colloc.sy(regime ? 2 * radical(i, 3) : 0.5), 1.9, C.mint);
      label(ctx, `${regime ? '(x, t)' : 'x'} → uθ → 自动微分 → r`, 769, 386, { color: C.mint, size: 12, max: 161 });
      label(ctx, active.residual, 769, 411, { size: 12, max: 161 });
      label(ctx, `总损失 = ⟨r²⟩ + ${regime ? '初边值损失' : '边界损失'}`, 769, 439, { color: C.muted, size: 11, max: 161 });
      probe(ctx, colloc, cursor, (x, y) => `位置 x = ${f3(x)} m${regime ? `   ·   时间 t = ${f3(y)} s` : ''}   ·   低差异序列采样，共 34 个配置点`);
      finish(ctx, cursor, '悬停查看场值、帽函数值或采样域坐标', 'u(0) = u(1) = 0');

      const rms = Math.sqrt(sample(200, 0, 1, x => (interp(x, fem) - exact(x)) ** 2)
        .reduce((sum, [, value]) => sum + value / 201, 0));
      return [
        { k: 'PDE 数学分类', v: active.name },
        { k: 'FEM P1 插值均方根误差', v: rms.toExponential(2) },
        { k: 'FDM 网格', v: `${ne} 个区间 · Δx = ${f3(1 / ne)} m` },
        { k: 'PINN 隐藏层', v: `${depth} 层 · 自动微分求残差` }
      ];
    }
  };

  const burgers = { maxTime: 1, nx: 257, nt: 128, cache: null };

  function burgersSolution(nu) {
    if (burgers.cache?.nu === nu) return burgers.cache;
    const { nx, nt, maxTime } = burgers, dx = 2 / (nx - 1);
    const substeps = Math.ceil((maxTime / nt) / Math.min(0.35 * dx, 0.42 * dx * dx / nu));
    const dt = maxTime / (nt * substeps);
    let u = Float64Array.from({ length: nx }, (_, i) => -Math.sin(PI * (-1 + dx * i)));
    const stage = new Float64Array(nx), next = new Float64Array(nx);
    const grid = [u.slice()];
    const rhs = (v, i) => (nu * (v[i - 1] + v[i + 1] - 2 * v[i]) / dx ** 2) -
      (v[i + 1] ** 2 - v[i - 1] ** 2) / (4 * dx);
    for (let j = 0; j < nt; j++) {
      for (let s = 0; s < substeps; s++) {
        for (let i = 1; i < nx - 1; i++) stage[i] = u[i] + dt * rhs(u, i);
        for (let i = 1; i < nx - 1; i++) next[i] = 0.5 * (u[i] + stage[i] + dt * rhs(stage, i));
        u.set(next);
      }
      grid.push(u.slice());
    }
    const at = (x, time) => {
      const qx = clamp((x + 1) / dx, 0, nx - 1), qt = clamp(time * nt / maxTime, 0, nt);
      const i = Math.min(nx - 2, Math.floor(qx)), j = Math.min(nt - 1, Math.floor(qt));
      return mix(mix(grid[j][i], grid[j][i + 1], qx - i),
        mix(grid[j + 1][i], grid[j + 1][i + 1], qx - i), qt - j);
    };
    const probes = [];
    // Weak moments of u_t + (u²/2)_x = νu_xx over compact test functions.
    for (let k = 0; k < 21; k++) {
      const time = 0.25 + k * 0.032, span = 0.26 + 0.012 * (k % 6);
      const shift = 0.14 * Math.sin(k * 1.65), delta = maxTime / nt;
      let observation = 0, diffusion = 0;
      for (let i = 1; i < nx - 1; i++) {
        const x = -1 + dx * i, q = (x - shift) / span;
        if (Math.abs(q) >= 1) continue;
        const b = 1 - q * q, phi = q * b ** 3;
        const phiX = b * b * (1 - 7 * q * q) / span;
        const phiXX = (-18 * q + 60 * q ** 3 - 42 * q ** 5) / span ** 2;
        const ut = (at(x, time + delta) - at(x, time - delta)) / (2 * delta);
        const v = at(x, time);
        observation += (ut * phi - 0.5 * v * v * phiX) * dx;
        diffusion += v * phiXX * dx;
      }
      probes.push([observation, diffusion]);
    }
    burgers.cache = { nu, dx, at, probes, image: {} };
    return burgers.cache;
  }

  K.burgers_pinn = {
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const [nu, nColloc, noise] = p;
      const solution = burgersSolution(nu), { at, dx, probes } = solution;
      const cursor = begin(ctx, w, h, inter, '2.2', '伯格斯方程 · 激波与运动黏度反演', 'uₜ + u uₓ = νuₓₓ  ·  Raissi 等（2019）');
      card(ctx, 16, 64, 533, 404, '速度场 u(x, t)', `ν = ${nu.toFixed(4)} m²/s`);
      const field = area(69, 139, 408, 263, -1, 1, 0, 1);
      raster(ctx, field, 280, 202, at, -1, 1, balance, solution.image);
      axes(ctx, field, [-1, -0.5, 0, 0.5, 1], seq(4, 0, 1), '位置 x [m]', '时间 t [s]', { field: true });
      contours(ctx, field, 92, 60, at, [-0.8, -0.55, -0.25, 0, 0.25, 0.55, 0.8]);
      const pointCount = Math.round(nColloc);
      clip(ctx, field, () => {
        for (let i = 1; i <= pointCount; i++) {
          const x = 2 * radical(i, 2) - 1, time = radical(i, 3);
          dot(ctx, field.sx(x), field.sy(time), 1.05, '#101f3266', '#ffffff64');
        }
      });
      label(ctx, 'u [m/s]', 493, 122, { color: C.muted, size: 10 });
      colorbar(ctx, 494, 139, 11, 263, -1, 1, balance, [-1, -0.5, 0, 0.5, 1]);
      const overField = cursor.x >= field.x && cursor.x <= field.x + field.w &&
        cursor.y >= field.y && cursor.y <= field.y + field.h;
      const time = overField ? field.vy(cursor.y) : clock(t);
      const sliceY = field.sy(time);
      line(ctx, [[field.x, sliceY], [field.x + field.w, sliceY]], C.plot, 3.4);
      line(ctx, [[field.x, sliceY], [field.x + field.w, sliceY]], C.gold, 1.8);
      legend(ctx, 69, 447, [['联动剖面', C.gold]]);
      dot(ctx, 180, 447, 2.4, C.plot, C.muted);
      label(ctx, `PINN 配置点 · 共 ${pointCount} 个`, 190, 447, { color: C.muted, size: 11 });
      probe(ctx, field, cursor, (x, y) => `x ${f3(x)} m   ·   t ${f3(y)} s   ·   u = ${f3(at(x, y))} m/s`,
        Number.isNaN(cursor.y) ? () => time : undefined);

      card(ctx, 561, 64, 383, 196, '瞬时激波剖面', `t = ${f3(time)} s`, C.gold);
      const slice = area(611, 135, 307, 82, -1, 1, -1, 1);
      const velocity = x => at(x, time);
      const smoothWidth = 0.035 * Math.sqrt(100 / Math.max(20, nColloc));
      const smooth = x => 0.5 * velocity(x) + 0.25 *
        (velocity(clamp(x - smoothWidth, -1, 1)) + velocity(clamp(x + smoothWidth, -1, 1)));
      legend(ctx, 696, 112, [['数值解', C.cyan], ['低分辨率示意', C.violet, [4, 3]]]);
      axes(ctx, slice, [-1, -0.5, 0, 0.5, 1], [-1, 0, 1], '位置 x [m]', '速度 u [m/s]');
      curve(ctx, slice, sample(256, -1, 1, velocity), C.cyan, 2.3);
      curve(ctx, slice, sample(256, -1, 1, smooth), C.violet, 1.7, [4, 3]);
      probe(ctx, slice, cursor, x => `x ${f3(x)} m   ·   t ${f3(time)} s   ·   数值解 ${f3(velocity(x))} m/s   ·   低分辨率近似 ${f3(smooth(x))} m/s`, velocity);

      const denominator = probes.reduce((sum, [, b]) => sum + b * b, 0);
      const numerator = probes.reduce((sum, [a, b], i) =>
        sum + (a + noise * nu * b * (0.36 + 0.75 * Math.sin(i * 2.31))) * b, 0);
      const estimate = Math.max(0, numerator / denominator);
      const start = clamp(0.052, nu * 0.45, Math.max(0.018, nu * 1.8));
      const n = 36, iter = Math.round(clock(t) * n);
      const evolution = i => estimate + (start - estimate) * 0.87 ** i;
      const top = Math.ceil(Math.max(start, estimate, nu) * 1.16 / 0.02) * 0.02;
      card(ctx, 561, 272, 383, 196, '反演运动黏度 ν', '弱形式最小二乘', C.mint);
      const inv = area(611, 341, 307, 84, 0, n, 0, top);
      legend(ctx, 717, 318, [['迭代估计', C.mint], ['ν 设定值', C.gold, [5, 4]]]);
      axes(ctx, inv, [0, 12, 24, 36], [0, top / 2, top], '迭代步数', 'ν [m²/s]');
      curve(ctx, inv, [[0, nu], [n, nu]], C.gold, 1.5, [5, 4]);
      curve(ctx, inv, sample(n, 0, n, evolution), '#77e8bd55', 1.6, [3, 4]);
      curve(ctx, inv, sample(Math.max(1, iter), 0, iter, evolution), C.mint, 2.5);
      dot(ctx, inv.sx(iter), inv.sy(evolution(iter)), 4, C.mint, C.plot);
      probe(ctx, inv, cursor, i => `第 ${Math.round(i)} 步   ·   ν 估计值 ${evolution(Math.round(i)).toFixed(5)} m²/s   ·   设定值 ${nu.toFixed(5)} m²/s`, evolution);
      finish(ctx, cursor, '在速度场上悬停，查看对应时刻的激波剖面', '初始条件 u(x,0) = −sin(πx)');
      let grad = 0;
      for (let i = 1; i < burgers.nx - 1; i++) {
        const x = -1 + i * dx;
        grad = Math.max(grad, Math.abs(velocity(x + dx) - velocity(x - dx)) / (2 * dx));
      }
      return [
        { k: 'ν 设定值', v: nu.toFixed(5) + ' m²/s' },
        { k: 'ν 的弱形式反演值', v: estimate.toFixed(5) + ' m²/s' },
        { k: '最大激波梯度 |uₓ|', v: grad.toFixed(1) + ' s⁻¹' },
        { k: '配置点', v: String(pointCount) }
      ];
    }
  };

  // Kirsch plane stress in polar coordinates for remote horizontal tension.
  function kirschVM(x, y, radius, attenuation) {
    const r = Math.hypot(x, y);
    if (r < radius - 1e-9) return NaN;
    const q = (radius / r) ** 2, th = Math.atan2(y, x);
    const c = Math.cos(2 * th), s = Math.sin(2 * th);
    const rr = 50 * ((1 - q) + (1 - 4 * q + 3 * q * q) * c);
    const tt = 50 * ((1 + q) - (1 + 3 * q * q) * c);
    const rt = -50 * (1 + 2 * q - 3 * q * q) * s;
    const vm = Math.sqrt(rr * rr + tt * tt - rr * tt + 3 * rt * rt);
    return vm * (1 - attenuation * Math.exp(-(r - radius) / 0.13));
  }

  function delaunay(points) {
    const vertices = [...points, [-8, -5], [8, -5], [0, 8]];
    const triangle = (a, b, c) => {
      const [ax, ay] = vertices[a], [bx, by] = vertices[b], [cx, cy] = vertices[c];
      const d = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
      if (Math.abs(d) < 1e-11) return null;
      const aa = ax * ax + ay * ay, bb = bx * bx + by * by, cc = cx * cx + cy * cy;
      const x = (aa * (by - cy) + bb * (cy - ay) + cc * (ay - by)) / d;
      const y = (aa * (cx - bx) + bb * (ax - cx) + cc * (bx - ax)) / d;
      return { ids: [a, b, c], x, y, r2: (ax - x) ** 2 + (ay - y) ** 2 };
    };
    let tris = [triangle(points.length, points.length + 1, points.length + 2)];
    points.forEach(([x, y], i) => {
      const edges = new Map();
      tris = tris.filter(tri => {
        if ((x - tri.x) ** 2 + (y - tri.y) ** 2 > tri.r2 + 1e-10) return true;
        for (let k = 0; k < 3; k++) {
          const a = tri.ids[k], b = tri.ids[(k + 1) % 3];
          const key = a < b ? `${a}/${b}` : `${b}/${a}`;
          if (edges.has(key)) edges.delete(key);
          else edges.set(key, [a, b]);
        }
        return false;
      });
      for (const [a, b] of edges.values()) {
        const tri = triangle(a, b, i);
        if (tri) tris.push(tri);
      }
    });
    return tris.filter(tri => tri.ids.every(i => i < points.length)).map(tri => tri.ids.map(i => points[i]));
  }

  let plateCache;
  function plateData(radius, ref) {
    if (plateCache?.radius === radius && plateCache.ref === ref) return plateCache;
    const points = [], boundary = 12 + Math.round(6 * ref);
    for (let i = 0; i < boundary; i++) {
      const th = i * TAU / boundary;
      points.push([radius * Math.cos(th), radius * Math.sin(th)]);
      const r = radius + 0.135;
      points.push([r * Math.cos(th + PI / boundary), r * Math.sin(th + PI / boundary)]);
    }
    for (let i = 1; i <= 65; i++) {
      const x = 2 * radical(i, 2) - 1, y = 2 * radical(i, 3) - 1;
      if (Math.hypot(x, y) > radius + 0.17) points.push([x, y]);
    }
    for (const z of seq(7, -1, 1)) {
      points.push([-1, z], [1, z]);
      if (Math.abs(z) < 1) points.push([z, -1], [z, 1]);
    }
    const triangles = delaunay(points).map(vertices => ({
      vertices,
      centroid: vertices.reduce(([x, y], [a, b]) => [x + a / 3, y + b / 3], [0, 0])
    })).filter(({ centroid }) => Math.hypot(...centroid) > radius);
    plateCache = { radius, ref, triangles, surfaces: [{}, {}] };
    return plateCache;
  }

  K.dem_mdem_stress = {
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const [radius, method, ref] = p, mode = Math.round(clamp(method, 0, 2));
      const names = ['mDEM', 'DEM', '强形式 PINN'];
      const barNames = [...names, '基尔施解析解'];
      const colors = [C.mint, C.cyan, C.violet], losses = [0.048 / ref, 0.16, 0.27];
      const find = (i, x, y) => kirschVM(x, y, radius, losses[i]);
      const plate = plateData(radius, ref);
      const cursor = begin(ctx, w, h, inter, '2.3', '深度能量法 · 圆孔板应力集中', '平面应力  ·  远场单轴拉伸 σ∞ = 100 MPa');
      card(ctx, 16, 64, 566, 404, '米塞斯等效应力 σᵥₘ', '基尔施解析解');
      for (let i = 0; i < 2; i++) {
        const a = area(63 + i * 229, 151, 204, 204, -1, 1, -1, 1);
        const stress = (x, y) => find(i, x, y);
        label(ctx, i === 0 ? 'mDEM · 位移与应力' : 'DEM · 位移场', a.x, 110, {
          color: colors[i], weight: 700, size: 13
        });
        raster(ctx, a, 164, 164, stress, 0, 300, thermal, plate.surfaces[i]);
        axes(ctx, a, [-1, 0, 1], [-1, 0, 1], 'x/W [–]', 'y/W [–]', { field: true });
        contours(ctx, a, 63, 63, stress, [70, 100, 140, 190, 240]);
        const rad = radius * a.w / 2;
        if (i === 0) {
          clip(ctx, a, () => {
            for (const { vertices, centroid } of plate.triangles) {
              const points = vertices.map(([x, y]) => [a.sx(x), a.sy(y)]);
              line(ctx, [...points, points[0]], '#e4f8ff3e', 0.7);
              dot(ctx, a.sx(centroid[0]), a.sy(centroid[1]), 1.25, '#b8ffdfc9');
            }
          });
        }
        dot(ctx, a.sx(0), a.sy(0), rad, C.plot, '#e3efffc5');
        for (const side of [-1, 1]) {
          dot(ctx, a.sx(0), a.sy(side * radius), 3.1, C.gold, C.plot);
        }
        label(ctx, `孔边峰值  ${find(i, 0, radius).toFixed(1)} MPa`, a.x, 412,
          { size: 12, color: colors[i] });
        probe(ctx, a, cursor, (x, y) => {
          const value = stress(x, y);
          return `${names[i]}   ·   x/W ${f3(x)}   ·   y/W ${f3(y)}   ·   ${Number.isFinite(value) ? `σᵥₘ ${value.toFixed(1)} MPa` : '圆孔内部'}`;
        });
      }
      label(ctx, 'MPa', 532, 135, { color: C.muted, size: 10, align: 'center' });
      colorbar(ctx, 517, 151, 11, 204, 0, 300, thermal, [0, 75, 150, 225, 300]);
      dot(ctx, 63, 445, 2.5, C.mint);
      label(ctx, `德洛内三角剖分 · ${plate.triangles.length} 个重心积分点`, 73, 445, { color: C.muted, size: 11 });
      dot(ctx, 316, 445, 2.8, C.gold);
      label(ctx, '孔边应力峰值位置', 327, 445, { color: C.muted, size: 11 });

      card(ctx, 594, 64, 350, 195, '应力集中系数 Kₜ', `当前 · ${names[mode]}`, colors[mode]);
      const bars = area(700, 114, 210, 99, 0, 3.25, 0, 4, true);
      axes(ctx, bars, [0, 1, 2, 3], [], 'Kₜ = 最大环向应力 / 远场拉应力 [–]', '');
      const peaks = [...losses.map(v => 3 * (1 - v)), 3];
      barNames.forEach((name, i) => {
        const y = bars.sy(i + 0.5), color = colors[i] || C.gold;
        label(ctx, name, 609, y, { color: i === mode ? C.text : C.muted, size: 11, max: 84 });
        rounded(ctx, bars.x + 1, y - 6, bars.sx(peaks[i]) - bars.x - 1, 12,
          i === mode ? color : color + 'a0', null, 3);
        label(ctx, f2(peaks[i]), bars.sx(peaks[i]) - 7, y, { color: C.plot, size: 10, weight: 750, align: 'right' });
      });
      probe(ctx, bars, cursor, (_x, y) => {
        const i = clamp(Math.floor(y), 0, 3);
        return `${barNames[i]}   ·   Kₜ ${f3(peaks[i])}   ·   孔边峰值 ${(100 * peaks[i]).toFixed(1)} MPa`;
      });

      card(ctx, 594, 271, 350, 197, '势能泛函 Π(u) 的变化', '线弹性试探路径', colors[mode]);
      const energy = area(646, 344, 264, 81, 0, 100, -1.04, 0);
      const energyAt = (i, n) => {
        const floor = losses[i];
        const error = floor + (1 - floor) * Math.exp(-n / [16, 24, 33][i]);
        return error ** 2 - 1;
      };
      legend(ctx, 646, 312, [[names[0], colors[0]], [names[1], colors[1], [5, 3]], [names[2], colors[2], [2, 3]]]);
      axes(ctx, energy, [0, 25, 50, 75, 100], [-1, -0.5, 0], '迭代步数', 'Π / |Π*| [–]');
      colors.forEach((c, i) => curve(ctx, energy, sample(100, 0, 100, n => energyAt(i, n)),
        c, i === mode ? 2.6 : 1.35, [[], [5, 3], [2, 3]][i]));
      const n = 100 * clock(t);
      dot(ctx, energy.sx(n), energy.sy(energyAt(mode, n)), 3.7, colors[mode], C.plot);
      probe(ctx, energy, cursor, x => `${names[mode]}   ·   迭代 ${Math.round(x)}   ·   Π / |Π*| = ${f3(energyAt(mode, x))}`, x => energyAt(mode, x));
      finish(ctx, cursor, '在基尔施解析解上叠加孔边误差，悬停比较应力、Kₜ 和势能', `a/W = ${f2(radius)}`);
      return [
        { k: '解析解 Kₜ', v: '3.00' },
        { k: `${names[mode]} 示意 Kₜ`, v: f2(peaks[mode]) },
        { k: '孔边峰值', v: (100 * peaks[mode]).toFixed(1) + ' MPa' },
        { k: '三角形重心积分点', v: String(plate.triangles.length) }
      ];
    }
  };

  function porePressure(z, time, cv) {
    let pressure = 0;
    for (let m = 0; m < 22; m++) {
      const q = (m + 0.5) * PI;
      pressure += 2 / q * Math.sin(q * z) * Math.exp(-q * q * cv * time);
    }
    return clamp(pressure, 0, 1);
  }

  let consolidationFit;
  function fitConsolidation(cv, noisePct) {
    if (consolidationFit?.cv === cv && consolidationFit.noisePct === noisePct) return consolidationFit;
    const noise = noisePct / 100;
    const obs = (z, time) => porePressure(z, time, cv) + noise *
      (0.65 * Math.sin(2.5 * PI * z) * Math.sin(17 * time) +
       0.35 * Math.sin(4.5 * PI * z) * Math.cos(29 * time));
    const dz = 1 / 72, dt = 0.016;
    let sxy = 0, sxx = 0, wxy = 0, wxx = 0;
    for (const time of seq(14, 0.06, 0.72)) {
      const projections = [[0, 0], [0, 0]];
      for (let i = 1; i <= 72; i++) {
        const z = i * dz, value = obs(z, time);
        const ut = (obs(z, time + dt) - obs(z, time - dt)) / (2 * dt);
        const uzz = (obs(i === 72 ? z - dz : z + dz, time) - 2 * value + obs(z - dz, time)) / dz ** 2;
        sxy += ut * uzz;
        sxx += uzz * uzz;
        projections.forEach((row, j) => {
          const m = (j + 0.5) * PI, phi = Math.sin(m * z);
          const weight = i === 72 ? dz / 2 : dz;
          row[0] += ut * phi * weight;
          row[1] -= value * m * m * phi * weight;
        });
      }
      for (const [ut, uzz] of projections) {
        wxy += ut * uzz;
        wxx += uzz * uzz;
      }
    }
    consolidationFit = { cv, noisePct, strong: 100 * Math.abs(sxy / sxx / cv - 1),
      weak: 100 * Math.abs(wxy / wxx / cv - 1) };
    return consolidationFit;
  }

  function wakeFlow(phase) {
    const R = 0.5;
    const vortices = [];
    for (let i = -2; i < 13; i++) {
      const travel = (i + phase) * 0.94;
      if (travel < 0 || travel > 11.8) continue;
      const sign = i % 2 ? -1 : 1;
      vortices.push([0.63 + travel, sign * (0.34 + 0.23 * (1 - Math.exp(-travel))), sign * 0.50 *
        (1 - Math.exp(-travel / 0.34)) * Math.exp(-travel / 9)]);
    }
    const velocity = (x, y) => {
      const r2 = x * x + y * y, inv = R * R / r2;
      let baseU = 1 - inv + 2 * inv * y * y / r2, baseV = -2 * inv * x * y / r2;
      const wall = 1 - Math.exp(-4.5 * (Math.sqrt(r2) - R) ** 2);
      const radial = 9 * (Math.sqrt(r2) - R) * (1 - wall) / Math.sqrt(r2);
      for (const [vx, vy, gamma] of vortices) {
        const dx = x - vx, dy = y - vy, q = dx * dx + dy * dy;
        if (q > 25) continue;
        const core = 0.17 ** 2, d = q + core;
        const envelope = Math.exp(-q / 2.5);
        const stream = -0.5 * gamma * Math.log(d) * envelope;
        const grad = -gamma * envelope * (1 / d - Math.log(d) / 2.5);
        baseU += wall * grad * dy + radial * y * stream;
        baseV -= wall * grad * dx + radial * x * stream;
      }
      return [baseU, baseV];
    };
    const pressure = (x, y) => {
      if (Math.hypot(x, y) < R) return NaN;
      const [u, v] = velocity(x, y);
      return 1 - u * u - v * v;
    };
    return { velocity, pressure, R };
  }

  function wakeStreamlines(ctx, a, flow) {
    const step = 0.058;
    clip(ctx, a, () => {
      for (const y0 of [-1.65, -1.32, -1.04, -0.8, -0.59, -0.4, -0.23, -0.09,
        0.09, 0.23, 0.4, 0.59, 0.8, 1.04, 1.32, 1.65]) {
        let x = -1.22, y = y0;
        const pts = [];
        const inside = (x, y) => Math.hypot(x, y) < flow.R + 0.008;
        for (let i = 0; i < 185 && x > -1.25 && x < 6.75 && Math.abs(y) < 1.9; i++) {
          pts.push([a.sx(x), a.sy(y)]);
          if (inside(x, y)) break;
          const [u, v] = flow.velocity(x, y);
          const dt = step / Math.max(0.28, Math.hypot(u, v));
          const midX = x + 0.5 * dt * u, midY = y + 0.5 * dt * v;
          if (inside(midX, midY)) break;
          const [um, vm] = flow.velocity(midX, midY);
          x += dt * um;
          y += dt * vm;
        }
        line(ctx, pts, '#ecfaffad', 1.05);
        for (let i = 31; i + 2 < pts.length; i += 48) arrow(ctx, ...pts[i], ...pts[i + 2], '#f2faffcc', 4);
      }
    });
  }

  const wakeImage = {};
  K.consolidation_causal_pinn = {
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const [cv, epsilon, noisePct] = p, phase = clock(t);
      const cursor = begin(ctx, w, h, inter, '2.4', '因果 PINN · 固结与圆柱尾流', '太沙基固结  /  纳维–斯托克斯方程（混合变量）');
      const { strong, weak } = fitConsolidation(cv, noisePct);
      card(ctx, 16, 64, 443, 196, '一维固结 · 超静孔压等时线', `cᵥ = ${f2(cv)} m²/s`);
      const iso = area(70, 137, 362, 80, 0, 1, 0, 1, true);
      const times = [0.035, 0.15, 0.4, 0.85], colors = [C.gold, C.cyan, C.violet, C.mint];
      legend(ctx, 140, 109, times.map((v, i) => [v.toString() + ' s', colors[i]]));
      axes(ctx, iso, seq(4, 0, 1), [0, 0.5, 1], '超静孔压 u/u₀ [–]', '深度 z/H [–]');
      times.forEach((time, i) => curve(ctx, iso,
        sample(100, 0, 1, z => porePressure(z, time, cv)).map(([z, u]) => [u, z]), colors[i], 1.9));
      probe(ctx, iso, cursor, (_x, z) => `z/H ${f3(z)}   ·   u/u₀（由早到晚） ${times.map(time => f3(porePressure(z, time, cv))).join('  /  ')}`);

      const stages = 12, weights = [], losses = [];
      let cumulative = 0;
      for (let i = 0; i < stages; i++) {
        const tau = (i + 0.5) / stages;
        const local = 0.014 + 0.27 * Math.max(0, tau - 0.86 * phase) ** 1.25 + 0.0014 * noisePct;
        weights.push(Math.exp(-epsilon * cumulative));
        losses.push(local);
        cumulative += local;
      }
      card(ctx, 16, 272, 443, 196, '各时间段的因果权重与损失', `ε = ${epsilon.toFixed(1)}`, C.mint);
      const waterfall = area(70, 340, 362, 85, 0, 1, 0, 1.05);
      legend(ctx, 207, 319, [['因果权重 wᵢ', C.mint], ['局部损失 Lᵢ', C.rose, [4, 3]]]);
      axes(ctx, waterfall, seq(4, 0, 1), [0, 0.5, 1], '归一化时间 t/T [–]', '权重 / 损失 [–]');
      const stepW = waterfall.w / stages;
      for (let i = 0; i < stages; i++) {
        const x = waterfall.sx(i / stages) + 1, py = waterfall.sy(weights[i]);
        ctx.fillStyle = '#77e8bd29';
        ctx.fillRect(x, py, stepW - 2, waterfall.sy(0) - py);
        line(ctx, [[x, py], [x + stepW - 2, py]], C.mint, 2);
        if (i && weights[i] < weights[i - 1]) {
          line(ctx, [[x - 1, waterfall.sy(weights[i - 1])], [x - 1, py]], '#77e8bd8f', 1);
        }
      }
      curve(ctx, waterfall, losses.map((loss, i) => [(i + 0.5) / stages, loss]), C.rose, 1.8, [4, 3]);
      probe(ctx, waterfall, cursor, x => {
        const i = Math.min(stages - 1, Math.floor(x * stages));
        return `时段 ${i + 1}/${stages}   ·   权重 wᵢ = ${f3(weights[i])}   ·   损失 Lᵢ = ${f3(losses[i])}   ·   wᵢ = exp(−ε × 此前各时段的损失之和)`;
      });

      card(ctx, 471, 64, 473, 404, '圆柱绕流 · 压力系数与流线', '混合变量 PINN', C.violet);
      const wake = area(526, 144, 340, 162, -1.25, 6.75, -1.9, 1.9);
      // A two-vortex spacing is one complete shedding cycle.
      const flow = wakeFlow(phase * 2);
      if (wakeImage.phase !== phase) {
        wakeImage.phase = phase;
        wakeImage.ready = false;
      }
      raster(ctx, wake, 176, 84, flow.pressure, -3, 3, balance, wakeImage);
      axes(ctx, wake, [-1, 0, 2, 4, 6], [-1.5, 0, 1.5], '流向 x/D [–]', '横向 y/D [–]', { field: true });
      contours(ctx, wake, 80, 40, flow.pressure, [-2, -0.9, 0, 0.9, 2]);
      wakeStreamlines(ctx, wake, flow);
      dot(ctx, wake.sx(0), wake.sy(0), flow.R * wake.w / 8, C.plot, C.text);
      label(ctx, 'Cₚ [–]', 882, 127, { color: C.muted, size: 10 });
      colorbar(ctx, 882, 144, 11, 162, -3, 3, balance, [-3, -1.5, 0, 1.5, 3]);
      legend(ctx, 526, 110, [['瞬时流线', C.white], ['压力系数等值线', '#f1f7ff95']]);
      probe(ctx, wake, cursor, (x, y) => {
        if (Math.hypot(x, y) < flow.R) return `x/D ${f2(x)}   ·   y/D ${f2(y)}   ·   圆柱内部`;
        const [u, v] = flow.velocity(x, y);
        return `x/D ${f2(x)}   ·   y/D ${f2(y)}   ·   u/U∞ ${f3(u)}   ·   v/U∞ ${f3(v)}   ·   Cₚ ${f3(flow.pressure(x, y))}`;
      });
      rounded(ctx, 494, 355, 427, 94, C.plot, C.edge, 7);
      label(ctx, '混合变量模型  (x, y, t) → (u, v, p, σₓₓ, σₓᵧ, σᵧᵧ)', 507, 374,
        { color: C.violet, size: 12, max: 399, weight: 650 });
      label(ctx, '连续性方程 ∇·u = 0    ·    动量方程 ρDₜu = ∇·σ', 507, 397, { size: 12, max: 399 });
      label(ctx, '尾流示意采用运动学涡列，Cₚ = 1 − |u/U∞|²', 507, 425, { color: C.muted, size: 11, max: 399 });
      finish(ctx, cursor, `固结系数反演相对误差  弱形式 ${weak.toFixed(1)}%   ·   强形式 ${strong.toFixed(1)}%`,
        '悬停查看孔压、权重或流场');
      return [
        { k: '弱形式 cᵥ 误差', v: weak.toFixed(1) + '%' },
        { k: '强形式 cᵥ 误差', v: strong.toFixed(1) + '%' },
        { k: '末时段因果权重', v: f3(weights[stages - 1]) },
        { k: '固结边界', v: '单面排水 · 底面不透水' }
      ];
    }
  };

  const reactionSize = 96;

  function reactionState(key, fhn) {
    const n = reactionSize, n2 = n * n;
    const u = new Float32Array(n2).fill(fhn ? -1.032 : 1);
    const v = new Float32Array(n2).fill(fhn ? -0.415 : 0);
    const centers = [[23, 24], [62, 22], [46, 49], [76, 63], [20, 73], [58, 81]];
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
      if (fhn) {
        // A broken excitation front meets a refractory half-plane and curls at its tip.
        const upper = j < n / 2, band = i > n * 0.39 && i < n * 0.53;
        if (upper && band) u[j * n + i] = 1.7;
        if (!upper && i > n * 0.28 && i < n * 0.60) {
          u[j * n + i] = -1.7;
          v[j * n + i] = 0.46;
        }
        continue;
      }
      for (const [cx, cy] of centers) {
        const x = i - cx, y = j - cy;
        if (Math.hypot(x, y) < 4.5 + 0.9 * Math.sin(1.6 * x - y)) {
          u[j * n + i] = 0.49 + 0.034 * Math.sin(i * 3 + j * 5);
          v[j * n + i] = 0.28 + 0.035 * Math.cos(i * 7 - j * 2);
        }
      }
    }
    return { key, u, v, nextU: new Float32Array(n2), nextV: new Float32Array(n2),
      step: 0, previous: NaN, carry: 0, image: {} };
  }

  function advanceReaction(state, steps, feed, kill, scale, fhn) {
    const n = reactionSize, dt = fhn ? 0.18 : 1, du = (fhn ? 0.9 : 0.16) * scale;
    const dv = (fhn ? 0.18 : 0.08) * scale;
    const { u, v, nextU, nextV } = state;
    for (let s = 0; s < steps; s++) {
      for (let j = 0; j < n; j++) {
        const row = j * n, above = ((j + n - 1) % n) * n, below = ((j + 1) % n) * n;
        for (let i = 0; i < n; i++) {
          const a = row + i, left = row + (i + n - 1) % n, right = row + (i + 1) % n;
          const U = u[a], V = v[a];
          const lapU = u[left] + u[right] + u[above + i] + u[below + i] - 4 * U;
          const lapV = v[left] + v[right] + v[above + i] + v[below + i] - 4 * V;
          if (fhn) {
            nextU[a] = U + dt * (du * lapU + U - U ** 3 / 3 - V + 0.25);
            nextV[a] = V + dt * (dv * lapV + 0.08 * (U + 0.7 - 0.8 * V));
          } else {
            const reaction = U * V * V;
            nextU[a] = clamp(U + dt * (du * lapU - reaction + feed * (1 - U)), 0, 1);
            nextV[a] = clamp(V + dt * (dv * lapV + reaction - (feed + kill) * V), 0, 1);
          }
        }
      }
      u.set(nextU);
      v.set(nextV);
    }
    state.step += steps;
    if (steps) state.image.ready = false;
  }

  function reactionAt(values, x, y) {
    const n = reactionSize;
    const qx = clamp(x - 0.5, 0, n - 1), qy = clamp(y - 0.5, 0, n - 1);
    const i = Math.min(n - 2, Math.floor(qx)), j = Math.min(n - 2, Math.floor(qy));
    const a = j * n + i;
    return mix(mix(values[a], values[a + 1], qx - i),
      mix(values[a + n], values[a + n + 1], qx - i), qy - j);
  }

  function diagramNode(ctx, x, y, w, h, name, detail, accent) {
    rounded(ctx, x, y, w, h, '#1a354d', accent + 'a0', 6);
    label(ctx, name, x + w / 2, y + h / 2 - (detail ? 9 : 0),
      { color: accent, align: 'center', weight: 690, size: 12, max: w - 12 });
    if (detail) label(ctx, detail, x + w / 2, y + h / 2 + 9,
      { color: C.text, align: 'center', size: 11, max: w - 12 });
  }

  K.percnn_reaction_diffusion = {
    _state: null,
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const [feed, kill, scale] = p, fhn = inter.model === 'fhn';
      const key = `${fhn}/${fhn ? '' : feed + '/' + kill}/${scale}`, phase = clock(t);
      const store = this._state || (this._state = new WeakMap()), canvas = ctx.canvas || ctx;
      let state = store.get(canvas);
      let delta = phase - state?.previous;
      if (state?.previous > 0.8 && phase < 0.2) delta += 1;
      if (!state || state.key !== key || delta < -0.005) {
        state = reactionState(key, fhn);
        store.set(canvas, state);
        advanceReaction(state, (fhn ? 96 : 310) + Math.floor(420 * phase), feed, kill, scale, fhn);
      } else {
        state.carry += Math.max(0, delta) * 420;
        const steps = Math.floor(state.carry + 1e-9);
        state.carry -= steps;
        advanceReaction(state, steps, feed, kill, scale, fhn);
      }
      state.previous = phase;

      const model = fhn ? '菲茨休–南云模型' : '格雷–斯科特模型';
      const cursor = begin(ctx, w, h, inter, '2.5', 'PeRCNN · 反应扩散系统', '物理编码循环卷积网络');
      card(ctx, 16, 64, 497, 404, `${model} · ${fhn ? '激发场 U' : '浓度场 V'}`, '周期边界');
      const n = reactionSize;
      const a = area(91, 130, 292, 292, 0, n, 0, n);
      const levels = fhn ? [-2, -1, 0, 1, 2] : [0, 0.1, 0.2, 0.3, 0.4];
      const lo = levels[0], hi = levels[levels.length - 1], stops = fhn ? balance : ocean;
      const value = (x, y) => reactionAt(fhn ? state.u : state.v, x, y);
      raster(ctx, a, n * 2, n * 2, value, lo, hi, stops, state.image);
      axes(ctx, a, seq(4, 0, n), seq(4, 0, n), 'x [网格单位]', 'y [网格单位]', { field: true });
      label(ctx, fhn ? 'U [–]' : 'V [–]', 407, 112, { color: C.muted, size: 11 });
      colorbar(ctx, 408, 130, 13, 292, lo, hi, stops, levels, fhn ? String : v => v.toFixed(1));
      probe(ctx, a, cursor, (x, y) => `网格坐标 (${x.toFixed(1)}, ${y.toFixed(1)})   ·   U = ${f3(reactionAt(state.u, x, y))}   ·   V = ${f3(reactionAt(state.v, x, y))}`);

      card(ctx, 525, 64, 419, 404, 'Π-Block · 逐点乘积与时间推进', '共享卷积核', C.mint);
      diagramNode(ctx, 658, 106, 151, 38, '状态张量  [Uₙ, Vₙ]', '', C.cyan);
      const factors = fhn ? ['A(U) = U', 'B(U) = U', 'C(U) = U'] :
        ['A(U,V) = U', 'B(U,V) = V', 'C(U,V) = V'];
      const branchX = [605, 735, 865];
      line(ctx, [[734, 144], [734, 158], [605, 158], [865, 158]], C.edge, 1.5);
      for (let i = 0; i < 3; i++) {
        arrow(ctx, branchX[i], 158, branchX[i], 176, C.cyan);
        diagramNode(ctx, branchX[i] - 51, 177, 102, 50, '1×1 卷积', factors[i], C.cyan);
        arrow(ctx, branchX[i], 227, i === 1 ? 735 : (i === 0 ? 695 : 775), 255, C.gold);
      }
      diagramNode(ctx, 660, 256, 150, 49, 'Π  逐点相乘', fhn ? 'U ⊙ U ⊙ U = U³' : 'U ⊙ V ⊙ V = UV²', C.gold);
      arrow(ctx, 735, 305, 735, 333, C.gold);
      diagramNode(ctx, 548, 334, 149, 51, '固定 3×3 拉普拉斯核', 'D · ∇²[U, V]', C.mint);
      diagramNode(ctx, 724, 334, 196, 51, 'R = 反应项 + 扩散项',
        fhn ? 'U 的反应项  U − U³/3 − V + I' : 'U 的反应项  −UV² + F(1 − U)', C.violet);
      arrow(ctx, 698, 360, 723, 360, C.mint);
      arrow(ctx, 821, 385, 821, 409, C.violet);
      line(ctx, [[658, 124], [541, 124], [541, 430], [638, 430]], '#6de2ff91', 1.2, [5, 4]);
      arrow(ctx, 622, 430, 638, 430, C.cyan);
      diagramNode(ctx, 639, 410, 279, 40, '残差更新  qₙ₊₁ = qₙ + Δt · R(qₙ)', '', C.cyan);
      finish(ctx, cursor, `${model} · ${n} × ${n} 网格 · 步数 ${state.step} · ${fhn ? '三次激发与线性恢复' : '双组分自催化反应'}`, '悬停查看 U 和 V');
      const values = fhn ? state.u : state.v;
      const mean = values.reduce((sum, value) => sum + value / values.length, 0);
      return [
        { k: '反应扩散模型', v: model },
        { k: '累计步数', v: String(state.step) },
        { k: fhn ? '平均激发 Ū' : '平均浓度 V̄', v: f3(mean) },
        { k: fhn ? 'Π-Block 多项式' : '进料率 F / 衰减率 k', v: fhn ? 'U³' : `${f3(feed)} / ${f3(kill)}` }
      ];
    }
  };

  const beam = { elements: 32, sensors: 9, points: seq(120, 0, 1), cache: null, factor: null };
  const beamKnot = [0.0694318442, 0.3300094782, 0.6699905218, 0.9305681558];
  const beamWeight = [0.1739274226, 0.3260725774, 0.3260725774, 0.1739274226];

  function shapeBeam(s, h) {
    const s2 = s * s, s3 = s2 * s;
    return [1 - 3 * s2 + 2 * s3, h * (s - 2 * s2 + s3), 3 * s2 - 2 * s3, h * (s3 - s2)];
  }

  function assembleBeam() {
    const n = beam.elements, h = 1 / n, d = 2 * n;
    const local = [
      [12, 6 * h, -12, 6 * h],
      [6 * h, 4 * h * h, -6 * h, 2 * h * h],
      [-12, -6 * h, 12, -6 * h],
      [6 * h, 2 * h * h, -6 * h, 4 * h * h]
    ];
    const indices = Array.from({ length: n }, (_, e) =>
      [2 * e, 2 * e + 1, 2 * e + 2, 2 * e + 3].map(i => i === 0 || i === d ? -1 : i < d ? i - 1 : d - 1));
    const L = Array.from({ length: d }, () => new Float64Array(d));
    indices.forEach(id => {
      for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) {
        if (id[i] >= 0 && id[j] >= 0) L[id[i]][id[j]] += local[i][j] / h ** 3;
      }
    });
    for (let i = 0; i < d; i++) for (let j = Math.max(0, i - 3); j <= i; j++) {
      let sum = L[i][j];
      for (let k = Math.max(0, i - 3); k < j; k++) sum -= L[i][k] * L[j][k];
      L[i][j] = i === j ? Math.sqrt(sum) : sum / L[j][j];
    }
    const gauss = indices.map((id, e) => beamKnot.map((s, k) => ({
      id, basis: shapeBeam(s, h), x: (e + s) * h, weight: h * beamWeight[k]
    })));
    const queries = beam.points.map(y => {
      const q = y * n, e = Math.min(n - 1, Math.floor(q));
      return { id: indices[e], basis: shapeBeam(q - e, h) };
    });
    return { L, gauss, queries };
  }

  function solveBeam(load, factor) {
    const { L, gauss, queries } = factor, d = L.length;
    const u = new Float64Array(d);
    for (const element of gauss) for (const { id, basis, x, weight } of element) {
      const q = weight * load(x);
      for (let i = 0; i < 4; i++) if (id[i] >= 0) u[id[i]] += q * basis[i];
    }
    for (let i = 0; i < d; i++) {
      for (let j = Math.max(0, i - 3); j < i; j++) u[i] -= L[i][j] * u[j];
      u[i] /= L[i][i];
    }
    for (let i = d - 1; i >= 0; i--) {
      for (let j = i + 1; j < Math.min(d, i + 4); j++) u[i] -= L[j][i] * u[j];
      u[i] /= L[i][i];
    }
    return queries.map(({ id, basis }) => {
      let deflection = 0;
      for (let i = 0; i < 4; i++) if (id[i] >= 0) deflection += basis[i] * u[id[i]];
      return 1e3 * deflection;
    });
  }

  function beamData(amplitudes) {
    const key = amplitudes.join('/');
    if (beam.cache?.key === key) return beam.cache;
    const load = x => amplitudes[0] * Math.sin(PI * x) + amplitudes[1] * Math.sin(2 * PI * x) +
      amplitudes[2] * Math.sin(3 * PI * x);
    const sensorX = seq(beam.sensors - 1, 1 / (beam.sensors + 1), beam.sensors / (beam.sensors + 1));
    const trig = x => [Math.sin(PI * x), Math.sin(2 * PI * x), Math.sin(3 * PI * x)];
    const sensorBasis = sensorX.map(trig), trunk = beam.points.map(trig);
    const branch = () => {
      const weights = [0, 0, 0];
      sensorX.forEach((x, i) => {
        const q = load(x);
        for (let j = 0; j < 3; j++) weights[j] += q * sensorBasis[i][j];
      });
      return weights.map((a, j) => 2e3 * a / ((beam.sensors + 1) * ((j + 1) * PI) ** 4));
    };
    const inner = (b, v) => b[0] * v[0] + b[1] * v[1] + b[2] * v[2];
    const operator = () => {
      const b = branch();
      return trunk.map(v => inner(b, v));
    };
    const factor = beam.factor || (beam.factor = assembleBeam());
    const fem = () => solveBeam(load, factor);
    const b = branch(), prediction = operator(), reference = fem();
    const error = Math.sqrt(prediction.reduce((s, v, i) => s + (v - reference[i]) ** 2 / prediction.length, 0));

    // Same 121 query points, with fixed sensor/trunk grids and the FEM factorization reused.
    let speed = null;
    if (typeof performance !== 'undefined') {
      const timed = (fn, n) => {
        const start = performance.now();
        for (let i = 0; i < n; i++) fn();
        return (performance.now() - start) / n;
      };
      timed(operator, 80);
      timed(fem, 40);
      const op = Math.min(...[1, 2, 3].map(() => timed(operator, 600)));
      const fe = Math.min(...[1, 2, 3].map(() => timed(fem, 140)));
      if (op > 0 && fe > 0) speed = fe / op;
    }
    beam.cache = { key, load, sensorX, b, prediction, reference, error, speed, predict: y => inner(b, trig(y)) };
    return beam.cache;
  }

  K.deeponet_operator = {
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const { load, sensorX, b, prediction, reference, error, speed, predict } = beamData(p);
      const cursor = begin(ctx, w, h, inter, '2.6', 'DeepONet · 从分布载荷到梁挠度', '欧拉–伯努利简支梁  ·  EI = 1 N·m²');
      card(ctx, 16, 64, 928, 163, '分支网络与主干网络 · 输出向量内积', '三模态线性算子');
      const rows = [
        [105, '输入载荷 u(x)', '9 个载荷采样点', '分支网络 Branch', '编码 [u(x₁), …, u(xₘ)]', 'b(u) ∈ ℝ³', '模态幅值 × 柔度', C.cyan],
        [165, '查询坐标 y [m]', '梁上任意位置', '主干网络 Trunk', 'sin(kπy/L)', 't(y) ∈ ℝ³', '基函数取值', C.violet]
      ];
      for (const [y, input, sampleText, net, encoding, vector, vectorText, col] of rows) {
        diagramNode(ctx, 34, y, 151, 42, input, sampleText, col);
        arrow(ctx, 186, y + 21, 215, y + 21, col);
        diagramNode(ctx, 216, y, 182, 42, net, encoding, col);
        arrow(ctx, 400, y + 21, 430, y + 21, col);
        diagramNode(ctx, 431, y, 149, 42, vector, vectorText, col);
        line(ctx, [[581, y + 21], [609, y + 21], [609, 156]], col, 1.3);
      }
      arrow(ctx, 609, 156, 632, 156, C.gold);
      diagramNode(ctx, 633, 131, 143, 50, '向量内积', 'Σₖ bₖ(u) tₖ(y)', C.gold);
      arrow(ctx, 778, 156, 803, 156, C.gold);
      diagramNode(ctx, 804, 131, 122, 50, '算子输出', 'G(u)(y) [mm]', C.mint);

      card(ctx, 16, 239, 377, 229, '分支网络输入 · 载荷采样', '9 个传感器', C.cyan);
      const loadTop = Math.max(1, Math.ceil(Math.max(...sample(120, 0, 1, load).map(([, v]) => Math.abs(v)))));
      const a = area(68, 315, 297, 103, 0, 1, -loadTop, loadTop);
      legend(ctx, 179, 288, [['载荷', C.cyan], ['传感器', C.rose]]);
      axes(ctx, a, seq(4, 0, 1), [-loadTop, 0, loadTop], '传感器位置 x [m]', '分布载荷 u(x) [N/m]');
      curve(ctx, a, sample(120, 0, 1, load), C.cyan, 2.3);
      sensorX.forEach(x => dot(ctx, a.sx(x), a.sy(load(x)), 3.9, C.rose, C.plot));
      probe(ctx, a, cursor, x => `x ${f3(x)} m   ·   载荷 u(x) = ${f3(load(x))} N/m`, load);

      card(ctx, 405, 239, 539, 229, '算子预测与埃尔米特梁单元解对比', '', C.mint);
      rounded(ctx, 755, 249, 172, 22, '#214b46', '#427369', 5);
      const speedText = speed === null ? '计时分辨率不足' : `耗时比 FEM / 算子  ${speed.toFixed(1)}×`;
      label(ctx, speedText, 841, 260, { color: C.mint, size: 11, weight: 720, align: 'center', max: 162 });
      const extent = Math.max(0.5, Math.ceil(Math.max(...prediction.map(Math.abs)) * 1.14 * 2) / 2);
      const y0 = Math.min(...prediction) < -0.015 * extent ? -extent : -0.14 * extent;
      const y1 = Math.max(...prediction) > 0.015 * extent ? extent : 0.14 * extent;
      const a2 = area(461, 315, 456, 103, 0, 1, y0, y1);
      legend(ctx, 572, 288, [['模态算子', C.mint], ['FEM 参考解 · 32 个单元', C.gold, [4, 3]]]);
      const ticks = [y0, 0, y1].filter(v => v === 0 || Math.abs(a2.sy(v) - a2.sy(0)) >= 16);
      axes(ctx, a2, seq(4, 0, 1), ticks, '查询坐标 y [m]', '挠度 G(u)(y) [mm]',
        { yFmt: v => Number(v.toFixed(2)).toString() });
      curve(ctx, a2, beam.points.map((y, i) => [y, prediction[i]]), C.mint, 3.1);
      curve(ctx, a2, beam.points.map((y, i) => [y, reference[i]]), C.gold, 1.65, [4, 4]);
      for (let i = 0; i < beam.points.length; i += 15) dot(ctx, a2.sx(beam.points[i]), a2.sy(reference[i]), 2.6, C.gold, C.plot);
      probe(ctx, a2, cursor, y => {
        const q = 120 * y, i = Math.min(119, Math.floor(q));
        const val = mix(reference[i], reference[i + 1], q - i);
        return `y = ${f3(y)} m   ·   算子预测挠度 ${predict(y).toFixed(5)} mm   ·   FEM 插值 ${val.toFixed(5)} mm`;
      }, predict);
      finish(ctx, cursor, `分支网络系数 [mm]  ${b.map(signed).join('  /  ')}   ·   均方根误差 ${error.toExponential(2)} mm`,
        '本机计时 · 121 个查询点');
      return [
        { k: '分支网络采样点数', v: String(sensorX.length) },
        { k: '峰值挠度', v: f3(Math.max(...prediction.map(Math.abs))) + ' mm' },
        { k: '算子与 FEM 的均方根误差', v: error.toExponential(2) + ' mm' },
        { k: '耗时比（FEM / 算子）', v: speed === null ? '—' : speed.toFixed(1) + '×' }
      ];
    }
  };

  const gateAxes = { H: [Math.SQRT1_2, 0, Math.SQRT1_2], X: [1, 0, 0], Y: [0, 1, 0], Z: [0, 0, 1] };
  const qubit = (theta, phi) => [Math.cos(theta / 2), 0,
    Math.sin(theta / 2) * Math.cos(phi), Math.sin(theta / 2) * Math.sin(phi)];
  const bloch = ([ar, ai, br, bi]) => [
    2 * (ar * br + ai * bi), 2 * (ar * bi - ai * br), ar * ar + ai * ai - br * br - bi * bi
  ];
  const actionGate = {
    H: ([ar, ai, br, bi]) => [(ar + br) * Math.SQRT1_2, (ai + bi) * Math.SQRT1_2,
      (ar - br) * Math.SQRT1_2, (ai - bi) * Math.SQRT1_2],
    X: ([ar, ai, br, bi]) => [br, bi, ar, ai],
    Y: ([ar, ai, br, bi]) => [bi, -br, -ai, ar],
    Z: ([ar, ai, br, bi]) => [ar, ai, -br, -bi],
    reset: () => [1, 0, 0, 0]
  };

  function rotate3(v, n, angle) {
    const [x, y, z] = v, [a, b, c] = n;
    const parallel = x * a + y * b + z * c;
    const cross = [b * z - c * y, c * x - a * z, a * y - b * x];
    return v.map((q, i) => q * Math.cos(angle) + cross[i] * Math.sin(angle) +
      n[i] * parallel * (1 - Math.cos(angle)));
  }

  function spherePath(ctx, points, color, width = 1, ghost = '#6f98bd53') {
    for (const back of [true, false]) {
      ctx.beginPath();
      for (let i = 1; i < points.length; i++) {
        let a = points[i - 1], b = points[i];
        if ((a[2] < 0) !== (b[2] < 0)) {
          const f = a[2] / (a[2] - b[2]);
          const middle = [mix(a[0], b[0], f), mix(a[1], b[1], f), 0];
          if ((a[2] < 0) === back) b = middle;
          else a = middle;
        } else if ((a[2] + b[2] < 0) !== back) continue;
        ctx.moveTo(a[0], a[1]);
        ctx.lineTo(b[0], b[1]);
      }
      ctx.strokeStyle = back ? ghost : color;
      ctx.lineWidth = back ? 0.9 * width : width;
      ctx.setLineDash(back ? [2, 3] : []);
      ctx.stroke();
    }
    ctx.setLineDash([]);
  }

  function stateArc(theta, phi) {
    return seq(44, 0, theta).map(a => [Math.sin(a) * Math.cos(phi), Math.sin(a) * Math.sin(phi), Math.cos(a)]);
  }

  K.codex_quantum_bloch = {
    _state: null,
    draw(ctx, w, h, p, t, inter) {
      inter = inter || {};
      const [thetaDeg, phiDeg, slitPhase] = p;
      const inputKey = thetaDeg + '/' + phiDeg, inputTheta = thetaDeg * PI / 180, inputPhi = phiDeg * PI / 180;
      const store = this._state || (this._state = new WeakMap()), canvas = ctx.canvas || ctx;
      let state = store.get(canvas);
      if (!state) {
        state = { key: null, action: null, actionId: null };
        store.set(canvas, state);
      }
      if (state.key !== inputKey) {
        state.key = inputKey;
        state.amplitudes = qubit(inputTheta, inputPhi);
        state.arc = stateArc(inputTheta, inputPhi);
        state.name = '滑块制备初态';
      }
      const gate = inter.action;
      if (Object.hasOwn(actionGate, gate) && (gate !== state.action || inter.actionId !== state.actionId)) {
        const before = bloch(state.amplitudes);
        const updated = actionGate[gate](state.amplitudes);
        const norm = Math.hypot(...updated);
        state.amplitudes = updated.map(v => v / norm);
        state.arc = gate === 'reset' ? [] : seq(56, 0, PI).map(a => rotate3(before, gateAxes[gate], a));
        state.name = gate === 'reset' ? '重置至 |0⟩' : gate + ' 门';
      }
      state.action = gate;
      state.actionId = inter.actionId;
      const vector = bloch(state.amplitudes), [ar, ai, br, bi] = state.amplitudes;
      const p0 = clamp(ar * ar + ai * ai, 0, 1), p1 = clamp(br * br + bi * bi, 0, 1);
      const theta = Math.acos(clamp(vector[2], -1, 1));
      const phi = Math.hypot(vector[0], vector[1]) < 1e-10 ? 0 : (Math.atan2(vector[1], vector[0]) + TAU) % TAU;
      const yaw = (Number.isFinite(inter.rotYaw) ? inter.rotYaw : 0) - 0.57;
      const pitch = clamp((Number.isFinite(inter.rotPitch) ? inter.rotPitch : 0) + 0.28, -1.35, 1.35);
      const cursor = begin(ctx, w, h, inter, '2.7', 'Bloch 球、量子门与科研闭环', '单量子比特纯态  /  双缝干涉');
      card(ctx, 16, 64, 456, 330, '量子态与旋转轨迹', state.name, C.gold);
      const cx = 244, cy = 225, r = 107;
      const project = ([x, y, z]) => {
        const side = Math.cos(yaw) * x - Math.sin(yaw) * y;
        const forward = Math.sin(yaw) * x + Math.cos(yaw) * y;
        return [cx + r * side, cy - r * (Math.cos(pitch) * z - Math.sin(pitch) * forward),
          Math.cos(pitch) * forward + Math.sin(pitch) * z];
      };
      const glow = ctx.createRadialGradient(cx - 37, cy - 57, 7, cx, cy, r);
      glow.addColorStop(0, '#24445f');
      glow.addColorStop(0.78, '#11243a');
      glow.addColorStop(1, '#102035');
      dot(ctx, cx, cy, r, glow, '#6490b4');
      for (const lat of [-PI / 3, -PI / 6, 0, PI / 6, PI / 3]) {
        spherePath(ctx, seq(96, 0, TAU).map(a => project([
          Math.cos(lat) * Math.cos(a), Math.cos(lat) * Math.sin(a), Math.sin(lat)])),
        lat === 0 ? '#6f9fbe' : '#537b9b', lat === 0 ? 1.2 : 0.75);
      }
      for (const lon of seq(5, 0, 5 * PI / 6)) {
        spherePath(ctx, seq(96, 0, TAU).map(a => project([
          Math.sin(a) * Math.cos(lon), Math.sin(a) * Math.sin(lon), Math.cos(a)])), '#537b9b', 0.75);
      }
      const directions = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
      const axisColors = [C.rose, C.mint, C.cyan];
      directions.forEach((v, j) => {
        const a = project(v.map(q => -1.06 * q)), b = project(v.map(q => 1.06 * q));
        line(ctx, [[a[0], a[1]], [b[0], b[1]]], axisColors[j] + '86', 1.05, [4, 4]);
        const endpoint = project(v);
        dot(ctx, endpoint[0], endpoint[1], 3, axisColors[j], C.plot);
      });
      if (state.arc.length) spherePath(ctx, state.arc.map(project), C.violet, 2.65, '#c7aaff9d');
      const tip = project(vector);
      if (tip[2] < 0) line(ctx, [[cx, cy], [tip[0], tip[1]]], C.gold, 2, [4, 3]);
      else arrow(ctx, cx, cy, tip[0], tip[1], C.gold, 8);
      dot(ctx, cx, cy, 2.7, C.text);
      dot(ctx, tip[0], tip[1], 5.5, tip[2] >= 0 ? C.gold : C.plot, C.gold);
      label(ctx, 'X', 52, 148, { color: C.rose, weight: 750 });
      label(ctx, 'Y', 52, 172, { color: C.mint, weight: 750 });
      label(ctx, 'Z', 52, 196, { color: C.cyan, weight: 750 });
      label(ctx, '|0⟩ / |1⟩', 67, 196, { color: C.muted, size: 10 });
      line(ctx, [[367, 147], [382, 147]], C.gold, 2.2);
      label(ctx, '|ψ⟩', 388, 147, { color: C.muted, size: 11 });
      line(ctx, [[367, 172], [382, 172]], C.violet, 2.2);
      label(ctx, '轨迹', 388, 172, { color: C.muted, size: 11 });
      const sphereBox = { x: cx - r, y: cy - r, w: 2 * r, h: 2 * r };
      if (cursor.x >= sphereBox.x && cursor.x <= sphereBox.x + sphereBox.w &&
        (Number.isNaN(cursor.y) || Math.hypot(cursor.x - cx, cursor.y - cy) <= r)) {
        const py = Number.isNaN(cursor.y) ? tip[1] : cursor.y;
        ctx.save();
        ctx.beginPath();
        ctx.arc(cx, cy, r, 0, TAU);
        ctx.clip();
        line(ctx, [[cursor.x, cy - r], [cursor.x, cy + r]], '#f4fbffb0', 1, [4, 3]);
        line(ctx, [[cx - r, py], [cx + r, py]], '#f4fbffb0', 1, [4, 3]);
        ctx.restore();
        cursor.note = `期望值   ⟨X⟩ ${signed(vector[0])}   ·   ⟨Y⟩ ${signed(vector[1])}   ·   ⟨Z⟩ ${signed(vector[2])}`;
      }
      label(ctx, '拖动旋转视角', 34, 350, { color: C.muted, size: 11 });
      label(ctx, '量子门  H  ·  X  ·  Y  ·  Z    |    重置至 |0⟩', 453, 350, { color: C.muted, size: 11, align: 'right' });
      label(ctx, `θ ${(theta * 180 / PI).toFixed(1)}°   ·   φ ${(phi * 180 / PI).toFixed(1)}°`,
        34, 374, { color: C.text, size: 12 });
      label(ctx, '|ψ⟩ = cos(θ/2)|0⟩ + e^(iφ) sin(θ/2)|1⟩', 453, 374,
        { color: C.text, size: 12, align: 'right', max: 251 });

      card(ctx, 484, 64, 460, 159, 'Z 基测量概率', 'Born 规则', C.mint);
      const hist = area(548, 107, 363, 67, 0, 1, 0, 2, true);
      axes(ctx, hist, seq(4, 0, 1), [], '测量概率 P [%]', '', { xFmt: v => String(Math.round(v * 100)) });
      [p0, p1].forEach((p, i) => {
        const y = hist.sy(i + 0.5), col = i ? C.violet : C.mint;
        label(ctx, i ? '|1⟩' : '|0⟩', 511, y, { color: col, size: 13, weight: 730 });
        if (p > 0.003) rounded(ctx, hist.x + 1, y - 8, hist.sx(p) - hist.x - 1, 16, col, null, 3);
        const inside = p > 0.8;
        label(ctx, (100 * p).toFixed(1) + '%', hist.sx(p) + (inside ? -7 : 7), y,
          { color: inside ? C.plot : C.text, size: 11, weight: 680, align: inside ? 'right' : 'left' });
      });
      probe(ctx, hist, cursor, (_p, y) => y < 1 ? `P(|0⟩) = ${(p0 * 100).toFixed(2)}%   ·   |α|² = ${f3(p0)}` :
        `P(|1⟩) = ${(p1 * 100).toFixed(2)}%   ·   |β|² = ${f3(p1)}`);

      card(ctx, 484, 234, 460, 160, '双缝干涉 · 屏上条纹', `Δ = ${f2(slitPhase)} rad`, C.cyan);
      const a = area(548, 299, 363, 54, -5, 5, 0, 1.04);
      const coherent = x => Math.exp(-0.14 * x * x) * Math.cos(1.85 * x + slitPhase / 2) ** 2;
      const incoherent = x => 0.5 * Math.exp(-0.14 * x * x);
      legend(ctx, 678, 278, [['相干', C.cyan], ['非相干', C.gold, [4, 3]]]);
      axes(ctx, a, [-5, -2.5, 0, 2.5, 5], [0, 0.5, 1], '归一化屏坐标 x [–]', '相对强度 I/I₀ [–]');
      curve(ctx, a, sample(200, -5, 5, coherent), C.cyan, 2.1);
      curve(ctx, a, sample(200, -5, 5, incoherent), C.gold, 1.4, [4, 3]);
      probe(ctx, a, cursor, x => `屏坐标 ${f3(x)}   ·   相干强度 ${f3(coherent(x))}   ·   非相干强度 ${f3(incoherent(x))}`, coherent);

      card(ctx, 16, 405, 928, 63, 'Codex 科研闭环', '', C.violet);
      const stages = [['文献', '提取假设'], ['代码', '编写算例'], ['求解', '记录参数'], ['验证', '核对误差'], ['论文', '报告结果']];
      const path = [214, 360, 506, 652, 798];
      stages.forEach(([name, detail], i) => {
        diagramNode(ctx, path[i], 412, 118, 43, name, detail, i === 3 ? C.gold : C.violet);
        if (i) arrow(ctx, path[i - 1] + 119, 434, path[i] - 2, 434, C.muted);
      });
      line(ctx, [[857, 455], [857, 462], [273, 462]], '#c7aaff85', 1);
      arrow(ctx, 273, 462, 273, 455, C.violet, 4);
      finish(ctx, cursor, `概率幅  α = ${f3(Math.cos(theta / 2))}   ·   β = ${signed(Math.sin(theta / 2) * Math.cos(phi))} ${signed(Math.sin(theta / 2) * Math.sin(phi))} i`,
        '已略去全局相位');
      return [
        { k: '极角 θ / 方位角 φ', v: `${(theta * 180 / PI).toFixed(1)}° / ${(phi * 180 / PI).toFixed(1)}°` },
        { k: 'P(|0⟩)', v: (p0 * 100).toFixed(1) + '%' },
        { k: 'P(|1⟩)', v: (p1 * 100).toFixed(1) + '%' },
        { k: '最近操作', v: state.name }
      ];
    }
  };
})();
