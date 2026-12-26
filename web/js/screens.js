// Shell screens controller: Loading, Title, Hero Select, Play with Friends & Lobby,
// How to Play, Settings (with keybind remapper), and Pause Menu.

import { DIFFICULTIES, EPOCHS, QUALITY_LEVELS } from "./constants.js";
import {
  DASH_EMBLEM,
  TEAM_EMBLEMS,
  UI_ICONS,
  abilityEmblem,
  heroEmblem,
} from "./icons.js";
import { normalizeCode } from "./lobby.js";
import { renderQrSvg } from "./qr.js";
import { DEFAULT_KEYBINDS, formatBindLabel } from "./storage.js";

const REBIND_ACTIONS = [
  ["forward", "Move Forward"],
  ["backward", "Move Backward"],
  ["left", "Strafe Left"],
  ["right", "Strafe Right"],
  ["basic", "Basic Attack"],
  ["basicAlt", "Basic (Alt)"],
  ["ab1", "Ability 1"],
  ["ab1Alt", "Ability 1 (Alt)"],
  ["ab2", "Ability 2"],
  ["ab3", "Ability 3"],
  ["ult", "Ultimate"],
  ["jump", "Jump"],
  ["dash", "Dash"],
  ["ping", "Ping"],
  ["aug1", "Augment 1"],
  ["aug2", "Augment 2"],
  ["aug3", "Augment 3"],
  ["scoreboard", "Scoreboard"],
];

