# World and physics

## Purpose

`World` owns the shared simulation state and coordinates per-tick updates, environment effects, physics, collisions, and rendering.

## Key files and types

- `src/world/world.h` — `World` owns body storage, both managers, resolvers, `EnvState`, and `WorldRenderer`.
- `src/world/ext/world_updating.cpp` — `World::tick_sim` update order and body integration/bounds.
- `src/world/collision_resolver/` — `CollisionResolver` builds candidate pairs and resolves body contacts.
- `src/world/food_eat_resolver/` — `FoodEatResolver` dynamically schedules cell chunks, stages per-worker `BiteResolution`s, then applies nutrient changes serially in cell order.
- `src/environment/env_zone.h` — `EnvZone` and fixed-capacity, trivially copyable `EnvState`.
- `src/environment/env_forces.h` — `zone_acceleration` and shared force application.
- `src/world/world_border.h` — `WorldBorder`, used for world bounds and spawn areas.

## Data flow and ownership

- `Simulation` calls `World::update` on the simulation thread. When a tick is due, `World::tick_sim` updates food and cells, resolves eating, applies environment effects, integrates/bounds bodies, resolves collisions, and updates statistics.
- `World` owns the `o_vector<Body>`; cells, food, and matter refer to bodies by `body_id_`. `CellManager` and `FoodManager` own their entity pools and receive the shared body pool by pointer.
- `EnvState` lives in `World`; environment commands mutate it, and `World::update_environment` applies its zone effects before body integration.
- `WorldRenderer` reads the produced `SimSnapshot`; it does not own simulation entities.

## Links to other areas

- [Entities and lifecycle](entities-and-lifecycle.md) — entity pools and their managers.
- [Simulation orchestration](simulation-orchestration.md) — thread and snapshot handoff.
- [Rendering and UI](rendering-and-ui.md) — draws world state.

## Pitfalls and invariants

- `body_id_` is an index into the shared `World::bodies_` pool; keep entity/body creation and removal paired.
- Resolver jobs run in parallel over shared pools; stage boundaries and joins must remain intact before later phases mutate those pools.
- `FoodEatResolver` rebuilds the food grid and queries current positions each tick, using a radius-bounded range query with overflow storage. Bite results carry occupied-cell order and are replayed serially in that order because food claims are order-dependent.
- Environment `EnvZone` behavior is split between `zone_acceleration` and `World::update_environment`; new zone kinds may need both paths.
- `FoodManager` sizes each pheromone-grid side as `1 << food_pheromone_grid_power`; power 9 therefore means 512 cells per side. Grid-wide work scales with the square of this value.
