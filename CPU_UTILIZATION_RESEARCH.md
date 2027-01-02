# ARIA CPU utilization: source-based research brief

## Assignment for the next AI

Investigate why this C++23/SFML simulation reportedly uses about 10-15% total CPU on a 16-logical-processor machine, despite being described as using all 16 cores. The user's goal is 80%+ total CPU utilization, and they suspect thread overhead or poor thread allocation. Determine the actual bottleneck from measurements, then create an evidence-based solution that improves useful simulation throughput while preserving behavior and thread safety.

Do not treat the user's suspected cause as established. Do not increase CPU usage by adding idle/busy work. The source analysis and supplied Visual Studio screenshots are supplemented by one user-run Release benchmark sample below. It is a useful initial workload observation, not a repeated or fully controlled baseline; the reported process CPU time and exit code were missing from the monitor output.

## Current evidence

### Configuration and run state

`aria_settings.toml` currently specifies:

- `world.updating_threads = 16`
- `simulation.max_fps_updating = 0` (uncapped) and `max_fps_rendering = 144`
- `world.tick_sim_multiplier = 1`
- `world.food_pheromone_grid_power = 9`
- `cell_manager.initial_protozoa = 2000`, `food_manager.initial_food = 2500`
- configured maxima include 20,000 cells and 25,000 food items

`CustomClock::limit_frame_rate()` in `src/Utils/custom_clock.h` does not sleep when the target rate is nonpositive. `Simulation::manage_updating_frame_rate()` calls it each update, so the configured update rate does not cap a running simulation. The render loop is still capped at 144 FPS.

Important conditional: `WorldToggles::paused` defaults to `true` in `src/simulation/context/toggles/world_toggles.h`. `World::should_tick_sim()` in `src/world/ext/world_updating.cpp` returns true only for a single-frame step or when not paused. When paused, `World::update()` skips `tick_sim()` and its simulation pools, although update/render-loop work can continue. Check the actual pause state during any reproduction; a paused workload is not a valid test of simulation parallelism.

### Thread pools and scheduling

There are seven distinct `BarrierThreadPool` instances, each configured for 16 workers by the current settings: one each in `World`, `CellManager`, `FoodManager`, and `FoodEatResolver`; two in `CollisionResolver`; and one in `PheromoneGrid`. This is 112 persistent pool workers, plus application threads. It is **not** evidence that 112 workers run concurrently: `World::tick_sim()` invokes subsystem phases sequentially, and workers sleep between jobs.

`BarrierThreadPool` in `src/Utils/thread_pool.h` wakes its workers through per-worker semaphores and waits for all configured jobs to finish. It is a blocking barrier, not a shared global pool. World body updates, cell updates, and food updates partition work into fixed per-worker ranges. `CollisionResolver` detection jobs use a shared atomic work index to drain chunks. `FoodEatResolver` dynamically drains 64-cell current-position queries each tick; it records each bite's occupied-cell order and applies results serially in that order to preserve first-claim behavior.

`PheromoneGrid` is constructed with the configured 16 threads. `FoodManager` uses `1u << pheromone_grid_power`, so power 9 means 512 cells per side (262,144 cells). Its diffusion/bake work uses its pool only when the grid reaches `parallel_min_cells` (65,536). `FoodManager::fill_pheromone_grid()` gates this work on the pheromone toggle and update phase.

### Tick pipeline and visible serial work

`World::tick_sim()` in `src/world/ext/world_updating.cpp` runs these phases in order: food update, cell update, food-eating resolution, environment update, body update/collision handling, then optional statistics. Parallelism in one phase does not overlap the next phase.

Several potentially substantial operations are visibly serial:

