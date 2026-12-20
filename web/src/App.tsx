import { useState } from 'react'
import { ConfigBar } from './components/ConfigBar'
import { lineStages } from './components/lineStages'
import { ProgramEditor } from './components/ProgramEditor'
import { Toolbar } from './components/Toolbar'
import { samples } from './samples'
import { useSimulator } from './state/useSimulator'

export default function App() {
  const simulator = useSimulator()
  const { state } = simulator
  const [source, setSource] = useState('')
  const [sample, setSample] = useState('')

  const stale = state.loaded !== null && state.loaded.source !== source
  const highlighted = stale || !state.loaded ? new Map<number, number[]>() : lineStages(state.snapshot?.record ?? null, state.loaded.listing)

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
        <h1 className="text-2xl font-semibold">SPECULA</h1>
        <ConfigBar simulator={simulator} sample={sample} onSample={chooseSample} />
      </header>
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
      </main>
    </div>
  )
}
