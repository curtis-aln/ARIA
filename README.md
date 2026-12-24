# Project A.R.I.A

**An evolution simulator where creatures have to work out how to live.**

![C++](https://img.shields.io/badge/C%2B%2B-23-blue.svg?style=flat&logo=c%2B%2B)
![SFML](https://img.shields.io/badge/SFML-3.0-8CC445.svg?style=flat)
![CMake](https://img.shields.io/badge/CMake-3.21%2B-064F8C.svg?style=flat&logo=cmake)
![License](https://img.shields.io/github/license/curtis-aln/ARIA?style=flat)
![Platform](https://img.shields.io/badge/platform-Windows-lightgrey.svg)

![Zooming from a single organism out to a whole colony](media/gifs/aria_5_3d_view.gif)

**[⬇ Download the latest release](https://github.com/curtis-aln/ARIA/releases/latest)** · **[▶ Watch the demo](https://youtu.be/26b12D3WlpM?si=oXJBxXCQrVZtxwW0)**

## What is ARIA?

ARIA is a passion project I've been building for two years. Its creatures, the protozoa, are made of cells joined by tendons. There is no organism object in the code: each part only knows about its immediate neighbours, and a creature is what you see when those parts work together. I try to hardcode as little behaviour as I can and let evolution find the rest.

![Protozoa moving around the world](media/gifs/aria_1_organisms.gif)

## The seed launchers

My favourite thing to evolve so far was a creature made of just two cells. It spun incredibly fast until the pair flung each other to opposite sides of the map, like seeds. Each one reproduced, and then they did it all again. I never programmed anything like it.

## How it works

**Movement.** There is no “swim” command. Tendons stretch and shrink in a rhythm, while cells change how strongly they grip the world. Get the timing right and a creature travels. Get it wrong and it twitches on the spot.

![A two-celled organism oscillating](media/gifs/aria_2_cell_oscillation.gif)

**Energy and death.** Cells eat, digest nutrients into energy and spend it on staying alive, gripping, moving and growing. Spare energy repairs damage. When a cell's integrity runs out, it dies.

**Evolution.** Genes mutate at birth, including the genes that control how strongly each one mutates. Bodies can gain or lose cells and tendons. A cell also carries a gene that affects how much of its body must be ready before reproducing. Once enough of it is ready, the body is copied with mutations.

For the maths and architecture, read [How it works](HOW_IT_WORKS.md).

## A world to experiment in

Drop zones into the world and see how the population copes.

| Zone | Effect |
|---|---|
| Black hole | Pulls everything in and can consume it |
| White hole | Pushes everything away |
| Vortex | Swirls whatever is caught in it |
| Gel | Slows movement |
| Slick | Makes gripping very hard |
| Radiation | Mutates nearby cells |
| Plasmid cloud | Passes genes between visitors |

You can also save and load individual organisms or whole worlds.

![A whole petri dish in magenta](media/images/aria_view_petri_dish_magenta.jpg)

## Look inside

Click a cell, some food or cell matter to inspect it. You can watch energy budgets, read and mutate genes, follow population graphs and export them as CSV.

![Inspecting a selected organism](media/images/aria_ui_selected_organism.png)
![The genes panel](media/images/aria_ui_genes_panel.png)
![The population graph](media/images/aria_ui_population_graph.png)

## Microscope views

| | |
|---|---|
| ![Colony zoomed out](media/images/aria_view_colony_zoomed_out.jpg) | ![Brown view](media/images/aria_view_brown.jpg) |
| ![Sepia view](media/images/aria_view_sepia.jpg) | ![Blue on white view](media/images/aria_view_blue_on_white.jpg) |

## Get it

### Download

Grab the `.exe` from the [releases page](https://github.com/curtis-aln/ARIA/releases/latest). Keep its `media` folder beside it.

> Known issue: the released build does not yet read a shipped `aria_settings.toml`, and runs on its built-in defaults.

### Build from source

You need Windows, Visual Studio 2022 (17.5 or later), CMake 3.21 or later and Git. CMake downloads the libraries for you.

```bash
git clone https://github.com/curtis-aln/ARIA.git
cd ARIA
cmake -B build
cmake --build build --config Release
cd build/Release
./ProjectARIA.exe
```

Edit `aria_settings.toml` to change the starting conditions. Linux is currently untested.

## Controls

| Input | Action |
|---|---|
| Space / O | Pause / step one tick |
| Left click | Select |
| Right mouse | Use the selected mouse tool |
| Mouse wheel | Zoom |
| Shift + wheel | Rotate |
| Trackpad | Pan, pinch to zoom, twist to rotate |
| Home | Reset rotation |
| V | Toggle the 3D view |
| M | Change imaging mode |
| R / Q | Toggle rendering / panels |
| F11 / F9 | Fullscreen / title bar |
| Esc | Quit |

<details>
<summary>Debug keys</summary>

| Key | Action |
|---|---|
| D | Debug mode |
| C | Collisions, or connections in debug mode |
| B / K | Bounding boxes / skeleton view (debug mode) |
| G / F | Collision grid / food grid |
| T | Statistics tracking |

</details>

## Performance

About 50,000 entities at 200 FPS.
measured on a 2024 laptop with an Intel Core i7-14900H, NVIDIA RTX 5060 and 16GB RAM.

## Roadmap

These are not built yet:

- **Cognition:** a small neural unit in every cell and tendon, linked into a graph network.
- **Natural multicellular birth:** newborn cells finding each other and forming a body.
- **Living tendons:** tendons with their own growth, energy and health.


## Contributing

Contributions are welcome. Found a bug or have an idea? [Open an issue](https://github.com/curtis-aln/ARIA/issues), or fork the repository and send a pull request. For bigger changes, please open an issue first so we can talk it through.

## Contact

- **YouTube:** [Emergent Life Archive](https://www.youtube.com/@EmergentLifeArchive), where I post devlogs and demos
- **Email:** [curtisahlin@gmail.com](mailto:curtisahlin@gmail.com)

## Licence

Released under the [MIT Licence](LICENSE), © 2025 Curtis Ahlin.