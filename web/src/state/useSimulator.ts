// All simulator state. Every value shown comes from the engine; nothing is computed about hazards here.
import { useCallback, useEffect, useMemo, useReducer, useRef } from 'react'
import { createSession, type SimulatorSession } from '../engine/client'
import type { CycleRecord, ListingRow, LoadResult, Snapshot } from '../engine/types'

export type Status = 'empty' | 'ready' | 'running' | 'paused' | 'halted' | 'error'
export type Predictor = 'not_taken' | 'taken' | 'one_bit' | 'two_bit'
export type Speed = 2 | 10 | 60 | 'max'
export interface Options {
  forwarding: boolean
  predictor: Predictor
  entries: number
}
export type AsmError = Extract<LoadResult, { ok: false }>['errors'][number]

export const DATA_BASE = 0x10000000
export const DATA_END = 0x10010000
export const MEMORY_WORDS = 64
export const HISTORY_CYCLES = 64
const MAX_STEPS_PER_FRAME = 20000

export interface SimulatorState {
  engineReady: boolean
  status: Status
  loaded: { source: string; listing: ListingRow[] } | null
  errors: AsmError[]
  snapshot: Snapshot | null
  history: CycleRecord[]
  changedRegs: number[]
  memoryAddress: number
  memory: number[] // words from memoryAddress
  changedWords: number[] // indexes into memory
  options: Options
  speed: Speed
  message: string
}

const initialState: SimulatorState = {
  engineReady: false,
  status: 'empty',
  loaded: null,
  errors: [],
  snapshot: null,
  history: [],
  changedRegs: [],
  memoryAddress: DATA_BASE,
  memory: [],
  changedWords: [],
  options: { forwarding: true, predictor: 'two_bit', entries: 64 },
  speed: 10,
  message: '',
}

interface EngineView {
  snapshot: Snapshot
  history: CycleRecord[]
  memory: number[]
}

type Action =
  | { type: 'engineReady' }
  | { type: 'sync'; view: EngineView; status: Status; message: string; fresh?: boolean }
  | { type: 'loaded'; loaded: SimulatorState['loaded'] }
  | { type: 'loadFailed'; errors: AsmError[] }
  | { type: 'status'; status: Status; message: string }
  | { type: 'options'; options: Options; message: string }
  | { type: 'speed'; speed: Speed }
  | { type: 'memory'; address: number; memory: number[] }

const differences = (before: number[] | undefined, after: number[]) =>
  before ? after.flatMap((value, i) => (before[i] !== undefined && before[i] !== value ? [i] : [])) : []

function reducer(state: SimulatorState, action: Action): SimulatorState {
  switch (action.type) {
    case 'engineReady':
      return { ...state, engineReady: true }
    case 'sync':
      return {
        ...state,
        ...action.view,
        status: action.status,
        message: action.message,
        changedRegs: action.fresh ? [] : differences(state.snapshot?.regs, action.view.snapshot.regs),
        changedWords: action.fresh ? [] : differences(state.memory, action.view.memory),
      }
    case 'loaded':
      return { ...state, loaded: action.loaded, errors: [] }
    case 'loadFailed':
      return { ...state, status: 'error', errors: action.errors, message: 'The program has errors.' }
    case 'status':
      return { ...state, status: action.status, message: action.message }
    case 'options':
      return { ...state, options: action.options, message: action.message }
    case 'speed':
      return { ...state, speed: action.speed }
    case 'memory':
      return { ...state, memoryAddress: action.address, memory: action.memory, changedWords: [] }
  }
}

// MEMORY_WORDS little-endian words starting at address.
function readWords(session: SimulatorSession, address: number): number[] {
  const bytes = session.readMemory(address, 4 * MEMORY_WORDS)
  return Array.from({ length: MEMORY_WORDS }, (_, i) => {
    const pairs = bytes.slice(8 * i, 8 * i + 8).match(/../g) ?? []
    return Number.parseInt(pairs.reverse().join('') || '0', 16)
  })
}

export function clampMemoryAddress(address: number): number {
  const aligned = address - (address % 4)
  return Math.min(Math.max(aligned, DATA_BASE), DATA_END - 4 * MEMORY_WORDS)
}

