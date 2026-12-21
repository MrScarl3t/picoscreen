const status = document.querySelector("#native-status");
const canvas = document.querySelector("#native-canvas");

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
  function showState(active) {
    idle.setAttribute("aria-pressed", String(!active));
    printing.setAttribute("aria-pressed", String(active));
  }
  idle.addEventListener("click", () => {
    clearInterval(printTimer);
    printTimer = undefined;
    app._ps_web_set_printing(0);
    showState(false);
  });
  printing.addEventListener("click", () => {
    if (printTimer !== undefined) return;
    app._ps_web_set_printing(1);
    showState(true);
    let layer = 0;
    app._ps_web_print_progress(layer, layers);
    printTimer = setInterval(() => {
      if (document.hidden) return;
      app._ps_web_print_progress(++layer, layers);
      if (layer === layers) {
        clearInterval(printTimer);
        printTimer = undefined;
      }
    }, 105);
  });
  document.querySelector(".native-controls").hidden = false;
  status.hidden = true;
} catch (error) {
  console.error(error);
  status.textContent = "The native PicoScreen demo could not load.";
}
