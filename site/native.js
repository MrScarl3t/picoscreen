const status = document.querySelector("#native-status");
const canvas = document.querySelector("#native-canvas");
const initialQuery = new URLSearchParams(location.search);
const initialTheme = initialQuery.get("theme");
if (initialTheme === "light" || initialTheme === "dark") {
  document.documentElement.dataset.theme = initialTheme;
}

try {
  const { default: createPicoScreen } = await import("./picoscreen-web.js");
  const app = await createPicoScreen();
  if (!app.webDisplay) throw new Error("PicoScreen display unavailable");
  let activePointer = null;
  const readPointer = (event, pressed) => {
    const rect = canvas.getBoundingClientRect();
    const x = Math.max(0, Math.min(canvas.width - 1, (event.clientX - rect.x) * canvas.width / rect.width));
    const y = Math.max(0, Math.min(canvas.height - 1, (event.clientY - rect.y) * canvas.height / rect.height));
    app._ps_web_pointer(x, y, pressed);
  };
  canvas.addEventListener("pointerdown", (event) => {
    if (activePointer !== null || event.button !== 0) return;
    activePointer = event.pointerId;
    canvas.setPointerCapture(activePointer);
    readPointer(event, 1);
  });
  canvas.addEventListener("pointermove", (event) => {
    if (event.pointerId === activePointer) readPointer(event, 1);
  });
  function release(event) {
    if (event.pointerId !== activePointer) return;
    activePointer = null;
    readPointer(event, 0);
  }
  canvas.addEventListener("pointerup", release);
  canvas.addEventListener("pointercancel", release);
  canvas.addEventListener("lostpointercapture", release);

  const idle = document.querySelector("#idle-state");
  const printing = document.querySelector("#print-state");
  const response = await fetch("benchy.json");
  if (!response.ok) throw new Error("3DBenchy layers unavailable");
  const { length: layers } = await response.json();
  let printTimer;
  let layer = 0;
  let completeTicks = 0;
  const counter = document.querySelector("#native-layer");
  const query = initialQuery;
  const looping = query.get("loop") !== "0";

  function applyTheme(mode) {
    if (mode !== "light" && mode !== "dark") return;
    document.documentElement.dataset.theme = mode;
    if (typeof app._ps_web_set_theme === "function") {
      app._ps_web_set_theme(mode === "light" ? 0 : 1);
    }
  }
  applyTheme(query.get("theme"));
  window.addEventListener("message", (event) => {
    if (event.source !== window.parent) return;
    const data = event.data;
    if (!data || data.type !== "picoscreen-theme") return;
    applyTheme(data.theme);
  });

  function showState(active) {
    idle.setAttribute("aria-pressed", String(!active));
    printing.setAttribute("aria-pressed", String(active));
    counter.hidden = !active;
  }
  function showLayer() {
    app._ps_web_print_progress(layer, layers);
    counter.textContent = "Layer " + layer + " / " + layers;
  }
  idle.addEventListener("click", () => {
    clearInterval(printTimer);
    printTimer = undefined;
    app._ps_web_set_printing(0);
    showState(false);
  });
  function startPrint(initial = 0) {
    clearInterval(printTimer);
    app._ps_web_set_printing(1);
    showState(true);
    layer = Math.max(0, Math.min(initial, layers));
    completeTicks = 0;
    showLayer();
    printTimer = setInterval(() => {
      if (document.hidden) return;
      if (layer < layers) {
        layer++;
        showLayer();
      } else if (!looping) {
        clearInterval(printTimer);
      } else if (++completeTicks >= 18) {
        app._ps_web_set_printing(1);
        layer = 0;
        completeTicks = 0;
        showLayer();
      }
    }, 105);
  }
  printing.addEventListener("click", () => startPrint());
  const requestedLayer = Number.parseInt(query.get("layer") || "0", 10);
  if (query.get("mode") === "print") {
    startPrint(Number.isFinite(requestedLayer) ? requestedLayer : 0);
  }
  document.querySelector(".native-controls").hidden = false;
  status.hidden = true;
} catch (error) {
  console.error(error);
  status.textContent = "The native PicoScreen demo could not load.";
}
