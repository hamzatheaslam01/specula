import { useState } from 'react'
import { Bar, BarChart, CartesianGrid, Legend, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts'
import { compare, PREDICTORS, toCsv, type ComparisonRow } from '../state/compare'

const NAMES = { not_taken: 'not taken', taken: 'taken', one_bit: '1-bit', two_bit: '2-bit' }
// Checked with the color validator: distinct with color-vision deficiencies, 3:1 on white.
const SERIES = [
  { key: 'on', name: 'forwarding on', color: '#2a78d6' },
  { key: 'off', name: 'forwarding off', color: '#eb6834' },
]

const number = (value: number | null, digits: number) => (value === null ? 'n/a' : value.toFixed(digits))
const percent = (value: number | null) => (value === null ? 'n/a' : `${+(100 * value).toFixed(1)}%`)

function chartData(rows: ComparisonRow[], value: (row: ComparisonRow) => number | null) {
  return PREDICTORS.map((predictor) => {
    const find = (forwarding: boolean) => rows.find((r) => r.predictor === predictor && r.forwarding === forwarding)!
    return { predictor: NAMES[predictor], on: value(find(true)), off: value(find(false)) }
  })
}

function Chart({ title, data, unit }: { title: string; data: object[]; unit?: string }) {
  return (
    <figure className="panel">
      <figcaption className="panel-title">{title}</figcaption>
      <ResponsiveContainer width="100%" height={260}>
        <BarChart data={data} barGap={2}>
          <CartesianGrid vertical={false} stroke="#e7e5e4" />
          <XAxis dataKey="predictor" tickLine={false} />
          <YAxis unit={unit} tickLine={false} axisLine={false} />
          <Tooltip />
          <Legend itemSorter={null} formatter={(text) => <span className="text-stone-700">{text}</span>} />
          {SERIES.map((s) => (
            <Bar key={s.key} dataKey={s.key} name={s.name} fill={s.color} radius={[4, 4, 0, 0]} maxBarSize={32} isAnimationActive={false} />
          ))}
        </BarChart>
      </ResponsiveContainer>
    </figure>
  )
}

function download(rows: ComparisonRow[]) {
  const url = URL.createObjectURL(new Blob([toCsv(rows)], { type: 'text/csv' }))
  const link = document.createElement('a')
  link.href = url
  link.download = 'specula-comparison.csv'
  link.click()
  URL.revokeObjectURL(url)
}

export function CompareTab({ source, entries }: { source: string | null; entries: number }) {
  const [result, setResult] = useState<{ source: string; entries: number; rows: ComparisonRow[] } | null>(null)
  const [busy, setBusy] = useState(false)
  // Results for another program or table size are not shown.
  const rows = result && result.source === source && result.entries === entries ? result.rows : null

  if (source === null) {
    return <p className="panel m-3 text-sm text-stone-500">Nothing to compare yet. Assemble a program first.</p>
  }

  const run = async () => {
    setBusy(true)
    try {
      setResult({ source, entries, rows: await compare(source, entries) })
    } finally {
      setBusy(false)
    }
  }
  const hasAccuracy = rows?.some((r) => r.metrics.prediction_accuracy !== null)

  return (
    <main className="space-y-3 p-3">
      <div className="flex items-center gap-2">
        <button type="button" className="button" onClick={() => void run()} disabled={busy}>
          Run all 8 configurations
        </button>
        {rows && (
          <button type="button" className="button" onClick={() => download(rows)}>
            Download CSV
          </button>
        )}
        <p className="text-sm text-stone-600" aria-live="polite">
          {busy ? 'Running…' : rows ? `Done, with ${entries} predictor table entries.` : `Uses the assembled program and ${entries} table entries.`}
        </p>
      </div>
      {rows && (
        <>
          <section className="panel overflow-auto" aria-label="Comparison table">
            <table className="w-full text-right text-sm">
              <thead>
                <tr className="border-b border-stone-300">
                  {['Forwarding', 'Predictor', 'Cycles', 'Completed', 'CPI', 'Data stalls', 'Flush cycles', 'Mispredictions', 'Accuracy', 'Ended by'].map((h) => (
                    <th key={h} className="px-2 font-semibold">
                      {h}
                    </th>
                  ))}
                </tr>
              </thead>
              <tbody className="font-mono">
                {rows.map((r) => (
                  <tr key={`${r.forwarding}${r.predictor}`} className="border-b border-stone-100">
                    <td className="px-2">{r.forwarding ? 'on' : 'off'}</td>
                    <td className="px-2">{NAMES[r.predictor]}</td>
                    <td className="px-2">{r.metrics.cycles}</td>
                    <td className="px-2">{r.metrics.retired}</td>
                    <td className="px-2">{number(r.metrics.cpi, 3)}</td>
                    <td className="px-2">{r.metrics.data_stall_cycles}</td>
                    <td className="px-2">{r.metrics.control_flush_cycles}</td>
                    <td className="px-2">{r.metrics.mispredictions}</td>
                    <td className="px-2">{percent(r.metrics.prediction_accuracy)}</td>
                    <td className="px-2">{r.halt}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </section>
          <div className="grid grid-cols-2 gap-3">
            <Chart title="Cycles per instruction (lower is better)" data={chartData(rows, (r) => r.metrics.cpi)} />
            {hasAccuracy ? (
              <Chart
                title="Prediction accuracy (higher is better)"
                unit="%"
                data={chartData(rows, (r) => (r.metrics.prediction_accuracy === null ? null : +(100 * r.metrics.prediction_accuracy).toFixed(1)))}
              />
            ) : (
              <p className="panel text-sm text-stone-500">Prediction accuracy is n/a: this program completes no branches.</p>
            )}
          </div>
        </>
      )}
    </main>
  )
}
