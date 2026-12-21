"use strict";

const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)");

function resizeCanvas(canvas, context) {
  const { width, height } = canvas.getBoundingClientRect();
  const ratio = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = Math.round(width * ratio);
  canvas.height = Math.round(height * ratio);
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  return { width, height };
}

function startBackdrop(canvas) {
  if (!canvas) return;
  const ctx = canvas.getContext("2d");
  if (!ctx) return;
  const hero = canvas.parentElement;
  const pointer = { x: -1000, y: -1000, active: false };
  const spacing = 26;
  const radius = 120;
  const maxPush = 14;
  let size = { width: 0, height: 0 };
  let dots = [];
  let frame;
  let visible = true;

  function buildGrid() {
    dots = [];
    for (let y = 14; y < size.height + spacing; y += spacing) {
      for (let x = 14; x < size.width + spacing; x += spacing) {
        dots.push({ ox: x, oy: y, x, y, vx: 0, vy: 0, glow: 0 });
      }
    }
  }

  function step(time) {
    const { width, height } = size;
    const t = reducedMotion.matches ? 0 : time / 1000;
    let moving = false;

    ctx.clearRect(0, 0, width, height);

    if (pointer.active) {
      const aura = ctx.createRadialGradient(pointer.x, pointer.y, 0, pointer.x, pointer.y, radius * 1.15);
      aura.addColorStop(0, "rgba(111, 86, 232, 0.10)");
      aura.addColorStop(1, "rgba(111, 86, 232, 0)");
      ctx.fillStyle = aura;
      ctx.fillRect(0, 0, width, height);
    }

    const active = [];
    ctx.fillStyle = "rgba(85, 69, 166, 0.36)";
    ctx.beginPath();
    for (const d of dots) {
      const waveX = reducedMotion.matches ? 0 : Math.sin(d.oy * 0.022 + t * 0.55) * 1.0;
      const waveY = reducedMotion.matches ? 0 : Math.cos(d.ox * 0.018 + d.oy * 0.02 - t * 0.6) * 1.2;
      let tx = d.ox + waveX;
      let ty = d.oy + waveY;
      let targetGlow = 0;

      if (pointer.active) {
        const dx = d.ox - pointer.x;
        const dy = d.oy - pointer.y;
        const dist = Math.hypot(dx, dy);
        if (dist < radius) {
          const strength = 1 - dist / radius;
          const eased = strength * strength * (3 - 2 * strength);
          const push = eased * maxPush;
          const inv = 1 / (dist || 1);
          tx += dx * inv * push;
          ty += dy * inv * push;
          targetGlow = eased;
        }
      }

      d.vx = (d.vx + (tx - d.x) * 0.16) * 0.72;
      d.vy = (d.vy + (ty - d.y) * 0.16) * 0.72;
      d.x += d.vx;
      d.y += d.vy;
      d.glow += (targetGlow - d.glow) * 0.22;

      if (Math.abs(d.vx) + Math.abs(d.vy) > 0.04 || Math.abs(tx - d.x) + Math.abs(ty - d.y) > 0.08 || d.glow > 0.02) {
        moving = true;
      }

      if (d.glow > 0.04) {
        active.push(d);
      } else {
        ctx.moveTo(d.x + 1.75, d.y);
        ctx.arc(d.x, d.y, 1.75, 0, Math.PI * 2);
      }
    }
    ctx.fill();

    for (const d of active) {
      const r = 1.75 + d.glow * 1.65;
      const a = (0.36 + d.glow * 0.56).toFixed(3);
      ctx.fillStyle = `rgba(111, 86, 232, ${a})`;
      ctx.beginPath();
      ctx.arc(d.x, d.y, r, 0, Math.PI * 2);
      ctx.fill();
    }

    for (let band = 0; band < 3; band++) {
      ctx.beginPath();
      ctx.moveTo(0, height);
      for (let x = 0; x <= width + 15; x += 15) {
        const y = height * (0.9 - band * 0.08) + Math.sin(x * 0.005 + band * 0.73 + t * 0.28) * 33;
        ctx.lineTo(x, y);
      }
      ctx.lineTo(width + 15, height);
      ctx.fillStyle = "rgba(139, 121, 192, 0.08)";
      ctx.fill();
    }

    return moving;
  }

  function animate(time) {
    frame = undefined;
    const moving = step(time);
    if (visible && (!reducedMotion.matches || moving || pointer.active)) {
      frame = requestAnimationFrame(animate);
    }
  }

  function wake() {
    if (frame === undefined && visible) {
      frame = requestAnimationFrame(animate);
    }
  }

  function update() {
    cancelAnimationFrame(frame);
    frame = undefined;
    if (!visible) return;
    if (reducedMotion.matches && !pointer.active) {
      step(0);
    } else {
      wake();
    }
  }

  function onPointer(event) {
    if (event.pointerType === "touch") return;
    const rect = canvas.getBoundingClientRect();
    const x = event.clientX - rect.left;
    const y = event.clientY - rect.top;
    if (x >= -radius && x <= rect.width + radius && y >= -radius && y <= rect.height + radius) {
      pointer.x = x;
      pointer.y = y;
      pointer.active = true;
      wake();
    } else if (pointer.active) {
      pointer.active = false;
      pointer.x = pointer.y = -1000;
      wake();
    }
  }

  window.addEventListener("pointermove", onPointer, { passive: true });
  document.addEventListener("pointerleave", () => {
    pointer.active = false;
    pointer.x = pointer.y = -1000;
    wake();
  });
  size = resizeCanvas(canvas, ctx);
  buildGrid();
  new ResizeObserver(() => {
    size = resizeCanvas(canvas, ctx);
    buildGrid();
    update();
  }).observe(hero);
  new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting;
    update();
  }).observe(hero);
  reducedMotion.addEventListener("change", update);
  update();
}

