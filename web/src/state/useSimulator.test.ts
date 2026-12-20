// @vitest-environment jsdom
import { act, renderHook, waitFor } from '@testing-library/react'
import { expect, test } from 'vitest'
import { useSimulator } from './useSimulator'

const LOOP = 'li t0, 3\nloop: addi t0, t0, -1\nbnez t0, loop\nsw sp, 0(sp)\nebreak'
const COUNT = 'li t0, 5\nsw t0, -4(sp)\nebreak'

async function start() {
  const hook = renderHook(() => useSimulator())
  await waitFor(() => expect(hook.result.current.state.engineReady).toBe(true))
  return hook
}

test('load, step and reset', async () => {
  const { result } = await start()
  expect(result.current.state.status).toBe('empty')
  act(() => result.current.assemble(COUNT))
  expect(result.current.state.status).toBe('ready')
  expect(result.current.state.loaded?.listing).toHaveLength(3)

  act(() => result.current.step())
  expect(result.current.state.status).toBe('paused')
  expect(result.current.state.snapshot?.cycle).toBe(1)
  for (let i = 0; i < 4; i++) act(() => result.current.step())
  expect(result.current.state.changedRegs).toEqual([5])

  act(() => result.current.reset())
  expect(result.current.state.status).toBe('ready')
  expect(result.current.state.snapshot?.cycle).toBe(0)
  expect(result.current.state.history).toEqual([])
})

test('run to halt, with memory', async () => {
  const { result } = await start()
  act(() => result.current.showMemory(0x1000ff00))
  act(() => result.current.assemble(COUNT))
  act(() => result.current.setSpeed('max'))
  act(() => result.current.run())
  await waitFor(() => expect(result.current.state.status).toBe('halted'))
  expect(result.current.state.snapshot?.halt?.reason).toBe('ebreak')
  expect(result.current.state.memory[63]).toBe(5)
  act(() => result.current.step())
  expect(result.current.state.status).toBe('halted')
})

test('pause stops the cycles', async () => {
  const { result } = await start()
  act(() => result.current.assemble('loop: j loop'))
  act(() => result.current.setSpeed('max'))
  act(() => result.current.run())
  await waitFor(() => expect(result.current.state.snapshot!.cycle).toBeGreaterThan(0))
  act(() => result.current.pause())
  const cycle = result.current.state.snapshot!.cycle
  await new Promise((resolve) => setTimeout(resolve, 60))
  expect(result.current.state.status).toBe('paused')
  expect(result.current.state.snapshot!.cycle).toBe(cycle)
})

test('an option change resets the simulation and says so', async () => {
  const { result } = await start()
  act(() => result.current.assemble(LOOP))
  act(() => result.current.step())
  act(() => result.current.setOption('forwarding', false))
  expect(result.current.state.options.forwarding).toBe(false)
  expect(result.current.state.snapshot?.cycle).toBe(0)
  expect(result.current.state.message).toMatch(/reset/)
})

test('an assembly error leaves the hook usable', async () => {
  const { result } = await start()
  act(() => result.current.assemble('addi t0, t0, 5000'))
  expect(result.current.state.status).toBe('error')
  expect(result.current.state.errors[0]).toMatchObject({ line: 1, code: 'E_IMM_RANGE' })
  act(() => result.current.assemble(COUNT))
  expect(result.current.state.status).toBe('ready')
  expect(result.current.state.errors).toEqual([])
})

test('unmounting while running cancels the frame', async () => {
  const { result, unmount } = await start()
  act(() => result.current.assemble('loop: j loop'))
  act(() => result.current.run())
  unmount()
  // A frame left running would step a deleted session and throw.
  await new Promise((resolve) => setTimeout(resolve, 60))
})
