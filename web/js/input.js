// Unified input controller: Keyboard+Mouse (with pointer lock + trackpad fallback),
// Gamepad API (PlayStation DualSense/DualShock & Xbox mappings, deadzone, curve, rumble, UI nav),
// and Multi-Touch Controls (floating left stick, right-half look-drag, fire aim-drag, thumb-arc, haptics).

import { Button } from "./constants.js";
import { detectDeviceProfile } from "./storage.js";

const UI_REPEAT_INITIAL = 320;
const UI_REPEAT_RATE = 130;

export function createInputController({
  canvas,
  touchLayer,
  getSettings,
  isPlaying,
  isPaused,
  onSendInput,
  onDeviceChange,
  onScoreboardToggle,
  onPauseToggle,
  onAugmentPick,
  onPointerLockChange,
}) {
  const devProfile = detectDeviceProfile();
  let activeDevice = devProfile.isTouch ? 2 : 0; // 0 mouse/kb, 1 gamepad, 2 touch
  let padType = "ps"; // ps | xbox
  let pointerLocked = false;
  let lastFrameTime = performance.now();

  // Keyboard & mouse state
  const keysDown = new Set();
  const mouseDown = new Set();
  let lookAccumX = 0;
  let lookAccumY = 0;
  let mouseDragLook = false;
  let lastMouseX = 0;
  let lastMouseY = 0;
  let tapAttackUntil = 0;

  // One-shot button pulses (for tap-to-attack, augment click, touch ping)
  let pulseButtons = 0;
  let resetTouch;

  // Key rebinding hook
  let rebindCallback = null;

  // Touch state
  const touchState = {
    moveX: 0,
    moveY: 0,
    buttons: 0,
    stickPointerId: null,
    stickOriginX: 0,
    stickOriginY: 0,
    lookPointerId: null,
    lookLastX: 0,
    lookLastY: 0,
    firePointerId: null,
    fireLastX: 0,
    fireLastY: 0,
    buttonPointers: new Map(), // pointerId -> { mask, el }
  };

  // Gamepad UI nav & edge state
  const prevPadButtons = new Array(20).fill(false);
  let lastNavDir = null;
  let nextNavAt = 0;
  let activeGamepadIndex = -1;

  // Scoreboard state
  let tabHeld = false;
  let padScoreHeld = false;

  function setDevice(device, nextPadType = padType) {
    const settings = getSettings();
    const resolvedPad =
      settings.padGlyphs === "ps" || settings.padGlyphs === "xbox"
        ? settings.padGlyphs
        : nextPadType;
    if (device !== activeDevice || resolvedPad !== padType) {
      activeDevice = device;
      padType = resolvedPad;
      onDeviceChange({ device: activeDevice, padType });
      syncTouchVisibility();
    }
  }

  function syncTouchVisibility() {
    if (!isPlaying() || isPaused()) resetGameplay();
    if (!touchLayer) return;
    const settings = getSettings();
    const wantTouch =
      settings.touchMode === "on" ||
      (settings.touchMode === "auto" && (devProfile.isTouch || activeDevice === 2));
    const show = wantTouch && isPlaying() && !isPaused();
    touchLayer.classList.toggle("is-visible", show);
    document.body.classList.toggle("touch-active", show);
    touchLayer.classList.toggle("touch-left-handed", Boolean(settings.touchLeftHanded));
    touchLayer.style.setProperty("--touch-scale", String(settings.touchScale ?? 1));
    touchLayer.style.setProperty("--touch-opacity", String(settings.touchOpacity ?? 0.82));
  }

  function vibrate(ms = 14) {
    const settings = getSettings();
    if (!settings.touchHaptics) return;
    try {
      navigator.vibrate?.(ms);
    } catch {
      // Ignore on browsers without vibrate support.
    }
  }

  function rumble(strong = 0.4, weak = 0.25, duration = 140) {
    const settings = getSettings();
    if (!settings.padRumble) return;
    const pads = navigator.getGamepads ? navigator.getGamepads() : [];
    const gp = activeGamepadIndex >= 0 ? pads[activeGamepadIndex] : pads.find(Boolean);
    const act = gp?.vibrationActuator;
    if (act && typeof act.playEffect === "function") {
      try {
        act.playEffect("dual-rumble", {
          startDelay: 0,
          duration,
          weakMagnitude: Math.max(0, Math.min(1, weak)),
          strongMagnitude: Math.max(0, Math.min(1, strong)),
        });
      } catch {
        // Ignore unsupported actuators.
      }
    }
  }

  function requestPointerLock() {
    if (!canvas || devProfile.isTouch || getSettings().trackpadMode) return;
    try {
      const p = canvas.requestPointerLock?.();
      if (p && typeof p.catch === "function") p.catch(() => {});
    } catch {
      // Graceful fallback when pointer lock is denied.
    }
  }

  function exitPointerLock() {
    try {
      if (document.pointerLockElement) document.exitPointerLock?.();
    } catch {
      // Ignore.
    }
  }

  // ---------- Keyboard & Mouse listeners ----------
  function isTypingTarget(el) {
    if (!el) return false;
    const tag = el.tagName;
    return tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || el.isContentEditable;
  }

  function onKeyDown(e) {
    if (rebindCallback) {
      e.preventDefault();
      e.stopPropagation();
      const cb = rebindCallback;
      rebindCallback = null;
      if (e.code === "Escape") cb(null);
      else cb(e.code);
      return;
    }

    if (isTypingTarget(e.target)) return;

    if (e.code === "Escape") {
      if (isPlaying()) {
        e.preventDefault();
        onPauseToggle();
      }
      return;
    }

    const kb = getSettings().keybinds;
    if (e.code === kb.scoreboard && isPlaying() && !isPaused()) {
      e.preventDefault();
      if (!tabHeld) {
        tabHeld = true;
        onScoreboardToggle(true);
      }
      return;
    }

    if (!isPlaying() || isPaused()) return;

    if (
      e.code === "Space" ||
      e.code === "ArrowUp" ||
      e.code === "ArrowDown" ||
      e.code === "ArrowLeft" ||
      e.code === "ArrowRight" ||
      e.code === "Tab"
    ) {
      e.preventDefault();
    }

    setDevice(0);
    if (!keysDown.has(e.code)) {
      keysDown.add(e.code);
      pulseButtons |= boundButtons(kb);
      if (e.code === kb.aug1) onAugmentPick(0);
      else if (e.code === kb.aug2) onAugmentPick(1);
      else if (e.code === kb.aug3) onAugmentPick(2);
    }
  }

  function onKeyUp(e) {
    keysDown.delete(e.code);
    const kb = getSettings().keybinds;
    if (e.code === kb.scoreboard && tabHeld) {
      tabHeld = false;
      onScoreboardToggle(false);
    }
  }

  function onMouseDown(e) {
    if (rebindCallback) {
      e.preventDefault();
      e.stopPropagation();
      const cb = rebindCallback;
      rebindCallback = null;
      cb(`Mouse${e.button}`);
      return;
    }
    if (!isPlaying() || isPaused()) return;
    if (e.target !== canvas) return;

    setDevice(0);
    const settings = getSettings();
    const code = `Mouse${e.button}`;
    mouseDown.add(code);
    pulseButtons |= boundButtons(settings.keybinds);

    if (e.button === 0 && settings.tapToAttack) {
      tapAttackUntil = performance.now() + 260;
    }

    if (!pointerLocked && !settings.trackpadMode && e.button === 0) {
      requestPointerLock();
    }

    if (!pointerLocked) {
      mouseDragLook = true;
      lastMouseX = e.clientX;
      lastMouseY = e.clientY;
    }

    if (e.button === 1 || e.button === 2) {
      e.preventDefault();
    }
  }

  function onMouseUp(e) {
    mouseDown.delete(`Mouse${e.button}`);
    if (mouseDown.size === 0) mouseDragLook = false;
  }

  function onMouseMove(e) {
    if (!isPlaying() || isPaused()) return;
    const settings = getSettings();
    const sens = 0.0024 * (settings.mouseSens ?? 1);
    const invY = settings.invertY ? -1 : 1;

    if (pointerLocked) {
      setDevice(0);
      lookAccumX += e.movementX * sens;
      lookAccumY -= e.movementY * sens * invY;
    } else if (mouseDragLook || (settings.trackpadMode && e.target === canvas)) {
      setDevice(0);
      const dx = mouseDragLook ? e.clientX - lastMouseX : e.movementX;
      const dy = mouseDragLook ? e.clientY - lastMouseY : e.movementY;
      lastMouseX = e.clientX;
      lastMouseY = e.clientY;
      lookAccumX += dx * sens * 1.15;
      lookAccumY -= dy * sens * 1.15 * invY;
    }
  }

  function onPointerLock() {
    if (pointerLocked && document.pointerLockElement !== canvas) resetGameplay();
    pointerLocked = document.pointerLockElement === canvas;
    onPointerLockChange?.(pointerLocked);
  }

  function resetGameplay() {
    keysDown.clear();
    mouseDown.clear();
    mouseDragLook = false;
    lookAccumX = lookAccumY = tapAttackUntil = pulseButtons = 0;
    resetTouch?.();
  }

  function onBlur() {
    resetGameplay();
    if (tabHeld || padScoreHeld) {
      padScoreHeld = false;
      tabHeld = false;
      onScoreboardToggle(false);
    }
  }

  // ---------- Touch Controls ----------
  function setupTouchControls() {
    if (!touchLayer) return;

    const stickZone = touchLayer.querySelector("#touch-stick-zone");
    const stickBase = touchLayer.querySelector("#touch-stick-base");
    const stickKnob = touchLayer.querySelector("#touch-stick-knob");
    const lookZone = touchLayer.querySelector("#touch-look-zone");
    const fireBtn = touchLayer.querySelector("#touch-btn-basic");
    const actionBtns = touchLayer.querySelectorAll("[data-touch-btn]");

    const STICK_RADIUS = 50;

    function resetStick() {
      touchState.stickPointerId = null;
      touchState.moveX = 0;
      touchState.moveY = 0;
      if (stickBase) {
        stickBase.classList.remove("is-active");
        stickBase.style.removeProperty("left");
        stickBase.style.removeProperty("top");
      }
      if (stickKnob) {
        stickKnob.style.transform = "translate3d(0, 0, 0)";
      }
    }

    resetTouch = () => {
      resetStick();
      touchState.lookPointerId = touchState.firePointerId = null;
      touchState.buttonPointers.clear();
      touchState.buttons = 0;
      for (const btn of actionBtns) btn.classList.remove("is-pressed");
    };

    function updateStick(clientX, clientY) {
      const dx = clientX - touchState.stickOriginX;
      const dy = clientY - touchState.stickOriginY;
      const dist = Math.hypot(dx, dy);
      const clamped = Math.min(dist, STICK_RADIUS);
      const nx = dist > 0.001 ? dx / dist : 0;
      const ny = dist > 0.001 ? dy / dist : 0;
      const mag = clamped / STICK_RADIUS;
      const dead = 0.1;
      const eff = mag < dead ? 0 : (mag - dead) / (1 - dead);
      touchState.moveX = nx * eff;
      touchState.moveY = -ny * eff;
      if (stickKnob) {
        stickKnob.style.transform = `translate3d(${(nx * clamped).toFixed(1)}px, ${(ny * clamped).toFixed(1)}px, 0)`;
      }
    }

    if (stickZone) {
      stickZone.addEventListener("pointerdown", (e) => {
        if (touchState.stickPointerId !== null) return;
        e.preventDefault();
        setDevice(2);
        touchState.stickPointerId = e.pointerId;
        const rect = stickZone.getBoundingClientRect();
        touchState.stickOriginX = e.clientX;
        touchState.stickOriginY = e.clientY;
        if (stickBase) {
          stickBase.classList.add("is-active");
          stickBase.style.left = `${e.clientX - rect.left}px`;
          stickBase.style.top = `${e.clientY - rect.top}px`;
        }
        stickZone.setPointerCapture?.(e.pointerId);
        updateStick(e.clientX, e.clientY);
      });
      stickZone.addEventListener("pointermove", (e) => {
        if (e.pointerId !== touchState.stickPointerId) return;
        e.preventDefault();
        updateStick(e.clientX, e.clientY);
      });
      const endStick = (e) => {
        if (e.pointerId !== touchState.stickPointerId) return;
        resetStick();
      };
      stickZone.addEventListener("pointerup", endStick);
      stickZone.addEventListener("pointercancel", endStick);
      stickZone.addEventListener("lostpointercapture", endStick);
    }

    if (lookZone) {
      lookZone.addEventListener("pointerdown", (e) => {
        if (touchState.lookPointerId !== null) return;
        e.preventDefault();
        setDevice(2);
        touchState.lookPointerId = e.pointerId;
        touchState.lookLastX = e.clientX;
        touchState.lookLastY = e.clientY;
        lookZone.setPointerCapture?.(e.pointerId);
      });
      lookZone.addEventListener("pointermove", (e) => {
        if (e.pointerId !== touchState.lookPointerId) return;
        e.preventDefault();
        const settings = getSettings();
        const sens = 0.0052 * (settings.touchLookSens ?? 1);
        const invY = settings.invertY ? -1 : 1;
        const dx = e.clientX - touchState.lookLastX;
        const dy = e.clientY - touchState.lookLastY;
        touchState.lookLastX = e.clientX;
        touchState.lookLastY = e.clientY;
        lookAccumX += dx * sens;
        lookAccumY -= dy * sens * invY;
      });
      const endLook = (e) => {
        if (e.pointerId !== touchState.lookPointerId) return;
        touchState.lookPointerId = null;
      };
      lookZone.addEventListener("pointerup", endLook);
      lookZone.addEventListener("pointercancel", endLook);
      lookZone.addEventListener("lostpointercapture", endLook);
    }

    // Fire button with simultaneous aim-drag while held
    if (fireBtn) {
      fireBtn.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        e.stopPropagation();
        setDevice(2);
        vibrate(14);
        touchState.firePointerId = e.pointerId;
        touchState.fireLastX = e.clientX;
        touchState.fireLastY = e.clientY;
        pulseButtons |= Button.BASIC;
        touchState.buttons |= Button.BASIC;
        fireBtn.classList.add("is-pressed");
        fireBtn.setPointerCapture?.(e.pointerId);
      });
      fireBtn.addEventListener("pointermove", (e) => {
        if (e.pointerId !== touchState.firePointerId) return;
        e.preventDefault();
        const settings = getSettings();
        const sens = 0.005 * (settings.touchLookSens ?? 1);
        const invY = settings.invertY ? -1 : 1;
        const dx = e.clientX - touchState.fireLastX;
        const dy = e.clientY - touchState.fireLastY;
        touchState.fireLastX = e.clientX;
        touchState.fireLastY = e.clientY;
        lookAccumX += dx * sens;
        lookAccumY -= dy * sens * invY;
      });
      const endFire = (e) => {
        if (e.pointerId !== touchState.firePointerId) return;
        touchState.firePointerId = null;
        touchState.buttons &= ~Button.BASIC;
        fireBtn.classList.remove("is-pressed");
      };
      fireBtn.addEventListener("pointerup", endFire);
      fireBtn.addEventListener("pointercancel", endFire);
      fireBtn.addEventListener("lostpointercapture", endFire);
    }

    // Other thumb-arc ability buttons
    for (const btn of actionBtns) {
      const name = btn.dataset.touchBtn;
      if (name === "basic") continue;
      const mask = Button[name.toUpperCase()] || 0;
      if (!mask) continue;

      btn.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        e.stopPropagation();
        setDevice(2);
        vibrate(mask === Button.ULT ? 26 : 12);
        pulseButtons |= mask;
        touchState.buttonPointers.set(e.pointerId, { mask, el: btn });
        recomputeTouchButtonMask();
        btn.classList.add("is-pressed");
        btn.setPointerCapture?.(e.pointerId);
      });
      const endBtn = (e) => {
        const entry = touchState.buttonPointers.get(e.pointerId);
        if (!entry) return;
        touchState.buttonPointers.delete(e.pointerId);
        entry.el.classList.remove("is-pressed");
        recomputeTouchButtonMask();
      };
      btn.addEventListener("pointerup", endBtn);
      btn.addEventListener("pointercancel", endBtn);
      btn.addEventListener("lostpointercapture", endBtn);
    }

    function recomputeTouchButtonMask() {
      let m = touchState.firePointerId !== null ? Button.BASIC : 0;
      for (const entry of touchState.buttonPointers.values()) m |= entry.mask;
      touchState.buttons = m;
    }
  }

  // ---------- Gamepad polling & UI Navigation ----------
  function detectPadBrand(gp) {
    const id = (gp?.id || "").toLowerCase();
    if (/dualsense|dualshock|playstation|054c|sony|wireless controller/.test(id)) return "ps";
    if (/xbox|xinput|045e|microsoft/.test(id)) return "xbox";
    return "ps";
  }

  function shapeStick(x, y, deadzone, curve) {
    const mag = Math.hypot(x, y);
    if (mag <= deadzone) return [0, 0];
    const norm = Math.min(1, (mag - deadzone) / Math.max(0.05, 1 - deadzone));
    const curved = Math.pow(norm, curve);
    return [(x / mag) * curved, (y / mag) * curved];
  }

  function navigateUiWithGamepad(dir) {
    const focusables = Array.from(
      document.querySelectorAll(
        ".screen.is-active button:not([disabled]), .screen.is-active [tabindex='0'], .screen.is-active input:not([disabled]), .modal.is-open button:not([disabled]), .modal.is-open input:not([disabled])"
      )
    ).filter((el) => el.offsetParent !== null);
    if (!focusables.length) return;

    const modal = document.querySelector(".modal.is-open");
    const scoped = modal
      ? focusables.filter((el) => modal.contains(el))
      : focusables;
    if (!scoped.length) return;

    const cur = document.activeElement;
    const idx = scoped.indexOf(cur);
    if (idx < 0) {
      scoped[0].focus();
      return;
    }

    const curRect = cur.getBoundingClientRect();
    const cx = curRect.left + curRect.width / 2;
    const cy = curRect.top + curRect.height / 2;

    let best = null;
    let bestScore = Infinity;
    for (const el of scoped) {
      if (el === cur) continue;
      const r = el.getBoundingClientRect();
      const ex = r.left + r.width / 2;
      const ey = r.top + r.height / 2;
      const dx = ex - cx;
      const dy = ey - cy;
      if (dir === "left" && dx >= -6) continue;
      if (dir === "right" && dx <= 6) continue;
      if (dir === "up" && dy >= -6) continue;
      if (dir === "down" && dy <= 6) continue;
      const primary = dir === "left" || dir === "right" ? Math.abs(dx) : Math.abs(dy);
      const cross = dir === "left" || dir === "right" ? Math.abs(dy) : Math.abs(dx);
      const score = primary + cross * 2.4;
      if (score < bestScore) {
        bestScore = score;
        best = el;
      }
    }
    if (best) {
      best.focus();
      best.scrollIntoView?.({ block: "nearest", inline: "nearest" });
    } else {
      const step = dir === "right" || dir === "down" ? 1 : -1;
      scoped[(idx + step + scoped.length) % scoped.length].focus();
    }
  }

  function pollGamepad(dt, now) {
    const pads = navigator.getGamepads ? navigator.getGamepads() : [];
    let gp = activeGamepadIndex >= 0 ? pads[activeGamepadIndex] : null;
    if (!gp) {
      gp = pads.find((p) => p && p.connected);
      if (gp) activeGamepadIndex = gp.index;
    }
    if (!gp || !gp.connected) {
      if (padScoreHeld) {
        padScoreHeld = false;
        onScoreboardToggle(false);
      }
      prevPadButtons.fill(false);
      return null;
    }

    const settings = getSettings();
    const dz = settings.padDeadzone ?? 0.16;
    const curve = settings.padCurve ?? 1.8;
    const [lx, ly] = shapeStick(gp.axes[0] || 0, gp.axes[1] || 0, dz, 1.25);
    const [rx, ry] = shapeStick(gp.axes[2] || 0, gp.axes[3] || 0, dz, curve);

    const bPressed = (i) => Boolean(gp.buttons[i]?.pressed || (gp.buttons[i]?.value ?? 0) > 0.35);
    const anyActive =
      Math.hypot(lx, ly) > 0.05 ||
      Math.hypot(rx, ry) > 0.05 ||
      gp.buttons.some((b) => b?.pressed || (b?.value ?? 0) > 0.4);

    if (anyActive) {
      setDevice(1, detectPadBrand(gp));
    }

    const edge = (i) => bPressed(i) && !prevPadButtons[i];

    // Pause button (Options / Menu = 9) works in both playing and paused states
    if (edge(9) && isPlaying()) {
      onPauseToggle();
    }

    // The scoreboard itself pauses gameplay input. Still observe its release.
    const scoreDown = bPressed(8) || bPressed(17);
    if (padScoreHeld && !scoreDown) {
      padScoreHeld = false;
      onScoreboardToggle(false);
    }

    // Menu UI navigation when not actively playing
    if (!isPlaying() || isPaused()) {
      let navDir = null;
      if (bPressed(12) || ly < -0.55) navDir = "up";
      else if (bPressed(13) || ly > 0.55) navDir = "down";
      else if (bPressed(14) || lx < -0.55) navDir = "left";
      else if (bPressed(15) || lx > 0.55) navDir = "right";

      if (navDir) {
        if (navDir !== lastNavDir || now >= nextNavAt) {
          navigateUiWithGamepad(navDir);
          nextNavAt = now + (navDir !== lastNavDir ? UI_REPEAT_INITIAL : UI_REPEAT_RATE);
          lastNavDir = navDir;
        }
      } else {
        lastNavDir = null;
      }

      if (edge(0)) {
        // Cross / A -> activate focused control
        const el = document.activeElement;
        if (el && el !== document.body && typeof el.click === "function") el.click();
      }
      if (edge(1)) {
        // Circle / B -> close open modal or go back
        const closeBtn = document.querySelector(".modal.is-open [data-close-modal], .screen.is-active [data-back]");
        if (closeBtn) closeBtn.click();
      }
      if (edge(4) || edge(5)) {
        // L1/R1 switch tabs inside active modal/screen
        const tabs = Array.from(document.querySelectorAll(".modal.is-open [role='tab'], .screen.is-active [role='tab']"));
        if (tabs.length > 1) {
          const cur = tabs.findIndex((t) => t.getAttribute("aria-selected") === "true");
          const next = (cur + (edge(5) ? 1 : -1) + tabs.length) % tabs.length;
          tabs[next]?.click();
        }
      }

      for (let i = 0; i < 20; i++) prevPadButtons[i] = bPressed(i);
      return null;
    }

    // Gameplay inputs
    let buttons = 0;
    if (bPressed(7)) buttons |= Button.BASIC; // R2 / RT
    if (bPressed(6)) buttons |= Button.AB1;   // L2 / LT
    if (bPressed(4)) buttons |= Button.AB2;   // L1 / LB
    if (bPressed(5)) buttons |= Button.AB3;   // R1 / RB
    if (bPressed(3)) buttons |= Button.ULT;   // Triangle / Y
    if (bPressed(0)) buttons |= Button.JUMP;  // Cross / A
    if (bPressed(1)) buttons |= Button.DASH;  // Circle / B
    if (bPressed(13)) buttons |= Button.PING; // D-pad down

    if (edge(14)) { buttons |= Button.AUG1; onAugmentPick(0); }
    if (edge(12)) { buttons |= Button.AUG2; onAugmentPick(1); }
    if (edge(15)) { buttons |= Button.AUG3; onAugmentPick(2); }

    if (scoreDown !== padScoreHeld) {
      padScoreHeld = scoreDown;
      onScoreboardToggle(scoreDown);
    }

    const lookRate = 2.85 * (settings.padSens ?? 1) * dt;
    const invY = settings.invertY ? -1 : 1;

    for (let i = 0; i < 20; i++) prevPadButtons[i] = bPressed(i);
    return {
      moveX: lx,
      moveY: -ly,
      lookX: rx * lookRate,
      lookY: -ry * lookRate * invY,
      buttons,
    };
  }

  // ---------- Frame tick ----------
  function isBoundDown(code) {
    if (!code) return false;
    return code.startsWith("Mouse") ? mouseDown.has(code) : keysDown.has(code);
  }

  function boundButtons(kb) {
    let buttons = 0;
    if (isBoundDown(kb.basic) || isBoundDown(kb.basicAlt)) buttons |= Button.BASIC;
    if (isBoundDown(kb.ab1) || isBoundDown(kb.ab1Alt)) buttons |= Button.AB1;
    if (isBoundDown(kb.ab2)) buttons |= Button.AB2;
    if (isBoundDown(kb.ab3)) buttons |= Button.AB3;
    if (isBoundDown(kb.ult)) buttons |= Button.ULT;
    if (isBoundDown(kb.jump)) buttons |= Button.JUMP;
    if (isBoundDown(kb.dash) || keysDown.has("ShiftRight")) buttons |= Button.DASH;
    if (isBoundDown(kb.ping) || mouseDown.has("Mouse1")) buttons |= Button.PING;
    if (isBoundDown(kb.aug1)) buttons |= Button.AUG1;
    if (isBoundDown(kb.aug2)) buttons |= Button.AUG2;
    if (isBoundDown(kb.aug3)) buttons |= Button.AUG3;
    return buttons;
  }

  function tick(now) {
    const dt = Math.min(0.1, Math.max(0.001, (now - lastFrameTime) / 1000));
    lastFrameTime = now;

    const pad = pollGamepad(dt, now);

    if (isPlaying() && !isPaused()) {
      const settings = getSettings();
      const kb = settings.keybinds;

      // Keyboard movement
      let mx = (isBoundDown(kb.right) ? 1 : 0) - (isBoundDown(kb.left) ? 1 : 0);
      let my = (isBoundDown(kb.forward) ? 1 : 0) - (isBoundDown(kb.backward) ? 1 : 0);

      // Arrow-key camera look (trackpad-friendly!)
      const arrowSpeed = (settings.arrowLookSpeed ?? 2.2) * dt;
      const invY = settings.invertY ? -1 : 1;
      if (keysDown.has("ArrowRight")) lookAccumX += arrowSpeed;
      if (keysDown.has("ArrowLeft")) lookAccumX -= arrowSpeed;
      if (keysDown.has("ArrowUp")) lookAccumY += arrowSpeed * 0.72 * invY;
      if (keysDown.has("ArrowDown")) lookAccumY -= arrowSpeed * 0.72 * invY;

      let buttons = pulseButtons;
      pulseButtons = 0;

      buttons |= boundButtons(kb);
      if (now < tapAttackUntil) buttons |= Button.BASIC;

      // Merge touch input
      if (Math.abs(touchState.moveX) > 0.01 || Math.abs(touchState.moveY) > 0.01) {
        mx += touchState.moveX;
        my += touchState.moveY;
      }
      buttons |= touchState.buttons;

      let lx = lookAccumX;
      let ly = lookAccumY;
      lookAccumX = 0;
      lookAccumY = 0;

      // Merge gamepad input
      if (pad) {
        mx += pad.moveX;
        my += pad.moveY;
        lx += pad.lookX;
        ly += pad.lookY;
        buttons |= pad.buttons;
      }

      const len = Math.hypot(mx, my);
      if (len > 1) {
        mx /= len;
        my /= len;
      }

      onSendInput(mx, my, lx, ly, buttons, activeDevice);
    } else {
      lookAccumX = 0;
      lookAccumY = 0;
      pulseButtons = 0;
      onSendInput(0, 0, 0, 0, 0, activeDevice);
    }

    requestAnimationFrame(tick);
  }

  // Bind global events
  window.addEventListener("keydown", onKeyDown, { passive: false });
  window.addEventListener("keyup", onKeyUp);
  window.addEventListener("mousedown", onMouseDown);
  window.addEventListener("mouseup", onMouseUp);
  window.addEventListener("mousemove", onMouseMove);
  window.addEventListener("blur", onBlur);
  document.addEventListener("visibilitychange", () => { if (document.hidden) onBlur(); });
  canvas?.addEventListener("contextmenu", (e) => {
    if (isPlaying()) e.preventDefault();
  });
  document.addEventListener("pointerlockchange", onPointerLock);
  window.addEventListener("gamepadconnected", (e) => {
    activeGamepadIndex = e.gamepad.index;
    setDevice(1, detectPadBrand(e.gamepad));
  });

  setupTouchControls();
  requestAnimationFrame(tick);

  return {
    getDevice: () => ({ device: activeDevice, padType }),
    pulseButton(mask) {
      pulseButtons |= mask;
    },
    startRebind(cb) {
      rebindCallback = cb;
    },
    cancelRebind() {
      rebindCallback = null;
    },
    requestPointerLock,
    exitPointerLock,
    syncTouchVisibility,
    rumble,
    vibrate,
  };
}
