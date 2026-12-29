# RUBIZH engine

Source code of the engine of **RUBIZH**, a free real-time strategy game for Mac and Windows: West against East on one front line, eight armies, battles from 1 on 1 to 3 on 3.

This repository holds the program only. Models, pictures, sounds and rules of RUBIZH come with the game and are not part of it.

> **This is a modified version of [GeneralsX](https://github.com/fbraz3/GeneralsX), changed in 2026**: interface, weather, water, light, network play, the mode of RUBIZH and more. It is not the original program and is not affiliated with or endorsed by Electronic Arts. Licence: GPLv3 with the additional terms in [`LICENSE.md`](./LICENSE.md). No game files are included.

## Building

```bash
cmake --preset macos-vulkan
cmake --build build/macos-vulkan --target z_generals
```

The Windows build is made by the workflows in `.github/workflows`. Folders and targets keep the names they have in the original source.

## Built on the work of

- [GeneralsX](https://github.com/fbraz3/GeneralsX) by fbraz3
- [TheSuperHackers / GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode)
- [Fighter19](https://github.com/Fighter19) and [feliwir](https://github.com/feliwir)
- the source code of Command & Conquer Generals Zero Hour, (c) 2025 Electronic Arts Inc., published under the GPL v3

Command & Conquer is a trademark of Electronic Arts Inc. EA has not endorsed and does not support this product.
