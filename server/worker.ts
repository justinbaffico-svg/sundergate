/// <reference path="./wasm.d.ts" />
import createServer from "./wasm/sg_server.mjs";
import binary from "./wasm/sg_server.wasm";

interface Env {
  ROOM: DurableObjectNamespace;
  REGISTRY: DurableObjectNamespace;
  ASSETS: Fetcher;
}
export interface Server {
  HEAPU8: Uint8Array;
  _srv_buffer(): number;
  _srv_init(seed: number, difficulty: number, kits: number): void;
  _srv_human(slot: number, connected: number): void;
  _srv_input(slot: number, size: number): number;
  _srv_kit(slot: number): number;
  _srv_step(): number;
  _srv_frame(slot: number): number;
  _srv_size(): number;
  _srv_pending(slot: number): number;
}
const alphabet = "ABCDEFGHJKMNPQRSTUVWXYZ";
// Long enough for an evening of rematches. Free-plan quota is about 28 room-hours a day.
const ttl = 150 * 60_000;
const json = (body: unknown, status = 200) =>
  Response.json(body, { status, headers: { "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff" } });
const missing = () => json({ exists: false, state: null, players: 0 }, 404);
const registry = (env: Env) => env.REGISTRY.get(env.REGISTRY.idFromName("rooms"));
const room = (env: Env, code: string) => env.ROOM.get(env.ROOM.idFromName(code));
const random = () => crypto.getRandomValues(new Uint32Array(1))[0];

export default {
  async fetch(req: Request, env: Env): Promise<Response> {
    const url = new URL(req.url);
    const path = url.pathname;
    if (path.startsWith("/api/") || path.startsWith("/ws/")) {
      const origin = req.headers.get("Origin");
      const ws = path.startsWith("/ws/");
      if ((ws || origin) && origin !== url.origin) return json({ error: "Invalid origin" }, 403);
      if (path === "/api/rooms" && req.method === "POST") {
        const ip = req.headers.get("CF-Connecting-IP") || "local";
        return registry(env).fetch("https://internal/create", { method: "POST", headers: { "X-IP": ip } });
      }
      const code = path.match(/^\/(?:api\/rooms|ws)\/([A-Z]{5})$/)?.[1];
      if (!code || req.method !== "GET") return missing();
      if (ws && req.headers.get("Upgrade")?.toLowerCase() !== "websocket")
        return json({ error: "WebSocket required" }, 426);
      return room(env, code).fetch(req);
    }
    const asset = await env.ASSETS.fetch(req);
    const response = new Response(asset.body, asset);
    const h = response.headers;
    const versioned = /[.-][a-f0-9]{8,}\.|[.-]v\d+\./i.test(path) || !!url.searchParams.get("v");
    h.set(
      "Cache-Control",
      versioned && asset.ok && !h.get("Content-Type")?.includes("text/html")
        ? "public,max-age=31536000,immutable"
        : "no-cache",
    );
    h.set("X-Content-Type-Options", "nosniff");
    h.set("X-Frame-Options", "DENY");
    h.set("Referrer-Policy", "same-origin");
    h.set("Permissions-Policy", "camera=(), microphone=(), geolocation=()");
    h.set("Content-Security-Policy", "base-uri 'self'; frame-ancestors 'none'; object-src 'none'");
    return response;
  },
};

