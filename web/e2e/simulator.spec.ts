// Browser points 1, 3 and 5 of PLAN.md section 8, phase 4.
import { expect, test } from '@playwright/test'

test('runs, explains a stall and reports an assembly error', async ({ page }) => {
  const errors: string[] = []
  page.on('pageerror', (error) => errors.push(error.message))
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()))
  await page.goto('/')

  const sample = page.getByLabel('Sample program')
  const region = (name: string) => page.getByRole('region', { name, exact: true })
  const button = (name: string) => page.getByRole('button', { name, exact: true })

  // 1. The loop with default options.
  await sample.selectOption('06_loop_sum.s')
  await page.getByLabel('Speed').selectOption('max')
  await button('Run').click()
  await expect(page.getByText('cycle 41', { exact: true })).toBeVisible()
  await expect(region('Metrics')).toContainText('1.242')
  await expect(region('Metrics')).toContainText('80%')
  await expect(region('Registers')).toContainText('x10 a00x00000037') // a0 = 55

  // 3. The load-use stall in cycle 5.
  await sample.selectOption('03_load_use.s')
  for (let i = 0; i < 5; i++) await button('Step').click()
  await expect(region('Pipeline').getByRole('listitem').nth(1)).toContainText('stall')
  await expect(region('What happened this cycle')).toContainText(/lw t0, .* is still loading t0\./)

  // 5. An error on its line, and the page keeps working.
  const source = page.getByRole('textbox', { name: 'Assembly source' })
  await source.fill('addi t0, t0, 5000')
  await button('Assemble').click()
  await expect(region('Program').getByRole('listitem')).toContainText('Line 1')
  await source.fill('nop')
  await button('Assemble').click()
  await button('Step').click()
  await expect(page.getByText('cycle 1', { exact: true })).toBeVisible()

  expect(errors).toEqual([])
})
