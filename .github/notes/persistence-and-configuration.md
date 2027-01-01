# Persistence and configuration

## Purpose

Loads startup settings and saves/restores whole worlds or portable organism blueprints.

## Key files and types

- `CMakeLists.txt` — declares C++23, fetches dependencies, and copies media/config beside the executable.
- `aria_settings.toml` — startup values consumed by `load_settings`.
- `src/simulation/settings/settings.h` — `SimulationSettings` and `load_settings` interface.
- `src/simulation/settings/settings.cpp` — locates the executable directory and requires configured TOML keys.
- `src/persistence/world_serializer.h` — `WorldSerializer`, `WorldInfo`, and save/load/peek interface.
- `src/persistence/world_serializer.cpp` — versioned binary world format and pool serialization.
- `src/persistence/organism_blueprint.h` — plain-data `OrganismBlueprint`, cell/spring records, and pending `Placement`.
- `src/persistence/organism_blueprint.cpp` — TOML blueprint read/write and tracker conversion.
- `src/managers/cell_manager/ext/spawn_organism.cpp` — applies a blueprint to new live cell/tendon entities.

## Data flow and ownership

- `main` calls `load_settings`; `load_settings` resolves the supplied path relative to the executable and fills static settings before `Simulation` construction.
- CMake copies `aria_settings.toml` and `media` to the executable directory. Save UI paths use `PROJECT_ROOT` for `saves/`.
- World save/load requests travel as `SimCommand`s and execute on the simulation thread; `WorldSerializer::peek` reads display metadata without loading the world.
- Organism blueprints are value data without live IDs. The UI saves from a `ProtozoaTracker`, loads a preview, and arms `Placement`; a world click queues organism spawning.

## Links to other areas

- [Simulation orchestration](simulation-orchestration.md) — config startup and command dispatch.
- [Entities and lifecycle](entities-and-lifecycle.md) — blueprint data is instantiated as live entities.
- [World and physics](world-and-physics.md) — world serialization reads/replaces `World` state.

## Pitfalls and invariants

- World files are build/layout-sensitive binary data; magic, version, and stored struct sizes must match before load.
- `WorldSerializer::save/load` run between simulation ticks; don't call them concurrently with world mutation.
- Missing required settings throw; config must contain all keys used by `load_settings`.
- `PROJECT_ROOT` is compiled from the source directory; packaged-build save-path behavior is unverified.
