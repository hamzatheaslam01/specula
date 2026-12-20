import tailwindcss from '@tailwindcss/vite'
import react from '@vitejs/plugin-react'
import { defineConfig } from 'vitest/config'

// https://vite.dev/config/
export default defineConfig({
  plugins: [react(), tailwindcss()],
  // The sample programs live in ../reference.
  // e2e/ belongs to Playwright.
  test: { include: ['src/**/*.test.{ts,tsx}'] },
  server: { fs: { allow: ['.', '../reference'] } },
})
