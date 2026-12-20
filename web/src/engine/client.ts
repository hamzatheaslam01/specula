// The only file that imports the generated WebAssembly module.
import createSpecula from './generated/specula.mjs'

export async function engineVersion(): Promise<string> {
  const specula = await createSpecula()
  return specula.version()
}
