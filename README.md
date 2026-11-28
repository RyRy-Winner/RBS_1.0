# ScrEn

A small C++ / Raylib starting point: you write game code in a few functions, the template owns the window loop.

Desktop only (Windows, macOS, Linux). Native window chrome is used on macOS and Linux. On Windows the template draws its own title bar so move / resize / min / max still work without OS decorations.

## How to use

1. Use this template (or clone) and open the project in CLion / VS / CMake.
2. Edit `windowSettings.cpp` for title, size, colors, vsync, and `virtualHeight`.
3. Edit `program.cpp`:
   - `UserInit` -- load textures/fonts (the window already exists)
   - `UserUpdate` -- logic
   - `UserDraw` -- visuals
   - `UserShutdown` -- unload / disconnect

## Coordinates (height-lock)

The playable area is always `config.virtualHeight` units tall (1080 by default). Width follows the window aspect ratio, so an ultrawide shows **more** world on the sides instead of stretching or overlapping.

| You want | Call |
|---|---|
| Canvas size | `GetWorldWidth()` / `GetWorldHeight()` |
| Mouse | `GetContentMouse()` or `GetMousePosition()` inside user callbacks |
| HUD corner | `Align(1, 0, {-16, 16})` -- 16 from top-right |
| Sprite | `DrawSprite(tex, pos, scale, rot, originNorm)` in `draw.h` |
| Scrolling world | `BeginWorld(playerPos);` ... draw ... `EndWorld();` then HUD |

`(0, 0)` is the top-left of the canvas, never under the title bar. Sprite `originNorm` is `{0,0}` top-left, `{0.5,0.5}` center, `{1,0}` top-right of the image.

## CLion on Windows

This is a **native desktop** `.exe`. CLion must use Visual Studio or MinGW -- **not WSL, not `arm-linux-gnueabihf`**.

If configure fails with `arm-linux-gnueabihf`, `CMakeCache.txt directory is different`, or bundled MinGW `cannot execute 'ld'`:

1. Close CLion. Delete the `cmake-build-debug` folder (it caches `c:/` vs `/mnt/c/` paths and breaks FetchContent).
2. **Settings -> Build, Execution, Deployment -> Toolchains** -- make **Visual Studio** the default. If it is not listed, install [VS Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) with the *Desktop development with C++* workload, then restart CLion.
3. **Settings -> CMake** -- this project's Debug profile toolchain = Visual Studio (not WSL). Clear any `CMAKE_C_COMPILER` / `CMAKE_CXX_COMPILER` overrides.
4. Reopen the project -> **Tools -> CMake -> Reload CMake Project**. First run downloads Raylib 5.5; wait.

Do not open this folder through WSL (`/mnt/c/...`). Open `C:\\Users\\...\\ScrEn1` as a Windows project.

## Build options

```bash
cmake -B build -DSCREN_NET=OFF -DSCREN_WINDOWS_GUI=OFF
cmake --build build
```

| Option | Default | Meaning |
|---|---|
| `SCREN_NET` | OFF | Compile `Extra Tools/easyNetwork` and fetch ENet |
| `SCREN_WINDOWS_GUI` | OFF | Windows: no console window (MinGW/MSVC) |

Raylib is fetched at tag **5.5** (not `master`) so builds stay reproducible.

## Notes

- Esc does **not** close the window (`config.exitKey = KEY_NULL`). Set `KEY_ESCAPE` if you want that.
- `logo.png` is optional; missing file is ignored.
- Adding this as a library to an existing project is still unfinished -- use it as a template.
