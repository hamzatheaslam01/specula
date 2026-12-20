# SPECULA

An interactive simulator for a five-stage RISC-V pipeline that runs in the browser.

Write a small RV32I assembly program, step through it one clock cycle at a time, and see why the processor forwards a value, stalls, or throws instructions away after a wrong branch guess. The simulation engine is written in C++ and compiled to WebAssembly, with a React and TypeScript interface. There is no server.

## Features

- Built-in assembler with line-numbered error messages, and 16 sample programs
- Five pipeline stages, a cycle-by-cycle pipeline diagram and a plain sentence for each hazard
- Forwarding on or off, and four branch predictors: always not taken, always taken, 1-bit and 2-bit
- Registers, memory, CPI, IPC, prediction accuracy and a breakdown of where the cycles went
- A comparison of all 8 configurations, with charts and CSV download
- Checked against a sequential interpreter and an independent Python reference model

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
