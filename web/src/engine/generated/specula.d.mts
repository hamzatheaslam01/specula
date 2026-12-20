// Hand-written types for specula.mjs. Keep in step with wasm/bindings.cpp.

// Methods that return a string other than set_option and read_memory return JSON.
export interface Session {
  set_option(key: string, value: string): string;
  load(source: string): string;
  reset(): void;
  step(cycles: number): string;
  snapshot(): string;
  history(last: number): string;
  read_memory(address: number, count: number): string;
  delete(): void;
}

export interface SpeculaModule {
  version(): string;
  Session: new () => Session;
}

export default function createSpecula(): Promise<SpeculaModule>;
