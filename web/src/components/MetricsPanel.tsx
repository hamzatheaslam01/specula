import type { Metrics } from '../engine/types'

const PARTS = [
  { key: 'retired', label: 'completed', color: 'bg-stage-mem' },
  { key: 'startup_cycles', label: 'startup', color: 'bg-stone-400' },
  { key: 'data_stall_cycles', label: 'data stall', color: 'bg-stage-id' },
  { key: 'control_flush_cycles', label: 'control flush', color: 'bg-stage-wb' },
] as const

const ratio = (value: number | null, digits = 3) => (value === null ? 'n/a' : value.toFixed(digits))
const percent = (value: number | null) => (value === null ? 'n/a' : `${+(100 * value).toFixed(1)}%`)

export function MetricsPanel({ metrics }: { metrics: Metrics | null }) {
  if (!metrics) {
    return (
      <section className="panel" aria-label="Metrics">
        <h2 className="panel-title">Metrics</h2>
        <p className="text-sm text-stone-500">No metrics yet. Assemble a program.</p>
      </section>
    )
  }
  const rows: [string, string][] = [
    ['Cycles', String(metrics.cycles)],
    ['Instructions completed', String(metrics.retired)],
    ['CPI', ratio(metrics.cpi)],
    ['IPC', ratio(metrics.ipc)],
    ['Prediction accuracy', percent(metrics.prediction_accuracy)],
    ['Branches', String(metrics.branches)],
    ['Mispredictions', String(metrics.mispredictions)],
  ]

  return (
    <section className="panel" aria-label="Metrics">
      <h2 className="panel-title">Metrics</h2>
      <dl className="grid grid-cols-[1fr_auto] gap-x-4 text-sm">
        {rows.map(([name, value]) => (
          <div key={name} className="contents">
            <dt>{name}</dt>
            <dd className="text-right font-mono">{value}</dd>
          </div>
        ))}
      </dl>
      <h3 className="mt-3 text-sm font-semibold">Where the cycles went</h3>
      <div aria-hidden="true" className="my-1 flex h-4 overflow-hidden rounded bg-stone-100">
        {PARTS.map((part) => (
          <div key={part.key} className={part.color} style={{ width: `${(100 * metrics[part.key]) / Math.max(metrics.cycles, 1)}%` }} />
        ))}
      </div>
      <ul className="flex flex-wrap gap-x-3 text-xs">
        {PARTS.map((part) => (
          <li key={part.key} className="flex items-center gap-1">
            <span aria-hidden="true" className={`inline-block h-2 w-2 ${part.color}`} />
            {part.label} {metrics[part.key]}
          </li>
        ))}
      </ul>
      <p className="mt-2 text-xs text-stone-600">
        Counters update when a slot reaches WB, so a stall or flush shows here up to three cycles after it happens.
      </p>
    </section>
  )
}
