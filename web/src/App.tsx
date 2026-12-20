import { useState } from 'react'
import { CompareTab } from './components/CompareTab'
import { ConfigBar } from './components/ConfigBar'
import { EventPanel } from './components/EventPanel'
import { lineStages } from './components/lineStages'
import { MemoryPanel } from './components/MemoryPanel'
import { MetricsPanel } from './components/MetricsPanel'
import { PipelineDiagram } from './components/PipelineDiagram'
import { PipelineView } from './components/PipelineView'
import { ProgramEditor } from './components/ProgramEditor'
import { RegisterPanel } from './components/RegisterPanel'
import { Toolbar } from './components/Toolbar'
import { samples } from './samples'
import { useSimulator } from './state/useSimulator'

const TABS = ['Simulator', 'Compare'] as const

export default function App() {
  const simulator = useSimulator()
  const { state } = simulator
  const [source, setSource] = useState('')
  const [sample, setSample] = useState('')
  const [tab, setTab] = useState<(typeof TABS)[number]>('Simulator')

  const record = state.snapshot?.record ?? null
  const listing = state.loaded?.listing ?? []
  const stale = state.loaded !== null && state.loaded.source !== source
  const highlighted = stale || !state.loaded ? new Map<number, number[]>() : lineStages(record, listing)

  const chooseSample = (name: string) => {
    const chosen = samples.find((s) => s.name === name)
    if (!chosen) return
    setSample(name)
    setSource(chosen.source)
    simulator.assemble(chosen.source)
  }

  return (
    <div>
      <header className="flex flex-wrap items-center justify-between gap-4 px-4 py-2">
        <div className="flex items-center gap-4">
          <h1 className="text-2xl font-semibold">SPECULA</h1>
          <nav aria-label="View" className="flex gap-1">
            {TABS.map((name) => (
              <button
                key={name}
                type="button"
                className={`button ${tab === name ? 'border-stone-800 font-semibold underline' : ''}`}
                aria-current={tab === name ? 'page' : undefined}
                onClick={() => {
                  // A run does not continue out of sight.
                  simulator.pause()
                  setTab(name)
                }}
              >
                {name}
              </button>
            ))}
          </nav>
        </div>
        <ConfigBar simulator={simulator} sample={sample} onSample={chooseSample} />
      </header>
      {/* Both views stay mounted, so switching tabs loses nothing. */}
      <div hidden={tab !== 'Simulator'}>
        <Toolbar simulator={simulator} onAssemble={() => simulator.assemble(source)} stale={stale} />
        <main className="grid grid-cols-[minmax(0,2fr)_minmax(0,3fr)] gap-3 p-3">
          <ProgramEditor
            source={source}
            onChange={(text) => {
              setSource(text)
              setSample('')
            }}
            errors={state.errors}
            lineStages={highlighted}
          />
          <div className="flex min-w-0 flex-col gap-3">
            <PipelineView record={record} listing={listing} />
            <EventPanel record={record} history={state.history} listing={listing} halt={state.snapshot?.halt ?? null} />
            <PipelineDiagram history={state.history} listing={listing} />
          </div>
        </main>
        <div className="grid grid-cols-3 items-start gap-3 px-3 pb-3">
          <RegisterPanel snapshot={state.loaded ? state.snapshot : null} changed={state.changedRegs} />
          <MemoryPanel
            address={state.memoryAddress}
            words={state.loaded ? state.memory : []}
            changed={state.changedWords}
            onShow={simulator.showMemory}
          />
          <MetricsPanel metrics={state.loaded ? (state.snapshot?.metrics ?? null) : null} />
        </div>
      </div>
      <div hidden={tab !== 'Compare'}>
        <CompareTab source={state.loaded?.source ?? null} entries={state.options.entries} />
      </div>
    </div>
  )
}
