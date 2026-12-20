import { describe, expect, test } from 'vitest'
import type { EngineEvent, HaltReason } from '../engine/types'
import { haltSentence, sentence } from './sentences'

const describeSeq = (seq: number) => `I${seq}`
const say = (event: EngineEvent) => sentence(event, describeSeq)

describe('event sentences', () => {
  test('forward', () => {
    expect(say({ type: 'forward', operand: 'rs1', reg: 5, from: 'EX/MEM', seq: 2, producerSeq: 1, value: 0 })).toBe(
      't0 for I2 came directly from I1 through the EX/MEM path.',
    )
  })
  test('both kinds of stall', () => {
    expect(say({ type: 'stall', reason: 'load_use', reg: 5, seq: 2, producerSeq: 1 })).toBe('I2 waits one cycle: I1 is still loading t0.')
    expect(say({ type: 'stall', reason: 'raw', reg: 10, seq: 2, producerSeq: 1 })).toBe(
      'I2 waits: I1 has not written a0 yet, and forwarding is off.',
    )
  })
  test('branch with and without a counter', () => {
    const branch = { type: 'branch' as const, seq: 3, pc: 8 }
    expect(say({ ...branch, predicted: false, taken: true, stateBefore: 1, stateAfter: 2 })).toBe(
      'I3 was predicted not taken and was taken: wrong. Counter 1 → 2.',
    )
    expect(say({ ...branch, predicted: true, taken: true, stateBefore: null, stateAfter: null })).toBe(
      'I3 was predicted taken and was taken: correct.',
    )
  })
  test('both kinds of flush', () => {
    expect(say({ type: 'flush', reason: 'mispredict', seq: 3, target: 8 })).toBe(
      'Wrong prediction: the two instructions behind it are discarded. Fetch continues at 0x0008.',
    )
    expect(say({ type: 'flush', reason: 'jalr', seq: 3, target: 16 })).toBe(
      'The jump target was only known in EX: two instructions are discarded. Fetch continues at 0x0010.',
    )
  })
  test('every halt reason names its address', () => {
    const reasons: HaltReason[] = [
      'ecall', 'ebreak', 'end_of_program', 'fetch_access_fault', 'illegal_instruction', 'instr_address_misaligned',
      'load_address_misaligned', 'store_address_misaligned', 'load_access_fault', 'store_access_fault', 'cycle_limit',
    ]
    for (const reason of reasons) expect(haltSentence(reason, 20)).toContain('0x0014')
    expect(say({ type: 'halt', reason: 'ebreak', pc: 20 })).toBe('The program finished: ebreak at 0x0014.')
  })
})