// Only creation and release go through this object. Persist small leases so a
// cold registry still enforces concurrent and daily limits. No per-tick writes.
export class Registry {
  private checked = new Map<string, number>();
  constructor(
    private ctx: DurableObjectState,
    private env: Env,
  ) {}
  async fetch(req: Request) {
    const sql = this.ctx.storage.sql;
    sql.exec("CREATE TABLE IF NOT EXISTS leases(code TEXT PRIMARY KEY, ip TEXT, born INTEGER, active INTEGER)");
    const path = new URL(req.url).pathname;
    if (path.startsWith("/release/")) {
      sql.exec("UPDATE leases SET active=0 WHERE code=?", path.slice(9));
      return json({});
    }
    const now = Date.now(),
      ip = req.headers.get("X-IP");
    sql.exec("DELETE FROM leases WHERE born<=?", now - 86400000);
    const limits = () => sql.exec(
      "SELECT COUNT(*) total, COUNT(*) FILTER(WHERE ip=?) daily, " +
        "COUNT(*) FILTER(WHERE ip=? AND active=1 AND born>?) concurrent FROM leases",
      ip, ip, now - ttl,
    ).one();
    let counts = limits();
    // An isolate restart loses the in-memory rooms and their release timers.
    // Verify only at the concurrent cap, at most once per minute per capped IP.
    if (ip && Number(counts.concurrent) >= 3 && Number(counts.daily) < 25 && Number(counts.total) < 200 &&
        now - (this.checked.get(ip) ?? 0) >= 60000) {
      for (const [key, at] of this.checked) if (now - at >= 60000) this.checked.delete(key);
      this.checked.set(ip, now);
      const leases = sql.exec(
        "SELECT code FROM leases WHERE ip=? AND active=1 AND born>? AND born<=? LIMIT 3",
        ip, now - ttl, now - 60000,
      ).toArray();
      await Promise.all(leases.map(async ({ code }) => {
        const result = await room(this.env, String(code)).fetch("https://internal/status").catch(() => null);
        if (result?.status === 404) sql.exec("UPDATE leases SET active=0 WHERE code=?", code);
      }));
      counts = limits(); // another request may have created a room during the probes
    }
    if (Number(counts.total) >= 200 || Number(counts.daily) >= 25 || Number(counts.concurrent) >= 3)
      return json({ error: "Room limit reached. Try again later." }, 429);
    let code: string;
    do {
      code = Array.from(crypto.getRandomValues(new Uint32Array(5)), (n) => alphabet[n % alphabet.length]).join("");
    } while (sql.exec("SELECT code FROM leases WHERE code=?", code).toArray().length);
    sql.exec("INSERT INTO leases VALUES(?,?,?,1)", code, ip, now);
    return room(this.env, code).fetch("https://internal/new/" + code, { method: "POST" });
  }
}

type Player = {
  id: string;
  token: string;
  name: string;
  slot: number;
  kit: number;
  ready: boolean;
  socket?: WebSocket;
  loaded: boolean;
  left: number;
};
type Peer = {
  player?: Player;
  credit: number;
  control: number;
  at: number;
  last: number;
  opened: number;
};
const writable = (ws?: WebSocket) => ws?.readyState === 1;
function send(ws: WebSocket | undefined, msg: object) {
  if (ws && writable(ws)) ws.send(JSON.stringify(msg));
}
function error(ws: WebSocket, code: string, msg: string) {
  send(ws, { t: "error", code, msg });
}
function disconnect(ws: WebSocket, reason: string) {
  if (writable(ws)) ws.close(4000, reason);
}
function integer(n: unknown, min: number, max: number) {
  return Number.isInteger(n) && Number(n) >= min && Number(n) <= max;
}

export class Room {
  private code = "";
  private born = 0;
  private empty = 0;
  private state: "lobby" | "playing" | "ended" = "lobby";
  private host = "";
  private difficulty = 1;
  private players: Player[] = [];
  private peers = new Map<WebSocket, Peer>();
  private game?: Server;
  private starting = false;
  private ticks?: ReturnType<typeof setTimeout>;
  private housekeeping?: ReturnType<typeof setInterval>;

