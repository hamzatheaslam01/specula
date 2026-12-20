// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen, waitFor } from '@testing-library/react'
import { afterEach, expect, test } from 'vitest'
import App from './App'

afterEach(cleanup)

const button = (name: string) => screen.getByRole<HTMLButtonElement>('button', { name })
const source = () => screen.getByRole<HTMLTextAreaElement>('textbox', { name: 'Assembly source' })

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
  expect(screen.getByRole('listitem').textContent).toContain('Line 2')

  fireEvent.change(source(), { target: { value: 'nop' } })
  fireEvent.click(button('Assemble'))
  expect(screen.queryByRole('listitem')).toBeNull()
  fireEvent.change(source(), { target: { value: 'nop\nnop' } })
  expect(screen.getByText(/not assembled/)).toBeTruthy()
})

test('entries is disabled for a static predictor', async () => {
  await open()
  fireEvent.change(screen.getByLabelText('Predictor'), { target: { value: 'taken' } })
  expect(screen.getByLabelText<HTMLSelectElement>('Entries').disabled).toBe(true)
})
