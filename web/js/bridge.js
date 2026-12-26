// JS <-> WASM bridge, real loading progress, and defensive audio lane integration.

import { mergeGameData } from "./constants.js";

async function fetchWithProgress(url, onProgress) {
  const res = await fetch(url);
  if (!res.ok) throw new Error(`Failed to fetch ${url} (${res.status})`);
  const total = Number(res.headers.get("content-length")) || 0;
  if (!res.body || !total) {
    const buf = await res.arrayBuffer();
    onProgress(1, buf.byteLength, buf.byteLength);
    return new Uint8Array(buf);
  }
  const reader = res.body.getReader();
  const chunks = [];
  let loaded = 0;
  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    loaded += value.byteLength;
    onProgress(Math.min(1, loaded / total), loaded, total);
  }
  const out = new Uint8Array(loaded);
  let off = 0;
  for (const c of chunks) {
    out.set(c, off);
    off += c.byteLength;
  }
  return out;
}

export function createBridge({
  canvas,
  onProgress = () => {},
  onHud = () => {},
  onEvent = () => {},
  onData = () => {},
  onState = () => {},
  onNetSend = () => {},
  onListener = () => {},
}) {
  let mod = null;
  let booted = false;
  let gameData = mergeGameData(null);
  let lastState = "attract";

  // Install global SG callbacks BEFORE audio.js wraps them.
  const SG = {
    hud(obj) {
      onHud(obj);
    },
    event(type, kit, slot, sub, team, src, dst, x, y, z, value) {
      onEvent({ type, kit, slot, sub, team, src, dst, x, y, z, value });
    },
    listener(x, y, z, yaw) {
      onListener(x, y, z, yaw);
    },
    netSend(bytes) {
      onNetSend(bytes);
    },
    data(raw) {
      gameData = mergeGameData(raw);
      globalThis.gameData = gameData;
      onData(gameData);
    },
    state(name) {
      lastState = name;
      globalThis.gameState = name;
      onState(name);
    },
  };
  globalThis.SG = SG;
  globalThis.gameData = gameData;
  globalThis.gameState = lastState;

  async function initOptionalAudio(settings) {
    try {
      const audioMod = await import("./audio.js");
      if (typeof audioMod?.initAudio === "function") {
        audioMod.initAudio(globalThis.SG);
      }
      applyVolumes(settings);
    } catch {
      // Audio lane is optional when running UI lane standalone.
    }
  }

  function applyVolumes(settings) {
    const audio = globalThis.SG?.audio;
    if (!audio || typeof audio.setVolume !== "function" || !settings) return;
    try {
      audio.setVolume("master", clamp01(settings.volMaster));
      audio.setVolume("music", clamp01(settings.volMusic));
      audio.setVolume("sfx", clamp01(settings.volEffects));
    } catch {
      // Defensive guard against audio lane signature differences.
    }
  }

  function setVolume(kind, value) {
    try {
      globalThis.SG?.audio?.setVolume?.(kind, clamp01(value));
    } catch {
      // Ignore if audio lane is absent.
    }
  }

  async function loadAndBoot({ width, height, quality, settings }) {
    onProgress(0.05, "Loading engine runtime...");
    const { default: createSundergate } = await import("../game/sundergate.js");

    onProgress(0.12, "Downloading WebAssembly core...");
    let wasmBinary = null;
    try {
      wasmBinary = await fetchWithProgress("./game/sundergate.wasm", (ratio) => {
        onProgress(0.12 + ratio * 0.43, `Downloading engine (${Math.round(ratio * 100)}%)...`);
      });
    } catch {
      // Fall back to Emscripten default loader if direct fetch fails.
      wasmBinary = null;
    }

    onProgress(0.58, "Loading arena assets...");
    // Models are served gzipped (about half the size). Fall back to the raw file on older browsers.
    let assetPack = null;
    try {
      if (typeof DecompressionStream === "function") {
        const packed = await fetchWithProgress("./game/sundergate.data.gz", (ratio) => {
          onProgress(0.58 + ratio * 0.3, `Streaming heroes and arena (${Math.round(ratio * 100)}%)...`);
        });
        const stream = new Blob([packed]).stream().pipeThrough(new DecompressionStream("gzip"));
        assetPack = await new Response(stream).arrayBuffer();
      }
    } catch {
      assetPack = null;
    }
    if (!assetPack) {
      // A rejected Emscripten pre-run fetch leaves its run dependency pending forever.
      const raw = await fetchWithProgress("./game/sundergate.data", (ratio) => {
        onProgress(0.58 + ratio * 0.3, `Streaming arena assets (${Math.round(ratio * 100)}%)...`);
      });
      assetPack = raw.buffer;
    }
    // The generated loader ignores the wasmBinary option and fetches again.
    const compiled = wasmBinary ? await WebAssembly.compile(wasmBinary) : null;
    let maxDeps = 1;
    mod = await createSundergate({
      canvas,
      ...(compiled ? {
        instantiateWasm(imports, ready) {
          const instance = new WebAssembly.Instance(compiled, imports);
          ready(instance, compiled);
          return instance.exports;
        },
      } : {}),
      getPreloadedPackage(_name, size) {
        if (assetPack.byteLength !== size) throw new Error("Arena download incomplete. Please retry.");
        return assetPack;
      },
      locateFile: (file) => "./game/" + file,
      setStatus(text) {
        if (!text) return;
        const m = text.match(/\((\d+)\s*\/\s*(\d+)\)/);
        if (m) {
          const loaded = Number(m[1]);
          const total = Math.max(1, Number(m[2]));
          const ratio = Math.min(1, loaded / total);
          onProgress(0.58 + ratio * 0.3, `Streaming arena assets (${Math.round(ratio * 100)}%)...`);
        }
      },
      monitorRunDependencies(left) {
        maxDeps = Math.max(maxDeps, left);
        if (left > 0) {
          const done = Math.max(0, maxDeps - left) / maxDeps;
          onProgress(0.65 + done * 0.25, "Preparing models & shaders...");
        } else {
          onProgress(0.92, "Compiling WebGL2 shaders...");
        }
      },
    });
    globalThis.M = mod;

    await initOptionalAudio(settings);

    onProgress(0.96, "Igniting the Rift...");
    canvas.width = width;
    canvas.height = height;
    const ok = mod._sg_boot(width, height, quality);
    if (!ok) {
      throw new Error("WebGL2 failed to initialize on this device.");
    }
    booted = true;
    onProgress(1, "Ready");
    return mod;
  }

  function resize(w, h) {
    canvas.width = w;
    canvas.height = h;
    if (booted && mod?._sg_resize) {
      mod._sg_resize(w, h);
    }
  }

  function startSolo(kit, difficulty, seed) {
    if (!booted || !mod?._sg_start_solo) return;
    const s = seed ?? ((Math.random() * 0x7fffffff) | 1);
    mod._sg_start_solo(kit, difficulty, s >>> 0);
  }

  function startNet(slot) {
    if (!booted || !mod?._sg_start_net) return;
    mod._sg_start_net(slot | 0);
  }

  function netReceive(bytes) {
    if (!booted || !mod?._sg_net_receive || !bytes || !bytes.byteLength) return;
    const u8 = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
    const ptr = mod._malloc(u8.byteLength);
    if (!ptr) return;
    try {
      mod.HEAPU8.set(u8, ptr);
      mod._sg_net_receive(ptr, u8.byteLength);
    } finally {
      mod._free(ptr);
    }
  }

  function quit() {
    if (!booted || !mod?._sg_quit) return;
    mod._sg_quit();
  }

  function sendInput(mx, my, lx, ly, buttons, device) {
    if (!booted || !mod?._sg_input) return;
    mod._sg_input(mx, my, lx, ly, buttons | 0, device | 0);
  }

  function setOption(key, value) {
    if (!booted || !mod?.ccall) return;
    mod.ccall("sg_option", null, ["string", "string"], [String(key), String(value)]);
  }

  return {
    loadAndBoot,
    resize,
    startSolo,
    startNet,
    netReceive,
    quit,
    sendInput,
    setOption,
    setVolume,
    applyVolumes,
    getData: () => gameData,
    isBooted: () => booted,
  };
}

function clamp01(v) {
  return Math.max(0, Math.min(1, Number(v) || 0));
}
