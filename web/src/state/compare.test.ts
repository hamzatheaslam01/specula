// @vitest-environment node
import { expect, test } from 'vitest'
import golden from '../../../reference/golden.json'
import { samples } from '../samples'
import { compare, toCsv } from './compare'

test('the 8 runs match golden.json', async () => {
  const rows = await compare(samples.find((s) => s.name === '06_loop_sum.s')!.source, 64)
  expect(rows).toHaveLength(8)
  const runs: Record<string, object> = golden.programs['06_loop_sum.s'].runs
  for (const row of rows) expect(row.metrics).toEqual(runs[`fwd=${row.forwarding ? 'on' : 'off'},${row.predictor}`])
})

test('CSV has a header, 8 rows, and empty fields for undefined ratios', async () => {
  const lines = toCsv(await compare('nop\nebreak', 4)).trimEnd().split('\n')
  expect(lines).toHaveLength(9)
  expect(lines[0].startsWith('forwarding,predictor,entries,halt_reason,cycles,')).toBe(true)
  expect(lines[1]).toBe('on,not_taken,4,ebreak,6,2,4,0,0,0,0,0,3,0.333333,')
})
