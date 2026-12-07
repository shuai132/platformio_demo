"use strict";

(() => {
  const stage = document.querySelector('.stage');
  const canvas = stage.querySelector('canvas');
  const settings = document.querySelector('#settings');
  const presets = settings.querySelectorAll('[data-mm]');
  const center = settings.querySelector('.center');
  const done = settings.querySelector('.done');
  const sideLength = settings.querySelector('#side-length');
  const size = settings.querySelector('output');
  const calibration = settings.querySelector('#calibration');
  const storageKey = 'aquarium-display-settings';
  const millimetersPerInch = 25.4;

  try {
    const saved = JSON.parse(localStorage.getItem(storageKey));
    if (Number.isFinite(saved?.sideMm)) {
      sideLength.valueAsNumber = saved.sideMm;
    } else if (Number.isFinite(saved?.inches)) {
      const correctedPresets = {1.5: 30, 1.3: 25.4};
      sideLength.valueAsNumber = correctedPresets[saved.inches] ?? saved.inches * millimetersPerInch / Math.SQRT2;
    }
    if (Number.isFinite(saved?.pixelsPerInch)) calibration.valueAsNumber = saved.pixelsPerInch;
  } catch {
    // The page can run without browser storage.
  }

  function updateSize() {
    const sideMm = sideLength.valueAsNumber;
    const pixelsPerMm = calibration.valueAsNumber / millimetersPerInch;
    document.documentElement.style.setProperty('--screen-side', `${sideMm * pixelsPerMm}px`);
    document.documentElement.style.setProperty('--ruler-width', `${30 * pixelsPerMm}px`);
    size.value = `${sideLength.value} mm`;
    sideLength.setAttribute('aria-valuetext', size.value);

    for (const preset of presets) {
      preset.setAttribute('aria-pressed', Number(preset.dataset.mm) === sideMm);
    }
  }

  function saveSize() {
    try {
      localStorage.setItem(storageKey, JSON.stringify({
        sideMm: sideLength.valueAsNumber,
        pixelsPerInch: calibration.valueAsNumber,
      }));
    } catch {
      // The current size remains available for this visit.
    }
  }

  function showSettings(open) {
    settings.hidden = !open;
    stage.setAttribute('aria-expanded', open);
    (open ? done : stage).focus({preventScroll: true});
  }

  const position = {x: 0.5, y: 0.5};
  let drag;
  let suppressClick = false;

  function moveCanvas(x, y) {
    position.x = Math.max(0, Math.min(1, x));
    position.y = Math.max(0, Math.min(1, y));
    canvas.style.setProperty('--position-x', `${position.x * 100}%`);
    canvas.style.setProperty('--position-y', `${position.y * 100}%`);
  }

  stage.addEventListener('pointerdown', event => {
    if (!event.isPrimary || event.button !== 0) return;
    suppressClick = false;
    if (event.target !== canvas) return;

    const bounds = stage.getBoundingClientRect();
    const frame = canvas.getBoundingClientRect();
    drag = {
      pointerId: event.pointerId,
      startX: event.clientX,
      startY: event.clientY,
      x: position.x,
      y: position.y,
      travelX: Math.max(0, bounds.width - frame.width),
      travelY: Math.max(0, bounds.height - frame.height),
    };
    canvas.setPointerCapture(event.pointerId);
  });

  canvas.addEventListener('pointermove', event => {
    if (drag?.pointerId !== event.pointerId) return;
    const dx = event.clientX - drag.startX;
    const dy = event.clientY - drag.startY;
    if (!suppressClick && Math.hypot(dx, dy) < 5) return;

    suppressClick = true;
    moveCanvas(drag.x + (drag.travelX ? dx / drag.travelX : 0),
               drag.y + (drag.travelY ? dy / drag.travelY : 0));
  });

  canvas.addEventListener('lostpointercapture', event => {
    if (drag?.pointerId === event.pointerId) drag = undefined;
  });

  stage.addEventListener('click', event => {
    if (event.detail === 0 || !suppressClick) showSettings(settings.hidden);
  });
  center.addEventListener('click', () => moveCanvas(0.5, 0.5));
  done.addEventListener('click', () => showSettings(false));
  document.addEventListener('keydown', event => {
    if (event.key === 'Escape' && !settings.hidden) showSettings(false);
  });

  for (const preset of presets) {
    preset.addEventListener('click', () => {
      sideLength.value = preset.dataset.mm;
      updateSize();
      saveSize();
    });
  }

  for (const range of [sideLength, calibration]) {
    range.addEventListener('input', updateSize);
    range.addEventListener('change', saveSize);
  }
  updateSize();

  const context = canvas.getContext('2d', {alpha: false});
  const pixels = new Uint16Array(globalThis.aquariumFramebuffer);
  const image = context.createImageData(canvas.width, canvas.height);
  const {data} = image;
  for (let alpha = 3; alpha < data.length; alpha += 4) data[alpha] = 255;

  let start;
  let lastTick = -1;
  function animate(now) {
    start ??= now;
    const tick = Math.floor((now - start) * 0.06);
    if (tick !== lastTick) {
      lastTick = tick;
      globalThis.aquariumDraw(tick);
      for (let i = 0, j = 0; i < pixels.length; ++i, j += 4) {
        const color = pixels[i];
        const red = color >> 11;
        const green = (color >> 5) & 63;
        const blue = color & 31;
        data[j] = (red << 3) | (red >> 2);
        data[j + 1] = (green << 2) | (green >> 4);
        data[j + 2] = (blue << 3) | (blue >> 2);
      }
      context.putImageData(image, 0, 0);
    }
    requestAnimationFrame(animate);
  }
  requestAnimationFrame(animate);
})();
