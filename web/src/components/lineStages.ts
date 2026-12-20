import type { CycleRecord, ListingRow } from '../engine/types'

// Which stages hold an instruction from each source line, using the listing.
export function lineStages(record: CycleRecord | null, listing: ListingRow[]): Map<number, number[]> {
  const lineOf = new Map(listing.map((row) => [row.pc, row.line]))
  const result = new Map<number, number[]>()
  record?.cells.forEach((cell, stage) => {
    if (cell.state !== 'insn') return
    const line = lineOf.get(cell.pc)
    if (line !== undefined) result.set(line, [...(result.get(line) ?? []), stage])
  })
  return result
}
