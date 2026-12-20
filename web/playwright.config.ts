import { defineConfig } from '@playwright/test'

export default defineConfig({
  testDir: './e2e',
  use: {
    baseURL: 'http://localhost:4173',
    // Uses the installed Microsoft Edge, so no browser is downloaded.
    // Set PW_CHANNEL=chrome, or "chromium" after `npx playwright install chromium`, to use another.
    channel: process.env.PW_CHANNEL ?? 'msedge',
    viewport: { width: 1280, height: 900 },
  },
  // Tests the production build.
  webServer: {
    command: 'npm run build && npm run preview -- --port 4173 --strictPort',
    url: 'http://localhost:4173',
    reuseExistingServer: false,
    timeout: 120_000,
  },
})
