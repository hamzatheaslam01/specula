import { samples } from '../samples'
import type { Predictor, Simulator } from '../state/useSimulator'

interface Props {
  simulator: Simulator
  sample: string
  onSample: (name: string) => void
}

export function ConfigBar({ simulator, sample, onSample }: Props) {
  const { engineReady, options } = simulator.state
  const isStatic = options.predictor === 'not_taken' || options.predictor === 'taken'

  return (
    <div className="flex flex-wrap items-center gap-4 text-sm">
      <label className="flex items-center gap-1">
        Sample program
        <select className="select" value={sample} disabled={!engineReady} onChange={(event) => onSample(event.target.value)}>
          <option value="">choose…</option>
          {samples.map((s) => (
            <option key={s.name} value={s.name}>
              {s.name}
            </option>
          ))}
        </select>
      </label>
      <label className="flex items-center gap-1">
        <input
          type="checkbox"
          checked={options.forwarding}
          disabled={!engineReady}
          onChange={(event) => simulator.setOption('forwarding', event.target.checked)}
        />
        Forwarding
      </label>
      <label className="flex items-center gap-1">
        Predictor
        <select
          className="select"
          value={options.predictor}
          disabled={!engineReady}
          onChange={(event) => simulator.setOption('predictor', event.target.value as Predictor)}
        >
          <option value="not_taken">Always not taken</option>
          <option value="taken">Always taken</option>
          <option value="one_bit">1-bit</option>
          <option value="two_bit">2-bit</option>
        </select>
      </label>
      <label className="flex items-center gap-1">
        Entries
        <select
          className="select"
          value={options.entries}
          disabled={!engineReady || isStatic}
          onChange={(event) => simulator.setOption('entries', Number(event.target.value))}
        >
          {[1, 4, 16, 64, 256].map((n) => (
            <option key={n} value={n}>
              {n}
            </option>
          ))}
        </select>
      </label>
    </div>
  )
}