function makeToolpathRenderer(canvas, ctx, layers) {
  function project(x, y, z) {
    return [x * .88 - y * .47, x * .26 + y * .39 - z * .86];
  }

  function pointInLoops(px, py, loops) {
    let inside = false;
    for (const pts of loops) {
      const n = pts.length;
      for (let i = 0, j = n - 2; i < n; j = i, i += 2) {
        const xi = pts[i], yi = pts[i + 1];
        const xj = pts[j], yj = pts[j + 1];
        if (((yi > py) !== (yj > py)) && (px < ((xj - xi) * (py - yi)) / (yj - yi) + xi)) {
          inside = !inside;
        }
      }
    }
    return inside;
  }

  function insideWithInset(px, py, loops, inset) {
    return (
      pointInLoops(px, py, loops) &&
      pointInLoops(px + inset, py, loops) &&
      pointInLoops(px - inset, py, loops) &&
      pointInLoops(px, py + inset, loops) &&
      pointInLoops(px, py - inset, loops)
    );
  }

  const gyroidK = (2 * Math.PI) / 9.2;
  const gridStep = 0.9;
  const wallInset = 0.55;
  function gyroidVal(x, y, z) {
    return (
      Math.sin(gyroidK * x) * Math.cos(gyroidK * y) +
      Math.sin(gyroidK * y) * Math.cos(gyroidK * z) +
      Math.sin(gyroidK * z) * Math.cos(gyroidK * x)
    );
  }

  const infillCache = new Map();
  function getInfillPath(index) {
    if (infillCache.has(index)) return infillCache.get(index);
    const { z, paths: loops } = layers[index];
    const result = new Path2D();

    let lMinX = Infinity, lMinY = Infinity, lMaxX = -Infinity, lMaxY = -Infinity;
    for (const pts of loops) {
      for (let i = 0; i < pts.length; i += 2) {
        if (pts[i] < lMinX) lMinX = pts[i];
        if (pts[i] > lMaxX) lMaxX = pts[i];
        if (pts[i + 1] < lMinY) lMinY = pts[i + 1];
        if (pts[i + 1] > lMaxY) lMaxY = pts[i + 1];
      }
    }
    if (lMaxX - lMinX < 2 || lMaxY - lMinY < 2) {
      infillCache.set(index, result);
      return result;
    }

    if (z <= 0.72) {
      // Bottom solid layers: crisp diagonal monotonic lines
      const step = 0.85;
      const start = lMinX + lMinY;
      const end = lMaxX + lMaxY;
      const dir = index % 2 === 0;
      for (let d = start; d <= end; d += step) {
        let drawing = false;
        for (let x = lMinX; x <= lMaxX; x += 0.6) {
          const y = dir ? d - x : x - (d - (lMinY + lMaxY));
          if (y < lMinY || y > lMaxY) { drawing = false; continue; }
          if (insideWithInset(x, y, loops, wallInset)) {
            const [px, py] = project(x, y, z);
            if (!drawing) { result.moveTo(px, py); drawing = true; }
            else result.lineTo(px, py);
          } else {
            drawing = false;
          }
        }
      }
      infillCache.set(index, result);
      return result;
    }

    // True 3D gyroid slice via marching squares on f(x,y,z) = 0
    const nx = Math.ceil((lMaxX - lMinX) / gridStep) + 1;
    const ny = Math.ceil((lMaxY - lMinY) / gridStep) + 1;
    const field = new Float32Array(nx * ny);
    for (let iy = 0; iy < ny; iy++) {
      const y = lMinY + iy * gridStep;
      const row = iy * nx;
      for (let ix = 0; ix < nx; ix++) {
        field[row + ix] = gyroidVal(lMinX + ix * gridStep, y, z);
      }
    }

    function interp(x1, y1, v1, x2, y2, v2) {
      const denom = v2 - v1;
      const t = denom === 0 ? 0.5 : -v1 / denom;
      return [x1 + (x2 - x1) * t, y1 + (y2 - y1) * t];
    }

    function addSeg(a, b) {
      const mx = (a[0] + b[0]) * 0.5;
      const my = (a[1] + b[1]) * 0.5;
      if (!insideWithInset(mx, my, loops, wallInset)) return;
      const [ax, ay] = project(a[0], a[1], z);
      const [bx, by] = project(b[0], b[1], z);
      result.moveTo(ax, ay);
      result.lineTo(bx, by);
    }

    for (let iy = 0; iy < ny - 1; iy++) {
      const y0 = lMinY + iy * gridStep;
      const y1 = y0 + gridStep;
      const r0 = iy * nx;
      const r1 = (iy + 1) * nx;
      for (let ix = 0; ix < nx - 1; ix++) {
        const v0 = field[r0 + ix];
        const v1 = field[r0 + ix + 1];
        const v2 = field[r1 + ix + 1];
        const v3 = field[r1 + ix];
        const mask = (v0 > 0 ? 1 : 0) | (v1 > 0 ? 2 : 0) | (v2 > 0 ? 4 : 0) | (v3 > 0 ? 8 : 0);
        if (mask === 0 || mask === 15) continue;
        const x0 = lMinX + ix * gridStep;
        const x1 = x0 + gridStep;
        const e0 = () => interp(x0, y0, v0, x1, y0, v1);
        const e1 = () => interp(x1, y0, v1, x1, y1, v2);
        const e2 = () => interp(x0, y1, v3, x1, y1, v2);
        const e3 = () => interp(x0, y0, v0, x0, y1, v3);
        switch (mask) {
          case 1: case 14: addSeg(e0(), e3()); break;
          case 2: case 13: addSeg(e0(), e1()); break;
          case 3: case 12: addSeg(e1(), e3()); break;
          case 4: case 11: addSeg(e1(), e2()); break;
          case 5: addSeg(e0(), e1()); addSeg(e2(), e3()); break;
          case 6: case 9: addSeg(e0(), e2()); break;
          case 7: case 8: addSeg(e2(), e3()); break;
          case 10: addSeg(e0(), e3()); addSeg(e1(), e2()); break;
        }
      }
    }
    infillCache.set(index, result);
    return result;
  }

  let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
  const paths = layers.map(({ z, paths: layer }) => {
    const result = new Path2D();
    for (const points of layer) {
      for (let j = 0; j < points.length; j += 2) {
        const [x, y] = project(points[j], points[j + 1], z);
        minX = Math.min(minX, x);
        minY = Math.min(minY, y);
        maxX = Math.max(maxX, x);
        maxY = Math.max(maxY, y);
        if (j === 0) result.moveTo(x, y);
        else result.lineTo(x, y);
      }
    }
    return result;
  });

  function line(x1, y1, x2, y2) {
    ctx.moveTo(...project(x1, y1, 0));
    ctx.lineTo(...project(x2, y2, 0));
  }

  let size = resizeCanvas(canvas, ctx);
  let shown = 0;
  function render(layer) {
    shown = layer;
    const { width, height } = size;
    const scale = Math.min(width * .68 / (maxX - minX), height * .77 / (maxY - minY + 13));
    ctx.clearRect(0, 0, width, height);
    ctx.save();
    ctx.translate(width / 2, height / 2 - 7);
    ctx.scale(scale, scale);
    ctx.translate(-(minX + maxX) / 2, -(minY + maxY) / 2);

    ctx.beginPath();
    for (let i = -40; i <= 40; i += 5) line(i, -25, i, 25);
    for (let i = -25; i <= 25; i += 5) line(-40, i, 40, i);
    ctx.lineWidth = .65 / scale;
    ctx.strokeStyle = "#b9a2ff34";
    ctx.stroke();

    ctx.lineJoin = "round";
    ctx.lineCap = "round";
    const startDepth = Math.max(0, layer - 18);
    for (let i = 0; i < layer; i++) {
      const progress = i / paths.length;
      if (i >= startDepth && i < layer - 1) {
        const fade = (i - startDepth) / Math.max(1, layer - 1 - startDepth);
        ctx.lineWidth = 0.72 / scale;
        ctx.strokeStyle = layers[i].z <= 0.72
          ? `rgba(196, 170, 255, ${(0.18 + fade * 0.25).toFixed(2)})`
          : `rgba(245, 158, 11, ${(0.12 + fade * 0.42).toFixed(2)})`;
        ctx.stroke(getInfillPath(i));
      }
      ctx.lineWidth = 1.0 / scale;
      ctx.strokeStyle = `hsl(${262 - 15 * progress} 83% ${57 + 20 * progress}%)`;
      ctx.stroke(paths[i]);
    }
    if (layer) {
      const top = layer - 1;
      ctx.lineWidth = 1.05 / scale;
      ctx.strokeStyle = layers[top].z <= 0.72 ? "#e2d4ff" : "#fbbf24";
      ctx.stroke(getInfillPath(top));
      ctx.lineWidth = 1.35 / scale;
      ctx.strokeStyle = "#fbebff";
      ctx.stroke(paths[top]);
    }
    ctx.restore();
  }
  new ResizeObserver(() => {
    size = resizeCanvas(canvas, ctx);
    render(shown);
  }).observe(canvas);
  return render;
}

