// @vitest-environment node
import { expect, test } from 'vitest'
import { engineVersion } from './client'

test('loads the real module and reports its version', async () => {
  expect(await engineVersion()).toBe('0.1.0')
})
