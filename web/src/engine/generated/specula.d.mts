// Hand-written types for specula.mjs. Keep in step with wasm/bindings.cpp.
export interface SpeculaModule {
  version(): string;
}

export default function createSpecula(): Promise<SpeculaModule>;
