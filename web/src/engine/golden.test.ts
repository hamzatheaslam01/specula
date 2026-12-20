// @vitest-environment node
// Runs every reference program in every configuration through WebAssembly.
import { describe, expect, test } from 'vitest'
import golden from '../../../reference/golden.json'
import { createSession } from './client'

const sources = import.meta.glob<string>('../../../reference/programs/*.s', {
  query: '?raw',
  import: 'default',
  eager: true,
})

const DATA_BASE = 0x10000000
const DATA_SIZE = 0x10000

// The nonzero aligned words of data memory, as golden.json writes them.
function nonzeroWords(hex: string): Record<string, string> {
  const words: Record<string, string> = {}
  for (let offset = 0; offset < hex.length; offset += 8) {
    const word = hex.slice(offset, offset + 8).match(/../g)!.reverse().join('')
    if (word !== '00000000') words[(DATA_BASE + offset / 2).toString(16)] = word
  }
  return words
}

const cases = Object.entries(golden.programs).flatMap(([name, expected]) =>
  Object.entries(expected.runs).map(([config, metrics]) => ({ name, config, expected, metrics })),
)

describe('the engine matches golden.json', () => {
  test('covers 16 programs in 8 configurations', () => {
    expect(Object.keys(sources)).toHaveLength(16)
    expect(cases).toHaveLength(128)
  })

  test.each(cases)('$name with $config', async ({ name, config, expected, metrics }) => {
    const [forwarding, predictor] = config.replace('fwd=', '').split(',')
    const session = await createSession()
    try {
      expect(session.setOption('forwarding', forwarding)).toBe('')
      expect(session.setOption('predictor', predictor)).toBe('')

      const loaded = session.load(sources[`../../../reference/programs/${name}`])
      expect(loaded.ok && loaded.listing).toEqual(expected.listing)

      const result = session.step(1_000_000)
      expect(result.halt).toEqual({ reason: expected.halt_reason, pc: expected.halt_pc })
      expect(result.regs).toEqual(expected.regs)
      expect(nonzeroWords(session.readMemory(DATA_BASE, DATA_SIZE))).toEqual(expected.nonzero_data)
      expect(result.metrics).toEqual(metrics)
    } finally {
      session.delete()
    }
  })
})
