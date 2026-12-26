// High-performance 15Hz DOM-diffed HUD with 60fps cooldown sweep interpolation,
// kill feed, announcer banners, minimap strip, augment cards, death panel, scoreboard, and end-of-match awards.

import {
  EPOCHS,
  EventType,
  RARITY_NAMES,
  STATUS_META,
  Team,
  formatClock,
} from "./constants.js";
import {
  DASH_EMBLEM,
  PAD_GLYPHS,
  STATUS_ICONS,
  TEAM_EMBLEMS,
  UI_ICONS,
  abilityEmblem,
  heroEmblem,
} from "./icons.js";
import { formatBindLabel } from "./storage.js";

const STREAK_LABELS = [
  "", "", "KILL STREAK",
  "KILLING SPREE",
  "RAMPAGE",
  "UNSTOPPABLE",
  "GODLIKE",
  "SUNDERING LEGEND",
];

const STRUCT_NAMES = [
  "AZURE OUTER TOWER",
  "AZURE INNER TOWER",
  "AZURE GATE",
  "EMBER OUTER TOWER",
  "EMBER INNER TOWER",
  "EMBER GATE",
];

export function createHud({
  root,
  touchLayer,
  getGameData,
  getSettings,
  getDevice,
  onAugmentPick,
  onToggleScoreboard,
  onPauseClick,
  onPlayAgain,
  onReturnTitle,
  onRumble,
  onVibrate,
}) {
  const $ = (sel) => root.querySelector(sel);

  // Cached DOM references
  const els = {
    scoreBlue: $("#hud-score-blue"),
    scoreRed: $("#hud-score-red"),
    clock: $("#hud-clock"),
    clockBtn: $("#hud-clock-btn"),
    suddenTag: $("#hud-sudden-tag"),
    epochName: $("#hud-epoch-name"),
    epochBar: $("#hud-epoch-fill"),
    epochDepth: $("#hud-epoch-depth"),
    structsBlue: [$("#hud-st-0"), $("#hud-st-1"), $("#hud-st-2")],
    structsRed: [$("#hud-st-3"), $("#hud-st-4"), $("#hud-st-5")],
    minimap: $("#hud-minimap-canvas"),
    sunderBanner: $("#hud-sunder-banner"),
    sunderTitle: $("#hud-sunder-title"),
    sunderSub: $("#hud-sunder-sub"),
    sunderBar: $("#hud-sunder-fill"),
    announcer: $("#hud-announcer"),
    announcerKicker: $("#hud-announcer-kicker"),
    announcerText: $("#hud-announcer-text"),
    killfeed: $("#hud-killfeed"),
    fps: $("#hud-fps"),
    ping: $("#hud-ping"),
    statsBox: $("#hud-stats"),
    crosshair: $("#hud-crosshair"),
    crosshairDist: $("#hud-aim-dist"),
    hitmarker: $("#hud-hitmarker"),
    damageVignette: $("#hud-damage-vignette"),
    levelNum: $("#hud-level-num"),
    xpRing: $("#hud-xp-ring"),
    heroIcon: $("#hud-hero-icon"),
    hpFill: $("#hud-hp-fill"),
    shieldFill: $("#hud-shield-fill"),
    hpText: $("#hud-hp-text"),
    kdaText: $("#hud-kda-text"),
    passiveWrap: $("#hud-passive-wrap"),
    passiveLabel: $("#hud-passive-label"),
    passiveFill: $("#hud-passive-fill"),
    passiveVal: $("#hud-passive-val"),
    statusBar: $("#hud-statuses"),
    abilitySlots: Array.from(root.querySelectorAll(".ab-slot")),
    augmentsWrap: $("#hud-augments"),
    augmentCards: Array.from(root.querySelectorAll(".aug-card")),
    augmentQueue: $("#hud-aug-queue"),
    deathPanel: $("#hud-death-panel"),
    deathTimer: $("#hud-death-timer"),
    deathKiller: $("#hud-death-killer"),
    scoreboard: $("#hud-scoreboard"),
    sbBlueRows: $("#sb-blue-rows"),
    sbRedRows: $("#sb-red-rows"),
    sbBlueScore: $("#sb-blue-score"),
    sbRedScore: $("#sb-red-score"),
    sbMeta: $("#sb-meta"),
    endOverlay: $("#hud-end-overlay"),
    endVerdict: $("#end-verdict"),
    endSub: $("#end-sub"),
    endScoreBlue: $("#end-score-blue"),
    endScoreRed: $("#end-score-red"),
    endDuration: $("#end-duration"),
    endAwards: $("#end-awards"),
    endBlueRows: $("#end-blue-rows"),
    endRedRows: $("#end-red-rows"),
    endPlayAgain: $("#end-play-again"),
    endReturnTitle: $("#end-return-title"),
    pauseBtn: $("#hud-pause-btn"),
    lockHint: $("#hud-lock-hint"),
    auto: $("#hud-auto"),
  };

  // Touch ability slot DOM references for mirrored cooldown sweeps
  const touchSlotEls = touchLayer
    ? [
        touchLayer.querySelector("#touch-btn-basic"),
        touchLayer.querySelector("[data-touch-btn='ab1']"),
        touchLayer.querySelector("[data-touch-btn='ab2']"),
        touchLayer.querySelector("[data-touch-btn='ab3']"),
        touchLayer.querySelector("[data-touch-btn='ult']"),
        touchLayer.querySelector("[data-touch-btn='dash']"),
      ]
    : [];

  // Static icon hydration
  const blueCrestEl = $("#hud-crest-blue");
  const redCrestEl = $("#hud-crest-red");
  if (blueCrestEl) blueCrestEl.innerHTML = TEAM_EMBLEMS[0];
  if (redCrestEl) redCrestEl.innerHTML = TEAM_EMBLEMS[1];
  if (els.pauseBtn) els.pauseBtn.innerHTML = UI_ICONS.settings;

  const minimapCtx = els.minimap?.getContext("2d") || null;

  // Diff cache — prevents redundant DOM mutations
  const cache = {
    visible: false,
    kit: -1,
    scoreBlue: -1,
    scoreRed: -1,
    clock: "",
    sudden: -1,
    epoch: -1,
    depthPct: -1,
    depthText: "",
    sunderPhase: "",
    sunderPct: -1,
    hpKey: "",
    kdaKey: "",
    level: -1,
    xpDash: "",
    passiveKey: "",
    statusKey: "",
    offerKey: "",
    aimKey: "",
    fps: -1,
    ping: -1,
    alive: true,
    respawnText: "",
    structKeys: new Array(6).fill(""),
    cdDomText: new Array(6).fill(""),
    cdDomState: new Array(6).fill(""),
    cdDomCharges: new Array(6).fill(""),
    touchCdText: new Array(6).fill(""),
    glyphKey: "",
    scoreboardOpen: false,
    endShown: false,
    firstBloodDone: false,
    lastKillerText: "",
    lastHud: null,
  };

  // Smooth 60fps cooldown state
  const cdState = Array.from({ length: 6 }, () => ({
    left: 0,
    total: 1,
    charges: 1,
    at: 0,
  }));

  let hitMarkerUntil = 0;
  let hitMarkerCrit = false;
  let damageFlashUntil = 0;

  // Kill feed & Announcer queues
  const killEntries = [];
  const announcerQueue = [];
  let announcerActiveUntil = 0;

  // Button wiring
  els.clockBtn?.addEventListener("click", () => onToggleScoreboard());
  els.scoreboard?.addEventListener("click", () => onToggleScoreboard());
  els.pauseBtn?.addEventListener("click", () => onPauseClick());
  els.endPlayAgain?.addEventListener("click", () => onPlayAgain());
  els.endReturnTitle?.addEventListener("click", () => onReturnTitle());
  els.augmentCards.forEach((card, i) => {
    card.addEventListener("click", () => onAugmentPick(i));
  });

  function setVisible(show) {
    if (cache.visible === show) return;
    cache.visible = show;
    root.classList.toggle("is-visible", show);
    if (!show) {
      setScoreboardOpen(false);
      setEndScreenVisible(false);
    }
  }

  function resetMatch() {
    cache.firstBloodDone = false;
    cache.lastHud = null;
    cache.lastKillerText = "";
    cache.endShown = false;
    killEntries.length = 0;
    announcerQueue.length = 0;
    announcerActiveUntil = 0;
    if (els.killfeed) els.killfeed.innerHTML = "";
    els.announcer?.classList.remove("is-showing");
    setEndScreenVisible(false);
    setScoreboardOpen(false);
  }

  function setPointerLockHint(locked, showHint) {
    if (!els.lockHint) return;
    els.lockHint.classList.toggle("is-visible", Boolean(showHint && !locked));
  }

  function setScoreboardOpen(open) {
    cache.scoreboardOpen = Boolean(open);
    els.scoreboard?.classList.toggle("is-open", cache.scoreboardOpen);
    if (cache.scoreboardOpen && cache.lastHud) {
      renderScoreboard(cache.lastHud);
    }
  }

  function setEndScreenVisible(show, hud = cache.lastHud) {
    cache.endShown = Boolean(show);
    els.endOverlay?.classList.toggle("is-open", cache.endShown);
    if (cache.endShown && hud) {
      renderEndScreen(hud);
    }
  }

  function getGlyphForSlot(slotIdx) {
    const { device, padType } = getDevice();
    const kb = getSettings().keybinds;
    if (device === 1) {
      const g = PAD_GLYPHS[padType] || PAD_GLYPHS.ps;
      return [g.basic, g.ab1, g.ab2, g.ab3, g.ult, g.dash][slotIdx] || "";
    }
    if (device === 2) {
      return ["FIRE", "1", "2", "3", "ULT", "DASH"][slotIdx];
    }
    const keys = [kb.basic, kb.ab1, kb.ab2, kb.ab3, kb.ult, kb.dash];
    return formatBindLabel(keys[slotIdx]);
  }

  function getAugmentGlyph(idx) {
    const { device, padType } = getDevice();
    if (device === 1) {
      const g = PAD_GLYPHS[padType] || PAD_GLYPHS.ps;
      return [g.aug1, g.aug2, g.aug3][idx];
    }
    if (device === 2) return "TAP";
    const kb = getSettings().keybinds;
    return formatBindLabel([kb.aug1, kb.aug2, kb.aug3][idx]);
  }

  function refreshGlyphs() {
    const { device, padType } = getDevice();
    const kb = getSettings().keybinds;
    const key = `${device}:${padType}:${kb.basic}:${kb.ab1}:${kb.ab2}:${kb.ab3}:${kb.ult}:${kb.dash}:${kb.aug1}:${kb.aug2}:${kb.aug3}`;
    if (key === cache.glyphKey) return;
    cache.glyphKey = key;

    els.abilitySlots.forEach((slotEl, i) => {
      const gEl = slotEl.querySelector(".ab-key");
      if (gEl) gEl.innerHTML = getGlyphForSlot(i);
    });
    els.augmentCards.forEach((card, i) => {
      const gEl = card.querySelector(".aug-key");
      if (gEl) gEl.textContent = getAugmentGlyph(i);
    });
  }

  function applyHeroIcons(kitIdx) {
    if (kitIdx === cache.kit || kitIdx < 0) return;
    cache.kit = kitIdx;
    const data = getGameData();
    const hero = data.heroes[kitIdx] || data.heroes[0];
    if (!hero) return;

    root.style.setProperty("--hero-accent", hero.accent);
    if (els.heroIcon) {
      els.heroIcon.innerHTML = heroEmblem(hero.id);
      els.heroIcon.style.setProperty("--accent-ico", hero.accent);
    }
    if (els.passiveLabel) {
      els.passiveLabel.textContent = hero.passiveMeter || hero.passive?.name?.toUpperCase() || "PASSIVE";
    }

    els.abilitySlots.forEach((slotEl, idx) => {
      const icoEl = slotEl.querySelector(".ab-ico");
      const nameEl = slotEl.querySelector(".ab-name");
      if (icoEl) {
        icoEl.innerHTML = idx === 5 ? DASH_EMBLEM : abilityEmblem(hero.id, idx);
        icoEl.style.setProperty("--accent-ico", hero.accent);
      }
      if (nameEl) {
        nameEl.textContent = idx === 5 ? "Dash" : hero.abilities[idx]?.name || "";
      }
    });

    touchSlotEls.forEach((btn, idx) => {
      if (!btn) return;
      const icoEl = btn.querySelector(".touch-ico");
      if (icoEl) {
        icoEl.innerHTML = idx === 5 ? DASH_EMBLEM : abilityEmblem(hero.id, idx);
        icoEl.style.setProperty("--accent-ico", hero.accent);
      }
    });
  }

  // ---------- 15Hz HUD snapshot update ----------
  function update(hud) {
    if (!hud) return;
    cache.lastHud = hud;
    // A late join or resync may have missed the first hero death entirely.
    if (hud.me && !cache.firstBloodDone && hud.heroes?.some(h => h.d > 0)) cache.firstBloodDone = true;

    els.auto?.classList.toggle("is-visible", Boolean(hud.me?.auto && hud.me.alive && hud.phase === 1));
    const settings = getSettings();
    const showStats = Boolean(settings.showStats);
    if (els.statsBox) els.statsBox.classList.toggle("is-hidden", !showStats);

    if (showStats) {
      const fps = Math.round(hud.fps || 0);
      const ping = Math.round(hud.ping || 0);
      if (fps !== cache.fps && els.fps) {
        cache.fps = fps;
        els.fps.textContent = `${fps} FPS`;
      }
      if (ping !== cache.ping && els.ping) {
        cache.ping = ping;
        els.ping.textContent = ping > 0 ? `${ping} MS` : "LOCAL";
      }
    }

    // Score & Clock
    const sb = hud.score?.[0] ?? 0;
    const sr = hud.score?.[1] ?? 0;
    if (sb !== cache.scoreBlue && els.scoreBlue) {
      cache.scoreBlue = sb;
      els.scoreBlue.textContent = String(sb);
    }
    if (sr !== cache.scoreRed && els.scoreRed) {
      cache.scoreRed = sr;
      els.scoreRed.textContent = String(sr);
    }
    const clk = formatClock(hud.t);
    if (clk !== cache.clock && els.clock) {
      cache.clock = clk;
      els.clock.textContent = clk;
    }
    const sd = hud.suddenDeath ? 1 : 0;
    if (sd !== cache.sudden && els.suddenTag) {
      cache.sudden = sd;
      els.suddenTag.classList.toggle("is-active", sd === 1);
    }

    // Epoch & Depth bar
    const epochIdx = Math.max(0, Math.min(EPOCHS.length - 1, hud.epoch | 0));
    const ep = EPOCHS[epochIdx];
    if (epochIdx !== cache.epoch) {
      cache.epoch = epochIdx;
      if (els.epochName) {
        els.epochName.textContent = ep.name;
        els.epochName.style.color = ep.color;
      }
      if (els.epochBar) els.epochBar.style.background = ep.color;
    }
    const depth = Number(hud.depth || 0);
    const pct = Math.max(0, Math.min(100, Math.round(((depth - ep.depth) / Math.max(1, ep.next - ep.depth)) * 100)));
    if (pct !== cache.depthPct && els.epochBar) {
      cache.depthPct = pct;
      els.epochBar.style.width = `${pct}%`;
    }
    const depthTxt = `DEPTH ${depth.toFixed(1)}`;
    if (depthTxt !== cache.depthText && els.epochDepth) {
      cache.depthText = depthTxt;
      els.epochDepth.textContent = depthTxt;
    }

    // Sundering banner (sunder 0..1 across 10s: 0..0.3 warn, 0.3..0.5 blast, 0.5..1.0 rebuild)
    const sunder = Number(hud.sunder || 0);
    updateSunderBanner(sunder, epochIdx);

    // Structure pips
    if (Array.isArray(hud.structs)) {
      const pipEls = [...els.structsBlue, ...els.structsRed];
      for (let i = 0; i < 6; i++) {
        const st = hud.structs[i];
        const el = pipEls[i];
        if (!st || !el) continue;
        const hpPct = Math.round(Math.max(0, Math.min(1, st.hp || 0)) * 100);
        const key = `${st.alive ? 1 : 0}:${st.vulnerable ? 1 : 0}:${hpPct}`;
        if (key !== cache.structKeys[i]) {
          cache.structKeys[i] = key;
          el.classList.toggle("is-dead", !st.alive);
          el.classList.toggle("is-vuln", Boolean(st.alive && st.vulnerable));
          const fill = el.querySelector(".st-fill");
          if (fill) fill.style.width = `${st.alive ? hpPct : 0}%`;
        }
      }
    }

    // Crosshair aim highlight
    const aimEnemy = Boolean(hud.aim?.enemy);
    const aimDist = hud.aim?.dist > 0 ? Math.round(hud.aim.dist) : 0;
    const aimKey = `${aimEnemy ? 1 : 0}:${aimDist}`;
    if (aimKey !== cache.aimKey) {
      cache.aimKey = aimKey;
      els.crosshair?.classList.toggle("is-enemy", aimEnemy);
      if (els.crosshairDist) {
        els.crosshairDist.textContent = aimEnemy && aimDist > 0 ? `${aimDist}m` : "";
      }
    }

    // Local hero vitals & abilities
    const me = hud.me;
    if (me) {
      applyHeroIcons(me.kit);
      refreshGlyphs();

      const hp = Math.max(0, Math.round(me.hp || 0));
      const maxHp = Math.max(1, Math.round(me.maxHp || 1));
      const shield = Math.max(0, Math.round(me.shield || 0));
      const hpKey = `${hp}/${maxHp}+${shield}`;
      if (hpKey !== cache.hpKey) {
        cache.hpKey = hpKey;
        const totalPool = Math.max(maxHp, hp + shield);
        if (els.hpFill) els.hpFill.style.width = `${(hp / totalPool) * 100}%`;
        if (els.shieldFill) els.shieldFill.style.width = `${(shield / totalPool) * 100}%`;
        if (els.hpText) {
          els.hpText.innerHTML =
            shield > 0
              ? `<strong>${hp}</strong> <span class="hp-sh">+${shield}</span> <span class="hp-max">/ ${maxHp}</span>`
              : `<strong>${hp}</strong> <span class="hp-max">/ ${maxHp}</span>`;
        }
      }

      const kdaKey = `${me.kills || 0}/${me.deaths || 0}/${me.assists || 0}`;
      if (kdaKey !== cache.kdaKey && els.kdaText) {
        cache.kdaKey = kdaKey;
        els.kdaText.textContent = `${me.kills || 0} / ${me.deaths || 0} / ${me.assists || 0}`;
      }

      const lv = me.level || 1;
      if (lv !== cache.level && els.levelNum) {
        cache.level = lv;
        els.levelNum.textContent = String(lv);
      }
      const xp = Math.max(0, Math.min(1, Number(me.xp || 0)));
      const circumference = 125.66; // 2 * PI * 20
      const dash = (circumference * (1 - xp)).toFixed(1);
      if (dash !== cache.xpDash && els.xpRing) {
        cache.xpDash = dash;
        els.xpRing.style.strokeDashoffset = dash;
      }

      // Passive meter
      const pVal = Math.max(0, Math.min(1, Number(me.passive || 0)));
      const pPct = Math.round(pVal * 100);
      const pKey = `${me.kit}:${pPct}`;
      if (pKey !== cache.passiveKey) {
        cache.passiveKey = pKey;
        if (els.passiveFill) els.passiveFill.style.width = `${pPct}%`;
        if (els.passiveVal) {
          // Kitsura shows tails out of 9; Volta shows stacks out of 4; others show %
          if (me.kit === 7) els.passiveVal.textContent = `${Math.round(pVal * 9)}/9`;
          else if (me.kit === 5) els.passiveVal.textContent = `${Math.round(pVal * 4)}/4`;
          else els.passiveVal.textContent = `${pPct}%`;
        }
        els.passiveWrap?.classList.toggle("is-charged", pPct >= 95);
      }

      // Status effects
      const statuses = Array.isArray(me.status) ? me.status : [];
      const stKey = statuses.map((s) => `${s[0]}:${Number(s[1]).toFixed(1)}`).join("|");
      if (stKey !== cache.statusKey && els.statusBar) {
        cache.statusKey = stKey;
        els.statusBar.innerHTML = statuses
          .map(([type, sec]) => {
            const meta = STATUS_META[type];
            if (!meta) return "";
            const ico = STATUS_ICONS[meta.key] || "";
            return `<span class="status-pill status-${meta.tone}">${ico}<span>${meta.label}</span>${Number(sec) < 90 ? `<b>${Number(sec).toFixed(1)}s</b>` : ""}</span>`;
          })
          .join("");
      }

      // Sync cooldown targets for 60fps sweep interpolation
      if (Array.isArray(me.cd)) {
        const now = performance.now();
        for (let i = 0; i < 6; i++) {
          const c = me.cd[i];
          if (!c) continue;
          cdState[i].left = Number(c.left || 0);
          cdState[i].total = Number(c.total ?? 0);
          cdState[i].charges = Number(c.charges ?? 1);
          cdState[i].at = now;
        }
      }

      // Augment offers (non-blocking)
      updateAugments(me.offer, me.offers || 0);

      // Death panel
      const alive = Boolean(me.alive);
      if (alive !== cache.alive) {
        cache.alive = alive;
        els.deathPanel?.classList.toggle("is-visible", !alive);
        root.classList.toggle("is-dead", !alive);
      }
      if (!alive) {
        const rTxt = `${Math.max(0, Number(me.respawn || 0)).toFixed(1)}s`;
        if (rTxt !== cache.respawnText && els.deathTimer) {
          cache.respawnText = rTxt;
          els.deathTimer.textContent = rTxt;
        }
        if (els.deathKiller) {
          els.deathKiller.textContent = cache.lastKillerText || "SPECTATING ALLY";
        }
      }
    }

    // Minimap canvas redraw (15Hz)
    drawMinimap(hud);

    // Live scoreboard update while open
    if (cache.scoreboardOpen) {
      renderScoreboard(hud);
    }
  }

  function updateSunderBanner(sunder, epochIdx) {
    if (!els.sunderBanner) return;
    if (sunder <= 0.001 || sunder >= 0.999) {
      if (cache.sunderPhase !== "") {
        cache.sunderPhase = "";
        els.sunderBanner.classList.remove("is-visible", "phase-warn", "phase-blast", "phase-rebuild");
      }
      return;
    }

    const nextEp = EPOCHS[Math.min(EPOCHS.length - 1, epochIdx + (sunder < 0.5 ? 1 : 0))];
    let phase = "warn";
    let title = `SUNDERING IMMINENT — ${nextEp.name}`;
    let sub = "BRACE FOR IMPACT — TERRAIN WILL SHATTER";
    if (sunder >= 0.3 && sunder < 0.5) {
      phase = "blast";
      title = "RIFT SHOCKWAVE";
      sub = "LOW GRAVITY ENGAGED — THE BRIDGE DISINTEGRATES";
    } else if (sunder >= 0.5) {
      phase = "rebuild";
      title = `REBIRTH — ${nextEp.name}`;
      sub = "THE ARENA RISES ANEW FROM THE RIFT";
    }

    if (phase !== cache.sunderPhase) {
      cache.sunderPhase = phase;
      els.sunderBanner.classList.add("is-visible");
      els.sunderBanner.classList.toggle("phase-warn", phase === "warn");
      els.sunderBanner.classList.toggle("phase-blast", phase === "blast");
      els.sunderBanner.classList.toggle("phase-rebuild", phase === "rebuild");
      if (els.sunderTitle) els.sunderTitle.textContent = title;
      if (els.sunderSub) els.sunderSub.textContent = sub;
    }
    const pct = Math.round(sunder * 100);
    if (pct !== cache.sunderPct && els.sunderBar) {
      cache.sunderPct = pct;
      els.sunderBar.style.width = `${pct}%`;
    }
  }

  function updateAugments(offer, queued) {
    const key = Array.isArray(offer) ? `${offer.join(",")}:${queued}` : "none";
    if (key === cache.offerKey) return;
    cache.offerKey = key;

    if (!Array.isArray(offer) || offer.length < 3) {
      els.augmentsWrap?.classList.remove("is-visible");
      return;
    }

    const augments = getGameData().augments;
    els.augmentsWrap?.classList.add("is-visible");
    if (els.augmentQueue) {
      els.augmentQueue.textContent = queued > 1 ? `+${queued - 1} QUEUED` : "CHOOSE AUGMENT";
    }

    els.augmentCards.forEach((card, i) => {
      const aug = augments[offer[i]] || augments[i % augments.length];
      if (!aug) return;
      card.dataset.rarity = String(aug.rarity || 0);
      const rEl = card.querySelector(".aug-rarity");
      const nEl = card.querySelector(".aug-name");
      const dEl = card.querySelector(".aug-desc");
      const kEl = card.querySelector(".aug-key");
      if (rEl) rEl.textContent = RARITY_NAMES[aug.rarity] || "COMMON";
      if (nEl) nEl.textContent = aug.name;
      if (dEl) dEl.textContent = aug.desc;
      if (kEl) kEl.textContent = getAugmentGlyph(i);
    });
  }

  // ---------- Minimap strip (one-lane bridge x = -80..+80, z = -18..+18) ----------
  function drawMinimap(hud) {
    if (!minimapCtx || !els.minimap) return;
    const ctx = minimapCtx;
    const w = els.minimap.width;
    const h = els.minimap.height;
    ctx.clearRect(0, 0, w, h);

    const mapX = (x) => ((x + 84) / 168) * (w - 16) + 8;
    const mapY = (z) => ((z + 18) / 36) * (h - 10) + 5;

    // Bridge deck & epoch accent
    const ep = EPOCHS[Math.max(0, Math.min(3, hud.epoch | 0))];
    ctx.fillStyle = "rgba(18, 22, 30, 0.88)";
    ctx.fillRect(6, 5, w - 12, h - 10);
    ctx.strokeStyle = "rgba(209, 174, 102, 0.32)";
    ctx.lineWidth = 1;
    ctx.strokeRect(6.5, 5.5, w - 13, h - 11);

    // Center rift line
    ctx.strokeStyle = ep.color + "55";
    ctx.beginPath();
    ctx.moveTo(w / 2, 5);
    ctx.lineTo(w / 2, h - 5);
    ctx.stroke();

    // Minions
    if (Array.isArray(hud.minions)) {
      for (const m of hud.minions) {
        ctx.fillStyle = m[2] === Team.BLUE ? "#49c6ff" : "#ff6342";
        ctx.fillRect(mapX(m[0]) - 1, mapY(m[1]) - 1, 2.2, 2.2);
      }
    }

    // Structures
    if (Array.isArray(hud.structs)) {
      hud.structs.forEach((st, idx) => {
        const x = mapX(st.x);
        const y = h / 2;
        const isBlue = idx < 3;
        const isGate = idx === 2 || idx === 5;
        ctx.save();
        ctx.translate(x, y);
        if (!st.alive) {
          ctx.strokeStyle = "rgba(255,255,255,0.22)";
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.moveTo(-3, -3); ctx.lineTo(3, 3);
          ctx.moveTo(3, -3); ctx.lineTo(-3, 3);
          ctx.stroke();
        } else {
          ctx.fillStyle = isBlue ? "#49c6ff" : "#ff6342";
          if (isGate) {
            ctx.rotate(Math.PI / 4);
            ctx.fillRect(-4, -4, 8, 8);
          } else {
            ctx.fillRect(-3, -3, 6, 6);
          }
          if (st.vulnerable) {
            ctx.strokeStyle = "#f2d28b";
            ctx.lineWidth = 1.2;
            ctx.strokeRect(-5, -5, 10, 10);
          }
        }
        ctx.restore();
      });
    }

    // Rift Titan
    if (hud.titan) {
      const tx = mapX(hud.titan.x);
      const ty = mapY(hud.titan.z);
      ctx.save();
      ctx.translate(tx, ty);
      ctx.fillStyle =
        hud.titan.team === Team.BLUE
          ? "#6fe3ff"
          : hud.titan.team === Team.RED
            ? "#ff7a52"
            : "#f2c65e";
      ctx.beginPath();
      ctx.moveTo(0, -6);
      ctx.lineTo(5.5, 0);
      ctx.lineTo(0, 6);
      ctx.lineTo(-5.5, 0);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = "#080a0f";
      ctx.lineWidth = 1.2;
      ctx.stroke();
      ctx.restore();
    }

    // Heroes (colour-blind-safe shapes: Blue = diamond, Red = triangle, Self = gold halo)
    if (Array.isArray(hud.heroes)) {
      const myIdx = hud.me?.i ?? -1;
      hud.heroes.forEach((hero, i) => {
        if (!hero.alive) return;
        const hx = mapX(hero.x);
        const hy = mapY(hero.z);
        const isSelf = i === myIdx;
        ctx.save();
        ctx.translate(hx, hy);
        ctx.fillStyle = isSelf ? "#fff4cf" : hero.team === Team.BLUE ? "#49c6ff" : "#ff6342";
        ctx.beginPath();
        if (hero.team === Team.BLUE) {
          const r = isSelf ? 4.4 : 3.4;
          ctx.moveTo(0, -r); ctx.lineTo(r, 0); ctx.lineTo(0, r); ctx.lineTo(-r, 0);
        } else {
          const r = 3.8;
          ctx.moveTo(0, -r); ctx.lineTo(r, r * 0.85); ctx.lineTo(-r, r * 0.85);
        }
        ctx.closePath();
        ctx.fill();
        if (isSelf) {
          ctx.strokeStyle = "#e2c278";
          ctx.lineWidth = 1.6;
          ctx.stroke();
        }
        ctx.restore();
      });
    }
  }

  // ---------- Game Events: Kill feed, Announcer, Hitmarker, Rumble ----------
  function onEvent(ev) {
    if (!ev) return;
    const hud = cache.lastHud;
    const meIdx = hud?.me?.i ?? -1;
    const now = performance.now();

    if (ev.type === EventType.DAMAGE) {
      if (meIdx >= 0 && ev.src === meIdx && ev.dst !== meIdx) {
        hitMarkerUntil = now + (ev.sub ? 220 : 140);
        hitMarkerCrit = Boolean(ev.sub);
        if (ev.sub) onRumble(0.25, 0.35, 80);
      }
      if (meIdx >= 0 && ev.dst === meIdx && ev.value > 0) {
        damageFlashUntil = now + 280;
        onRumble(0.45, 0.2, 110);
        onVibrate(18);
      }
    } else if (ev.type === EventType.EXPLOSION) {
      if (ev.value >= 4) onRumble(0.55, 0.35, 160);
    } else if (ev.type === EventType.DEATH) {
      const victim = hud?.heroes?.[ev.dst];
      if (!victim) return;
      const killer = ev.src >= 0 && ev.src < 10 ? hud?.heroes?.[ev.src] : null;
      const isRingOut = ev.sub === 1;

      addKillFeedEntry({ killer, victim, isRingOut, killerTeam: killer ? killer.team : ev.team });

      if (ev.dst === meIdx) {
        cache.lastKillerText = isRingOut
          ? killer
            ? `RING-OUT BY ${killer.name.toUpperCase()}`
            : "CLAIMED BY THE RIFT"
          : killer
            ? `ELIMINATED BY ${killer.name.toUpperCase()}`
            : "ELIMINATED";
        onRumble(0.85, 0.5, 280);
        onVibrate(45);
      } else if (ev.src === meIdx) {
        onRumble(0.65, 0.45, 180);
        onVibrate(28);
      }

      if (!cache.firstBloodDone) {
        cache.firstBloodDone = true;
        queueAnnouncer("FIRST BLOOD", killer ? `${killer.name} draws first blood` : `${victim.name} falls first`, "gold");
      } else if (isRingOut) {
        queueAnnouncer("RING-OUT", `${victim.name} cast into the Rift`, victim.team === Team.RED ? "blue" : "red");
      }
    } else if (ev.type === EventType.STREAK) {
      const hero = hud?.heroes?.[ev.src];
      const count = Math.round(ev.value || ev.sub);
      const label = STREAK_LABELS[Math.min(STREAK_LABELS.length - 1, count)];
      queueAnnouncer(label, hero ? `${hero.name} (${count} eliminations)` : `${count} streak`, hero?.team === Team.RED ? "red" : "blue");
    } else if (ev.type === EventType.STRUCTURE_DOWN) {
      const sIdx = ev.dst >= 200 ? ev.dst - 200 : ev.dst;
      const name = STRUCT_NAMES[sIdx] || "TOWER";
      const isBlueLost = sIdx < 3;
      queueAnnouncer(
        sIdx === 2 || sIdx === 5 ? "GATE SHATTERED" : "TOWER DESTROYED",
        `${name} HAS FALLEN`,
        isBlueLost ? "red" : "blue"
      );
      onRumble(0.75, 0.4, 240);
    } else if (ev.type === EventType.TITAN_SPAWN) {
      queueAnnouncer("RIFT TITAN AWAKENS", "Claim the killing blow to march it down the lane", "gold");
      onRumble(0.8, 0.5, 320);
    } else if (ev.type === EventType.TITAN_CAPTURED) {
      const blue = ev.team === Team.BLUE;
      queueAnnouncer("TITAN BOUND", blue ? "Azure Pact commands the Rift Titan" : "Ember Host commands the Rift Titan", blue ? "blue" : "red");
    } else if (ev.type === EventType.SUDDEN_DEATH) {
      queueAnnouncer("SUDDEN DEATH", "Towers stripped of armour — Gates begin to burn", "red");
    } else if (ev.type === EventType.SUNDER_WARN) {
      const ep = EPOCHS[Math.max(0, Math.min(3, ev.sub | 0))];
      queueAnnouncer("THE SUNDERING", `Approaching Epoch: ${ep.name}`, "gold");
      onRumble(0.6, 0.4, 300);
    }
  }

  function addKillFeedEntry({ killer, victim, isRingOut, killerTeam }) {
    const data = getGameData();
    const vHero = data.heroes[victim.kit] || data.heroes[0];
    const kHero = killer ? data.heroes[killer.kit] || data.heroes[0] : null;
    killEntries.unshift({
      id: Math.random(),
      expiresAt: performance.now() + 7500,
      killerName: killer ? killer.name : isRingOut ? "THE RIFT" : "LANE",
      killerHeroId: kHero?.id || null,
      killerAccent: kHero?.accent || "#d8b467",
      killerTeam: killer ? killer.team : killerTeam ?? Team.NEUTRAL,
      victimName: victim.name,
      victimHeroId: vHero.id,
      victimAccent: vHero.accent,
      victimTeam: victim.team,
      isRingOut,
    });
    if (killEntries.length > 5) killEntries.length = 5;
    renderKillFeed();
  }

  function renderKillFeed() {
    if (!els.killfeed) return;
    els.killfeed.innerHTML = killEntries
      .map((item) => {
        const kTeamCls = item.killerTeam === Team.BLUE ? "t-blue" : item.killerTeam === Team.RED ? "t-red" : "t-neutral";
        const vTeamCls = item.victimTeam === Team.BLUE ? "t-blue" : "t-red";
        const kIco = item.killerHeroId
          ? `<span class="kf-ico" style="--accent-ico:${item.killerAccent}">${heroEmblem(item.killerHeroId)}</span>`
          : `<span class="kf-ico">${UI_ICONS.titan}</span>`;
        const vIco = `<span class="kf-ico" style="--accent-ico:${item.victimAccent}">${heroEmblem(item.victimHeroId)}</span>`;
        const mid = item.isRingOut
          ? `<span class="kf-verb kf-ringout" title="Ring-out">${UI_ICONS.ringout}</span>`
          : `<span class="kf-verb" title="Eliminated">${UI_ICONS.skull}</span>`;
        return `<div class="kf-row ${kTeamCls}">
          <span class="kf-actor ${kTeamCls}">${TEAM_EMBLEMS[item.killerTeam] || ""}${kIco}<span class="kf-name">${esc(item.killerName)}</span></span>
          ${mid}
          <span class="kf-actor ${vTeamCls}">${vIco}<span class="kf-name">${esc(item.victimName)}</span></span>
        </div>`;
      })
      .join("");
  }

  function queueAnnouncer(title, sub, tone = "gold") {
    announcerQueue.push({ title, sub, tone });
    if (announcerQueue.length > 4) announcerQueue.shift();
  }

  // ---------- Scoreboard & End-of-Match ----------
  function buildHeroRowHtml(hero, idx, myIdx, data) {
    const def = data.heroes[hero.kit] || data.heroes[0];
    const isSelf = idx === myIdx;
    const deadTag = !hero.alive ? `<span class="sb-respawn">${Math.ceil(hero.respawn || 0)}s</span>` : "";
    const botTag = hero.bot ? `<span class="sb-bot">BOT</span>` : "";
    return `<tr class="${isSelf ? "is-self" : ""} ${!hero.alive ? "is-dead" : ""}">
      <td class="sb-hero-cell">
        <span class="sb-ico" style="--accent-ico:${def.accent}">${heroEmblem(def.id)}</span>
        <span class="sb-name-wrap">
          <span class="sb-player">${esc(hero.name || def.name)} ${botTag} ${deadTag}</span>
          <span class="sb-kit">${esc(def.name)}</span>
        </span>
      </td>
      <td class="num">${hero.level || 1}</td>
      <td class="num sb-kda">${hero.k || 0}/${hero.d || 0}/${hero.a || 0}</td>
      <td class="num">${formatCompact(hero.dmg)}</td>
      <td class="num">${formatCompact(hero.terrain)}</td>
      <td class="num">${hero.ringOuts || 0}</td>
    </tr>`;
  }

  function renderScoreboard(hud) {
    const data = getGameData();
    const myIdx = hud.me?.i ?? -1;
    const blue = (hud.heroes || []).slice(0, 5);
    const red = (hud.heroes || []).slice(5, 10);
    if (els.sbBlueScore) els.sbBlueScore.textContent = String(hud.score?.[0] ?? 0);
    if (els.sbRedScore) els.sbRedScore.textContent = String(hud.score?.[1] ?? 0);
    if (els.sbMeta) {
      const ep = EPOCHS[Math.max(0, Math.min(3, hud.epoch | 0))];
      els.sbMeta.textContent = `${formatClock(hud.t)}  •  EPOCH ${ep.name}  •  DEPTH ${Number(hud.depth || 0).toFixed(1)}`;
    }
    if (els.sbBlueRows) els.sbBlueRows.innerHTML = blue.map((h, i) => buildHeroRowHtml(h, i, myIdx, data)).join("");
    if (els.sbRedRows) els.sbRedRows.innerHTML = red.map((h, i) => buildHeroRowHtml(h, i + 5, myIdx, data)).join("");
  }

  function renderEndScreen(hud) {
    const data = getGameData();
    const myIdx = hud.me?.i ?? 0;
    const myTeam = hud.me?.team ?? Team.BLUE;
    const winner = hud.winner ?? Team.BLUE;
    const victory = winner === myTeam;
    const draw = winner === Team.NEUTRAL;

    if (els.endVerdict) {
      els.endVerdict.textContent = draw ? "STALEMATE" : victory ? "VICTORY" : "DEFEAT";
      els.endVerdict.className = `end-verdict ${draw ? "is-draw" : victory ? "is-win" : "is-loss"}`;
    }
    if (els.endSub) {
      els.endSub.textContent = draw
        ? "THE RIFT CLAIMS THE BRIDGE AT 20:00"
        : winner === Team.BLUE
          ? "AZURE PACT SHATTERED THE EMBER GATE"
          : "EMBER HOST OVERRAN THE AZURE GATE";
    }
    if (els.endScoreBlue) els.endScoreBlue.textContent = String(hud.score?.[0] ?? 0);
    if (els.endScoreRed) els.endScoreRed.textContent = String(hud.score?.[1] ?? 0);
    if (els.endDuration) els.endDuration.textContent = `MATCH TIME ${formatClock(hud.t)}`;

    // Compute match awards
    const heroes = (hud.heroes || []).map((h, i) => ({ ...h, idx: i }));
    const pickTop = (fn) => heroes.reduce((best, h) => (fn(h) > fn(best) ? h : best), heroes[0]);
    if (els.endAwards && heroes.length) {
      const awards = [
        { title: "MOST DAMAGE", icon: UI_ICONS.damage, hero: pickTop((h) => h.dmg || 0), stat: (h) => `${formatCompact(h.dmg)} DMG` },
        { title: "TERRAIN BREAKER", icon: UI_ICONS.terrain, hero: pickTop((h) => h.terrain || 0), stat: (h) => `${formatCompact(h.terrain)} BLOCKS` },
        { title: "RIFT REAPER", icon: UI_ICONS.ringout, hero: pickTop((h) => h.ringOuts || 0), stat: (h) => `${h.ringOuts || 0} RING-OUTS` },
        { title: "MOST HEALING", icon: UI_ICONS.heal, hero: pickTop((h) => h.healed || 0), stat: (h) => `${formatCompact(h.healed)} HEALED` },
      ];
      els.endAwards.innerHTML = awards
        .map((a) => {
          const def = data.heroes[a.hero.kit] || data.heroes[0];
          const tCls = a.hero.team === Team.BLUE ? "t-blue" : "t-red";
          return `<div class="award-card ${tCls}">
            <div class="award-head">${a.icon}<span>${a.title}</span></div>
            <div class="award-body">
              <span class="award-ico" style="--accent-ico:${def.accent}">${heroEmblem(def.id)}</span>
              <div>
                <div class="award-player">${esc(a.hero.name || def.name)}</div>
                <div class="award-stat">${a.stat(a.hero)}</div>
              </div>
            </div>
          </div>`;
        })
        .join("");
    }

    const blue = heroes.slice(0, 5);
    const red = heroes.slice(5, 10);
    if (els.endBlueRows) els.endBlueRows.innerHTML = blue.map((h, i) => buildHeroRowHtml(h, i, myIdx, data)).join("");
    if (els.endRedRows) els.endRedRows.innerHTML = red.map((h, i) => buildHeroRowHtml(h, i + 5, myIdx, data)).join("");
  }

  // ---------- 60fps Interpolation Loop ----------
  function animateFrame(now) {
    if (cache.visible) {
      // 1. Interpolate all 6 ability cooldown sweeps smoothly at 60fps
      for (let i = 0; i < 6; i++) {
        const st = cdState[i];
        const locked = st.total < 0;
        const elapsed = st.at > 0 ? (now - st.at) / 1000 : 0;
        const rem = locked ? 0 : Math.max(0, st.left - elapsed);
        const onCd = !locked && rem > 0.04;
        const pct = onCd && st.total > 0 ? Math.min(1, rem / st.total) : 0;

        const stateKey = locked ? "locked" : onCd ? "cd" : "ready";
        const txt = locked ? "LV 5" : onCd ? (rem >= 10 ? String(Math.ceil(rem)) : rem.toFixed(1)) : "";
        const chTxt = st.charges > 1 ? String(st.charges) : "";

        const slotEl = els.abilitySlots[i];
        if (slotEl) {
          if (stateKey !== cache.cdDomState[i]) {
            cache.cdDomState[i] = stateKey;
            slotEl.classList.toggle("is-locked", locked);
            slotEl.classList.toggle("is-cd", onCd);
          }
          if (onCd) {
            slotEl.style.setProperty("--cd-deg", `${(pct * 360).toFixed(1)}deg`);
          } else if (slotEl.style.getPropertyValue("--cd-deg") !== "0deg") {
            slotEl.style.setProperty("--cd-deg", "0deg");
          }
          if (txt !== cache.cdDomText[i]) {
            cache.cdDomText[i] = txt;
            const numEl = slotEl.querySelector(".ab-cd-num");
            if (numEl) numEl.textContent = txt;
          }
          if (chTxt !== cache.cdDomCharges[i]) {
            cache.cdDomCharges[i] = chTxt;
            const chEl = slotEl.querySelector(".ab-charges");
            if (chEl) {
              chEl.textContent = chTxt;
              chEl.classList.toggle("is-visible", Boolean(chTxt));
            }
          }
        }

        // Mirror cooldown sweep on touch thumb-arc button
        const tBtn = touchSlotEls[i];
        if (tBtn) {
          tBtn.classList.toggle("is-locked", locked);
          tBtn.classList.toggle("is-cd", onCd);
          tBtn.style.setProperty("--cd-deg", onCd ? `${(pct * 360).toFixed(1)}deg` : "0deg");
          if (txt !== cache.touchCdText[i]) {
            cache.touchCdText[i] = txt;
            const tNum = tBtn.querySelector(".touch-cd");
            if (tNum) tNum.textContent = txt;
          }
        }
      }

      // 2. Hitmarker & damage vignette decay
      if (els.hitmarker) {
        const active = now < hitMarkerUntil;
        els.hitmarker.classList.toggle("is-active", active);
        els.hitmarker.classList.toggle("is-crit", active && hitMarkerCrit);
      }
      if (els.damageVignette) {
        els.damageVignette.classList.toggle("is-active", now < damageFlashUntil);
      }

      // 3. Prune expired kill feed entries
      if (killEntries.length && killEntries[killEntries.length - 1].expiresAt <= now) {
        while (killEntries.length && killEntries[killEntries.length - 1].expiresAt <= now) {
          killEntries.pop();
        }
        renderKillFeed();
      }

      // 4. Advance announcer banner queue
      if (now >= announcerActiveUntil) {
        if (announcerQueue.length > 0) {
          const next = announcerQueue.shift();
          announcerActiveUntil = now + 3200;
          if (els.announcer) {
            els.announcer.dataset.tone = next.tone;
            if (els.announcerKicker) els.announcerKicker.textContent = next.title;
            if (els.announcerText) els.announcerText.textContent = next.sub;
            els.announcer.classList.add("is-showing");
          }
        } else if (els.announcer?.classList.contains("is-showing")) {
          els.announcer.classList.remove("is-showing");
        }
      }
    }

    requestAnimationFrame(animateFrame);
  }
  requestAnimationFrame(animateFrame);

  return {
    setVisible,
    resetMatch,
    update,
    onEvent,
    refreshGlyphs,
    setScoreboardOpen,
    toggleScoreboard: () => setScoreboardOpen(!cache.scoreboardOpen),
    isScoreboardOpen: () => cache.scoreboardOpen,
    isOverlayOpen: () => cache.scoreboardOpen || cache.endShown,
    setEndScreenVisible,
    setWaitingForHost(waiting) {
      els.endPlayAgain.disabled = waiting;
      els.endPlayAgain.textContent = waiting ? "WAITING FOR HOST" : "PLAY AGAIN";
    },
    setPointerLockHint,
    queueAnnouncer,
  };
}

function formatCompact(n) {
  const v = Math.round(Number(n || 0));
  if (v >= 10000) return `${(v / 1000).toFixed(1)}k`;
  return v.toLocaleString();
}

function esc(s) {
  return String(s ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}
