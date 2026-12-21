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
  const pointer = { x: -1000, y: -1000 };
  let size;
  let frame;
  let visible = true;

  function draw(time) {
    const { width, height } = size;
    const t = reducedMotion.matches ? 0 : time / 1000;
    ctx.clearRect(0, 0, width, height);
    const active = [];
    ctx.fillStyle = "#5545a659";
    ctx.beginPath();
    for (let y = 16; y < height; y += 24) {
      for (let x = 16; x < width; x += 24) {
        const px = x + Math.sin(y * .025 + t * .75) * 2.5;
        const py = y + Math.sin(x * .018 + y * .025 - t * .85) * 3.5;
        const dx = px - pointer.x;
        const dy = py - pointer.y;
        const distance = Math.hypot(dx, dy);
        if (!reducedMotion.matches && distance < 110) {
          const strength = (1 - distance / 110) ** 2;
          const push = strength * 22;
          active.push([px + dx / (distance || 1) * push, py + dy / (distance || 1) * push, strength]);
          continue;
        }
        ctx.moveTo(px + 1.7, py);
        ctx.arc(px, py, 1.7, 0, Math.PI * 2);
      }
    }
    ctx.fill();
    for (const [dotX, dotY, strength] of active) {
      ctx.fillStyle = `rgba(85, 69, 166, ${(0.35 + strength * 0.45).toFixed(2)})`;
      ctx.beginPath();
      ctx.arc(dotX, dotY, 1.7 + strength * 1.1, 0, Math.PI * 2);
      ctx.fill();
    }
    for (let band = 0; band < 3; band++) {
      ctx.beginPath();
      ctx.moveTo(0, height);
      for (let x = 0; x <= width + 15; x += 15) {
        const y = height * (.9 - band * .08) + Math.sin(x * .005 + band * .73 + t * .28) * 33;
        ctx.lineTo(x, y);
      }
      ctx.lineTo(width + 15, height);
      ctx.fillStyle = "#8b79c014";
      ctx.fill();
    }
  }

  function animate(time) {
    draw(time);
    frame = requestAnimationFrame(animate);
  }

  function update() {
    cancelAnimationFrame(frame);
    if (reducedMotion.matches || !visible) {
      draw(0);
    } else {
      frame = requestAnimationFrame(animate);
    }
  }

  hero.addEventListener("pointermove", (event) => {
    if (event.pointerType === "touch") return;
    const { left, top } = canvas.getBoundingClientRect();
    pointer.x = event.clientX - left;
    pointer.y = event.clientY - top;
  });
  hero.addEventListener("pointerleave", () => { pointer.x = pointer.y = -1000; });
  size = resizeCanvas(canvas, ctx);
  new ResizeObserver(() => {
    size = resizeCanvas(canvas, ctx);
    update();
  }).observe(hero);
  new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting;
    update();
  }).observe(hero);
  reducedMotion.addEventListener("change", update);
}

function makeToolpathRenderer(canvas, ctx, layers) {
  function project(x, y, z) {
    return [x * .88 - y * .47, x * .26 + y * .39 - z * .86];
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
    ctx.lineWidth = 1.0 / scale;
    for (let i = 0; i < layer; i++) {
      const progress = i / paths.length;
      ctx.strokeStyle = `hsl(${262 - 15 * progress} 83% ${57 + 20 * progress}%)`;
      ctx.stroke(paths[i]);
    }
    if (layer) {
      ctx.lineWidth = 1.25 / scale;
      ctx.strokeStyle = "#fbebff";
      ctx.stroke(paths[layer - 1]);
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
    select(layers.length);
    status.hidden = true;
    document.querySelector(".sim-controls").hidden = false;
  } catch {
    status.textContent = "3DBenchy toolpaths could not load.";
  }
}

startBackdrop(document.querySelector("#backdrop"));
startSimulator();