export function useSimulator() {
  const [state, dispatch] = useReducer(reducer, initialState)
  const sessionRef = useRef<SimulatorSession | null>(null)
  const frameRef = useRef<number | null>(null)
  // Values the animation frame and callbacks need without being recreated.
  const stateRef = useRef(state)
  useEffect(() => {
    stateRef.current = state
  }, [state])

  const stopFrames = useCallback(() => {
    if (frameRef.current !== null) cancelAnimationFrame(frameRef.current)
    frameRef.current = null
  }, [])

  useEffect(() => {
    let disposed = false
    void createSession().then((session) => {
      if (disposed) {
        session.delete()
        return
      }
      sessionRef.current = session
      dispatch({ type: 'engineReady' })
    })
    return () => {
      disposed = true
      stopFrames()
      sessionRef.current?.delete()
      sessionRef.current = null
    }
  }, [stopFrames])

  const actions = useMemo(() => {
    const view = (session: SimulatorSession, snapshot = session.snapshot()): EngineView => ({
      snapshot,
      history: session.history(HISTORY_CYCLES),
      memory: readWords(session, stateRef.current.memoryAddress),
    })

    const afterStep = (session: SimulatorSession, snapshot: Snapshot, status: Status) => {
      const halted = snapshot.halt !== null
      dispatch({
        type: 'sync',
        view: view(session, snapshot),
        status: halted ? 'halted' : status,
        message: halted ? 'Halted.' : status === 'running' ? 'Running.' : 'Paused.',
      })
      return halted
    }

    const restart = (session: SimulatorSession, message: string) => {
      stopFrames()
      session.reset()
      dispatch({ type: 'sync', view: view(session), status: 'ready', message, fresh: true })
    }

    return {
      assemble(source: string) {
        const session = sessionRef.current
        if (!session) return
        stopFrames()
        const result = session.load(source)
        if (!result.ok) {
          dispatch({ type: 'loadFailed', errors: result.errors })
          return
        }
        dispatch({ type: 'loaded', loaded: { source, listing: result.listing } })
        const count = result.listing.length
        dispatch({
          type: 'sync',
          view: view(session),
          status: 'ready',
          message: `Assembled ${count} instruction${count === 1 ? '' : 's'}.`,
          fresh: true,
        })
      },

      step() {
        const session = sessionRef.current
        const { status } = stateRef.current
        if (!session || !['ready', 'running', 'paused'].includes(status)) return
        stopFrames()
        afterStep(session, session.step(1), 'paused')
      },

      run() {
        const session = sessionRef.current
        const { status } = stateRef.current
        if (!session || (status !== 'ready' && status !== 'paused') || frameRef.current !== null) return
        dispatch({ type: 'status', status: 'running', message: 'Running.' })
        let previous: number | null = null
        let owed = 1 // the first frame steps at once
        const frame = (time: number) => {
          const { speed } = stateRef.current
          let cycles = MAX_STEPS_PER_FRAME
          if (speed !== 'max') {
            if (previous !== null) owed += (Math.max(time - previous, 0) * speed) / 1000
            cycles = Math.floor(owed)
            owed -= cycles
          }
          previous = time
          if (cycles > 0 && afterStep(session, session.step(cycles), 'running')) {
            frameRef.current = null
            return
          }
          frameRef.current = requestAnimationFrame(frame)
        }
        frameRef.current = requestAnimationFrame(frame)
      },

      pause() {
        if (frameRef.current === null) return
        stopFrames()
        dispatch({ type: 'status', status: 'paused', message: 'Paused.' })
      },

      reset() {
        const session = sessionRef.current
        if (session && stateRef.current.loaded) restart(session, 'Reset.')
      },

      setOption<K extends keyof Options>(key: K, value: Options[K]) {
        const session = sessionRef.current
        if (!session) return
        const text = typeof value === 'boolean' ? (value ? 'on' : 'off') : String(value)
        if (session.setOption(key, text) !== '') return
        const options = { ...stateRef.current.options, [key]: value }
        const name = { forwarding: 'Forwarding', predictor: 'Predictor', entries: 'Table size' }[key]
        const loaded = stateRef.current.loaded !== null
        const message = loaded ? `${name} changed: the simulation was reset.` : `${name} changed.`
        dispatch({ type: 'options', options, message })
        if (loaded) restart(session, message)
      },

      setSpeed(speed: Speed) {
        dispatch({ type: 'speed', speed })
      },

      showMemory(address: number) {
        const session = sessionRef.current
        if (!session) return
        const clamped = clampMemoryAddress(address)
        stateRef.current = { ...stateRef.current, memoryAddress: clamped }
        dispatch({ type: 'memory', address: clamped, memory: readWords(session, clamped) })
      },
    }
  }, [stopFrames])

  return { state, ...actions }
}

export type Simulator = ReturnType<typeof useSimulator>
