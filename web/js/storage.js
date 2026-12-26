// Safe persistence (localStorage / sessionStorage wrapped in try/catch) and device-aware defaults.

const SETTINGS_KEY = "sundergate.settings.v1";
const ROOM_TOKEN_PREFIX = "sundergate.room.";

export function detectDeviceProfile() {
  const coarse = typeof window !== "undefined" && window.matchMedia?.("(pointer: coarse)")?.matches;
  const touchPoints = typeof navigator !== "undefined" ? navigator.maxTouchPoints || 0 : 0;
  const ua = typeof navigator !== "undefined" ? navigator.userAgent || "" : "";
  const isMobileUa = /Android|iPhone|iPad|iPod|Mobile/i.test(ua);
  const shortSide = typeof window !== "undefined" ? Math.min(window.innerWidth, window.innerHeight) : 900;
  const isPhone = isMobileUa || (coarse && shortSide <= 520);
  const isTablet = !isPhone && (coarse || touchPoints > 0) && shortSide <= 1024;
  const cores = typeof navigator !== "undefined" ? navigator.hardwareConcurrency || 4 : 4;
  const mem = typeof navigator !== "undefined" ? navigator.deviceMemory || 4 : 4;

  let defaultQuality = 2; // HIGH for laptop/desktop
  if (isPhone) {
    defaultQuality = cores <= 4 || mem <= 3 ? 0 : 1; // LOW or MEDIUM on phones
  } else if (isTablet) {
    defaultQuality = 1;
  }

  return {
    isPhone,
    isTablet,
    isTouch: Boolean(coarse || touchPoints > 0 || isMobileUa),
    defaultQuality,
  };
}

export const DEFAULT_KEYBINDS = Object.freeze({
  forward: "KeyW",
  backward: "KeyS",
  left: "KeyA",
  right: "KeyD",
  basic: "Mouse0",
  basicAlt: "KeyJ",
  ab1: "Mouse2",
  ab1Alt: "KeyK",
  ab2: "KeyQ",
  ab3: "KeyE",
  ult: "KeyR",
  jump: "Space",
  dash: "ShiftLeft",
  ping: "KeyG",
  aug1: "Digit1",
  aug2: "Digit2",
  aug3: "Digit3",
  scoreboard: "Tab",
});

export function defaultSettings() {
  const dev = detectDeviceProfile();
  const prefersReduced =
    typeof window !== "undefined" &&
    window.matchMedia?.("(prefers-reduced-motion: reduce)")?.matches;

  return {
    playerName: "",
    quality: dev.defaultQuality,
    fov: 74,
    shake: 0.85,
    showStats: true,

    // Audio
    volMaster: 0.85,
    volMusic: 0.65,
    volEffects: 0.9,

    // Mouse & Keyboard / Trackpad
    mouseSens: 1.0,
    invertY: false,
    aimAssist: true,
    trackpadMode: false,
    tapToAttack: false,
    arrowLookSpeed: 2.2,
    keybinds: { ...DEFAULT_KEYBINDS },

    // Gamepad
    padDeadzone: 0.16,
    padCurve: 1.8,
    padSens: 1.0,
    padRumble: true,
    padGlyphs: "auto", // auto | ps | xbox

    // Touch
    touchMode: "auto", // auto | on | off
    touchScale: 1.0,
    touchOpacity: 0.82,
    touchLeftHanded: false,
    touchHaptics: true,
    touchLookSens: 1.0,

    // Accessibility
    reducedMotion: Boolean(prefersReduced),
    colorblindShapes: true,
    hudScale: 1.0,
  };
}

export function loadSettings() {
  const base = defaultSettings();
  try {
    const raw = localStorage.getItem(SETTINGS_KEY);
    if (!raw) return base;
    const parsed = JSON.parse(raw);
    if (!parsed || typeof parsed !== "object") return base;
    const merged = {
      ...base,
      ...parsed,
      keybinds: { ...DEFAULT_KEYBINDS, ...(parsed.keybinds || {}) },
    };
    return merged;
  } catch {
    return base;
  }
}

export function saveSettings(settings) {
  try {
    localStorage.setItem(SETTINGS_KEY, JSON.stringify(settings));
  } catch {
    // Ignore storage quota or privacy-mode errors.
  }
}

export function loadRoomSession(code) {
  if (!code) return null;
  try {
    const raw = sessionStorage.getItem(ROOM_TOKEN_PREFIX + code.toUpperCase());
    return raw ? JSON.parse(raw) : null;
  } catch {
    return null;
  }
}

export function saveRoomSession(code, data) {
  if (!code) return;
  try {
    sessionStorage.setItem(ROOM_TOKEN_PREFIX + code.toUpperCase(), JSON.stringify(data));
  } catch {
    // Ignore storage errors.
  }
}

export function clearRoomSession(code) {
  if (!code) return;
  try {
    sessionStorage.removeItem(ROOM_TOKEN_PREFIX + code.toUpperCase());
  } catch {
    // Ignore storage errors.
  }
}

export function formatBindLabel(code) {
  if (!code) return "—";
  if (code === "Mouse0") return "LMB";
  if (code === "Mouse1") return "MMB";
  if (code === "Mouse2") return "RMB";
  if (code === "Space") return "SPC";
  if (code === "ShiftLeft" || code === "ShiftRight") return "SHFT";
  if (code === "ControlLeft" || code === "ControlRight") return "CTRL";
  if (code === "AltLeft" || code === "AltRight") return "ALT";
  if (code === "Tab") return "TAB";
  if (code === "Escape") return "ESC";
  if (code.startsWith("Key")) return code.slice(3);
  if (code.startsWith("Digit")) return code.slice(5);
  if (code.startsWith("Arrow")) return code.slice(5).toUpperCase();
  return code.toUpperCase().slice(0, 5);
}

export function computeCanvasSize(quality) {
  // The canvas is the output of the renderer's own upscaler (internal resolution is budgeted per tier in renderer.cpp), so keep it
  // near the screen's real resolution and only cap the total: stretching a small canvas in the browser is what looked blocky.
  const q = Math.max(0, Math.min(3, quality | 0)), cap = [2.0, 2.0, 1.75, 2.0][q], most = [2.2e6, 3.6e6, 9e6, 16e6][q];
  const dpr = Math.min(window.devicePixelRatio || 1, cap, Math.max(1, Math.sqrt(most / (window.innerWidth * window.innerHeight))));
  const w = Math.max(320, Math.round(window.innerWidth * dpr));
  const h = Math.max(200, Math.round(window.innerHeight * dpr));
  return { w, h, dpr };
}
