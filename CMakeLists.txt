cmake_minimum_required(VERSION 3.28)
project(ProjectARIA LANGUAGES CXX)

# ── Language standard ─────────────────────────────────────────────────────────
# Tell CMake to use C++23. MSVC will receive /std:c++latest automatically.
# We set EXTENSIONS OFF to avoid compiler-specific GNU extensions.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Generates compile_commands.json — useful for clangd / IDE tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# ── Dependencies (FetchContent) ───────────────────────────────────────────────
# FetchContent downloads and builds dependencies at configure time.
# Order matters: ImGui must be available before ImGui-SFML and ImPlot,
# because both need to find imgui headers.

include(FetchContent)

FetchContent_Declare(SFML
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 3.0.1
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL
    SYSTEM)

set(SFML_BUILD_AUDIO OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SFML)

FetchContent_Declare(ImGui
    GIT_REPOSITORY https://github.com/ocornut/imgui
    GIT_TAG v1.91.1
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(ImGui)
FetchContent_GetProperties(ImGui SOURCE_DIR IMGUI_DIR)
set(IMGUI_SFML_FIND_SFML OFF)

FetchContent_Declare(ImGui-SFML
    GIT_REPOSITORY https://github.com/SFML/imgui-sfml
    GIT_TAG v3.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(ImGui-SFML)


FetchContent_Declare(ImPlot
    GIT_REPOSITORY https://github.com/epezent/implot.git
    GIT_TAG        v0.17
)
FetchContent_MakeAvailable(ImPlot)

FetchContent_Declare(tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG        v3.4.0
)
FetchContent_MakeAvailable(tomlplusplus)


# Disable SFML fetching its own system deps (freetype etc.) — we want static
set(SFML_USE_SYSTEM_DEPS OFF CACHE BOOL "" FORCE)

# Suppress a CMake policy warning from older dependency CMakeLists files
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

# ImGui-SFML needs to know where imgui source lives before it configures
set(IMGUI_DIR ${imgui_SOURCE_DIR} CACHE PATH "" FORCE)




# ── Executable sources ────────────────────────────────────────────────────────
# Listed explicitly (no glob) so CMake always detects added/removed files.
# Only translation units are listed: CMake doesn't compile headers, and the IDE
# Folder View shows them regardless.
add_executable(ProjectARIA
    # ── Entry point
    src/main.cpp
    src/pch/pch.cpp

    # ── Entities
    
    src/entities/cell/cell.cpp
    src/entities/spring/spring.cpp

    # ── Managers: cell_manager
    src/managers/cell_manager/ext/birth_management.cpp
    src/managers/cell_manager/ext/death_management.cpp
    src/managers/cell_manager/ext/easy_birth.cpp
    src/managers/cell_manager/ext/events.cpp
    src/managers/cell_manager/ext/init.cpp
    src/managers/cell_manager/ext/statistics.cpp
    src/managers/cell_manager/ext/updating.cpp
    src/managers/cell_manager/organism_tracker/organism_tracker.cpp

    # ── Managers: food_manager
    src/managers/food_manager/ext/FoodManager.cpp
    src/managers/food_manager/ext/FoodManager_spawn.cpp
    src/managers/food_manager/ext/FoodManager_update.cpp

    # ── Simulation core
    src/simulation/ext/events.cpp
    src/simulation/ext/imgui_handling.cpp
    src/simulation/ext/simulation.cpp
    src/simulation/settings/settings.cpp

    # ── ImGui: control panel + misc
    src/simulation/imgui/control_panel/control_panel.cpp
    src/simulation/imgui/misc/popout_window.cpp

    # ── ImGui tabs: simple tabs
    src/simulation/imgui/tabs/debug/debug_tab.cpp
    src/simulation/imgui/tabs/food/food_tab.cpp
    src/simulation/imgui/tabs/grid/grid_tab.cpp
    src/simulation/imgui/tabs/sim/simulation_tab.cpp

    # ── ImGui tabs: graphs
    src/simulation/imgui/tabs/graphs/graphs_generations_tab.cpp
    src/simulation/imgui/tabs/graphs/graphs_miscs_tab.cpp
    src/simulation/imgui/tabs/graphs/graphs_population_tab.cpp
    src/simulation/imgui/tabs/graphs/graphs_stat_panels.cpp
    src/simulation/imgui/tabs/graphs/graphs_tab.cpp
    src/simulation/imgui/tabs/graphs/graphs_tab_common.cpp

    # ── ImGui tabs: organism
    src/simulation/imgui/tabs/organism/brain_widget.cpp
    src/simulation/imgui/tabs/organism/cells_springs/cell_details.cpp
    src/simulation/imgui/tabs/organism/organism_tab.cpp
    src/simulation/imgui/tabs/organism/cells_springs/spring_details.cpp

    # ── ImGui tabs: organism / energy
    src/simulation/imgui/tabs/organism/energy/budget.cpp
    src/simulation/imgui/tabs/organism/energy/energy_cells.cpp
    src/simulation/imgui/tabs/organism/energy/energy_feed.cpp
    src/simulation/imgui/tabs/organism/energy/history.cpp
    src/simulation/imgui/tabs/organism/energy/organism_tab_energy.cpp

    # ── ImGui tabs: o_vector
    src/simulation/imgui/tabs/o_vector/capacity.cpp
    src/simulation/imgui/tabs/o_vector/churn.cpp
    src/simulation/imgui/tabs/o_vector/integrity.cpp
    src/simulation/imgui/tabs/o_vector/overview.cpp
    src/simulation/imgui/tabs/o_vector/snapshots.cpp

    # ── Utilities
    src/Utils/pheromones/pheromone_grid.cpp
    src/Utils/pheromones/pheromone_grid_kernels.cpp
    src/Utils/pheromones/pheromone_grid_renderer.cpp
    src/Utils/spatial_grid/spatial_grid_renderer.cpp

    # ── World: collision resolver
    src/world/collision_resolver/detection.cpp
    src/world/collision_resolver/init.cpp
    src/world/collision_resolver/resolution.cpp
    src/world/collision_resolver/updating_grid.cpp

    # ── World: update loop
    "src/world/ext/statistics.cpp"
    src/world/ext/world.cpp
    src/world/ext/world_updating.cpp

    # ── World: renderer
    src/world/world_renderer/world_renderer.cpp
    src/world/world_renderer/world_renderer_entities.cpp

    # ── ImPlot (sources must be compiled as part of our target)
    ${implot_SOURCE_DIR}/implot.cpp
    ${implot_SOURCE_DIR}/implot_items.cpp
 "src/entities/spring/tendon.h" 
 "src/entities/spring/tendon.cpp" 
 "src/Utils/fast_funcs.h" 
 "src/Utils/oscillator.h" 
 "src/Utils/Graphics/microscope/post_fx/post_fx.h" 
 "src/entities/genome/tendon_genome.h" 
 "src/entities/genome/gene.h" 
 "src/entities/genome/helpers.h" 
  
 "src/entities/genome/gene_info.h"
 
 src/simulation/imgui/tabs/organism/cells_springs/cell_growth_details.cpp
 src/simulation/imgui/tabs/organism/cells_springs/cell_growth_plot.cpp

 "src/simulation/imgui/tabs/organism/genomes/genes_ui_common.h" 
 "src/simulation/imgui/tabs/organism/genomes/genes_inspector.cpp" 
 "src/simulation/imgui/tabs/organism/genomes/genes_ui_util.cpp" 
 "src/simulation/imgui/tabs/organism/genomes/genes_tooltips.cpp" 
 "src/simulation/imgui/tabs/organism/genomes/genes_stats.cpp" 
 "src/simulation/imgui/tabs/organism/genomes/genes_matrix.cpp" 
 "src/simulation/imgui/tabs/organism/genomes/genes_tab.cpp" 
 "src/simulation/imgui/misc/popup_warning.h" 
 "src/simulation/imgui/tabs/organism/cells_springs/cell_death.cpp" 
 "src/simulation/imgui/tabs/organism/cells_springs/death_history.h" 
 "src/simulation/imgui/tabs/organism/organism_ui.h" 
 "src/simulation/imgui/tabs/organism/cells_springs/wave_panel.cpp" 
 "src/simulation/imgui/tabs/organism/cells_springs/cell_history.h" 
 "src/simulation/imgui/tabs/organism/cells_springs/cells_springs_tab.cpp" 
 "src/simulation/imgui/tabs/organism/overview.cpp" 
 "src/simulation/imgui/tabs/organism/cells_springs/mutation_controls.cpp" 
 "src/simulation/context/thread_role.h" 
 "src/simulation/context/latest_value.h" 
 "src/simulation/context/stats/cell_manager_stats.h" 
 "src/simulation/context/stats/world_stats.h"
 "src/simulation/context/stats/food_manager_stats.h" 
 "src/simulation/context/stats/simulation_stats.h" 
 "src/simulation/context/toggles/world_toggles.h" 
 "src/simulation/context/toggles/sim_toggles.h" 
 "src/simulation/context/toggles/cell_manager_toggles.h" 
 "src/simulation/context/toggles/food_manager_toggles.h" 
 "src/simulation/context/spatial_grid_data.h" 
 "src/Utils/pheromones/pheromone_heatmap.h" 
 "src/Utils/pheromones/pheromone_heatmap.cpp" 
 "src/Utils/pheromones/pheromone_image.h" 
 "src/world/world_renderer/connection.h" 
 "src/Utils/Graphics/camera/camera.cpp" 
 "src/Utils/random/random_sfml.h" 
 "src/Utils/Graphics/infinite_grid/infinite_grid.cpp" 
 "src/Utils/Graphics/cell_look/cell_profiles.h" 
 "src/Utils/Graphics/cell_look/cell_look.h" 
 "src/Utils/Graphics/cell_look/cell_look.cpp" 
 "src/Utils/Graphics/microscope/hud/microscope_scale.h" 
 "src/Utils/Graphics/microscope/lens/lens_focus.h" 
  
 "src/Utils/Graphics/microscope/imaging/image_mode.h" 
 "src/Utils/Graphics/microscope/core/rgb.h" 
 "src/simulation/imgui/tabs/graphics/graphics_tab.h" 
 "src/simulation/imgui/tabs/graphics/graphics_tab.cpp" 
  
  
  
 "src/Utils/Graphics/microscope/core/imaging_style.h" 
 "src/Utils/Graphics/microscope/imaging/darkfield.h" 
 "src/Utils/Graphics/microscope/imaging/fluorescence.h" 
 "src/Utils/Graphics/microscope/imaging/phase_contrast.h" 
 "src/Utils/Graphics/microscope/imaging/stain.h" 
 "src/Utils/Graphics/microscope/imaging/imaging_settings.h" 
 "src/Utils/Graphics/microscope/imaging/imaging_params.h" 
 "src/Utils/Graphics/microscope/imaging/imaging_controller.h" 
 "src/Utils/Graphics/microscope/imaging/style_resolve.h" 
 "src/Utils/Graphics/microscope/lens/lens_settings.h" 
 "src/Utils/Graphics/microscope/lens/lens_focus_controller.h" 
 "src/Utils/Graphics/microscope/post_fx/post_fx_settings.h" 
 "src/Utils/Graphics/microscope/post_fx/post_fx_shaders.h" 
 "src/Utils/Graphics/microscope/post_fx/post_fx_shaders.cpp" 
 "src/Utils/Graphics/microscope/post_fx/post_fx.cpp" 
 "src/Utils/Graphics/microscope/backdrop/depth_backdrop.cpp" 
 "src/Utils/Graphics/microscope/backdrop/depth_backdrop.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_emit.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_emit.cpp" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_palette.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_palette.cpp" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_atlas.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_atlas.cpp" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_layers.h" 
 "src/Utils/Graphics/microscope/hud/hud_settings.h" 
 "src/Utils/Graphics/microscope/ui/microscope_ui.h" 
 "src/Utils/Graphics/microscope/ui/ui_common.h" 
 "src/Utils/Graphics/microscope/ui/lens_ui.cpp" 
 "src/Utils/Graphics/microscope/ui/imaging_ui.cpp" 
 "src/Utils/Graphics/microscope/ui/post_fx_ui.cpp" 
 "src/Utils/Graphics/microscope/ui/backdrop_ui.cpp" 
 "src/Utils/Graphics/microscope/ui/hud_ui.cpp" 
 "src/Utils/Graphics/microscope/ui/microscope_hud.h" 
 "src/Utils/Graphics/microscope/ui/microscope_hud.cpp" 
 "src/Utils/Graphics/microscope/ui/depth_backdrop.h"  
 "src/Utils/o_vec/model/o_vec_clock.h" 
 "src/Utils/o_vec/model/o_vec_records.h" 
 "src/Utils/o_vec/model/o_vec_reports.h" 
 "src/Utils/o_vec/adapter/o_vec_view.h" 
 "src/Utils/o_vec/adapter/o_vec_traits.h" 
 "src/Utils/o_vec/analysis/o_vec_fragmentation.cpp"
 "src/Utils/o_vec/analysis/o_vec_integrity.cpp"
 "src/Utils/o_vec/analysis/o_vec_memory.cpp"
 "src/Utils/o_vec/o_vec_traits.h" 
 "src/Utils/o_vec/model/o_vec_stats.h" 
 "src/Utils/o_vec/tracking/o_vec_peaks.h" 
 "src/Utils/o_vec/tracking/o_vec_churn.cpp" 
 "src/Utils/o_vec/tracking/o_vec_churn.h" 
 "src/Utils/o_vec/tracking/o_vec_history.h" 
 "src/Utils/o_vec/tracking/o_vec_captures.h" 
 "src/Utils/o_vec/tracking/o_vec_captures.cpp" 
 "src/Utils/o_vec/tracking/o_vec_alerts.h" 
 "src/Utils/o_vec/tracking/o_vec_alerts.cpp" 
 "src/Utils/o_vec/output/o_vec_format.h" 
 "src/Utils/o_vec/output/o_vec_format.cpp" 
 "src/Utils/o_vec/output/o_vec_report.h" 
 "src/Utils/o_vec/output/o_vec_report.cpp" 
 "src/Utils/o_vec/output/o_vec_report_sections.cpp"  
 "src/Utils/o_vec/o_vec_stats_builder.h" 
 "src/Utils/o_vec/o_vec_stats_builder.cpp" 
 "src/Utils/o_vec/ui/o_vec_ui_snapshot.h" 
 "src/Utils/Graphics/soft_body/soft_body_settings.h" 
 "src/Utils/Graphics/soft_body/soft_body_solver.h" 
 "src/Utils/Graphics/soft_body/soft_body_types.h" 
 "src/Utils/Graphics/soft_body/soft_body_math.h" 
 "src/Utils/Graphics/soft_body/soft_body_stretch.h" 
 "src/Utils/Graphics/soft_body/soft_body_stretch.cpp" 
 "src/Utils/Graphics/soft_body/soft_body_jelly.h" 
 "src/Utils/Graphics/soft_body/soft_body_jelly.cpp" 
 "src/Utils/Graphics/soft_body/soft_body_contacts.h" 
 "src/Utils/Graphics/soft_body/soft_body_contacts.cpp" 
 "src/Utils/Graphics/soft_body/soft_body_governor.h" 
 "src/Utils/Graphics/soft_body/soft_body_solver.cpp" 
 "src/Utils/Graphics/soft_body/soft_body_ui.h" 
 "src/Utils/Graphics/soft_body/soft_body_ui.cpp" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_flow.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_lens_dirt.h" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_lens_dirt.cpp" 
 "src/Utils/Graphics/microscope/backdrop/backdrop_noise.h" 
 "src/simulation/imgui/misc/appearance.h" 
 "src/simulation/imgui/misc/widget_alpha.h" 
 "src/simulation/imgui/misc/font_manager.h" 
 "src/simulation/imgui/misc/font_manager.cpp" 
 "src/simulation/imgui/misc/ui_scale.h" 
 "src/managers/food_manager/food_tracker.h" 
 "src/managers/cell_manager/cell_matter_tracker.h" 

 "src/world/ext/snapshot.cpp" 
 "src/world/ext/events.cpp" 
 "src/managers/cell_manager/ext/snapshot.cpp" 
 "src/managers/cell_manager/ext/helpers.cpp" 
 "src/Utils/Graphics/camera/camera_frame.h" 
 "src/Utils/Graphics/camera/wheel_input.h" 
 "src/Utils/Graphics/camera/wheel_input.cpp" 
 "src/Utils/Graphics/camera/twist_input.h" 
 "src/Utils/Graphics/camera/twist_input.cpp" 
 "src/Utils/Graphics/camera/plate_view.cpp" 
 "src/Utils/Graphics/camera/plate_view.h" 
 "src/Utils/Graphics/camera/plate_projection.h" 
 "src/Utils/Graphics/organism_overlay/organism_overlay.h" 
 "src/Utils/Graphics/organism_overlay/organism_overlay.cpp" 
 "src/world/ext/world_selection.cpp" 
 "src/simulation/imgui/tabs/organism/selected_tab.h" 
 "src/simulation/imgui/tabs/organism/selected_tab.cpp" 
 "src/simulation/imgui/tabs/organism/food_view.cpp" 
 "src/simulation/imgui/tabs/organism/food_view.h" 
 "src/simulation/imgui/tabs/organism/body_section.h" 
 "src/simulation/imgui/tabs/organism/matter_view.cpp" 
 "src/simulation/imgui/tabs/organism/matter_view.h" 
 "src/persistence/organism_blueprint.h" 
 "src/persistence/organism_blueprint.cpp" 
 "src/simulation/imgui/tabs/save_load/save_load_tab.h"
 "src/simulation/imgui/tabs/save_load/save_load_tab.cpp" 
 "src/managers/cell_manager/ext/spawn_organism.cpp" 
 "src/persistence/world_serializer.cpp" 
 "src/persistence/world_serializer.h" 
 "src/simulation/imgui/tabs/save_load/world_panel.h" 
 "src/simulation/imgui/tabs/save_load/world_panel.cpp" "src/environment/env_zone.h" "src/environment/env_forces.h" "src/environment/env_types.h" "src/environment/env_overlay.h" "src/environment/env_overlay.cpp" "src/simulation/imgui/tabs/environment/environment_tab.h" "src/simulation/imgui/tabs/environment/environment_tab.cpp" "src/world/ext/world_environment.cpp")



target_compile_definitions(ProjectARIA PRIVATE
    ARIA_SETTINGS_PATH="aria_settings.toml"
)



# ── Include directories ───────────────────────────────────────────────────────
# PRIVATE means these paths are only used when compiling ProjectARIA itself,
# not exposed to anything that links against it.
target_include_directories(ProjectARIA PRIVATE
    src                          # allows #include "settings.h" etc. from anywhere
    ${implot_SOURCE_DIR}         # allows #include <implot.h>
)

# ── Linked libraries ──────────────────────────────────────────────────────────
target_link_libraries(ProjectARIA PRIVATE
    SFML::Graphics
    SFML::Window
    SFML::System
    ImGui-SFML::ImGui-SFML
    $<$<CXX_COMPILER_ID:MSVC>:dbghelp>   # MSVC only — stack trace support
)

target_link_libraries(ProjectARIA PRIVATE tomlplusplus::tomlplusplus)


# ── Preprocessor definitions ──────────────────────────────────────────────────
target_compile_definitions(ProjectARIA PRIVATE
    PROJECT_ROOT="${CMAKE_SOURCE_DIR}"   # lets code reference assets by absolute path
    IMGUI_DEFINE_MATH_OPERATORS          # required by ImPlot: enables ImVec2 +/-/* operators
    $<$<BOOL:${SFML_STATIC_LIBRARIES}>:SFML_STATIC>
)

# ── Precompiled header ────────────────────────────────────────────────────────
# Speeds up compilation by pre-parsing heavy headers (imgui, STL) once.
# We skip ImPlot's own .cpp files because they have their own include order
# and don't expect a forced external PCH injected before their own includes.
target_precompile_headers(ProjectARIA PRIVATE src/pch/pch.h)

set_source_files_properties(
    ${implot_SOURCE_DIR}/implot.cpp
    ${implot_SOURCE_DIR}/implot_items.cpp
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON
)

# ── MSVC-specific compiler options ───────────────────────────────────────────
if(MSVC)
    # Remove the /EHsc that CMake injects by default before we add our own,
    # otherwise both /EHsc and /EHa end up on the command line causing D9025.
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

    target_compile_options(ProjectARIA PRIVATE
        /Zc:__cplusplus      # makes MSVC report the real __cplusplus value, not 199711L
        /EHa                 # enable SEH exceptions (needed for some SFML/Windows interop)
        /FS                  # force synchronous PDB writes (required for parallel builds)
        /W3                  # warning level 3 (reasonable default)
    )
endif()

# ── Post-build: copy media assets next to the executable ─────────────────────
add_custom_command(TARGET ProjectARIA POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/media"
        "$<TARGET_FILE_DIR:ProjectARIA>/media"
    COMMENT "Copying media assets..."
)


add_custom_target(copy_config ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:ProjectARIA>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/aria_settings.toml"
        "$<TARGET_FILE_DIR:ProjectARIA>/aria_settings.toml")
add_dependencies(ProjectARIA copy_config)