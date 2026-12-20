# SPECULA

An interactive RISC-V pipeline simulator: a C++ engine compiled to WebAssembly, with a React + TypeScript interface. Step through a program and see forwarding, stalls, branch prediction and flushes, then compare configurations.

## Run the interface

You need Node 22 and Git. The compiled engine is committed, so no C++ tools are needed.

```sh
git clone https://github.com/hamzatheaslam01/specula.git
cd specula/web
npm ci
npm run dev
```

Open the address it prints, normally <http://localhost:5173>. For a production build, run `npm run build` and then `npm run preview`. To test: `npm run typecheck`, `npm test` and, for the browser test, `npm run e2e` (uses the installed Microsoft Edge).

## Build and test the engine

On Windows this runs in WSL (Ubuntu); Node stays on Windows. You need `g++` (with C++20), CMake 3.25 or newer, Ninja and Python 3 there:

```sh
sudo apt-get install -y g++ cmake ninja-build python3
```

From the project folder on Windows:

```powershell
wsl -d Ubuntu -- bash scripts/engine.sh test
```

```powershell
wsl -d Ubuntu -- bash scripts/engine.sh asan
```

```powershell
wsl -d Ubuntu -- bash scripts/engine.sh diff
```

On Linux, drop the `wsl -d Ubuntu --` prefix. `test` runs the unit tests, `asan` adds address and undefined-behavior sanitizers, and `diff` compares the engine with the reference oracle.

## Rebuild the WebAssembly file

Only needed after changing C++. The setup downloads the Emscripten SDK into `~/emsdk` (over 1 GB):

```powershell
wsl -d Ubuntu -- bash scripts/setup-wsl.sh
```

```powershell
wsl -d Ubuntu -- bash scripts/engine.sh wasm
```

Commit the new `web/src/engine/generated/specula.mjs`.

## Documents

- [User guide](docs/USER_GUIDE.md)
- [Instruction set and assembler](docs/ISA.md)
- [Architecture and limitations](docs/ARCHITECTURE.md)
- [Experiment results](docs/RESULTS.md)
- [PLAN.md](PLAN.md), the specification
