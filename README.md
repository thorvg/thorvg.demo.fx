[![License](https://img.shields.io/badge/licence-MIT-green.svg?style=flat)](LICENSE)
[![Wikipedia](https://img.shields.io/badge/Wikipedia-000000?style=flat&logo=wikipedia&logoColor=white)](https://en.wikipedia.org/wiki/Thor_Vector_Graphics)
[![Discord](https://img.shields.io/badge/Community-5865f2?style=flat&logo=discord&logoColor=white)](https://discord.gg/n25xj6J6HM)
[![OpenCollective](https://img.shields.io/badge/OpenCollective-84B5FC?style=flat&logo=opencollective&logoColor=white)](https://opencollective.com/thorvg)

# ThorVG FX Demo

A collection of real-time visual effects built with ThorVG and ThorVG Toolkit. Each C++ demo runs as a standalone executable, with the assistance of [OpenAI Codex](https://chatgpt.com/codex/?utm_source=google&utm_medium=paid_search&c_id=24184441561&c_agid=203310201807&c_crid=822144559836&c_kwid=kwd-111182835&c_ims=&c_pms=9197166&c_nw=g&c_dvc=c&utm_campaign=24184441561&gad_source=1&gad_campaignid=24184441561&gbraid=0AAAAA-I0E5esuec5GCIlRYOF0N_x2kGQj&gclid=CjwKCAiA5Y_YBhBbEiwAK5Dl7Tt7hJy6tifgsZmEsSv_hNtQrMs6m9GKrckLQw_PN8HvkDEszUb0vBoCiwIQAvD_BwE).
<p align="center">
<img width="1536" height="auto" alt="f348467a-7860-4a65-a896-e7656bebdc9c" src="https://github.com/user-attachments/assets/6b72c11f-aafa-4d9b-a107-c2466e75ceaa" />
</p>

## Build & Run

Install Meson, Ninja, pkg-config, and a C++17 compiler. Install [ThorVG](https://github.com/thorvg/thorvg) and [ThorVG Toolkit](https://github.com/thorvg/thorvg.toolkit), and ensure pkg-config can find `thorvg-1` and `thorvg-toolkit`. Enable ThorVG's TrueType loader (`-Dloaders=ttf`) for the demo text and include OpenGL support for the default backend.

From the repository root, configure and build the project, then run a demo from the build directory.

```sh
meson setup build
meson compile -C build
cd build
./neonsign
```

Use `-e` to select a rendering backend. The default is OpenGL.

```sh
./neonsign -e sw  # Software (CPU)
./neonsign -e gl  # OpenGL
./neonsign -e wg  # WebGPU
```

GPU backends require corresponding support in both ThorVG and ThorVG Toolkit.

## Demos

| Effects | Executables |
| --- | --- |
| Fire, particles, and explosions | `fire`, `dust`, `fireworks`, `explosion` |
| Lighting and neon | `light`, `lightning`, `neonsign` |
| Painting and illustration | `painting`, `vangogh` |
| Motion and deformation | `hair`, `waterpot`, `deformation` |

## Authors

* **[Hermet Park](https://github.com/hermet)**