- `CellManager::update()` in `src/managers/cell_manager/ext/updating.cpp` collects/applies connection, reproduction, and death requests, updates tendons and cell matter, and gathers statistics on the calling thread. Tendon organic changes and force accumulation remain serial; independent spring-physics calculations and cell updates use the existing manager pool. Cell matter updates remain serial.
- `FoodEatResolver::food_bite_resolution()` applies bite results serially after parallel detection.
- `CollisionResolver::handle_collision_resolutions()` processes collision vectors and pairs serially after detection work.
- `World::update_environment()` is in the tick path; its cost depends on whether environment zones exist and how much entity data they scan.
- `FoodManager::add_food_to_grid()` and `PheromoneGrid::add_pheromone()` deposits are performed serially. Pheromone diffusion can use its own pool.

Collision detection still uses its 30-tick refresh and cached/quick path. Food-bite detection now rebuilds and queries its grid every tick. Collision handling is enabled by default (`WorldToggles::toggle_collisions = true`); other toggles and actual entity counts must be recorded for a valid profile.

## User-provided Release benchmark sample

### Before snapshot gating

The user ran the Release simulation with 16 update threads. The application reported 28.2673 seconds of simulation time and 12,567 iterations (about 444.6 iterations per internal second), ending with 13,615 cells and 2,783 food items. The process monitor reported 29.5 seconds elapsed, a 25.0% peak sampled CPU share across 16 logical processors, and a 246 MB peak working set.

The monitor printed blank process CPU time and exit code, and its displayed 0.0% average CPU is therefore not a usable measurement. The process elapsed time and simulation elapsed time differ and should not be compared as if they were the same interval. This is one run without recorded hardware/power settings, render rate, or repeated measurements, so it does not establish a performance cause or a stable before/after baseline.

### After snapshot gating

The user reports updating at 60 FPS and rendering at 144 FPS. The application reported 30.0335 seconds of simulation time and 15,617 iterations (about 520.0 iterations per internal second), ending with 13,664 cells and 2,888 food items. The process monitor reported 31.5 seconds elapsed, 88.1 seconds of process CPU time, 17.5% average and 22.0% peak sampled CPU across 16 logical processors, and a 246 MB peak working set. Its exit-code field was blank.

With the reported update/render rates, the renderer should usually consume a snapshot before the next update, so snapshot gating is expected to skip little work. The two runs are not a controlled comparison: the first lacks valid average CPU, the populations differ, and there are no repeated runs or recorded hardware/power settings. The increased iteration count in the second run does not establish a gain from snapshot gating.

Step 2a gates render-snapshot assembly and publication on whether the previous frame is unread; world updates and selection tracking still run on every update. Step 2b refreshes aggregate cell statistics on the first tick and every 30 ticks. `min_speed` still advances every tick because it affects cell-death behavior; UI/history aggregates may lag by up to 29 ticks, and transient peaks may be missed. Release builds passed after both changes; no post-2b runtime benchmark has been run.

### After aggregate-statistics throttling

The user supplied a process-only benchmark summary: 41.6 seconds elapsed, 123.4 seconds of process CPU time, 18.5% average and 24.1% peak sampled CPU across 16 logical processors, and a 246 MB peak working set. The exit code was blank; simulation iterations and population counts were not included, so throughput and workload cannot be compared.

The user-provided direct-versus-pooled run at about 13,400 cells and 14,700-17,000 bodies measured pooled body updates at 57-71 microseconds versus 115-142 microseconds direct, and pooled cell updates at 180 microseconds versus 441 microseconds direct. Food updates at about 2,930 items were effectively tied (43.9 microseconds both); around 4,180 items, pooled was slightly faster (44.9 versus 47.0 microseconds). The temporary timing probes and alternating execution were removed after this comparison; normal updates use the pools. No inline cutoff was selected.

At the user's direction, pheromone-grid power 9 now creates a 512x512 grid, matching the configuration comment; the prior `2 << power` expression created 1024x1024. This reduces grid storage and full-grid work by four times while lowering spatial resolution. No user benchmark of this resolution change has been supplied yet.

## User-provided Visual Studio profiling evidence

