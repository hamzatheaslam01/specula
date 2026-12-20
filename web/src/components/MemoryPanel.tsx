import { useState } from 'react'
import { DATA_BASE, DATA_END, MEMORY_WORDS } from '../state/useSimulator'
import { hex } from './format'

interface Props {
  address: number
  words: number[]
  changed: number[]
  onShow: (address: number) => void
}

export function MemoryPanel({ address, words, changed, onShow }: Props) {
  const [typed, setTyped] = useState('')
  const rows = Array.from({ length: words.length / 4 }, (_, row) => row)

  return (
    <section className="panel" aria-label="Memory">
      <h2 className="panel-title">Memory</h2>
      <form
        className="mb-2 flex flex-wrap items-center gap-2 text-sm"
        onSubmit={(event) => {
          event.preventDefault()
          const value = Number(typed)
          if (typed.trim() !== '' && Number.isInteger(value)) onShow(value)
        }}
      >
        <label className="flex items-center gap-1">
          Address
          <input
            className="w-28 rounded border border-stone-400 px-1 font-mono"
            placeholder={hex(address)}
            value={typed}
            onChange={(event) => setTyped(event.target.value)}
          />
        </label>
        <button type="submit" className="button">
          Go
        </button>
        <button type="button" className="button" onClick={() => onShow(DATA_BASE)}>
          Data start
        </button>
        <button type="button" className="button" onClick={() => onShow(DATA_END - 4 * MEMORY_WORDS)}>
          Stack
        </button>
      </form>
      {words.length === 0 ? (
        <p className="text-sm text-stone-500">No memory yet. Assemble a program.</p>
      ) : (
        <table className="w-full font-mono text-xs">
          <thead className="text-stone-500">
            <tr>
              <th className="text-left font-normal">address</th>
              {['+0', '+4', '+8', '+c'].map((offset) => (
                <th key={offset} className="text-right font-normal">
                  {offset}
                </th>
              ))}
            </tr>
          </thead>
          <tbody>
            {rows.map((row) => (
              <tr key={row}>
                <th scope="row" className="text-left font-normal text-stone-500">
                  {hex(address + 16 * row)}
                </th>
                {words.slice(4 * row, 4 * row + 4).map((word, i) => {
                  const isChanged = changed.includes(4 * row + i)
                  return (
                    <td key={i} className={`text-right ${isChanged ? 'bg-amber-200 font-bold' : ''}`}>
                      {word.toString(16).padStart(8, '0')}
                    </td>
                  )
                })}
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  )
}
