import { useState } from 'react'
import type { Snapshot } from '../engine/types'
import { hex, REGISTER_NAMES, signed } from './format'

export function RegisterPanel({ snapshot, changed }: { snapshot: Snapshot | null; changed: number[] }) {
  const [asHex, setAsHex] = useState(true)

  return (
    <section className="panel" aria-label="Registers">
      <div className="flex items-start justify-between">
        <h2 className="panel-title">Registers</h2>
        <button type="button" className="button" aria-pressed={!asHex} onClick={() => setAsHex(!asHex)}>
          {asHex ? 'Show decimal' : 'Show hex'}
        </button>
      </div>
      {!snapshot ? (
        <p className="text-sm text-stone-500">No registers yet. Assemble a program.</p>
      ) : (
        <ul className="grid grid-cols-2 gap-x-4 font-mono text-xs">
          {snapshot.regs.map((value, i) => (
            <li key={i} className={`flex justify-between gap-2 px-1 ${changed.includes(i) ? 'bg-amber-200 font-bold' : ''}`}>
              <span className="text-stone-500">
                x{i} {REGISTER_NAMES[i]}
              </span>
              <span>
                {asHex ? hex(value) : signed(value)}
                {changed.includes(i) && <span className="sr-only"> changed</span>}
              </span>
            </li>
          ))}
        </ul>
      )}
    </section>
  )
}
