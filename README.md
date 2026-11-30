[![License](https://img.shields.io/badge/licence-MIT-green.svg?style=flat)](LICENSE)
[![Wikipedia](https://img.shields.io/badge/Wikipedia-000000?style=flat&logo=wikipedia&logoColor=white)](https://en.wikipedia.org/wiki/Thor_Vector_Graphics)
[![Discord](https://img.shields.io/badge/Community-5865f2?style=flat&logo=discord&logoColor=white)](https://discord.gg/n25xj6J6HM)
[![OpenCollective](https://img.shields.io/badge/OpenCollective-84B5FC?style=flat&logo=opencollective&logoColor=white)](https://opencollective.com/thorvg)

# ThorVG FX Demo

A collection of real-time visual effects built with ThorVG and ThorVG Toolkit. Each C++ demo runs as a standalone executable.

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

## License

[MIT](LICENSE)