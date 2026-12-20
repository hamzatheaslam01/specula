import type { CycleRecord, ListingRow } from '../engine/types'
import { STAGES } from './stages'

export const COLUMNS = 32

export interface DiagramCell {
  stage: (typeof STAGES)[number]
  mark: '' | 'stalled' | 'flushed' | 'halted'
}
export interface DiagramRow {
  seq: number
  pc: number
  cells: Map<number, DiagramCell> // by cycle
}

// Rearranges the engine's cycle records into one row per instruction.
export function diagramRows(history: CycleRecord[], listing: ListingRow[]) {
  const recent = history.slice(-COLUMNS)
  const rows = new Map<number, DiagramRow>()
  for (const record of recent) {
    record.cells.forEach((cell, stage) => {
      if (cell.state !== 'insn') return
      const row = rows.get(cell.seq) ?? { seq: cell.seq, pc: cell.pc, cells: new Map() }
      row.cells.set(record.cycle, { stage: STAGES[stage], mark: cell.mark })
      rows.set(cell.seq, row)
    })
  }
  const inProgram = new Set(listing.map((r) => r.pc))
  // Fetches past the end of the code are noise, unless one of them ended the run.
  const visible = [...rows.values()].filter(
    (row) => inProgram.has(row.pc) || [...row.cells.values()].some((c) => c.mark === 'halted'),
  )
  return { cycles: recent.map((r) => r.cycle), rows: visible.sort((a, b) => a.seq - b.seq) }
}