async function startSimulator() {
  const status = document.querySelector("#sim-status");
  const canvas = document.querySelector("#toolpath");
  if (!status || !canvas) return;
  try {
    const ctx = canvas.getContext("2d");
    if (!ctx) throw new Error("Canvas unavailable");
    const response = await fetch("benchy.json");
    if (!response.ok) throw new Error("Toolpath unavailable");
    const layers = await response.json();
    const render = makeToolpathRenderer(canvas, ctx, layers);
    const slider = document.querySelector("#layer");
    const readout = document.querySelector("#layer-readout");
    const play = document.querySelector("#play");
    let timer;

    function select(layer) {
      slider.value = layer;
      const z = layers[layer - 1].z.toFixed(2);
      readout.textContent = `${layer} / ${layers.length} · ${z} mm`;
      slider.setAttribute("aria-valuetext", `Layer ${layer} of ${layers.length}, ${z} millimeters`);
      render(layer);
    }

    function pause() {
      clearInterval(timer);
      timer = undefined;
      play.textContent = "Play";
    }

    slider.max = layers.length;
    slider.addEventListener("input", () => {
      pause();
      select(Number(slider.value));
    });
    play.addEventListener("click", () => {
      if (timer !== undefined) {
        pause();
        return;
      }
      if (Number(slider.value) === layers.length) select(1);
      play.textContent = "Pause";
      timer = setInterval(() => {
        const next = Number(slider.value) + 1;
        select(next);
        if (next === layers.length) pause();
      }, 105);
    });
    document.addEventListener("visibilitychange", () => {
      if (document.hidden) pause();
    });
    select(Math.min(68, layers.length));
    status.hidden = true;
    document.querySelector(".sim-controls").hidden = false;
  } catch {
    status.textContent = "3DBenchy toolpaths could not load.";
  }
}

startBackdrop(document.querySelector("#backdrop"));
startSimulator();