The supplied screenshots show a Visual Studio Diagnostic Tools session in `x64-Release`, about 1 minute 20 seconds long. The CPU timeline ("% of all processors") is uneven and generally well below full utilization, with short spikes and near-zero intervals. The screenshot does not provide an average, exact processor count, app pause state, or a reliable time-to-workload mapping, so it cannot establish why utilization falls or what the run's throughput was.

The CPU Usage details list these top functions as shares of the profiler's sampled process CPU, not percentages of total machine capacity:

| Function | Total CPU | Self CPU | Source interpretation |
|---|---:|---:|---|
| `FoodEatResolver::resolve_bites_against_candidates` | 7.13% | 6.89% | Candidate food checks and distance/force tests; cost can vary with each cell's candidate list. |
| `CollisionResolver::init_collision_jobs` lambda | 4.78% | 4.06% | Collision work over active spatial-grid cells, dispatched through a shared chunk counter. |
| `Tendon::sync_oscillators` | 4.14% | 3.15% | Called from the order-dependent serial tendon-organics phase. |
| `Cell::calculate_sin_output` | 3.42% | 3.11% | Per-cell work inside the parallel cell update. |
| `CellManager::update_statistics` | 3.07% | 3.03% | Serial pass over cells, including per-cell aggregation. |

Another hot-path view attributes 46.60% total CPU (0.29% self) to the `BarrierThreadPool` worker lambda and 29.27% to the `Simulation::run_simulation` lambda. These are inclusive call-tree shares and must not be added together or read as whole-machine utilization. The worker lambda's low self share indicates its body is mostly a wrapper around job execution, not evidence that pool dispatch itself consumes 46.6% CPU. The profiler's category view reports 29.0% Kernel; this warrants checking waits/synchronization, but the category alone does not identify their cause.

A native-memory snapshot lists 128 `BarrierThreadPool::Worker` objects, matching the source-derived count of 128 pool workers for this configuration. Process memory appears near 423 MB after initial loading. Two native-heap snapshots about 35 seconds apart show +797 allocations and about +530 KB; two points do not establish a leak or identify which allocations remain live.

### What this adds to the workload-imbalance hypothesis

The profile confirms that food candidate checks and collision detection are meaningful parts of sampled CPU time, and both can do more work in dense regions. Collision detection dynamically drains chunks of active grid cells, which can rebalance uneven work but still leave a costly final chunk. Food-eating's active first-use jobs instead assign fixed ranges of cells to workers, so unequal candidate counts across ranges could leave a long tail. `CellManager::update_cells()` also uses static cell ranges. The profile does not show per-worker timings or prove that density causes imbalance in any of these paths. Record per-thread job duration and per-cell candidate/pair counts to test that hypothesis.

The measured hot functions point to several contributors, not a single confirmed bug. The serial tendon and statistics work is visible, but their reported shares alone do not prove they limit total throughput. The profile does not establish that thread-allocation overhead is the primary cause.

The tendon update now keeps order-dependent organic changes serial, parallelizes only each active tendon’s independent `Spring::update_physics` calculation using the existing `CellManager` pool, then accumulates endpoint forces serially in tendon order. This avoids concurrent writes to shared cells and bodies and does not create another pool. Release build and runtime throughput still need validation after this change.

The food-eating resolver now dynamically assigns cells in small chunks to its existing worker pools. Staged bites are sorted by occupied-cell order before serial application, preserving first-claim behavior across workers. Release build and runtime throughput still need validation after this change.

### Food candidate-check baseline and current query

Before the current-position query change, a user-run sample recorded 1,776,420,911 candidate checks over 22,246 iterations. A later run after adding the axis-aligned rejection recorded 829,879,294 checks over 10,284 iterations, or about 80,700 checks per iteration in both runs. The latter run classified 829,670,716 too-far candidates by the axis-aligned test. These are counts, not elapsed CPU time, and the different run lengths do not establish a wall-time speedup.

