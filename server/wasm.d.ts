declare module "*.wasm" {
  const binary: WebAssembly.Module;
  export default binary;
}
declare module "*.mjs" {
  export default function createServer(options: {
    instantiateWasm: (
      imports: WebAssembly.Imports,
      ready: (instance: WebAssembly.Instance, module: WebAssembly.Module) => void,
    ) => WebAssembly.Exports;
  }): Promise<import("./worker").Server>;
}
