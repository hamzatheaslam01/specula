// Runs one program in all 8 configurations, each in a temporary engine session.
import { createSession } from '../engine/client'
import type { HaltReason, Metrics } from '../engine/types'
import type { Predictor } from './useSimulator'

export const PREDICTORS: Predictor[] = ['not_taken', 'taken', 'one_bit', 'two_bit']

export interface ComparisonRow {
  forwarding: boolean
  predictor: Predictor
  entries: number
  halt: HaltReason
  metrics: Metrics
}

export async function compare(source: string, entries: number): Promise<ComparisonRow[]> {
  const rows: ComparisonRow[] = []
  for (const forwarding of [true, false]) {
    for (const predictor of PREDICTORS) {
      // Let the page repaint between runs: a program that never ends takes a while.
      await new Promise((resolve) => setTimeout(resolve, 0))
      const session = await createSession()
      try {
        session.setOption('forwarding', forwarding ? 'on' : 'off')
        session.setOption('predictor', predictor)
        session.setOption('entries', String(entries))
        if (!session.load(source).ok) throw new Error('The program does not assemble.')
        const snapshot = session.step(1_000_000)
        rows.push({ forwarding, predictor, entries, halt: snapshot.halt!.reason, metrics: snapshot.metrics })
      } finally {
        session.delete()
      }
    }
  }
  return rows
}

const COLUMNS: (keyof Metrics)[] = [
  'cycles', 'retired', 'startup_cycles', 'data_stall_cycles', 'control_flush_cycles', 'branches',
  'mispredictions', 'jalr_redirects', 'cpi', 'ipc', 'prediction_accuracy',
]

// An undefined ratio is an empty field, never 0.
export function toCsv(rows: ComparisonRow[]): string {
  const header = ['forwarding', 'predictor', 'entries', 'halt_reason', ...COLUMNS]
  const lines = rows.map((row) =>
    [row.forwarding ? 'on' : 'off', row.predictor, row.entries, row.halt, ...COLUMNS.map((c) => row.metrics[c] ?? '')].join(','),
  )
  return [header.join(','), ...lines, ''].join('\n')
}