The current `FoodEatResolver` rebuilds its food grid each tick and queries only cells intersecting a cell's potential bite range. Its food grid retains bucket overflow and the per-thread query result is dynamically sized, replacing the former 8-ID cell cache and fixed 6-food bucket limit. This increases candidate coverage and may change which food gets eaten; serial application remains ordered by occupied-cell order. The new implementation has not yet been benchmarked against the same workload, so compare candidate checks, bites applied, and total runtime before drawing performance conclusions.

## Interpretation and hypotheses (not runtime conclusions)

- If "10-15% total" means aggregate usage over 16 logical processors, it corresponds to roughly 1.6-2.4 fully busy logical-core equivalents. This conversion is conditional on the metric's denominator. A thread migrating between processors can make all per-core graphs show activity without saturating all cores simultaneously.
- The default-paused state is the first condition to rule out. A paused run skips the tick pipeline, so it cannot demonstrate whether its 16-worker pools scale.
- If the simulation is unpaused, the serial phases and blocking stage barriers are plausible limits on parallel speedup. Source structure establishes that serial work exists, but not how much wall time it consumes.
- Eight separate pools may add thread-count, wake-up, synchronization, and scheduling overhead. The workers are persistent and semaphore-blocked, so thread creation alone is not evidence for sustained CPU consumption or the reported utilization.
- Some entity operations may be memory-bandwidth- or contention-limited. No counters or profiles currently establish this.
- "80%+ CPU" is not itself proof of a faster simulation. Compare useful throughput (ticks/second and frame latency) as well as aggregate CPU; do not make workers busy merely to reach a percentage.

## Missing measurements

The screenshots identify an `x64-Release` Visual Studio diagnostic session, but not CPU model/power mode, actual pause/toggle state, live matter/tendon counts, or environment-zone count. Neither the screenshots nor the two benchmark runs provides per-stage timings, per-worker busy/wait time, context-switch counts, or repeated throughput measurements. The first run's process CPU time and both runs' exit codes were blank.

## Required investigation and validation

1. Reproduce in a Release build; record CPU model, logical-processor count, Windows power mode, exact settings, pause/toggle state, live populations, and whether the metric is process or system CPU.
2. Measure a repeatable warmed-up interval in both paused and actively ticking states. Record aggregate CPU, per-core activity, ticks/second, render FPS, and frame-time distribution.
3. Follow up on the supplied top-function profile: time `World::tick_sim()` by stage, separate serial work from each `run_and_wait()`, and measure per-worker busy/wait time. For cell ranges and spatial-grid chunks, record work counts (candidate foods, collision pairs, tendons/cells processed) and job duration; repeat at representative densities and entity counts.
4. Use the measurements to identify the dominant cause before changing scheduling or allocation. Then implement the smallest behavior-preserving fix and compare it against the same baseline. Report both utilization and useful throughput; verify simulation correctness and thread safety.
5. Treat 80% as the user's stated utilization goal, not an instruction to waste CPU. If the measured workload cannot use that much CPU without reducing throughput or changing the workload, explain the evidence rather than claiming success.

## Source map for follow-up

- Configuration: `aria_settings.toml`
- Frame pacing and simulation thread: `src/simulation/ext/simulation.cpp`, `src/Utils/custom_clock.h`
- Pool implementation: `src/Utils/thread_pool.h`
- Ordered simulation stages and body updates: `src/world/ext/world_updating.cpp`, `src/world/world.h`
- Cell serial/parallel work: `src/managers/cell_manager/ext/updating.cpp`, `src/managers/cell_manager/cell_manager.h`
- Food and pheromone work: `src/managers/food_manager/ext/FoodManager.cpp`, `src/managers/food_manager/ext/FoodManager_update.cpp`, `src/Utils/pheromones/pheromone_grid.cpp`
- Collision resolution: `src/world/collision_resolver/`
- Food-eating resolution: `src/world/food_eat_resolver/food_eat_resolver.h`
- Pause/collision defaults: `src/simulation/context/toggles/world_toggles.h`
