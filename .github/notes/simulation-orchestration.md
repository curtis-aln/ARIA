# Simulation orchestration

## Purpose

Owns application startup, the simulation/render loops, and the handoff of input, commands, and snapshots between them.

## Key files and types

- `src/main.cpp` — loads settings, then starts `Simulation::run_simulation`.
- `src/simulation/simulation.h` — `Simulation` owns the window, `World`, clocks, command queue, worker thread, and `TripleBuffer<SimSnapshot>`.
- `src/simulation/ext/simulation.cpp` — starts/joins the simulation thread and implements per-frame updates, snapshot publishing, and rendering.
- `src/simulation/ext/events.cpp` — translates input events into simulation commands.
- `src/simulation/ext/imgui_handling.cpp` — draws UI from a snapshot and queues UI commands.
- `src/simulation/context/sim_command.h` — `SimCommand` and command section/type definitions.
- `src/simulation/context/sim_snapshot.h` — `SimSnapshot`, the read-only render/UI view of world state.
- `src/simulation/context/triple_buffer.h` — `TripleBuffer<T>`, the single-producer/single-consumer snapshot handoff.
- `src/world/world.h` — `World`, owned by `Simulation`, owns cell/food managers and physics/resolution systems.
- `src/simulation/context/thread_role.h` — simulation/render thread-role assertions.

## Data flow and ownership

- `main` loads `aria_settings.toml`; `Simulation` constructs and owns the window and `World`.
- `Simulation::run_simulation` runs an initial update, then starts the simulation thread; the render loop remains on the original thread.
- Render/UI code queues `SimCommand`s under `m_cmd_mutex`; `resolve_modifications` swaps the queue under lock and dispatches commands on the simulation thread.
- Each update loads the latest input, updates `World`, fills a `SimSnapshot`, and publishes it through `TripleBuffer`.
- The render loop reads the latest snapshot for world drawing and ImGui. `World` owns the simulation managers; the snapshot is a separate copied view.

## Links to other areas

- [World and physics](../../src/world/) — `World` runs simulation updates and owns physical systems.
- [Rendering and UI](../../src/simulation/imgui/) — consumes snapshots and produces commands.
- [Persistence and configuration](../../src/persistence/) — startup settings are loaded before simulation construction; world saves are handled by world commands.

## Pitfalls and invariants

- `TripleBuffer<T>` requires exactly one producer and one consumer; a read reference is valid only until the consumer's next `begin_read`.
- The producer receives a previously used buffer slot and must overwrite/clear it before publishing.
- Commands are handled on the simulation thread; keep window/render operations on the render thread.
- `ARIA_ASSERT_ROLE` checks thread ownership in simulation paths. Threaded simulation exceptions are saved, then rethrown after joining.
