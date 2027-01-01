# Rendering and UI

## Purpose

Presents snapshots of the simulation through the camera, world renderer, microscope effects, and ImGui control panel.

## Key files and types

- `src/world/world_renderer/world_renderer.h` — `WorldRenderer` owns entity batches, soft-body rendering state, grid renderers, and pheromone heatmap.
- `src/world/world_renderer/world_renderer_entities.cpp` — draws cell/matter/food batches, tendons, and organism debug overlays.
- `src/Utils/Graphics/camera/camera.hpp` — `Camera` owns the view and smooth pan, zoom, rotation, and projection state.
- `src/Utils/Graphics/microscope/imaging/imaging_controller.h` — `ImagingController` resolves time-varying imaging modes and style.
- `src/simulation/imgui/control_panel/control_panel.h` — `ControlPanel` owns tabs with `std::unique_ptr<ITab>` and pop-out state.
- `src/simulation/imgui/tabs/i_tab.h` — `ITab` interface and shared tab UI helpers.
- `src/simulation/context/sim_command.h` — `UiContext` routes render-only work locally and other commands to the simulation thread.
- `src/simulation/context/sim_snapshot.h` — `SimSnapshot` carries render arrays, stats, toggles, and trackers.

## Data flow and ownership

- `Simulation::render` reads the latest `SimSnapshot`, applies camera/imaging state, draws the backdrop and `World`, applies post-effects, then renders ImGui.
- `WorldRenderer::render` consumes snapshot data and draws pheromones, grids, tendons, entities, overlays, influence radius, and border.
- `ControlPanel` draws tabs against the same snapshot. UI changes become `SimCommand`s for the simulation thread; render-only actions stay in `Simulation`.
- `Simulation` owns the camera, microscope effects, and control panel; `World` owns `WorldRenderer`. Renderer/UI consume snapshot data rather than mutating entity pools.

## Links to other areas

- [Simulation orchestration](simulation-orchestration.md) — snapshot and command handoff.
- [World and physics](world-and-physics.md) — world renderer is part of `World`.
- [Entities and lifecycle](entities-and-lifecycle.md) — entity types represented in render data.

## Pitfalls and invariants

- `TripleBuffer<SimSnapshot>` enforces the producer/consumer handoff; don't keep a snapshot reference past the next `begin_read`.
- Camera and drawing operations are render-thread work; simulation commands are the path for changing simulation-owned state.
- Rendering range arrays must remain aligned with their corresponding positions, colors, radii, and IDs.
- Visual behavior on all GPU/driver combinations is unverified.