  constructor(
    private ctx: DurableObjectState,
    private env: Env,
  ) {}
  fetch(req: Request) {
    const path = new URL(req.url).pathname;
    if (req.method === "POST" && path.startsWith("/new/") && !this.code) {
      this.code = path.slice(5);
      this.born = this.empty = Date.now();
      this.housekeeping = setInterval(() => this.sweep(), 1000);
      return json({ code: this.code });
    }
    if (!this.code || Date.now() - this.born >= ttl) return missing();
    if (!path.startsWith("/ws/"))
      return json({ exists: true, state: this.state, players: this.players.filter((p) => p.socket).length });
    if (this.peers.size >= 10) return json({ error: "Busy" }, 429);
    const [client, ws] = Object.values(new WebSocketPair());
    ws.binaryType = "arraybuffer";
    ws.accept();
    const now = Date.now();
    this.peers.set(ws, { credit: 60, control: 12, at: now, last: now, opened: now });
    ws.addEventListener("message", (event) => this.message(ws, event.data));
    ws.addEventListener("close", () => this.leave(ws));
    ws.addEventListener("error", () => this.leave(ws));
    return new Response(null, { status: 101, webSocket: client });
  }
  private broadcast(msg: object) {
    for (const p of this.players) send(p.socket, msg);
  }
  private lobby() {
    const players = this.players.map(({ id, name, slot, kit, ready, socket }) => ({
      id,
      name,
      slot,
      kit,
      ready,
      connected: !!socket,
    }));
    this.broadcast({
      t: "lobby",
      code: this.code,
      host: this.host,
      difficulty: this.difficulty,
      state: this.state,
      players,
    });
  }
  private leave(ws: WebSocket) {
    const peer = this.peers.get(ws);
    this.peers.delete(ws);
    const p = peer?.player;
    if (!p || p.socket !== ws) return;
    if (p.loaded) this.game?._srv_human(p.slot, 0);
    p.socket = undefined;
    p.loaded = p.ready = false;
    p.left = Date.now();
    if (p.id === this.host) this.host = this.players.find((q) => q.socket)?.id || "";
    if (!this.host) this.empty = Date.now();
    this.schedule();
    this.lobby();
  }
  private sweep() {
    const now = Date.now();
    for (const [ws, peer] of this.peers) {
      if ((!peer.player && now - peer.opened > 8000) || (this.state === "playing" && now - peer.last > 20000)) {
        disconnect(ws, "Timed out");
        this.leave(ws);
      }
    }
    if (now - this.born < ttl && (!this.empty || now - this.empty < 60000)) return;
    for (const ws of this.peers.keys()) disconnect(ws, "Room expired");
    this.peers.clear();
    this.players = [];
    this.game = undefined;
    clearTimeout(this.ticks ?? null);
    clearInterval(this.housekeeping ?? null);
    const code = this.code;
    this.code = "";
    this.ctx.waitUntil(
      registry(this.env)
        .fetch("https://internal/release/" + code)
        .then(() => {}),
    );
  }
  private hello(ws: WebSocket, peer: Peer, name: unknown, token: unknown) {
    if (typeof name !== "string" || name.length > 80 || (token != null && typeof token !== "string"))
      return error(ws, "hello", "Enter a player name.");
    let p = this.players.find((q) => q.token === token);
    if (p?.socket) {
      const old = p.socket;
      if (p.loaded) this.game?._srv_human(p.slot, 0);
      this.peers.delete(old);
      disconnect(old, "Reconnected");
    }
    if (!p) {
      if (this.state === "ended") return error(ws, "ended", "Waiting for a rematch.");
      if (this.players.length >= 5) {
        const stale = this.players
          .filter((q) => !q.socket && Date.now() - q.left > 15000)
          .sort((a, b) => a.left - b.left)[0];
        if (!stale) return error(ws, "full", "Room full.");
        this.players.splice(this.players.indexOf(stale), 1);
      }
      const slot = [0, 1, 2, 3, 4].find((i) => !this.players.some((q) => q.slot === i))!;
      // Keep names within the bridge's UTF-8 byte cap without splitting code points.
      let clean = "";
      for (const ch of name.replace(/[\x00-\x1f\x7f<>\u202a-\u202e\u2066-\u2069]/g, "").trim()) {
        if (new TextEncoder().encode(clean + ch).length > 20) break;
        clean += ch;
      }
      p = {
        id: crypto.randomUUID(),
        token: crypto.randomUUID(),
        name: clean || "Player",
        slot,
        kit: this.state === "playing" ? this.game!._srv_kit(slot) : -1,
        ready: false,
        loaded: false,
        left: 0,
      };
      this.players.push(p);
    }
    // Disconnected lobby picks are available to others. Respect a newer claim.
    const kit = p.kit;
    if (this.state === "lobby" && kit >= 0 && this.players.some((q) => q !== p && q.socket && q.kit === kit)) {
      p.kit = -1;
      p.ready = false;
    }
    this.empty = 0;
    this.host ||= p.id;
    p.socket = ws;
    p.loaded = false;
    peer.player = p;
    send(ws, { t: "welcome", id: p.id, token: p.token, code: this.code });
    this.lobby();
    if (this.state === "playing" || this.state === "ended") send(ws, { t: "start", slot: p.slot });
  }
  private message(ws: WebSocket, data: string | ArrayBuffer) {
    const peer = this.peers.get(ws);
    if (!peer || !writable(ws)) return;
    const now = Date.now(),
      elapsed = Math.max(0, now - peer.at);
    peer.at = now;
    peer.credit = Math.min(60, peer.credit + elapsed * 0.042) - 1;
    peer.control = Math.min(12, peer.control + elapsed * 0.005) - (typeof data === "string" ? 1 : 0);
    if (peer.credit < 0 || peer.control < 0) return disconnect(ws, "Rate limit");
    const p = peer.player;
    if (typeof data !== "string") {
      if (!p || data.byteLength !== 25) return disconnect(ws, "Invalid frame");
      if (!p.loaded || !this.game || this.state !== "playing") return;
      const ptr = this.game._srv_buffer();
      this.game.HEAPU8.set(new Uint8Array(data), ptr);
      if (!this.game._srv_input(p.slot, data.byteLength)) return disconnect(ws, "Invalid input");
      peer.last = now;
      return;
    }
    if (data.length > 512) return disconnect(ws, "Oversize message");
    let m;
    try {
      m = JSON.parse(data);
    } catch {
      return disconnect(ws, "Invalid JSON");
    }
    if (!p) {
      if (m?.t === "hello") return this.hello(ws, peer, m.name, m.token);
      return disconnect(ws, "Expected hello");
    }
    if (m?.t === "ping" && Number.isFinite(m.c)) return send(ws, { t: "pong", c: m.c });
    if (m?.t === "emote" && (integer(m.e, 0, 255) || (typeof m.e === "string" && m.e.length <= 24)))
      return this.broadcast({ t: "emote", id: p.id, e: m.e });
    if (m?.t === "loaded" && this.state !== "lobby" && this.game && !p.loaded) {
      p.loaded = true;
      peer.last = now;
      this.game._srv_human(p.slot, 1);
      if (this.state === "ended") this.frame(this.game, p, true);
      else this.schedule();
      return;
    }
    if (this.starting) return;
    if (m?.t === "again" && p.id === this.host && this.state === "ended") {
      this.state = "lobby";
      this.players = this.players.filter((q) => q.socket);
      for (const q of this.players) {
        q.ready = q.loaded = false;
        q.kit = -1;
      }
      this.lobby();
      return;
    }
    if (this.state !== "lobby") return;
    if (m?.t === "pick" && integer(m.kit, -1, 9)) {
      if (m.kit >= 0 && this.players.some((q) => q.socket && q !== p && q.kit === m.kit))
        return error(ws, "taken", "Hero already picked.");
      p.kit = m.kit;
      p.ready = false;
    } else if (m?.t === "ready" && typeof m.on === "boolean") p.ready = m.on;
    else if (m?.t === "difficulty" && p.id === this.host && integer(m.d, 0, 3)) this.difficulty = m.d;
    else if (m?.t === "start" && p.id === this.host) {
      this.ctx.waitUntil(this.start());
      return;
    } else return error(ws, "invalid", "Invalid lobby action.");
    this.lobby();
  }
  private async start() {
    this.starting = true;
    try {
      this.game ??= await createServer({
        instantiateWasm(
          imports: WebAssembly.Imports,
          ready: (instance: WebAssembly.Instance, mod: WebAssembly.Module) => void,
        ) {
          const instance = new WebAssembly.Instance(binary, imports);
          ready(instance, binary);
          return instance.exports;
        },
      });
      const g = this.game!;
      this.players = this.players.filter((p) => p.socket);
      const kits = g._srv_buffer();
      g.HEAPU8.fill(255, kits, kits + 5);
      for (const p of this.players) g.HEAPU8[kits + p.slot] = p.kit;
      g._srv_init(random(), this.difficulty, kits);
      this.state = "playing";
      for (const p of this.players) {
        p.kit = g._srv_kit(p.slot);
        p.loaded = false;
        this.peers.get(p.socket!)!.last = Date.now();
      }
      this.lobby();
      for (const p of this.players) send(p.socket, { t: "start", slot: p.slot });
    } catch (err) {
      console.error("Match startup failed", err);
      this.broadcast({ t: "error", code: "start", msg: "Unable to start match." });
    } finally {
      this.starting = false;
    }
  }
  private frame(g: Server, p: Player, terminal: boolean) {
    do {
      const ptr = g._srv_frame(p.slot);
      if (!ptr || !writable(p.socket)) return;
      p.socket!.send(g.HEAPU8.subarray(ptr, ptr + g._srv_size()));
    } while (terminal && g._srv_pending(p.slot));
  }
  private schedule() {
    const active = this.state === "playing" && this.players.some((p) => p.loaded);
    if (!active) {
      clearTimeout(this.ticks ?? null);
      this.ticks = undefined;
    } else if (!this.ticks) {
      // Anchor to a deadline to avoid compounding workerd timer slop. Date.now
      // advances only between callbacks. Never run two steps in one callback.
      const period = 1000 / 30;
      let deadline = Date.now() + period;
      const advance = () => {
        const g = this.game!;
        const ended = g._srv_step();
        for (const p of this.players) if (p.loaded) this.frame(g, p, !!ended);
        if (ended) {
          this.state = "ended";
          this.schedule();
          this.lobby();
        } else {
          const now = Date.now();
          deadline = Math.max(now + period / 2, deadline + period);
          this.ticks = setTimeout(advance, deadline - now);
        }
      };
      this.ticks = setTimeout(advance, period);
    }
  }
}
