// The reference programs, also offered as samples in the interface.
const files = import.meta.glob<string>('../../reference/programs/*.s', {
  query: '?raw',
  import: 'default',
  eager: true,
})

export const samples = Object.entries(files)
  .map(([path, source]) => ({ name: path.slice(path.lastIndexOf('/') + 1), source }))
  .sort((a, b) => a.name.localeCompare(b.name))
