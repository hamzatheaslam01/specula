import type { CycleRecord, HaltReason, ListingRow } from '../engine/types'
import { describer, haltSentence, sentence } from './sentences'

interface Props {
  record: CycleRecord | null
  history: CycleRecord[]
  listing: ListingRow[]
  halt: { reason: HaltReason; pc: number } | null
}

export function EventPanel({ record, history, listing, halt }: Props) {
  const describe = describer(history, listing)
  const sentences = record?.events.map((event) => sentence(event, describe)) ?? []
  // The cycle limit ends a run without an event of its own.
  if (halt?.reason === 'cycle_limit') sentences.push(haltSentence(halt.reason, halt.pc))

  return (
    <section className="panel" aria-label="What happened this cycle">
      <h2 className="panel-title">What happened this cycle</h2>
      {!record ? (
        <p className="text-sm text-stone-500">Nothing yet. Press Step or Run.</p>
      ) : sentences.length === 0 ? (
        <p className="text-sm">No hazards this cycle.</p>
      ) : (
        <ul className="space-y-1 text-sm">
          {sentences.map((text, i) => (
            <li key={i}>{text}</li>
          ))}
        </ul>
      )}
    </section>
  )
}
