// @vitest-environment node
import { expect, test } from 'vitest'
import { createSession } from '../engine/client'
import { COLUMNS, diagramRows } from './diagramRows'

async function run(source: string) {
  const session = await createSession()
  try {
    const loaded = session.load(source)
    if (!loaded.ok) throw new Error('does not assemble')
    session.step(200)
    return diagramRows(session.history(64), loaded.listing)
  } finally {
    session.delete()
  }
}

const marks = (row: { cells: Map<number, { stage: string; mark: string }> }) =>
  [...row.cells.values()].map((c) => c.stage + (c.mark && `:${c.mark}`)).join(' ')

test('a stall keeps the consumer in ID for two cycles', async () => {
  const { rows } = await run('lw t0, -4(sp)\naddi t0, t0, 1\nebreak')
  expect(marks(rows[1])).toBe('IF ID:stalled ID EX MEM WB')
})

test('a flush marks the wrong-path instructions', async () => {
  const { rows } = await run('beq zero, zero, end\nnop\nnop\nend: ebreak')
  expect(marks(rows[1])).toBe('IF ID:flushed')
  expect(marks(rows[2])).toBe('IF:flushed')
})

test('a halt is marked, and fetches past the end are hidden', async () => {
  const { rows } = await run('nop\nebreak')
  expect(rows.map((r) => r.pc)).toEqual([0, 4])
  expect(marks(rows[1])).toBe('IF ID EX MEM WB:halted')
})

test('the slot that ran off the end is shown because it stopped the run', async () => {
  const { rows } = await run('nop')
  expect(rows.map((r) => r.pc)).toEqual([0, 4])
  expect(marks(rows[1])).toContain('WB:halted')
})

test('only the last 32 cycles are columns', async () => {
  const { cycles } = await run('loop: j loop')
  expect(cycles).toHaveLength(COLUMNS)
  expect(cycles.at(-1)).toBe(200)
})