export function createScreens({
  getGameData,
  getSettings,
  updateSetting,
  resetKeybinds,
  onStartRebind,
  onPreviewHero,
  onStartSolo,
  onCreateRoom,
  onJoinRoom,
  onLeaveLobby,
  onLobbyPick,
  onLobbyReady,
  onLobbyDifficulty,
  onLobbyStart,
  onResumeMatch,
  onQuitMatch,
  onRequestFullscreen,
  getShareUrl,
}) {
  const $ = (id) => document.getElementById(id);

  let activeScreen = "title"; // title | heroes | lobby | playing
  let selectedKit = 0; // -1 = random
  let selectedDifficulty = 1; // Veteran
  let activeModal = null; // null | howto | settings | pause
  let lobbyData = null;
  let lobbyConn = { status: "idle", detail: "", code: "" };
  let lobbyPing = 0;
  let rebindingAction = null;

  // Hydrate static icons
  hydrateIcons();

  function hydrateIcons() {
    const map = [
      ["loading-crest", UI_ICONS.brand],
      ["title-crest", UI_ICONS.brand],
      ["ico-solo", UI_ICONS.solo],
      ["ico-friends", UI_ICONS.friends],
      ["ico-guide", UI_ICONS.guide],
      ["ico-settings", UI_ICONS.settings],
      ["ico-fullscreen", UI_ICONS.fullscreen],
      ["ico-rotate", UI_ICONS.rotate],
      ["ico-random", UI_ICONS.random],
      ["ico-copy-link", UI_ICONS.copy],
      ["ico-share-link", UI_ICONS.share],
      ["lobby-blue-crest", TEAM_EMBLEMS[0]],
    ];
    for (const [id, svg] of map) {
      const el = $(id);
      if (el) el.innerHTML = svg;
    }
    document.querySelectorAll("[data-close-icon]").forEach((el) => {
      el.innerHTML = UI_ICONS.close;
    });
  }

  // ---------- Loading screen ----------
  function setLoadingProgress(ratio, label) {
    const pct = Math.max(0, Math.min(100, Math.round(ratio * 100)));
    const bar = $("loading-fill");
    const txt = $("loading-status");
    const num = $("loading-pct");
    if (bar) bar.style.width = `${pct}%`;
    if (txt && label) txt.textContent = label;
    if (num) num.textContent = `${pct}%`;
  }

  function showLoadingError(message) {
    const txt = $("loading-status");
    const retry = $("loading-retry");
    if (txt) {
      txt.textContent = message;
      txt.classList.add("is-error");
    }
    if (retry) retry.hidden = false;
  }

  function hideLoading() {
    const el = $("screen-loading");
    if (!el) return;
    el.classList.add("is-done");
    setTimeout(() => {
      el.hidden = true;
    }, 360);
  }

  // ---------- Screen switching ----------
  function showScreen(name) {
    activeScreen = name;
    document.querySelectorAll(".screen").forEach((s) => {
      s.classList.toggle("is-active", s.id === `screen-${name}`);
    });

    if (name === "heroes") {
      renderHeroSelect();
      onPreviewHero(selectedKit < 0 ? 0 : selectedKit);
    } else if (name === "lobby") {
      renderLobby();
      const myHero = lobbyData?.players?.find((p) => p.id === lobbyData.myId)?.kit;
      onPreviewHero(typeof myHero === "number" && myHero >= 0 ? myHero : 0);
    } else {
      onPreviewHero(-1);
    }
  }

  function openModal(name) {
    activeModal = name;
    document.querySelectorAll(".modal").forEach((m) => {
      m.classList.toggle("is-open", m.id === `modal-${name}`);
    });
    if (name === "settings") renderSettingsValues();
    if (name === "howto") renderHowTo();
  }

  function closeModal() {
    if (rebindingAction) {
      rebindingAction = null;
      renderKeybinds();
    }
    activeModal = null;
    document.querySelectorAll(".modal").forEach((m) => m.classList.remove("is-open"));
  }

  // ---------- Hero Select ----------
  function renderHeroSelect() {
    const data = getGameData();
    const grid = $("hero-grid");
    if (grid) {
      const randomCard = `<button type="button" class="hero-tile hero-tile-rand ${selectedKit === -1 ? "is-selected" : ""}" data-kit="-1" aria-label="Random Hero">
        <span class="hero-tile-ico">${UI_ICONS.random}</span>
        <span class="hero-tile-name">RANDOM</span>
        <span class="hero-tile-role">All Mid</span>
      </button>`;

      const tiles = data.heroes
        .map((h, idx) => {
          const sel = selectedKit === idx ? "is-selected" : "";
          return `<button type="button" class="hero-tile ${sel}" data-kit="${idx}" style="--hero-accent:${h.accent}" aria-label="${esc(h.name)}, ${esc(h.role)}">
            <span class="hero-tile-ico" style="--accent-ico:${h.accent}">${heroEmblem(h.id)}</span>
            <span class="hero-tile-name">${esc(h.name)}</span>
            <span class="hero-tile-role">${esc(h.role)}</span>
          </button>`;
        })
        .join("");

      grid.innerHTML = tiles + randomCard;
      grid.querySelectorAll("[data-kit]").forEach((btn) => {
        btn.addEventListener("click", () => {
          selectedKit = Number(btn.dataset.kit);
          renderHeroSelect();
          onPreviewHero(selectedKit < 0 ? Math.floor(Math.random() * 10) : selectedKit);
        });
      });
    }

    renderHeroDossier();
    renderDifficultyPills($("solo-diff-group"), selectedDifficulty, (d) => {
      selectedDifficulty = d;
      renderHeroSelect();
    });
  }

  function renderHeroDossier() {
    const data = getGameData();
    const box = $("hero-dossier");
    if (!box) return;

    if (selectedKit < 0) {
      box.innerHTML = `
        <div class="dossier-head">
          <span class="dossier-emblem">${UI_ICONS.random}</span>
          <div>
            <div class="dossier-kicker">ALL RANDOM • ALL MID</div>
            <h2 class="dossier-name">RANDOM CHAMPION</h2>
            <p class="dossier-title">Fate assigns your kit when the Gate opens</p>
          </div>
        </div>
        <p class="dossier-blurb">Let the Rift choose one of the ten Wardens for you. Every hero starts with all three core abilities and Dash unlocked at level 1, and unlocks their Ultimate at level 5.</p>
        <div class="dossier-passive">
          <span class="badge-gold">UNIVERSAL DASH</span>
          <span class="dossier-dash-ico">${DASH_EMBLEM}</span>
          <span>Every Warden carries a 7 s directional Dash to dodge craters or recover from a knock-back.</span>
        </div>`;
      return;
    }

    const h = data.heroes[selectedKit] || data.heroes[0];
    const diffPips = [1, 2, 3]
      .map((n) => `<span class="diff-pip ${n <= h.difficulty ? "is-on" : ""}"></span>`)
      .join("");
    const slotLabels = ["BASIC", "AB 1", "AB 2", "AB 3", "ULT"];

    box.style.setProperty("--hero-accent", h.accent);
    box.innerHTML = `
      <div class="dossier-head">
        <span class="dossier-emblem" style="--accent-ico:${h.accent}">${heroEmblem(h.id)}</span>
        <div class="dossier-meta">
          <div class="dossier-tags">
            <span class="badge-role">${esc(h.role.toUpperCase())}</span>
            <span class="badge-range">${h.ranged ? "RANGED" : "MELEE"}</span>
            <span class="diff-meter" aria-label="Difficulty ${h.difficulty} of 3">DIFF ${diffPips}</span>
          </div>
          <h2 class="dossier-name">${esc(h.name)}</h2>
          <div class="dossier-title">${esc(h.title)}</div>
        </div>
      </div>
      <p class="dossier-blurb">${esc(h.blurb)}</p>
      <div class="dossier-passive">
        <span class="badge-gold">PASSIVE</span>
        <div>
          <strong>${esc(h.passive.name)}:</strong> ${esc(h.passive.desc)}
        </div>
      </div>
      <div class="dossier-abilities">
        ${h.abilities
          .map(
            (ab, k) => `<div class="dossier-ab ${k === 4 ? "is-ult" : ""}">
              <span class="dossier-ab-ico" style="--accent-ico:${h.accent}">${abilityEmblem(h.id, k)}</span>
              <div class="dossier-ab-copy">
                <div class="dossier-ab-top">
                  <span class="dossier-ab-slot">${slotLabels[k]}</span>
                  <strong>${esc(ab.name)}</strong>
                  <span class="dossier-ab-cd">${ab.cd > 0 ? `${ab.cd}s` : ""}</span>
                </div>
                <p>${esc(ab.desc)}</p>
              </div>
            </div>`
          )
          .join("")}
      </div>`;
  }

  function renderDifficultyPills(container, current, onPick, disabled = false) {
    if (!container) return;
    container.innerHTML = DIFFICULTIES.map(
      (d) => `<button type="button" class="pill-btn ${current === d.id ? "is-active" : ""}" data-diff="${d.id}" ${disabled ? "disabled" : ""} title="${esc(d.desc)}">${esc(d.name)}</button>`
    ).join("");
    if (!disabled) {
      container.querySelectorAll("[data-diff]").forEach((btn) => {
        btn.addEventListener("click", () => onPick(Number(btn.dataset.diff)));
      });
    }
  }

  // ---------- Lobby Screen ----------
  function setLobbyState(state) {
    lobbyData = state;
    if (activeScreen === "lobby") renderLobby();
  }

  function setLobbyConnection(conn) {
    lobbyConn = conn;
    if (activeScreen === "lobby") renderLobbyStatus();
  }

  function setLobbyPing(ms) {
    lobbyPing = ms;
    const el = $("lobby-ping");
    if (el) el.textContent = ms > 0 ? `${ms} ms` : "";
  }

  function showLobbyError(msg) {
    const el = $("lobby-error");
    if (!el) return;
    el.textContent = msg || "";
    el.hidden = !msg;
  }

  function promptJoin(code) {
    lobbyData = null;
    renderLobby();
    const entry = $("lobby-entry");
    if (entry) entry.dataset.invite = code;
    const codeInput = $("lobby-code-input");
    if (codeInput) codeInput.value = code;
    const joinBtn = document.querySelector("#lobby-join-form button[type=submit]");
    if (joinBtn) joinBtn.classList.add("btn-primary");
    $("btn-create-room")?.classList.remove("btn-primary");
    $("lobby-player-name")?.focus();
  }

  function renderLobbyStatus() {
    const pill = $("lobby-conn-pill");
    const detail = $("lobby-conn-detail");
    if (pill) {
      pill.dataset.state = lobbyConn.status || "idle";
      pill.textContent = (lobbyConn.status || "idle").toUpperCase();
    }
    if (detail) detail.textContent = lobbyConn.detail || "";
  }

  function renderLobby() {
    const gate = $("lobby-entry");
    const room = $("lobby-room");
    const inRoom = Boolean(lobbyData && lobbyData.code);
    if (gate) gate.hidden = inRoom;
    if (room) room.hidden = !inRoom;

    const nameInput = $("lobby-player-name");
    if (nameInput && !nameInput.value) {
      nameInput.value = getSettings().playerName || "";
    }

    renderLobbyStatus();
    if (!inRoom) return;

    const data = getGameData();
    const isHost = lobbyData.host === lobbyData.myId;
    const me = lobbyData.players.find((p) => p.id === lobbyData.myId);
    const myKit = me ? me.kit : -1;
    const myReady = Boolean(me?.ready);

    const codeEl = $("lobby-code-display");
    if (codeEl) codeEl.textContent = lobbyData.code;

    // QR Code & Share URL
    const shareUrl = getShareUrl(lobbyData.code);
    const urlText = $("lobby-share-url");
    if (urlText) urlText.textContent = shareUrl;
    const qrWrap = $("lobby-qr-wrap");
    if (qrWrap && qrWrap.dataset.url !== shareUrl) {
      qrWrap.dataset.url = shareUrl;
      qrWrap.innerHTML = renderQrSvg(shareUrl, { label: `QR code to join room ${lobbyData.code}` });
    }

    // 5 Azure Pact slots (humans + bot fill)
    const roster = $("lobby-roster");
    if (roster) {
      const slots = [];
      for (let i = 0; i < 5; i++) {
        const p = lobbyData.players[i];
        if (p) {
          const hero = p.kit >= 0 ? data.heroes[p.kit] : null;
          const ico = hero ? heroEmblem(hero.id) : UI_ICONS.random;
          const accent = hero ? hero.accent : "#d8b467";
          const hostCrown = p.id === lobbyData.host ? `<span class="host-tag" title="Host">${UI_ICONS.crown} HOST</span>` : "";
          const selfTag = p.id === lobbyData.myId ? `<span class="you-tag">YOU</span>` : "";
          const readyCls = p.ready ? "is-ready" : "";
          const connTag = p.connected === false ? `<span class="drop-tag">RECONNECTING</span>` : "";
          slots.push(`<div class="lobby-slot ${readyCls} ${p.id === lobbyData.myId ? "is-me" : ""}">
            <span class="lobby-slot-ico" style="--accent-ico:${accent}">${ico}</span>
            <div class="lobby-slot-info">
              <div class="lobby-slot-name">${esc(p.name)} ${selfTag} ${hostCrown} ${connTag}</div>
              <div class="lobby-slot-hero">${hero ? `${esc(hero.name)} — ${esc(hero.role)}` : "Random Warden"}</div>
            </div>
            <span class="ready-badge ${readyCls}">${p.ready ? `${UI_ICONS.check} READY` : "PICKING"}</span>
          </div>`);
        } else {
          slots.push(`<div class="lobby-slot is-bot">
            <span class="lobby-slot-ico">${UI_ICONS.random}</span>
            <div class="lobby-slot-info">
              <div class="lobby-slot-name">OPEN SLOT <span class="sb-bot">BOT FILL</span></div>
              <div class="lobby-slot-hero">Share room link or code to invite a friend</div>
            </div>
            <span class="ready-badge">AUTO</span>
          </div>`);
        }
      }
      roster.innerHTML = slots.join("");
    }

    // Lobby Hero Picker strip
    const picker = $("lobby-hero-strip");
    if (picker) {
      const tiles = data.heroes
        .map((h, idx) => `<button type="button" class="mini-hero-btn ${myKit === idx ? "is-selected" : ""}" data-lkit="${idx}" style="--hero-accent:${h.accent};--accent-ico:${h.accent}" title="${esc(h.name)} (${esc(h.role)})">
          ${heroEmblem(h.id)}<span>${esc(h.name.split(" ")[0])}</span>
        </button>`)
        .join("");
      const randBtn = `<button type="button" class="mini-hero-btn ${myKit === -1 ? "is-selected" : ""}" data-lkit="-1" title="Random Warden">
        ${UI_ICONS.random}<span>Random</span>
      </button>`;
      picker.innerHTML = tiles + randBtn;
      picker.querySelectorAll("[data-lkit]").forEach((btn) => {
        btn.addEventListener("click", () => {
          const kit = Number(btn.dataset.lkit);
          onLobbyPick(kit);
          onPreviewHero(kit < 0 ? 0 : kit);
        });
      });
    }

    // Host controls & Ready button
    renderDifficultyPills(
      $("lobby-diff-group"),
      lobbyData.difficulty ?? 1,
      (d) => onLobbyDifficulty(d),
      !isHost
    );

    const readyBtn = $("btn-lobby-ready");
    if (readyBtn) {
      readyBtn.classList.toggle("is-ready", myReady);
      readyBtn.innerHTML = myReady ? `${UI_ICONS.check} READY` : "MARK READY";
    }

    const startBtn = $("btn-lobby-start");
    if (startBtn) {
      startBtn.hidden = !isHost;
      const allReady = lobbyData.players.every((p) => p.ready);
      startBtn.disabled = !isHost;
      startBtn.textContent = allReady ? "START MATCH" : "START MATCH (FORCE)";
    }

    const shareBtn = $("btn-share-link");
    if (shareBtn) {
      shareBtn.hidden = typeof navigator.share !== "function";
    }
  }

  // ---------- How to Play ----------
  function renderHowTo() {
    const epList = $("howto-epochs");
    if (epList && !epList.dataset.built) {
      epList.dataset.built = "1";
      epList.innerHTML = EPOCHS.map(
        (ep) => `<div class="epoch-card" style="--ep-color:${ep.color}">
          <div class="epoch-card-top">
            <strong>${ep.id}. ${ep.name}</strong>
            <span>DEPTH ${ep.depth}+</span>
          </div>
          <p>${ep.desc}</p>
        </div>`
      ).join("");
    }
  }

  // ---------- Settings ----------
  function renderSettingsValues() {
    const s = getSettings();
    const setRange = (id, val, fmt) => {
      const el = $(id);
      const out = $(`${id}-val`);
      if (el) el.value = String(val);
      if (out) out.textContent = fmt(val);
    };
    const setCheck = (id, val) => {
      const el = $(id);
      if (el) el.checked = Boolean(val);
    };
    const setSelect = (id, val) => {
      const el = $(id);
      if (el) el.value = String(val);
    };

    // Audio
    setRange("set-vol-master", s.volMaster, (v) => `${Math.round(v * 100)}%`);
    setRange("set-vol-music", s.volMusic, (v) => `${Math.round(v * 100)}%`);
    setRange("set-vol-effects", s.volEffects, (v) => `${Math.round(v * 100)}%`);

    // Video
    const qGroup = $("set-quality-group");
    if (qGroup) {
      qGroup.innerHTML = QUALITY_LEVELS.map(
        (q) => `<button type="button" class="pill-btn ${s.quality === q.id ? "is-active" : ""}" data-qual="${q.id}" title="${q.desc}">${q.label}</button>`
      ).join("");
      qGroup.querySelectorAll("[data-qual]").forEach((btn) => {
        btn.addEventListener("click", () => {
          updateSetting("quality", Number(btn.dataset.qual));
          renderSettingsValues();
        });
      });
    }
    setRange("set-fov", s.fov, (v) => `${Math.round(v)}°`);
    setRange("set-shake", s.shake, (v) => `${Math.round(v * 100)}%`);
    setCheck("set-show-stats", s.showStats);

    // Controls
    setRange("set-mouse-sens", s.mouseSens, (v) => `${Number(v).toFixed(2)}x`);
    setCheck("set-invert-y", s.invertY);
    setCheck("set-aim-assist", s.aimAssist);
    setCheck("set-trackpad", s.trackpadMode);
    setCheck("set-tap-attack", s.tapToAttack);
    setRange("set-arrow-speed", s.arrowLookSpeed, (v) => `${Number(v).toFixed(1)}`);
    setRange("set-pad-deadzone", s.padDeadzone, (v) => `${Math.round(v * 100)}%`);
    setRange("set-pad-curve", s.padCurve, (v) => Number(v).toFixed(1));
    setRange("set-pad-sens", s.padSens, (v) => `${Number(v).toFixed(2)}x`);
    setCheck("set-pad-rumble", s.padRumble);
    setSelect("set-pad-glyphs", s.padGlyphs);

    // Touch
    setSelect("set-touch-mode", s.touchMode);
    setRange("set-touch-scale", s.touchScale, (v) => `${Math.round(v * 100)}%`);
    setRange("set-touch-opacity", s.touchOpacity, (v) => `${Math.round(v * 100)}%`);
    setRange("set-touch-look", s.touchLookSens, (v) => `${Number(v).toFixed(2)}x`);
    setCheck("set-touch-left", s.touchLeftHanded);
    setCheck("set-touch-haptics", s.touchHaptics);

    // Accessibility
    setCheck("set-reduced-motion", s.reducedMotion);
    setCheck("set-cb-shapes", s.colorblindShapes);
    setRange("set-hud-scale", s.hudScale, (v) => `${Math.round(v * 100)}%`);

    renderKeybinds();
  }

  function renderKeybinds() {
    const list = $("keybind-list");
    if (!list) return;
    const kb = getSettings().keybinds || DEFAULT_KEYBINDS;
    list.innerHTML = REBIND_ACTIONS.map(([act, label]) => {
      const listening = rebindingAction === act;
      const val = listening ? "PRESS KEY..." : formatBindLabel(kb[act]);
      return `<div class="kb-row">
        <span>${label}</span>
        <button type="button" class="kb-btn ${listening ? "is-listening" : ""}" data-rebind="${act}">${val}</button>
      </div>`;
    }).join("");

    list.querySelectorAll("[data-rebind]").forEach((btn) => {
      btn.addEventListener("click", () => {
        const act = btn.dataset.rebind;
        rebindingAction = act;
        renderKeybinds();
        onStartRebind((code) => {
          if (code) {
            const cur = { ...getSettings().keybinds, [act]: code };
            updateSetting("keybinds", cur);
          }
          rebindingAction = null;
          renderKeybinds();
        });
      });
    });
  }

  // ---------- Wire static DOM events ----------
  function bindEvents() {
    // Portrait hint dismiss
    $("portrait-dismiss")?.addEventListener("click", () => {
      $("portrait-hint")?.classList.add("is-dismissed");
    });

    // Title actions
    $("btn-play-solo")?.addEventListener("click", () => showScreen("heroes"));
    $("btn-play-friends")?.addEventListener("click", () => showScreen("lobby"));
    $("btn-how-to-play")?.addEventListener("click", () => openModal("howto"));
    $("btn-settings")?.addEventListener("click", () => openModal("settings"));
    $("btn-fullscreen")?.addEventListener("click", () => onRequestFullscreen());

    // Quick join on Title
    const quickForm = $("title-quick-join");
    quickForm?.addEventListener("submit", (e) => {
      e.preventDefault();
      const input = $("title-room-code");
      const code = normalizeCode(input?.value);
      if (code.length < 4) return;
      showScreen("lobby");
      if (getSettings().playerName) onJoinRoom(code, getSettings().playerName);
      else promptJoin(code);
    });
    // Enter in the name box joins the invited room.
    $("lobby-player-name")?.addEventListener("keydown", (e) => {
      if (e.key === "Enter" && $("lobby-entry")?.dataset.invite) $("lobby-join-form")?.requestSubmit();
    });

    // Hero select actions
    $("btn-heroes-back")?.addEventListener("click", () => showScreen("title"));
    $("btn-heroes-start")?.addEventListener("click", () => {
      onStartSolo(selectedKit, selectedDifficulty);
    });

    // Lobby actions
    $("btn-lobby-back")?.addEventListener("click", () => {
      onLeaveLobby();
      showScreen("title");
    });
    $("btn-create-room")?.addEventListener("click", () => {
      const name = ($("lobby-player-name")?.value || "").trim().slice(0, 20);
      if (name) updateSetting("playerName", name);
      onCreateRoom(name || "Warden");
    });
    $("lobby-join-form")?.addEventListener("submit", (e) => {
      e.preventDefault();
      const code = normalizeCode($("lobby-code-input")?.value);
      const name = ($("lobby-player-name")?.value || "").trim().slice(0, 20);
      if (name) updateSetting("playerName", name);
      if (code.length < 4) {
        showLobbyError("Enter a valid 5-letter room code.");
        return;
      }
      onJoinRoom(code, name || "Warden");
    });
    $("btn-copy-link")?.addEventListener("click", async () => {
      const url = getShareUrl(lobbyData?.code || "");
      try {
        await navigator.clipboard.writeText(url);
        flashButtonText($("btn-copy-link"), `${UI_ICONS.check} LINK COPIED`);
      } catch {
        flashButtonText($("btn-copy-link"), "SELECT URL TO COPY");
      }
    });
    $("btn-share-link")?.addEventListener("click", async () => {
      const url = getShareUrl(lobbyData?.code || "");
      try {
        await navigator.share({
          title: "Sundergate — Join My Match",
          text: `Join my Sundergate squad (Room ${lobbyData?.code})`,
          url,
        });
      } catch {
        // User cancelled share sheet.
      }
    });
    $("btn-lobby-ready")?.addEventListener("click", () => {
      const me = lobbyData?.players?.find((p) => p.id === lobbyData.myId);
      onLobbyReady(!me?.ready);
    });
    $("btn-lobby-start")?.addEventListener("click", () => onLobbyStart());
    $("btn-lobby-leave")?.addEventListener("click", () => {
      onLeaveLobby();
      renderLobby();
    });

    // Modal tabs & close buttons
    document.querySelectorAll("[data-close-modal]").forEach((btn) => {
      btn.addEventListener("click", () => {
        const wasPause = activeModal === "pause";
        closeModal();
        if (wasPause) onResumeMatch();
      });
    });
    document.querySelectorAll(".modal").forEach((modal) => {
      modal.addEventListener("click", (e) => {
        if (e.target === modal) {
          const wasPause = activeModal === "pause";
          closeModal();
          if (wasPause) onResumeMatch();
        }
      });
    });
    document.querySelectorAll(".tab-bar").forEach((bar) => {
      const tabs = Array.from(bar.querySelectorAll("[role='tab']"));
      tabs.forEach((tab) => {
        tab.addEventListener("click", () => {
          const panelId = tab.getAttribute("aria-controls");
          tabs.forEach((t) => t.setAttribute("aria-selected", t === tab ? "true" : "false"));
          const modalBody = bar.closest(".modal-card");
          modalBody?.querySelectorAll("[role='tabpanel']").forEach((p) => {
            p.hidden = p.id !== panelId;
          });
        });
      });
    });

    // Pause menu buttons
    $("btn-pause-resume")?.addEventListener("click", () => {
      closeModal();
      onResumeMatch();
    });
    $("btn-pause-settings")?.addEventListener("click", () => openModal("settings"));
    $("btn-pause-howto")?.addEventListener("click", () => openModal("howto"));
    $("btn-pause-quit")?.addEventListener("click", () => {
      closeModal();
      onQuitMatch();
    });

    // Settings inputs
    const bindRange = (id, key, fmt) => {
      $(id)?.addEventListener("input", (e) => {
        const v = Number(e.target.value);
        updateSetting(key, v);
        const out = $(`${id}-val`);
        if (out) out.textContent = fmt(v);
      });
    };
    const bindCheck = (id, key) => {
      $(id)?.addEventListener("change", (e) => updateSetting(key, Boolean(e.target.checked)));
    };
    const bindSelect = (id, key) => {
      $(id)?.addEventListener("change", (e) => updateSetting(key, e.target.value));
    };

    bindRange("set-vol-master", "volMaster", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-vol-music", "volMusic", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-vol-effects", "volEffects", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-fov", "fov", (v) => `${Math.round(v)}°`);
    bindRange("set-shake", "shake", (v) => `${Math.round(v * 100)}%`);
    bindCheck("set-show-stats", "showStats");

    bindRange("set-mouse-sens", "mouseSens", (v) => `${Number(v).toFixed(2)}x`);
    bindCheck("set-invert-y", "invertY");
    bindCheck("set-aim-assist", "aimAssist");
    bindCheck("set-trackpad", "trackpadMode");
    bindCheck("set-tap-attack", "tapToAttack");
    bindRange("set-arrow-speed", "arrowLookSpeed", (v) => `${Number(v).toFixed(1)}`);
    bindRange("set-pad-deadzone", "padDeadzone", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-pad-curve", "padCurve", (v) => Number(v).toFixed(1));
    bindRange("set-pad-sens", "padSens", (v) => `${Number(v).toFixed(2)}x`);
    bindCheck("set-pad-rumble", "padRumble");
    bindSelect("set-pad-glyphs", "padGlyphs");

    bindSelect("set-touch-mode", "touchMode");
    bindRange("set-touch-scale", "touchScale", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-touch-opacity", "touchOpacity", (v) => `${Math.round(v * 100)}%`);
    bindRange("set-touch-look", "touchLookSens", (v) => `${Number(v).toFixed(2)}x`);
    bindCheck("set-touch-left", "touchLeftHanded");
    bindCheck("set-touch-haptics", "touchHaptics");

    bindCheck("set-reduced-motion", "reducedMotion");
    bindCheck("set-cb-shapes", "colorblindShapes");
    bindRange("set-hud-scale", "hudScale", (v) => `${Math.round(v * 100)}%`);

    $("btn-reset-binds")?.addEventListener("click", () => {
      resetKeybinds();
      renderKeybinds();
    });

    $("loading-retry")?.addEventListener("click", () => location.reload());
  }

  bindEvents();

  return {
    setLoadingProgress,
    showLoadingError,
    hideLoading,
    showScreen,
    getScreen: () => activeScreen,
    openModal,
    closeModal,
    getModal: () => activeModal,
    setLobbyState,
    setLobbyConnection,
    setLobbyPing,
    showLobbyError,
    promptJoin,
    setSelectedKit(kit) {
      selectedKit = kit;
      if (activeScreen === "heroes") renderHeroSelect();
    },
    getSelectedKit: () => selectedKit,
    getSelectedDifficulty: () => selectedDifficulty,
    refreshHeroSelect: () => {
      if (activeScreen === "heroes") renderHeroSelect();
      if (activeScreen === "lobby") renderLobby();
    },
  };
}

function flashButtonText(btn, html) {
  if (!btn) return;
  const orig = btn.innerHTML;
  btn.innerHTML = html;
  btn.classList.add("is-flash");
  setTimeout(() => {
    btn.innerHTML = orig;
    btn.classList.remove("is-flash");
  }, 1800);
}

function esc(s) {
  return String(s ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}
