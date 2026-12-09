/* Optional local decoration. No storage, permissions, network or idle frame loop. */
"use strict";

(() => {
  const scene = document.querySelector("[data-atmosphere]");
  if (!scene) return;
  const cat = scene.querySelector("[data-cat]");
  const head = scene.querySelector("[data-cat-head]");
  const tea = scene.querySelector("[data-tea]");
  const controls = scene.querySelector("[data-atmosphere-controls]");
  const toggle = scene.querySelector("[data-motion-toggle]");
  const reduce = matchMedia("(prefers-reduced-motion: reduce)");
  const fine = matchMedia("(hover: hover) and (pointer: fine)");
  const listeners = new AbortController();
  const signal = listeners.signal;
  let paused = false;
  let suspended = false;
  let visible = false;
  let frame = 0;
  let targetX = 0;
  let targetY = 0;
  let x = 0;
  let y = 0;
  const running = () =>
    !paused && !reduce.matches && !document.hidden && !suspended;

  function rest() {
    cancelAnimationFrame(frame);
    frame = 0;
    x = y = targetX = targetY = 0;
    head.style.transform = "none";
  }
  function state() {
    scene.dataset.motion = running() ? "running" : "still";
    toggle.setAttribute("aria-pressed", String(paused || reduce.matches));
    toggle.disabled = reduce.matches;
    toggle.querySelector("span").textContent = reduce.matches
      ? "Hareket azaltıldı"
      : paused
        ? "Hareketi başlat"
        : "Hareketi durdur";
    if (!running() || !fine.matches) rest();
  }
  function draw() {
    frame = 0;
    if (!running() || !fine.matches || !visible) return;
    x += (targetX - x) * 0.13;
    y += (targetY - y) * 0.13;
    head.style.transform = `perspective(380px) rotateY(${(x * 13).toFixed(3)}deg) rotateX(${(-y * 7).toFixed(3)}deg) rotateZ(${(x * 4).toFixed(3)}deg) translate(${(x * 2).toFixed(3)}px,${(y * 1.5).toFixed(3)}px)`;
    if (Math.abs(targetX - x) + Math.abs(targetY - y) > 0.002) {
      frame = requestAnimationFrame(draw);
    }
  }
  function aim(clientX, clientY) {
    if (!running() || !fine.matches || !visible) return;
    const rect = head.getBoundingClientRect();
    const bound = (n) => Math.max(-1, Math.min(1, n));
    targetX = bound(
      (clientX - rect.left - rect.width * 0.7) / (innerWidth * 0.65),
    );
    targetY = bound(
      (clientY - rect.top - rect.height * 0.25) / (innerHeight * 0.65),
    );
    if (!frame) frame = requestAnimationFrame(draw);
  }
  const observer = new IntersectionObserver((entries) => {
    for (const entry of entries) {
      if (entry.target === cat) {
        visible = entry.isIntersecting;
        if (!visible) rest();
      }
      entry.target.dataset.onstage = String(entry.isIntersecting);
    }
  });
  observer.observe(cat);
  observer.observe(tea);
  window.addEventListener(
    "pointermove",
    (event) => {
      if (event.pointerType !== "touch") aim(event.clientX, event.clientY);
    },
    { passive: true, signal },
  );
  document.documentElement.addEventListener("pointerleave", rest, { signal });
  window.addEventListener("blur", rest, { signal });
  document.addEventListener("visibilitychange", state, { signal });
  window.addEventListener(
    "pagehide",
    () => {
      suspended = true;
      state();
    },
    { signal },
  );
  window.addEventListener(
    "pageshow",
    () => {
      suspended = false;
      state();
    },
    { signal },
  );
  reduce.addEventListener("change", state, { signal });
  fine.addEventListener("change", state, { signal });
  toggle.addEventListener(
    "click",
    () => {
      paused = !paused;
      state();
    },
    { signal },
  );
  scene.querySelector("[data-atmosphere-hide]").addEventListener(
    "click",
    () => {
      rest();
      observer.disconnect();
      listeners.abort();
      // Do not leave keyboard focus hidden or jump to an offscreen footer.
      const destination = [
        ...document.querySelectorAll(
          "main a, main button, .site-header a, .site-footer a",
        ),
      ].find((el) => {
        const box = el.getBoundingClientRect();
        return box.width > 0 && box.top >= 0 && box.bottom <= innerHeight;
      });
      scene.hidden = true;
      destination?.focus({ preventScroll: true });
    },
    { signal },
  );
  controls.hidden = false;
  scene.dataset.enhanced = "true";
  state();
})();
