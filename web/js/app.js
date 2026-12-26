// Top-level Sundergate UI shell orchestrator.

import { createBridge } from "./bridge.js";
import { Button } from "./constants.js";
import { createHud } from "./hud.js";
import { createInputController } from "./input.js";
import { createLobbyClient, normalizeCode } from "./lobby.js";
import { createMockDriver } from "./mock.js";
import { createScreens } from "./screens.js";
import {
  DEFAULT_KEYBINDS,
  computeCanvasSize,
  detectDeviceProfile,
  loadSettings,
  saveSettings,
} from "./storage.js";

const params = new URLSearchParams(location.search);
const isMock = params.get("mock") === "1";
const initialScreenParam = params.get("screen") || "";
const initialRoomParam = normalizeCode(params.get("room") || "");
const initialKitParam = params.has("kit") ? Number(params.get("kit")) : 0;

let settings = loadSettings();
const deviceProfile = detectDeviceProfile();

let matchMode = "attract"; // attract | solo | net | mock
let paused = false;
let lastSoloConfig = { kit: 0, difficulty: 1 };
let wakeLockSentinel = null;

const canvas = document.getElementById("game");
const hudRoot = document.getElementById("hud-root");
const touchLayer = document.getElementById("touch-layer");

applyVisualSettings();

// 1. Bridge
const bridge = createBridge({
  canvas,
  onProgress(ratio, label) {
    screens.setLoadingProgress(ratio, label);
  },
  onHud(obj) {
    if (matchMode === "mock") return; // Mock driver owns HUD stream during mock gameplay
    const merged = mergeLobbyNames(obj);
    globalThis.lastHud = merged;
    hud.update(merged);
  },
  onEvent(ev) {
    if (matchMode === "mock") return;
    hud.onEvent(ev);
  },
  onData() {
    screens.refreshHeroSelect();
  },
  onState(state) {
    if (matchMode === "mock") return;
    if (state === "playing") {
      enterPlayingUi();
    } else if (state === "ended") {
      paused = false;
      screens.closeModal();
      hud.setScoreboardOpen(false);
      hud.setWaitingForHost(matchMode === "net" && !lobby.isHost());
      input.exitPointerLock();
      hud.setEndScreenVisible(true, globalThis.lastHud);
      input.syncTouchVisibility();
      releaseWakeLock();
    } else if (state === "attract") {
      if (matchMode === "solo" || matchMode === "net") {
        leavePlayingUi();
      }
    }
  },
  onNetSend(bytes) {
    lobby.sendBinary(bytes);
  },
});

// 2. Input controller
const input = createInputController({
  canvas,
  touchLayer,
  getSettings: () => settings,
  isPlaying: () => matchMode !== "attract" && screens.getScreen() === "playing",
  isPaused: () => paused || screens.getModal() !== null || hud.isOverlayOpen(),
  onSendInput(mx, my, lx, ly, buttons, device) {
    bridge.sendInput(mx, my, lx, ly, buttons, device);
  },
  onDeviceChange() {
    hud.refreshGlyphs();
  },
  onScoreboardToggle(open) {
    hud.setScoreboardOpen(open);
    input.syncTouchVisibility();
  },
  onPauseToggle() {
    togglePause();
  },
  onAugmentPick(index) {
    if (matchMode === "mock") {
      mockDriver.pickAugment(index);
      return;
    }
    const masks = [Button.AUG1, Button.AUG2, Button.AUG3];
    if (masks[index]) input.pulseButton(masks[index]);
  },
  onPointerLockChange(locked) {
    const showHint =
      matchMode !== "attract" &&
      !paused &&
      !settings.trackpadMode &&
      input.getDevice().device === 0;
    hud.setPointerLockHint(locked, showHint);
  },
});

// 3. HUD
const hud = createHud({
  root: hudRoot,
  touchLayer,
  getGameData: () => bridge.getData(),
  getSettings: () => settings,
  getDevice: () => input.getDevice(),
  onAugmentPick(index) {
    if (matchMode === "mock") {
      mockDriver.pickAugment(index);
      return;
    }
    const masks = [Button.AUG1, Button.AUG2, Button.AUG3];
    if (masks[index]) input.pulseButton(masks[index]);
  },
  onToggleScoreboard() {
    hud.toggleScoreboard();
    input.syncTouchVisibility();
  },
  onPauseClick() {
    togglePause();
  },
  onPlayAgain() {
    if (matchMode === "mock") {
      startMockPlay("hud", screens.getSelectedKit());
    } else if (matchMode === "net") {
      if (lobby.isHost()) {
        lobby.playAgain();
      }
    } else {
      startSoloMatch(lastSoloConfig.kit, lastSoloConfig.difficulty);
    }
  },
  onReturnTitle() {
    quitToTitle();
  },
  onRumble(s, w, d) {
    input.rumble(s, w, d);
  },
  onVibrate(ms) {
    input.vibrate(ms);
  },
});

