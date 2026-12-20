import type { Simulator, Speed } from '../state/useSimulator'

interface Props {
  simulator: Simulator
  onAssemble: () => void
  stale: boolean
}

export function Toolbar({ simulator, onAssemble, stale }: Props) {
  const { engineReady, status, loaded, snapshot, message, speed } = simulator.state
  const running = status === 'running'
  const canStep = status === 'ready' || status === 'paused'

  return (
    <div className="flex flex-wrap items-center gap-2 border-y border-stone-300 bg-white px-4 py-2">
      <button type="button" className="button" onClick={onAssemble} disabled={!engineReady}>
        Assemble
      </button>
      <button type="button" className="button" onClick={simulator.step} disabled={!canStep}>
        Step
      </button>
      <button type="button" className="button w-20" onClick={running ? simulator.pause : simulator.run} disabled={!running && !canStep}>
        {running ? 'Pause' : 'Run'}
      </button>
      <button type="button" className="button" onClick={simulator.reset} disabled={!loaded}>
        Reset
      </button>
      <label className="flex items-center gap-1 text-sm">
        Speed
        <select
          className="select"
          value={String(speed)}
          onChange={(event) => {
            const value = event.target.value
            simulator.setSpeed(value === 'max' ? 'max' : (Number(value) as Speed))
          }}
        >
          <option value="2">2 cycles/s</option>
          <option value="10">10 cycles/s</option>
          <option value="60">60 cycles/s</option>
          <option value="max">Maximum</option>
        </select>
      </label>
      {/* Not announced while running: it would speak every frame. */}
      <p className="ml-2 text-sm text-stone-700" aria-live={running ? 'off' : 'polite'}>
        <span className="font-mono">cycle {snapshot?.cycle ?? 0}</span> · {status}
        {message && ` · ${message}`}
        {stale && ' · The editor has changes that are not assembled.'}
      </p>
    </div>
  )
}
