import { useEffect, useState } from 'react'
import { engineVersion } from './engine/client'

export default function App() {
  const [status, setStatus] = useState('Loading engine…')

  useEffect(() => {
    engineVersion().then(
      (version) => setStatus(`Engine ${version}`),
      (error: unknown) => setStatus(`Engine failed to load: ${String(error)}`),
    )
  }, [])

  return (
    <main className="p-6">
      <h1 className="text-2xl font-semibold">SPECULA</h1>
      <p className="font-mono" aria-live="polite">
        {status}
      </p>
    </main>
  )
}