// 4. Mock Driver (?mock=1)
const mockDriver = createMockDriver({
  onHud(obj) {
    globalThis.lastHud = obj;
    hud.update(obj);
  },
  onEvent(ev) {
    hud.onEvent(ev);
  },
});

// 5. Lobby Client
const lobby = createLobbyClient({
  onLobbyUpdate(state) {
    screens.setLobbyState(state);
    if (matchMode !== "net") return;
    if (state?.state === "lobby") {
      // Only the host requests a rematch. Everyone changes screens on confirmation.
      bridge.quit();
      leavePlayingUi("lobby");
    } else if (state?.players) {
      hud.setWaitingForHost(!lobby.isHost());
      for (const p of state.players) bridge.setOption(`name:${p.slot}`, p.name);
    }
  },
  onStatusChange(conn) {
    screens.setLobbyConnection(conn);
    if (conn.status === "error" && matchMode === "net") {
      bridge.quit();
      leavePlayingUi("lobby");
    }
  },
  onError(msg) {
    screens.showLobbyError(msg);
  },
  onPingUpdate(ms) {
    screens.setLobbyPing(ms);
  },
  onStartMatch({ slot, lobby: st, mock }) {
    if (mock) {
      startMockPlay("hud", st?.players?.[0]?.kit ?? 0);
      return;
    }
    matchMode = "net";
    paused = false;
    hud.resetMatch();
    if (st?.players) {
      for (const p of st.players) {
        if (typeof p.slot === "number" && p.name) {
          bridge.setOption(`name:${p.slot}`, p.name);
        }
      }
    }
    bridge.setOption("preview", -1);
    bridge.startNet(slot);
  },
  onBinaryFrame(bytes) {
    bridge.netReceive(bytes);
  },
});

// 6. Screens
const screens = createScreens({
  getGameData: () => bridge.getData(),
  getSettings: () => settings,
  updateSetting(key, value) {
    settings = { ...settings, [key]: value };
    saveSettings(settings);
    applyVisualSettings();
    applyEngineSettings(key);
    input.syncTouchVisibility();
    hud.refreshGlyphs();
  },
  resetKeybinds() {
    settings = { ...settings, keybinds: { ...DEFAULT_KEYBINDS } };
    saveSettings(settings);
    hud.refreshGlyphs();
  },
  onStartRebind(cb) {
    input.startRebind(cb);
  },
  onPreviewHero(kit) {
    bridge.setOption("preview", kit);
  },
  onStartSolo(kit, difficulty) {
    if (isMock && initialScreenParam === "mocksolo") {
      startMockPlay("hud", kit);
      return;
    }
    startSoloMatch(kit, difficulty);
  },
  async onCreateRoom(name) {
    screens.showLobbyError("");
    try {
      if (isMock) {
        lobby.connect("SUNDR", name, { mock: true });
        return;
      }
      const { code } = await lobby.createRoom();
      updateUrlRoom(code);
      lobby.connect(code, name);
    } catch (err) {
      screens.showLobbyError(err?.message || "Could not create room.");
    }
  },
  async onJoinRoom(code, name) {
    screens.showLobbyError("");
    try {
      if (isMock) {
        lobby.connect(code, name, { mock: true });
        return;
      }
      const info = await lobby.probeRoom(code);
      if (!info?.exists) {
        screens.showLobbyError(`Room ${code} was not found. Check the 5-letter code and try again.`);
        return;
      }
      updateUrlRoom(code);
      lobby.connect(code, name);
    } catch (err) {
      screens.showLobbyError(err?.message || `Could not join room ${code}.`);
    }
  },
  onLeaveLobby() {
    lobby.disconnect();
    screens.setLobbyState(null);
    screens.showLobbyError("");
    updateUrlRoom("");
  },
  onLobbyPick: (kit) => lobby.pick(kit),
  onLobbyReady: (on) => lobby.setReady(on),
  onLobbyDifficulty: (d) => lobby.setDifficulty(d),
  onLobbyStart: () => lobby.startMatch(),
  onResumeMatch() {
    setPaused(false);
  },
  onQuitMatch() {
    quitToTitle();
  },
  onRequestFullscreen() {
    toggleFullscreenAndLandscape();
  },
  getShareUrl: (code) => lobby.shareUrl(code),
});

