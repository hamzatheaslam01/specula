import { useEffect, useRef } from 'react'
import type { CycleRecord, ListingRow } from '../engine/types'
import { diagramRows, type DiagramCell } from './diagramRows'
import { instructionText } from './sentences'
import { STAGE_BACKGROUND, STAGES } from './stages'

function Stage({ cell }: { cell: DiagramCell }) {
  const flushed = cell.mark === 'flushed'
  return (
    <span className={`block rounded px-1 text-center text-white ${STAGE_BACKGROUND[STAGES.indexOf(cell.stage)]}`}>
      <span className={flushed ? 'line-through decoration-2' : ''}>{cell.stage}</span>
      {cell.mark !== '' && <span className="block text-[10px] leading-3">{cell.mark === 'stalled' ? 'stall' : cell.mark}</span>}
    </span>
  )
}

export function PipelineDiagram({ history, listing }: { history: CycleRecord[]; listing: ListingRow[] }) {
  const { cycles, rows } = diagramRows(history, listing)
  const box = useRef<HTMLDivElement>(null)
  const last = cycles.at(-1)

  // Keep the newest cycle in view.
  useEffect(() => {
    if (box.current) {
      box.current.scrollLeft = box.current.scrollWidth
      box.current.scrollTop = box.current.scrollHeight
    }
  }, [last])

  return (
    <section className="panel" aria-label="Pipeline diagram">
      <h2 className="panel-title">Pipeline diagram</h2>
      {rows.length === 0 ? (
        <p className="text-sm text-stone-500">No cycles yet. Each row will be an instruction and each column a cycle.</p>
      ) : (
        <div ref={box} className="max-h-72 overflow-auto" tabIndex={0}>
          <table className="border-separate border-spacing-0.5 font-mono text-xs">
            <thead>
              <tr>
                <th className="sticky left-0 bg-white text-left font-normal text-stone-500">instruction</th>
                {cycles.map((cycle) => (
                  <th key={cycle} className="min-w-9 font-normal text-stone-500">
                    {cycle}
                  </th>
                ))}
              </tr>
            </thead>
            <tbody>
              {rows.map((row) => (
                <tr key={row.seq}>
                  <th scope="row" className="sticky left-0 z-10 whitespace-nowrap bg-white pr-2 text-left font-normal">
                    {instructionText(row.pc, listing)}
                  </th>
                  {cycles.map((cycle) => {
                    const cell = row.cells.get(cycle)
                    return <td key={cycle}>{cell && <Stage cell={cell} />}</td>
                  })}
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </section>
  )
}
