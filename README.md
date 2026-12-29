# rawosaurus

rawosaurus is an Amiga planar RAW image to PNG converter built with Qt and CMake. Originally written for [@vigo](https://github.com/vigo)'s [dinozorus](https://github.com/vigo/dinozorus), it supports general Amiga OCS/ECS/AGA planar graphics.

![](./rawosaurus.png)

## Features

- **1–8 bitplane support** (2 to 256 colors), including Amiga OCS/ECS 12-bit (`0x0RGB`) palettes and automatic **Extra Half-Brite (EHB)** rendering for 6-plane images with 32-color palettes.
- **Non-Interleaved & Interleaved** planar layout decoding.
- **Automatic resolution detection** using 2D vertical coherence scoring and Amiga 16-pixel word-alignment heuristics (no external OpenCV/ML dependencies).
- **Default grayscale palette** so RAW files can be inspected immediately even before loading a palette file.
- **Interactive preview & pixel inspector** with checkerboard transparency background, `Fit` / `1×`–`16×` zoom (`Ctrl`+wheel supported), optional 1px pixel grid, and live `(x, y) | Index | RGB | Amiga $0RGB` readout.
- **Interactive palette editing & export**: click any swatch to edit its color live, and export palettes to GIMP (`.gpl`), Adobe Color Table (`.act`), or Amiga 12-bit (`.pal`).
- **Vertical multi-tab sidebar with live favicons**: open multiple RAW files simultaneously in a far-left vertical tab bar with live 24×24 Retina pixel-art favicon previews, drag-to-reorder, middle-click/button close, independent decode/view settings and palette per tab, one-click *Apply Palette to All Tabs*, and batch *Save All PNGs...* export to a chosen directory (`Ctrl/Cmd+O`, `Ctrl/Cmd+S`, `Ctrl/Cmd+Shift+S`, `Ctrl/Cmd+W`).
- **Drag & Drop & persistent settings**: drop RAW and/or palette files directly onto the window; window geometry and preferences are remembered across sessions via `QSettings`.

## Building with CMake

Requires CMake 3.16+, a C++17 compiler, and Qt 6 (or Qt 5) Widgets.

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt
cmake --build build
ctest --test-dir build --output-on-failure
```

## Releases (GitHub Actions)

Cross-platform builds and unit tests run automatically on every push/PR (`.github/workflows/ci.yml`). Pushing a version tag triggers `.github/workflows/release.yml` to build, test, package, and publish a GitHub Release with `SHA256SUMS.txt` for Windows (`.zip`), macOS Universal (`.dmg`), and Linux (`.AppImage`):

```bash
git tag v0.3.0
git push origin v0.3.0
```

## Similar projects

- [Maptapper](http://codetapper.com/amiga/maptapper/)
- [AmigaFFH](https://github.com/cran/AmigaFFH)
- [amiga_assembly](https://github.com/lucasw/amiga_assembly)
- [amiga_examples](https://github.com/alpine9000/amiga_examples)