// Expose clean debug / shot.mjs helper hooks
globalThis.SGUI = {
  showScreen: (s) => screens.showScreen(s),
  openModal: (m) => screens.openModal(m),
  closeModal: () => screens.closeModal(),
  startMock: (mode, kit) => startMockPlay(mode, kit),
  openMockLobby: () => {
    screens.showScreen("lobby");
    lobby.connect("SUNDR", settings.playerName || "Kaelen", { mock: true });
  },
  setTouchOn: (on) => {
    settings = { ...settings, touchMode: on ? "on" : "auto" };
    input.syncTouchVisibility();
    hud.refreshGlyphs();
  },
  showScoreboard: (open) => hud.setScoreboardOpen(open),
};

// ---------- Match lifecycle helpers ----------
function startSoloMatch(kit, difficulty) {
  lastSoloConfig = { kit, difficulty };
  matchMode = "solo";
  paused = false;
  hud.resetMatch();
  if (settings.playerName) {
    bridge.setOption("name:0", settings.playerName);
  }
  bridge.setOption("preview", -1);
  bridge.startSolo(kit, difficulty);
}

function startMockPlay(mode = "hud", kit = 0) {
  matchMode = "mock";
  paused = false;
  hud.resetMatch();
  bridge.setOption("preview", -1);
  enterPlayingUi();
  mockDriver.start({ mode, kit: kit < 0 ? 0 : kit });
  if (mode === "scoreboard") {
    hud.setScoreboardOpen(true);
    input.syncTouchVisibility();
  } else if (mode === "end") {
    hud.setEndScreenVisible(true, globalThis.lastHud);
    input.syncTouchVisibility();
  }
}

function enterPlayingUi() {
  screens.closeModal();
  screens.showScreen("playing");
  hud.setVisible(true);
  input.syncTouchVisibility();
  hud.refreshGlyphs();
  requestWakeLock();
  if (deviceProfile.isPhone) {
    tryLockLandscape();
  }
  if (!deviceProfile.isTouch && !settings.trackpadMode && matchMode !== "mock") {
    hud.setPointerLockHint(false, true);
  }
}

function leavePlayingUi(targetScreen = "title") {
  mockDriver.stop();
  matchMode = "attract";
  paused = false;
  bridge.setOption("pause", 0);
  input.exitPointerLock();
  hud.setVisible(false);
  input.syncTouchVisibility();
  screens.closeModal();
  screens.showScreen(targetScreen);
  releaseWakeLock();
}

function quitToTitle() {
  if (matchMode === "net") {
    lobby.disconnect();
    screens.setLobbyState(null);
    updateUrlRoom("");
  }
  bridge.quit();
  leavePlayingUi("title");
}

function togglePause() {
  if (screens.getScreen() !== "playing" || globalThis.gameState === "ended") return;
  if (screens.getModal() && screens.getModal() !== "pause") {
    screens.openModal("pause");
    return;
  }
  setPaused(!paused);
}

function setPaused(next) {
  paused = Boolean(next);
  if (matchMode === "solo") {
    bridge.setOption("pause", paused ? 1 : 0);
  }
  if (paused) {
    input.exitPointerLock();
    screens.openModal("pause");
  } else {
    screens.closeModal();
  }
  input.syncTouchVisibility();
}

function mergeLobbyNames(hudObj) {
  const st = lobby.getState();
  if (!st?.players?.length || !Array.isArray(hudObj?.heroes)) return hudObj;
  const bySlot = new Map();
  for (const p of st.players) {
    if (typeof p.slot === "number" && p.name) bySlot.set(p.slot, p.name);
  }
  if (bySlot.size === 0) return hudObj;
  for (const [slot, name] of bySlot) {
    if (hudObj.heroes[slot]) hudObj.heroes[slot].name = name;
  }
  return hudObj;
}

// ---------- Settings application ----------
function applyVisualSettings() {
  document.documentElement.classList.toggle("reduced-motion", Boolean(settings.reducedMotion));
  document.documentElement.classList.toggle("cb-high-contrast", Boolean(settings.colorblindShapes));
  document.documentElement.style.setProperty("--hud-scale", String(settings.hudScale ?? 1));
}

