import type { AsmError } from '../state/useSimulator'
import { STAGE_TINT, STAGES } from './stages'

interface Props {
  source: string
  onChange: (source: string) => void
  errors: AsmError[]
  /** For each source line, the pipeline stages (0 = IF) that hold an instruction from it. */
  lineStages: Map<number, number[]>
}

export function ProgramEditor({ source, onChange, errors, lineStages }: Props) {
  const lines = source.split('\n')
  const errorLines = new Set(errors.map((error) => error.line))

  return (
    <section className="panel flex min-h-0 flex-col" aria-label="Program">
      <h2 className="panel-title">Program</h2>
      {/* The textarea grows with its text, so only this box scrolls and the rows stay aligned. */}
      <div className="h-96 overflow-auto rounded border border-stone-300 font-mono text-sm leading-5">
        <div className="flex min-h-full">
          <div aria-hidden="true" className="w-20 shrink-0 select-none border-r border-stone-200 bg-stone-50 py-1 text-right text-stone-500">
            {lines.map((_, i) => {
              const stages = lineStages.get(i + 1) ?? []
              return (
                <div key={i} className={`h-5 whitespace-nowrap pr-1 ${errorLines.has(i + 1) ? 'bg-red-200 text-red-900' : ''}`}>
                  <span className="mr-1 text-[10px] font-semibold text-stone-700">{stages.map((s) => STAGES[s]).join(' ')}</span>
                  {i + 1}
                </div>
              )
            })}
          </div>
          <div className="relative min-w-0 flex-1">
            <div aria-hidden="true" className="absolute inset-0 py-1">
              {lines.map((_, i) => {
                const stage = lineStages.get(i + 1)?.[0]
                const tint = errorLines.has(i + 1) ? 'bg-red-100' : stage === undefined ? '' : STAGE_TINT[stage]
                return <div key={i} data-line={i + 1} className={`h-5 ${tint}`} />
              })}
            </div>
            <textarea
              aria-label="Assembly source"
              className="relative block w-full resize-none overflow-x-auto overflow-y-hidden whitespace-pre bg-transparent px-2 py-1 leading-5"
              style={{ height: `${Math.max(lines.length + 1, 18) * 1.25 + 0.5}rem` }}
              wrap="off"
              spellCheck={false}
              placeholder="Type RISC-V assembly here, or choose a sample program above."
              value={source}
              onChange={(event) => onChange(event.target.value)}
            />
          </div>
        </div>
      </div>
      {errors.length > 0 && (
        <ul className="mt-2 max-h-32 overflow-auto text-sm text-red-800">
          {errors.map((error) => (
            <li key={error.line}>
              Line {error.line}: {error.message} <span className="font-mono text-xs">({error.code})</span>
            </li>
          ))}
        </ul>
      )}
    </section>
  )
}
