// The event sentences of PLAN.md section 7. Every fact comes from the engine's event.
import type { CycleRecord, EngineEvent, HaltReason, ListingRow } from '../engine/types'
import { hex, REGISTER_NAMES } from './format'

export type Describe = (seq: number) => string

export const instructionText = (pc: number, listing: ListingRow[]) => {
  const row = listing.find((r) => r.pc === pc)
  return `${row ? row.asm : '(no instruction)'} @ ${hex(pc, 4)}`
}

// Finds an instruction by sequence number in the recorded cycles, then by pc in the listing.
export function describer(history: CycleRecord[], listing: ListingRow[]): Describe {
  return (seq) => {
    for (let i = history.length - 1; i >= 0; i--) {
      for (const cell of history[i].cells) {
        if (cell.state === 'insn' && cell.seq === seq) return instructionText(cell.pc, listing)
      }
    }
    return 'an earlier instruction'
  }
}

const HALTS: Record<HaltReason, (at: string) => string> = {
  ecall: (at) => `The program finished: ecall at ${at}.`,
  ebreak: (at) => `The program finished: ebreak at ${at}.`,
  end_of_program: (at) => `The program ran past its last instruction, to ${at}.`,
  fetch_access_fault: (at) => `Stopped: there is no code at ${at}.`,
  illegal_instruction: (at) => `Stopped: the word at ${at} is not a supported instruction.`,
  instr_address_misaligned: (at) => `Stopped: the jump or branch at ${at} targets an address that is not a multiple of 4.`,
  load_address_misaligned: (at) => `Stopped: the load at ${at} uses a misaligned address.`,
  store_address_misaligned: (at) => `Stopped: the store at ${at} uses a misaligned address.`,
  load_access_fault: (at) => `Stopped: the load at ${at} reads outside data memory.`,
  store_access_fault: (at) => `Stopped: the store at ${at} writes outside data memory.`,
  cycle_limit: (at) => `Stopped at the cycle limit. The next fetch would have been at ${at}.`,
}

export const haltSentence = (reason: HaltReason, pc: number) => HALTS[reason](hex(pc, 4))

const direction = (taken: boolean) => (taken ? 'taken' : 'not taken')

export function sentence(event: EngineEvent, describe: Describe): string {
  switch (event.type) {
    case 'forward':
      return `${REGISTER_NAMES[event.reg]} for ${describe(event.seq)} came directly from ${describe(event.producerSeq)} through the ${event.from} path.`
    case 'stall':
      return event.reason === 'load_use'
        ? `${describe(event.seq)} waits one cycle: ${describe(event.producerSeq)} is still loading ${REGISTER_NAMES[event.reg]}.`
        : `${describe(event.seq)} waits: ${describe(event.producerSeq)} has not written ${REGISTER_NAMES[event.reg]} yet, and forwarding is off.`
    case 'branch': {
      const counter =
        event.stateBefore !== null && event.stateAfter !== null ? ` Counter ${event.stateBefore} → ${event.stateAfter}.` : ''
      const verdict = event.predicted === event.taken ? 'correct' : 'wrong'
      return `${describe(event.seq)} was predicted ${direction(event.predicted)} and was ${direction(event.taken)}: ${verdict}.${counter}`
    }
    case 'flush':
      return event.reason === 'mispredict'
        ? `Wrong prediction: the two instructions behind it are discarded. Fetch continues at ${hex(event.target, 4)}.`
        : `The jump target was only known in EX: two instructions are discarded. Fetch continues at ${hex(event.target, 4)}.`
    case 'halt':
      return haltSentence(event.reason, event.pc)
  }
}
