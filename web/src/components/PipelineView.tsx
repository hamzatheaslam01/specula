import type { Cell, CycleRecord, ListingRow } from '../engine/types'
import { hex } from './format'
import { STAGE_BACKGROUND, STAGES } from './stages'

const BUBBLES = {
  data: 'bubble: data hazard',
  control: 'bubble: branch or jump flush',
  startup: 'empty: starting up',
}

function Card({ cell, stage, listing }: { cell: Cell; stage: number; listing: ListingRow[] }) {
  const row = cell.state === 'insn' ? listing.find((r) => r.pc === cell.pc) : undefined
  return (
    <li className="overflow-hidden rounded border border-stone-300">
      <h3 className={`px-2 py-1 text-sm font-semibold text-white ${STAGE_BACKGROUND[stage]}`}>{STAGES[stage]}</h3>
      <div className="min-h-20 p-2 text-xs">
        {cell.state === 'insn' ? (
          <>
            <p className="font-mono text-stone-500">{hex(cell.pc, 4)}</p>
            <p className={`font-mono text-sm ${cell.mark === 'flushed' ? 'line-through' : ''}`}>{row?.asm ?? 'no instruction here'}</p>
            {cell.mark !== '' && (
              <p className="mt-1 inline-block rounded border border-stone-500 px-1 font-semibold">
                {cell.mark === 'stalled' ? 'stall' : cell.mark}
              </p>
            )}
          </>
        ) : (
          <p className="italic text-stone-600">{BUBBLES[cell.state]}</p>
        )}
      </div>
    </li>
  )
}

export function PipelineView({ record, listing }: { record: CycleRecord | null; listing: ListingRow[] }) {
  return (
    <section className="panel" aria-label="Pipeline">
      <h2 className="panel-title">Pipeline</h2>
      {!record ? (
        <p className="text-sm text-stone-500">The pipeline is empty. Assemble a program, then press Step.</p>
      ) : (
        <ol className="grid grid-cols-5 gap-2">
          {record.cells.map((cell, stage) => (
            <Card key={stage} cell={cell} stage={stage} listing={listing} />
          ))}
        </ol>
      )}
    </section>
  )
}
