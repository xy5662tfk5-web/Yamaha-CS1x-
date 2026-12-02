(() => {
  "use strict";

  const controls = new Map();
  const clamp = (value) => Math.max(0, Math.min(127, Math.round(value)));
  const controlMaximum = (control) => control === "pitch" ? 16383 : 127;
  const normalizeControlValue = (control, value) =>
    Math.max(0, Math.min(controlMaximum(control), Math.round(value)));
  const knobIds = ["master_volume", "attack", "release", "assign1",
                   "cutoff", "resonance", "assign2", "pitch", "modulation"];

  function updateIndicator(control, value) {
    const indicator = document.getElementById("panel-indicator-" + control);
    if (!indicator) return;

    if (control === "pitch" || control === "modulation") {
      const top = control === "pitch" ? 399 : 389;
      const bottom = control === "pitch" ? 447 : 445;
      const position = Math.max(0, Math.min(1, value / controlMaximum(control)));
      const y = bottom - position * (bottom - top);
      indicator.setAttribute("y1", String(y));
      indicator.setAttribute("y2", String(y));
      return;
    }

    const target = controls.get(control);
    if (!target) return;
    const cx = Number(target.getAttribute("cx"));
    const cy = Number(target.getAttribute("cy"));
    const rotation = ((value - 64) / 64) * 135;
    indicator.setAttribute("transform", "rotate(" + rotation + " " + cx + " " + cy + ")");
  }

  function postMessage(message, eventName) {
    window.dispatchEvent(new CustomEvent(eventName, { detail: message }));
    if (window.cs1xNativeBridge &&
        typeof window.cs1xNativeBridge.postMessage === "function") {
      window.cs1xNativeBridge.postMessage(JSON.stringify(message));
    }
    if (window.webkit && window.webkit.messageHandlers &&
        window.webkit.messageHandlers.cs1xPanel) {
      window.webkit.messageHandlers.cs1xPanel.postMessage(message);
    }
  }

  function emit(control, value) {
    const bounded = clamp(value);
    updateIndicator(control, bounded);
    postMessage(
      { type: "cs1x-panel-control", control, value: bounded },
      "cs1x-panel-control"
    );
  }

  function emitNote(note, pressed, velocity = 96) {
    const message = {
      type: "cs1x-panel-note",
      note: clamp(note),
      pressed: Boolean(pressed),
      velocity: clamp(velocity)
    };
    postMessage(message, "cs1x-panel-note");
  }

  function pointerValue(event, target) {
    const rect = target.ownerSVGElement.getBoundingClientRect();
    const svg = target.ownerSVGElement;
    const pt = svg.createSVGPoint();
    pt.x = event.clientX;
    pt.y = event.clientY;
    const local = pt.matrixTransform(svg.getScreenCTM().inverse());
    const cx = Number(target.getAttribute("cx"));
    const cy = Number(target.getAttribute("cy"));
    let angle = Math.atan2(local.y - cy, local.x - cx) * 180 / Math.PI + 90;
    while (angle < -180) angle += 360;
    while (angle > 180) angle -= 360;
    const normalized = Math.max(-135, Math.min(135, angle));
    return clamp((normalized + 135) * 127 / 270);
  }

  function bindKnob(target) {
    const control = target.dataset.control;
    controls.set(control, target);
    target.addEventListener("pointerdown", (event) => {
      event.preventDefault();
      target.setPointerCapture(event.pointerId);
      const value = pointerValue(event, target);
      target.setAttribute("aria-valuenow", String(value));
      emit(control, value);
    });
    target.addEventListener("pointermove", (event) => {
      if (!target.hasPointerCapture(event.pointerId)) return;
      const value = pointerValue(event, target);
      target.setAttribute("aria-valuenow", String(value));
      emit(control, value);
    });
    target.addEventListener("keydown", (event) => {
      if (event.key !== "ArrowLeft" && event.key !== "ArrowRight") return;
      event.preventDefault();
      const current = clamp(Number(target.getAttribute("aria-valuenow") || 64));
      const value = clamp(current + (event.key === "ArrowRight" ? 1 : -1));
      target.setAttribute("aria-valuenow", String(value));
      emit(control, value);
    });
  }

  document.querySelectorAll("[data-kind='knob']").forEach(bindKnob);

  function pointerVelocity(event) {
    if (event.pointerType === "pen" && event.pressure > 0)
      return clamp(16 + event.pressure * 111);
    return 96;
  }

  function bindKey(target) {
    const note = Number(target.dataset.midiNote);
    if (!Number.isInteger(note) || note < 36 || note > 96) return;

    const activePointers = new Set();
    let keyboardDown = false;
    let pressed = false;

    const press = (velocity) => {
      if (pressed) return;
      pressed = true;
      target.setAttribute("aria-pressed", "true");
      emitNote(note, true, velocity);
    };
    const releaseIfIdle = () => {
      if (!pressed || activePointers.size !== 0 || keyboardDown) return;
      pressed = false;
      target.setAttribute("aria-pressed", "false");
      emitNote(note, false, 0);
    };

    target.addEventListener("pointerdown", (event) => {
      event.preventDefault();
      target.focus({ preventScroll: true });
      target.setPointerCapture(event.pointerId);
      if (activePointers.has(event.pointerId)) return;
      activePointers.add(event.pointerId);
      press(pointerVelocity(event));
    });
    target.addEventListener("pointerup", (event) => {
      activePointers.delete(event.pointerId);
      releaseIfIdle();
    });
    target.addEventListener("pointercancel", (event) => {
      activePointers.delete(event.pointerId);
      releaseIfIdle();
    });
    target.addEventListener("lostpointercapture", (event) => {
      activePointers.delete(event.pointerId);
      releaseIfIdle();
    });
    target.addEventListener("keydown", (event) => {
      if (event.key !== "Enter" && event.key !== " ") return;
      event.preventDefault();
      if (event.repeat || keyboardDown) return;
      keyboardDown = true;
      press(96);
    });
    target.addEventListener("keyup", (event) => {
      if (event.key !== "Enter" && event.key !== " ") return;
      event.preventDefault();
      keyboardDown = false;
      releaseIfIdle();
    });
    target.addEventListener("blur", () => {
      keyboardDown = false;
      activePointers.clear();
      releaseIfIdle();
    });
  }

  document.querySelectorAll("[data-kind='key']").forEach(bindKey);

  function bindWheel(target) {
    const control = target.dataset.control;
    const maximum = controlMaximum(control);
    controls.set(control, target);

    const valueAt = (event) => {
      const svg = target.ownerSVGElement;
      const point = svg.createSVGPoint();
      point.x = event.clientX;
      point.y = event.clientY;
      const local = point.matrixTransform(svg.getScreenCTM().inverse());
      const y = Number(target.getAttribute("y"));
      const height = Number(target.getAttribute("height"));
      const position = Math.max(0, Math.min(1, (local.y - y) / height));
      const normalized = 1 - position;
      return Math.round(normalized * maximum);
    };

    const send = (value) => {
      const bounded = normalizeControlValue(control, value);
      target.setAttribute("aria-valuenow", String(bounded));
      updateIndicator(control, bounded);
      const message = {
        type: "cs1x-panel-controller",
        control,
        value: bounded
      };
      postMessage(message, "cs1x-panel-controller");
    };

    target.addEventListener("pointerdown", (event) => {
      event.preventDefault();
      target.focus({ preventScroll: true });
      target.setPointerCapture(event.pointerId);
      send(valueAt(event));
    });
    target.addEventListener("pointermove", (event) => {
      if (!target.hasPointerCapture(event.pointerId)) return;
      send(valueAt(event));
    });
    target.addEventListener("keydown", (event) => {
      if (event.key !== "ArrowUp" && event.key !== "ArrowDown") return;
      event.preventDefault();
      const current = Number(target.getAttribute("aria-valuenow") || 0);
      const step = control === "pitch" ? 128 : 1;
      send(current + (event.key === "ArrowUp" ? step : -step));
    });
  }

  document.querySelectorAll("[data-kind='wheel']").forEach(bindWheel);

  let sceneCycle = -1;
  document.querySelectorAll("[data-kind='button']").forEach((target) => {
    target.addEventListener("click", () => {
      const control = target.dataset.control;
      if (control === "scene") {
        sceneCycle = (sceneCycle + 1) % 3;
        emit("scene", sceneCycle); // 0=Scene 1, 1=Scene 2, 2=live knob mode
      } else if (control === "performance_mode") {
        emit("mode", 0);
      } else if (control === "multi_mode") {
        emit("mode", 1);
      }
    });
    target.addEventListener("keydown", (event) => {
      if (event.key === "Enter" || event.key === " ") {
        event.preventDefault();
        target.click();
      }
    });
  });

  window.addEventListener("message", (event) => {
    const state = event.data;
    if (!state || state.type !== "cs1x-panel-state" || !state.values) return;
    for (const [control, rawValue] of Object.entries(state.values)) {
      const target = controls.get(control);
      if (target) {
        const normalized = normalizeControlValue(control, rawValue);
        target.setAttribute("aria-valuenow", String(normalized));
        updateIndicator(control, normalized);
      }
    }
  });

  window.cs1xPanel = {
    setValue(control, value) {
      const target = controls.get(control);
      if (!target || !knobIds.includes(control)) return false;
      const normalized = normalizeControlValue(control, value);
      target.setAttribute("aria-valuenow", String(normalized));
      updateIndicator(control, normalized);
      return true;
    },
    emit,
    emitNote
  };
})();
