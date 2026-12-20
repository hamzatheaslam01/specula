// The only file that imports the generated WebAssembly module.
import createSpecula, { type Session, type SpeculaModule } from './generated/specula.mjs'
import type { CycleRecord, LoadResult, Snapshot } from './types'

export type OptionKey = 'forwarding' | 'predictor' | 'entries' | 'max_cycles'

// Embind objects are not garbage-collected: call delete() on every session that is replaced.
export class SimulatorSession {
  private readonly session: Session

  constructor(session: Session) {
    this.session = session
  }

  /** Returns "" or an error message. Takes effect at the next load or reset. */
  setOption(key: OptionKey, value: string): string {
    return this.session.set_option(key, value)
  }

  load(source: string): LoadResult {
    return JSON.parse(this.session.load(source)) as LoadResult
  }

  reset(): void {
    this.session.reset()
  }

  step(cycles: number): Snapshot {
    return JSON.parse(this.session.step(cycles)) as Snapshot
  }

  snapshot(): Snapshot {
    return JSON.parse(this.session.snapshot()) as Snapshot
  }

  history(last: number): CycleRecord[] {
    return JSON.parse(this.session.history(last)) as CycleRecord[]
  }

  /** Hex byte pairs, or "" when any byte is outside the data region. */
  readMemory(address: number, count: number): string {
    return this.session.read_memory(address, count)
  }

  delete(): void {
    this.session.delete()
  }
}

let loading: Promise<SpeculaModule> | undefined

function engine(): Promise<SpeculaModule> {
  loading ??= createSpecula()
  return loading
}

export async function engineVersion(): Promise<string> {
  return (await engine()).version()
}

export async function createSession(): Promise<SimulatorSession> {
  const specula = await engine()
  return new SimulatorSession(new specula.Session())
}
