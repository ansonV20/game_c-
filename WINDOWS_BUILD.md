# Windows Build Instructions

Here are the steps to build `game.exe` on Windows:

## Prerequisites

Choose **one** of these:
- **Visual Studio 17 2022** (recommended) – install from https://visualstudio.microsoft.com/
- **MinGW** – install via package manager or https://www.mingw-w64.org/

Install **CMake** from https://cmake.org/download/ (or `winget install cmake`, `choco install cmake`, etc.)

## Build Steps

### Option A: Visual Studio (recommended)

```cmd
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

**Output:** `build/Release/game.exe`

### Option B: MinGW Makefiles

```cmd
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
```

**Output:** `build/game.exe`

### Option C: Using CMake Presets (easiest)

If you have VS Code with CMake Tools installed:

```cmd
cmake --preset windows-release
cmake --build --preset windows-release
```

The `.exe` will be in `build/Release/game.exe`.

---

The executable is self-contained and ready to run:
```cmd
./build/Release/game.exe
```

Make sure the `assets/` folder exists in the same directory for sounds and textures.
