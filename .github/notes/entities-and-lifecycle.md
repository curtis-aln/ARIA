# Entities and lifecycle

## Purpose

Defines the simulation's cell, tendon, food, and physical-body data; managers create, update, connect, and remove those entities.

## Key files and types

- `src/entities/body/body.h` — `Body` stores position, velocity, mass, radius, and collision cache.
- `src/entities/cell/cell.h` — `Cell` combines `CellGenome` with energy, integrity, growth, and reproduction state.
- `src/entities/spring/tendon.h` — `Tendon : Spring` adds genome and biological state to a physical connection.
- `src/entities/food/food.h` — `Food` stores nutrients, age, color, and reproduction state.
- `src/managers/cell_manager/cell_manager.h` — `CellManager` owns cell, tendon, and matter pools; it borrows the body pool.
- `src/managers/food_manager/food_manager.h` — `FoodManager` owns food and borrows the body pool.
- `src/world/food_eat_resolver/` — `FoodEatResolver` stages bite results between cells and food.

## Data flow and ownership

- `World` owns the `Body` pool and both managers. Each manager creates a body/entity pair and stores the body's pool index in `body_id_`.
- `CellManager::update` collects and applies connection/reproduction requests, applies deaths, then updates tendons, cells, and matter. `FoodManager::update` updates food; food spawning/reproduction is handled by its manager.
- `FoodEatResolver` performs bite detection against cells and food; `World` sequences it between manager updates and environment/body updates.
- `TendonLinks` and tendon endpoint IDs connect cells; organisms are discovered through those links by `ProtozoaTracker`.

## Links to other areas

- [World and physics](world-and-physics.md) — owns shared bodies and coordinates tick phases.
- [Persistence and configuration](persistence-and-configuration.md) — organism blueprints capture cells, genes, and tendon connections.
- [Simulation orchestration](simulation-orchestration.md) — drives world updates on the simulation thread.

## Pitfalls and invariants

- Keep `body_id_` references consistent with the shared body pool; the managers own entities, not their bodies.
- Store `Tendon` as `Tendon`, not `Spring`; the derived biological fields would be sliced off by a base-type container.
- Pool IDs are indices and slots may be reused; don't treat an ID as a permanent identity after removal.
- `CellManager::update` relies on deferred requests and its reproduction-before-death-before-update ordering. Tendon organic updates remain serial and ordered; independent spring-physics calculations run on the manager pool afterward, then forces are applied serially in tendon order.
- Tendon physics jobs may read shared endpoint cells/bodies, but must only write their own tendon. Keep cell mutations and body-force accumulation out of those jobs.
- Aggregate `CellManager` statistics refresh on the first tick and every 30 ticks; averages and stored peaks/tendon/matter counts can be stale by up to 29 ticks, and short-lived peaks may be missed. Snapshot cell count is refreshed live; the gameplay `min_speed` threshold and per-cell statistics still update every tick.
- Detailed behavior for every food/cell setting combination is unverified.
