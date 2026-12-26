// Multiplayer Lobby client implementing docs/CONTRACTS.md protocol + mock lobby simulation.

import { loadRoomSession, saveRoomSession, clearRoomSession } from "./storage.js";

const RECONNECT_DELAYS = [1000, 2000, 4000, 8000];

export function createLobbyClient({
  onLobbyUpdate = () => {},
  onStatusChange = () => {},
  onError = () => {},
  onStartMatch = () => {},
  onBinaryFrame = () => {},
  onEmote = () => {},
  onPingUpdate = () => {},
}) {
  let ws = null;
  let roomCode = "";
  let myId = "";
  let myToken = "";
  let myName = "Warden";
  let lobbyState = null;
  let status = "idle"; // idle | connecting | connected | reconnecting | error
  let pingTimer = null;
  let reconnectTimer = null;
  let reconnectAttempt = 0;
  let intentionalClose = false;
  let mockMode = false;

  function setStatus(next, detail = "") {
    status = next;
    onStatusChange({ status: next, detail, code: roomCode });
  }

  function clearTimers() {
    if (pingTimer) { clearInterval(pingTimer); pingTimer = null; }
    if (reconnectTimer) { clearTimeout(reconnectTimer); reconnectTimer = null; }
  }

  function sendJson(obj) {
    if (mockMode) {
      handleMockClientMessage(obj);
      return true;
    }
    if (!ws || ws.readyState !== WebSocket.OPEN) return false;
    try {
      ws.send(JSON.stringify(obj));
      return true;
    } catch {
      return false;
    }
  }

  function sendBinary(bytes) {
    if (mockMode) return;
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    try {
      ws.send(bytes);
    } catch {
      // Drop frame if socket is closing.
    }
  }

  async function createRoom() {
    if (mockMode) {
      return { code: "SUNDR" };
    }
    const res = await fetch("/api/rooms", { method: "POST" });
    if (!res.ok) {
      throw new Error(`Could not create room (HTTP ${res.status}). Multiplayer server may be offline.`);
    }
    const data = await res.json();
    if (!data?.code) throw new Error("Server returned an invalid room code.");
    return data;
  }

  async function probeRoom(code) {
    const clean = normalizeCode(code);
    if (mockMode) return { exists: true, state: "lobby", players: 3 };
    const res = await fetch(`/api/rooms/${encodeURIComponent(clean)}`);
    if (res.status === 404) return { exists: false };
    if (!res.ok) {
      throw new Error(`Unable to check room ${clean} (HTTP ${res.status}).`);
    }
    return res.json();
  }

  function connect(code, playerName, { mock = false } = {}) {
    disconnect();
    mockMode = mock;
    roomCode = normalizeCode(code);
    myName = (playerName || "Warden").trim().slice(0, 20) || "Warden";
    intentionalClose = false;
    reconnectAttempt = 0;

    const saved = loadRoomSession(roomCode);
    myToken = saved?.token || "";
    myId = saved?.id || "";

    if (mockMode) {
      startMockLobby();
      return;
    }

    openSocket();
  }

  function stopRetrying(text) {
    disconnect();
    setStatus("error", text);
    onLobbyUpdate(null);
    onError(text);
  }

  function openSocket() {
    clearTimers();
    const proto = location.protocol === "https:" ? "wss:" : "ws:";
    const url = `${proto}//${location.host}/ws/${encodeURIComponent(roomCode)}`;
    setStatus(reconnectAttempt > 0 ? "reconnecting" : "connecting", `Connecting to room ${roomCode}...`);

    try {
      ws = new WebSocket(url);
      ws.binaryType = "arraybuffer";
    } catch (err) {
      setStatus("error", err?.message || "WebSocket unavailable.");
      onError("WebSocket connection could not be started.");
      return;
    }

    const socket = ws;
    ws.addEventListener("open", () => {
      if (socket !== ws) return;
      const hello = { t: "hello", name: myName };
      if (myToken) hello.token = myToken;
      sendJson(hello);

      pingTimer = setInterval(() => {
        sendJson({ t: "ping", c: Date.now() });
      }, 3000);
    });

    ws.addEventListener("message", (ev) => {
      if (socket !== ws) return;
      if (ev.data instanceof ArrayBuffer) {
        onBinaryFrame(new Uint8Array(ev.data));
        return;
      }
      if (typeof ev.data !== "string") return;
      let msg;
      try {
        msg = JSON.parse(ev.data);
      } catch {
        return;
      }
      handleServerMessage(msg);
    });

    ws.addEventListener("error", () => {
      // Close event handles reconnect/error state cleanly.
    });

    ws.addEventListener("close", async (ev) => {
      if (socket !== ws) return;
      clearTimers();
      if (ev.code === 4000 && ev.reason === "Reconnected")
        return stopRetrying("This player joined from another tab.");
      if (ev.code === 4000 && ev.reason === "Room expired")
        return stopRetrying("This room has expired.");
      if (ev.code === 1006) {
        // Browsers hide the status of a rejected WebSocket upgrade.
        const info = await probeRoom(roomCode).catch(() => null);
        if (socket !== ws) return;
        if (info && !info.exists) return stopRetrying(`Room ${roomCode} was not found.`);
      }
      const delay = RECONNECT_DELAYS[Math.min(reconnectAttempt, RECONNECT_DELAYS.length - 1)];
      reconnectAttempt++;
      const reason = ev.reason ? ` (${ev.reason})` : "";
      setStatus("reconnecting", `Connection lost${reason}. Retrying in ${Math.round(delay / 1000)}s...`);
      reconnectTimer = setTimeout(() => {
        if (!intentionalClose) openSocket();
      }, delay);
    });
  }

  function handleServerMessage(msg) {
    switch (msg.t) {
      case "welcome": {
        reconnectAttempt = 0;
        setStatus("connected", `Connected to ${roomCode}`);
        myId = msg.id || myId;
        myToken = msg.token || myToken;
        roomCode = normalizeCode(msg.code || roomCode);
        saveRoomSession(roomCode, { id: myId, token: myToken, name: myName });
        break;
      }
      case "lobby": {
        lobbyState = {
          code: normalizeCode(msg.code || roomCode),
          host: msg.host,
          difficulty: typeof msg.difficulty === "number" ? msg.difficulty : 1,
          state: msg.state || "lobby",
          players: Array.isArray(msg.players) ? msg.players : [],
          myId,
        };
        onLobbyUpdate(lobbyState);
        break;
      }
      case "start": {
        const slot = typeof msg.slot === "number" ? msg.slot : 0;
        onStartMatch({ slot, lobby: lobbyState });
        sendJson({ t: "loaded" });
        break;
      }
      case "pong": {
        if (typeof msg.c === "number") {
          const rtt = Math.max(1, Date.now() - msg.c);
          onPingUpdate(rtt);
        }
        break;
      }
      case "emote": {
        onEmote(msg);
        break;
      }
      case "error": {
        const text = msg.msg || msg.code || "Lobby error";
        if (["not_found", "full", "ended", "hello"].includes(msg.code?.toLowerCase())) {
          if (msg.code === "not_found") clearRoomSession(roomCode);
          return stopRetrying(text);
        }
        onError(text);
        break;
      }
    }
  }

  // ---------- Mock Lobby for ?mock=1 ----------
  function startMockLobby() {
    myId = "p_local";
    myToken = "mock-token-77";
    saveRoomSession(roomCode, { id: myId, token: myToken, name: myName });
    setStatus("connected", `Connected to ${roomCode} (Simulated)`);
    lobbyState = {
      code: roomCode,
      host: "p_local",
      difficulty: 2,
      state: "lobby",
      myId,
      players: [
        { id: "p_local", name: myName, kit: 0, ready: true, connected: true, slot: 0 },
        { id: "p_ally1", name: "Vexia", kit: 3, ready: true, connected: true, slot: 1 },
        { id: "p_ally2", name: "Kestrel", kit: 7, ready: false, connected: true, slot: 2 },
      ],
    };
    onLobbyUpdate(lobbyState);
    onPingUpdate(24);
  }

  function handleMockClientMessage(obj) {
    if (!lobbyState) return;
    const me = lobbyState.players.find((p) => p.id === myId);
    if (obj.t === "pick" && me) me.kit = obj.kit;
    else if (obj.t === "ready" && me) me.ready = Boolean(obj.on);
    else if (obj.t === "difficulty") lobbyState.difficulty = obj.d;
    else if (obj.t === "start") {
      lobbyState.state = "playing";
      onStartMatch({ slot: 0, lobby: lobbyState, mock: true });
    } else if (obj.t === "again") {
      lobbyState.state = "lobby";
    }
    onLobbyUpdate({ ...lobbyState, players: lobbyState.players.map((p) => ({ ...p })) });
  }

  function disconnect() {
    intentionalClose = true;
    clearTimers();
    if (ws) {
      try { ws.close(1000, "leave"); } catch {}
      ws = null;
    }
    lobbyState = null;
    mockMode = false;
    setStatus("idle");
  }

  function shareUrl(code = roomCode) {
    const clean = normalizeCode(code);
    const url = new URL(location.href);
    url.search = "";
    url.hash = "";
    if (clean) url.searchParams.set("room", clean);
    return url.toString();
  }

  return {
    createRoom,
    probeRoom,
    connect,
    disconnect,
    sendBinary,
    pick: (kit) => sendJson({ t: "pick", kit }),
    setReady: (on) => sendJson({ t: "ready", on: Boolean(on) }),
    setDifficulty: (d) => sendJson({ t: "difficulty", d: d | 0 }),
    startMatch: () => sendJson({ t: "start" }),
    playAgain: () => sendJson({ t: "again" }),
    sendEmote: (e) => sendJson({ t: "emote", e }),
    sendLoaded: () => sendJson({ t: "loaded" }),
    shareUrl,
    getState: () => lobbyState,
    getStatus: () => status,
    getCode: () => roomCode,
    getMyId: () => myId,
    isHost: () => Boolean(lobbyState && lobbyState.host === myId),
  };
}

export function normalizeCode(raw) {
  return String(raw || "")
    .toUpperCase()
    .replace(/[^A-Z0-9]/g, "")
    .slice(0, 5);
}