function applyEngineSettings(changedKey = null) {
  if (!changedKey || changedKey === "quality") {
    bridge.setOption("quality", settings.quality);
    handleResize();
  }
  if (!changedKey || changedKey === "fov") bridge.setOption("fov", settings.fov);
  if (!changedKey || changedKey === "shake") bridge.setOption("shake", settings.shake);
  if (!changedKey || changedKey === "aimAssist") bridge.setOption("aimassist", settings.aimAssist ? 1 : 0);
  if (!changedKey || changedKey === "volMaster") bridge.setVolume("master", settings.volMaster);
  if (!changedKey || changedKey === "volMusic") bridge.setVolume("music", settings.volMusic);
  if (!changedKey || changedKey === "volEffects") bridge.setVolume("sfx", settings.volEffects);
}

// ---------- Resize with DPR cap ----------
function handleResize() {
  const { w, h } = computeCanvasSize(settings.quality);
  bridge.resize(w, h);
  input.syncTouchVisibility();
}

window.addEventListener("resize", handleResize);
window.addEventListener("orientationchange", () => setTimeout(handleResize, 120));

// ---------- PWA Wake Lock, Fullscreen, Landscape Lock ----------
async function requestWakeLock() {
  try {
    if ("wakeLock" in navigator && !wakeLockSentinel) {
      wakeLockSentinel = await navigator.wakeLock.request("screen");
      wakeLockSentinel.addEventListener("release", () => {
        wakeLockSentinel = null;
      });
    }
  } catch {
    // Ignore when wake lock is disallowed.
  }
}

async function releaseWakeLock() {
  try {
    await wakeLockSentinel?.release();
  } catch {}
  wakeLockSentinel = null;
}

document.addEventListener("visibilitychange", () => {
  if (document.visibilityState === "visible" && matchMode !== "attract") {
    requestWakeLock();
  }
});

async function tryLockLandscape() {
  try {
    await screen.orientation?.lock?.("landscape");
  } catch {
    // Allowed only in fullscreen / installed PWA on most browsers.
  }
}

async function toggleFullscreenAndLandscape() {
  try {
    if (!document.fullscreenElement) {
      await document.documentElement.requestFullscreen?.();
      if (deviceProfile.isPhone) await tryLockLandscape();
    } else {
      await document.exitFullscreen?.();
    }
  } catch {
    // Ignore unsupported fullscreen environments.
  }
}

function updateUrlRoom(code) {
  try {
    const url = new URL(location.href);
    if (code) url.searchParams.set("room", code);
    else url.searchParams.delete("room");
    history.replaceState(null, "", url.toString());
  } catch {}
}

// ---------- Boot ----------
async function boot() {
  try {
    const { w, h } = computeCanvasSize(settings.quality);
    await bridge.loadAndBoot({
      width: w,
      height: h,
      quality: settings.quality,
      settings,
    });
    applyEngineSettings();
    screens.hideLoading();

    // Deep link or mock screen routing
    if (initialRoomParam) {
      screens.showScreen("lobby");
      // First visit from a friend's link: ask what to call them, then one tap joins.
      if (settings.playerName || isMock) lobby.connect(initialRoomParam, settings.playerName || "Warden", { mock: isMock });
      else screens.promptJoin(initialRoomParam);
    } else if (isMock && initialScreenParam) {
      routeMockScreen(initialScreenParam);
    } else if (isMock) {
      startMockPlay("hud", initialKitParam);
    } else {
      screens.showScreen("title");
    }
  } catch (err) {
    screens.showLoadingError(err?.message || "Failed to initialize Sundergate.");
  }
}

function routeMockScreen(name) {
  if (name === "title") {
    screens.showScreen("title");
  } else if (name === "heroes") {
    screens.setSelectedKit(initialKitParam);
    screens.showScreen("heroes");
  } else if (name === "lobby") {
    screens.showScreen("lobby");
    lobby.connect("SUNDR", settings.playerName || "Kaelen", { mock: true });
  } else if (name === "howto") {
    screens.showScreen("title");
    screens.openModal("howto");
  } else if (name === "settings") {
    screens.showScreen("title");
    screens.openModal("settings");
  } else if (["hud", "sunder", "death", "scoreboard", "end"].includes(name)) {
    startMockPlay(name, initialKitParam);
  } else {
    screens.showScreen("title");
  }
}

boot();
