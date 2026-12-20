// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen, waitFor, within } from '@testing-library/react'
import { afterEach, expect, test } from 'vitest'
import App from './App'

afterEach(cleanup)

const button = (name: string) => screen.getByRole<HTMLButtonElement>('button', { name })
const source = () => screen.getByRole<HTMLTextAreaElement>('textbox', { name: 'Assembly source' })
const program = () => within(screen.getByRole('region', { name: 'Program' }))

async function open() {
  render(<App />)
  await waitFor(() => expect(button('Assemble').disabled).toBe(false))
}

test('choosing a sample loads and assembles it', async () => {
  await open()
  expect(button('Step').disabled).toBe(true)
  fireEvent.change(screen.getByLabelText('Sample program'), { target: { value: '06_loop_sum.s' } })
  expect(source().value).toContain('loop')
  expect(button('Step').disabled).toBe(false)
  fireEvent.click(button('Step'))
  expect(screen.getByText('cycle 1')).toBeTruthy()
})

test('errors are listed with their line, and editing marks the program out of date', async () => {
  await open()
  fireEvent.change(source(), { target: { value: 'nop\naddi t0, t0, 5000' } })
  fireEvent.click(button('Assemble'))
  expect(program().getByRole('listitem').textContent).toContain('Line 2')

  fireEvent.change(source(), { target: { value: 'nop' } })
  fireEvent.click(button('Assemble'))
  expect(program().queryByRole('listitem')).toBeNull()
  fireEvent.change(source(), { target: { value: 'nop\nnop' } })
  expect(screen.getByText(/not assembled/)).toBeTruthy()
})

test('entries is disabled for a static predictor', async () => {
  await open()
  fireEvent.change(screen.getByLabelText('Predictor'), { target: { value: 'taken' } })
  expect(screen.getByLabelText<HTMLSelectElement>('Entries').disabled).toBe(true)
})

test('registers, memory and metrics follow a run', async () => {
  await open()
  expect(screen.getByRole('region', { name: 'Metrics' }).textContent).toContain('No metrics yet')
  fireEvent.change(source(), { target: { value: 'li t0, -2\nsw t0, -4(sp)\nebreak' } })
  fireEvent.click(button('Assemble'))
  expect(screen.getByRole('region', { name: 'Metrics' }).textContent).toContain('n/a')
  fireEvent.click(button('Stack'))
  fireEvent.change(screen.getByLabelText('Speed'), { target: { value: 'max' } })
  fireEvent.click(button('Run'))
  await waitFor(() => expect(screen.getByText(/· halted/)).toBeTruthy())
  expect(screen.getByRole('region', { name: 'Memory' }).textContent).toContain('fffffffe')
  expect(screen.getByRole('region', { name: 'Registers' }).textContent).toContain('0xfffffffe')
  fireEvent.click(button('Show decimal'))
  expect(screen.getByRole('region', { name: 'Registers' }).textContent).toContain('t0-2')
})

test('a load-use stall is shown and explained', async () => {
  await open()
  fireEvent.change(screen.getByLabelText('Sample program'), { target: { value: '03_load_use.s' } })
  for (let i = 0; i < 5; i++) fireEvent.click(button('Step'))
  const events = screen.getByRole('region', { name: 'What happened this cycle' }).textContent
  expect(events).toMatch(/waits one cycle: lw t0, .* is still loading t0\./)
  expect(screen.getByRole('region', { name: 'Pipeline' }).textContent).toContain('stall')
})
